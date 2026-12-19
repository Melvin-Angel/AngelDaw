#include "RoarDistortionDevice.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

namespace {
constexpr float kPi = 3.14159265358979323846f;

const juce::StringArray kOversamplingChoices{"Off", "2x", "4x"};
const juce::StringArray kRoutingChoices{"Serial", "Parallel", "Multiband", "Mid/Side"};
const juce::StringArray kShaperChoices{
    "Soft Clip",
    "Warm Tube",
    "Tape Sat",
    "Hard Clip",
    "Diode",
    "Foldback",
    "Bitcrush",
    "Rectify"
};
} // namespace

juce::String RoarDistortionDevice::stageParamId(int stageIndex1Based, const char* suffix) {
    return "s" + juce::String(stageIndex1Based) + "_" + suffix;
}

void RoarDistortionDevice::Biquad::setLowPass(double sr, float freqHz, float q) noexcept {
    const float fs = static_cast<float>(std::max(8000.0, sr));
    const float fc = std::clamp(freqHz, 10.0f, 0.47f * fs);
    const float w0 = 2.0f * kPi * fc / fs;
    const float cosW = std::cos(w0);
    const float sinW = std::sin(w0);
    const float alpha = sinW / (2.0f * std::max(0.1f, q));
    const float a0 = 1.0f + alpha;
    b0 = ((1.0f - cosW) * 0.5f) / a0;
    b1 = (1.0f - cosW) / a0;
    b2 = b0;
    a1 = (-2.0f * cosW) / a0;
    a2 = (1.0f - alpha) / a0;
}

void RoarDistortionDevice::Biquad::setHighPass(double sr, float freqHz, float q) noexcept {
    const float fs = static_cast<float>(std::max(8000.0, sr));
    const float fc = std::clamp(freqHz, 10.0f, 0.47f * fs);
    const float w0 = 2.0f * kPi * fc / fs;
    const float cosW = std::cos(w0);
    const float sinW = std::sin(w0);
    const float alpha = sinW / (2.0f * std::max(0.1f, q));
    const float a0 = 1.0f + alpha;
    b0 = ((1.0f + cosW) * 0.5f) / a0;
    b1 = -(1.0f + cosW) / a0;
    b2 = b0;
    a1 = (-2.0f * cosW) / a0;
    a2 = (1.0f - alpha) / a0;
}

void RoarDistortionDevice::Biquad::setAllPass(double sr, float freqHz, float q) noexcept {
    const float fs = static_cast<float>(std::max(8000.0, sr));
    const float fc = std::clamp(freqHz, 10.0f, 0.47f * fs);
    const float w0 = 2.0f * kPi * fc / fs;
    const float cosW = std::cos(w0);
    const float sinW = std::sin(w0);
    const float alpha = sinW / (2.0f * std::max(0.1f, q));
    const float a0 = 1.0f + alpha;
    b0 = (1.0f - alpha) / a0;
    b1 = (-2.0f * cosW) / a0;
    b2 = (1.0f + alpha) / a0;
    a1 = (-2.0f * cosW) / a0;
    a2 = (1.0f - alpha) / a0;
}

void RoarDistortionDevice::Biquad::setLowShelf(double sr, float freqHz, float gainDb) noexcept {
    const float fs = static_cast<float>(std::max(8000.0, sr));
    const float fc = std::clamp(freqHz, 10.0f, 0.45f * fs);
    const float A = std::pow(10.0f, std::clamp(gainDb, -24.0f, 24.0f) / 40.0f);
    const float w0 = 2.0f * kPi * fc / fs;
    const float cosW = std::cos(w0);
    const float sinW = std::sin(w0);
    const float alpha = sinW * 0.5f * std::sqrt(2.0f);
    const float sqA2 = 2.0f * std::sqrt(A) * alpha;
    const float a0 = (A + 1.0f) + (A - 1.0f) * cosW + sqA2;
    b0 = (A * ((A + 1.0f) - (A - 1.0f) * cosW + sqA2)) / a0;
    b1 = (2.0f * A * ((A - 1.0f) - (A + 1.0f) * cosW)) / a0;
    b2 = (A * ((A + 1.0f) - (A - 1.0f) * cosW - sqA2)) / a0;
    a1 = (-2.0f * ((A - 1.0f) + (A + 1.0f) * cosW)) / a0;
    a2 = ((A + 1.0f) + (A - 1.0f) * cosW - sqA2) / a0;
}

void RoarDistortionDevice::Biquad::setHighShelf(double sr, float freqHz, float gainDb) noexcept {
    const float fs = static_cast<float>(std::max(8000.0, sr));
    const float fc = std::clamp(freqHz, 10.0f, 0.45f * fs);
    const float A = std::pow(10.0f, std::clamp(gainDb, -24.0f, 24.0f) / 40.0f);
    const float w0 = 2.0f * kPi * fc / fs;
    const float cosW = std::cos(w0);
    const float sinW = std::sin(w0);
    const float alpha = sinW * 0.5f * std::sqrt(2.0f);
    const float sqA2 = 2.0f * std::sqrt(A) * alpha;
    const float a0 = (A + 1.0f) - (A - 1.0f) * cosW + sqA2;
    b0 = (A * ((A + 1.0f) + (A - 1.0f) * cosW + sqA2)) / a0;
    b1 = (-2.0f * A * ((A - 1.0f) + (A + 1.0f) * cosW)) / a0;
    b2 = (A * ((A + 1.0f) + (A - 1.0f) * cosW - sqA2)) / a0;
    a1 = (2.0f * ((A - 1.0f) - (A + 1.0f) * cosW)) / a0;
    a2 = ((A + 1.0f) - (A - 1.0f) * cosW - sqA2) / a0;
}

