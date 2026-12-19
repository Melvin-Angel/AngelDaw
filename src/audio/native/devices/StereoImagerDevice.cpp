#include "StereoImagerDevice.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

StereoImagerDevice::StereoImagerDevice()
    : NativeDeviceBase(createParameterLayout(), false /* hasSidechainBus */, true /* useBaseMixAndOutput */) {
    widthSmooth_    = registerSmoothedParam("width", 0.015);
    monoFreqSmooth_ = registerSmoothedParam("mono_freq", 0.020);
    haasSmooth_     = registerSmoothedParam("haas_ms", 0.020);
    balanceSmooth_  = registerSmoothedParam("balance", 0.015);
}

juce::AudioProcessorValueTreeState::ParameterLayout StereoImagerDevice::createParameterLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"width", 1}, "Width",
        juce::NormalisableRange<float>(0.0f, 200.0f, 0.5f), 115.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    juce::NormalisableRange<float> mfRange(20.0f, 400.0f, 1.0f);
    mfRange.setSkewForCentre(120.0f);
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"mono_freq", 1}, "Mono Bass", mfRange, 120.0f,
        juce::AudioParameterFloatAttributes().withLabel("Hz")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"haas_ms", 1}, "Haas",
        juce::NormalisableRange<float>(0.0f, 25.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("ms")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"balance", 1}, "Balance",
        juce::NormalisableRange<float>(-100.0f, 100.0f, 0.5f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    addStandardMixOutputParams(layout, 100.0f, 0.0f);
    return layout;
}

void StereoImagerDevice::prepareNative(double sampleRate, int /*maxBlockSize*/) {
    const int maxDelay = std::max(64, static_cast<int>(std::ceil(sampleRate * 0.030)) + 8);
    haasBufR_.assign(static_cast<size_t>(maxDelay), 0.0f);
    resetNative();
}

void StereoImagerDevice::resetNative() {
    lpL_ = 0.0f;
    lpR_ = 0.0f;
    std::fill(haasBufR_.begin(), haasBufR_.end(), 0.0f);
    haasWritePos_ = 0;
}

void StereoImagerDevice::processNativeBlock(juce::AudioBuffer<float>& buffer,
                                            juce::MidiBuffer& /*midiMessages*/,
                                            const MusicalContext& /*ctx*/) {
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    if (numSamples <= 0 || buffer.getNumChannels() < 2) return;

    const float sr = static_cast<float>(std::max(8000.0, getSampleRate()));
    const int bufSize = static_cast<int>(haasBufR_.size());
    float* chL = buffer.getWritePointer(0);
    float* chR = buffer.getWritePointer(1);

    for (int i = 0; i < numSamples; ++i) {
        const float width = std::clamp(widthSmooth_->getNext() * 0.01f, 0.0f, 2.0f);
        const float monoHz = std::clamp(monoFreqSmooth_->getNext(), 20.0f, 400.0f);
        const float haasMs = std::clamp(haasSmooth_->getNext(), 0.0f, 25.0f);
        const float bal = std::clamp(balanceSmooth_->getNext() * 0.01f, -1.0f, 1.0f);

        const float inL = chL[i];
        const float inR = chR[i];

        // 1-pole complementary LP/HP crossover for phase-coherent mono-bass split
        const float coeff = 1.0f - std::exp(-6.2831853f * monoHz / sr);
        lpL_ += coeff * (inL - lpL_);
        lpR_ += coeff * (inR - lpR_);

        const float lowMono = 0.5f * (lpL_ + lpR_);
        const float hiL = inL - lpL_;
        float hiR = inR - lpR_;

        // Optional Haas micro-delay on high-band right channel
        if (bufSize > 4) {
            haasBufR_[static_cast<size_t>(haasWritePos_)] = hiR;
            if (haasMs > 0.05f) {
                const float delaySamples = std::clamp(haasMs * 0.001f * sr, 0.0f, static_cast<float>(bufSize - 2));
                float readPos = static_cast<float>(haasWritePos_) - delaySamples;
                if (readPos < 0.0f) readPos += static_cast<float>(bufSize);
                const int idx0 = static_cast<int>(readPos) % bufSize;
                const int idx1 = (idx0 + 1) % bufSize;
                const float frac = readPos - std::floor(readPos);
                hiR = haasBufR_[static_cast<size_t>(idx0)] + frac * (haasBufR_[static_cast<size_t>(idx1)] - haasBufR_[static_cast<size_t>(idx0)]);
            }
            haasWritePos_ = (haasWritePos_ + 1) % bufSize;
        }

        // Mid/Side width on high band
        const float mid = 0.5f * (hiL + hiR);
        const float side = 0.5f * (hiL - hiR) * width;
        float outL = lowMono + (mid + side);
        float outR = lowMono + (mid - side);

        // Stereo balance
        if (bal > 0.0f) outL *= (1.0f - bal);
        else if (bal < 0.0f) outR *= (1.0f + bal);

        chL[i] = outL;
        chR[i] = outR;
        pushScopeSample(0.5f * (outL + outR));
    }
}

std::vector<NativeDeviceBase::FactoryPreset> StereoImagerDevice::getFactoryPresets() const {
    return {
        {
            "Wide Mix + Mono Sub",
            { {"width", 135.0f}, {"mono_freq", 120.0f}, {"haas_ms", 0.0f}, {"balance", 0.0f}, {"mix", 100.0f}, {"output_gain", 0.0f} }
        },
        {
            "Club Mono-Bass (140Hz)",
            { {"width", 105.0f}, {"mono_freq", 140.0f}, {"haas_ms", 0.0f}, {"balance", 0.0f}, {"mix", 100.0f}, {"output_gain", 0.0f} }
        },
        {
            "Haas Synth Spread",
            { {"width", 145.0f}, {"mono_freq", 160.0f}, {"haas_ms", 11.5f}, {"balance", 0.0f}, {"mix", 100.0f}, {"output_gain", 0.0f} }
        },
        {
            "Tight Mono Check",
            { {"width", 0.0f}, {"mono_freq", 200.0f}, {"haas_ms", 0.0f}, {"balance", 0.0f}, {"mix", 100.0f}, {"output_gain", 0.0f} }
        }
    };
}

} // namespace angeldaw
