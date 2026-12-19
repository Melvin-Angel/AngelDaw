#include "GranularCloudDevice.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

GranularCloudDevice::GranularCloudDevice()
    : NativeDeviceBase(createParameterLayout(), false /* hasSidechainBus */, true /* useBaseMixAndOutput */) {
    sizeMsSmooth_   = registerSmoothedParam("grain_size", 0.020);
    densitySmooth_  = registerSmoothedParam("density", 0.020);
    pitchSmooth_    = registerSmoothedParam("pitch_st", 0.015);
    reverseSmooth_  = registerSmoothedParam("reverse_pct", 0.020);
    spraySmooth_    = registerSmoothedParam("spray_pct", 0.020);
    feedbackSmooth_ = registerSmoothedParam("feedback", 0.020);
}

juce::AudioProcessorValueTreeState::ParameterLayout GranularCloudDevice::createParameterLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"grain_size", 1}, "Grain Size",
        juce::NormalisableRange<float>(20.0f, 320.0f, 1.0f), 110.0f,
        juce::AudioParameterFloatAttributes().withLabel("ms")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"density", 1}, "Density",
        juce::NormalisableRange<float>(5.0f, 100.0f, 0.5f), 65.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"pitch_st", 1}, "Pitch",
        juce::NormalisableRange<float>(-12.0f, 12.0f, 1.0f), 12.0f,
        juce::AudioParameterFloatAttributes().withLabel("st")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"reverse_pct", 1}, "Reverse",
        juce::NormalisableRange<float>(0.0f, 100.0f, 1.0f), 35.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"spray_pct", 1}, "Spray",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.5f), 45.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"feedback", 1}, "Feedback",
        juce::NormalisableRange<float>(0.0f, 80.0f, 0.5f), 35.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    addStandardMixOutputParams(layout, 42.0f, 0.0f);
    return layout;
}

void GranularCloudDevice::prepareNative(double sampleRate, int /*maxBlockSize*/) {
    // 2.0-second circular grain history buffer
    const int cap = std::max(8192, static_cast<int>(std::ceil(sampleRate * 2.0)));
    bufL_.assign(static_cast<size_t>(cap), 0.0f);
    bufR_.assign(static_cast<size_t>(cap), 0.0f);
    resetNative();
}

void GranularCloudDevice::resetNative() {
    std::fill(bufL_.begin(), bufL_.end(), 0.0f);
    std::fill(bufR_.begin(), bufR_.end(), 0.0f);
    writePos_ = 0;
    spawnCountdown_ = 0;
    for (auto& g : grains_) g.active = false;
}