juce::AudioProcessorValueTreeState::ParameterLayout RoarDistortionDevice::createParameterLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"oversampling", 1}, "Oversampling", kOversamplingChoices, 1)); // 2x default

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"routing", 1}, "Routing", kRoutingChoices, 0)); // Serial default

    for (int i = 1; i <= kNumStages; ++i) {
        const juce::String prefix = "Stage " + juce::String(i) + " ";
        layout.add(std::make_unique<juce::AudioParameterChoice>(
            juce::ParameterID{stageParamId(i, "shape"), 1},
            prefix + "Shape",
            kShaperChoices,
            (i == 1) ? 1 : (i == 2 ? 2 : 0)));

        layout.add(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID{stageParamId(i, "drive"), 1},
            prefix + "Drive",
            juce::NormalisableRange<float>(0.0f, 36.0f, 0.1f),
            (i == 1) ? 12.0f : 0.0f,
            juce::AudioParameterFloatAttributes().withLabel("dB")));

        layout.add(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID{stageParamId(i, "bias"), 1},
            prefix + "Bias",
            juce::NormalisableRange<float>(-1.0f, 1.0f, 0.01f),
            0.0f));

        layout.add(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID{stageParamId(i, "amount"), 1},
            prefix + "Amount",
            juce::NormalisableRange<float>(0.0f, 100.0f, 0.5f),
            (i == 1) ? 100.0f : 0.0f,
            juce::AudioParameterFloatAttributes().withLabel("%")));
    }

    // Feedback Loop
    juce::NormalisableRange<float> fbTimeRange(1.0f, 200.0f, 0.1f);
    fbTimeRange.setSkewForCentre(25.0f);
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"fb_time", 1}, "Feedback Time", fbTimeRange, 15.0f,
        juce::AudioParameterFloatAttributes().withLabel("ms")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"fb_amount", 1}, "Feedback",
        juce::NormalisableRange<float>(0.0f, 95.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    juce::NormalisableRange<float> fbLpRange(200.0f, 20000.0f, 1.0f);
    fbLpRange.setSkewForCentre(3000.0f);
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"fb_lp", 1}, "Feedback LP", fbLpRange, 8000.0f,
        juce::AudioParameterFloatAttributes().withLabel("Hz")));

    juce::NormalisableRange<float> fbHpRange(20.0f, 2000.0f, 1.0f);
    fbHpRange.setSkewForCentre(200.0f);
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"fb_hp", 1}, "Feedback HP", fbHpRange, 80.0f,
        juce::AudioParameterFloatAttributes().withLabel("Hz")));

    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"fb_invert", 1}, "Feedback Invert", false));

    // Post Tone & Output
    juce::NormalisableRange<float> lcRange(20.0f, 500.0f, 0.5f);
    lcRange.setSkewForCentre(80.0f);
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"post_lc", 1}, "Low Cut", lcRange, 20.0f,
        juce::AudioParameterFloatAttributes().withLabel("Hz")));

    juce::NormalisableRange<float> hcRange(1000.0f, 20000.0f, 1.0f);
    hcRange.setSkewForCentre(6000.0f);
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"post_hc", 1}, "High Cut", hcRange, 20000.0f,
        juce::AudioParameterFloatAttributes().withLabel("Hz")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"post_tilt", 1}, "Tilt EQ",
        juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("dB")));

    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"auto_gain", 1}, "Auto-Gain", true));

    addStandardMixOutputParams(layout, 100.0f, 0.0f);
    return layout;
}

RoarDistortionDevice::RoarDistortionDevice()
    : NativeDeviceBase(createParameterLayout(), /*hasSidechainBus=*/false, /*useBaseMixAndOutput=*/true) {
    auto& apvts = getApvts();
    oversamplingParam_ = apvts.getRawParameterValue("oversampling");
    routingParam_      = apvts.getRawParameterValue("routing");

    for (int i = 0; i < kNumStages; ++i) {
        auto& sp = stageParams_[static_cast<size_t>(i)];
        sp.shape     = apvts.getRawParameterValue(stageParamId(i + 1, "shape"));
        sp.driveDb   = registerSmoothedParam(stageParamId(i + 1, "drive"), 0.015);
        sp.bias      = registerSmoothedParam(stageParamId(i + 1, "bias"), 0.015);
        sp.amountPct = registerSmoothedParam(stageParamId(i + 1, "amount"), 0.015);
    }

    fbTimeMs_    = registerSmoothedParam("fb_time", 0.025);
    fbAmountPct_ = registerSmoothedParam("fb_amount", 0.015);
    fbLpHz_      = apvts.getRawParameterValue("fb_lp");
    fbHpHz_      = apvts.getRawParameterValue("fb_hp");
    fbInvert_    = apvts.getRawParameterValue("fb_invert");

    postLcHz_      = apvts.getRawParameterValue("post_lc");
    postHcHz_      = apvts.getRawParameterValue("post_hc");
    postTiltDb_    = apvts.getRawParameterValue("post_tilt");
    autoGainParam_ = apvts.getRawParameterValue("auto_gain");

    setOversamplingMode(OversamplingMode::x2);
    setAutoGainEnabled(true);
}

