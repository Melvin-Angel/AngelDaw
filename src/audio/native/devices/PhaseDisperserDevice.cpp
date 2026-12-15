#include "PhaseDisperserDevice.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

namespace {
constexpr float kTwoPi = 6.28318530717958647692f;
} // namespace

void PhaseDisperserDevice::AllPassBiquad::setAllPass(double sr, float freqHz, float q) noexcept {
    const float fs = static_cast<float>(std::max(8000.0, sr));
    const float fc = std::clamp(freqHz, 30.0f, 0.44f * fs);
    const float Q = std::clamp(q, 0.35f, 8.0f);
    const float w0 = kTwoPi * fc / fs;
    const float cosW = std::cos(w0);
    const float sinW = std::sin(w0);
    const float alpha = sinW / (2.0f * Q);
    const float a0 = 1.0f + alpha;
    b0 = (1.0f - alpha) / a0;
    b1 = (-2.0f * cosW) / a0;
    b2 = (1.0f + alpha) / a0;
    a1 = (-2.0f * cosW) / a0;
    a2 = (1.0f - alpha) / a0;
}

juce::AudioProcessorValueTreeState::ParameterLayout PhaseDisperserDevice::createParameterLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    juce::NormalisableRange<float> dispFreqRange(40.0f, 8000.0f, 0.5f);
    dispFreqRange.setSkewForCentre(350.0f);
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"disp_freq", 1}, "Disperse Freq", dispFreqRange, 220.0f,
        juce::AudioParameterFloatAttributes().withLabel("Hz")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"disp_pinch", 1}, "Pinch",
        juce::NormalisableRange<float>(0.4f, 4.5f, 0.05f), 1.2f));

    layout.add(std::make_unique<juce::AudioParameterInt>(
        juce::ParameterID{"disp_stages", 1}, "Stages", 0, kMaxAllPassStages, 8));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"comb_mix", 1}, "Comb Mix",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.5f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    juce::NormalisableRange<float> combFreqRange(30.0f, 2000.0f, 0.5f);
    combFreqRange.setSkewForCentre(180.0f);
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"comb_freq", 1}, "Comb Pitch", combFreqRange, 110.0f,
        juce::AudioParameterFloatAttributes().withLabel("Hz")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"comb_fb", 1}, "Comb Feedback",
        juce::NormalisableRange<float>(-90.0f, 90.0f, 0.5f), 55.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    juce::NormalisableRange<float> combDampRange(500.0f, 18000.0f, 10.0f);
    combDampRange.setSkewForCentre(4500.0f);
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"comb_damp", 1}, "Comb Damp", combDampRange, 6000.0f,
        juce::AudioParameterFloatAttributes().withLabel("Hz")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"ring_mix", 1}, "Ring Mod",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.5f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    juce::NormalisableRange<float> ringFreqRange(5.0f, 4000.0f, 0.5f);
    ringFreqRange.setSkewForCentre(220.0f);
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"ring_freq", 1}, "Ring Freq", ringFreqRange, 160.0f,
        juce::AudioParameterFloatAttributes().withLabel("Hz")));

    addStandardMixOutputParams(layout, 100.0f, 0.0f);
    return layout;
}

PhaseDisperserDevice::PhaseDisperserDevice()
    : NativeDeviceBase(createParameterLayout(), false, true) {
    auto& apvts = getApvts();
    dispFreqHz_   = registerSmoothedParam("disp_freq", 0.015);
    dispPinch_    = registerSmoothedParam("disp_pinch", 0.015);
    dispStages_   = apvts.getRawParameterValue("disp_stages");

    combMix_      = registerSmoothedParam("comb_mix", 0.015);
    combFreqHz_   = registerSmoothedParam("comb_freq", 0.015);
    combFeedback_ = registerSmoothedParam("comb_fb", 0.015);
    combDampHz_   = registerSmoothedParam("comb_damp", 0.015);

    ringMix_      = registerSmoothedParam("ring_mix", 0.015);
    ringFreqHz_   = registerSmoothedParam("ring_freq", 0.015);
}

void PhaseDisperserDevice::prepareNative(double sampleRate, int /*maxBlockSize*/) {
    sampleRate_ = std::max(8000.0, sampleRate);
    // Max comb delay: 1/30 s (~33.3 ms) -> allocate generous power-of-2 buffer
    const int minCap = static_cast<int>(std::ceil(0.1 * sampleRate_)) + 16;
    int pow2Cap = 1024;
    while (pow2Cap < minCap) pow2Cap <<= 1;
    combBufL_.assign(static_cast<size_t>(pow2Cap), 0.0f);
    combBufR_.assign(static_cast<size_t>(pow2Cap), 0.0f);
    combMask_ = pow2Cap - 1;
    resetNative();
}

void PhaseDisperserDevice::resetNative() {
    for (auto& s : apL_) s.reset();
    for (auto& s : apR_) s.reset();
    std::fill(combBufL_.begin(), combBufL_.end(), 0.0f);
    std::fill(combBufR_.begin(), combBufR_.end(), 0.0f);
    combWritePos_ = 0;
    combLpL_ = combLpR_ = 0.0f;
    ringPhase_ = 0.0;
    coeffCounter_ = 0;
}

