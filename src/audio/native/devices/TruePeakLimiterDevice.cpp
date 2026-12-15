#include "TruePeakLimiterDevice.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

void TruePeakLimiterDevice::KWeightBiquad::setHighShelf(double sr, float freqHz, float q, float gainDb) noexcept {
    const double fs = std::max(8000.0, sr);
    const double fc = std::clamp(static_cast<double>(freqHz), 20.0, 0.45 * fs);
    const double A = std::pow(10.0, static_cast<double>(gainDb) / 40.0);
    const double w0 = 2.0 * 3.14159265358979323846 * fc / fs;
    const double cosW = std::cos(w0);
    const double sinW = std::sin(w0);
    const double alpha = sinW / (2.0 * std::max(0.1, static_cast<double>(q)));
    const double sqA2 = 2.0 * std::sqrt(A) * alpha;
    const double a0 = (A + 1.0) - (A - 1.0) * cosW + sqA2;
    b0 = static_cast<float>((A * ((A + 1.0) + (A - 1.0) * cosW + sqA2)) / a0);
    b1 = static_cast<float>((-2.0 * A * ((A - 1.0) + (A + 1.0) * cosW)) / a0);
    b2 = static_cast<float>((A * ((A + 1.0) + (A - 1.0) * cosW - sqA2)) / a0);
    a1 = static_cast<float>((2.0 * ((A - 1.0) - (A + 1.0) * cosW)) / a0);
    a2 = static_cast<float>(((A + 1.0) - (A - 1.0) * cosW - sqA2) / a0);
}

void TruePeakLimiterDevice::KWeightBiquad::setHighPass(double sr, float freqHz, float q) noexcept {
    const double fs = std::max(8000.0, sr);
    const double fc = std::clamp(static_cast<double>(freqHz), 10.0, 0.45 * fs);
    const double w0 = 2.0 * 3.14159265358979323846 * fc / fs;
    const double cosW = std::cos(w0);
    const double sinW = std::sin(w0);
    const double alpha = sinW / (2.0 * std::max(0.1, static_cast<double>(q)));
    const double invA0 = 1.0 / (1.0 + alpha);
    b0 = static_cast<float>(((1.0 + cosW) * 0.5) * invA0);
    b1 = static_cast<float>(-(1.0 + cosW) * invA0);
    b2 = b0;
    a1 = static_cast<float>((-2.0 * cosW) * invA0);
    a2 = static_cast<float>((1.0 - alpha) * invA0);
}

juce::AudioProcessorValueTreeState::ParameterLayout TruePeakLimiterDevice::createLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"gain", 1}, "Gain",
        juce::NormalisableRange<float>(0.0f, 24.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("dB")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"ceiling", 1}, "Ceiling",
        juce::NormalisableRange<float>(-6.0f, 0.0f, 0.05f), -0.3f,
        juce::AudioParameterFloatAttributes().withLabel("dBTP")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"release", 1}, "Release",
        juce::NormalisableRange<float>(10.0f, 500.0f, 1.0f, 0.5f), 100.0f,
        juce::AudioParameterFloatAttributes().withLabel("ms")));

    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"auto_release", 1}, "Auto Release", true));

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"mode", 1}, "Mode",
        juce::StringArray{"Transparent", "Punchy", "Clip-Limit"}, 0));

    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"true_peak_4x", 1}, "True Peak 4x", true));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"lookahead", 1}, "Lookahead",
        juce::NormalisableRange<float>(1.0f, 10.0f, 0.1f), 4.0f,
        juce::AudioParameterFloatAttributes().withLabel("ms")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"stereo_link", 1}, "Stereo Link",
        juce::NormalisableRange<float>(0.0f, 100.0f, 1.0f), 100.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"delta", 1}, "Delta", false));

    return layout;
}

TruePeakLimiterDevice::TruePeakLimiterDevice()
    : NativeDeviceBase(createLayout(), /*hasSidechainBus=*/false, /*useBaseMixAndOutput=*/false) {
    gainParam_ = registerSmoothedParam("gain", 0.015);
    ceilingParam_ = registerSmoothedParam("ceiling", 0.015);
    releaseParam_ = registerSmoothedParam("release", 0.015);
    stereoLinkParam_ = registerSmoothedParam("stereo_link", 0.015);
    setOversamplingMode(OversamplingMode::x4);
}

