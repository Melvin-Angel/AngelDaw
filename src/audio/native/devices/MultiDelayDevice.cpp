#include "MultiDelayDevice.h"
#include "../../../ui/theme/AngelDawLookAndFeel.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

namespace {
constexpr float kTwoPi = 6.28318530717958647692f;
constexpr float kPi    = 3.14159265358979323846f;
constexpr float kSvfQ  = 0.70710678f; // Butterworth Q -> k = 1/Q = sqrt(2)
constexpr float kSvfK  = 1.41421356f;

int nextPowerOfTwo(int v) noexcept {
    int p = 1;
    while (p < v) p <<= 1;
    return p;
}
} // namespace

MultiDelayDevice::MultiDelayDevice()
    : NativeDeviceBase(createParameterLayout(), true /* hasSidechainBus */, true /* useBaseMixAndOutput */) {
    auto& apvts = getApvts();
    modeParam_     = apvts.getRawParameterValue("mode");
    syncParam_     = apvts.getRawParameterValue("sync");
    divisionParam_ = apvts.getRawParameterValue("division");
    linkParam_     = apvts.getRawParameterValue("link_lr");

    timeLSmooth_       = registerSmoothedParam("time_l", 0.020);
    timeRSmooth_       = registerSmoothedParam("time_r", 0.020);
    feedbackSmooth_    = registerSmoothedParam("feedback", 0.015);
    offsetSmooth_      = registerSmoothedParam("stereo_offset", 0.020);
    widthSmooth_       = registerSmoothedParam("width", 0.015);
    wowSmooth_         = registerSmoothedParam("wow_flutter", 0.020);
    hpSmooth_          = registerSmoothedParam("hp_freq", 0.015);
    lpSmooth_          = registerSmoothedParam("lp_freq", 0.015);
    duckAmountSmooth_  = registerSmoothedParam("duck_amount", 0.015);
    duckThreshSmooth_  = registerSmoothedParam("duck_threshold", 0.015);
    duckReleaseSmooth_ = registerSmoothedParam("duck_release", 0.020);
}

juce::Colour MultiDelayDevice::getAccentColour() const {
    return Palette::accentTeal;
}

juce::AudioProcessorValueTreeState::ParameterLayout MultiDelayDevice::createParameterLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    // Put 4 core float parameters first for NativeDeviceStripView's 4 core knobs
    juce::NormalisableRange<float> timeRange(1.0f, 2000.0f, 0.1f);
    timeRange.setSkewForCentre(250.0f);
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"time_l", 1}, "Time L", timeRange, 350.0f,
        juce::AudioParameterFloatAttributes().withLabel("ms")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"feedback", 1}, "Feedback",
        juce::NormalisableRange<float>(0.0f, 110.0f, 0.1f), 42.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"duck_amount", 1}, "Duck",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    addStandardMixOutputParams(layout, 30.0f, 0.0f);

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"mode", 1}, "Mode",
        juce::StringArray{"Digital", "Tape", "Ping-Pong"}, 0));

    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"sync", 1}, "Sync", true));

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"division", 1}, "Division",
        juce::StringArray{
            "1/32", "1/16T", "1/16", "1/16D",
            "1/8T", "1/8", "1/8D",
            "1/4T", "1/4", "1/4D",
            "1/2T", "1/2", "1/2D",
            "1 Bar", "2 Bars"
        }, 8)); // 1/4 default

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"time_r", 1}, "Time R", timeRange, 350.0f,
        juce::AudioParameterFloatAttributes().withLabel("ms")));

    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"link_lr", 1}, "Link L/R", true));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"stereo_offset", 1}, "Offset",
        juce::NormalisableRange<float>(-50.0f, 50.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("ms")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"width", 1}, "Width",
        juce::NormalisableRange<float>(0.0f, 200.0f, 0.5f), 100.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"wow_flutter", 1}, "Wow/Flutter",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.5f), 25.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    juce::NormalisableRange<float> hpRange(20.0f, 2000.0f, 1.0f);
    hpRange.setSkewForCentre(200.0f);
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"hp_freq", 1}, "HP Freq", hpRange, 120.0f,
        juce::AudioParameterFloatAttributes().withLabel("Hz")));

    juce::NormalisableRange<float> lpRange(800.0f, 20000.0f, 1.0f);
    lpRange.setSkewForCentre(4500.0f);
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"lp_freq", 1}, "LP Freq", lpRange, 8000.0f,
        juce::AudioParameterFloatAttributes().withLabel("Hz")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"duck_threshold", 1}, "Duck Thresh",
        juce::NormalisableRange<float>(-48.0f, 0.0f, 0.1f), -18.0f,
        juce::AudioParameterFloatAttributes().withLabel("dB")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"duck_release", 1}, "Duck Rel",
        juce::NormalisableRange<float>(20.0f, 600.0f, 1.0f), 160.0f,
        juce::AudioParameterFloatAttributes().withLabel("ms")));

    return layout;
}

