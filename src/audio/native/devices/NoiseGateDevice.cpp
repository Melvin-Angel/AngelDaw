#include "NoiseGateDevice.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

juce::AudioProcessorValueTreeState::ParameterLayout NoiseGateDevice::createLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"threshold", 1}, "Threshold",
        juce::NormalisableRange<float>(-80.0f, 0.0f, 0.1f), -38.0f,
        juce::AudioParameterFloatAttributes().withLabel("dB")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"return_db", 1}, "Return",
        juce::NormalisableRange<float>(0.0f, 24.0f, 0.1f), 4.0f,
        juce::AudioParameterFloatAttributes().withLabel("dB")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"floor_db", 1}, "Floor",
        juce::NormalisableRange<float>(-96.0f, 0.0f, 0.1f), -96.0f,
        juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction([](float v, int) {
                return (v <= -95.5f) ? juce::String("-inf dB") : (juce::String(v, 1) + " dB");
            })));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"attack_ms", 1}, "Attack",
        juce::NormalisableRange<float>(0.05f, 50.0f, 0.05f, 0.35f), 1.0f,
        juce::AudioParameterFloatAttributes().withLabel("ms")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"hold_ms", 1}, "Hold",
        juce::NormalisableRange<float>(0.0f, 500.0f, 0.5f, 0.4f), 40.0f,
        juce::AudioParameterFloatAttributes().withLabel("ms")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"release_ms", 1}, "Release",
        juce::NormalisableRange<float>(10.0f, 1500.0f, 0.5f, 0.4f), 120.0f,
        juce::AudioParameterFloatAttributes().withLabel("ms")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"lookahead_ms", 1}, "Lookahead",
        juce::NormalisableRange<float>(0.0f, 10.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("ms")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"sc_hpf_hz", 1}, "SC HPF",
        juce::NormalisableRange<float>(20.0f, 2000.0f, 1.0f, 0.4f), 85.0f,
        juce::AudioParameterFloatAttributes().withLabel("Hz")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"sc_lpf_hz", 1}, "SC LPF",
        juce::NormalisableRange<float>(500.0f, 20000.0f, 1.0f, 0.4f), 16000.0f,
        juce::AudioParameterFloatAttributes().withLabel("Hz")));

    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"sc_listen", 1}, "SC Listen", false));

    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"ext_sc", 1}, "Ext Sidechain", false));

    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"flip", 1}, "Flip", false));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"mix", 1}, "Mix",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 100.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"output_gain", 1}, "Output",
        juce::NormalisableRange<float>(-24.0f, 12.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("dB")));

    return layout;
}

NoiseGateDevice::NoiseGateDevice()
    : NativeDeviceBase(createLayout(), /*hasSidechainBus=*/true, /*useBaseMixAndOutput=*/false) {
    threshParam_ = registerSmoothedParam("threshold", 0.012);
    returnParam_ = registerSmoothedParam("return_db", 0.012);
    floorParam_ = registerSmoothedParam("floor_db", 0.012);
    attackParam_ = registerSmoothedParam("attack_ms", 0.012);
    holdParam_ = registerSmoothedParam("hold_ms", 0.012);
    releaseParam_ = registerSmoothedParam("release_ms", 0.012);

    for (auto& v : inputHistoryDb_) v.store(-96.0f, std::memory_order_relaxed);
    for (auto& v : gainHistoryDb_) v.store(0.0f, std::memory_order_relaxed);
}

void NoiseGateDevice::prepareNative(double sampleRate, int /*maxBlockSize*/) {
    const int maxLookahead = static_cast<int>(std::ceil(sampleRate * 0.012)) + 16;
    lookaheadCap_ = std::max(64, maxLookahead);
    lookaheadBufL_.assign(static_cast<size_t>(lookaheadCap_), 0.0f);
    lookaheadBufR_.assign(static_cast<size_t>(lookaheadCap_), 0.0f);
    lookaheadWritePos_ = 0;
    lastLookaheadSamples_ = -1;
    lastScHpfHz_ = -1.0f;
    lastScLpfHz_ = -1.0f;
    setExtraLatencySamples(0);
}

