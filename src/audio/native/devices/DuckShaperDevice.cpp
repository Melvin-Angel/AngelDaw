#include "DuckShaperDevice.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

DuckShaperDevice::DuckShaperDevice()
    : NativeDeviceBase(createParameterLayout(), false /* hasSidechainBus */, true /* useBaseMixAndOutput */) {
    depthSmooth_    = registerSmoothedParam("depth", 0.015);
    tensionSmooth_  = registerSmoothedParam("tension", 0.015);
    phaseOffSmooth_ = registerSmoothedParam("phase_offset", 0.020);
    smoothMsSmooth_ = registerSmoothedParam("smooth_ms", 0.015);
    rateDivParam_   = getApvts().getRawParameterValue("rate_div");
    shapeParam_     = getApvts().getRawParameterValue("curve_shape");
    targetParam_    = getApvts().getRawParameterValue("target");
}

juce::AudioProcessorValueTreeState::ParameterLayout DuckShaperDevice::createParameterLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"depth", 1}, "Depth",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.5f), 78.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"tension", 1}, "Shape",
        juce::NormalisableRange<float>(0.2f, 4.0f, 0.05f), 1.4f));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"phase_offset", 1}, "Offset",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.5f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"smooth_ms", 1}, "Smooth",
        juce::NormalisableRange<float>(1.0f, 25.0f, 0.5f), 4.0f,
        juce::AudioParameterFloatAttributes().withLabel("ms")));

    addStandardMixOutputParams(layout, 100.0f, 0.0f);

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"rate_div", 1}, "Rate",
        juce::StringArray{"1/16", "1/8", "1/4", "1/2", "1 Bar", "2 Bars"}, 2)); // 1/4 default

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"curve_shape", 1}, "Curve",
        juce::StringArray{"Sidechain Pump", "Tight 808 Duck", "Trance Gate", "Reverse Swell", "Smooth Pulse"}, 0));

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"target", 1}, "Target",
        juce::StringArray{"Volume", "Low-Pass Filter", "Volume + Filter"}, 0));

    return layout;
}

void DuckShaperDevice::prepareNative(double /*sampleRate*/, int /*maxBlockSize*/) {
    resetNative();
}

void DuckShaperDevice::resetNative() {
    freePhase_ = 0.0;
    envSmooth_ = 1.0f;
    lpL_ = 0.0f;
    lpR_ = 0.0f;
}

float DuckShaperDevice::evaluateCurve(int shapeIdx, float p, float tension) noexcept {
    const float t = std::clamp(p, 0.0f, 1.0f);
    switch (shapeIdx) {
        case 0: // Sidechain Pump: ducks immediately at 0, recovers smoothly to 1
            return std::pow(t, 1.0f / std::max(0.2f, tension));
        case 1: { // Tight 808 Duck: very short deep duck in first 35%, full level for rest
            const float u = std::clamp(t / 0.35f, 0.0f, 1.0f);
            return std::pow(u, 1.0f / std::max(0.2f, tension));
        }
        case 2: // Trance Gate: crisp rhythmic on/off chop
            return (t < 0.55f) ? 1.0f : 0.0f;
        case 3: // Reverse Swell: slow rise peaking at 0.92 then sharp drop
            return (t < 0.92f) ? std::pow(t / 0.92f, tension) : (1.0f - (t - 0.92f) / 0.08f);
        case 4: // Smooth Pulse: musical cosine swell
        default:
            return 0.5f * (1.0f - std::cos(t * 6.28318530717958647692f));
    }
}