float MultiDelayDevice::divisionIndexToBeats(int index) noexcept {
    static constexpr float kBeats[15] = {
        0.125f,           // 1/32
        0.16666667f,      // 1/16T (1/4 * 2/3)
        0.25f,            // 1/16
        0.375f,           // 1/16D
        0.33333333f,      // 1/8T  (1/2 * 2/3)
        0.5f,             // 1/8
        0.75f,            // 1/8D
        0.66666667f,      // 1/4T  (1 * 2/3)
        1.0f,             // 1/4
        1.5f,             // 1/4D
        1.33333333f,      // 1/2T  (2 * 2/3)
        2.0f,             // 1/2
        3.0f,             // 1/2D
        4.0f,             // 1 Bar
        8.0f              // 2 Bars
    };
    return kBeats[std::clamp(index, 0, 14)];
}

void MultiDelayDevice::prepareNative(double sampleRate, int /*maxBlockSize*/) {
    sampleRate_ = std::max(8000.0, sampleRate);

    // Max 2000 ms + 50 ms offset + modulation headroom -> 4.5 s safe capacity
    const int minCap = static_cast<int>(std::ceil(sampleRate_ * 4.5)) + 16;
    const int cap = nextPowerOfTwo(minCap);
    delayBufL_.assign(static_cast<size_t>(cap), 0.0f);
    delayBufR_.assign(static_cast<size_t>(cap), 0.0f);
    delayMask_ = cap - 1;
    writePos_ = 0;

    // ~25 ms one-pole smoother for tape-like delay time changes
    delaySmoothCoeff_ = 1.0f - std::exp(-1.0f / static_cast<float>(0.025 * sampleRate_));
    // ~2 ms attack for auto-ducker
    duckAttackCoeff_ = 1.0f - std::exp(-1.0f / static_cast<float>(0.002 * sampleRate_));

    currentDelaySamplesL_ = static_cast<float>(0.35 * sampleRate_);
    currentDelaySamplesR_ = static_cast<float>(0.35 * sampleRate_);
    delayInitialized_ = false;
    lastSyncBpm_ = -1.0;
    lastSyncDivIdx_ = -1;
}

void MultiDelayDevice::resetNative() {
    std::fill(delayBufL_.begin(), delayBufL_.end(), 0.0f);
    std::fill(delayBufR_.begin(), delayBufR_.end(), 0.0f);
    writePos_ = 0;
    delayInitialized_ = false;
    lastSyncBpm_ = -1.0;
    lastSyncDivIdx_ = -1;
    wowPhase_ = 0.0f;
    flutterPhase_ = 0.0f;
    duckEnv_ = 0.0f;

    preHpL_.reset(); preHpR_.reset();
    preLpL_.reset(); preLpR_.reset();
    fbHpL_.reset();  fbHpR_.reset();
    fbLpL_.reset();  fbLpR_.reset();
    setGainReductionDb(0.0f);
    lastDuckGrDb_.store(0.0f, std::memory_order_relaxed);
}