void NoiseGateDevice::resetNative() {
    std::fill(lookaheadBufL_.begin(), lookaheadBufL_.end(), 0.0f);
    std::fill(lookaheadBufR_.begin(), lookaheadBufR_.end(), 0.0f);
    lookaheadWritePos_ = 0;
    smoothedLookaheadSamples_ = 0.0f;
    scHpfL_.reset();
    scHpfR_.reset();
    scLpfL_.reset();
    scLpfR_.reset();
    peakEnv_ = 0.0f;
    rmsSq_ = 0.0f;
    gateState_ = GateState::Closed;
    holdSamplesRemaining_ = 0;
    gateGain_ = 0.0f;
    scListenSmooth_ = 0.0f;
    flipSmooth_ = 0.0f;
    mixSmooth_ = 1.0f;
    outGainSmooth_ = 1.0f;
    isGateOpen_.store(false, std::memory_order_relaxed);
    currentGrDb_.store(0.0f, std::memory_order_relaxed);
    currentInputDb_.store(-96.0f, std::memory_order_relaxed);
    for (auto& v : inputHistoryDb_) v.store(-96.0f, std::memory_order_relaxed);
    for (auto& v : gainHistoryDb_) v.store(0.0f, std::memory_order_relaxed);
    historyWriteIdx_.store(0, std::memory_order_relaxed);
    historySampleCounter_ = 0;
    historyPeakInDb_ = -96.0f;
    historyMinGainDb_ = 0.0f;
    setGainReductionDb(0.0f);
}

