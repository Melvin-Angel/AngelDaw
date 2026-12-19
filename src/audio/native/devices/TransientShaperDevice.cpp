#include "TransientShaperDevice.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

TransientShaperDevice::TransientShaperDevice()
    : NativeDeviceBase(createParameterLayout(), false /* hasSidechainBus */, true /* useBaseMixAndOutput */) {
    attackSmooth_  = registerSmoothedParam("attack", 0.015);
    sustainSmooth_ = registerSmoothedParam("sustain", 0.015);
    speedSmooth_   = registerSmoothedParam("speed", 0.020);
    softClipParam_ = getApvts().getRawParameterValue("soft_clip");
}

juce::AudioProcessorValueTreeState::ParameterLayout TransientShaperDevice::createParameterLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"attack", 1}, "Attack",
        juce::NormalisableRange<float>(-100.0f, 100.0f, 0.5f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"sustain", 1}, "Sustain",
        juce::NormalisableRange<float>(-100.0f, 100.0f, 0.5f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"speed", 1}, "Speed",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.5f), 50.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    addStandardMixOutputParams(layout, 100.0f, 0.0f);

    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"soft_clip", 1}, "Soft Clip", true));

    return layout;
}

void TransientShaperDevice::prepareNative(double /*sampleRate*/, int /*maxBlockSize*/) {
    resetNative();
}

void TransientShaperDevice::resetNative() {
    fastEnv_ = 0.0f;
    slowEnv_ = 0.0f;
    sustainEnv_ = 0.0f;
    gainSmooth_ = 1.0f;
}

void TransientShaperDevice::processNativeBlock(juce::AudioBuffer<float>& buffer,
                                               juce::MidiBuffer& /*midiMessages*/,
                                               const MusicalContext& /*ctx*/) {
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    const int numChannels = buffer.getNumChannels();
    if (numSamples <= 0 || numChannels <= 0) return;

    const float sr = static_cast<float>(std::max(8000.0, getSampleRate()));
    const bool softClip = softClipParam_ && (softClipParam_->load(std::memory_order_relaxed) >= 0.5f);

    float* chL = buffer.getWritePointer(0);
    float* chR = (numChannels > 1) ? buffer.getWritePointer(1) : nullptr;
    float maxGrDb = 0.0f;

    for (int i = 0; i < numSamples; ++i) {
        const float atkAmt = std::clamp(attackSmooth_->getNext() * 0.01f, -1.0f, 1.0f);
        const float susAmt = std::clamp(sustainSmooth_->getNext() * 0.01f, -1.0f, 1.0f);
        const float speed01 = std::clamp(speedSmooth_->getNext() * 0.01f, 0.0f, 1.0f);

        // Speed scales detector time constants: 0% = slow/wide, 100% = snappy/fast
        const float speedScale = 1.6f - 1.1f * speed01;
        const float fastAtkCoeff = 1.0f - std::exp(-1.0f / std::max(1.0f, 0.0012f * speedScale * sr));
        const float fastRelCoeff = 1.0f - std::exp(-1.0f / std::max(1.0f, 0.025f * speedScale * sr));
        const float slowAtkCoeff = 1.0f - std::exp(-1.0f / std::max(1.0f, 0.022f * speedScale * sr));
        const float slowRelCoeff = 1.0f - std::exp(-1.0f / std::max(1.0f, 0.140f * speedScale * sr));
        const float susRelCoeff  = 1.0f - std::exp(-1.0f / std::max(1.0f, 0.320f * speedScale * sr));

        const float inL = chL[i];
        const float inR = chR ? chR[i] : inL;
        const float det = std::max(std::abs(inL), std::abs(inR));

        fastEnv_ += (det > fastEnv_ ? fastAtkCoeff : fastRelCoeff) * (det - fastEnv_);
        slowEnv_ += (det > slowEnv_ ? slowAtkCoeff : slowRelCoeff) * (det - slowEnv_);
        sustainEnv_ += (det > sustainEnv_ ? slowAtkCoeff : susRelCoeff) * (det - sustainEnv_);

        const float denom = std::max(1.0e-5f, fastEnv_ + slowEnv_);
        // Positive diff = transient attack; negative diff = sustain/release body
        const float transientRatio = std::clamp((fastEnv_ - slowEnv_) / denom, 0.0f, 1.0f);
        const float sustainRatio = std::clamp((sustainEnv_ - fastEnv_) / std::max(1.0e-5f, sustainEnv_ + fastEnv_), 0.0f, 1.0f);

        // Map to dB gain: up to +/- 14 dB on transients and +/- 12 dB on sustain
        const float gainDb = (atkAmt * 14.0f * transientRatio) + (susAmt * 12.0f * sustainRatio);
        const float targetGain = std::pow(10.0f, std::clamp(gainDb, -18.0f, 18.0f) / 20.0f);
        gainSmooth_ += 0.08f * (targetGain - gainSmooth_);

        float outL = inL * gainSmooth_;
        float outR = inR * gainSmooth_;
        if (softClip) {
            outL = std::tanh(outL);
            outR = std::tanh(outR);
        }

        chL[i] = outL;
        if (chR) chR[i] = outR;
        if (gainDb < 0.0f) {
            maxGrDb = std::max(maxGrDb, -gainDb);
        }
        pushScopeSample(0.5f * (outL + outR));
    }

    setGainReductionDb(maxGrDb);
}

std::vector<NativeDeviceBase::FactoryPreset> TransientShaperDevice::getFactoryPresets() const {
    return {
        {
            "Drum Punch",
            { {"attack", 42.0f}, {"sustain", -14.0f}, {"speed", 65.0f}, {"soft_clip", 1.0f}, {"mix", 100.0f}, {"output_gain", 0.0f} }
        },
        {
            "808 Knock",
            { {"attack", 58.0f}, {"sustain", 10.0f}, {"speed", 45.0f}, {"soft_clip", 1.0f}, {"mix", 100.0f}, {"output_gain", 0.0f} }
        },
        {
            "Tight Dry Room",
            { {"attack", 10.0f}, {"sustain", -68.0f}, {"speed", 55.0f}, {"soft_clip", 1.0f}, {"mix", 100.0f}, {"output_gain", 0.0f} }
        },
        {
            "Lush Sustain Bloom",
            { {"attack", -25.0f}, {"sustain", 62.0f}, {"speed", 30.0f}, {"soft_clip", 1.0f}, {"mix", 100.0f}, {"output_gain", 0.0f} }
        }
    };
}

} // namespace angeldaw