float MultiDelayDevice::readDelayHermite(const std::vector<float>& buf, int writePos, float delaySamples) const noexcept {
    const float clamped = std::clamp(delaySamples, 2.0f, static_cast<float>(delayMask_ - 4));
    const int intDelay = static_cast<int>(clamped);
    const float frac = clamped - static_cast<float>(intDelay);

    const int i0 = (writePos - intDelay + 1) & delayMask_;
    const int i1 = (writePos - intDelay)     & delayMask_;
    const int i2 = (writePos - intDelay - 1) & delayMask_;
    const int i3 = (writePos - intDelay - 2) & delayMask_;

    const float y0 = buf[static_cast<size_t>(i0)];
    const float y1 = buf[static_cast<size_t>(i1)];
    const float y2 = buf[static_cast<size_t>(i2)];
    const float y3 = buf[static_cast<size_t>(i3)];

    // 4-point Catmull-Rom spline (with reversed time index: frac moves from y1 toward y2)
    const float c0 = y1;
    const float c1 = 0.5f * (y2 - y0);
    const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
    const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
    return ((c3 * frac + c2) * frac + c1) * frac + c0;
}

void MultiDelayDevice::processNativeBlock(juce::AudioBuffer<float>& buffer,
                                            juce::MidiBuffer& /*midiMessages*/,
                                            const MusicalContext& ctx) {
    const int numSamples = buffer.getNumSamples();
    if (numSamples <= 0 || delayMask_ <= 0) return;

    const int mode = modeParam_ ? static_cast<int>(std::lround(modeParam_->load(std::memory_order_relaxed))) : 0;
    const bool sync = syncParam_ ? (syncParam_->load(std::memory_order_relaxed) >= 0.5f) : true;
    const int divIdx = divisionParam_ ? static_cast<int>(std::lround(divisionParam_->load(std::memory_order_relaxed))) : 8;
    const bool linkLr = linkParam_ ? (linkParam_->load(std::memory_order_relaxed) >= 0.5f) : true;

    const double bpm = std::clamp(ctx.bpm, 20.0, 300.0);
    const double syncBeats = static_cast<double>(divisionIndexToBeats(divIdx));
    const double syncMsDouble = std::clamp(syncBeats * (60000.0 / bpm), 1.0, 4000.0);
    const float syncMs = static_cast<float>(syncMsDouble);
    const float syncExactSamples = static_cast<float>(std::clamp(syncBeats * (60.0 / bpm) * sampleRate_, 2.0, static_cast<double>(delayMask_ - 8)));
    const bool syncTargetChanged = sync && (!delayInitialized_ || std::abs(bpm - lastSyncBpm_) > 0.01 || divIdx != lastSyncDivIdx_);
    if (sync) {
        lastSyncBpm_ = bpm;
        lastSyncDivIdx_ = divIdx;
    }

    const float sr = static_cast<float>(sampleRate_);
    const float maxDelaySamples = static_cast<float>(delayMask_ - 8);

    // Optional external sidechain buffer for auto-ducking
    const auto* scBuf = getExternalSidechainBuffer();
    const bool useExtSc = (scBuf != nullptr && scBuf->getNumSamples() >= numSamples && scBuf->getNumChannels() > 0);
    const float* scL = useExtSc ? scBuf->getReadPointer(0) : buffer.getReadPointer(0);
    const float* scR = useExtSc
        ? (scBuf->getNumChannels() > 1 ? scBuf->getReadPointer(1) : scL)
        : (buffer.getNumChannels() > 1 ? buffer.getReadPointer(1) : buffer.getReadPointer(0));

    float* outL = buffer.getWritePointer(0);
    float* outR = buffer.getNumChannels() > 1 ? buffer.getWritePointer(1) : outL;

    const float wowInc = kTwoPi * 0.45f / sr;
    const float flutterInc = kTwoPi * 5.7f / sr;

    float maxGrDb = 0.0f;
    float lastMsL = 350.0f;
    float lastMsR = 350.0f;

    for (int i = 0; i < numSamples; ++i) {
        const float inL = outL[i];
        const float inR = outR[i];

        const float timeLMs = sync ? syncMs : timeLSmooth_->getNext();
        const float timeRMs = sync ? syncMs : (linkLr ? timeLMs : timeRSmooth_->getNext());
        if (sync) {
            timeLSmooth_->skip(1);
            timeRSmooth_->skip(1);
        } else if (linkLr) {
            timeRSmooth_->skip(1);
        }

        const float offsetMs = offsetSmooth_->getNext();
        const float targetMsL = std::clamp(timeLMs + (offsetMs < 0.0f ? -offsetMs : 0.0f), 1.0f, 4050.0f);
        const float targetMsR = std::clamp(timeRMs + (offsetMs > 0.0f ? offsetMs : 0.0f), 1.0f, 4050.0f);
        lastMsL = targetMsL;
        lastMsR = targetMsR;

        const float targetSamplesL = (sync && std::abs(offsetMs) < 0.001f)
            ? syncExactSamples
            : std::clamp(targetMsL * 0.001f * sr, 2.0f, maxDelaySamples);
        const float targetSamplesR = (sync && std::abs(offsetMs) < 0.001f)
            ? syncExactSamples
            : std::clamp(targetMsR * 0.001f * sr, 2.0f, maxDelaySamples);

        if (!delayInitialized_ || (syncTargetChanged && mode != static_cast<int>(DelayMode::Tape))) {
            currentDelaySamplesL_ = targetSamplesL;
            currentDelaySamplesR_ = targetSamplesR;
            delayInitialized_ = true;
        } else {
            currentDelaySamplesL_ += delaySmoothCoeff_ * (targetSamplesL - currentDelaySamplesL_);
            currentDelaySamplesR_ += delaySmoothCoeff_ * (targetSamplesR - currentDelaySamplesR_);
        }

        const float fb = std::clamp(feedbackSmooth_->getNext() * 0.01f, 0.0f, 1.10f);
        const float width = std::clamp(widthSmooth_->getNext() * 0.01f, 0.0f, 2.0f);
        const float wowAmt = std::clamp(wowSmooth_->getNext() * 0.01f, 0.0f, 1.0f);
        const float hpFreq = std::clamp(hpSmooth_->getNext(), 20.0f, 2000.0f);
        const float lpFreq = std::clamp(lpSmooth_->getNext(), 800.0f, std::min(20000.0f, sr * 0.45f));

        const float duckAmt = std::clamp(duckAmountSmooth_->getNext() * 0.01f, 0.0f, 1.0f);
        const float duckThreshDb = duckThreshSmooth_->getNext();
        const float duckRelMs = std::clamp(duckReleaseSmooth_->getNext(), 20.0f, 600.0f);

        // Filter coefficients
        const float hpG = std::tan(kPi * hpFreq / sr);
        const float lpG = std::tan(kPi * lpFreq / sr);

        // Pre-filter input
        float dummyLp = 0.0f, dummyHp = 0.0f;
        float preL = 0.0f, preR = 0.0f;
        preHpL_.process(inL, hpG, kSvfK, dummyLp, preL);
        preHpR_.process(inR, hpG, kSvfK, dummyLp, preR);
        preLpL_.process(preL, lpG, kSvfK, preL, dummyHp);
        preLpR_.process(preR, lpG, kSvfK, preR, dummyHp);

        // Tape Wow & Flutter modulation
        float modL = 0.0f;
        float modR = 0.0f;
        if (mode == static_cast<int>(DelayMode::Tape) && wowAmt > 0.001f) {
            const float w = std::sin(wowPhase_) * 0.7f + std::sin(flutterPhase_) * 0.3f;
            const float depthSamples = wowAmt * 0.0018f * sr; // up to ~1.8 ms excursion
            modL = w * depthSamples;
            modR = std::sin(wowPhase_ + 1.1f) * 0.7f * depthSamples + std::sin(flutterPhase_ + 0.7f) * 0.3f * depthSamples;
            wowPhase_ += wowInc;
            if (wowPhase_ >= kTwoPi) wowPhase_ -= kTwoPi;
            flutterPhase_ += flutterInc;
            if (flutterPhase_ >= kTwoPi) flutterPhase_ -= kTwoPi;
        }

        const float delL = readDelayHermite(delayBufL_, writePos_, currentDelaySamplesL_ + modL);
        const float delR = readDelayHermite(delayBufR_, writePos_, currentDelaySamplesR_ + modR);

        // Feedback filtering (progressive high-end roll-off in Tape mode)
        const float fbLpFreq = (mode == static_cast<int>(DelayMode::Tape))
            ? std::min(lpFreq, 5500.0f)
            : lpFreq;
        const float fbLpG = std::tan(kPi * fbLpFreq / sr);

        float filtFbL = 0.0f, filtFbR = 0.0f;
        fbHpL_.process(delL, hpG, kSvfK, dummyLp, filtFbL);
        fbHpR_.process(delR, hpG, kSvfK, dummyLp, filtFbR);
        fbLpL_.process(filtFbL, fbLpG, kSvfK, filtFbL, dummyHp);
        fbLpR_.process(filtFbR, fbLpG, kSvfK, filtFbR, dummyHp);

        // Soft limiter / Tape saturation in feedback path
        auto saturateFeedback = [mode](float x) noexcept -> float {
            if (mode == static_cast<int>(DelayMode::Tape)) {
                return std::tanh(x * 1.35f) * 0.88f;
            }
            // Digital / Ping-Pong: transparent up to ~0.95, soft limit above for 110% self-oscillation
            const float ax = std::abs(x);
            if (ax > 0.95f) {
                return std::tanh(x * 0.7f) * 1.35f;
            }
            return x;
        };

        float writeL = 0.0f;
        float writeR = 0.0f;
        float wetOutL = delL;
        float wetOutR = delR;

        if (mode == static_cast<int>(DelayMode::PingPong)) {
            const float monoIn = 0.5f * (preL + preR);
            writeL = monoIn + saturateFeedback(filtFbR * fb);
            writeR = saturateFeedback(filtFbL * fb);

            // Width matrix on wet output
            const float mid  = 0.5f * (delL + delR);
            const float side = 0.5f * (delL - delR) * width;
            wetOutL = mid + side;
            wetOutR = mid - side;
        } else {
            writeL = preL + saturateFeedback(filtFbL * fb);
            writeR = preR + saturateFeedback(filtFbR * fb);

            if (width != 1.0f) {
                const float mid  = 0.5f * (delL + delR);
                const float side = 0.5f * (delL - delR) * width;
                wetOutL = mid + side;
                wetOutR = mid - side;
            }
        }

        delayBufL_[static_cast<size_t>(writePos_)] = writeL;
        delayBufR_[static_cast<size_t>(writePos_)] = writeR;
        writePos_ = (writePos_ + 1) & delayMask_;

        // Built-in Auto-Ducker (driven by dry or external sidechain)
        const float detSample = std::max(std::abs(scL[i]), std::abs(scR[i]));
        const float relCoeff = 1.0f - std::exp(-1.0f / std::max(1.0f, duckRelMs * 0.001f * sr));
        if (detSample > duckEnv_) {
            duckEnv_ += duckAttackCoeff_ * (detSample - duckEnv_);
        } else {
            duckEnv_ += relCoeff * (detSample - duckEnv_);
        }

        float grDb = 0.0f;
        if (duckAmt > 0.001f && duckEnv_ > 1.0e-6f) {
            const float envDb = 20.0f * std::log10(duckEnv_);
            const float excessDb = envDb - duckThreshDb;
            if (excessDb > 0.0f) {
                grDb = std::min(24.0f, excessDb * duckAmt);
                const float duckGain = std::pow(10.0f, -grDb / 20.0f);
                wetOutL *= duckGain;
                wetOutR *= duckGain;
            }
        }
        maxGrDb = std::max(maxGrDb, grDb);

        outL[i] = wetOutL;
        if (buffer.getNumChannels() > 1) {
            outR[i] = wetOutR;
        }
        pushScopeSample(0.5f * (wetOutL + wetOutR));
    }

    setGainReductionDb(maxGrDb);
    lastDuckGrDb_.store(maxGrDb, std::memory_order_relaxed);
    lastDelayMsL_.store(lastMsL, std::memory_order_relaxed);
    lastDelayMsR_.store(lastMsR, std::memory_order_relaxed);
}

