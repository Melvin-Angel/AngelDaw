#include "VocalDoublerDevice.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

VocalDoublerDevice::VocalDoublerDevice()
    : NativeDeviceBase(createParameterLayout(), false /* hasSidechainBus */, true /* useBaseMixAndOutput */) {
    detuneSmooth_  = registerSmoothedParam("detune_cents", 0.020);
    delayMsSmooth_ = registerSmoothedParam("delay_ms", 0.020);
    widthSmooth_   = registerSmoothedParam("width", 0.015);
    toneSmooth_    = registerSmoothedParam("tone_hz", 0.020);
}

juce::AudioProcessorValueTreeState::ParameterLayout VocalDoublerDevice::createParameterLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"detune_cents", 1}, "Detune",
        juce::NormalisableRange<float>(0.0f, 40.0f, 0.5f), 14.0f,
        juce::AudioParameterFloatAttributes().withLabel("ct")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"delay_ms", 1}, "Spread",
        juce::NormalisableRange<float>(4.0f, 45.0f, 0.5f), 18.0f,
        juce::AudioParameterFloatAttributes().withLabel("ms")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"width", 1}, "Width",
        juce::NormalisableRange<float>(0.0f, 150.0f, 0.5f), 110.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    juce::NormalisableRange<float> tRange(1500.0f, 18000.0f, 20.0f);
    tRange.setSkewForCentre(7000.0f);
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"tone_hz", 1}, "Tone", tRange, 9000.0f,
        juce::AudioParameterFloatAttributes().withLabel("Hz")));

    addStandardMixOutputParams(layout, 42.0f, 0.0f);
    return layout;
}

void VocalDoublerDevice::prepareNative(double sampleRate, int /*maxBlockSize*/) {
    const int cap = std::max(4096, static_cast<int>(std::ceil(sampleRate * 0.15)) + 64);
    bufL_.assign(static_cast<size_t>(cap), 0.0f);
    bufR_.assign(static_cast<size_t>(cap), 0.0f);
    resetNative();
}

void VocalDoublerDevice::resetNative() {
    std::fill(bufL_.begin(), bufL_.end(), 0.0f);
    std::fill(bufR_.begin(), bufR_.end(), 0.0f);
    writePos_ = 0;
    pitchPhaseL_ = 0.0f;
    pitchPhaseR_ = 0.37f;
    lpL_ = 0.0f;
    lpR_ = 0.0f;
}