void GranularCloudDevice::processNativeBlock(juce::AudioBuffer<float>& buffer,
                                             juce::MidiBuffer& /*midiMessages*/,
                                             const MusicalContext& /*ctx*/) {
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    const int numCh = buffer.getNumChannels();
    const int bufSize = static_cast<int>(bufL_.size());
    if (numSamples <= 0 || numCh <= 0 || bufSize < 256) return;

    const float sr = static_cast<float>(std::max(8000.0, getSampleRate()));
    constexpr float kTwoPi = 6.28318530717958647692f;
    float* chL = buffer.getWritePointer(0);
    float* chR = (numCh > 1) ? buffer.getWritePointer(1) : nullptr;

    for (int i = 0; i < numSamples; ++i) {
        const float sizeMs   = std::clamp(sizeMsSmooth_->getNext(), 20.0f, 320.0f);
        const float density  = std::clamp(densitySmooth_->getNext() * 0.01f, 0.05f, 1.0f);
        const float pitchSt  = std::clamp(pitchSmooth_->getNext(), -12.0f, 12.0f);
        const float revProb  = std::clamp(reverseSmooth_->getNext() * 0.01f, 0.0f, 1.0f);
        const float spray    = std::clamp(spraySmooth_->getNext() * 0.01f, 0.0f, 1.0f);
        const float feedback = std::clamp(feedbackSmooth_->getNext() * 0.01f, 0.0f, 0.80f);

        const float inL = chL[i];
        const float inR = chR ? chR[i] : inL;

        // Spawn a new grain when countdown reaches 0
        if (--spawnCountdown_ <= 0) {
            const int grainLen = std::clamp(static_cast<int>(sizeMs * 0.001f * sr), 256, bufSize / 3);
            const float overlap = 1.2f + density * 4.8f;
            spawnCountdown_ = std::max(128, static_cast<int>(static_cast<float>(grainLen) / overlap));

            for (auto& g : grains_) {
                if (!g.active) {
                    const double pitchRatio = std::pow(2.0, static_cast<double>(pitchSt) / 12.0);
                    const bool isRev = (nextRand01() < revProb);
                    const double maxOffset = std::min(static_cast<double>(bufSize - grainLen - 64),
                                                      static_cast<double>(sr * (0.04 + spray * 0.75)));
                    const double offset = 64.0 + static_cast<double>(nextRand01()) * std::max(64.0, maxOffset);
                    double startPos = static_cast<double>(writePos_) - offset;
                    while (startPos < 0.0) startPos += static_cast<double>(bufSize);

                    const float pan = 0.5f + (nextRand01() - 0.5f) * (0.35f + 0.65f * spray);
                    g.active = true;
                    g.readPos = startPos;
                    g.rate = isRev ? -pitchRatio : pitchRatio;
                    g.age = 0;
                    g.length = grainLen;
                    g.panL = std::cos(pan * 1.5707963f);
                    g.panR = std::sin(pan * 1.5707963f);
                    break;
                }
            }
        }

        // Sum active grains with Hann window
        float wetL = 0.0f;
        float wetR = 0.0f;
        for (auto& g : grains_) {
            if (!g.active) continue;
            const float phase = static_cast<float>(g.age) / static_cast<float>(std::max(1, g.length));
            const float win = 0.5f * (1.0f - std::cos(kTwoPi * phase));

            double rp = g.readPos;
            while (rp < 0.0) rp += static_cast<double>(bufSize);
            while (rp >= static_cast<double>(bufSize)) rp -= static_cast<double>(bufSize);
            const int i0 = static_cast<int>(rp) % bufSize;
            const int i1 = (i0 + 1) % bufSize;
            const float frac = static_cast<float>(rp - std::floor(rp));

            const float sL = bufL_[static_cast<size_t>(i0)] + frac * (bufL_[static_cast<size_t>(i1)] - bufL_[static_cast<size_t>(i0)]);
            const float sR = bufR_[static_cast<size_t>(i0)] + frac * (bufR_[static_cast<size_t>(i1)] - bufR_[static_cast<size_t>(i0)]);
            const float mono = 0.5f * (sL + sR) * win;

            wetL += (0.5f * sL * win + 0.5f * mono * g.panL);
            wetR += (0.5f * sR * win + 0.5f * mono * g.panR);

            g.readPos += g.rate;
            if (++g.age >= g.length) {
                g.active = false;
            }
        }

        wetL = std::tanh(wetL * 0.55f) * 1.35f;
        wetR = std::tanh(wetR * 0.55f) * 1.35f;

        // Write input + soft-limited feedback into grain buffer
        bufL_[static_cast<size_t>(writePos_)] = std::tanh(inL + wetL * feedback * 0.65f);
        bufR_[static_cast<size_t>(writePos_)] = std::tanh(inR + wetR * feedback * 0.65f);
        writePos_ = (writePos_ + 1) % bufSize;

        chL[i] = wetL;
        if (chR) chR[i] = wetR;
        pushScopeSample(0.5f * (wetL + wetR));
    }
}

std::vector<NativeDeviceBase::FactoryPreset> GranularCloudDevice::getFactoryPresets() const {
    return {
        {
            "Portal Octave Shimmer",
            { {"grain_size", 115.0f}, {"density", 72.0f}, {"pitch_st", 12.0f}, {"reverse_pct", 40.0f}, {"spray_pct", 55.0f}, {"feedback", 45.0f}, {"mix", 45.0f}, {"output_gain", 0.0f} }
        },
        {
            "Reverse Dream Cloud",
            { {"grain_size", 180.0f}, {"density", 65.0f}, {"pitch_st", 0.0f}, {"reverse_pct", 100.0f}, {"spray_pct", 65.0f}, {"feedback", 50.0f}, {"mix", 52.0f}, {"output_gain", 0.0f} }
        },
        {
            "Dark -12 Sub Grains",
            { {"grain_size", 145.0f}, {"density", 58.0f}, {"pitch_st", -12.0f}, {"reverse_pct", 25.0f}, {"spray_pct", 35.0f}, {"feedback", 38.0f}, {"mix", 40.0f}, {"output_gain", 0.0f} }
        },
        {
            "Fifth Crystallizer",
            { {"grain_size", 85.0f}, {"density", 80.0f}, {"pitch_st", 7.0f}, {"reverse_pct", 60.0f}, {"spray_pct", 50.0f}, {"feedback", 48.0f}, {"mix", 38.0f}, {"output_gain", 0.0f} }
        },
        {
            "Microcosm Glitch Spray",
            { {"grain_size", 38.0f}, {"density", 88.0f}, {"pitch_st", 12.0f}, {"reverse_pct", 50.0f}, {"spray_pct", 85.0f}, {"feedback", 55.0f}, {"mix", 48.0f}, {"output_gain", 0.0f} }
        }
    };
}

} // namespace angeldaw
