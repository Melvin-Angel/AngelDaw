#include "StockDevices.h"

#include "../PluginHostManager.h"

#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>

namespace angeldaw {

using json = nlohmann::json;

namespace {

constexpr float kPi = 3.14159265358979323846f;

void makeLowShelf(float freq, float gainDb, double sr, float& b0, float& b1, float& b2, float& a1, float& a2) noexcept {
    const float A = std::pow(10.0f, gainDb / 40.0f);
    const float w0 = 2.0f * kPi * std::clamp(freq, 20.0f, static_cast<float>(sr * 0.45)) / static_cast<float>(sr);
    const float cosw0 = std::cos(w0);
    const float sinw0 = std::sin(w0);
    const float alpha = sinw0 * 0.5f * std::sqrt(2.0f);
    const float twoSqrtAAlpha = 2.0f * std::sqrt(A) * alpha;

    const float a0 = (A + 1.0f) + (A - 1.0f) * cosw0 + twoSqrtAAlpha;
    b0 = (A * ((A + 1.0f) - (A - 1.0f) * cosw0 + twoSqrtAAlpha)) / a0;
    b1 = (2.0f * A * ((A - 1.0f) - (A + 1.0f) * cosw0)) / a0;
    b2 = (A * ((A + 1.0f) - (A - 1.0f) * cosw0 - twoSqrtAAlpha)) / a0;
    a1 = (-2.0f * ((A - 1.0f) + (A + 1.0f) * cosw0)) / a0;
    a2 = ((A + 1.0f) + (A - 1.0f) * cosw0 - twoSqrtAAlpha) / a0;
}

void makeHighShelf(float freq, float gainDb, double sr, float& b0, float& b1, float& b2, float& a1, float& a2) noexcept {
    const float A = std::pow(10.0f, gainDb / 40.0f);
    const float w0 = 2.0f * kPi * std::clamp(freq, 20.0f, static_cast<float>(sr * 0.45)) / static_cast<float>(sr);
    const float cosw0 = std::cos(w0);
    const float sinw0 = std::sin(w0);
    const float alpha = sinw0 * 0.5f * std::sqrt(2.0f);
    const float twoSqrtAAlpha = 2.0f * std::sqrt(A) * alpha;

    const float a0 = (A + 1.0f) - (A - 1.0f) * cosw0 + twoSqrtAAlpha;
    b0 = (A * ((A + 1.0f) + (A - 1.0f) * cosw0 + twoSqrtAAlpha)) / a0;
    b1 = (-2.0f * A * ((A - 1.0f) + (A + 1.0f) * cosw0)) / a0;
    b2 = (A * ((A + 1.0f) + (A - 1.0f) * cosw0 - twoSqrtAAlpha)) / a0;
    a1 = (2.0f * ((A - 1.0f) - (A + 1.0f) * cosw0)) / a0;
    a2 = ((A + 1.0f) - (A - 1.0f) * cosw0 - twoSqrtAAlpha) / a0;
}

void makePeak(float freq, float gainDb, float q, double sr, float& b0, float& b1, float& b2, float& a1, float& a2) noexcept {
    const float A = std::pow(10.0f, gainDb / 40.0f);
    const float w0 = 2.0f * kPi * std::clamp(freq, 20.0f, static_cast<float>(sr * 0.45)) / static_cast<float>(sr);
    const float cosw0 = std::cos(w0);
    const float sinw0 = std::sin(w0);
    const float alpha = sinw0 / (2.0f * std::max(0.2f, q));

    const float a0 = 1.0f + alpha / A;
    b0 = (1.0f + alpha * A) / a0;
    b1 = (-2.0f * cosw0) / a0;
    b2 = (1.0f - alpha * A) / a0;
    a1 = (-2.0f * cosw0) / a0;
    a2 = (1.0f - alpha / A) / a0;
}

} // namespace

StockFloatParam::StockFloatParam(juce::String paramId,
                                 juce::String paramName,
                                 juce::String unitLabel,
                                 float minVal,
                                 float maxVal,
                                 float defaultActualVal,
                                 bool isLogarithmic)
    : id_(std::move(paramId)),
      name_(std::move(paramName)),
      unit_(std::move(unitLabel)),
      minVal_(minVal),
      maxVal_(maxVal),
      isLog_(isLogarithmic) {
    defaultNorm_ = actualToNorm(defaultActualVal);
    normVal_.store(defaultNorm_, std::memory_order_relaxed);
}

void StockFloatParam::setValue(float newValue) {
    normVal_.store(std::clamp(newValue, 0.0f, 1.0f), std::memory_order_relaxed);
}

float StockFloatParam::normToActual(float norm) const noexcept {
    const float t = std::clamp(norm, 0.0f, 1.0f);
    if (isLog_ && minVal_ > 0.0f && maxVal_ > minVal_) {
        return minVal_ * std::pow(maxVal_ / minVal_, t);
    }
    return minVal_ + t * (maxVal_ - minVal_);
}

float StockFloatParam::actualToNorm(float actual) const noexcept {
    const float clamped = std::clamp(actual, minVal_, maxVal_);
    if (isLog_ && minVal_ > 0.0f && maxVal_ > minVal_) {
        return std::clamp(std::log(clamped / minVal_) / std::log(maxVal_ / minVal_), 0.0f, 1.0f);
    }
    const float span = std::max(1e-6f, maxVal_ - minVal_);
    return std::clamp((clamped - minVal_) / span, 0.0f, 1.0f);
}

juce::String StockFloatParam::getText(float value, int maximumStringLength) const {
    const float act = normToActual(value);
    juce::String txt;
    if (unit_ == "Hz") {
        txt = (act >= 1000.0f) ? (juce::String(act / 1000.0f, 2) + " kHz") : (juce::String(act, 0) + " Hz");
    } else if (unit_ == ":1") {
        txt = juce::String(act, 1) + ":1";
    } else if (unit_ == "%") {
        txt = juce::String(act, 0) + "%";
    } else if (unit_ == "ms") {
        txt = juce::String(act, 1) + " ms";
    } else {
        txt = juce::String(act, 1) + (unit_.isNotEmpty() ? (" " + unit_) : "");
    }
    return txt.substring(0, maximumStringLength);
}

float StockFloatParam::getValueForText(const juce::String& text) const {
    auto cleaned = text.trim();
    float val = cleaned.getFloatValue();
    if (cleaned.containsIgnoreCase("khz")) val *= 1000.0f;
    return actualToNorm(val);
}

StockPluginBase::StockPluginBase(std::string pluginId, std::string pluginName, bool hasSidechainBus)
    : AudioPluginInstance([&]() {
          auto props = BusesProperties()
              .withInput("Input", juce::AudioChannelSet::stereo(), true)
              .withOutput("Output", juce::AudioChannelSet::stereo(), true);
          if (hasSidechainBus) {
              props = props.withInput("Sidechain", juce::AudioChannelSet::stereo(), false);
          }
          return props;
      }()),
      pluginId_(std::move(pluginId)),
      pluginName_(std::move(pluginName)) {}

void StockPluginBase::fillInPluginDescription(juce::PluginDescription& desc) const {
    desc.name = pluginName_;
    desc.descriptiveName = pluginName_;
    desc.pluginFormatName = "Stock";
    desc.manufacturerName = "AngelDaw Stock";
    desc.version = "1.0";
    desc.fileOrIdentifier = pluginId_;
    desc.isInstrument = false;
    desc.numInputChannels = 2;
    desc.numOutputChannels = 2;
}

void StockPluginBase::prepareToPlay(double sampleRate, int /*maximumExpectedSamplesPerBlock*/) {
    sampleRate_ = std::max(8000.0, sampleRate);
}

bool StockPluginBase::isBusesLayoutSupported(const BusesLayout& layouts) const {
    if (layouts.getMainInputChannelSet() != juce::AudioChannelSet::stereo()
        || layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo()) {
        return false;
    }
    if (layouts.inputBuses.size() > 1) {
        const auto& sc = layouts.inputBuses[1];
        if (!sc.isDisabled() && sc != juce::AudioChannelSet::stereo()) {
            return false;
        }
    }
    return true;
}

StockFloatParam* StockPluginBase::addFloatParam(const juce::String& id,
                                                const juce::String& name,
                                                const juce::String& unit,
                                                float minVal,
                                                float maxVal,
                                                float defaultVal,
                                                bool isLog) {
    auto param = std::make_unique<StockFloatParam>(id, name, unit, minVal, maxVal, defaultVal, isLog);
    auto* raw = param.get();
    floatParams_.push_back(raw);
    addHostedParameter(std::move(param));
    return raw;
}

void StockPluginBase::getStateInformation(juce::MemoryBlock& destData) {
    json arr = json::array();
    for (const auto* p : floatParams_) {
        arr.push_back(p->getValue());
    }
    const auto str = arr.dump();
    destData.replaceAll(str.data(), str.size());
}

void StockPluginBase::setStateInformation(const void* data, int sizeInBytes) {
    if (!data || sizeInBytes <= 0) return;
    try {
        const std::string str(static_cast<const char*>(data), static_cast<size_t>(sizeInBytes));
        auto arr = json::parse(str);
        if (!arr.is_array()) return;
        const size_t count = std::min(arr.size(), floatParams_.size());
        for (size_t i = 0; i < count; ++i) {
            floatParams_[i]->setValue(arr[i].get<float>());
        }
    } catch (...) {}
}

// ============================================================================
// StockEqProcessor (EQ-6)
// ============================================================================
StockEqProcessor::StockEqProcessor() : StockPluginBase("stock:eq", "EQ-6") {
    lowFreq_     = addFloatParam("low_freq", "Low Freq", "Hz", 40.0f, 400.0f, 100.0f, true);
    lowGain_     = addFloatParam("low_gain", "Low Gain", "dB", -15.0f, 15.0f, 0.0f);
    lowMidFreq_  = addFloatParam("lm_freq", "LowMid Freq", "Hz", 200.0f, 2000.0f, 500.0f, true);
    lowMidGain_  = addFloatParam("lm_gain", "LowMid Gain", "dB", -15.0f, 15.0f, 0.0f);
    highMidFreq_ = addFloatParam("hm_freq", "HighMid Freq", "Hz", 1000.0f, 8000.0f, 2500.0f, true);
    highMidGain_ = addFloatParam("hm_gain", "HighMid Gain", "dB", -15.0f, 15.0f, 0.0f);
    highFreq_    = addFloatParam("high_freq", "High Freq", "Hz", 4000.0f, 16000.0f, 8500.0f, true);
    highGain_    = addFloatParam("high_gain", "High Gain", "dB", -15.0f, 15.0f, 0.0f);
    lastParamVals_.fill(-9999.0f);
}

void StockEqProcessor::prepareToPlay(double sampleRate, int maxBlock) {
    StockPluginBase::prepareToPlay(sampleRate, maxBlock);
    for (auto& ch : bands_) {
        for (auto& b : ch) b.reset();
    }
    lastParamVals_.fill(-9999.0f);
    updateFiltersIfNeeded();
}

void StockEqProcessor::updateFiltersIfNeeded() noexcept {
    const std::array<float, 8> cur = {
        lowFreq_->getActualValue(), lowGain_->getActualValue(),
        lowMidFreq_->getActualValue(), lowMidGain_->getActualValue(),
        highMidFreq_->getActualValue(), highMidGain_->getActualValue(),
        highFreq_->getActualValue(), highGain_->getActualValue()
    };
    if (cur == lastParamVals_) return;
    lastParamVals_ = cur;

    float b0, b1, b2, a1, a2;
    makeLowShelf(cur[0], cur[1], sampleRate_, b0, b1, b2, a1, a2);
    for (int ch = 0; ch < 2; ++ch) {
        bands_[ch][0].b0 = b0; bands_[ch][0].b1 = b1; bands_[ch][0].b2 = b2; bands_[ch][0].a1 = a1; bands_[ch][0].a2 = a2;
    }
    makePeak(cur[2], cur[3], 1.1f, sampleRate_, b0, b1, b2, a1, a2);
    for (int ch = 0; ch < 2; ++ch) {
        bands_[ch][1].b0 = b0; bands_[ch][1].b1 = b1; bands_[ch][1].b2 = b2; bands_[ch][1].a1 = a1; bands_[ch][1].a2 = a2;
    }
    makePeak(cur[4], cur[5], 1.1f, sampleRate_, b0, b1, b2, a1, a2);
    for (int ch = 0; ch < 2; ++ch) {
        bands_[ch][2].b0 = b0; bands_[ch][2].b1 = b1; bands_[ch][2].b2 = b2; bands_[ch][2].a1 = a1; bands_[ch][2].a2 = a2;
    }
    makeHighShelf(cur[6], cur[7], sampleRate_, b0, b1, b2, a1, a2);
    for (int ch = 0; ch < 2; ++ch) {
        bands_[ch][3].b0 = b0; bands_[ch][3].b1 = b1; bands_[ch][3].b2 = b2; bands_[ch][3].a1 = a1; bands_[ch][3].a2 = a2;
    }
}

void StockEqProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    updateFiltersIfNeeded();
    const int n = buffer.getNumSamples();
    const int numCh = std::min(2, buffer.getNumChannels());
    for (int ch = 0; ch < numCh; ++ch) {
        float* ptr = buffer.getWritePointer(ch);
        auto& chBands = bands_[static_cast<size_t>(ch)];
        for (int i = 0; i < n; ++i) {
            float s = ptr[i];
            s = chBands[0].process(s);
            s = chBands[1].process(s);
            s = chBands[2].process(s);
            s = chBands[3].process(s);
            ptr[i] = s;
        }
    }
}

