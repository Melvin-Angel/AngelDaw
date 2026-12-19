#include "DownsamplerDevice.h"
#include "../../../ui/theme/AngelDawLookAndFeel.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kButterworthQ = 0.7071067811865476;

inline float logCoshSafe(float u) noexcept {
    const float absU = std::abs(u);
    return absU + std::log1p(std::exp(-2.0f * absU)) - 0.6931471805599453f;
}

inline float adaaTanh(float u, float& prevU, float& prevF1) noexcept {
    const float f1 = logCoshSafe(u);
    const float diff = u - prevU;
    float y = 0.0f;
    if (std::abs(diff) > 1.0e-5f) {
        y = (f1 - prevF1) / diff;
    } else {
        y = std::tanh(0.5f * (u + prevU));
    }
    prevU = u;
    prevF1 = f1;
    return y;
}
} // namespace

DownsamplerDevice::DownsamplerDevice()
    : NativeDeviceBase(createParameterLayout(), false, true) {
    sampleRateParam_ = registerSmoothedParam("sample_rate", 0.015);
    jitterParam_     = registerSmoothedParam("clock_jitter", 0.015);
    bitDepthParam_   = registerSmoothedParam("bit_depth", 0.015);
    driveParam_      = registerSmoothedParam("drive", 0.015);
    postHpParam_     = registerSmoothedParam("post_hp", 0.020);
    postLpParam_     = registerSmoothedParam("post_lp", 0.020);
}

juce::Colour DownsamplerDevice::getAccentColour() const {
    return Palette::accentTeal;
}

juce::AudioProcessorValueTreeState::ParameterLayout DownsamplerDevice::createParameterLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    juce::NormalisableRange<float> srRange(
        200.0f, 44100.0f,
        [](float s, float e, float v) { return s * std::pow(e / s, v); },
        [](float s, float e, float v) { return std::log(std::max(v, s) / s) / std::log(e / s); },
        [](float, float, float v) { return std::round(v); });
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"sample_rate", 1}, "Sample Rate",
        srRange, 12000.0f,
        juce::AudioParameterFloatAttributes().withLabel("Hz")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"clock_jitter", 1}, "Clock Jitter",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"pre_filter", 1}, "Pre-Filter", true));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"bit_depth", 1}, "Bit Depth",
        juce::NormalisableRange<float>(1.0f, 24.0f, 0.05f), 12.0f,
        juce::AudioParameterFloatAttributes().withLabel("bits")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"drive", 1}, "Drive",
        juce::NormalisableRange<float>(0.0f, 24.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("dB")));

    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"dither", 1}, "Dither", false));

    juce::NormalisableRange<float> hpRange(
        20.0f, 2000.0f,
        [](float s, float e, float v) { return s * std::pow(e / s, v); },
        [](float s, float e, float v) { return std::log(std::max(v, s) / s) / std::log(e / s); },
        [](float, float, float v) { return std::round(v); });
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"post_hp", 1}, "Post HP",
        hpRange, 20.0f,
        juce::AudioParameterFloatAttributes().withLabel("Hz")));

    juce::NormalisableRange<float> lpRange(
        500.0f, 20000.0f,
        [](float s, float e, float v) { return s * std::pow(e / s, v); },
        [](float s, float e, float v) { return std::log(std::max(v, s) / s) / std::log(e / s); },
        [](float, float, float v) { return std::round(v); });
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"post_lp", 1}, "Post LP",
        lpRange, 20000.0f,
        juce::AudioParameterFloatAttributes().withLabel("Hz")));

    addStandardMixOutputParams(layout, 100.0f, 0.0f);
    return layout;
}