void RoarDistortionDevice::prepareNative(double sampleRate, int /*maxBlockSize*/) {
    // Pre-allocate feedback delay buffer for up to 250 ms at 4x oversampled rate
    const int minCap = static_cast<int>(std::ceil(0.25 * std::max(8000.0, sampleRate) * 4.0)) + 16;
    int pow2Cap = 1024;
    while (pow2Cap < minCap) pow2Cap <<= 1;

    fbDelayL_.assign(static_cast<size_t>(pow2Cap), 0.0f);
    fbDelayR_.assign(static_cast<size_t>(pow2Cap), 0.0f);
    fbMask_ = pow2Cap - 1;
    fbWritePos_ = 0;

    lastEffectiveSr_ = 0.0;
    lastPostLc_ = -1.0f;
    lastPostHc_ = -1.0f;
    lastPostTilt_ = 999.0f;
    resetNative();
}

void RoarDistortionDevice::resetNative() {
    std::fill(fbDelayL_.begin(), fbDelayL_.end(), 0.0f);
    std::fill(fbDelayR_.begin(), fbDelayR_.end(), 0.0f);
    fbWritePos_ = 0;
    fbLpStateL_ = fbLpStateR_ = 0.0f;
    fbHpStateL_ = fbHpStateR_ = 0.0f;
    fbHpPrevInL_ = fbHpPrevInR_ = 0.0f;
    fbGateEnv_ = 0.0f;

    xoverLowL_.reset(); xoverLowR_.reset();
    xoverHighL_.reset(); xoverHighR_.reset();
    xoverLowApL_.reset(); xoverLowApR_.reset();

    for (auto& st : stageState_) {
        st[0].reset();
        st[1].reset();
    }

    postLcL_.reset(); postLcR_.reset();
    postHcL_.reset(); postHcR_.reset();
    postTiltLsL_.reset(); postTiltLsR_.reset();
    postTiltHsL_.reset(); postTiltHsR_.reset();
}

float RoarDistortionDevice::evaluateShaperSample(ShaperType type,
                                                 float input,
                                                 float driveDb,
                                                 float bias,
                                                 float amountPct) noexcept {
    const float amt = std::clamp(amountPct * 0.01f, 0.0f, 1.0f);
    if (amt <= 0.0001f) return input;

    const float driveGain = std::pow(10.0f, std::clamp(driveDb, 0.0f, 36.0f) / 24.0f);
    const float biasOffset = std::clamp(bias, -1.0f, 1.0f) * 0.35f;
    const float x = input * driveGain + biasOffset;
    float y = x;

    switch (type) {
        case ShaperType::SoftClip: {
            y = std::tanh(x);
            break;
        }
        case ShaperType::WarmTube: {
            // Smooth C1 asymmetric triode curve (no rail slam)
            y = (x >= 0.0f)
                ? std::tanh(x * 1.15f)
                : (std::tanh(x * 0.82f) / (1.0f + 0.12f * std::abs(x)));
            break;
        }
        case ShaperType::TapeSat: {
            // Smooth atan tape saturation
            y = (2.0f / kPi) * std::atan(x * 1.4f);
            break;
        }
        case ShaperType::HardClip: {
            y = std::clamp(x, -1.0f, 1.0f);
            break;
        }
        case ShaperType::Diode: {
            // Smooth C-infinity asymmetric diode clipping (zero DC at x=0, no slope kinks)
            constexpr float kDiodeBias = 0.25f;
            static const float kDiodeZero = std::tanh(kDiodeBias);
            y = std::tanh(1.6f * x + kDiodeBias) - kDiodeZero;
            break;
        }
        case ShaperType::Foldback: {
            // Soft-compressed musical wavefolder (prevents excessive aliasing wraps)
            const float folded = std::tanh(x * 0.22f) * 3.5f;
            y = std::sin(folded * kPi * 0.5f);
            break;
        }
        case ShaperType::Bitcrush: {
            // Musical soft-limited bitcrusher: compress extreme pre-drive before quantizing
            // so quiet signals and high drive don't erupt into harsh square-wave static.
            const float normX = std::tanh(x * 0.55f);
            const float steps = std::clamp(48.0f - (driveDb / 36.0f) * 42.0f, 5.0f, 48.0f);
            const float q = std::round(normX * steps) / steps;
            y = 0.82f * q + 0.18f * normX;
            break;
        }
        case ShaperType::Rectify: {
            // Full-wave rectifier with ZERO DC at silence (x = 0 -> y = 0)
            y = std::tanh(std::abs(x) * 1.3f);
            break;
        }
    }

    const float shaped = std::clamp(y, -2.0f, 2.0f);
    return input + amt * (shaped - input);
}