// ============================================================================
// StockCompressorProcessor
// ============================================================================
StockCompressorProcessor::StockCompressorProcessor() : StockPluginBase("stock:compressor", "Compressor", true) {
    thresh_    = addFloatParam("threshold", "Threshold", "dB", -48.0f, 0.0f, -18.0f);
    ratio_     = addFloatParam("ratio", "Ratio", ":1", 1.0f, 20.0f, 4.0f);
    attackMs_  = addFloatParam("attack", "Attack", "ms", 0.5f, 100.0f, 10.0f, true);
    releaseMs_ = addFloatParam("release", "Release", "ms", 10.0f, 500.0f, 120.0f, true);
    makeupDb_  = addFloatParam("makeup", "Makeup", "dB", -6.0f, 24.0f, 0.0f);
    mixPct_    = addFloatParam("mix", "Mix", "%", 0.0f, 100.0f, 100.0f);
}

void StockCompressorProcessor::prepareToPlay(double sampleRate, int maxBlock) {
    StockPluginBase::prepareToPlay(sampleRate, maxBlock);
    env_ = 0.0f;
    lastGrDb_.store(0.0f, std::memory_order_relaxed);
}

void StockCompressorProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    const int n = buffer.getNumSamples();
    const int numCh = std::min(2, buffer.getNumChannels());
    if (n <= 0 || numCh <= 0) return;

    const float threshDb = thresh_->getActualValue();
    const float ratio = std::max(1.0f, ratio_->getActualValue());
    const float atkCoeff = std::exp(-1.0f / (std::max(0.1f, attackMs_->getActualValue()) * 0.001f * static_cast<float>(sampleRate_)));
    const float relCoeff = std::exp(-1.0f / (std::max(1.0f, releaseMs_->getActualValue()) * 0.001f * static_cast<float>(sampleRate_)));
    const float makeup = std::pow(10.0f, makeupDb_->getActualValue() / 20.0f);
    const float mix = std::clamp(mixPct_->getActualValue() * 0.01f, 0.0f, 1.0f);

    float* L = buffer.getWritePointer(0);
    float* R = (numCh > 1) ? buffer.getWritePointer(1) : nullptr;
    const bool hasSidechain = (buffer.getNumChannels() >= 4);
    const float* scL = hasSidechain ? buffer.getReadPointer(2) : nullptr;
    const float* scR = hasSidechain ? buffer.getReadPointer(3) : nullptr;
    float maxGr = 0.0f;

    for (int i = 0; i < n; ++i) {
        const float inL = L[i];
        const float inR = R ? R[i] : inL;
        const float detL = hasSidechain ? scL[i] : inL;
        const float detR = hasSidechain ? scR[i] : inR;
        const float det = std::max(std::abs(detL), std::abs(detR));

        if (det > env_) env_ = atkCoeff * env_ + (1.0f - atkCoeff) * det;
        else            env_ = relCoeff * env_ + (1.0f - relCoeff) * det;

        const float envDb = 20.0f * std::log10(std::max(1e-6f, env_));
        float grDb = 0.0f;
        if (envDb > threshDb) {
            const float over = envDb - threshDb;
            grDb = over - (over / ratio);
        }
        maxGr = std::max(maxGr, grDb);
        const float compGain = std::pow(10.0f, -grDb / 20.0f) * makeup;

        L[i] = inL * (1.0f - mix) + (inL * compGain) * mix;
        if (R) R[i] = inR * (1.0f - mix) + (inR * compGain) * mix;
    }
    lastGrDb_.store(maxGr, std::memory_order_relaxed);
}