void NoiseGateDevice::processNativeBlock(juce::AudioBuffer<float>& buffer,
                                         juce::MidiBuffer& /*midiMessages*/,
                                         const MusicalContext& ctx) {
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    const int numCh = std::min(2, buffer.getNumChannels());
    if (numSamples <= 0 || numCh <= 0) return;

    const double sr = std::max(8000.0, ctx.sampleRate);

    const float lookaheadMs = std::clamp(getParamValue("lookahead_ms", 0.0f), 0.0f, 10.0f);
    const int lookaheadSamples = (lookaheadMs <= 0.001f)
        ? 0
        : std::clamp(static_cast<int>(std::lround(lookaheadMs * 0.001 * sr)), 0, std::max(0, lookaheadCap_ - 2));
    if (lookaheadSamples != lastLookaheadSamples_) {
        setExtraLatencySamples(lookaheadSamples);
        lastLookaheadSamples_ = lookaheadSamples;
    }

    const float scHpfHz = std::clamp(getParamValue("sc_hpf_hz", 85.0f), 20.0f, 2000.0f);
    if (std::abs(scHpfHz - lastScHpfHz_) > 0.25f) {
        scHpfL_.setHighpass(sr, scHpfHz);
        scHpfR_.setHighpass(sr, scHpfHz);
        lastScHpfHz_ = scHpfHz;
    }

    const float scLpfHz = std::clamp(getParamValue("sc_lpf_hz", 16000.0f), 500.0f, 20000.0f);
    if (std::abs(scLpfHz - lastScLpfHz_) > 1.0f) {
        scLpfL_.setLowpass(sr, scLpfHz);
        scLpfR_.setLowpass(sr, scLpfHz);
        lastScLpfHz_ = scLpfHz;
    }

    const bool scListen = getParamValue("sc_listen", 0.0f) > 0.5f;
    const bool extSc = getParamValue("ext_sc", 0.0f) > 0.5f;
    const bool flip = getParamValue("flip", 0.0f) > 0.5f;
    const float targetMix = std::clamp(getParamValue("mix", 100.0f) * 0.01f, 0.0f, 1.0f);
    const float targetOutGain = std::pow(10.0f, std::clamp(getParamValue("output_gain", 0.0f), -24.0f, 12.0f) / 20.0f);

    const auto* extBuf = extSc ? getExternalSidechainBuffer() : nullptr;
    const bool useExtSc = (extBuf != nullptr && extBuf->getNumChannels() > 0 && extBuf->getNumSamples() >= numSamples);
    const float* scInL = useExtSc ? extBuf->getReadPointer(0) : buffer.getReadPointer(0);
    const float* scInR = useExtSc
        ? (extBuf->getNumChannels() > 1 ? extBuf->getReadPointer(1) : scInL)
        : (numCh > 1 ? buffer.getReadPointer(1) : scInL);

    float* outL = buffer.getWritePointer(0);
    float* outR = (numCh > 1) ? buffer.getWritePointer(1) : nullptr;

    const float peakRelCoeff = 1.0f - std::exp(-1.0f / static_cast<float>(0.005 * sr)); // 5 ms peak release
    const float rmsAlpha = 1.0f - std::exp(-1.0f / static_cast<float>(0.003 * sr)); // 3 ms RMS
    const float lookaheadSmoothCoeff = 1.0f - std::exp(-1.0f / static_cast<float>(0.012 * sr));
    const float toggleSmoothCoeff = 1.0f - std::exp(-1.0f / static_cast<float>(0.010 * sr));
    const float mixOutSmoothCoeff = 1.0f - std::exp(-1.0f / static_cast<float>(0.012 * sr));
    const float targetLookaheadF = static_cast<float>(lookaheadSamples);
    const float targetScListen = scListen ? 1.0f : 0.0f;
    const float targetFlip = flip ? 1.0f : 0.0f;
    const int historyBucketSamples = std::max(64, static_cast<int>(sr * 0.025)); // ~40 Hz scroll

    float blockMaxInDb = -96.0f;
    float blockMaxGrDb = 0.0f;

    for (int i = 0; i < numSamples; ++i) {
        const float threshDb = threshParam_->getNext();
        const float returnDb = returnParam_->getNext();
        const float floorDb = floorParam_->getNext();
        const float attackMs = attackParam_->getNext();
        const float holdMs = holdParam_->getNext();
        const float releaseMs = releaseParam_->getNext();

        // 1. Sidechain band-conditioning (HPF + LPF)
        float sL = scInL[i];
        float sR = scInR[i];
        if (scHpfHz > 20.5f) {
            sL = scHpfL_.process(sL);
            sR = scHpfR_.process(sR);
        }
        if (scLpfHz < 19850.0f) {
            sL = scLpfL_.process(sL);
            sR = scLpfR_.process(sR);
        }

        // 2. Stereo-linked fast peak/RMS detector (0.5 * 5ms-peak + 0.5 * 3ms-RMS)
        const float instPeak = std::max(std::abs(sL), std::abs(sR));
        if (instPeak > peakEnv_) {
            peakEnv_ = instPeak;
        } else {
            peakEnv_ += peakRelCoeff * (instPeak - peakEnv_);
        }
        const float sq = 0.5f * (sL * sL + sR * sR);
        rmsSq_ += rmsAlpha * (sq - rmsSq_);
        const float rmsDet = std::sqrt(std::max(0.0f, rmsSq_));
        const float detLin = 0.5f * peakEnv_ + 0.5f * rmsDet;
        const float detDb = 20.0f * std::log10(std::max(detLin, 1e-6f));

        // 3. Schmitt-trigger hysteresis state machine
        const float openThreshDb = threshDb;
        const float closeThreshDb = threshDb - returnDb;
        if (gateState_ == GateState::Closed) {
            if (detDb >= openThreshDb) {
                gateState_ = GateState::Open;
            }
        } else if (gateState_ == GateState::Open) {
            if (detDb < closeThreshDb) {
                const int holdSmp = static_cast<int>(std::lround(std::max(0.0f, holdMs) * 0.001 * sr));
                if (holdSmp > 0) {
                    gateState_ = GateState::Hold;
                    holdSamplesRemaining_ = holdSmp;
                } else {
                    gateState_ = GateState::Closed;
                }
            }
        } else { // GateState::Hold
            if (detDb >= openThreshDb) {
                gateState_ = GateState::Open;
            } else {
                --holdSamplesRemaining_;
                if (holdSamplesRemaining_ <= 0) {
                    gateState_ = GateState::Closed;
                }
            }
        }

        // 4. Floor, Flip, and exponential attack/release gain smoothing
        const float floorLin = (floorDb <= -95.5f) ? 0.0f : std::pow(10.0f, floorDb / 20.0f);
        const bool isOpenOrHold = (gateState_ != GateState::Closed);
        flipSmooth_ += toggleSmoothCoeff * (targetFlip - flipSmooth_);

        const float normalTarget = isOpenOrHold ? 1.0f : floorLin;
        const float flippedTarget = isOpenOrHold ? floorLin : 1.0f;
        const float targetGain = normalTarget + flipSmooth_ * (flippedTarget - normalTarget);

        const float attCoeff = 1.0f - std::exp(-1.0f / static_cast<float>(std::max(0.00005, attackMs * 0.001) * sr));
        const float relCoeff = 1.0f - std::exp(-1.0f / static_cast<float>(std::max(0.010, releaseMs * 0.001) * sr));
        const float envCoeff = (targetGain > gateGain_) ? attCoeff : relCoeff;
        gateGain_ += envCoeff * (targetGain - gateGain_);

        // 5. Optional click-free fractional lookahead delay on main audio path
        float dryL = outL[i];
        float dryR = outR ? outR[i] : dryL;
        smoothedLookaheadSamples_ += lookaheadSmoothCoeff * (targetLookaheadF - smoothedLookaheadSamples_);
        if (lookaheadCap_ > 2 && (smoothedLookaheadSamples_ > 0.01f || lookaheadSamples > 0)) {
            lookaheadBufL_[static_cast<size_t>(lookaheadWritePos_)] = dryL;
            lookaheadBufR_[static_cast<size_t>(lookaheadWritePos_)] = dryR;
            const float clampedDelay = std::clamp(smoothedLookaheadSamples_, 0.0f, static_cast<float>(lookaheadCap_ - 2));
            const int d0 = static_cast<int>(clampedDelay);
            const float frac = clampedDelay - static_cast<float>(d0);
            int r0 = lookaheadWritePos_ - d0;
            if (r0 < 0) r0 += lookaheadCap_;
            int r1 = r0 - 1;
            if (r1 < 0) r1 += lookaheadCap_;
            dryL = lookaheadBufL_[static_cast<size_t>(r0)] + frac * (lookaheadBufL_[static_cast<size_t>(r1)] - lookaheadBufL_[static_cast<size_t>(r0)]);
            dryR = lookaheadBufR_[static_cast<size_t>(r0)] + frac * (lookaheadBufR_[static_cast<size_t>(r1)] - lookaheadBufR_[static_cast<size_t>(r0)]);
            lookaheadWritePos_ = (lookaheadWritePos_ + 1) % lookaheadCap_;
        }

        // 6. Mix, Output Gain, and SC Listen crossfade
        mixSmooth_ += mixOutSmoothCoeff * (targetMix - mixSmooth_);
        outGainSmooth_ += mixOutSmoothCoeff * (targetOutGain - outGainSmooth_);
        scListenSmooth_ += toggleSmoothCoeff * (targetScListen - scListenSmooth_);

        const float effGain = 1.0f + mixSmooth_ * (gateGain_ - 1.0f);
        float yL = (dryL * effGain) * outGainSmooth_;
        float yR = (dryR * effGain) * outGainSmooth_;

        if (scListenSmooth_ > 1e-4f) {
            yL = yL + scListenSmooth_ * (sL - yL);
            yR = yR + scListenSmooth_ * (sR - yR);
        }

        outL[i] = std::isfinite(yL) ? yL : 0.0f;
        if (outR) outR[i] = std::isfinite(yR) ? yR : 0.0f;

        // 7. Rolling UI history buckets
        const float gainDb = 20.0f * std::log10(std::max(gateGain_, 1e-5f));
        const float grDb = std::max(0.0f, -gainDb);
        blockMaxInDb = std::max(blockMaxInDb, detDb);
        blockMaxGrDb = std::max(blockMaxGrDb, grDb);

        historyPeakInDb_ = std::max(historyPeakInDb_, detDb);
        historyMinGainDb_ = std::min(historyMinGainDb_, gainDb);
        ++historySampleCounter_;
        if (historySampleCounter_ >= historyBucketSamples) {
            const int wIdx = historyWriteIdx_.load(std::memory_order_relaxed);
            inputHistoryDb_[static_cast<size_t>(wIdx & (kHistorySize - 1))].store(
                std::clamp(historyPeakInDb_, -96.0f, 0.0f), std::memory_order_relaxed);
            gainHistoryDb_[static_cast<size_t>(wIdx & (kHistorySize - 1))].store(
                std::clamp(historyMinGainDb_, -96.0f, 0.0f), std::memory_order_relaxed);
            historyWriteIdx_.store((wIdx + 1) & (kHistorySize - 1), std::memory_order_release);
            historySampleCounter_ = 0;
            historyPeakInDb_ = -96.0f;
            historyMinGainDb_ = 0.0f;
        }
    }

    isGateOpen_.store(gateState_ != GateState::Closed, std::memory_order_relaxed);
    currentInputDb_.store(std::clamp(blockMaxInDb, -96.0f, 0.0f), std::memory_order_relaxed);
    currentGrDb_.store(std::min(96.0f, blockMaxGrDb), std::memory_order_relaxed);
    setGainReductionDb(std::min(96.0f, blockMaxGrDb));
}