float RoarDistortionDevice::processStageSample(ShaperType type,
                                               float input,
                                               float driveDb,
                                               float bias,
                                               float amountPct,
                                               ShaperStageState& state,
                                               float dcCoeff,
                                               float usLpAlpha) noexcept {
    const float amt = std::clamp(amountPct * 0.01f, 0.0f, 1.0f);
    if (amt <= 0.0001f) return input;

    // Gentle pre-shaper conditioning to keep high-frequency intermodulation musical
    state.preLpState += usLpAlpha * (input - state.preLpState);
    const float condIn = 0.75f * input + 0.25f * state.preLpState;

    // Musical drive scaling: smooth curve so 0..36 dB maps to rich saturation instead of instant square-wave slam
    const float driveGain = std::pow(10.0f, std::clamp(driveDb, 0.0f, 36.0f) / 24.0f);
    const float biasOffset = std::clamp(bias, -1.0f, 1.0f) * 0.35f;
    const float x = condIn * driveGain + biasOffset;

    // Compute zero-input DC offset for this bias so silence stays strictly at 0.0
    const float biasZero = (std::abs(biasOffset) > 1.0e-5f) ? std::tanh(biasOffset) : 0.0f;

    auto adaa1 = [&](float adCur, float directVal) noexcept -> float {
        const float dx = x - state.prevX;
        float out = directVal;
        if (std::abs(dx) > 1.0e-4f) {
            out = (adCur - state.prevAD) / dx;
        }
        state.prevX = x;
        state.prevAD = adCur;
        return out;
    };

    float y = x;
    switch (type) {
        case ShaperType::SoftClip: {
            const float ax = std::abs(x);
            const float ad = ax + std::log1p(std::exp(-2.0f * ax)) - 0.69314718f;
            y = adaa1(ad, std::tanh(0.5f * (x + state.prevX)));
            break;
        }
        case ShaperType::WarmTube: {
            y = (x >= 0.0f)
                ? std::tanh(x * 1.15f)
                : (std::tanh(x * 0.82f) / (1.0f + 0.12f * std::abs(x)));
            state.prevX = x;
            state.prevAD = 0.0f;
            break;
        }
        case ShaperType::TapeSat: {
            constexpr float kScale = 1.4f;
            const float u = x * kScale;
            const float ad = (2.0f / kPi) * (x * std::atan(u) - (0.5f / kScale) * std::log1p(u * u));
            y = adaa1(ad, (2.0f / kPi) * std::atan(0.5f * (x + state.prevX) * kScale));
            break;
        }
        case ShaperType::HardClip: {
            const float ax = std::abs(x);
            const float ad = (ax <= 1.0f) ? (0.5f * x * x) : (ax - 0.5f);
            y = adaa1(ad, std::clamp(0.5f * (x + state.prevX), -1.0f, 1.0f));
            break;
        }
        case ShaperType::Diode: {
            constexpr float kDiodeBias = 0.25f;
            static const float kDiodeZero = std::tanh(kDiodeBias);
            const float u = 1.6f * x + kDiodeBias;
            const float au = std::abs(u);
            const float ad = (au + std::log1p(std::exp(-2.0f * au)) - 0.69314718f) / 1.6f - kDiodeZero * x;
            const float xm = 0.5f * (x + state.prevX);
            y = adaa1(ad, std::tanh(1.6f * xm + kDiodeBias) - kDiodeZero);
            break;
        }
        case ShaperType::Foldback: {
            const float folded = std::tanh(x * 0.22f) * 3.5f;
            y = std::sin(folded * kPi * 0.5f);
            state.prevX = x;
            state.prevAD = 0.0f;
            break;
        }
        case ShaperType::Bitcrush: {
            const float normX = std::tanh(x * 0.55f);
            const float steps = std::clamp(48.0f - (driveDb / 36.0f) * 42.0f, 5.0f, 48.0f);
            const float q = std::round(normX * steps) / steps;
            y = 0.82f * q + 0.18f * normX;
            state.prevX = x;
            state.prevAD = 0.0f;
            break;
        }
        case ShaperType::Rectify: {
            y = std::tanh(std::abs(x) * 1.3f);
            state.prevX = x;
            state.prevAD = 0.0f;
            break;
        }
    }

    // Subtract bias zero-point DC before DC blocker so silence never produces a transient impulse
    y -= biasZero;

    // 1-pole DC blocker (~18 Hz HPF) to eliminate asymmetry/rectify DC before downstream stages
    const float dcOut = y - state.dcPrevIn + dcCoeff * state.dcPrevOut;
    state.dcPrevIn = y;
    state.dcPrevOut = dcOut;

    // Gentle inter-stage ultrasonic conditioning (~16 kHz LPF)
    state.usLpState += usLpAlpha * (dcOut - state.usLpState);

    // Musical output leveling: keep stage output controlled as drive rises
    const float stageTrim = 1.0f / (1.0f + 0.14f * std::max(0.0f, driveGain - 1.0f));
    const float shaped = std::clamp(state.usLpState * stageTrim, -1.6f, 1.6f);
    return input + amt * (shaped - input);
}