// ============================================================================
// StockSaturatorProcessor
// ============================================================================
StockSaturatorProcessor::StockSaturatorProcessor() : StockPluginBase("stock:saturator", "Saturator") {
    driveDb_  = addFloatParam("drive", "Drive", "dB", 0.0f, 24.0f, 6.0f);
    toneHz_   = addFloatParam("tone", "Tone", "Hz", 800.0f, 16000.0f, 10000.0f, true);
    mixPct_   = addFloatParam("mix", "Mix", "%", 0.0f, 100.0f, 65.0f);
    outputDb_ = addFloatParam("output", "Output", "dB", -18.0f, 6.0f, 0.0f);
}

void StockSaturatorProcessor::prepareToPlay(double sampleRate, int maxBlock) {
    StockPluginBase::prepareToPlay(sampleRate, maxBlock);
    lpfState_ = { 0.0f, 0.0f };
}

void StockSaturatorProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    const int n = buffer.getNumSamples();
    const int numCh = std::min(2, buffer.getNumChannels());
    if (n <= 0 || numCh <= 0) return;

    const float drive = std::pow(10.0f, driveDb_->getActualValue() / 20.0f);
    const float outGain = std::pow(10.0f, outputDb_->getActualValue() / 20.0f);
    const float mix = std::clamp(mixPct_->getActualValue() * 0.01f, 0.0f, 1.0f);
    const float fc = std::clamp(toneHz_->getActualValue(), 200.0f, static_cast<float>(sampleRate_ * 0.45));
    const float alpha = 1.0f - std::exp(-2.0f * kPi * fc / static_cast<float>(sampleRate_));

    for (int ch = 0; ch < numCh; ++ch) {
        float* ptr = buffer.getWritePointer(ch);
        float z = lpfState_[static_cast<size_t>(ch)];
        for (int i = 0; i < n; ++i) {
            const float dry = ptr[i];
            const float sat = std::tanh(dry * drive) / std::max(1.0f, std::tanh(drive));
            z += alpha * (sat - z);
            ptr[i] = (dry * (1.0f - mix) + z * mix) * outGain;
        }
        lpfState_[static_cast<size_t>(ch)] = z;
    }
}

