#include "HalfTimeDevice.h"
#include "../../../ui/theme/AngelDawLookAndFeel.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr float kButterworthQ = 0.7071067811865476f;

inline float hermite4(float x, float y0, float y1, float y2, float y3) noexcept {
    const float c0 = y1;
    const float c1 = 0.5f * (y2 - y0);
    const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
    const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
    return ((c3 * x + c2) * x + c1) * x + c0;
}
} // namespace

HalfTimeDevice::HalfTimeDevice()
    : NativeDeviceBase(createParameterLayout(), false, true) {
    smoothMsParam_  = registerSmoothedParam("smooth", 0.015);
    fadeInParam_    = registerSmoothedParam("fade_in", 0.015);
    fadeOutParam_   = registerSmoothedParam("fade_out", 0.015);
    lowSplitParam_  = registerSmoothedParam("low_split", 0.020);
    highSplitParam_ = registerSmoothedParam("high_split", 0.020);
}

juce::Colour HalfTimeDevice::getAccentColour() const {
    return Palette::accentAmber;
}

juce::AudioProcessorValueTreeState::ParameterLayout HalfTimeDevice::createParameterLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"loop", 1}, "Loop",
        juce::StringArray{"1/16", "1/8", "1/4", "1/2", "1 Bar", "2 Bar", "4 Bar"}, 4));

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"mode", 1}, "Mode",
        juce::StringArray{"2x", "1.5x", "4x"}, 0));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"smooth", 1}, "Smooth",
        juce::NormalisableRange<float>(2.0f, 100.0f, 0.1f, 0.6f), 20.0f,
        juce::AudioParameterFloatAttributes().withLabel("ms")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"fade_in", 1}, "Fade In",
        juce::NormalisableRange<float>(0.0f, 50.0f, 0.1f), 5.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"fade_out", 1}, "Fade Out",
        juce::NormalisableRange<float>(0.0f, 50.0f, 0.1f), 5.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    juce::NormalisableRange<float> lowRange(
        20.0f, 2000.0f,
        [](float s, float e, float v) { return s * std::pow(e / s, v); },
        [](float s, float e, float v) { return std::log(std::max(v, s) / s) / std::log(e / s); },
        [](float, float, float v) { return std::round(v * 10.0f) * 0.1f; });
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"low_split", 1}, "Low Split",
        lowRange, 20.0f,
        juce::AudioParameterFloatAttributes().withLabel("Hz")));

    juce::NormalisableRange<float> highRange(
        1000.0f, 20000.0f,
        [](float s, float e, float v) { return s * std::pow(e / s, v); },
        [](float s, float e, float v) { return std::log(std::max(v, s) / s) / std::log(e / s); },
        [](float, float, float v) { return std::round(v); });
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"high_split", 1}, "High Split",
        highRange, 20000.0f,
        juce::AudioParameterFloatAttributes().withLabel("Hz")));

    addStandardMixOutputParams(layout, 100.0f, 0.0f);
    return layout;
}