void RoarDistortionDevice::processNativeBlock(juce::AudioBuffer<float>& buffer,
                                              juce::MidiBuffer& /*midiMessages*/,
                                              const MusicalContext& ctx) {
    const int numSamples = buffer.getNumSamples();
    const int numCh = std::min(2, buffer.getNumChannels());
    if (numSamples <= 0 || numCh <= 0) return;

    // Sync Oversampling & Auto-Gain modes
    const int osIdx = std::clamp(static_cast<int>(std::lround(oversamplingParam_->load(std::memory_order_relaxed))), 0, 2);
    setOversamplingMode(static_cast<OversamplingMode>(osIdx));
    setAutoGainEnabled(autoGainParam_->load(std::memory_order_relaxed) >= 0.5f);

    const double sr = std::max(8000.0, ctx.sampleRate);
    const float postLc = postLcHz_->load(std::memory_order_relaxed);
    const float postHc = postHcHz_->load(std::memory_order_relaxed);
    const float postTilt = postTiltDb_->load(std::memory_order_relaxed);

    const bool srChanged = (std::abs(sr - lastEffectiveSr_) > 1.0);
    if (srChanged) {
        lastEffectiveSr_ = sr;
        xoverLowL_.reset(); xoverLowR_.reset();
        xoverHighL_.reset(); xoverHighR_.reset();
        xoverLowApL_.reset(); xoverLowApR_.reset();
        xoverLowL_.setCutoff(sr, 250.0f);
        xoverLowR_.setCutoff(sr, 250.0f);
        xoverHighL_.setCutoff(sr, 2500.0f);
        xoverHighR_.setCutoff(sr, 2500.0f);
        xoverLowApL_.setAllPass(sr, 2500.0f, 0.70710678f);
        xoverLowApR_.setAllPass(sr, 2500.0f, 0.70710678f);
        for (auto& st : stageState_) {
            st[0].reset();
            st[1].reset();
        }
    }
    if (srChanged || std::abs(postLc - lastPostLc_) > 0.1f) {
        lastPostLc_ = postLc;
        postLcL_.setHighPass(sr, postLc);
        postLcR_.setHighPass(sr, postLc);
    }
    if (srChanged || std::abs(postHc - lastPostHc_) > 0.5f) {
        lastPostHc_ = postHc;
        postHcL_.setLowPass(sr, postHc);
        postHcR_.setLowPass(sr, postHc);
    }
    if (srChanged || std::abs(postTilt - lastPostTilt_) > 0.05f) {
        lastPostTilt_ = postTilt;
        postTiltLsL_.setLowShelf(sr, 1000.0f, -postTilt * 0.5f);
        postTiltLsR_.setLowShelf(sr, 1000.0f, -postTilt * 0.5f);
        postTiltHsL_.setHighShelf(sr, 1000.0f, postTilt * 0.5f);
        postTiltHsR_.setHighShelf(sr, 1000.0f, postTilt * 0.5f);
    }

    const auto routing = static_cast<RoutingMode>(
        std::clamp(static_cast<int>(std::lround(routingParam_->load(std::memory_order_relaxed))), 0, 3));

    const auto s1Type = static_cast<ShaperType>(std::clamp(static_cast<int>(std::lround(stageParams_[0].shape->load(std::memory_order_relaxed))), 0, 7));
    const auto s2Type = static_cast<ShaperType>(std::clamp(static_cast<int>(std::lround(stageParams_[1].shape->load(std::memory_order_relaxed))), 0, 7));
    const auto s3Type = static_cast<ShaperType>(std::clamp(static_cast<int>(std::lround(stageParams_[2].shape->load(std::memory_order_relaxed))), 0, 7));

    // Feedback filter coefficients (1-pole)
    const float fbLpFc = std::clamp(fbLpHz_->load(std::memory_order_relaxed), 200.0f, static_cast<float>(0.45 * sr));
    const float fbHpFc = std::clamp(fbHpHz_->load(std::memory_order_relaxed), 20.0f, static_cast<float>(0.45 * sr));
    const float lpAlpha = 1.0f - std::exp(-2.0f * kPi * fbLpFc / static_cast<float>(sr));
    const float hpAlpha = std::exp(-2.0f * kPi * fbHpFc / static_cast<float>(sr));
    const float fbSign = (fbInvert_->load(std::memory_order_relaxed) >= 0.5f) ? -1.0f : 1.0f;

    // Feedback envelope gate coefficients (fast attack ~1ms, smooth release ~180ms)
    const float fbEnvAtk = 1.0f - std::exp(-1.0f / static_cast<float>(0.001 * sr));
    const float fbEnvRel = 1.0f - std::exp(-1.0f / static_cast<float>(0.180 * sr));

    // Per-stage DC blocker (~18 Hz) and musical anti-fizz conditioning (~15 kHz) coefficients
    const float dcCoeff = std::exp(-2.0f * kPi * 18.0f / static_cast<float>(sr));
    const float usFc = std::min(15000.0f, static_cast<float>(0.40 * sr));
    const float usLpAlpha = 1.0f - std::exp(-2.0f * kPi * usFc / static_cast<float>(sr));

    float* chL = buffer.getWritePointer(0);
    float* chR = (numCh > 1) ? buffer.getWritePointer(1) : chL;

    for (int i = 0; i < numSamples; ++i) {
        const float d1 = stageParams_[0].driveDb->getNext();
        const float b1 = stageParams_[0].bias->getNext();
        const float a1 = stageParams_[0].amountPct->getNext();

        const float d2 = stageParams_[1].driveDb->getNext();
        const float b2 = stageParams_[1].bias->getNext();
        const float a2 = stageParams_[1].amountPct->getNext();

        const float d3 = stageParams_[2].driveDb->getNext();
        const float b3 = stageParams_[2].bias->getNext();
        const float a3 = stageParams_[2].amountPct->getNext();

        const float fbMs  = fbTimeMs_->getNext();
        const float fbAmt = std::clamp(fbAmountPct_->getNext() * 0.01f, 0.0f, 0.95f);

        const float rawInL = chL[i];
        const float rawInR = (numCh > 1) ? chR[i] : rawInL;

        // Track input level so feedback decays cleanly to silence when no audio is playing
        const float rawPeak = std::max(std::abs(rawInL), std::abs(rawInR));
        const float envCoeff = (rawPeak > fbGateEnv_) ? fbEnvAtk : fbEnvRel;
        fbGateEnv_ += envCoeff * (rawPeak - fbGateEnv_);
        // Smooth gate: 0 below -66 dBFS (0.0005), 1 above -48 dBFS (0.004)
        const float fbGate = std::clamp((fbGateEnv_ - 0.0005f) / 0.0035f, 0.0f, 1.0f);

        // Read feedback from delay line (gain-normalized & gated to prevent idle self-oscillation)
        float fbTapL = 0.0f;
        float fbTapR = 0.0f;
        if (fbMask_ > 0 && fbAmt > 0.0001f && fbGate > 0.0001f) {
            const float delaySamples = std::clamp(static_cast<float>(fbMs * 0.001 * sr), 1.0f, static_cast<float>(fbMask_ - 2));
            const int d0 = static_cast<int>(delaySamples);
            const float frac = delaySamples - static_cast<float>(d0);
            const int p0 = (fbWritePos_ - d0) & fbMask_;
            const int p1 = (fbWritePos_ - d0 - 1) & fbMask_;
            fbTapL = fbDelayL_[static_cast<size_t>(p0)] * (1.0f - frac) + fbDelayL_[static_cast<size_t>(p1)] * frac;
            fbTapR = fbDelayR_[static_cast<size_t>(p0)] * (1.0f - frac) + fbDelayR_[static_cast<size_t>(p1)] * frac;

            // 1-pole HPF -> LPF -> soft-clip inside feedback loop
            fbHpStateL_ = hpAlpha * (fbHpStateL_ + fbTapL - fbHpPrevInL_);
            fbHpPrevInL_ = fbTapL;
            fbLpStateL_ += lpAlpha * (fbHpStateL_ - fbLpStateL_);

            fbHpStateR_ = hpAlpha * (fbHpStateR_ + fbTapR - fbHpPrevInR_);
            fbHpPrevInR_ = fbTapR;
            fbLpStateR_ += lpAlpha * (fbHpStateR_ - fbLpStateR_);

            // Scale feedback conservatively so high-drive stages create musical comb/saturation
            // resonance rather than chaotic self-oscillating static.
            const float effectiveFb = std::min(0.48f, fbAmt * 0.45f) * fbGate * fbSign;
            fbTapL = std::tanh(fbLpStateL_ * 0.65f) * effectiveFb;
            fbTapR = std::tanh(fbLpStateR_ * 0.65f) * effectiveFb;
        } else if (fbMask_ > 0) {
            // Gently decay feedback filter states when gated off
            fbLpStateL_ *= 0.99f;
            fbLpStateR_ *= 0.99f;
            fbHpStateL_ *= 0.99f;
            fbHpStateR_ *= 0.99f;
        }

        const float inL = rawInL + fbTapL;
        const float inR = rawInR + fbTapR;

        float outL = inL;
        float outR = inR;

        switch (routing) {
            case RoutingMode::Serial: {
                outL = processStageSample(s1Type, inL, d1, b1, a1, stageState_[0][0], dcCoeff, usLpAlpha);
                outL = processStageSample(s2Type, outL, d2, b2, a2, stageState_[1][0], dcCoeff, usLpAlpha);
                outL = processStageSample(s3Type, outL, d3, b3, a3, stageState_[2][0], dcCoeff, usLpAlpha);

                outR = processStageSample(s1Type, inR, d1, b1, a1, stageState_[0][1], dcCoeff, usLpAlpha);
                outR = processStageSample(s2Type, outR, d2, b2, a2, stageState_[1][1], dcCoeff, usLpAlpha);
                outR = processStageSample(s3Type, outR, d3, b3, a3, stageState_[2][1], dcCoeff, usLpAlpha);
                break;
            }
            case RoutingMode::Parallel: {
                const float y1L = processStageSample(s1Type, inL, d1, b1, a1, stageState_[0][0], dcCoeff, usLpAlpha);
                const float y2L = processStageSample(s2Type, inL, d2, b2, a2, stageState_[1][0], dcCoeff, usLpAlpha);
                const float y3L = processStageSample(s3Type, inL, d3, b3, a3, stageState_[2][0], dcCoeff, usLpAlpha);
                outL = (y1L + y2L + y3L) * (1.0f / 3.0f);

                const float y1R = processStageSample(s1Type, inR, d1, b1, a1, stageState_[0][1], dcCoeff, usLpAlpha);
                const float y2R = processStageSample(s2Type, inR, d2, b2, a2, stageState_[1][1], dcCoeff, usLpAlpha);
                const float y3R = processStageSample(s3Type, inR, d3, b3, a3, stageState_[2][1], dcCoeff, usLpAlpha);
                outR = (y1R + y2R + y3R) * (1.0f / 3.0f);
                break;
            }
            case RoutingMode::Multiband: {
                float lowL, midHighL, midL, highL;
                xoverLowL_.split(inL, lowL, midHighL);
                lowL = xoverLowApL_.process(lowL);
                xoverHighL_.split(midHighL, midL, highL);
                outL = processStageSample(s1Type, lowL, d1, b1, a1, stageState_[0][0], dcCoeff, usLpAlpha)
                     + processStageSample(s2Type, midL, d2, b2, a2, stageState_[1][0], dcCoeff, usLpAlpha)
                     + processStageSample(s3Type, highL, d3, b3, a3, stageState_[2][0], dcCoeff, usLpAlpha);

                float lowR, midHighR, midR, highR;
                xoverLowR_.split(inR, lowR, midHighR);
                lowR = xoverLowApR_.process(lowR);
                xoverHighR_.split(midHighR, midR, highR);
                outR = processStageSample(s1Type, lowR, d1, b1, a1, stageState_[0][1], dcCoeff, usLpAlpha)
                     + processStageSample(s2Type, midR, d2, b2, a2, stageState_[1][1], dcCoeff, usLpAlpha)
                     + processStageSample(s3Type, highR, d3, b3, a3, stageState_[2][1], dcCoeff, usLpAlpha);
                break;
            }
            case RoutingMode::MidSide: {
                const float mid  = 0.5f * (inL + inR);
                const float side = 0.5f * (inL - inR);
                const float sMid  = processStageSample(s1Type, mid, d1, b1, a1, stageState_[0][0], dcCoeff, usLpAlpha);
                const float sSide = processStageSample(s2Type, side, d2, b2, a2, stageState_[1][0], dcCoeff, usLpAlpha);
                outL = processStageSample(s3Type, sMid + sSide, d3, b3, a3, stageState_[2][0], dcCoeff, usLpAlpha);
                outR = processStageSample(s3Type, sMid - sSide, d3, b3, a3, stageState_[2][1], dcCoeff, usLpAlpha);
                break;
            }
        }

        // Write bounded signal to feedback delay line (decays to 0 when gated)
        if (fbMask_ > 0) {
            fbDelayL_[static_cast<size_t>(fbWritePos_)] = std::tanh(outL * 0.65f) * fbGate;
            fbDelayR_[static_cast<size_t>(fbWritePos_)] = std::tanh(outR * 0.65f) * fbGate;
            fbWritePos_ = (fbWritePos_ + 1) & fbMask_;
        }

        // Post Tone: Low Cut -> High Cut -> Tilt EQ
        outL = postLcL_.process(outL);
        outL = postHcL_.process(outL);
        outL = postTiltHsL_.process(postTiltLsL_.process(outL));

        outR = postLcR_.process(outR);
        outR = postHcR_.process(outR);
        outR = postTiltHsR_.process(postTiltLsR_.process(outR));

        // Soft safety clipper (ceiling ~ +6 dBFS)
        outL = 2.0f * std::tanh(outL * 0.5f);
        outR = 2.0f * std::tanh(outR * 0.5f);

        chL[i] = outL;
        if (numCh > 1) chR[i] = outR;

        const float monoPost = 0.5f * (outL + outR);
        pushScopeSample(monoPost);
        pushFftSample(0.5f * (rawInL + rawInR), monoPost);
    }
}