std::vector<NativeDeviceBase::FactoryPreset> NoiseGateDevice::getFactoryPresets() const {
    return {
        {"Vocal Tracking (Zero Lat)", {
            {"threshold", -38.0f}, {"return_db", 5.0f}, {"floor_db", -18.0f},
            {"attack_ms", 0.8f}, {"hold_ms", 55.0f}, {"release_ms", 140.0f},
            {"lookahead_ms", 0.0f}, {"sc_hpf_hz", 90.0f}, {"sc_lpf_hz", 14000.0f},
            {"sc_listen", 0.0f}, {"ext_sc", 0.0f}, {"flip", 0.0f},
            {"mix", 100.0f}, {"output_gain", 0.0f}
        }},
        {"Hard Vocal Silence", {
            {"threshold", -34.0f}, {"return_db", 6.0f}, {"floor_db", -96.0f},
            {"attack_ms", 1.0f}, {"hold_ms", 65.0f}, {"release_ms", 160.0f},
            {"lookahead_ms", 2.0f}, {"sc_hpf_hz", 100.0f}, {"sc_lpf_hz", 12000.0f},
            {"sc_listen", 0.0f}, {"ext_sc", 0.0f}, {"flip", 0.0f},
            {"mix", 100.0f}, {"output_gain", 0.0f}
        }},
        {"Gentle Breath Expander", {
            {"threshold", -42.0f}, {"return_db", 4.0f}, {"floor_db", -12.0f},
            {"attack_ms", 2.0f}, {"hold_ms", 40.0f}, {"release_ms", 200.0f},
            {"lookahead_ms", 1.5f}, {"sc_hpf_hz", 80.0f}, {"sc_lpf_hz", 16000.0f},
            {"sc_listen", 0.0f}, {"ext_sc", 0.0f}, {"flip", 0.0f},
            {"mix", 100.0f}, {"output_gain", 0.0f}
        }},
        {"Tight Snare Gate", {
            {"threshold", -22.0f}, {"return_db", 8.0f}, {"floor_db", -36.0f},
            {"attack_ms", 0.2f}, {"hold_ms", 35.0f}, {"release_ms", 95.0f},
            {"lookahead_ms", 2.5f}, {"sc_hpf_hz", 140.0f}, {"sc_lpf_hz", 8000.0f},
            {"sc_listen", 0.0f}, {"ext_sc", 0.0f}, {"flip", 0.0f},
            {"mix", 100.0f}, {"output_gain", 0.0f}
        }},
        {"Kick Bleed Cleaner", {
            {"threshold", -20.0f}, {"return_db", 6.0f}, {"floor_db", -48.0f},
            {"attack_ms", 0.15f}, {"hold_ms", 50.0f}, {"release_ms", 110.0f},
            {"lookahead_ms", 2.0f}, {"sc_hpf_hz", 35.0f}, {"sc_lpf_hz", 350.0f},
            {"sc_listen", 0.0f}, {"ext_sc", 0.0f}, {"flip", 0.0f},
            {"mix", 100.0f}, {"output_gain", 0.0f}
        }},
        {"Rhythmic Sidechain Chopper", {
            {"threshold", -26.0f}, {"return_db", 3.0f}, {"floor_db", -96.0f},
            {"attack_ms", 0.5f}, {"hold_ms", 15.0f}, {"release_ms", 60.0f},
            {"lookahead_ms", 0.0f}, {"sc_hpf_hz", 40.0f}, {"sc_lpf_hz", 18000.0f},
            {"sc_listen", 0.0f}, {"ext_sc", 1.0f}, {"flip", 0.0f},
            {"mix", 100.0f}, {"output_gain", 0.0f}
        }}
    };
}

} // namespace angeldaw
