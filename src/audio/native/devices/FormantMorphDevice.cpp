#include "FormantMorphDevice.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

namespace {
constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 6.28318530717958647692f;

// 5-vowel formant frequency table (F1, F2, F3 in Hz) and relative gains: A, E, I, O, U
struct VowelFormants {
    float f[3];
    float g[3];
};

constexpr VowelFormants kVowels[5] = {
    { { 730.0f, 1090.0f, 2440.0f }, { 1.00f, 0.72f, 0.42f } }, // A ("ah")
    { { 530.0f, 1840.0f, 2480.0f }, { 0.95f, 0.78f, 0.48f } }, // E ("eh")
    { { 270.0f, 2290.0f, 3010.0f }, { 0.90f, 0.85f, 0.55f } }, // I ("ee")
    { { 570.0f,  840.0f, 2410.0f }, { 1.00f, 0.68f, 0.36f } }, // O ("oh")
    { { 300.0f,  870.0f, 2240.0f }, { 0.95f, 0.65f, 0.34f } }  // U ("oo")
};
} // namespace

void FormantMorphDevice::BandpassBiquad::setBandPass(double sr, float freqHz, float q) noexcept {
    const float fs = static_cast<float>(std::max(8000.0, sr));
    const float fc = std::clamp(freqHz, 60.0f, 0.44f * fs);
    const float Q = std::clamp(q, 1.0f, 20.0f);
    const float w0 = kTwoPi * fc / fs;
    const float cosW = std::cos(w0);
    const float sinW = std::sin(w0);
    const float alpha = sinW / (2.0f * Q);
    const float a0 = 1.0f + alpha;
    // Constant-0dB-peak bandpass
    b0 = alpha / a0;
    b1 = 0.0f;
    b2 = -alpha / a0;
    a1 = (-2.0f * cosW) / a0;
    a2 = (1.0f - alpha) / a0;
}

juce::AudioProcessorValueTreeState::ParameterLayout FormantMorphDevice::createParameterLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"vowel_morph", 1}, "Vowel Morph",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 25.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"formant_shift", 1}, "Formant Shift",
        juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("st")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"resonance", 1}, "Resonance",
        juce::NormalisableRange<float>(1.5f, 16.0f, 0.1f, 0.5f), 6.5f));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"drive", 1}, "Drive",
        juce::NormalisableRange<float>(0.0f, 24.0f, 0.1f), 4.0f,
        juce::AudioParameterFloatAttributes().withLabel("dB")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"spread", 1}, "Stereo Spread",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.5f), 20.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"lfo_rate", 1}, "LFO Rate",
        juce::NormalisableRange<float>(0.05f, 12.0f, 0.01f, 0.4f), 0.8f,
        juce::AudioParameterFloatAttributes().withLabel("Hz")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"lfo_depth", 1}, "LFO Depth",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.5f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"env_depth", 1}, "Env Follow",
        juce::NormalisableRange<float>(-100.0f, 100.0f, 0.5f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    addStandardMixOutputParams(layout, 75.0f, 0.0f);
    return layout;
}

FormantMorphDevice::FormantMorphDevice()
    : NativeDeviceBase(createParameterLayout(), false, true) {
    vowelMorph_   = registerSmoothedParam("vowel_morph", 0.015);
    formantShift_ = registerSmoothedParam("formant_shift", 0.015);
    resonance_    = registerSmoothedParam("resonance", 0.015);
    driveDb_      = registerSmoothedParam("drive", 0.015);
    spread_       = registerSmoothedParam("spread", 0.015);
    lfoRateHz_    = registerSmoothedParam("lfo_rate", 0.015);
    lfoDepth_     = registerSmoothedParam("lfo_depth", 0.015);
    envDepth_     = registerSmoothedParam("env_depth", 0.015);
}

void FormantMorphDevice::prepareNative(double sampleRate, int /*maxBlockSize*/) {
    sampleRate_ = std::max(8000.0, sampleRate);
    resetNative();
}

void FormantMorphDevice::resetNative() {
    for (auto& f : filtersL_) f.reset();
    for (auto& f : filtersR_) f.reset();
    lfoPhase_ = 0.0;
    envFollower_ = 0.0f;
    coeffUpdateCounter_ = 0;
}

