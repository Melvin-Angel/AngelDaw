#include "AutoFilterDevice.h"
#include "../../../ui/theme/AngelDawLookAndFeel.h"

#include <algorithm>
#include <cmath>
#include <complex>

namespace angeldaw {

namespace {
constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 6.28318530717958647692f;

constexpr float kSyncBeats[] = {
    4.0f,   // 1/1
    2.0f,   // 1/2
    1.0f,   // 1/4
    1.5f,   // 1/4.
    0.5f,   // 1/8
    0.75f,  // 1/8.
    0.25f,  // 1/16
    0.125f  // 1/32
};

inline float nextRandomBipolar(uint32_t& state) noexcept {
    state = state * 1664525u + 1013904223u;
    const float u = static_cast<float>((state >> 8) & 0x00ffffffu) / static_cast<float>(0x01000000u);
    return u * 2.0f - 1.0f;
}

inline float resonancePctToQ(float resPct) noexcept {
    const float r = std::clamp(resPct * 0.01f, 0.0f, 1.0f);
    return 0.5f + r * r * 11.5f; // 0.5 .. 12.0
}
} // namespace

AutoFilterDevice::AutoFilterDevice()
    : NativeDeviceBase(createParameterLayout(), true, true) {
    cutoffParam_ = registerSmoothedParam("cutoff", 0.015);
    resonanceParam_ = registerSmoothedParam("resonance", 0.015);
    driveParam_ = registerSmoothedParam("drive", 0.015);
    lfoDepthParam_ = registerSmoothedParam("lfo_depth", 0.015);
    envAmountParam_ = registerSmoothedParam("env_amount", 0.015);
}

juce::Colour AutoFilterDevice::getAccentColour() const {
    return Palette::accentTeal;
}

juce::AudioProcessorValueTreeState::ParameterLayout AutoFilterDevice::createParameterLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"filter_type", 1}, "Filter Type",
        juce::StringArray{"LP 12dB", "LP 24dB", "HP 12dB", "HP 24dB", "BP 12dB", "Notch"}, 0));

    juce::NormalisableRange<float> cutoffRange(20.0f, 20000.0f, 0.1f);
    cutoffRange.setSkewForCentre(1000.0f);
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"cutoff", 1}, "Cutoff", cutoffRange, 1200.0f,
        juce::AudioParameterFloatAttributes().withLabel("Hz")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"resonance", 1}, "Resonance",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 25.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"drive", 1}, "Drive",
        juce::NormalisableRange<float>(0.0f, 24.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("dB")));

    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"oversampling", 1}, "2x Oversampling", false));

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"lfo_shape", 1}, "LFO Shape",
        juce::StringArray{"Sine", "Triangle", "Saw", "Square", "S&H"}, 0));

    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"lfo_sync", 1}, "LFO Sync", true));

    juce::NormalisableRange<float> rateRange(0.05f, 30.0f, 0.01f);
    rateRange.setSkewForCentre(2.0f);
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"lfo_rate_hz", 1}, "LFO Rate", rateRange, 1.5f,
        juce::AudioParameterFloatAttributes().withLabel("Hz")));

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"lfo_rate_sync", 1}, "LFO Sync Rate",
        juce::StringArray{"1/1", "1/2", "1/4", "1/4.", "1/8", "1/8.", "1/16", "1/32"}, 2));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"lfo_depth", 1}, "LFO Depth",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"lfo_stereo_phase", 1}, "Stereo Phase",
        juce::NormalisableRange<float>(0.0f, 180.0f, 1.0f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("deg")));

    juce::NormalisableRange<float> atkRange(0.5f, 200.0f, 0.1f);
    atkRange.setSkewForCentre(15.0f);
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"env_attack", 1}, "Env Attack", atkRange, 10.0f,
        juce::AudioParameterFloatAttributes().withLabel("ms")));

    juce::NormalisableRange<float> relRange(10.0f, 2000.0f, 1.0f);
    relRange.setSkewForCentre(150.0f);
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"env_release", 1}, "Env Release", relRange, 150.0f,
        juce::AudioParameterFloatAttributes().withLabel("ms")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"env_amount", 1}, "Env Amount",
        juce::NormalisableRange<float>(-100.0f, 100.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"env_sidechain", 1}, "Sidechain", false));

    addStandardMixOutputParams(layout, 100.0f, 0.0f);
    return layout;
}

