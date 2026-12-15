#include "NativeDeviceBase.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

juce::AudioProcessor::BusesProperties NativeDeviceBase::makeNativeBusesLayout(bool hasSidechainBus) {
    auto props = juce::AudioProcessor::BusesProperties()
                     .withInput("Input", juce::AudioChannelSet::stereo(), true)
                     .withOutput("Output", juce::AudioChannelSet::stereo(), true);
    if (hasSidechainBus) {
        props = props.withInput("Sidechain", juce::AudioChannelSet::stereo(), false);
    }
    return props;
}

NativeDeviceBase::NativeDeviceBase(juce::AudioProcessorValueTreeState::ParameterLayout layout,
                                   bool hasSidechainBus,
                                   bool useBaseMixAndOutput)
    : juce::AudioPluginInstance(makeNativeBusesLayout(hasSidechainBus)),
      apvts_(*this, &undoManager_, "NativeDeviceState", std::move(layout)),
      hasSidechainBus_(hasSidechainBus),
      useBaseMixAndOutput_(useBaseMixAndOutput) {
}

void NativeDeviceBase::addStandardMixOutputParams(juce::AudioProcessorValueTreeState::ParameterLayout& layout,
                                                  float defaultMixPct,
                                                  float defaultOutDb) {
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"mix", 1}, "Mix",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), defaultMixPct,
        juce::AudioParameterFloatAttributes().withLabel("%")));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"output_gain", 1}, "Output",
        juce::NormalisableRange<float>(-24.0f, 12.0f, 0.1f), defaultOutDb,
        juce::AudioParameterFloatAttributes().withLabel("dB")));
}

void NativeDeviceBase::fillInPluginDescription(juce::PluginDescription& desc) const {
    desc.name = getDeviceDisplayName();
    desc.descriptiveName = getDeviceDisplayName();
    desc.pluginFormatName = "Native";
    desc.category = getDeviceCategory();
    desc.manufacturerName = "AngelDaw";
    desc.version = "1.0.0";
    desc.fileOrIdentifier = getDeviceId();
    desc.uniqueId = static_cast<int>(std::hash<std::string>{}(getDeviceId()) & 0x7fffffff);
    desc.isInstrument = isNativeInstrument();
    desc.numInputChannels = isNativeInstrument() ? 0 : 2;
    desc.numOutputChannels = 2;
}

bool NativeDeviceBase::isBusesLayoutSupported(const BusesLayout& layouts) const {
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo()) {
        return false;
    }
    if (!isNativeInstrument() && layouts.getMainInputChannelSet() != juce::AudioChannelSet::stereo()) {
        return false;
    }
    if (hasSidechainBus_ && layouts.inputBuses.size() > 1) {
        const auto& sc = layouts.getChannelSet(true, 1);
        if (!sc.isDisabled() && sc != juce::AudioChannelSet::stereo() && sc != juce::AudioChannelSet::mono()) {
            return false;
        }
    }
    return true;
}

NativeDeviceBase::SmoothedParamHandle* NativeDeviceBase::registerSmoothedParam(const juce::String& paramId,
                                                                               double rampSeconds) {
    auto handle = std::make_unique<SmoothedParamHandle>();
    handle->rawValue = apvts_.getRawParameterValue(paramId);
    if (auto* p = apvts_.getParameter(paramId)) {
        handle->defaultVal = p->convertFrom0to1(p->getDefaultValue());
    }
    handle->reset(preparedSampleRate_, rampSeconds);
    auto* ptr = handle.get();
    smoothedParams_.push_back(std::move(handle));
    smoothedParamRampSecs_.push_back(rampSeconds);
    return ptr;
}

float NativeDeviceBase::getParamValue(const juce::String& paramId, float fallback) const noexcept {
    if (auto* v = apvts_.getRawParameterValue(paramId)) {
        return v->load(std::memory_order_relaxed);
    }
    return fallback;
}