std::vector<NativeDeviceBase::FactoryPreset> RoarDistortionDevice::getFactoryPresets() const {
    return {
        {
            "808 Multiband Growl",
            {
                {"oversampling", 1.0f}, {"routing", 2.0f},
                {"s1_shape", 1.0f}, {"s1_drive", 10.0f}, {"s1_bias", 0.05f}, {"s1_amount", 65.0f},
                {"s2_shape", 0.0f}, {"s2_drive", 22.0f}, {"s2_bias", 0.15f}, {"s2_amount", 100.0f},
                {"s3_shape", 2.0f}, {"s3_drive", 14.0f}, {"s3_bias", 0.0f}, {"s3_amount", 80.0f},
                {"fb_time", 15.0f}, {"fb_amount", 0.0f}, {"fb_lp", 8000.0f}, {"fb_hp", 80.0f}, {"fb_invert", 0.0f},
                {"post_lc", 28.0f}, {"post_hc", 12000.0f}, {"post_tilt", 1.5f},
                {"auto_gain", 1.0f}, {"mix", 100.0f}, {"output_gain", 0.0f}
            }
        },
        {
            "Warm Analog Tape",
            {
                {"oversampling", 1.0f}, {"routing", 0.0f},
                {"s1_shape", 2.0f}, {"s1_drive", 9.0f}, {"s1_bias", 0.08f}, {"s1_amount", 85.0f},
                {"s2_shape", 1.0f}, {"s2_drive", 4.0f}, {"s2_bias", 0.0f}, {"s2_amount", 40.0f},
                {"s3_shape", 0.0f}, {"s3_drive", 0.0f}, {"s3_bias", 0.0f}, {"s3_amount", 0.0f},
                {"fb_time", 15.0f}, {"fb_amount", 0.0f}, {"fb_lp", 8000.0f}, {"fb_hp", 80.0f}, {"fb_invert", 0.0f},
                {"post_lc", 24.0f}, {"post_hc", 15500.0f}, {"post_tilt", -1.0f},
                {"auto_gain", 1.0f}, {"mix", 100.0f}, {"output_gain", 0.0f}
            }
        },
        {
            "Foldback Lead Rip",
            {
                {"oversampling", 2.0f}, {"routing", 0.0f},
                {"s1_shape", 5.0f}, {"s1_drive", 18.0f}, {"s1_bias", 0.2f}, {"s1_amount", 90.0f},
                {"s2_shape", 3.0f}, {"s2_drive", 12.0f}, {"s2_bias", 0.0f}, {"s2_amount", 65.0f},
                {"s3_shape", 0.0f}, {"s3_drive", 6.0f}, {"s3_bias", 0.0f}, {"s3_amount", 50.0f},
                {"fb_time", 8.0f}, {"fb_amount", 18.0f}, {"fb_lp", 6500.0f}, {"fb_hp", 180.0f}, {"fb_invert", 0.0f},
                {"post_lc", 80.0f}, {"post_hc", 14000.0f}, {"post_tilt", 2.0f},
                {"auto_gain", 1.0f}, {"mix", 85.0f}, {"output_gain", -1.5f}
            }
        },
        {
            "Vocal Edge Exciter",
            {
                {"oversampling", 1.0f}, {"routing", 1.0f},
                {"s1_shape", 1.0f}, {"s1_drive", 14.0f}, {"s1_bias", 0.1f}, {"s1_amount", 75.0f},
                {"s2_shape", 4.0f}, {"s2_drive", 10.0f}, {"s2_bias", -0.05f}, {"s2_amount", 50.0f},
                {"s3_shape", 2.0f}, {"s3_drive", 6.0f}, {"s3_bias", 0.0f}, {"s3_amount", 40.0f},
                {"fb_time", 15.0f}, {"fb_amount", 0.0f}, {"fb_lp", 8000.0f}, {"fb_hp", 80.0f}, {"fb_invert", 0.0f},
                {"post_lc", 110.0f}, {"post_hc", 16000.0f}, {"post_tilt", 2.5f},
                {"auto_gain", 1.0f}, {"mix", 35.0f}, {"output_gain", 0.0f}
            }
        },
        {
            "Feedback Metallic Resonator",
            {
                {"oversampling", 1.0f}, {"routing", 0.0f},
                {"s1_shape", 0.0f}, {"s1_drive", 15.0f}, {"s1_bias", 0.0f}, {"s1_amount", 100.0f},
                {"s2_shape", 5.0f}, {"s2_drive", 8.0f}, {"s2_bias", 0.15f}, {"s2_amount", 55.0f},
                {"s3_shape", 2.0f}, {"s3_drive", 4.0f}, {"s3_bias", 0.0f}, {"s3_amount", 50.0f},
                {"fb_time", 6.5f}, {"fb_amount", 72.0f}, {"fb_lp", 5200.0f}, {"fb_hp", 240.0f}, {"fb_invert", 1.0f},
                {"post_lc", 60.0f}, {"post_hc", 11000.0f}, {"post_tilt", 0.5f},
                {"auto_gain", 1.0f}, {"mix", 75.0f}, {"output_gain", -2.0f}
            }
        },
        {
            "Subtle Console Warmth",
            {
                {"oversampling", 1.0f}, {"routing", 3.0f},
                {"s1_shape", 1.0f}, {"s1_drive", 5.5f}, {"s1_bias", 0.03f}, {"s1_amount", 60.0f},
                {"s2_shape", 2.0f}, {"s2_drive", 4.0f}, {"s2_bias", 0.0f}, {"s2_amount", 45.0f},
                {"s3_shape", 0.0f}, {"s3_drive", 2.5f}, {"s3_bias", 0.0f}, {"s3_amount", 30.0f},
                {"fb_time", 15.0f}, {"fb_amount", 0.0f}, {"fb_lp", 8000.0f}, {"fb_hp", 80.0f}, {"fb_invert", 0.0f},
                {"post_lc", 20.0f}, {"post_hc", 19000.0f}, {"post_tilt", 0.0f},
                {"auto_gain", 1.0f}, {"mix", 100.0f}, {"output_gain", 0.0f}
            }
        }
    };
}

} // namespace angeldaw