void PhaseDisperserDevice::processNativeBlock(juce::AudioBuffer<float>& buffer,
                                              juce::MidiBuffer& /*midiMessages*/,
                                              const MusicalContext& /*ctx*/) {
    const int numSamples = buffer.getNumSamples();
    const int numCh = std::min(2, buffer.getNumChannels());
    if (numSamples <= 0 || numCh <= 0) return;

    const int stages = std::clamp(
        static_cast<int>(std::lround(dispStages_->load(std::memory_order_relaxed))),
        0, kMaxAllPassStages);

    float* chL = buffer.getWritePointer(0);
    float* chR = (numCh > 1) ? buffer.getWritePointer(1) : chL;

    for (int i = 0; i < numSamples; ++i) {
        const float dFreq = dispFreqHz_->getNext();
        const float dPinch = dispPinch_->getNext();
        const float cMix = combMix_->getNext() * 0.01f;
        const float cFreq = std::max(30.0f, combFreqHz_->getNext());
        const float cFb = std::clamp(combFeedback_->getNext() * 0.01f, -0.90f, 0.90f);
        const float cDamp = combDampHz_->getNext();
        const float rMix = ringMix_->getNext() * 0.01f;
        const float rFreq = ringFreqHz_->getNext();

        if ((coeffCounter_++ & 15) == 0 && stages > 0) {
            for (int s = 0; s < stages; ++s) {
                apL_[static_cast<size_t>(s)].setAllPass(sampleRate_, dFreq, dPinch);
                apR_[static_cast<size_t>(s)].setAllPass(sampleRate_, dFreq * 1.015f, dPinch);
            }
        }

        const float inL = chL[i];
        const float inR = (numCh > 1) ? chR[i] : inL;

        // 1. Cascaded All-Pass Phase Disperser
        float xL = inL;
        float xR = inR;
        for (int s = 0; s < stages; ++s) {
            xL = apL_[static_cast<size_t>(s)].process(xL);
            xR = apR_[static_cast<size_t>(s)].process(xR);
        }

        // 2. Tuned Comb Resonator (with slight stereo detune for width)
        if (cMix > 0.0001f && combMask_ > 0) {
            const float delayL = std::clamp(static_cast<float>(sampleRate_ / cFreq), 2.0f, static_cast<float>(combMask_ - 2));
            const float delayR = std::clamp(static_cast<float>(sampleRate_ / (cFreq * 1.007f)), 2.0f, static_cast<float>(combMask_ - 2));

            auto readFrac = [&](const std::vector<float>& buf, float d) noexcept {
                const int d0 = static_cast<int>(d);
                const float f = d - static_cast<float>(d0);
                const int p0 = (combWritePos_ - d0) & combMask_;
                const int p1 = (combWritePos_ - d0 - 1) & combMask_;
                return buf[static_cast<size_t>(p0)] * (1.0f - f) + buf[static_cast<size_t>(p1)] * f;
            };

            const float tapL = readFrac(combBufL_, delayL);
            const float tapR = readFrac(combBufR_, delayR);

            const float dampAlpha = 1.0f - std::exp(-kTwoPi * std::clamp(cDamp, 200.0f, 18000.0f) / static_cast<float>(sampleRate_));
            combLpL_ += dampAlpha * (tapL - combLpL_);
            combLpR_ += dampAlpha * (tapR - combLpR_);

            const float writeL = std::tanh(xL + combLpL_ * cFb);
            const float writeR = std::tanh(xR + combLpR_ * cFb);
            combBufL_[static_cast<size_t>(combWritePos_)] = writeL;
            combBufR_[static_cast<size_t>(combWritePos_)] = writeR;
            combWritePos_ = (combWritePos_ + 1) & combMask_;

            xL = xL * (1.0f - cMix) + writeL * cMix;
            xR = xR * (1.0f - cMix) + writeR * cMix;
        }

        // 3. Ring Modulator
        if (rMix > 0.0001f) {
            const float carrier = std::sin(static_cast<float>(ringPhase_) * kTwoPi);
            ringPhase_ += static_cast<double>(rFreq) / sampleRate_;
            if (ringPhase_ >= 1.0) ringPhase_ -= 1.0;
            xL = xL * (1.0f - rMix) + (xL * carrier) * rMix;
            xR = xR * (1.0f - rMix) + (xR * carrier) * rMix;
        }

        chL[i] = xL;
        if (numCh > 1) chR[i] = xR;

        pushScopeSample(0.5f * (xL + xR));
        pushFftSample(0.5f * (inL + inR), 0.5f * (xL + xR));
    }
}

std::vector<NativeDeviceBase::FactoryPreset> PhaseDisperserDevice::getFactoryPresets() const {
    return {
        { "Liquid Bass Disperser", {
            {"disp_freq", 180.0f}, {"disp_pinch", 1.8f}, {"disp_stages", 12.0f},
            {"comb_mix", 0.0f}, {"ring_mix", 0.0f}, {"mix", 100.0f}, {"output_gain", 0.0f}
        }},
        { "Laser Kick Transient", {
            {"disp_freq", 320.0f}, {"disp_pinch", 2.4f}, {"disp_stages", 16.0f},
            {"comb_mix", 0.0f}, {"ring_mix", 0.0f}, {"mix", 100.0f}, {"output_gain", 0.0f}
        }},
        { "Metallic Comb Growl", {
            {"disp_freq", 260.0f}, {"disp_pinch", 1.2f}, {"disp_stages", 6.0f},
            {"comb_mix", 65.0f}, {"comb_freq", 130.0f}, {"comb_fb", 74.0f}, {"comb_damp", 7500.0f},
            {"ring_mix", 0.0f}, {"mix", 85.0f}, {"output_gain", -1.5f}
        }},
        { "Ring Mod Sci-Fi", {
            {"disp_freq", 420.0f}, {"disp_pinch", 1.5f}, {"disp_stages", 8.0f},
            {"comb_mix", 25.0f}, {"comb_freq", 220.0f}, {"comb_fb", -50.0f}, {"comb_damp", 9000.0f},
            {"ring_mix", 55.0f}, {"ring_freq", 185.0f}, {"mix", 80.0f}, {"output_gain", 0.0f}
        }}
    };
}

} // namespace angeldaw