std::vector<NativeDeviceBase::FactoryPreset> HalfTimeDevice::getFactoryPresets() const {
    return {
        {"Classic Half-Time", {
            {"loop", 4.0f}, {"mode", 0.0f}, {"smooth", 20.0f},
            {"fade_in", 5.0f}, {"fade_out", 5.0f},
            {"low_split", 20.0f}, {"high_split", 20000.0f},
            {"mix", 100.0f}, {"output_gain", 0.0f}
        }},
        {"Trap Top-End", {
            {"loop", 3.0f}, {"mode", 0.0f}, {"smooth", 15.0f},
            {"fade_in", 4.0f}, {"fade_out", 4.0f},
            {"low_split", 450.0f}, {"high_split", 16000.0f},
            {"mix", 100.0f}, {"output_gain", 0.0f}
        }},
        {"Subtle Fifth", {
            {"loop", 4.0f}, {"mode", 1.0f}, {"smooth", 30.0f},
            {"fade_in", 8.0f}, {"fade_out", 8.0f},
            {"low_split", 120.0f}, {"high_split", 12000.0f},
            {"mix", 65.0f}, {"output_gain", 0.0f}
        }},
        {"Deep Chop 4x", {
            {"loop", 2.0f}, {"mode", 2.0f}, {"smooth", 12.0f},
            {"fade_in", 3.0f}, {"fade_out", 5.0f},
            {"low_split", 80.0f}, {"high_split", 14000.0f},
            {"mix", 100.0f}, {"output_gain", 0.0f}
        }},
        {"Ambient Wash", {
            {"loop", 5.0f}, {"mode", 0.0f}, {"smooth", 75.0f},
            {"fade_in", 20.0f}, {"fade_out", 20.0f},
            {"low_split", 200.0f}, {"high_split", 8000.0f},
            {"mix", 55.0f}, {"output_gain", 0.0f}
        }},
        {"Stutter Gate 1/8", {
            {"loop", 1.0f}, {"mode", 0.0f}, {"smooth", 6.0f},
            {"fade_in", 2.0f}, {"fade_out", 2.0f},
            {"low_split", 20.0f}, {"high_split", 20000.0f},
            {"mix", 85.0f}, {"output_gain", 0.0f}
        }}
    };
}

void HalfTimeDevice::LR4Stereo::setCoefficients(double sampleRate, float freqHz, bool highPass) noexcept {
    if (std::abs(freqHz - lastFreq) < 0.05f) return;
    lastFreq = freqHz;

    const double sr = std::max(8000.0, sampleRate);
    const double clampedFreq = std::clamp(static_cast<double>(freqHz), 10.0, sr * 0.45);
    const double w0 = 2.0 * kPi * clampedFreq / sr;
    const double cosW0 = std::cos(w0);
    const double sinW0 = std::sin(w0);
    const double alpha = sinW0 / (2.0 * static_cast<double>(kButterworthQ));
    const double a0Inv = 1.0 / (1.0 + alpha);

    float b0, b1, b2;
    if (highPass) {
        const double halfOnePlusCos = 0.5 * (1.0 + cosW0);
        b0 = static_cast<float>(halfOnePlusCos * a0Inv);
        b1 = static_cast<float>(-(1.0 + cosW0) * a0Inv);
        b2 = b0;
    } else {
        const double halfOneMinusCos = 0.5 * (1.0 - cosW0);
        b0 = static_cast<float>(halfOneMinusCos * a0Inv);
        b1 = static_cast<float>((1.0 - cosW0) * a0Inv);
        b2 = b0;
    }
    const float a1 = static_cast<float>((-2.0 * cosW0) * a0Inv);
    const float a2 = static_cast<float>((1.0 - alpha) * a0Inv);

    for (Biquad* bq : {&l1, &l2, &r1, &r2}) {
        bq->b0 = b0;
        bq->b1 = b1;
        bq->b2 = b2;
        bq->a1 = a1;
        bq->a2 = a2;
    }
}

void HalfTimeDevice::AllPassStereo::setCoefficients(double sampleRate, float freqHz) noexcept {
    if (std::abs(freqHz - lastFreq) < 0.05f) return;
    lastFreq = freqHz;

    const double sr = std::max(8000.0, sampleRate);
    const double clampedFreq = std::clamp(static_cast<double>(freqHz), 10.0, sr * 0.45);
    const double w0 = 2.0 * kPi * clampedFreq / sr;
    const double cosW0 = std::cos(w0);
    const double sinW0 = std::sin(w0);
    const double alpha = sinW0 / (2.0 * static_cast<double>(kButterworthQ));
    const double a0Inv = 1.0 / (1.0 + alpha);

    const float b0 = static_cast<float>((1.0 - alpha) * a0Inv);
    const float b1 = static_cast<float>((-2.0 * cosW0) * a0Inv);
    const float b2 = static_cast<float>((1.0 + alpha) * a0Inv);
    const float a1 = b1;
    const float a2 = b0;

    for (Biquad* bq : {&l, &r}) {
        bq->b0 = b0;
        bq->b1 = b1;
        bq->b2 = b2;
        bq->a1 = a1;
        bq->a2 = a2;
    }
}