std::vector<NativeDeviceBase::FactoryPreset> AutoFilterDevice::getFactoryPresets() const {
    return {
        {"Init Clean LP", {
            {"filter_type", 0.0f}, {"cutoff", 1200.0f}, {"resonance", 25.0f},
            {"drive", 0.0f}, {"oversampling", 0.0f}, {"lfo_depth", 0.0f},
            {"env_amount", 0.0f}, {"env_sidechain", 0.0f}, {"mix", 100.0f}, {"output_gain", 0.0f}
        }},
        {"Warm Analog Sweep", {
            {"filter_type", 1.0f}, {"cutoff", 650.0f}, {"resonance", 42.0f},
            {"drive", 6.5f}, {"oversampling", 1.0f}, {"lfo_shape", 0.0f},
            {"lfo_sync", 1.0f}, {"lfo_rate_sync", 2.0f}, {"lfo_depth", 55.0f},
            {"lfo_stereo_phase", 45.0f}, {"env_amount", 15.0f}, {"mix", 100.0f}, {"output_gain", 0.0f}
        }},
        {"Funky Envelope Wah", {
            {"filter_type", 4.0f}, {"cutoff", 420.0f}, {"resonance", 58.0f},
            {"drive", 4.0f}, {"oversampling", 0.0f}, {"lfo_depth", 0.0f},
            {"env_attack", 4.0f}, {"env_release", 110.0f}, {"env_amount", 68.0f},
            {"env_sidechain", 0.0f}, {"mix", 100.0f}, {"output_gain", 1.5f}
        }},
        {"Sidechain Pump", {
            {"filter_type", 0.0f}, {"cutoff", 5500.0f}, {"resonance", 20.0f},
            {"drive", 2.0f}, {"oversampling", 0.0f}, {"lfo_depth", 0.0f},
            {"env_attack", 2.0f}, {"env_release", 220.0f}, {"env_amount", -78.0f},
            {"env_sidechain", 1.0f}, {"mix", 100.0f}, {"output_gain", 0.0f}
        }},
        {"Acid 303 Squelch", {
            {"filter_type", 1.0f}, {"cutoff", 320.0f}, {"resonance", 82.0f},
            {"drive", 14.0f}, {"oversampling", 1.0f}, {"lfo_depth", 18.0f},
            {"lfo_sync", 1.0f}, {"lfo_rate_sync", 6.0f}, {"env_attack", 2.5f},
            {"env_release", 160.0f}, {"env_amount", 72.0f}, {"mix", 100.0f}, {"output_gain", -1.5f}
        }},
        {"Stereo Notch Phasing", {
            {"filter_type", 5.0f}, {"cutoff", 1100.0f}, {"resonance", 65.0f},
            {"drive", 1.5f}, {"oversampling", 0.0f}, {"lfo_shape", 1.0f},
            {"lfo_sync", 1.0f}, {"lfo_rate_sync", 1.0f}, {"lfo_depth", 62.0f},
            {"lfo_stereo_phase", 180.0f}, {"env_amount", 0.0f}, {"mix", 85.0f}, {"output_gain", 0.0f}
        }}
    };
}

void AutoFilterDevice::prepareNative(double sampleRate, int) {
    lastSampleRate_ = sampleRate;
    const bool osOn = getParamValue("oversampling", 0.0f) >= 0.5f;
    setOversamplingMode(osOn ? OversamplingMode::x2 : OversamplingMode::Off);
    resetNative();
}

void AutoFilterDevice::resetNative() {
    for (auto& s : stage1_) s.reset();
    for (auto& s : stage2_) s.reset();
    lfoPhase_ = 0.0f;
    prevLfoPhaseL_ = 0.0f;
    prevLfoPhaseR_ = 0.0f;
    shValueL_ = 0.0f;
    shValueR_ = 0.0f;
    envState_ = 0.0f;
}

float AutoFilterDevice::evalLfo(LfoShape shape, float phase01, bool isRightChannel) noexcept {
    const float p = phase01 - std::floor(phase01);
    switch (shape) {
        case LfoShape::Sine:
            return std::sin(kTwoPi * p);
        case LfoShape::Triangle:
            return 1.0f - 4.0f * std::abs(p - 0.5f);
        case LfoShape::Saw:
            return 2.0f * p - 1.0f;
        case LfoShape::Square:
            return (p < 0.5f) ? 1.0f : -1.0f;
        case LfoShape::SampleAndHold: {
            float& prev = isRightChannel ? prevLfoPhaseR_ : prevLfoPhaseL_;
            float& val = isRightChannel ? shValueR_ : shValueL_;
            if (p < prev) {
                val = nextRandomBipolar(rngState_);
            }
            prev = p;
            return val;
        }
        default:
            return 0.0f;
    }
}

