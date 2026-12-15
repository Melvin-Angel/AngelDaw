#include "ModulationSuiteDevice.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

namespace {
constexpr float kTwoPi = 6.28318530717958647692f;
constexpr float kPi = 3.14159265358979323846f;

inline float sanitizeFloat(float x) noexcept {
    return std::isfinite(x) ? x : 0.0f;
}

inline float onePoleCoeff(float cutoffHz, double sampleRate) noexcept {
    const float fc = std::clamp(cutoffHz, 10.0f, static_cast<float>(sampleRate * 0.45));
    return 1.0f - std::exp(-kTwoPi * fc / static_cast<float>(sampleRate));
}
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout ModulationSuiteDevice::createParameterLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"mode", 1}, "Mode",
        juce::StringArray{"Chorus", "Flanger", "Phaser"}, 0));

    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"sync", 1}, "Sync", false));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"rate", 1}, "Rate",
        juce::NormalisableRange<float>(0.05f, 10.0f, 0.01f, 0.4f), 0.6f,
        juce::AudioParameterFloatAttributes().withLabel("Hz")));

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"division", 1}, "Division",
        juce::StringArray{"1/32", "1/16T", "1/16", "1/8T", "1/8", "1/4T", "1/4", "1/2", "1 Bar", "2 Bar"},
        6));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"depth", 1}, "Depth",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 55.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"feedback", 1}, "Feedback",
        juce::NormalisableRange<float>(-95.0f, 95.0f, 0.1f), 15.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"stereo_phase", 1}, "Stereo Phase",
        juce::NormalisableRange<float>(0.0f, 180.0f, 1.0f), 90.0f,
        juce::AudioParameterFloatAttributes().withLabel("deg")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"hp_wet", 1}, "HP Wet",
        juce::NormalisableRange<float>(20.0f, 500.0f, 1.0f, 0.45f), 60.0f,
        juce::AudioParameterFloatAttributes().withLabel("Hz")));

    // Chorus parameters
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"chorus_voices", 1}, "Voices",
        juce::StringArray{"2", "4", "6"}, 1));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"chorus_delay", 1}, "Delay",
        juce::NormalisableRange<float>(5.0f, 30.0f, 0.1f), 14.0f,
        juce::AudioParameterFloatAttributes().withLabel("ms")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"width", 1}, "Width",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 85.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"warmth", 1}, "Warmth",
        juce::NormalisableRange<float>(1000.0f, 18000.0f, 10.0f, 0.4f), 8500.0f,
        juce::AudioParameterFloatAttributes().withLabel("Hz")));

    // Flanger parameters
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"flanger_delay", 1}, "Flange Delay",
        juce::NormalisableRange<float>(0.1f, 15.0f, 0.05f, 0.5f), 2.5f,
        juce::AudioParameterFloatAttributes().withLabel("ms")));

    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"through_zero", 1}, "Through-Zero", false));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"damp", 1}, "Damp",
        juce::NormalisableRange<float>(1000.0f, 18000.0f, 10.0f, 0.4f), 9000.0f,
        juce::AudioParameterFloatAttributes().withLabel("Hz")));

    // Phaser parameters
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"phaser_stages", 1}, "Stages",
        juce::StringArray{"2", "4", "6", "8", "12"}, 2));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"center_freq", 1}, "Center Freq",
        juce::NormalisableRange<float>(100.0f, 8000.0f, 1.0f, 0.35f), 900.0f,
        juce::AudioParameterFloatAttributes().withLabel("Hz")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"range", 1}, "Range",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 70.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    addStandardMixOutputParams(layout, 50.0f, 0.0f);
    return layout;
}