std::vector<NativeDeviceBase::FactoryPreset> DownsamplerDevice::getFactoryPresets() const {
    return {
        {"12-Bit MPC", {
            {"sample_rate", 26040.0f}, {"clock_jitter", 5.0f}, {"pre_filter", 0.0f},
            {"bit_depth", 12.0f}, {"drive", 2.5f}, {"dither", 1.0f},
            {"post_hp", 35.0f}, {"post_lp", 14000.0f},
            {"mix", 100.0f}, {"output_gain", 0.0f}
        }},
        {"8-Bit Console", {
            {"sample_rate", 11025.0f}, {"clock_jitter", 0.0f}, {"pre_filter", 1.0f},
            {"bit_depth", 8.0f}, {"drive", 1.5f}, {"dither", 0.0f},
            {"post_hp", 60.0f}, {"post_lp", 8500.0f},
            {"mix", 100.0f}, {"output_gain", 0.0f}
        }},
        {"Crunchy Lo-Fi", {
            {"sample_rate", 6000.0f}, {"clock_jitter", 25.0f}, {"pre_filter", 1.0f},
            {"bit_depth", 6.5f}, {"drive", 6.0f}, {"dither", 1.0f},
            {"post_hp", 120.0f}, {"post_lp", 5500.0f},
            {"mix", 100.0f}, {"output_gain", 0.0f}
        }},
        {"Aliased Ring", {
            {"sample_rate", 1400.0f}, {"clock_jitter", 0.0f}, {"pre_filter", 0.0f},
            {"bit_depth", 10.0f}, {"drive", 3.0f}, {"dither", 0.0f},
            {"post_hp", 40.0f}, {"post_lp", 18000.0f},
            {"mix", 85.0f}, {"output_gain", 0.0f}
        }},
        {"Telephone 4-Bit", {
            {"sample_rate", 3400.0f}, {"clock_jitter", 15.0f}, {"pre_filter", 1.0f},
            {"bit_depth", 4.0f}, {"drive", 8.0f}, {"dither", 0.0f},
            {"post_hp", 350.0f}, {"post_lp", 3400.0f},
            {"mix", 100.0f}, {"output_gain", -1.5f}
        }},
        {"Broken Clock", {
            {"sample_rate", 4500.0f}, {"clock_jitter", 80.0f}, {"pre_filter", 0.0f},
            {"bit_depth", 7.0f}, {"drive", 4.0f}, {"dither", 1.0f},
            {"post_hp", 80.0f}, {"post_lp", 9000.0f},
            {"mix", 100.0f}, {"output_gain", 0.0f}
        }}
    };
}

void DownsamplerDevice::BiquadStereo::setButterworth(double sampleRate, float freqHz, bool highPass) noexcept {
    if (std::abs(freqHz - lastFreq) < 0.2f) return;
    lastFreq = freqHz;

    const double sr = std::max(8000.0, sampleRate);
    const double clamped = std::clamp(static_cast<double>(freqHz), 15.0, sr * 0.45);
    const double w0 = 2.0 * kPi * clamped / sr;
    const double cosW0 = std::cos(w0);
    const double sinW0 = std::sin(w0);
    const double alpha = sinW0 / (2.0 * kButterworthQ);
    const double a0Inv = 1.0 / (1.0 + alpha);

    if (highPass) {
        b0 = static_cast<float>((0.5 * (1.0 + cosW0)) * a0Inv);
        b1 = static_cast<float>(-(1.0 + cosW0) * a0Inv);
        b2 = b0;
    } else {
        b0 = static_cast<float>((0.5 * (1.0 - cosW0)) * a0Inv);
        b1 = static_cast<float>((1.0 - cosW0) * a0Inv);
        b2 = b0;
    }
    a1 = static_cast<float>((-2.0 * cosW0) * a0Inv);
    a2 = static_cast<float>((1.0 - alpha) * a0Inv);
}

void DownsamplerDevice::prepareNative(double /*sampleRate*/, int /*maxBlockSize*/) {
    resetNative();
}

void DownsamplerDevice::resetNative() {
    zohPhase_ = 1.0;
    heldL_ = 0.0f;
    heldR_ = 0.0f;
    prevPreL_ = 0.0f;
    prevPreR_ = 0.0f;
    jitterStepFactor_ = 1.0f;
    jitterWalk_ = 0.0f;
    rngState_ = 0x12345678u;
    ditherEnv_ = 0.0f;
    adaaPrevUL_ = 0.0f;
    adaaPrevUR_ = 0.0f;
    adaaPrevF1L_ = 0.0f;
    adaaPrevF1R_ = 0.0f;
    dcPrevInL_ = 0.0f;
    dcPrevInR_ = 0.0f;
    dcPrevOutL_ = 0.0f;
    dcPrevOutR_ = 0.0f;
    preLpf_.reset();
    reconLpf_.reset();
    postHpf_.reset();
    postLpf_.reset();
    preLpf_.lastFreq = -1.0f;
    reconLpf_.lastFreq = -1.0f;
    postHpf_.lastFreq = -1.0f;
    postLpf_.lastFreq = -1.0f;
}