void VocalDoublerDevice::processNativeBlock(juce::AudioBuffer<float>& buffer,
                                            juce::MidiBuffer& /*midiMessages*/,
                                            const MusicalContext& /*ctx*/) {
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    const int numCh = buffer.getNumChannels();
    const int bufSize = static_cast<int>(bufL_.size());
    if (numSamples <= 0 || numCh <= 0 || bufSize < 256) return;

    const float sr = static_cast<float>(std::max(8000.0, getSampleRate()));
    constexpr float kTwoPi = 6.28318530717958647692f;
    const float grainSamples = std::max(256.0f, sr * 0.032f);

    float* chL = buffer.getWritePointer(0);
    float* chR = (numCh > 1) ? buffer.getWritePointer(1) : nullptr;

    auto readLin = [bufSize](const std::vector<float>& b, float delaySamples, int wp) noexcept {
        float rp = static_cast<float>(wp) - delaySamples;
        while (rp < 0.0f) rp += static_cast<float>(bufSize);
        const int i0 = static_cast<int>(rp) % bufSize;
        const int i1 = (i0 + 1) % bufSize;
        const float frac = rp - std::floor(rp);
        return b[static_cast<size_t>(i0)] + frac * (b[static_cast<size_t>(i1)] - b[static_cast<size_t>(i0)]);
    };

    for (int i = 0; i < numSamples; ++i) {
        const float cents   = std::clamp(detuneSmooth_->getNext(), 0.0f, 40.0f);
        const float delayMs = std::clamp(delayMsSmooth_->getNext(), 4.0f, 45.0f);
        const float width   = std::clamp(widthSmooth_->getNext() * 0.01f, 0.0f, 1.5f);
        const float toneHz  = std::clamp(toneSmooth_->getNext(), 1500.0f, std::min(18000.0f, sr * 0.45f));

        const float inL = chL[i];
        const float inR = chR ? chR[i] : inL;
        bufL_[static_cast<size_t>(writePos_)] = inL;
        bufR_[static_cast<size_t>(writePos_)] = inR;

        // Dual-tap crossfaded micro-pitch shifter (+cents on L, -cents on R)
        const float ratioUp = std::pow(2.0f, cents / 1200.0f);
        const float ratioDn = std::pow(2.0f, -cents / 1200.0f);
        const float rateL = (ratioUp - 1.0f) / grainSamples;
        const float rateR = (1.0f - ratioDn) / grainSamples;

        pitchPhaseL_ += rateL;
        if (pitchPhaseL_ >= 1.0f) pitchPhaseL_ -= 1.0f;
        pitchPhaseR_ += rateR;
        if (pitchPhaseR_ >= 1.0f) pitchPhaseR_ -= 1.0f;

        const float baseDelL = delayMs * 0.001f * sr;
        const float baseDelR = (delayMs * 1.32f) * 0.001f * sr;

        const float pLA = pitchPhaseL_;
        const float pLB = (pLA >= 0.5f) ? (pLA - 0.5f) : (pLA + 0.5f);
        const float wLA = 0.5f * (1.0f - std::cos(kTwoPi * pLA));
        const float dblL = readLin(bufL_, baseDelL + (1.0f - pLA) * grainSamples, writePos_) * wLA
                         + readLin(bufL_, baseDelL + (1.0f - pLB) * grainSamples, writePos_) * (1.0f - wLA);

        const float pRA = pitchPhaseR_;
        const float pRB = (pRA >= 0.5f) ? (pRA - 0.5f) : (pRA + 0.5f);
        const float wRA = 0.5f * (1.0f - std::cos(kTwoPi * pRA));
        const float dblR = readLin(bufR_, baseDelR + pRA * grainSamples, writePos_) * wRA
                         + readLin(bufR_, baseDelR + pRB * grainSamples, writePos_) * (1.0f - wRA);

        // Warm tone filter on doubled voices so they hug the lead vocal cleanly
        const float lpCoeff = 1.0f - std::exp(-kTwoPi * toneHz / sr);
        lpL_ += lpCoeff * (dblL - lpL_);
        lpR_ += lpCoeff * (dblR - lpR_);

        const float mid  = 0.5f * (lpL_ + lpR_);
        const float side = 0.5f * (lpL_ - lpR_) * width;
        const float outL = mid + side;
        const float outR = mid - side;

        writePos_ = (writePos_ + 1) % bufSize;
        chL[i] = outL;
        if (chR) chR[i] = outR;
        pushScopeSample(0.5f * (outL + outR));
    }
}

std::vector<NativeDeviceBase::FactoryPreset> VocalDoublerDevice::getFactoryPresets() const {
    return {
        {
            "Travis / Don Wide Hook",
            { {"detune_cents", 16.0f}, {"delay_ms", 22.0f}, {"width", 130.0f}, {"tone_hz", 7800.0f}, {"mix", 44.0f}, {"output_gain", 0.0f} }
        },
        {
            "Subtle Studio Stack",
            { {"detune_cents", 8.0f}, {"delay_ms", 12.0f}, {"width", 95.0f}, {"tone_hz", 10500.0f}, {"mix", 28.0f}, {"output_gain", 0.0f} }
        },
        {
            "James Blake Ghost Double",
            { {"detune_cents", 24.0f}, {"delay_ms", 32.0f}, {"width", 145.0f}, {"tone_hz", 5400.0f}, {"mix", 55.0f}, {"output_gain", 0.0f} }
        },
        {
            "Thick Ad-Lib Spread",
            { {"detune_cents", 20.0f}, {"delay_ms", 26.0f}, {"width", 140.0f}, {"tone_hz", 6800.0f}, {"mix", 62.0f}, {"output_gain", 0.0f} }
        }
    };
}

} // namespace angeldaw