void NativeDeviceBase::setOversamplingMode(OversamplingMode mode) noexcept {
    if (oversamplingMode_ == mode) return;
    oversamplingMode_ = mode;
    if (oversampler2x_) oversampler2x_->reset();
    if (oversampler4x_) oversampler4x_->reset();
    const double effSr = getEffectiveProcessingSampleRate();
    for (size_t i = 0; i < smoothedParams_.size(); ++i) {
        if (smoothedParams_[i]) {
            smoothedParams_[i]->reset(effSr, smoothedParamRampSecs_[i]);
        }
    }
    updateTotalLatency();
}

double NativeDeviceBase::getEffectiveProcessingSampleRate() const noexcept {
    switch (oversamplingMode_) {
        case OversamplingMode::x2: return preparedSampleRate_ * 2.0;
        case OversamplingMode::x4: return preparedSampleRate_ * 4.0;
        default: return preparedSampleRate_;
    }
}

void NativeDeviceBase::updateTotalLatency() noexcept {
    int osLatency = 0;
    if (oversamplingMode_ == OversamplingMode::x2 && oversampler2x_) {
        osLatency = static_cast<int>(std::lround(oversampler2x_->getLatencyInSamples()));
    } else if (oversamplingMode_ == OversamplingMode::x4 && oversampler4x_) {
        osLatency = static_cast<int>(std::lround(oversampler4x_->getLatencyInSamples()));
    }
    setLatencySamples(osLatency + extraLatencySamples_);
}

void NativeDeviceBase::prepareToPlay(double sampleRate, int maximumExpectedSamplesPerBlock) {
    preparedSampleRate_ = std::max(8000.0, sampleRate);
    preparedBlockSize_ = std::max(16, maximumExpectedSamplesPerBlock);

    // Pre-allocate 2x and 4x polyphase IIR oversamplers with integer latency alignment
    oversampler2x_ = std::make_unique<juce::dsp::Oversampling<float>>(
        2, 1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, true);
    oversampler2x_->initProcessing(static_cast<size_t>(preparedBlockSize_));

    oversampler4x_ = std::make_unique<juce::dsp::Oversampling<float>>(
        2, 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, true);
    oversampler4x_->initProcessing(static_cast<size_t>(preparedBlockSize_));

    // Pre-allocate dry buffer & latency-compensated dry delay line (up to 4096 samples)
    dryBuffer_.setSize(2, preparedBlockSize_, false, true, false);
    const int cap = 8192;
    dryDelayL_.assign(static_cast<size_t>(cap), 0.0f);
    dryDelayR_.assign(static_cast<size_t>(cap), 0.0f);
    dryDelayMask_ = cap - 1;
    dryDelayWritePos_ = 0;

    autoGainInRms_ = 0.0f;
    autoGainOutRms_ = 0.0f;
    smoothedMakeup_ = 1.0f;
    smoothedMix_ = std::clamp(getParamValue(mixParamId_, 100.0f) * 0.01f, 0.0f, 1.0f);
    smoothedOutGain_ = std::pow(10.0f, std::clamp(getParamValue(outputGainParamId_, 0.0f), -24.0f, 12.0f) / 20.0f);

    const double effSr = getEffectiveProcessingSampleRate();
    for (size_t i = 0; i < smoothedParams_.size(); ++i) {
        if (smoothedParams_[i]) {
            smoothedParams_[i]->reset(effSr, smoothedParamRampSecs_[i]);
        }
    }

    updateTotalLatency();
    prepareNative(preparedSampleRate_, preparedBlockSize_);
    resetNative();
}

void NativeDeviceBase::sanitizeBuffer(juce::AudioBuffer<float>& buffer, int numSamples) noexcept {
    const int numCh = buffer.getNumChannels();
    for (int ch = 0; ch < numCh; ++ch) {
        float* data = buffer.getWritePointer(ch);
        for (int i = 0; i < numSamples; ++i) {
            if (!std::isfinite(data[i])) {
                data[i] = 0.0f;
            }
        }
    }
}

void NativeDeviceBase::pushScopeSample(float monoSample) noexcept {
    const int pos = scopeWritePos_.load(std::memory_order_relaxed);
    scopeRing_[static_cast<size_t>(pos)] = std::isfinite(monoSample) ? monoSample : 0.0f;
    scopeWritePos_.store((pos + 1) & (kScopeSize - 1), std::memory_order_release);
}