std::vector<NativeDeviceBase::FactoryPreset> MultiDelayDevice::getFactoryPresets() const {
    return {
        {
            "Clean Return 100% Wet",
            {
                {"mode", 0.0f}, {"sync", 1.0f}, {"division", 8.0f}, {"link_lr", 1.0f},
                {"feedback", 38.0f}, {"stereo_offset", 0.0f}, {"width", 100.0f},
                {"hp_freq", 120.0f}, {"lp_freq", 12000.0f},
                {"duck_amount", 0.0f}, {"mix", 100.0f}, {"output_gain", 0.0f}
            }
        },
        {
            "Ducked Vocal 1/4 Tape",
            {
                {"mode", 1.0f}, {"sync", 1.0f}, {"division", 8.0f}, {"link_lr", 1.0f},
                {"feedback", 42.0f}, {"stereo_offset", 8.0f}, {"width", 110.0f},
                {"wow_flutter", 30.0f}, {"hp_freq", 220.0f}, {"lp_freq", 4800.0f},
                {"duck_amount", 70.0f}, {"duck_threshold", -22.0f}, {"duck_release", 180.0f},
                {"mix", 32.0f}, {"output_gain", 0.0f}
            }
        },
        {
            "1/8 Dotted Trap Throw",
            {
                {"mode", 0.0f}, {"sync", 1.0f}, {"division", 6.0f}, {"link_lr", 1.0f},
                {"feedback", 48.0f}, {"stereo_offset", 4.0f}, {"width", 125.0f},
                {"hp_freq", 300.0f}, {"lp_freq", 7500.0f},
                {"duck_amount", 55.0f}, {"duck_threshold", -20.0f}, {"duck_release", 140.0f},
                {"mix", 28.0f}, {"output_gain", 0.0f}
            }
        },
        {
            "Ping-Pong Ad-Lib",
            {
                {"mode", 2.0f}, {"sync", 1.0f}, {"division", 5.0f}, {"link_lr", 1.0f},
                {"feedback", 45.0f}, {"stereo_offset", 0.0f}, {"width", 150.0f},
                {"hp_freq", 250.0f}, {"lp_freq", 8500.0f},
                {"duck_amount", 40.0f}, {"duck_threshold", -18.0f}, {"duck_release", 150.0f},
                {"mix", 35.0f}, {"output_gain", 0.0f}
            }
        },
        {
            "Slapback Width",
            {
                {"mode", 0.0f}, {"sync", 0.0f}, {"link_lr", 0.0f},
                {"time_l", 78.0f}, {"time_r", 105.0f},
                {"feedback", 15.0f}, {"stereo_offset", 0.0f}, {"width", 130.0f},
                {"hp_freq", 180.0f}, {"lp_freq", 9000.0f},
                {"duck_amount", 0.0f}, {"mix", 25.0f}, {"output_gain", 0.0f}
            }
        },
        {
            "Dark Dub Echo",
            {
                {"mode", 1.0f}, {"sync", 1.0f}, {"division", 9.0f}, {"link_lr", 1.0f},
                {"feedback", 72.0f}, {"stereo_offset", 12.0f}, {"width", 120.0f},
                {"wow_flutter", 45.0f}, {"hp_freq", 180.0f}, {"lp_freq", 2600.0f},
                {"duck_amount", 35.0f}, {"duck_threshold", -18.0f}, {"duck_release", 220.0f},
                {"mix", 40.0f}, {"output_gain", 0.0f}
            }
        }
    };
}

} // namespace angeldaw
