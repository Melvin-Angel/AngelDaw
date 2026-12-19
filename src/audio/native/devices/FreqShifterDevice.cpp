#include "FreqShifterDevice.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

FreqShifterDevice::FreqShifterDevice()
    : NativeDeviceBase(createParameterLayout(), false /* hasSidechainBus */, true /* useBaseMixAndOutput */) {
    shiftHzSmooth_  = registerSmoothedParam("shift_hz", 0.015);
    fineHzSmooth_   = registerSmoothedParam("fine_hz", 0.015);
    spreadSmooth_   = registerSmoothedParam("spread", 0.020);
    lfoRateSmooth_  = registerSmoothedParam("lfo_rate", 0.020);
    lfoDepthSmooth_ = registerSmoothedParam("lfo_depth", 0.020);
    ringModParam_   = getApvts().getRawParameterValue("ring_mod");
}

juce::AudioProcessorValueTreeState::ParameterLayout FreqShifterDevice::createParameterLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"shift_hz", 1}, "Shift",
        juce::NormalisableRange<float>(-500.0f, 500.0f, 0.5f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("Hz")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"fine_hz", 1}, "Fine",
        juce::NormalisableRange<float>(-10.0f, 10.0f, 0.05f), 1.5f,
        juce::AudioParameterFloatAttributes().withLabel("Hz")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"spread", 1}, "Spread",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.5f), 45.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"lfo_rate", 1}, "LFO Rate",
        juce::NormalisableRange<float>(0.05f, 12.0f, 0.05f), 0.45f,
        juce::AudioParameterFloatAttributes().withLabel("Hz")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"lfo_depth", 1}, "LFO Depth",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.5f), 12.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    addStandardMixOutputParams(layout, 65.0f, 0.0f);

    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"ring_mod", 1}, "Ring Mod", false));

    return layout;
}

void FreqShifterDevice::prepareNative(double /*sampleRate*/, int /*maxBlockSize*/) {
    resetNative();
}

void FreqShifterDevice::resetNative() {
    hilbertL_.reset();
    hilbertR_.reset();
    oscPhaseL_ = 0.0;
    oscPhaseR_ = 0.0;
    lfoPhase_ = 0.0;
}

void FreqShifterDevice::processNativeBlock(juce::AudioBuffer<float>& buffer,
                                           juce::MidiBuffer& /*midiMessages*/,
                                           const MusicalContext& /*ctx*/) {
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    const int numCh = buffer.getNumChannels();
    if (numSamples <= 0 || numCh <= 0) return;

    const double sr = std::max(8000.0, getSampleRate());
    constexpr double kTwoPi = 6.28318530717958647692;
    const bool ringMod = ringModParam_ && (ringModParam_->load(std::memory_order_relaxed) >= 0.5f);

    float* chL = buffer.getWritePointer(0);
    float* chR = (numCh > 1) ? buffer.getWritePointer(1) : nullptr;

    for (int i = 0; i < numSamples; ++i) {
        const float shiftHz  = shiftHzSmooth_->getNext();
        const float fineHz   = fineHzSmooth_->getNext();
        const float spread   = std::clamp(spreadSmooth_->getNext() * 0.01f, 0.0f, 1.0f);
        const float lfoRate  = std::clamp(lfoRateSmooth_->getNext(), 0.05f, 12.0f);
        const float lfoDepth = std::clamp(lfoDepthSmooth_->getNext() * 0.01f, 0.0f, 1.0f);

        lfoPhase_ += (kTwoPi * static_cast<double>(lfoRate)) / sr;
        if (lfoPhase_ >= kTwoPi) lfoPhase_ -= kTwoPi;
        const double lfoModHz = std::sin(lfoPhase_) * static_cast<double>(lfoDepth) * 40.0;

        const double baseHz = static_cast<double>(shiftHz + fineHz) + lfoModHz;
        const double freqL = baseHz;
        const double freqR = baseHz * (1.0 - 2.0 * static_cast<double>(spread));

        oscPhaseL_ += (kTwoPi * freqL) / sr;
        oscPhaseR_ += (kTwoPi * freqR) / sr;
        if (oscPhaseL_ >= kTwoPi) oscPhaseL_ -= kTwoPi;
        else if (oscPhaseL_ < 0.0) oscPhaseL_ += kTwoPi;
        if (oscPhaseR_ >= kTwoPi) oscPhaseR_ -= kTwoPi;
        else if (oscPhaseR_ < 0.0) oscPhaseR_ += kTwoPi;

        const float inL = chL[i];
        const float inR = chR ? chR[i] : inL;

        float outL = 0.0f;
        float outR = 0.0f;
        if (ringMod) {
            outL = inL * static_cast<float>(std::cos(oscPhaseL_));
            outR = inR * static_cast<float>(std::cos(oscPhaseR_));
        } else {
            float iL = 0.0f, qL = 0.0f, iR = 0.0f, qR = 0.0f;
            hilbertL_.process(inL, iL, qL);
            hilbertR_.process(inR, iR, qR);
            outL = iL * static_cast<float>(std::cos(oscPhaseL_)) - qL * static_cast<float>(std::sin(oscPhaseL_));
            outR = iR * static_cast<float>(std::cos(oscPhaseR_)) - qR * static_cast<float>(std::sin(oscPhaseR_));
        }

        chL[i] = outL;
        if (chR) chR[i] = outR;
        pushScopeSample(0.5f * (outL + outR));
    }
}

std::vector<NativeDeviceBase::FactoryPreset> FreqShifterDevice::getFactoryPresets() const {
    return {
        {
            "Subtle Stereo Detune",
            { {"shift_hz", 0.0f}, {"fine_hz", 1.8f}, {"spread", 100.0f}, {"lfo_rate", 0.35f}, {"lfo_depth", 5.0f}, {"ring_mod", 0.0f}, {"mix", 50.0f}, {"output_gain", 0.0f} }
        },
        {
            "Barberpole Phaser Drift",
            { {"shift_hz", 0.0f}, {"fine_hz", 0.8f}, {"spread", 100.0f}, {"lfo_rate", 0.25f}, {"lfo_depth", 18.0f}, {"ring_mod", 0.0f}, {"mix", 50.0f}, {"output_gain", 0.0f} }
        },
        {
            "Cyberpunk Alien Ring",
            { {"shift_hz", 85.0f}, {"fine_hz", 0.0f}, {"spread", 60.0f}, {"lfo_rate", 1.8f}, {"lfo_depth", 35.0f}, {"ring_mod", 1.0f}, {"mix", 45.0f}, {"output_gain", 0.0f} }
        },
        {
            "Dystopian Metallic Bell",
            { {"shift_hz", 140.0f}, {"fine_hz", 2.5f}, {"spread", 85.0f}, {"lfo_rate", 0.6f}, {"lfo_depth", 10.0f}, {"ring_mod", 0.0f}, {"mix", 55.0f}, {"output_gain", 0.0f} }
        }
    };
}

} // namespace angeldaw
