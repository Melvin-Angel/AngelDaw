#include "DeEsserDevice.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

DeEsserDevice::DeEsserDevice()
    : NativeDeviceBase(createParameterLayout(), false /* hasSidechainBus */, true /* useBaseMixAndOutput */) {
    threshSmooth_ = registerSmoothedParam("threshold", 0.015);
    rangeSmooth_  = registerSmoothedParam("max_range", 0.015);
    freqSmooth_   = registerSmoothedParam("freq_hz", 0.020);
    qSmooth_      = registerSmoothedParam("bandwidth", 0.020);
    listenParam_  = getApvts().getRawParameterValue("listen");
}

juce::AudioProcessorValueTreeState::ParameterLayout DeEsserDevice::createParameterLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"threshold", 1}, "Threshold",
        juce::NormalisableRange<float>(-48.0f, 0.0f, 0.5f), -24.0f,
        juce::AudioParameterFloatAttributes().withLabel("dB")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"max_range", 1}, "Max Range",
        juce::NormalisableRange<float>(0.0f, 18.0f, 0.2f), 8.0f,
        juce::AudioParameterFloatAttributes().withLabel("dB")));

    juce::NormalisableRange<float> fRange(3000.0f, 12000.0f, 20.0f);
    fRange.setSkewForCentre(6500.0f);
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"freq_hz", 1}, "Freq", fRange, 6800.0f,
        juce::AudioParameterFloatAttributes().withLabel("Hz")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"bandwidth", 1}, "Focus",
        juce::NormalisableRange<float>(0.5f, 4.0f, 0.05f), 1.4f));

    addStandardMixOutputParams(layout, 100.0f, 0.0f);

    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"listen", 1}, "Listen S", false));

    return layout;
}

void DeEsserDevice::prepareNative(double /*sampleRate*/, int /*maxBlockSize*/) {
    resetNative();
}

void DeEsserDevice::resetNative() {
    detSvfL_.reset();
    detSvfR_.reset();
    splitSvfL_.reset();
    splitSvfR_.reset();
    env_ = 0.0f;
    gainSmooth_ = 1.0f;
}

void DeEsserDevice::processNativeBlock(juce::AudioBuffer<float>& buffer,
                                       juce::MidiBuffer& /*midiMessages*/,
                                       const MusicalContext& /*ctx*/) {
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    const int numCh = buffer.getNumChannels();
    if (numSamples <= 0 || numCh <= 0) return;

    const float sr = static_cast<float>(std::max(8000.0, getSampleRate()));
    constexpr float kPi = 3.14159265358979323846f;
    const bool listen = listenParam_ && (listenParam_->load(std::memory_order_relaxed) >= 0.5f);

    const float atkCoeff = 1.0f - std::exp(-1.0f / std::max(1.0f, 0.0008f * sr));
    const float relCoeff = 1.0f - std::exp(-1.0f / std::max(1.0f, 0.045f * sr));

    float* chL = buffer.getWritePointer(0);
    float* chR = (numCh > 1) ? buffer.getWritePointer(1) : nullptr;
    float maxGrDb = 0.0f;

    for (int i = 0; i < numSamples; ++i) {
        const float threshDb = threshSmooth_->getNext();
        const float maxRange = std::clamp(rangeSmooth_->getNext(), 0.0f, 18.0f);
        const float freqHz   = std::clamp(freqSmooth_->getNext(), 3000.0f, std::min(12000.0f, sr * 0.44f));
        const float qVal     = std::clamp(qSmooth_->getNext(), 0.5f, 4.0f);

        const float g = std::tan(kPi * freqHz / sr);
        const float k = 1.0f / qVal;

        const float inL = chL[i];
        const float inR = chR ? chR[i] : inL;

        float dLpL, dBpL, dHpL, dLpR, dBpR, dHpR;
        detSvfL_.process(inL, g, k, dLpL, dBpL, dHpL);
        detSvfR_.process(inR, g, k, dLpR, dBpR, dHpR);

        // Sibilance detector tracks bandpass + high-pass energy
        const float sibL = dBpL + 0.5f * dHpL;
        const float sibR = dBpR + 0.5f * dHpR;
        const float det = std::max(std::abs(sibL), std::abs(sibR));
        env_ += (det > env_ ? atkCoeff : relCoeff) * (det - env_);

        const float envDb = 20.0f * std::log10(std::max(env_, 1.0e-6f));
        const float overDb = std::max(0.0f, envDb - threshDb);
        const float grDb = std::min(maxRange, overDb * 0.85f);
        const float targetGain = std::pow(10.0f, -grDb / 20.0f);
        gainSmooth_ += 0.12f * (targetGain - gainSmooth_);
        maxGrDb = std::max(maxGrDb, grDb);

        // Split-band attenuation: only duck the high-frequency band so vocal warmth stays untouched
        const float splitG = std::tan(kPi * (freqHz * 0.72f) / sr);
        float sLpL, sBpL, sHpL, sLpR, sBpR, sHpR;
        splitSvfL_.process(inL, splitG, 1.41421356f, sLpL, sBpL, sHpL);
        splitSvfR_.process(inR, splitG, 1.41421356f, sLpR, sBpR, sHpR);

        float outL = listen ? sibL : (sLpL + (inL - sLpL) * gainSmooth_);
        float outR = listen ? sibR : (sLpR + (inR - sLpR) * gainSmooth_);

        chL[i] = outL;
        if (chR) chR[i] = outR;
        pushScopeSample(0.5f * (outL + outR));
    }

    setGainReductionDb(maxGrDb);
}

std::vector<NativeDeviceBase::FactoryPreset> DeEsserDevice::getFactoryPresets() const {
    return {
        {
            "Smooth Vocal S",
            { {"threshold", -24.0f}, {"max_range", 8.0f}, {"freq_hz", 6800.0f}, {"bandwidth", 1.4f}, {"listen", 0.0f}, {"mix", 100.0f}, {"output_gain", 0.0f} }
        },
        {
            "Crisp Rap / Trap",
            { {"threshold", -20.0f}, {"max_range", 10.5f}, {"freq_hz", 7600.0f}, {"bandwidth", 1.8f}, {"listen", 0.0f}, {"mix", 100.0f}, {"output_gain", 0.0f} }
        },
        {
            "Bright Female Air",
            { {"threshold", -26.0f}, {"max_range", 7.0f}, {"freq_hz", 8400.0f}, {"bandwidth", 1.6f}, {"listen", 0.0f}, {"mix", 100.0f}, {"output_gain", 0.0f} }
        },
        {
            "Gentle Bus Tamer",
            { {"threshold", -18.0f}, {"max_range", 4.5f}, {"freq_hz", 6200.0f}, {"bandwidth", 1.0f}, {"listen", 0.0f}, {"mix", 100.0f}, {"output_gain", 0.0f} }
        }
    };
}

} // namespace angeldaw