// ============================================================================
// ChorusFlangerProcessor (from cminiutti/Chorus-Flanger-Plugin)
// ============================================================================
ChorusFlangerProcessor::ChorusFlangerProcessor()
    : StockPluginBase("stock:chorus_flanger", "Chorus / Flanger") {
    mode_     = addFloatParam("mode", "Mode", "", 0.0f, 1.0f, 0.0f);
    rateHz_   = addFloatParam("rate", "Rate", "Hz", 0.1f, 20.0f, 0.8f, true);
    depth_    = addFloatParam("depth", "Depth", "", 0.0f, 1.0f, 0.5f);
    phaseDeg_ = addFloatParam("phase_offset", "Phase", "deg", 0.0f, 180.0f, 90.0f);
    feedback_ = addFloatParam("feedback", "Feedback", "", 0.0f, 0.95f, 0.35f);
    dryWet_   = addFloatParam("dry_wet", "Mix", "%", 0.0f, 100.0f, 50.0f);
}

juce::AudioProcessorEditor* ChorusFlangerProcessor::createEditor() {
    return new juce::GenericAudioProcessorEditor(*this);
}

void ChorusFlangerProcessor::prepareToPlay(double sampleRate, int maxBlock) {
    StockPluginBase::prepareToPlay(sampleRate, maxBlock);
    const size_t maxBuf = static_cast<size_t>(std::max(1024, static_cast<int>(sampleRate_ * 2.0)));
    delayBufL_.assign(maxBuf, 0.0f);
    delayBufR_.assign(maxBuf, 0.0f);
    writeHead_ = 0;
    lfoPhase_ = 0.0f;
    fbLeft_ = 0.0f;
    fbRight_ = 0.0f;
}

void ChorusFlangerProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    const int n = buffer.getNumSamples();
    const int numCh = std::min(2, buffer.getNumChannels());
    const int bufLen = static_cast<int>(delayBufL_.size());
    if (n <= 0 || numCh <= 0 || bufLen <= 4) return;

    const bool isFlanger = mode_->getActualValue() >= 0.5f;
    const float rate = std::clamp(rateHz_->getActualValue(), 0.05f, 20.0f);
    const float depth = std::clamp(depth_->getActualValue(), 0.0f, 1.0f);
    const float phaseOffsetRad = std::clamp(phaseDeg_->getActualValue(), 0.0f, 180.0f) * (kPi / 180.0f);
    const float feedback = std::clamp(feedback_->getActualValue(), 0.0f, 0.95f);
    const float wet = std::clamp(dryWet_->getActualValue() * 0.01f, 0.0f, 1.0f);

    const float minDelaySec = isFlanger ? 0.001f : 0.005f;
    const float maxDelaySec = isFlanger ? 0.005f : 0.030f;

    float* L = buffer.getWritePointer(0);
    float* R = (numCh > 1) ? buffer.getWritePointer(1) : nullptr;
    const float sr = static_cast<float>(sampleRate_);
    float lastL = 0.0f;
    float lastR = 0.0f;

    for (int i = 0; i < n; ++i) {
        const float inL = L[i];
        const float inR = R ? R[i] : inL;

        delayBufL_[static_cast<size_t>(writeHead_)] = std::tanh(inL + fbLeft_ * feedback);
        delayBufR_[static_cast<size_t>(writeHead_)] = std::tanh(inR + fbRight_ * feedback);

        const float angleL = 2.0f * kPi * lfoPhase_;
        const float angleR = angleL + phaseOffsetRad;
        const float lfoL = std::sin(angleL) * depth;
        const float lfoR = std::sin(angleR) * depth;
        lastL = lfoL;
        lastR = lfoR;

        const float delaySecL = minDelaySec + (lfoL * 0.5f + 0.5f) * (maxDelaySec - minDelaySec);
        const float delaySecR = minDelaySec + (lfoR * 0.5f + 0.5f) * (maxDelaySec - minDelaySec);

        auto readDelay = [bufLen, this](const std::vector<float>& buf, float delaySamples) -> float {
            float rh = static_cast<float>(writeHead_) - delaySamples;
            while (rh < 0.0f) rh += static_cast<float>(bufLen);
            while (rh >= static_cast<float>(bufLen)) rh -= static_cast<float>(bufLen);
            const int i0 = static_cast<int>(rh);
            const int i1 = (i0 + 1) % bufLen;
            const float frac = rh - static_cast<float>(i0);
            return buf[static_cast<size_t>(i0)] * (1.0f - frac) + buf[static_cast<size_t>(i1)] * frac;
        };

        const float delL = readDelay(delayBufL_, delaySecL * sr);
        const float delR = readDelay(delayBufR_, delaySecR * sr);
        fbLeft_ = delL;
        fbRight_ = delR;

        L[i] = inL * (1.0f - wet) + delL * wet;
        if (R) R[i] = inR * (1.0f - wet) + delR * wet;

        writeHead_ = (writeHead_ + 1) % bufLen;
        lfoPhase_ += rate / sr;
        if (lfoPhase_ >= 1.0f) lfoPhase_ -= 1.0f;
    }

    lastLfoL_.store(lastL, std::memory_order_relaxed);
    lastLfoR_.store(lastR, std::memory_order_relaxed);
}