void AutoFilterDevice::processNativeBlock(juce::AudioBuffer<float>& buffer,
                                          juce::MidiBuffer&,
                                          const MusicalContext& ctx) {
    const bool wantOs = getParamValue("oversampling", 0.0f) >= 0.5f;
    setOversamplingMode(wantOs ? OversamplingMode::x2 : OversamplingMode::Off);

    const double fs = std::max(8000.0, ctx.sampleRate);
    if (std::abs(fs - lastSampleRate_) > 1.0) {
        lastSampleRate_ = fs;
    }

    const int numSamples = buffer.getNumSamples();
    const int numCh = std::min(2, buffer.getNumChannels());
    if (numSamples <= 0 || numCh <= 0) return;

    const auto filterType = static_cast<FilterType>(
        std::clamp(static_cast<int>(std::lround(getParamValue("filter_type", 0.0f))), 0, 5));
    const auto lfoShape = static_cast<LfoShape>(
        std::clamp(static_cast<int>(std::lround(getParamValue("lfo_shape", 0.0f))), 0, 4));
    const bool lfoSync = getParamValue("lfo_sync", 1.0f) >= 0.5f;
    const float lfoRateHz = std::clamp(getParamValue("lfo_rate_hz", 1.5f), 0.05f, 30.0f);
    const int syncIdx = std::clamp(static_cast<int>(std::lround(getParamValue("lfo_rate_sync", 2.0f))), 0, 7);
    const float stereoPhase01 = std::clamp(getParamValue("lfo_stereo_phase", 0.0f), 0.0f, 180.0f) / 360.0f;

    const float atkMs = std::clamp(getParamValue("env_attack", 10.0f), 0.5f, 200.0f);
    const float relMs = std::clamp(getParamValue("env_release", 150.0f), 10.0f, 2000.0f);
    const float atkCoeff = std::exp(-1.0f / (0.001f * atkMs * static_cast<float>(fs)));
    const float relCoeff = std::exp(-1.0f / (0.001f * relMs * static_cast<float>(fs)));
    const bool useSidechain = getParamValue("env_sidechain", 0.0f) >= 0.5f;

    const auto* scBuf = useSidechain ? getExternalSidechainBuffer() : nullptr;
    const int scSamples = (scBuf != nullptr) ? scBuf->getNumSamples() : 0;
    const int scCh = (scBuf != nullptr) ? scBuf->getNumChannels() : 0;
    const bool hasValidSc = (scBuf != nullptr && scSamples > 0 && scCh > 0);
    const float* scL = hasValidSc ? scBuf->getReadPointer(0) : nullptr;
    const float* scR = (hasValidSc && scCh > 1) ? scBuf->getReadPointer(1) : scL;

    const float beatsPerCycle = kSyncBeats[syncIdx];
    const float activeLfoHz = lfoSync
        ? static_cast<float>(std::max(20.0, ctx.bpm) / 60.0) / beatsPerCycle
        : lfoRateHz;
    const float lfoInc = activeLfoHz / static_cast<float>(fs);

    if (lfoSync && ctx.isPlaying) {
        const double cycles = ctx.ppqPosition / static_cast<double>(beatsPerCycle);
        lfoPhase_ = static_cast<float>(cycles - std::floor(cycles));
    }

    float* chL = buffer.getWritePointer(0);
    float* chR = (numCh > 1) ? buffer.getWritePointer(1) : nullptr;

    float lastModL = 1200.0f;
    float lastModR = 1200.0f;

    for (int i = 0; i < numSamples; ++i) {
        const float baseCutoff = cutoffParam_ ? cutoffParam_->getNext() : 1200.0f;
        const float resPct = resonanceParam_ ? resonanceParam_->getNext() : 25.0f;
        const float driveDb = driveParam_ ? driveParam_->getNext() : 0.0f;
        const float lfoDepth = (lfoDepthParam_ ? lfoDepthParam_->getNext() : 0.0f) * 0.01f;
        const float envAmt = (envAmountParam_ ? envAmountParam_->getNext() : 0.0f) * 0.01f;

        const float inL = chL[i];
        const float inR = chR ? chR[i] : inL;
        const float preMono = 0.5f * (inL + inR);

        // Envelope detector
        float detIn = 0.0f;
        if (hasValidSc) {
            const int scIdx = std::min((i * scSamples) / numSamples, scSamples - 1);
            detIn = 0.5f * (std::abs(scL[scIdx]) + std::abs(scR[scIdx]));
        } else {
            detIn = 0.5f * (std::abs(inL) + std::abs(inR));
        }
        const float envCoeff = (detIn > envState_) ? atkCoeff : relCoeff;
        envState_ = envCoeff * envState_ + (1.0f - envCoeff) * detIn;
        if (!std::isfinite(envState_)) envState_ = 0.0f;

        // LFO
        const float lfoL = evalLfo(lfoShape, lfoPhase_, false);
        const float lfoR = evalLfo(lfoShape, lfoPhase_ + stereoPhase01, true);
        lfoPhase_ += lfoInc;
        if (lfoPhase_ >= 1.0f) lfoPhase_ -= std::floor(lfoPhase_);

        const float envModOct = std::clamp(envState_ * 2.5f, 0.0f, 1.5f) * envAmt * 4.5f;
        const float fcL = std::clamp(baseCutoff * std::exp2(lfoL * lfoDepth * 4.0f + envModOct),
                                     20.0f, std::min(20000.0f, 0.47f * static_cast<float>(fs)));
        const float fcR = std::clamp(baseCutoff * std::exp2(lfoR * lfoDepth * 4.0f + envModOct),
                                     20.0f, std::min(20000.0f, 0.47f * static_cast<float>(fs)));
        lastModL = fcL;
        lastModR = fcR;

        // Drive
        const float driveGain = (driveDb > 0.05f) ? std::pow(10.0f, driveDb / 20.0f) : 1.0f;
        const float driveNorm = 1.0f / (1.0f + 0.35f * (driveGain - 1.0f));

        // Resonance Q
        const float Q = resonancePctToQ(resPct);
        const bool is24 = (filterType == FilterType::LP24 || filterType == FilterType::HP24);
        const float stageQ = is24 ? std::sqrt(Q) : Q;
        const float k = 1.0f / std::max(0.35f, stageQ);

        auto processChannel = [&](int ch, float x, float fc) -> float {
            if (driveGain > 1.001f) {
                x = std::tanh(x * driveGain) * driveNorm;
            }

            const float g = std::tan(kPi * fc / static_cast<float>(fs));
            const float a1 = 1.0f / (1.0f + g * (g + k));
            const float a2 = g * a1;
            const float a3 = g * a2;

            auto runStage = [&](TptSvfStage& st, float in) -> float {
                if (!std::isfinite(st.ic1eq) || !std::isfinite(st.ic2eq)) {
                    st.reset();
                }
                const float v3 = in - st.ic2eq;
                const float v1 = a1 * st.ic1eq + a2 * v3;
                const float v2 = st.ic2eq + a2 * st.ic1eq + a3 * v3;
                st.ic1eq = 2.0f * v1 - st.ic1eq;
                st.ic2eq = 2.0f * v2 - st.ic2eq;

                switch (filterType) {
                    case FilterType::LP12:
                    case FilterType::LP24:
                        return v2;
                    case FilterType::HP12:
                    case FilterType::HP24:
                        return in - k * v1 - v2;
                    case FilterType::BP12:
                        return v1;
                    case FilterType::Notch:
                        return in - k * v1;
                    default:
                        return v2;
                }
            };

            float y = runStage(stage1_[static_cast<size_t>(ch)], x);
            if (is24) {
                if (driveGain > 1.001f) {
                    y = std::tanh(y * (1.0f + 0.25f * (driveGain - 1.0f)));
                }
                y = runStage(stage2_[static_cast<size_t>(ch)], y);
            }
            return std::isfinite(y) ? y : 0.0f;
        };

        const float outL = processChannel(0, inL, fcL);
        chL[i] = outL;
        float outR = outL;
        if (chR) {
            outR = processChannel(1, inR, fcR);
            chR[i] = outR;
        }

        // Push FFT at base-rate decimation when oversampled
        if (!wantOs || (i & 1) == 0) {
            pushFftSample(preMono, 0.5f * (outL + outR));
        }
    }

    modCutoffL_.store(lastModL, std::memory_order_relaxed);
    modCutoffR_.store(lastModR, std::memory_order_relaxed);
}