void NativeDeviceBase::pushFftSample(float preMono, float postMono) noexcept {
    const int pos = fftWritePos_.load(std::memory_order_relaxed);
    fftPreRing_[static_cast<size_t>(pos)] = std::isfinite(preMono) ? preMono : 0.0f;
    fftPostRing_[static_cast<size_t>(pos)] = std::isfinite(postMono) ? postMono : 0.0f;
    fftWritePos_.store((pos + 1) & (kFftRingSize - 1), std::memory_order_release);
}

int NativeDeviceBase::copyScopeSamples(float* dst, int maxCount) const noexcept {
    if (!dst || maxCount <= 0) return 0;
    const int count = std::min(maxCount, kScopeSize);
    const int w = scopeWritePos_.load(std::memory_order_acquire);
    const int start = (w - count + kScopeSize) & (kScopeSize - 1);
    for (int i = 0; i < count; ++i) {
        dst[i] = scopeRing_[static_cast<size_t>((start + i) & (kScopeSize - 1))];
    }
    return count;
}

int NativeDeviceBase::copyFftSamples(float* dst, int maxCount) const noexcept {
    if (!dst || maxCount <= 0) return 0;
    const int count = std::min(maxCount, kFftRingSize);
    const int w = fftWritePos_.load(std::memory_order_acquire);
    const int start = (w - count + kFftRingSize) & (kFftRingSize - 1);
    for (int i = 0; i < count; ++i) {
        dst[i] = fftPostRing_[static_cast<size_t>((start + i) & (kFftRingSize - 1))];
    }
    return count;
}

int NativeDeviceBase::copyPreFftSamples(float* dst, int maxCount) const noexcept {
    if (!dst || maxCount <= 0) return 0;
    const int count = std::min(maxCount, kFftRingSize);
    const int w = fftWritePos_.load(std::memory_order_acquire);
    const int start = (w - count + kFftRingSize) & (kFftRingSize - 1);
    for (int i = 0; i < count; ++i) {
        dst[i] = fftPreRing_[static_cast<size_t>((start + i) & (kFftRingSize - 1))];
    }
    return count;
}