void TruePeakLimiterDevice::prepareNative(double sampleRate, int /*maxBlockSize*/) {
    // Pre-allocate for up to 11 ms at 4x oversampled rate
    const int cap = static_cast<int>(std::ceil(sampleRate * 4.0 * 0.012)) + 32;
    delayCap_ = std::max(256, cap);
    delayL_.assign(static_cast<size_t>(delayCap_), 0.0f);
    delayR_.assign(static_cast<size_t>(delayCap_), 0.0f);

    dequeIdxL_.assign(static_cast<size_t>(delayCap_), 0);
    dequeValL_.assign(static_cast<size_t>(delayCap_), 0.0f);
    dequeIdxR_.assign(static_cast<size_t>(delayCap_), 0);
    dequeValR_.assign(static_cast<size_t>(delayCap_), 0.0f);

    lastLookaheadBaseSamples_ = -1;
    lastKWeightSr_ = 0.0;
    lastTp4x_ = getParamValue("true_peak_4x", 1.0f) > 0.5f;
    setOversamplingMode(lastTp4x_ ? OversamplingMode::x4 : OversamplingMode::Off);
}

void TruePeakLimiterDevice::resetNative() {
    std::fill(delayL_.begin(), delayL_.end(), 0.0f);
    std::fill(delayR_.begin(), delayR_.end(), 0.0f);
    delayWritePos_ = 0;
    dequeHeadL_ = dequeTailL_ = 0;
    dequeHeadR_ = dequeTailR_ = 0;
    sampleCounter_ = 0;
    gainEnvFastL_ = gainEnvSlowL_ = 1.0f;
    gainEnvFastR_ = gainEnvSlowR_ = 1.0f;
    autoRelHold_ = 0.0f;
    kShelfL_.reset(); kShelfR_.reset();
    kHpfL_.reset(); kHpfR_.reset();
    lufsMeanSq_ = 0.0f;
    smoothedLookaheadSamples_ = 0.0f;
    grHistory_.fill(0.0f);
    grHistoryWritePos_.store(0, std::memory_order_relaxed);
    shortTermLufs_.store(-60.0f, std::memory_order_relaxed);
    truePeakDbtp_.store(-90.0f, std::memory_order_relaxed);
    currentGrDb_.store(0.0f, std::memory_order_relaxed);
    setGainReductionDb(0.0f);
}

int TruePeakLimiterDevice::copyGrHistory(float* dst, int maxCount) const noexcept {
    if (!dst || maxCount <= 0) return 0;
    const int count = std::min(maxCount, kGrHistorySize);
    const int w = grHistoryWritePos_.load(std::memory_order_acquire);
    const int start = (w - count + kGrHistorySize) % kGrHistorySize;
    for (int i = 0; i < count; ++i) {
        dst[i] = grHistory_[static_cast<size_t>((start + i) % kGrHistorySize)];
    }
    return count;
}

