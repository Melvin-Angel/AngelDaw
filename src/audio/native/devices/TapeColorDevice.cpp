#include "TapeColorDevice.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

TapeColorDevice::TapeColorDevice()
    : NativeDeviceBase(createParameterLayout(), false /* hasSidechainBus */, true /* useBaseMixAndOutput */) {
    wobbleSmooth_ = registerSmoothedParam("wobble", 0.020);
    driveSmooth_  = registerSmoothedParam("drive", 0.015);
    noiseSmooth_  = registerSmoothedParam("noise", 0.020);
    toneSmooth_   = registerSmoothedParam("tone", 0.020);
}

juce::AudioProcessorValueTreeState::ParameterLayout TapeColorDevice::createParameterLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"wobble", 1}, "Wobble",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.5f), 28.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"drive", 1}, "Tape Drive",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.5f), 32.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"noise", 1}, "Vinyl Noise",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.5f), 14.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    juce::NormalisableRange<float> toneRange(1200.0f, 18000.0f, 10.0f);
    toneRange.setSkewForCentre(6500.0f);
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"tone", 1}, "Tone", toneRange, 9500.0f,
        juce::AudioParameterFloatAttributes().withLabel("Hz")));

    addStandardMixOutputParams(layout, 100.0f, 0.0f);
    return layout;
}

void TapeColorDevice::prepareNative(double sampleRate, int /*maxBlockSize*/) {
    const int maxDelay = std::max(128, static_cast<int>(std::ceil(sampleRate * 0.030)) + 16);
    delayL_.assign(static_cast<size_t>(maxDelay), 0.0f);
    delayR_.assign(static_cast<size_t>(maxDelay), 0.0f);
    resetNative();
}

void TapeColorDevice::resetNative() {
    std::fill(delayL_.begin(), delayL_.end(), 0.0f);
    std::fill(delayR_.begin(), delayR_.end(), 0.0f);
    writePos_ = 0;
    wowPhase_ = 0.0f;
    flutterPhase_ = 0.0f;
    lpL_ = 0.0f;
    lpR_ = 0.0f;
    noiseLp_ = 0.0f;
}

void TapeColorDevice::processNativeBlock(juce::AudioBuffer<float>& buffer,
                                         juce::MidiBuffer& /*midiMessages*/,
                                         const MusicalContext& /*ctx*/) {
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    const int numChannels = buffer.getNumChannels();
    if (numSamples <= 0 || numChannels <= 0) return;

    const float sr = static_cast<float>(std::max(8000.0, getSampleRate()));
    const int bufSize = static_cast<int>(delayL_.size());
    float* chL = buffer.getWritePointer(0);
    float* chR = (numChannels > 1) ? buffer.getWritePointer(1) : nullptr;

    constexpr float kTwoPi = 6.28318530717958647692f;
    const float wowInc = kTwoPi * 0.65f / sr;
    const float flutterInc = kTwoPi * 6.8f / sr;

    for (int i = 0; i < numSamples; ++i) {
        const float wobble = std::clamp(wobbleSmooth_->getNext() * 0.01f, 0.0f, 1.0f);
        const float drive  = std::clamp(driveSmooth_->getNext() * 0.01f, 0.0f, 1.0f);
        const float noise  = std::clamp(noiseSmooth_->getNext() * 0.01f, 0.0f, 1.0f);
        const float toneHz = std::clamp(toneSmooth_->getNext(), 1200.0f, std::min(18000.0f, sr * 0.45f));

        float inL = chL[i];
        float inR = chR ? chR[i] : inL;

        // Dual-LFO wow + flutter tape pitch drift via modulated delay line
        wowPhase_ += wowInc;
        if (wowPhase_ >= kTwoPi) wowPhase_ -= kTwoPi;
        flutterPhase_ += flutterInc;
        if (flutterPhase_ >= kTwoPi) flutterPhase_ -= kTwoPi;

        if (bufSize > 8) {
            delayL_[static_cast<size_t>(writePos_)] = inL;
            delayR_[static_cast<size_t>(writePos_)] = inR;

            const float wowVal = std::sin(wowPhase_) * 0.72f + std::sin(flutterPhase_) * 0.28f;
            const float delayMs = 4.0f + wobble * (3.8f + 3.2f * wowVal);
            const float delaySamples = std::clamp(delayMs * 0.001f * sr, 1.0f, static_cast<float>(bufSize - 3));
            float readPos = static_cast<float>(writePos_) - delaySamples;
            if (readPos < 0.0f) readPos += static_cast<float>(bufSize);
            const int i0 = static_cast<int>(readPos) % bufSize;
            const int i1 = (i0 + 1) % bufSize;
            const float frac = readPos - std::floor(readPos);
            inL = delayL_[static_cast<size_t>(i0)] + frac * (delayL_[static_cast<size_t>(i1)] - delayL_[static_cast<size_t>(i0)]);
            inR = delayR_[static_cast<size_t>(i0)] + frac * (delayR_[static_cast<size_t>(i1)] - delayR_[static_cast<size_t>(i0)]);

            writePos_ = (writePos_ + 1) % bufSize;
        }

        // Warm asymmetric tape saturation
        const float preGain = 1.0f + drive * 3.8f;
        const float normComp = 1.0f / std::tanh(preGain);
        inL = std::tanh(inL * preGain + drive * 0.06f) * normComp - drive * 0.04f;
        inR = std::tanh(inR * preGain + drive * 0.06f) * normComp - drive * 0.04f;

        // Subtle vinyl/tape noise bed (pinkish filtered noise)
        if (noise > 0.001f) {
            rngState_ = rngState_ * 1664525u + 1013904223u;
            const float white = (static_cast<float>(static_cast<int32_t>(rngState_)) * 4.656612873e-10f);
            noiseLp_ += 0.18f * (white - noiseLp_);
            const float nSig = noiseLp_ * (noise * 0.018f);
            inL += nSig;
            inR += nSig * 0.92f;
        }

        // Vintage tape head HF rolloff
        const float lpCoeff = 1.0f - std::exp(-kTwoPi * toneHz / sr);
        lpL_ += lpCoeff * (inL - lpL_);
        lpR_ += lpCoeff * (inR - lpR_);

        chL[i] = lpL_;
        if (chR) chR[i] = lpR_;
        pushScopeSample(0.5f * (lpL_ + lpR_));
    }
}

std::vector<NativeDeviceBase::FactoryPreset> TapeColorDevice::getFactoryPresets() const {
    return {
        {
            "Don Toliver Tape Drift",
            { {"wobble", 46.0f}, {"drive", 38.0f}, {"noise", 16.0f}, {"tone", 6800.0f}, {"mix", 100.0f}, {"output_gain", 0.0f} }
        },
        {
            "Vintage Vinyl Keys",
            { {"wobble", 32.0f}, {"drive", 28.0f}, {"noise", 34.0f}, {"tone", 5200.0f}, {"mix", 100.0f}, {"output_gain", 0.0f} }
        },
        {
            "Astroworld Lo-Fi Wash",
            { {"wobble", 68.0f}, {"drive", 54.0f}, {"noise", 22.0f}, {"tone", 3800.0f}, {"mix", 100.0f}, {"output_gain", 0.0f} }
        },
        {
            "Subtle Analog Glue",
            { {"wobble", 10.0f}, {"drive", 22.0f}, {"noise", 4.0f}, {"tone", 13500.0f}, {"mix", 100.0f}, {"output_gain", 0.0f} }
        }
    };
}

} // namespace angeldaw