ModulationSuiteDevice::ModulationSuiteDevice()
    : NativeDeviceBase(createParameterLayout(), false, true) {
    rateParam_ = registerSmoothedParam("rate", 0.02);
    depthParam_ = registerSmoothedParam("depth", 0.015);
    hpWetParam_ = registerSmoothedParam("hp_wet", 0.02);
    feedbackParam_ = registerSmoothedParam("feedback", 0.02);
    stereoPhaseParam_ = registerSmoothedParam("stereo_phase", 0.02);

    chorusDelayParam_ = registerSmoothedParam("chorus_delay", 0.025);
    widthParam_ = registerSmoothedParam("width", 0.02);
    warmthParam_ = registerSmoothedParam("warmth", 0.02);

    flangerDelayParam_ = registerSmoothedParam("flanger_delay", 0.025);
    dampParam_ = registerSmoothedParam("damp", 0.02);

    centerFreqParam_ = registerSmoothedParam("center_freq", 0.02);
    rangeParam_ = registerSmoothedParam("range", 0.02);
}

double ModulationSuiteDevice::divisionIndexToBeats(int idx, const MusicalContext& ctx) noexcept {
    const double barBeats = (ctx.timeSigNumerator > 0 && ctx.timeSigDenominator > 0)
                                ? (static_cast<double>(ctx.timeSigNumerator) * 4.0 / static_cast<double>(ctx.timeSigDenominator))
                                : 4.0;
    switch (idx) {
        case 0: return 0.125;
        case 1: return 1.0 / 6.0;
        case 2: return 0.25;
        case 3: return 1.0 / 3.0;
        case 4: return 0.5;
        case 5: return 2.0 / 3.0;
        case 6: return 1.0;
        case 7: return 2.0;
        case 8: return barBeats;
        case 9: return barBeats * 2.0;
        default: return 1.0;
    }
}

float ModulationSuiteDevice::readCubic(const std::vector<float>& buf, int mask, int writePos, float delaySamples) noexcept {
    const float clampedDelay = std::clamp(delaySamples, 1.0f, static_cast<float>(mask - 4));
    const int intDelay = static_cast<int>(clampedDelay);
    const float frac = clampedDelay - static_cast<float>(intDelay);

    const int i0 = (writePos - intDelay + 1) & mask;
    const int i1 = (writePos - intDelay) & mask;
    const int i2 = (writePos - intDelay - 1) & mask;
    const int i3 = (writePos - intDelay - 2) & mask;

    const float y0 = buf[static_cast<size_t>(i0)];
    const float y1 = buf[static_cast<size_t>(i1)];
    const float y2 = buf[static_cast<size_t>(i2)];
    const float y3 = buf[static_cast<size_t>(i3)];

    // 4-point Catmull-Rom cubic interpolation
    const float c0 = y1;
    const float c1 = 0.5f * (y2 - y0);
    const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
    const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
    return ((c3 * frac + c2) * frac + c1) * frac + c0;
}

void ModulationSuiteDevice::prepareNative(double sampleRate, int /*maxBlockSize*/) {
    sampleRate_ = std::max(8000.0, sampleRate);
    // Power-of-2 delay buffer covering >= 120 ms even at 192 kHz
    const int minCap = static_cast<int>(sampleRate_ * 0.15) + 32;
    int cap = 1024;
    while (cap < minCap) cap <<= 1;

    delayLineL_.assign(static_cast<size_t>(cap), 0.0f);
    delayLineR_.assign(static_cast<size_t>(cap), 0.0f);
    delayMask_ = cap - 1;
    delayWritePos_ = 0;
}

void ModulationSuiteDevice::resetNative() {
    std::fill(delayLineL_.begin(), delayLineL_.end(), 0.0f);
    std::fill(delayLineR_.begin(), delayLineR_.end(), 0.0f);
    delayWritePos_ = 0;
    lfoPhase_ = 0.0;
    fbStateL_ = 0.0f;
    fbStateR_ = 0.0f;
    warmthFilterL_.reset();
    warmthFilterR_.reset();
    dampFilterL_.reset();
    dampFilterR_.reset();
    hpWetFilterL_.reset();
    hpWetFilterR_.reset();
    for (auto& s : phaserL_) s.reset();
    for (auto& s : phaserR_) s.reset();
}