void DuckShaperDevice::processNativeBlock(juce::AudioBuffer<float>& buffer,
                                          juce::MidiBuffer& /*midiMessages*/,
                                          const MusicalContext& ctx) {
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    const int numCh = buffer.getNumChannels();
    if (numSamples <= 0 || numCh <= 0) return;

    const double sr = std::max(8000.0, getSampleRate());
    const double bpm = std::clamp(ctx.bpm > 10.0 ? ctx.bpm : 120.0, 20.0, 400.0);

    static constexpr double kDivBeats[6] = { 0.25, 0.5, 1.0, 2.0, 4.0, 8.0 };
    const int divIdx = std::clamp(static_cast<int>(std::lround(rateDivParam_ ? rateDivParam_->load(std::memory_order_relaxed) : 2.0f)), 0, 5);
    const int shapeIdx = std::clamp(static_cast<int>(std::lround(shapeParam_ ? shapeParam_->load(std::memory_order_relaxed) : 0.0f)), 0, 4);
    const int targetIdx = std::clamp(static_cast<int>(std::lround(targetParam_ ? targetParam_->load(std::memory_order_relaxed) : 0.0f)), 0, 2);

    const double cycleBeats = kDivBeats[divIdx];
    const double beatsPerSample = bpm / (60.0 * sr);
    const double phaseInc = beatsPerSample / cycleBeats;

    double phase = ctx.isPlaying
        ? std::fmod(std::max(0.0, ctx.ppqPosition) / cycleBeats, 1.0)
        : freePhase_;

    float* chL = buffer.getWritePointer(0);
    float* chR = (numCh > 1) ? buffer.getWritePointer(1) : nullptr;
    float maxGrDb = 0.0f;

    for (int i = 0; i < numSamples; ++i) {
        const float depth   = std::clamp(depthSmooth_->getNext() * 0.01f, 0.0f, 1.0f);
        const float tension = std::clamp(tensionSmooth_->getNext(), 0.2f, 4.0f);
        const float off01   = std::clamp(phaseOffSmooth_->getNext() * 0.01f, 0.0f, 1.0f);
        const float smoothMs = std::clamp(smoothMsSmooth_->getNext(), 1.0f, 25.0f);

        float p = static_cast<float>(phase) + off01;
        if (p >= 1.0f) p -= 1.0f;

        const float curveVal = evaluateCurve(shapeIdx, p, tension);
        const float targetEnv = (1.0f - depth) + depth * curveVal;
        const float sCoeff = 1.0f - std::exp(-1.0f / static_cast<float>(std::max(1.0, smoothMs * 0.001 * sr)));
        envSmooth_ += sCoeff * (targetEnv - envSmooth_);

        const float inL = chL[i];
        const float inR = chR ? chR[i] : inL;

        float outL = inL;
        float outR = inR;

        if (targetIdx == 1 || targetIdx == 2) {
            // Musical exponential LP cutoff sweep from 220 Hz -> 16 kHz
            const float cutHz = 220.0f * std::pow(72.0f, envSmooth_);
            const float lpAlpha = 1.0f - std::exp(-6.2831853f * std::min(cutHz, static_cast<float>(sr * 0.44)) / static_cast<float>(sr));
            lpL_ += lpAlpha * (outL - lpL_);
            lpR_ += lpAlpha * (outR - lpR_);
            outL = lpL_;
            outR = lpR_;
        }
        if (targetIdx == 0 || targetIdx == 2) {
            outL *= envSmooth_;
            outR *= envSmooth_;
        }

        const float grDb = -20.0f * std::log10(std::max(0.05f, envSmooth_));
        maxGrDb = std::max(maxGrDb, grDb);

        chL[i] = outL;
        if (chR) chR[i] = outR;
        pushScopeSample(0.5f * (outL + outR));

        phase += phaseInc;
        if (phase >= 1.0) phase -= 1.0;
    }

    freePhase_ = phase;
    setGainReductionDb(maxGrDb);
}

std::vector<NativeDeviceBase::FactoryPreset> DuckShaperDevice::getFactoryPresets() const {
    return {
        {
            "Classic 1/4 Kick Pump",
            { {"depth", 82.0f}, {"tension", 1.5f}, {"phase_offset", 0.0f}, {"smooth_ms", 4.0f}, {"rate_div", 2.0f}, {"curve_shape", 0.0f}, {"target", 0.0f}, {"mix", 100.0f}, {"output_gain", 0.0f} }
        },
        {
            "Tight 808 Duck",
            { {"depth", 90.0f}, {"tension", 1.8f}, {"phase_offset", 0.0f}, {"smooth_ms", 2.5f}, {"rate_div", 2.0f}, {"curve_shape", 1.0f}, {"target", 0.0f}, {"mix", 100.0f}, {"output_gain", 0.0f} }
        },
        {
            "1/8 Trap Gate",
            { {"depth", 95.0f}, {"tension", 1.0f}, {"phase_offset", 0.0f}, {"smooth_ms", 3.5f}, {"rate_div", 1.0f}, {"curve_shape", 2.0f}, {"target", 0.0f}, {"mix", 100.0f}, {"output_gain", 0.0f} }
        },
        {
            "Half-Bar Reverse Swell",
            { {"depth", 88.0f}, {"tension", 2.2f}, {"phase_offset", 0.0f}, {"smooth_ms", 6.0f}, {"rate_div", 3.0f}, {"curve_shape", 3.0f}, {"target", 2.0f}, {"mix", 100.0f}, {"output_gain", 0.0f} }
        },
        {
            "Filtered Pad Pulse",
            { {"depth", 78.0f}, {"tension", 1.2f}, {"phase_offset", 0.0f}, {"smooth_ms", 8.0f}, {"rate_div", 2.0f}, {"curve_shape", 4.0f}, {"target", 1.0f}, {"mix", 100.0f}, {"output_gain", 0.0f} }
        }
    };
}

} // namespace angeldaw