void TruePeakLimiterDevice::processNativeBlock(juce::AudioBuffer<float>& buffer,
                                               juce::MidiBuffer& /*midiMessages*/,
                                               const MusicalContext& ctx) {
    const int numSamples = buffer.getNumSamples();
    const int numCh = std::min(2, buffer.getNumChannels());
    if (numSamples <= 0 || numCh <= 0 || delayCap_ <= 0) return;

    const bool tp4x = getParamValue("true_peak_4x", 1.0f) > 0.5f;
    if (tp4x != lastTp4x_) {
        lastTp4x_ = tp4x;
        setOversamplingMode(tp4x ? OversamplingMode::x4 : OversamplingMode::Off);
    }

    const double sr = std::max(8000.0, ctx.sampleRate);
    const double baseSr = std::max(8000.0, getPreparedSampleRate());
    const float lookaheadMs = std::clamp(getParamValue("lookahead", 4.0f), 1.0f, 10.0f);

    const int lookaheadBaseSamples = std::max(1, static_cast<int>(std::lround(lookaheadMs * 0.001 * baseSr)));
    if (lookaheadBaseSamples != lastLookaheadBaseSamples_) {
        setExtraLatencySamples(lookaheadBaseSamples);
        lastLookaheadBaseSamples_ = lookaheadBaseSamples;
    }

    const int lookaheadSamples = std::clamp(
        static_cast<int>(std::lround(lookaheadMs * 0.001 * sr)),
        1,
        delayCap_ - 2);
    if (smoothedLookaheadSamples_ <= 0.5f) {
        smoothedLookaheadSamples_ = static_cast<float>(lookaheadSamples);
    }

    // Update ITU-R BS.1770-4 K-Weighting filters when effective SR changes
    if (std::abs(sr - lastKWeightSr_) > 1.0) {
        lastKWeightSr_ = sr;
        kShelfL_.setHighShelf(sr, 1681.97f, 0.707175f, 4.0f);
        kShelfR_.setHighShelf(sr, 1681.97f, 0.707175f, 4.0f);
        kHpfL_.setHighPass(sr, 38.135f, 0.500327f);
        kHpfR_.setHighPass(sr, 38.135f, 0.500327f);
        kShelfL_.reset(); kShelfR_.reset();
        kHpfL_.reset(); kHpfR_.reset();
    }

    const bool autoRel = getParamValue("auto_release", 1.0f) > 0.5f;
    const bool delta = getParamValue("delta", 0.0f) > 0.5f;
    const int modeInt = std::clamp(static_cast<int>(std::lround(getParamValue("mode", 0.0f))), 0, 2);
    const auto mode = static_cast<LimiterMode>(modeInt);

    // Attack reaches ~98% within lookahead window
    const float attCoeff = 1.0f - std::exp(-4.0f / static_cast<float>(std::max(1, lookaheadSamples)));
    const float stage1RelMs = (mode == LimiterMode::Punchy) ? 6.0f : 14.0f;
    const float fastRelCoeff = 1.0f - std::exp(-1.0f / static_cast<float>(stage1RelMs * 0.001 * sr));
    const float lufsAlpha = 1.0f - std::exp(-1.0f / static_cast<float>(3.0 * sr)); // 3s short-term LUFS
    const float autoHoldCoeff = 1.0f - std::exp(-1.0f / static_cast<float>(0.15 * sr));
    const float lookaheadSmoothCoeff = 1.0f - std::exp(-1.0f / static_cast<float>(0.015 * sr));
    const float targetLookaheadF = static_cast<float>(lookaheadSamples);

    float* chL = buffer.getWritePointer(0);
    float* chR = (numCh > 1) ? buffer.getWritePointer(1) : nullptr;

    float blockMaxGrDb = 0.0f;
    float blockMaxOutPeak = 0.0f;

    auto pushDeque = [this, lookaheadSamples](std::vector<int64_t>& idxQ, std::vector<float>& valQ,
                                              int& head, int& tail, float val) noexcept -> float {
        const int64_t minValid = sampleCounter_ - static_cast<int64_t>(lookaheadSamples);
        while (head != tail && idxQ[static_cast<size_t>(head)] < minValid) {
            head = (head + 1) % delayCap_;
        }
        while (head != tail) {
            const int prev = (tail - 1 + delayCap_) % delayCap_;
            if (valQ[static_cast<size_t>(prev)] <= val) {
                tail = prev;
            } else {
                break;
            }
        }
        idxQ[static_cast<size_t>(tail)] = sampleCounter_;
        valQ[static_cast<size_t>(tail)] = val;
        tail = (tail + 1) % delayCap_;
        return valQ[static_cast<size_t>(head)];
    };

    for (int i = 0; i < numSamples; ++i) {
        const float driveLin = std::pow(10.0f, gainParam_->getNext() / 20.0f);
        const float ceilingDb = std::clamp(ceilingParam_->getNext(), -6.0f, 0.0f);
        const float ceilingLin = std::pow(10.0f, ceilingDb / 20.0f);
        const float safeCeiling = ceilingLin * 0.990f; // -0.087 dB guard against 4x polyphase downsampling ripple
        const float releaseMs = std::clamp(releaseParam_->getNext(), 10.0f, 500.0f);
        const float link = std::clamp(stereoLinkParam_->getNext() * 0.01f, 0.0f, 1.0f);

        float inL = chL[i] * driveLin;
        float inR = (chR ? chR[i] : chL[i]) * driveLin;

        if (mode == LimiterMode::ClipLimit) {
            // Soft saturation stage before lookahead limiter
            inL = safeCeiling * std::tanh(inL / safeCeiling);
            inR = safeCeiling * std::tanh(inR / safeCeiling);
        }

        // Write driven input to lookahead delay & read with click-free fractional interpolation
        delayL_[static_cast<size_t>(delayWritePos_)] = inL;
        delayR_[static_cast<size_t>(delayWritePos_)] = inR;

        smoothedLookaheadSamples_ += lookaheadSmoothCoeff * (targetLookaheadF - smoothedLookaheadSamples_);
        const float clampedDelay = std::clamp(smoothedLookaheadSamples_, 1.0f, static_cast<float>(delayCap_ - 2));
        const int d0 = static_cast<int>(clampedDelay);
        const float frac = clampedDelay - static_cast<float>(d0);
        int r0 = delayWritePos_ - d0;
        if (r0 < 0) r0 += delayCap_;
        int r1 = r0 - 1;
        if (r1 < 0) r1 += delayCap_;
        const float delL = delayL_[static_cast<size_t>(r0)] + frac * (delayL_[static_cast<size_t>(r1)] - delayL_[static_cast<size_t>(r0)]);
        const float delR = delayR_[static_cast<size_t>(r0)] + frac * (delayR_[static_cast<size_t>(r1)] - delayR_[static_cast<size_t>(r0)]);
        delayWritePos_ = (delayWritePos_ + 1) % delayCap_;

        // Sliding window future peak over lookahead
        const float winPeakL = pushDeque(dequeIdxL_, dequeValL_, dequeHeadL_, dequeTailL_, std::abs(inL));
        const float winPeakR = pushDeque(dequeIdxR_, dequeValR_, dequeHeadR_, dequeTailR_, std::abs(inR));
        ++sampleCounter_;

        const float maxPeak = std::max(winPeakL, winPeakR);
        const float detPeakL = winPeakL + link * (maxPeak - winPeakL);
        const float detPeakR = winPeakR + link * (maxPeak - winPeakR);

        const float reqGainL = (detPeakL > safeCeiling) ? (safeCeiling / detPeakL) : 1.0f;
        const float reqGainR = (detPeakR > safeCeiling) ? (safeCeiling / detPeakR) : 1.0f;

        // Auto-release adapts stage-2 release speed based on sustained GR
        const float minReq = std::min(reqGainL, reqGainR);
        autoRelHold_ += autoHoldCoeff * ((1.0f - minReq) - autoRelHold_);
        const float effRelMs = autoRel
            ? std::clamp(releaseMs * (0.45f + 1.4f * autoRelHold_), 10.0f, 650.0f)
            : releaseMs;
        const float slowRelCoeff = 1.0f - std::exp(-1.0f / static_cast<float>(effRelMs * 0.001 * sr));

        auto updateEnv = [attCoeff, fastRelCoeff, slowRelCoeff](float req, float& envFast, float& envSlow) noexcept -> float {
            if (req < envFast) {
                envFast += attCoeff * (req - envFast);
            } else {
                envFast += fastRelCoeff * (req - envFast);
            }
            if (req < envSlow) {
                envSlow += attCoeff * (req - envSlow);
            } else {
                envSlow += slowRelCoeff * (req - envSlow);
            }
            return std::min(envFast, envSlow);
        };

        const float gL = updateEnv(reqGainL, gainEnvFastL_, gainEnvSlowL_);
        const float gR = updateEnv(reqGainR, gainEnvFastR_, gainEnvSlowR_);

        const float grDb = -20.0f * std::log10(std::clamp(std::min(gL, gR), 1e-4f, 1.0f));
        blockMaxGrDb = std::max(blockMaxGrDb, grDb);

        float limL = delL * gL;
        float limR = delR * gR;

        // Final brickwall safety clamp so 4x True-Peak and downsampled output NEVER exceed Ceiling
        limL = std::clamp(limL, -safeCeiling, safeCeiling);
        limR = std::clamp(limR, -safeCeiling, safeCeiling);

        blockMaxOutPeak = std::max({blockMaxOutPeak, std::abs(limL), std::abs(limR)});

        // ITU-R BS.1770-4 K-weighted Short-term LUFS accumulation (metering sidechain only)
        const float kL = kHpfL_.process(kShelfL_.process(limL));
        const float kR = kHpfR_.process(kShelfR_.process(limR));
        const float sq = 0.5f * (kL * kL + kR * kR);
        lufsMeanSq_ += lufsAlpha * (sq - lufsMeanSq_);

        if (delta) {
            chL[i] = std::clamp(delL - limL, -1.0f, 1.0f);
            if (chR) chR[i] = std::clamp(delR - limR, -1.0f, 1.0f);
        } else {
            chL[i] = limL;
            if (chR) chR[i] = limR;
        }
    }

    const float lufs = -0.691f + 10.0f * std::log10(std::max(lufsMeanSq_, 1e-9f));
    const float dbtp = 20.0f * std::log10(std::max(blockMaxOutPeak, 1e-6f));

    shortTermLufs_.store(std::clamp(lufs, -70.0f, 0.0f), std::memory_order_relaxed);
    truePeakDbtp_.store(std::clamp(dbtp, -90.0f, 3.0f), std::memory_order_relaxed);
    currentGrDb_.store(blockMaxGrDb, std::memory_order_relaxed);
    setGainReductionDb(blockMaxGrDb);

    const int hPos = grHistoryWritePos_.load(std::memory_order_relaxed);
    grHistory_[static_cast<size_t>(hPos)] = blockMaxGrDb;
    grHistoryWritePos_.store((hPos + 1) % kGrHistorySize, std::memory_order_release);
}