// ============================================================================
// Stock Plugin Registry
// ============================================================================
std::vector<DiscoveredPluginInfo> getBuiltInStockPlugins() {
    auto makeInfo = [](const std::string& id, const std::string& name, const std::string& role, bool bundledDefault, bool isInst = false) {
        DiscoveredPluginInfo info;
        info.id = id;
        info.name = name;
        info.manufacturer = "AngelDaw Native";
        info.format = "Native";
        info.fileOrIdentifier = id;
        info.isInstrument = isInst;
        info.isBundledDefault = false;
        info.defaultRole = role;
        info.juceDesc.name = name;
        info.juceDesc.manufacturerName = info.manufacturer;
        info.juceDesc.pluginFormatName = "Native";
        info.juceDesc.category = isInst ? "Instruments" : "Utility";
        info.juceDesc.fileOrIdentifier = id;
        info.juceDesc.isInstrument = isInst;
        return info;
    };
    return {
        makeInfo("builtin:drum_rack", "Drum Rack", "drums", true, true)
    };
}

std::shared_ptr<juce::AudioPluginInstance> createStockPluginInstance(const std::string& pluginId) {
    if (pluginId == "stock:chorus_flanger") return std::make_shared<ChorusFlangerProcessor>();
    if (pluginId == "stock:eq") return std::make_shared<StockEqProcessor>();
    if (pluginId == "stock:compressor") return std::make_shared<StockCompressorProcessor>();
    if (pluginId == "stock:saturator") return std::make_shared<StockSaturatorProcessor>();
    return nullptr;
}

} // namespace angeldaw