void HalfTimeDevice::prepareNative(double sampleRate, int /*maxBlockSize*/) {
    // 4 Bars (16 beats) at 40 BPM = 24.0 seconds; add safety padding
    const int needed = static_cast<int>(std::ceil(24.0 * sampleRate)) + 128;
    bufferSize_ = std::max(4096, needed);
    writeBufL_.assign(static_cast<size_t>(bufferSize_), 0.0f);
    writeBufR_.assign(static_cast<size_t>(bufferSize_), 0.0f);
    resetNative();
}

void HalfTimeDevice::resetNative() {
    std::fill(writeBufL_.begin(), writeBufL_.end(), 0.0f);
    std::fill(writeBufR_.begin(), writeBufR_.end(), 0.0f);
    writePos_ = 0;
    freeRunningPhase_ = 0.0;
    prevLoopPhase_ = 0.0;
    phaseInitialized_ = false;
    wasPlaying_ = false;
    expectedPpq_ = 0.0;
    samplesSinceReset_ = 0;
    prevLoopIdx_ = -1;
    prevModeIdx_ = -1;
    engageEnv_ = 0.0f;
    engageFadeInRemaining_ = 0.0;
    engageFadeInTotal_ = 1.0;
    stopInputFollower_ = 0.0f;
    lowSplitBlend_ = 0.0f;
    highSplitBlend_ = 0.0f;
    activeHeadIdx_ = 0;
    heads_[0] = ReadHead{true, 4.0, 0.0, 1.0};
    heads_[1] = ReadHead{false, 4.0, 0.0, 1.0};

    lowSplitDryLpf_.reset();
    lowSplitWetHpf_.reset();
    highSplitDryHpf_.reset();
    highSplitWetLpf_.reset();
    lowDryAllPass_.reset();
    lowSplitDryLpf_.lastFreq = -1.0f;
    lowSplitWetHpf_.lastFreq = -1.0f;
    highSplitDryHpf_.lastFreq = -1.0f;
    highSplitWetLpf_.lastFreq = -1.0f;

    dryWaveRing_.fill(0.0f);
    wetWaveRing_.fill(0.0f);
    waveWritePos_.store(0, std::memory_order_relaxed);
    currentLoopPhase_.store(0.0f, std::memory_order_relaxed);
    waveDecimCounter_ = 0;
    waveAccumDry_ = 0.0f;
    waveAccumWet_ = 0.0f;
}

float HalfTimeDevice::readHermite(const std::vector<float>& buf, double pos) const noexcept {
    if (bufferSize_ <= 4) return 0.0f;
    double wrapped = std::fmod(pos, static_cast<double>(bufferSize_));
    if (wrapped < 0.0) wrapped += static_cast<double>(bufferSize_);

    const int i1 = static_cast<int>(wrapped);
    const float frac = static_cast<float>(wrapped - static_cast<double>(i1));

    const int i0 = (i1 - 1 + bufferSize_) % bufferSize_;
    const int i2 = (i1 + 1) % bufferSize_;
    const int i3 = (i1 + 2) % bufferSize_;

    return hermite4(frac,
                    buf[static_cast<size_t>(i0)],
                    buf[static_cast<size_t>(i1)],
                    buf[static_cast<size_t>(i2)],
                    buf[static_cast<size_t>(i3)]);
}