std::vector<NativeDeviceBase::FactoryPreset> TruePeakLimiterDevice::getFactoryPresets() const {
    return {
        {"Master Bus Safety", {
            {"gain", 2.0f}, {"ceiling", -0.3f}, {"release", 120.0f}, {"auto_release", 1.0f},
            {"mode", 0.0f}, {"true_peak_4x", 1.0f}, {"lookahead", 4.0f}, {"stereo_link", 100.0f},
            {"delta", 0.0f}
        }},
        {"Trap Loud -1.0 dBTP", {
            {"gain", 7.5f}, {"ceiling", -1.0f}, {"release", 60.0f}, {"auto_release", 1.0f},
            {"mode", 1.0f}, {"true_peak_4x", 1.0f}, {"lookahead", 3.0f}, {"stereo_link", 90.0f},
            {"delta", 0.0f}
        }},
        {"Streaming Clean -1.0 dBTP", {
            {"gain", 3.5f}, {"ceiling", -1.0f}, {"release", 140.0f}, {"auto_release", 1.0f},
            {"mode", 0.0f}, {"true_peak_4x", 1.0f}, {"lookahead", 5.0f}, {"stereo_link", 100.0f},
            {"delta", 0.0f}
        }},
        {"Drum Bus Clipper", {
            {"gain", 6.0f}, {"ceiling", -0.5f}, {"release", 45.0f}, {"auto_release", 0.0f},
            {"mode", 2.0f}, {"true_peak_4x", 1.0f}, {"lookahead", 2.0f}, {"stereo_link", 75.0f},
            {"delta", 0.0f}
        }},
        {"Broadcast Brickwall", {
            {"gain", 1.5f}, {"ceiling", -1.0f}, {"release", 180.0f}, {"auto_release", 1.0f},
            {"mode", 0.0f}, {"true_peak_4x", 1.0f}, {"lookahead", 6.0f}, {"stereo_link", 100.0f},
            {"delta", 0.0f}
        }}
    };
}

} // namespace angeldaw