float AutoFilterDevice::computeFilterMagnitudeDb(FilterType type, float freqHz, float cutoffHz,
                                                 float resonancePct, double sampleRate) noexcept {
    const float fs = static_cast<float>(std::max(8000.0, sampleRate));
    const float fc = std::clamp(cutoffHz, 20.0f, std::min(20000.0f, 0.47f * fs));
    const float f = std::clamp(freqHz, 20.0f, 20000.0f);

    const float Q = resonancePctToQ(resonancePct);
    const bool is24 = (type == FilterType::LP24 || type == FilterType::HP24);
    const float stageQ = is24 ? std::sqrt(Q) : Q;

    // Bilinear pre-warped analog s-domain ratio s / wc = j * tan(pi*f/fs) / tan(pi*fc/fs)
    const float w = std::tan(kPi * std::min(f, 0.48f * fs) / fs) / std::tan(kPi * fc / fs);
    const std::complex<float> s(0.0f, w);
    const std::complex<float> denom = s * s + (s / stageQ) + 1.0f;

    std::complex<float> H(1.0f, 0.0f);
    switch (type) {
        case FilterType::LP12:
        case FilterType::LP24:
            H = 1.0f / denom;
            break;
        case FilterType::HP12:
        case FilterType::HP24:
            H = (s * s) / denom;
            break;
        case FilterType::BP12:
            H = (s / stageQ) / denom;
            break;
        case FilterType::Notch:
            H = (s * s + 1.0f) / denom;
            break;
    }

    float mag = std::abs(H);
    if (is24) mag *= mag;
    return 20.0f * std::log10(std::max(mag, 1e-5f));
}

} // namespace angeldaw