void ModulationSuiteDevice::processNativeBlock(juce::AudioBuffer<float>& buffer,
                                               juce::MidiBuffer& /*midiMessages*/,
                                               const MusicalContext& ctx) {
    const int numSamples = buffer.getNumSamples();
    const int numCh = std::min(2, buffer.getNumChannels());
    if (numSamples <= 0 || numCh <= 0 || delayMask_ <= 0) return;

    const int modeIdx = static_cast<int>(std::lround(getParamValue("mode", 0.0f)));
    const bool sync = getParamValue("sync", 0.0f) >= 0.5f;
    const int divIdx = static_cast<int>(std::lround(getParamValue("division", 6.0f)));
    const bool throughZero = getParamValue("through_zero", 0.0f) >= 0.5f;

    const int chorusVoiceChoice = static_cast<int>(std::lround(getParamValue("chorus_voices", 1.0f)));
    static constexpr int kVoiceTable[3] = {2, 4, 6};
    const int numVoices = kVoiceTable[std::clamp(chorusVoiceChoice, 0, 2)];

    const int phaserStageChoice = static_cast<int>(std::lround(getParamValue("phaser_stages", 2.0f)));
    static constexpr int kStageTable[5] = {2, 4, 6, 8, 12};
    const int numStages = kStageTable[std::clamp(phaserStageChoice, 0, 4)];

    const double bpm = std::clamp(ctx.bpm, 20.0, 400.0);
    const double beatsPerCycle = divisionIndexToBeats(divIdx, ctx);
    const double syncedHz = (bpm / 60.0) / std::max(0.03125, beatsPerCycle);

    if (sync && ctx.isPlaying) {
        const double rawCycles = ctx.ppqPosition / std::max(0.03125, beatsPerCycle);
        lfoPhase_ = rawCycles - std::floor(rawCycles);
    }

    float* chL = buffer.getWritePointer(0);
    float* chR = (numCh > 1) ? buffer.getWritePointer(1) : nullptr;

    float lastLfoL = 0.0f;
    float lastLfoR = 0.0f;
    float lastFb = 0.0f;
    float lastDepth = 0.55f;
    float lastDelayMs = 14.0f;
    float lastCenterFreq = 900.0f;
    float lastRange = 0.7f;

    for (int i = 0; i < numSamples; ++i) {
        const double freeHz = static_cast<double>(rateParam_->getNext());
        const double hz = sync ? syncedHz : freeHz;
        const float depth = std::clamp(depthParam_->getNext() * 0.01f, 0.0f, 1.0f);
        const float fb = std::clamp(feedbackParam_->getNext() * 0.01f, -0.95f, 0.95f);
        const float stereoPhase01 = stereoPhaseParam_->getNext() / 360.0f;
        const float hpCoeff = onePoleCoeff(hpWetParam_->getNext(), sampleRate_);

        const float chorusDelayMs = chorusDelayParam_->getNext();
        const float width = std::clamp(widthParam_->getNext() * 0.01f, 0.0f, 1.0f);
        const float warmthCoeff = onePoleCoeff(warmthParam_->getNext(), sampleRate_);

        const float flangerDelayMs = flangerDelayParam_->getNext();
        const float dampCoeff = onePoleCoeff(dampParam_->getNext(), sampleRate_);

        const float centerFreq = centerFreqParam_->getNext();
        const float range = std::clamp(rangeParam_->getNext() * 0.01f, 0.0f, 1.0f);

        const float inL = chL[i];
        const float inR = (chR != nullptr) ? chR[i] : inL;

        const float lfoL = std::sin(kTwoPi * static_cast<float>(lfoPhase_));
        const float lfoR = std::sin(kTwoPi * (static_cast<float>(lfoPhase_) + stereoPhase01));

        float wetL = 0.0f;
        float wetR = 0.0f;

        if (modeIdx == static_cast<int>(Mode::Chorus)) {
            // Write input + soft-clipped BBD feedback into stereo delay lines
            const float writeL = sanitizeFloat(inL + std::tanh(fbStateL_ * 0.9f) * fb);
            const float writeR = sanitizeFloat(inR + std::tanh(fbStateR_ * 0.9f) * fb);
            delayLineL_[static_cast<size_t>(delayWritePos_)] = writeL;
            delayLineR_[static_cast<size_t>(delayWritePos_)] = writeR;

            float sumL = 0.0f;
            float sumR = 0.0f;
            const float voiceNorm = 1.0f / static_cast<float>(numVoices);
            const float modSwingMs = depth * 4.5f;

            for (int v = 0; v < numVoices; ++v) {
                const float vPhase = static_cast<float>(v) / static_cast<float>(numVoices);
                const float lfoVL = std::sin(kTwoPi * (static_cast<float>(lfoPhase_) + vPhase));
                const float lfoVR = std::sin(kTwoPi * (static_cast<float>(lfoPhase_) + vPhase + width * 0.25f));

                const float dMsL = std::clamp(chorusDelayMs + lfoVL * modSwingMs, 1.0f, 45.0f);
                const float dMsR = std::clamp(chorusDelayMs + lfoVR * modSwingMs, 1.0f, 45.0f);

                const float tapL = readCubic(delayLineL_, delayMask_, delayWritePos_,
                                             dMsL * static_cast<float>(sampleRate_ * 0.001));
                const float tapR = readCubic(delayLineR_, delayMask_, delayWritePos_,
                                             dMsR * static_cast<float>(sampleRate_ * 0.001));
                sumL += tapL;
                sumR += tapR;
            }

            // Subtle BBD saturation + Warmth LP
            sumL = std::tanh(sumL * voiceNorm * 1.15f) * 0.9f;
            sumR = std::tanh(sumR * voiceNorm * 1.15f) * 0.9f;

            wetL = warmthFilterL_.processLP(sumL, warmthCoeff);
            wetR = warmthFilterR_.processLP(sumR, warmthCoeff);
            fbStateL_ = wetL;
            fbStateR_ = wetR;
            lastDelayMs = chorusDelayMs;
        } else if (modeIdx == static_cast<int>(Mode::Flanger)) {
            const float writeL = sanitizeFloat(inL + std::tanh(fbStateL_ * 0.9f) * fb);
            const float writeR = sanitizeFloat(inR + std::tanh(fbStateR_ * 0.9f) * fb);
            delayLineL_[static_cast<size_t>(delayWritePos_)] = writeL;
            delayLineR_[static_cast<size_t>(delayWritePos_)] = writeR;

            if (throughZero) {
                const float refMs = std::clamp(flangerDelayMs, 1.5f, 12.0f);
                const float swingMs = depth * std::min(refMs - 0.1f, 4.0f);
                const float modMsL = std::clamp(refMs + lfoL * swingMs, 0.05f, 20.0f);
                const float modMsR = std::clamp(refMs + lfoR * swingMs, 0.05f, 20.0f);

                const float refSamples = refMs * static_cast<float>(sampleRate_ * 0.001);
                const float refL = readCubic(delayLineL_, delayMask_, delayWritePos_, refSamples);
                const float refR = readCubic(delayLineR_, delayMask_, delayWritePos_, refSamples);

                const float tapL = readCubic(delayLineL_, delayMask_, delayWritePos_,
                                             modMsL * static_cast<float>(sampleRate_ * 0.001));
                const float tapR = readCubic(delayLineR_, delayMask_, delayWritePos_,
                                             modMsR * static_cast<float>(sampleRate_ * 0.001));

                // Subtracting reference from modulated tap produces true zero-crossing cancellation
                wetL = 0.7f * (tapL - refL);
                wetR = 0.7f * (tapR - refR);
                fbStateL_ = dampFilterL_.processLP(tapL, dampCoeff);
                fbStateR_ = dampFilterR_.processLP(tapR, dampCoeff);
            } else {
                const float lfo01L = 0.5f * (1.0f + lfoL);
                const float lfo01R = 0.5f * (1.0f + lfoR);
                const float minMs = 0.1f;
                const float spanMs = std::max(0.05f, flangerDelayMs - minMs);
                const float modMsL = minMs + spanMs * (0.5f * (1.0f - depth) + depth * lfo01L);
                const float modMsR = minMs + spanMs * (0.5f * (1.0f - depth) + depth * lfo01R);

                const float tapL = readCubic(delayLineL_, delayMask_, delayWritePos_,
                                             modMsL * static_cast<float>(sampleRate_ * 0.001));
                const float tapR = readCubic(delayLineR_, delayMask_, delayWritePos_,
                                             modMsR * static_cast<float>(sampleRate_ * 0.001));

                wetL = dampFilterL_.processLP(tapL, dampCoeff);
                wetR = dampFilterR_.processLP(tapR, dampCoeff);
                fbStateL_ = wetL;
                fbStateR_ = wetR;
            }
            lastDelayMs = flangerDelayMs;
        } else { // Phaser
            const float octaves = range * depth * 2.5f;
            const float freqL = std::clamp(centerFreq * std::pow(2.0f, lfoL * octaves),
                                           30.0f, static_cast<float>(sampleRate_ * 0.42));
            const float freqR = std::clamp(centerFreq * std::pow(2.0f, lfoR * octaves),
                                           30.0f, static_cast<float>(sampleRate_ * 0.42));

            const float tL = std::tan(kPi * freqL / static_cast<float>(sampleRate_));
            const float tR = std::tan(kPi * freqR / static_cast<float>(sampleRate_));
            const float aL = std::clamp((1.0f - tL) / (1.0f + tL), -0.99f, 0.99f);
            const float aR = std::clamp((1.0f - tR) / (1.0f + tR), -0.99f, 0.99f);

            float sigL = sanitizeFloat(inL + std::tanh(fbStateL_ * 0.85f) * fb);
            float sigR = sanitizeFloat(inR + std::tanh(fbStateR_ * 0.85f) * fb);

            for (int s = 0; s < numStages; ++s) {
                sigL = phaserL_[static_cast<size_t>(s)].process(sigL, aL);
                sigR = phaserR_[static_cast<size_t>(s)].process(sigR, aR);
            }

            fbStateL_ = sanitizeFloat(sigL);
            fbStateR_ = sanitizeFloat(sigR);

            // Classic phaser notch blend (input + all-pass shifted output)
            wetL = 0.5f * (inL + sigL);
            wetR = 0.5f * (inR + sigR);
        }

        // Wet high-pass filter (20..500 Hz)
        wetL = sanitizeFloat(hpWetFilterL_.processHP(wetL, hpCoeff));
        wetR = sanitizeFloat(hpWetFilterR_.processHP(wetR, hpCoeff));

        chL[i] = wetL;
        if (chR != nullptr) {
            chR[i] = wetR;
        }

        delayWritePos_ = (delayWritePos_ + 1) & delayMask_;

        lfoPhase_ += hz / sampleRate_;
        if (lfoPhase_ >= 1.0) {
            lfoPhase_ -= std::floor(lfoPhase_);
        }

        if ((i & 15) == 0) {
            pushScopeSample(0.5f * (wetL + wetR));
        }

        lastLfoL = lfoL;
        lastLfoR = lfoR;
        lastFb = fb;
        lastDepth = depth;
        lastCenterFreq = centerFreq;
        lastRange = range;
    }

    telMode_.store(modeIdx, std::memory_order_relaxed);
    telLfoL_.store(lastLfoL, std::memory_order_relaxed);
    telLfoR_.store(lastLfoR, std::memory_order_relaxed);
    telFeedback_.store(lastFb, std::memory_order_relaxed);
    telDepth_.store(lastDepth, std::memory_order_relaxed);
    telDelayMs_.store(lastDelayMs, std::memory_order_relaxed);
    telCenterFreq_.store(lastCenterFreq, std::memory_order_relaxed);
    telRange_.store(lastRange, std::memory_order_relaxed);
    telVoices_.store(numVoices, std::memory_order_relaxed);
    telStages_.store(numStages, std::memory_order_relaxed);
    telThroughZero_.store(throughZero, std::memory_order_relaxed);
}