void NativeDeviceBase::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) {
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    const int numCh = std::min(2, buffer.getNumChannels());
    if (numSamples <= 0 || numCh <= 0) return;

    // Input peak metering & dry copy (up to preparedBlockSize_)
    const float* inL = buffer.getReadPointer(0);
    const float* inR = (numCh > 1) ? buffer.getReadPointer(1) : inL;

    float pkInL = 0.0f;
    float pkInR = 0.0f;
    float inSqSum = 0.0f;
    const int safeDryN = std::min(numSamples, dryBuffer_.getNumSamples());

    if (useBaseMixAndOutput_ && safeDryN > 0) {
        const int lat = std::min(getLatencySamples(), dryDelayMask_ - 1);
        float* dL = dryBuffer_.getWritePointer(0);
        float* dR = dryBuffer_.getWritePointer(1);
        for (int i = 0; i < safeDryN; ++i) {
            const float l = inL[i];
            const float r = inR[i];
            pkInL = std::max(pkInL, std::abs(l));
            pkInR = std::max(pkInR, std::abs(r));
            inSqSum += 0.5f * (l * l + r * r);

            if (lat > 0 && dryDelayMask_ > 0) {
                dryDelayL_[static_cast<size_t>(dryDelayWritePos_)] = l;
                dryDelayR_[static_cast<size_t>(dryDelayWritePos_)] = r;
                const int readPos = (dryDelayWritePos_ - lat) & dryDelayMask_;
                dL[i] = dryDelayL_[static_cast<size_t>(readPos)];
                dR[i] = dryDelayR_[static_cast<size_t>(readPos)];
                dryDelayWritePos_ = (dryDelayWritePos_ + 1) & dryDelayMask_;
            } else {
                dL[i] = l;
                dR[i] = r;
            }
        }
    } else {
        for (int i = 0; i < numSamples; ++i) {
            const float l = inL[i];
            const float r = inR[i];
            pkInL = std::max(pkInL, std::abs(l));
            pkInR = std::max(pkInR, std::abs(r));
            inSqSum += 0.5f * (l * l + r * r);
        }
    }

    inPeakL_.store(pkInL, std::memory_order_relaxed);
    inPeakR_.store(pkInR, std::memory_order_relaxed);

    // Run subclass DSP (with optional oversampling)
    if (oversamplingMode_ == OversamplingMode::x2 && oversampler2x_ && numSamples <= preparedBlockSize_) {
        juce::dsp::AudioBlock<float> block(buffer.getArrayOfWritePointers(), static_cast<size_t>(numCh), static_cast<size_t>(numSamples));
        auto osBlock = oversampler2x_->processSamplesUp(block);
        const int osSamples = static_cast<int>(osBlock.getNumSamples());
        float* osPtrs[2] = {
            osBlock.getChannelPointer(0),
            osBlock.getChannelPointer(numCh > 1 ? 1 : 0)
        };
        juce::AudioBuffer<float> osAudioBuf(osPtrs, numCh, osSamples);
        MusicalContext osCtx = musicalContext_;
        osCtx.sampleRate = preparedSampleRate_ * 2.0;
        processNativeBlock(osAudioBuf, midiMessages, osCtx);
        oversampler2x_->processSamplesDown(block);
    } else if (oversamplingMode_ == OversamplingMode::x4 && oversampler4x_ && numSamples <= preparedBlockSize_) {
        juce::dsp::AudioBlock<float> block(buffer.getArrayOfWritePointers(), static_cast<size_t>(numCh), static_cast<size_t>(numSamples));
        auto osBlock = oversampler4x_->processSamplesUp(block);
        const int osSamples = static_cast<int>(osBlock.getNumSamples());
        float* osPtrs[2] = {
            osBlock.getChannelPointer(0),
            osBlock.getChannelPointer(numCh > 1 ? 1 : 0)
        };
        juce::AudioBuffer<float> osAudioBuf(osPtrs, numCh, osSamples);
        MusicalContext osCtx = musicalContext_;
        osCtx.sampleRate = preparedSampleRate_ * 4.0;
        processNativeBlock(osAudioBuf, midiMessages, osCtx);
        oversampler4x_->processSamplesDown(block);
    } else {
        processNativeBlock(buffer, midiMessages, musicalContext_);
    }

    // Sanitize NaN / Inf before mix & telemetry
    sanitizeBuffer(buffer, numSamples);

    // Optional Auto-Gain (wet-only, time-constant, per-sample smoothed) + Dry/Wet Mix + Output Trim
    if (useBaseMixAndOutput_ && safeDryN == numSamples) {
        const float targetMix = std::clamp(getParamValue(mixParamId_, 100.0f) * 0.01f, 0.0f, 1.0f);
        const float outDb = std::clamp(getParamValue(outputGainParamId_, 0.0f), -24.0f, 12.0f);
        const float targetOutGain = std::pow(10.0f, outDb / 20.0f);
        float targetMakeup = 1.0f;

        if (autoGainEnabled_) {
            const float inRms = std::sqrt(inSqSum / static_cast<float>(std::max(1, numSamples)));
            float wetSqSum = 0.0f;
            const float* wLRead = buffer.getReadPointer(0);
            const float* wRRead = (numCh > 1) ? buffer.getReadPointer(1) : wLRead;
            for (int i = 0; i < numSamples; ++i) {
                wetSqSum += 0.5f * (wLRead[i] * wLRead[i] + wRRead[i] * wRRead[i]);
            }
            const float outRms = std::sqrt(wetSqSum / static_cast<float>(std::max(1, numSamples)));

            const float dt = static_cast<float>(numSamples) / static_cast<float>(std::max(8000.0, preparedSampleRate_));
            const float atkCoeff = 1.0f - std::exp(-dt / 0.050f);
            const float relCoeff = 1.0f - std::exp(-dt / 0.250f);

            const float inCoeff = (inRms > autoGainInRms_) ? atkCoeff : relCoeff;
            const float outCoeff = (outRms > autoGainOutRms_) ? atkCoeff : relCoeff;
            autoGainInRms_ += inCoeff * (inRms - autoGainInRms_);
            autoGainOutRms_ += outCoeff * (outRms - autoGainOutRms_);

            constexpr float kSilenceGate = 0.0035f; // ~ -49 dBFS
            if (autoGainInRms_ >= kSilenceGate && autoGainOutRms_ >= kSilenceGate) {
                targetMakeup = std::clamp(autoGainInRms_ / std::max(autoGainOutRms_, 1.0e-5f), 0.25f, 2.5f);
            } else {
                targetMakeup = 1.0f;
            }
        }

        const float smoothCoeff = 1.0f - std::exp(-1.0f / std::max(1.0f, 0.012f * static_cast<float>(preparedSampleRate_)));
        const float* dL = dryBuffer_.getReadPointer(0);
        const float* dR = dryBuffer_.getReadPointer(1);
        float* wL = buffer.getWritePointer(0);
        float* wR = (numCh > 1) ? buffer.getWritePointer(1) : nullptr;
        for (int i = 0; i < numSamples; ++i) {
            smoothedMakeup_  += smoothCoeff * (targetMakeup  - smoothedMakeup_);
            smoothedMix_     += smoothCoeff * (targetMix     - smoothedMix_);
            smoothedOutGain_ += smoothCoeff * (targetOutGain - smoothedOutGain_);

            const float wetCompL = wL[i] * smoothedMakeup_;
            wL[i] = (dL[i] * (1.0f - smoothedMix_) + wetCompL * smoothedMix_) * smoothedOutGain_;
            if (wR) {
                const float wetCompR = wR[i] * smoothedMakeup_;
                wR[i] = (dR[i] * (1.0f - smoothedMix_) + wetCompR * smoothedMix_) * smoothedOutGain_;
            }
        }
    }

    // Output peak metering + ring buffers
    float pkOutL = 0.0f;
    float pkOutR = 0.0f;
    const float* oL = buffer.getReadPointer(0);
    const float* oR = (numCh > 1) ? buffer.getReadPointer(1) : oL;
    for (int i = 0; i < numSamples; ++i) {
        pkOutL = std::max(pkOutL, std::abs(oL[i]));
        pkOutR = std::max(pkOutR, std::abs(oR[i]));
    }
    outPeakL_.store(pkOutL, std::memory_order_relaxed);
    outPeakR_.store(pkOutR, std::memory_order_relaxed);
}