void DownsamplerDevice::processNativeBlock(juce::AudioBuffer<float>& buffer,
                                             juce::MidiBuffer& /*midiMessages*/,
                                             const MusicalContext& ctx) {
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    const int numCh = buffer.getNumChannels();
    if (numSamples <= 0 || numCh <= 0) return;

    const double hostSr = std::max(8000.0, ctx.sampleRate);
    const bool preFilterOn = getParamValue("pre_filter", 0.0f) >= 0.5f;
    const bool ditherOn = getParamValue("dither", 0.0f) >= 0.5f;

    const float ditherAtk = 1.0f - std::exp(-1.0f / static_cast<float>(std::max(1.0, 0.002 * hostSr)));
    const float ditherRel = 1.0f - std::exp(-1.0f / static_cast<float>(std::max(1.0, 0.080 * hostSr)));
    const float dcR = std::exp(-static_cast<float>(2.0 * kPi * 15.0 / hostSr));

    float* chL = buffer.getWritePointer(0);
    float* chR = (numCh > 1) ? buffer.getWritePointer(1) : nullptr;

    for (int i = 0; i < numSamples; ++i) {
        const float rawL = chL[i];
        const float rawR = chR ? chR[i] : rawL;
        float l = std::isfinite(rawL) ? rawL : 0.0f;
        float r = std::isfinite(rawR) ? rawR : 0.0f;

        // Stereo-linked input envelope for auto-silence gate & dither gate
        const float peakIn = std::max(std::abs(l), std::abs(r));
        const float envCoeff = (peakIn > ditherEnv_) ? ditherAtk : ditherRel;
        ditherEnv_ += envCoeff * (peakIn - ditherEnv_);
        const float envDb = 20.0f * std::log10(std::max(ditherEnv_, 1.0e-7f));
        const float ditherGate = std::clamp((envDb + 60.0f) / 14.0f, 0.0f, 1.0f);
        const float crushGate = std::clamp((envDb + 58.0f) / 12.0f, 0.0f, 1.0f);

        const float targetSr = std::clamp(sampleRateParam_->getNext(), 200.0f, 44100.0f);
        const float jitterFrac = std::clamp(jitterParam_->getNext() * 0.01f, 0.0f, 1.0f);
        const float bitDepth = std::clamp(bitDepthParam_->getNext(), 1.0f, 24.0f);
        const float driveDb = std::clamp(driveParam_->getNext(), 0.0f, 24.0f);
        const float postHpHz = std::clamp(postHpParam_->getNext(), 20.0f, 2000.0f);
        const float postLpHz = std::clamp(postLpParam_->getNext(), 500.0f, 20000.0f);

        // Transparent pass-through when at max rate/bits with no drive/jitter/filter
        if (targetSr >= 44050.0f && jitterFrac < 0.001f && bitDepth >= 23.95f &&
            driveDb <= 0.05f && postHpHz <= 21.0f && postLpHz >= 19850.0f) {
            heldL_ = l;
            heldR_ = r;
            prevPreL_ = l;
            prevPreR_ = r;
            chL[i] = l;
            if (chR) chR[i] = r;
            pushScopeSample(0.5f * (l + r));
            continue;
        }

        // 1. Optional Pre-Filter anti-aliasing LPF
        if (preFilterOn && targetSr < 44050.0f) {
            const float nyquistCut = std::clamp(0.42f * targetSr, 80.0f, static_cast<float>(hostSr * 0.45));
            preLpf_.setButterworth(hostSr, nyquistCut, false);
            preLpf_.processStereo(l, r);
        }

        // 2. Sub-sample interpolated Fractional Zero-Order Hold with smoothed Clock Jitter
        float outL = l;
        float outR = r;
        if (targetSr < 44050.0f || jitterFrac >= 0.001f) {
            const double baseStep = std::min(1.0, static_cast<double>(targetSr) / hostSr);
            const double step = baseStep * static_cast<double>(jitterStepFactor_);
            zohPhase_ += step;
            if (zohPhase_ >= 1.0) {
                const double frac = std::clamp((zohPhase_ - 1.0) / std::max(step, 1.0e-6), 0.0, 1.0);
                heldL_ = l + static_cast<float>(frac) * (prevPreL_ - l);
                heldR_ = r + static_cast<float>(frac) * (prevPreR_ - r);
                zohPhase_ -= std::floor(zohPhase_);
                if (jitterFrac > 0.001f) {
                    const float randSigned = nextUniformSigned(); // [-0.5, 0.5]
                    jitterWalk_ = 0.88f * jitterWalk_ + 0.12f * randSigned;
                    jitterStepFactor_ = std::clamp(1.0f + jitterWalk_ * 0.85f * jitterFrac, 0.45f, 1.85f);
                } else {
                    jitterWalk_ = 0.0f;
                    jitterStepFactor_ = 1.0f;
                }
            }
            outL = heldL_;
            outR = heldR_;
        }
        prevPreL_ = l;
        prevPreR_ = r;

        // 3. 1st-Order ADAA Drive + Symmetric Mid-Tread Bit Depth + Gated TPDF Dither + 15 Hz DC Blocker
        if (driveDb > 0.05f) {
            const float driveGain = std::pow(10.0f, driveDb / 20.0f);
            outL = adaaTanh(outL * driveGain, adaaPrevUL_, adaaPrevF1L_);
            outR = adaaTanh(outR * driveGain, adaaPrevUR_, adaaPrevF1R_);
        } else {
            adaaPrevUL_ = outL;
            adaaPrevUR_ = outR;
            adaaPrevF1L_ = logCoshSafe(outL);
            adaaPrevF1R_ = logCoshSafe(outR);
        }

        if (bitDepth < 23.95f) {
            const float levels = std::pow(2.0f, bitDepth - 1.0f);
            const float invLevels = 1.0f / levels;
            // Only apply TPDF dither at >= 6 bits and capped in amplitude so low bit-depths
            // never erupt into loud broadband white-noise static.
            if (ditherOn && bitDepth >= 6.0f && ditherGate > 1.0e-5f) {
                const float ditherScale = std::min(0.015f, 0.35f * invLevels) * ditherGate;
                outL += (nextUniformSigned() - nextUniformSigned()) * ditherScale;
                outR += (nextUniformSigned() - nextUniformSigned()) * ditherScale;
            }
            const float qL = std::round(outL * levels) * invLevels;
            const float qR = std::round(outR * levels) * invLevels;
            // Smoothly fade quantization off during silence/tails to eliminate idle crackle
            outL = outL + crushGate * (qL - outL);
            outR = outR + crushGate * (qR - outR);

            // 15 Hz 1-pole DC blocker after bit-depth quantization
            const float dcOutL = outL - dcPrevInL_ + dcR * dcPrevOutL_;
            dcPrevInL_ = outL;
            dcPrevOutL_ = dcOutL;
            outL = dcOutL;

            const float dcOutR = outR - dcPrevInR_ + dcR * dcPrevOutR_;
            dcPrevInR_ = outR;
            dcPrevOutR_ = dcOutR;
            outR = dcOutR;
        }

        // 3b. Reconstruction LPF: tames harsh ultrasonic ZOH imaging while keeping musical crunch
        if (targetSr < 44050.0f) {
            const float reconCut = preFilterOn
                ? std::clamp(0.45f * targetSr, 100.0f, static_cast<float>(hostSr * 0.45))
                : std::clamp(std::max(0.65f * targetSr, 3800.0f), 1200.0f, std::min(15500.0f, static_cast<float>(hostSr * 0.44)));
            reconLpf_.setButterworth(hostSr, reconCut, false);
            reconLpf_.processStereo(outL, outR);
        }

        // 4. Post HP / Post LP filters
        if (postHpHz > 21.0f) {
            postHpf_.setButterworth(hostSr, postHpHz, true);
            postHpf_.processStereo(outL, outR);
        }
        if (postLpHz < 19850.0f) {
            postLpf_.setButterworth(hostSr, postLpHz, false);
            postLpf_.processStereo(outL, outR);
        }

        outL = std::isfinite(outL) ? outL : 0.0f;
        outR = std::isfinite(outR) ? outR : 0.0f;
        chL[i] = outL;
        if (chR) chR[i] = outR;

        pushScopeSample(0.5f * (outL + outR));
    }
}

} // namespace angeldaw