ModulationSuiteDevice::UiTelemetry ModulationSuiteDevice::getUiTelemetry() const noexcept {
    UiTelemetry t;
    t.mode = telMode_.load(std::memory_order_relaxed);
    t.lfoL = telLfoL_.load(std::memory_order_relaxed);
    t.lfoR = telLfoR_.load(std::memory_order_relaxed);
    t.feedback = telFeedback_.load(std::memory_order_relaxed);
    t.depth = telDepth_.load(std::memory_order_relaxed);
    t.delayMs = telDelayMs_.load(std::memory_order_relaxed);
    t.centerFreq = telCenterFreq_.load(std::memory_order_relaxed);
    t.range = telRange_.load(std::memory_order_relaxed);
    t.voices = telVoices_.load(std::memory_order_relaxed);
    t.stages = telStages_.load(std::memory_order_relaxed);
    t.throughZero = telThroughZero_.load(std::memory_order_relaxed);
    return t;
}

std::vector<NativeDeviceBase::FactoryPreset> ModulationSuiteDevice::getFactoryPresets() const {
    return {
        {"Lush 4-Voice Chorus", {
            {"mode", 0.0f}, {"sync", 0.0f}, {"rate", 0.55f}, {"depth", 60.0f},
            {"chorus_voices", 1.0f}, {"chorus_delay", 14.0f}, {"width", 90.0f},
            {"warmth", 8500.0f}, {"feedback", 15.0f}, {"hp_wet", 60.0f},
            {"mix", 50.0f}, {"output_gain", 0.0f}
        }},
        {"Juno Ensemble", {
            {"mode", 0.0f}, {"sync", 0.0f}, {"rate", 0.40f}, {"depth", 75.0f},
            {"chorus_voices", 2.0f}, {"chorus_delay", 18.0f}, {"width", 100.0f},
            {"warmth", 6200.0f}, {"feedback", 10.0f}, {"hp_wet", 80.0f},
            {"mix", 55.0f}, {"output_gain", 0.0f}
        }},
        {"Jet Through-Zero", {
            {"mode", 1.0f}, {"sync", 0.0f}, {"rate", 0.25f}, {"depth", 85.0f},
            {"flanger_delay", 3.5f}, {"through_zero", 1.0f}, {"feedback", 75.0f},
            {"stereo_phase", 60.0f}, {"damp", 10000.0f}, {"hp_wet", 50.0f},
            {"mix", 50.0f}, {"output_gain", 0.0f}
        }},
        {"Metallic Comb", {
            {"mode", 1.0f}, {"sync", 0.0f}, {"rate", 0.80f}, {"depth", 50.0f},
            {"flanger_delay", 1.8f}, {"through_zero", 0.0f}, {"feedback", -85.0f},
            {"stereo_phase", 120.0f}, {"damp", 12000.0f}, {"hp_wet", 40.0f},
            {"mix", 50.0f}, {"output_gain", 0.0f}
        }},
        {"6-Stage Analog Phaser", {
            {"mode", 2.0f}, {"sync", 0.0f}, {"rate", 0.45f}, {"depth", 70.0f},
            {"phaser_stages", 2.0f}, {"center_freq", 950.0f}, {"range", 75.0f},
            {"feedback", 55.0f}, {"stereo_phase", 90.0f}, {"hp_wet", 50.0f},
            {"mix", 50.0f}, {"output_gain", 0.0f}
        }},
        {"12-Stage Deep Space", {
            {"mode", 2.0f}, {"sync", 1.0f}, {"division", 8.0f}, {"depth", 85.0f},
            {"phaser_stages", 4.0f}, {"center_freq", 700.0f}, {"range", 90.0f},
            {"feedback", -75.0f}, {"stereo_phase", 180.0f}, {"hp_wet", 40.0f},
            {"mix", 60.0f}, {"output_gain", 0.0f}
        }},
        {"Subtle Stereo Widener", {
            {"mode", 0.0f}, {"sync", 0.0f}, {"rate", 0.25f}, {"depth", 30.0f},
            {"chorus_voices", 0.0f}, {"chorus_delay", 10.0f}, {"width", 100.0f},
            {"warmth", 12000.0f}, {"feedback", 0.0f}, {"hp_wet", 90.0f},
            {"mix", 35.0f}, {"output_gain", 0.0f}
        }}
    };
}

} // namespace angeldaw