void HalfTimeDevice::processNativeBlock(juce::AudioBuffer<float>& buffer,
                                          juce::MidiBuffer& /*midiMessages*/,
                                          const MusicalContext& ctx) {
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    const int numCh = buffer.getNumChannels();
    if (numSamples <= 0 || numCh <= 0 || bufferSize_ <= 16) return;

    const double sr = std::max(8000.0, ctx.sampleRate);
    const double bpm = std::clamp(ctx.bpm, 40.0, 300.0);
    const double beatsPerBar = static_cast<double>(std::max(1, ctx.timeSigNumerator))
                             * (4.0 / static_cast<double>(std::max(1, ctx.timeSigDenominator)));

    const int loopIdx = std::clamp(static_cast<int>(std::lround(getParamValue("loop", 4.0f))), 0, 6);
    static constexpr double kSubdivBeats[4] = {0.25, 0.5, 1.0, 2.0};
    double loopBeats = 4.0;
    if (loopIdx < 4) {
        loopBeats = kSubdivBeats[loopIdx];
    } else if (loopIdx == 4) {
        loopBeats = beatsPerBar;
    } else if (loopIdx == 5) {
        loopBeats = beatsPerBar * 2.0;
    } else {
        loopBeats = beatsPerBar * 4.0;
    }

    const int modeIdx = std::clamp(static_cast<int>(std::lround(getParamValue("mode", 0.0f))), 0, 2);
    static constexpr double kSpeeds[3] = {0.5, 2.0 / 3.0, 0.25};
    const double speed = kSpeeds[modeIdx];

    const double samplesPerBeat = (60.0 / bpm) * sr;
    const double loopLengthSamples = std::clamp(loopBeats * samplesPerBeat, 64.0, static_cast<double>(bufferSize_ - 16));
    const double beatsPerSample = bpm / (60.0 * sr);
    const double freePhaseInc = 1.0 / loopLengthSamples;

    const bool loopOrModeChanged = (prevLoopIdx_ >= 0 && loopIdx != prevLoopIdx_)
                                || (prevModeIdx_ >= 0 && modeIdx != prevModeIdx_);
    prevLoopIdx_ = loopIdx;
    prevModeIdx_ = modeIdx;

    const bool transportStarted = (!wasPlaying_ && ctx.isPlaying);
    const bool transportStopped = (wasPlaying_ && !ctx.isPlaying);
    const bool ppqSeekJump = (ctx.isPlaying && wasPlaying_ && std::abs(ctx.ppqPosition - expectedPpq_) > 0.05);

    if (transportStarted || ppqSeekJump) {
        samplesSinceReset_ = 0;
        const float curSmoothMs = std::clamp(getParamValue("smooth", 20.0f), 2.0f, 100.0f);
        engageFadeInTotal_ = std::max(1.0, static_cast<double>(std::max(18.0f, curSmoothMs * 0.5f)) * 0.001 * sr);
        engageFadeInRemaining_ = engageFadeInTotal_;
        engageEnv_ = 0.0f;
        heads_[1 - activeHeadIdx_].active = false;
        heads_[1 - activeHeadIdx_].fadeSamplesRemaining = 0.0;
    } else if (transportStopped) {
        engageFadeInRemaining_ = 0.0;
    }

    const float splitStep = static_cast<float>(1.0 / std::max(1.0, 0.012 * sr));
    const float stopEnvCoeff = static_cast<float>(1.0 / std::max(1.0, 0.020 * sr));
    const float inputFollowAttack = 1.0f - std::exp(-1.0f / static_cast<float>(std::max(1.0, 0.003 * sr)));
    const float inputFollowRelease = 1.0f - std::exp(-1.0f / static_cast<float>(std::max(1.0, 0.080 * sr)));

    float* chL = buffer.getWritePointer(0);
    float* chR = (numCh > 1) ? buffer.getWritePointer(1) : nullptr;

    double currentPpq = ctx.ppqPosition;

    for (int i = 0; i < numSamples; ++i) {
        const float rawInL = chL[i];
        const float rawInR = chR ? chR[i] : rawInL;
        const float inL = std::isfinite(rawInL) ? rawInL : 0.0f;
        const float inR = std::isfinite(rawInR) ? rawInR : 0.0f;

        // Track input level for free-running audition while transport is stopped
        const float peakIn = std::max(std::abs(inL), std::abs(inR));
        const float followCoeff = (peakIn > stopInputFollower_) ? inputFollowAttack : inputFollowRelease;
        stopInputFollower_ += followCoeff * (peakIn - stopInputFollower_);

        // Write incoming audio to circular buffer
        writeBufL_[static_cast<size_t>(writePos_)] = inL;
        writeBufR_[static_cast<size_t>(writePos_)] = inR;

        // Compute transport-locked or free-running loop phase in [0, 1)
        double loopPhase = 0.0;
        if (ctx.isPlaying) {
            double modBeats = std::fmod(currentPpq, loopBeats);
            if (modBeats < 0.0) modBeats += loopBeats;
            loopPhase = modBeats / loopBeats;
            freeRunningPhase_ = loopPhase;
            currentPpq += beatsPerSample;
        } else {
            loopPhase = freeRunningPhase_;
            freeRunningPhase_ += freePhaseInc;
            if (freeRunningPhase_ >= 1.0) freeRunningPhase_ -= 1.0;
        }

        const float smoothMs = std::clamp(smoothMsParam_->getNext(), 2.0f, 100.0f);
        const double minSmoothSamples = std::max(64.0, 0.005 * sr);
        const double smoothSamples = std::clamp(static_cast<double>(smoothMs) * 0.001 * sr,
                                                std::min(minSmoothSamples, loopLengthSamples * 0.5),
                                                loopLengthSamples * 0.5);

        const bool triggerHandoff = (loopPhase < prevLoopPhase_ - 0.5)
                                 || (i == 0 && loopOrModeChanged && !transportStarted && !ppqSeekJump)
                                 || (i == 0 && ppqSeekJump);

        // Detect loop wrap or live parameter/seek discontinuity to alternate dual read heads cleanly
        if (!phaseInitialized_) {
            phaseInitialized_ = true;
            prevLoopPhase_ = loopPhase;
            activeHeadIdx_ = 0;
            heads_[0].active = true;
            heads_[0].offsetBehindWrite = 4.0 + loopPhase * loopLengthSamples * (1.0 - speed);
            heads_[0].fadeSamplesRemaining = 0.0;
            heads_[1].active = false;
        } else if (triggerHandoff) {
            const int prevIdx = activeHeadIdx_;
            const int nextIdx = 1 - activeHeadIdx_;
            activeHeadIdx_ = nextIdx;

            if (ppqSeekJump) {
                heads_[prevIdx].active = false;
                heads_[prevIdx].fadeSamplesRemaining = 0.0;
                heads_[nextIdx].fadeSamplesRemaining = 0.0;
            } else {
                heads_[prevIdx].active = true;
                heads_[prevIdx].fadeSamplesRemaining = smoothSamples;
                heads_[prevIdx].fadeTotalSamples = smoothSamples;
                heads_[nextIdx].fadeSamplesRemaining = smoothSamples;
                heads_[nextIdx].fadeTotalSamples = smoothSamples;
            }

            heads_[nextIdx].active = true;
            heads_[nextIdx].offsetBehindWrite = 4.0 + loopPhase * loopLengthSamples * (1.0 - speed);
        }
        prevLoopPhase_ = loopPhase;

        // Update active head offset from current loop phase
        auto& activeHead = heads_[activeHeadIdx_];
        activeHead.offsetBehindWrite = 4.0 + loopPhase * loopLengthSamples * (1.0 - speed);

        // Outgoing head continues advancing at `speed` (falling behind writePos at `1 - speed`)
        auto& otherHead = heads_[1 - activeHeadIdx_];
        if (otherHead.active) {
            otherHead.offsetBehindWrite += (1.0 - speed);
            if (otherHead.offsetBehindWrite >= static_cast<double>(bufferSize_ - 8)) {
                otherHead.active = false;
            }
        }

        // Compute equal-power (sin/cos) crossfade gains
        float activeGain = 1.0f;
        float otherGain = 0.0f;
        if (activeHead.fadeSamplesRemaining > 0.0 && otherHead.active) {
            const double t = 1.0 - (activeHead.fadeSamplesRemaining / std::max(1.0, activeHead.fadeTotalSamples));
            const float angle = 0.5f * static_cast<float>(kPi) * std::clamp(static_cast<float>(t), 0.0f, 1.0f);
            activeGain = std::sin(angle);
            otherGain = std::cos(angle);

            activeHead.fadeSamplesRemaining = std::max(0.0, activeHead.fadeSamplesRemaining - 1.0);
            otherHead.fadeSamplesRemaining = std::max(0.0, otherHead.fadeSamplesRemaining - 1.0);
            if (otherHead.fadeSamplesRemaining <= 0.0) {
                otherHead.active = false;
            }
        }

        // Read Hermite-interpolated stereo samples, zero-clamping reads older than samplesSinceReset_
        float wetL = 0.0f;
        float wetR = 0.0f;
        if (activeHead.offsetBehindWrite <= static_cast<double>(samplesSinceReset_)) {
            const double readPosA = static_cast<double>(writePos_) - activeHead.offsetBehindWrite;
            wetL = readHermite(writeBufL_, readPosA) * activeGain;
            wetR = readHermite(writeBufR_, readPosA) * activeGain;
        }

        if (otherHead.active && otherGain > 1e-5f
            && otherHead.offsetBehindWrite <= static_cast<double>(samplesSinceReset_)) {
            const double readPosB = static_cast<double>(writePos_) - otherHead.offsetBehindWrite;
            wetL += readHermite(writeBufL_, readPosB) * otherGain;
            wetR += readHermite(writeBufR_, readPosB) * otherGain;
        }

        // Engagement / transport start-stop envelope
        if (ctx.isPlaying) {
            if (engageFadeInRemaining_ > 0.0) {
                const double t = 1.0 - (engageFadeInRemaining_ / std::max(1.0, engageFadeInTotal_));
                engageEnv_ = static_cast<float>(0.5 * (1.0 - std::cos(kPi * std::clamp(t, 0.0, 1.0))));
                engageFadeInRemaining_ = std::max(0.0, engageFadeInRemaining_ - 1.0);
            } else {
                engageEnv_ = 1.0f;
            }
        } else {
            const float targetStopEnv = (stopInputFollower_ > 1.0e-3f) ? 1.0f : 0.0f;
            if (engageEnv_ < targetStopEnv) {
                engageEnv_ = std::min(targetStopEnv, engageEnv_ + stopEnvCoeff);
            } else if (engageEnv_ > targetStopEnv) {
                engageEnv_ = std::max(targetStopEnv, engageEnv_ - stopEnvCoeff);
            }
        }

        // Apply loop Fade In / Fade Out envelope + engagement envelope
        const float fadeInFrac = std::clamp(fadeInParam_->getNext() * 0.01f, 0.0f, 0.5f);
        const float fadeOutFrac = std::clamp(fadeOutParam_->getNext() * 0.01f, 0.0f, 0.5f);
        float loopEnv = 1.0f;
        const float fPhase = static_cast<float>(loopPhase);
        if (fadeInFrac > 0.001f && fPhase < fadeInFrac) {
            loopEnv *= 0.5f * (1.0f - std::cos(static_cast<float>(kPi) * (fPhase / fadeInFrac)));
        }
        if (fadeOutFrac > 0.001f && fPhase > (1.0f - fadeOutFrac)) {
            const float rem = (1.0f - fPhase) / fadeOutFrac;
            loopEnv *= 0.5f * (1.0f - std::cos(static_cast<float>(kPi) * std::clamp(rem, 0.0f, 1.0f)));
        }
        const float wetGain = loopEnv * engageEnv_;
        wetL *= wetGain;
        wetR *= wetGain;

        // LR4 Band Split with smooth 12 ms bypass crossfade + lowDry all-pass phase alignment
        const float lowSplitHz = std::clamp(lowSplitParam_->getNext(), 20.0f, 2000.0f);
        const float highSplitHz = std::clamp(highSplitParam_->getNext(), 1000.0f, 20000.0f);
        const float effectiveHighHz = std::max(highSplitHz, lowSplitHz + 50.0f);

        const float lowTarget = (lowSplitHz > 21.0f) ? 1.0f : 0.0f;
        const float highTarget = (effectiveHighHz < 19850.0f) ? 1.0f : 0.0f;
        lowSplitBlend_ += std::clamp(lowTarget - lowSplitBlend_, -splitStep, splitStep);
        highSplitBlend_ += std::clamp(highTarget - highSplitBlend_, -splitStep, splitStep);

        float outL = wetL;
        float outR = wetR;

        if (lowSplitBlend_ > 1e-4f) {
            lowSplitDryLpf_.setCoefficients(sr, std::max(21.0f, lowSplitHz), false);
            lowSplitWetHpf_.setCoefficients(sr, std::max(21.0f, lowSplitHz), true);

            float dryLowL = inL;
            float dryLowR = inR;
            lowSplitDryLpf_.processStereo(dryLowL, dryLowR);

            if (highSplitBlend_ > 1e-4f) {
                lowDryAllPass_.setCoefficients(sr, std::min(19850.0f, effectiveHighHz));
                lowDryAllPass_.processStereo(dryLowL, dryLowR);
            }

            float splitWetL = outL;
            float splitWetR = outR;
            lowSplitWetHpf_.processStereo(splitWetL, splitWetR);
            splitWetL += dryLowL;
            splitWetR += dryLowR;

            outL = outL * (1.0f - lowSplitBlend_) + splitWetL * lowSplitBlend_;
            outR = outR * (1.0f - lowSplitBlend_) + splitWetR * lowSplitBlend_;
        }

        if (highSplitBlend_ > 1e-4f) {
            highSplitDryHpf_.setCoefficients(sr, std::min(19850.0f, effectiveHighHz), true);
            highSplitWetLpf_.setCoefficients(sr, std::min(19850.0f, effectiveHighHz), false);

            float dryHighL = inL;
            float dryHighR = inR;
            highSplitDryHpf_.processStereo(dryHighL, dryHighR);

            float splitWetL = outL;
            float splitWetR = outR;
            highSplitWetLpf_.processStereo(splitWetL, splitWetR);
            splitWetL += dryHighL;
            splitWetR += dryHighR;

            outL = outL * (1.0f - highSplitBlend_) + splitWetL * highSplitBlend_;
            outR = outR * (1.0f - highSplitBlend_) + splitWetR * highSplitBlend_;
        }

        chL[i] = std::isfinite(outL) ? outL : 0.0f;
        if (chR) chR[i] = std::isfinite(outR) ? outR : 0.0f;
        ++samplesSinceReset_;

        writePos_ = (writePos_ + 1) % bufferSize_;

        // Telemetry: scope + decimated dual-waveform ring
        const float dryMono = 0.5f * (inL + inR);
        const float wetMono = 0.5f * (outL + outR);
        pushScopeSample(wetMono);

        if (std::abs(dryMono) > std::abs(waveAccumDry_)) waveAccumDry_ = dryMono;
        if (std::abs(wetMono) > std::abs(waveAccumWet_)) waveAccumWet_ = wetMono;
        if (++waveDecimCounter_ >= 128) {
            const int wp = waveWritePos_.load(std::memory_order_relaxed);
            dryWaveRing_[static_cast<size_t>(wp)] = waveAccumDry_;
            wetWaveRing_[static_cast<size_t>(wp)] = waveAccumWet_;
            waveWritePos_.store((wp + 1) % kWaveHistorySize, std::memory_order_relaxed);
            waveDecimCounter_ = 0;
            waveAccumDry_ = 0.0f;
            waveAccumWet_ = 0.0f;
        }
        currentLoopPhase_.store(fPhase, std::memory_order_relaxed);
    }

    wasPlaying_ = ctx.isPlaying;
    if (ctx.isPlaying) {
        expectedPpq_ = ctx.ppqPosition + static_cast<double>(numSamples) * beatsPerSample;
    }
}

int HalfTimeDevice::copyDualWaveform(float* dryDst, float* wetDst, int maxCount) const noexcept {
    if (!dryDst || !wetDst || maxCount <= 0) return 0;
    const int n = std::min(maxCount, kWaveHistorySize);
    const int wp = waveWritePos_.load(std::memory_order_relaxed);
    const int start = (wp - n + kWaveHistorySize) % kWaveHistorySize;
    for (int i = 0; i < n; ++i) {
        const int idx = (start + i) % kWaveHistorySize;
        dryDst[i] = dryWaveRing_[static_cast<size_t>(idx)];
        wetDst[i] = wetWaveRing_[static_cast<size_t>(idx)];
    }
    return n;
}

} // namespace angeldaw