void FormantMorphDevice::processNativeBlock(juce::AudioBuffer<float>& buffer,
                                            juce::MidiBuffer& /*midiMessages*/,
                                            const MusicalContext& /*ctx*/) {
    const int numSamples = buffer.getNumSamples();
    const int numCh = std::min(2, buffer.getNumChannels());
    if (numSamples <= 0 || numCh <= 0) return;

    float* chL = buffer.getWritePointer(0);
    float* chR = (numCh > 1) ? buffer.getWritePointer(1) : chL;

    const float envAtk = 1.0f - std::exp(-1.0f / static_cast<float>(0.004 * sampleRate_));
    const float envRel = 1.0f - std::exp(-1.0f / static_cast<float>(0.090 * sampleRate_));

    float gains[3] = { 1.0f, 0.72f, 0.42f };

    for (int i = 0; i < numSamples; ++i) {
        const float morphBase = vowelMorph_->getNext() * 0.01f;
        const float shiftSt = formantShift_->getNext();
        const float qVal = resonance_->getNext();
        const float driveGain = std::pow(10.0f, driveDb_->getNext() / 20.0f);
        const float spreadAmt = spread_->getNext() * 0.01f;
        const float lfoRate = lfoRateHz_->getNext();
        const float lfoDepth = lfoDepth_->getNext() * 0.01f;
        const float envDepth = envDepth_->getNext() * 0.01f;

        const float inL = chL[i];
        const float inR = (numCh > 1) ? chR[i] : inL;

        // Envelope follower
        const float peak = std::max(std::abs(inL), std::abs(inR));
        envFollower_ += ((peak > envFollower_) ? envAtk : envRel) * (peak - envFollower_);

        // LFO
        const float lfoVal = std::sin(static_cast<float>(lfoPhase_) * kTwoPi);
        lfoPhase_ += static_cast<double>(lfoRate) / sampleRate_;
        if (lfoPhase_ >= 1.0) lfoPhase_ -= 1.0;

        // Update formant filter coefficients every 16 samples for CPU efficiency
        if ((coeffUpdateCounter_++ & 15) == 0) {
            const float effMorph = std::clamp(
                morphBase + lfoVal * lfoDepth * 0.45f + envFollower_ * envDepth * 0.9f,
                0.0f, 1.0f);
            const float pos = effMorph * 4.0f;
            const int idx0 = std::clamp(static_cast<int>(pos), 0, 3);
            const int idx1 = idx0 + 1;
            const float frac = pos - static_cast<float>(idx0);

            const float shiftRatio = std::pow(2.0f, shiftSt / 12.0f);
            const float spreadRatioL = 1.0f - spreadAmt * 0.08f;
            const float spreadRatioR = 1.0f + spreadAmt * 0.08f;

            for (int b = 0; b < 3; ++b) {
                const float fInterp = kVowels[idx0].f[b] * (1.0f - frac) + kVowels[idx1].f[b] * frac;
                gains[b] = kVowels[idx0].g[b] * (1.0f - frac) + kVowels[idx1].g[b] * frac;
                filtersL_[static_cast<size_t>(b)].setBandPass(sampleRate_, fInterp * shiftRatio * spreadRatioL, qVal);
                filtersR_[static_cast<size_t>(b)].setBandPass(sampleRate_, fInterp * shiftRatio * spreadRatioR, qVal);
            }
        }

        // Pre-formant warm saturation
        const float satL = std::tanh(inL * driveGain);
        const float satR = std::tanh(inR * driveGain);

        float sumL = 0.0f;
        float sumR = 0.0f;
        for (int b = 0; b < 3; ++b) {
            sumL += filtersL_[static_cast<size_t>(b)].process(satL) * gains[b];
            sumR += filtersR_[static_cast<size_t>(b)].process(satR) * gains[b];
        }

        // Soft output normalization
        const float outL = std::tanh(sumL * 0.85f);
        const float outR = std::tanh(sumR * 0.85f);

        chL[i] = outL;
        if (numCh > 1) chR[i] = outR;

        pushScopeSample(0.5f * (outL + outR));
        pushFftSample(0.5f * (inL + inR), 0.5f * (outL + outR));
    }
}

std::vector<NativeDeviceBase::FactoryPreset> FormantMorphDevice::getFactoryPresets() const {
    return {
        { "Talkbox Bass", {
            {"vowel_morph", 18.0f}, {"formant_shift", -2.0f}, {"resonance", 8.5f},
            {"drive", 10.0f}, {"spread", 25.0f}, {"lfo_rate", 0.5f}, {"lfo_depth", 0.0f},
            {"env_depth", 65.0f}, {"mix", 85.0f}, {"output_gain", 1.5f}
        }},
        { "Growl Vowel Sweep", {
            {"vowel_morph", 45.0f}, {"formant_shift", -4.0f}, {"resonance", 11.0f},
            {"drive", 14.0f}, {"spread", 35.0f}, {"lfo_rate", 1.8f}, {"lfo_depth", 70.0f},
            {"env_depth", 20.0f}, {"mix", 90.0f}, {"output_gain", 1.0f}
        }},
        { "Alien Choir Pad", {
            {"vowel_morph", 62.0f}, {"formant_shift", 3.5f}, {"resonance", 9.0f},
            {"drive", 3.0f}, {"spread", 80.0f}, {"lfo_rate", 0.28f}, {"lfo_depth", 55.0f},
            {"env_depth", 0.0f}, {"mix", 70.0f}, {"output_gain", 2.0f}
        }},
        { "Subtle Vocal Presence", {
            {"vowel_morph", 30.0f}, {"formant_shift", 1.0f}, {"resonance", 3.5f},
            {"drive", 2.0f}, {"spread", 15.0f}, {"lfo_rate", 0.5f}, {"lfo_depth", 0.0f},
            {"env_depth", 15.0f}, {"mix", 35.0f}, {"output_gain", 0.5f}
        }}
    };
}

} // namespace angeldaw