int NativeDeviceBase::getNumPrograms() {
    return std::max(1, static_cast<int>(getFactoryPresets().size()));
}

const juce::String NativeDeviceBase::getProgramName(int index) {
    const auto presets = getFactoryPresets();
    if (index >= 0 && index < static_cast<int>(presets.size())) {
        return juce::String(presets[static_cast<size_t>(index)].name);
    }
    return "Default";
}

bool NativeDeviceBase::loadPreset(int index) {
    const auto presets = getFactoryPresets();
    if (index < 0 || index >= static_cast<int>(presets.size())) return false;
    const auto& preset = presets[static_cast<size_t>(index)];
    for (const auto& [paramId, actualVal] : preset.paramValues) {
        if (auto* p = apvts_.getParameter(paramId)) {
            p->setValueNotifyingHost(p->convertTo0to1(actualVal));
        }
    }
    currentPresetIndex_.store(index, std::memory_order_relaxed);
    return true;
}

void NativeDeviceBase::getStateInformation(juce::MemoryBlock& destData) {
    auto state = apvts_.copyState();
    state.setProperty("presetIndex", currentPresetIndex_.load(std::memory_order_relaxed), nullptr);
    state.setProperty("deviceId", juce::String(getDeviceId()), nullptr);
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    copyXmlToBinary(*xml, destData);
}

void NativeDeviceBase::setStateInformation(const void* data, int sizeInBytes) {
    std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, sizeInBytes));
    if (!xml) return;
    if (!xml->hasTagName(apvts_.state.getType())) return;
    auto tree = juce::ValueTree::fromXml(*xml);
    const int pIdx = static_cast<int>(tree.getProperty("presetIndex", 0));
    apvts_.replaceState(tree);
    currentPresetIndex_.store(pIdx, std::memory_order_relaxed);
}

} // namespace angeldaw
