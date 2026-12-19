#include "NewNativeFxDevices.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

namespace {
constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 6.28318530717958647692f;

inline float svfBp(float x, float fc, float qRes, float sr, float& ic1, float& ic2) noexcept {
    const float safeFc = std::clamp(fc, 30.0f, sr * 0.44f);
    const float g = std::tan(kPi * safeFc / sr);
    const float k = std::clamp(2.0f - 1.9f * std::clamp(qRes, 0.0f, 0.96f), 0.06f, 2.0f);
    const float a1 = 1.0f / (1.0f + g * (g + k));
    const float a2 = g * a1;
    const float a3 = g * a2;
    const float v3 = x - ic2;
    const float v1 = a1 * ic1 + a2 * v3;
    const float v2 = ic2 + a2 * ic1 + a3 * v3;
    ic1 = 2.0f * v1 - ic1;
    ic2 = 2.0f * v2 - ic2;
    return v1;
}

inline float linToDb(float g) noexcept {
    return (g > 1e-6f) ? (20.0f * std::log10(g)) : -100.0f;
}
} // namespace

// =============================================================================
// 1. LinearPhaseEqDevice
// =============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout LinearPhaseEqDevice::createParameterLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    auto dbRange = juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f);
    layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"low_db", 1}, "Low", dbRange, 0.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"mid_db", 1}, "Mid", dbRange, 0.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"high_db", 1}, "High", dbRange, 0.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"hp_hz", 1}, "Low Cut",
        juce::NormalisableRange<float>(20.0f, 500.0f, 1.0f, 0.35f), 20.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"lp_hz", 1}, "High Cut",
        juce::NormalisableRange<float>(2000.0f, 20000.0f, 1.0f, 0.35f), 20000.0f));
    return layout;
}

LinearPhaseEqDevice::LinearPhaseEqDevice()
    : NativeDeviceBase(createParameterLayout(), false, true) {
    setExtraLatencySamples(kTaps / 2);
}

std::vector<NativeDeviceBase::FactoryPreset> LinearPhaseEqDevice::getFactoryPresets() const {
    return {
        { "Flat Linear", { {"low_db", 0.0f}, {"mid_db", 0.0f}, {"high_db", 0.0f}, {"hp_hz", 20.0f}, {"lp_hz", 20000.0f} } },
        { "Master Air", { {"low_db", 0.5f}, {"mid_db", -0.5f}, {"high_db", 2.0f}, {"hp_hz", 28.0f}, {"lp_hz", 20000.0f} } },
        { "Sub Tight", { {"low_db", -1.5f}, {"mid_db", 0.5f}, {"high_db", 1.0f}, {"hp_hz", 42.0f}, {"lp_hz", 18000.0f} } }
    };
}

void LinearPhaseEqDevice::rebuildKernel(double sr, float lowDb, float midDb, float highDb, float hpHz, float lpHz) noexcept {
    const int mid = kTaps / 2;
    const float gLow = std::pow(10.0f, lowDb / 20.0f);
    const float gMid = std::pow(10.0f, midDb / 20.0f);
    const float gHigh = std::pow(10.0f, highDb / 20.0f);

    const float fLow = std::clamp(220.0f / static_cast<float>(sr), 0.001f, 0.45f);
    const float fHigh = std::clamp(2800.0f / static_cast<float>(sr), 0.01f, 0.48f);
    const float fHp = std::clamp(hpHz / static_cast<float>(sr), 0.0001f, 0.2f);
    const float fLp = std::clamp(lpHz / static_cast<float>(sr), 0.05f, 0.495f);

    auto sinc = [](float x) noexcept -> float {
        return (std::abs(x) < 1e-6f) ? 1.0f : (std::sin(kPi * x) / (kPi * x));
    };

    float sum = 0.0f;
    for (int i = 0; i < kTaps; ++i) {
        const float n = static_cast<float>(i - mid);
        const float win = 0.54f - 0.46f * std::cos(kTwoPi * static_cast<float>(i) / static_cast<float>(kTaps - 1));
        const float lpLow = 2.0f * fLow * sinc(2.0f * fLow * n);
        const float lpHigh = 2.0f * fHigh * sinc(2.0f * fHigh * n);
        const float dirac = (i == mid) ? 1.0f : 0.0f;
        const float bpMid = lpHigh - lpLow;
        const float hpHigh = dirac - lpHigh;
        float h = (gLow * lpLow + gMid * bpMid + gHigh * hpHigh);
        if (hpHz > 25.0f) {
            h -= 2.0f * fHp * sinc(2.0f * fHp * n) * 0.5f;
        }
        if (lpHz < 19500.0f) {
            h *= (2.0f * fLp * sinc(2.0f * fLp * n) + 0.5f) * 0.66f;
        }
        kernel_[static_cast<size_t>(i)] = h * win;
        sum += kernel_[static_cast<size_t>(i)];
    }
    if (std::abs(sum) > 1e-4f) {
        const float targetDc = gLow;
        const float scale = targetDc / sum;
        if (scale > 0.2f && scale < 5.0f) {
            for (auto& k : kernel_) k *= scale;
        }
    }
}

void LinearPhaseEqDevice::prepareNative(double sampleRate, int /*maxBlockSize*/) {
    setExtraLatencySamples(kTaps / 2);
    lastLowDb_ = -999.0f;
    resetNative();
    rebuildKernel(sampleRate, 0.0f, 0.0f, 0.0f, 20.0f, 20000.0f);
}

void LinearPhaseEqDevice::resetNative() {
    histL_.fill(0.0f);
    histR_.fill(0.0f);
    writePos_ = 0;
}

void LinearPhaseEqDevice::processNativeBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&, const MusicalContext&) {
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    if (n <= 0 || buffer.getNumChannels() < 1) return;

    const double sr = std::max(8000.0, getEffectiveProcessingSampleRate());
    const float lowDb = getParamValue("low_db", 0.0f);
    const float midDb = getParamValue("mid_db", 0.0f);
    const float highDb = getParamValue("high_db", 0.0f);
    const float hpHz = getParamValue("hp_hz", 20.0f);
    const float lpHz = getParamValue("lp_hz", 20000.0f);

    if (std::abs(lowDb - lastLowDb_) > 0.02f || std::abs(midDb - lastMidDb_) > 0.02f ||
        std::abs(highDb - lastHighDb_) > 0.02f || std::abs(hpHz - lastHpHz_) > 0.5f ||
        std::abs(lpHz - lastLpHz_) > 1.0f) {
        lastLowDb_ = lowDb; lastMidDb_ = midDb; lastHighDb_ = highDb; lastHpHz_ = hpHz; lastLpHz_ = lpHz;
        rebuildKernel(sr, lowDb, midDb, highDb, hpHz, lpHz);
    }

    float* L = buffer.getWritePointer(0);
    float* R = buffer.getNumChannels() > 1 ? buffer.getWritePointer(1) : nullptr;
    for (int i = 0; i < n; ++i) {
        histL_[static_cast<size_t>(writePos_)] = L[i];
        if (R) histR_[static_cast<size_t>(writePos_)] = R[i];
        float accL = 0.0f, accR = 0.0f;
        int rp = writePos_;
        for (int k = 0; k < kTaps; ++k) {
            const float c = kernel_[static_cast<size_t>(k)];
            accL += histL_[static_cast<size_t>(rp)] * c;
            if (R) accR += histR_[static_cast<size_t>(rp)] * c;
            if (--rp < 0) rp = kTaps - 1;
        }
        L[i] = std::isfinite(accL) ? accL : 0.0f;
        if (R) R[i] = std::isfinite(accR) ? accR : 0.0f;
        if (++writePos_ >= kTaps) writePos_ = 0;
        if ((i & 1) == 0) pushScopeSample(L[i]);
    }
}

// =============================================================================
// 2. SoftClipperDevice
// =============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout SoftClipperDevice::createParameterLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"drive_db", 1}, "Drive",
        juce::NormalisableRange<float>(0.0f, 24.0f, 0.1f), 3.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"ceiling_db", 1}, "Ceiling",
        juce::NormalisableRange<float>(-12.0f, 0.0f, 0.1f), -0.3f));
    layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"mode", 1}, "Curve",
        juce::StringArray{"Soft", "Hard", "Cubic", "Tanh"}, 0));
    layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"oversampling", 1}, "Oversampling",
        juce::StringArray{"Off", "2x", "4x"}, 1));
    layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"auto_gain", 1}, "Auto-Gain", false));
    return layout;
}

SoftClipperDevice::SoftClipperDevice()
    : NativeDeviceBase(createParameterLayout(), false, true) {
    driveSmooth_ = registerSmoothedParam("drive_db", 0.012);
    ceilSmooth_ = registerSmoothedParam("ceiling_db", 0.012);
    setOversamplingMode(OversamplingMode::x2);
}

std::vector<NativeDeviceBase::FactoryPreset> SoftClipperDevice::getFactoryPresets() const {
    return {
        { "Drum Bus Glue", { {"drive_db", 3.5f}, {"ceiling_db", -0.3f}, {"mode", 0.0f}, {"oversampling", 1.0f} } },
        { "808 Crunch", { {"drive_db", 8.0f}, {"ceiling_db", -1.0f}, {"mode", 2.0f}, {"oversampling", 2.0f} } },
        { "Hard Brick", { {"drive_db", 6.0f}, {"ceiling_db", -0.1f}, {"mode", 1.0f}, {"oversampling", 2.0f} } }
    };
}

void SoftClipperDevice::prepareNative(double, int) { lastOsIdx_ = -1; }
void SoftClipperDevice::resetNative() { clipGrDb_.store(0.0f, std::memory_order_relaxed); }

void SoftClipperDevice::processNativeBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&, const MusicalContext&) {
    juce::ScopedNoDenormals noDenormals;
    const int osIdx = std::clamp(static_cast<int>(std::lround(getParamValue("oversampling", 1.0f))), 0, 2);
    if (osIdx != lastOsIdx_) {
        lastOsIdx_ = osIdx;
        setOversamplingMode(static_cast<OversamplingMode>(osIdx));
    }
    const int mode = std::clamp(static_cast<int>(std::lround(getParamValue("mode", 0.0f))), 0, 3);
    const bool autoGain = getParamValue("auto_gain", 0.0f) >= 0.5f;
    const int n = buffer.getNumSamples();
    float maxIn = 0.0f, maxOut = 0.0f;

    auto shape = [mode](float x, float ceilLin) noexcept -> float {
        const float u = x / std::max(0.01f, ceilLin);
        float y = u;
        if (mode == 1) y = std::clamp(u, -1.0f, 1.0f);
        else if (mode == 2) {
            const float c = std::clamp(u, -1.5f, 1.5f);
            y = (c - (c * c * c) / 6.75f);
        } else if (mode == 3) {
            y = std::tanh(u);
        } else {
            y = u / std::sqrt(1.0f + u * u);
        }
        return y * ceilLin;
    };

    for (int i = 0; i < n; ++i) {
        const float driveLin = std::pow(10.0f, driveSmooth_->getNext() / 20.0f);
        const float ceilLin = std::pow(10.0f, ceilSmooth_->getNext() / 20.0f);
        const float comp = autoGain ? (1.0f / std::max(0.2f, driveLin)) : 1.0f;
        for (int ch = 0; ch < buffer.getNumChannels(); ++ch) {
            float* d = buffer.getWritePointer(ch);
            const float x = d[i] * driveLin;
            maxIn = std::max(maxIn, std::abs(x));
            float y = shape(x, ceilLin) * comp;
            if (!std::isfinite(y)) y = 0.0f;
            maxOut = std::max(maxOut, std::abs(y));
            d[i] = y;
        }
        if ((i & 1) == 0) pushScopeSample(buffer.getSample(0, i));
    }
    const float gr = (maxIn > maxOut + 1e-4f) ? (linToDb(maxOut) - linToDb(maxIn)) : 0.0f;
    clipGrDb_.store(std::clamp(gr, -24.0f, 0.0f), std::memory_order_relaxed);
}

// =============================================================================
// 3. ResonanceSuppressorDevice
// =============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout ResonanceSuppressorDevice::createParameterLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"depth", 1}, "Depth",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.5f), 45.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"sharpness", 1}, "Sharpness",
        juce::NormalisableRange<float>(0.1f, 1.0f, 0.01f), 0.65f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"threshold_db", 1}, "Threshold",
        juce::NormalisableRange<float>(-48.0f, 0.0f, 0.5f), -18.0f));
    layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"ext_sc", 1}, "Ext Sidechain", false));
    return layout;
}

ResonanceSuppressorDevice::ResonanceSuppressorDevice()
    : NativeDeviceBase(createParameterLayout(), true, true) {}

std::vector<NativeDeviceBase::FactoryPreset> ResonanceSuppressorDevice::getFactoryPresets() const {
    return {
        { "Vocal Harshness", { {"depth", 50.0f}, {"sharpness", 0.72f}, {"threshold_db", -20.0f}, {"ext_sc", 0.0f} } },
        { "Track Unmask SC", { {"depth", 60.0f}, {"sharpness", 0.45f}, {"threshold_db", -24.0f}, {"ext_sc", 1.0f} } }
    };
}

void ResonanceSuppressorDevice::prepareNative(double, int) { resetNative(); }
void ResonanceSuppressorDevice::resetNative() {
    for (auto& b : bands_) b = BandState{};
    for (auto& g : bandGr_) g.store(0.0f, std::memory_order_relaxed);
}

void ResonanceSuppressorDevice::processNativeBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&, const MusicalContext&) {
    juce::ScopedNoDenormals noDenormals;
    static constexpr float kBandFreqs[kBands] = { 180.f, 360.f, 700.f, 1400.f, 2600.f, 4400.f, 7200.f, 11500.f };
    const float sr = static_cast<float>(std::max(8000.0, getEffectiveProcessingSampleRate()));
    const float depth01 = getParamValue("depth", 45.0f) * 0.01f;
    const float sharp = getParamValue("sharpness", 0.65f);
    const float threshLin = std::pow(10.0f, getParamValue("threshold_db", -18.0f) / 20.0f);
    const bool useSc = getParamValue("ext_sc", 0.0f) >= 0.5f;
    const auto* scBuf = useSc ? getExternalSidechainBuffer() : nullptr;

    const int n = buffer.getNumSamples();
    float* L = buffer.getWritePointer(0);
    float* R = buffer.getNumChannels() > 1 ? buffer.getWritePointer(1) : nullptr;
    for (int i = 0; i < n; ++i) {
        const float det = (scBuf && scBuf->getNumSamples() > i) ? scBuf->getSample(0, i) : 0.5f * (L[i] + (R ? R[i] : L[i]));
        float cutL = 0.0f, cutR = 0.0f;
        for (int b = 0; b < kBands; ++b) {
            auto& bs = bands_[static_cast<size_t>(b)];
            const float bDet = svfBp(det, kBandFreqs[b], sharp * 0.85f, sr, bs.ic1L, bs.ic2L);
            const float absD = std::abs(bDet);
            bs.env += (absD > bs.env ? 0.08f : 0.004f) * (absD - bs.env);
            const float excess = std::max(0.0f, bs.env - threshLin);
            const float red = std::clamp(excess * 4.0f * depth01, 0.0f, 0.78f);
            cutL += bDet * red;
            cutR += svfBp(R ? R[i] : L[i], kBandFreqs[b], sharp * 0.85f, sr, bs.ic1R, bs.ic2R) * red;
            if (i == n - 1) bandGr_[static_cast<size_t>(b)].store(red, std::memory_order_relaxed);
        }
        L[i] = std::isfinite(L[i] - cutL) ? (L[i] - cutL) : 0.0f;
        if (R) R[i] = std::isfinite(R[i] - cutR) ? (R[i] - cutR) : 0.0f;
        if ((i & 1) == 0) pushScopeSample(L[i]);
    }
}

// =============================================================================
// 4. PitchHarmonizerDevice
// =============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout PitchHarmonizerDevice::createParameterLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"pitch_st", 1}, "Pitch",
        juce::NormalisableRange<float>(-24.0f, 24.0f, 0.1f), 12.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"harmony_st", 1}, "Harmony",
        juce::NormalisableRange<float>(-24.0f, 24.0f, 1.0f), 7.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"spread", 1}, "Spread",
        juce::NormalisableRange<float>(0.0f, 100.0f, 1.0f), 55.0f));
    return layout;
}

PitchHarmonizerDevice::PitchHarmonizerDevice()
    : NativeDeviceBase(createParameterLayout(), false, true) {}

std::vector<NativeDeviceBase::FactoryPreset> PitchHarmonizerDevice::getFactoryPresets() const {
    return {
        { "Octave Up Shimmer", { {"pitch_st", 12.0f}, {"harmony_st", 12.0f}, {"spread", 60.0f}, {"mix", 35.0f} } },
        { "Sub Octave Thick", { {"pitch_st", -12.0f}, {"harmony_st", -12.0f}, {"spread", 15.0f}, {"mix", 40.0f} } },
        { "Fifth Wide Stack", { {"pitch_st", 7.0f}, {"harmony_st", 12.0f}, {"spread", 85.0f}, {"mix", 30.0f} } }
    };
}

void PitchHarmonizerDevice::prepareNative(double, int) { resetNative(); }
void PitchHarmonizerDevice::resetNative() {
    bufL_.fill(0.0f);
    bufR_.fill(0.0f);
    writePos_ = 0;
    phaseA_ = phaseB_ = 0.0;
}

void PitchHarmonizerDevice::processNativeBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&, const MusicalContext&) {
    juce::ScopedNoDenormals noDenormals;
    const float sr = static_cast<float>(std::max(8000.0, getEffectiveProcessingSampleRate()));
    const float ratioA = std::pow(2.0f, getParamValue("pitch_st", 12.0f) / 12.0f);
    const float ratioB = std::pow(2.0f, getParamValue("harmony_st", 7.0f) / 12.0f);
    const float spread01 = getParamValue("spread", 55.0f) * 0.01f;
    const float winSamples = std::max(512.0f, sr * 0.055f);
    const double incA = static_cast<double>((1.0f - ratioA) / winSamples);
    const double incB = static_cast<double>((1.0f - ratioB) / winSamples);

    auto readTap = [&](const std::array<float, kBufSize>& buf, float delay) noexcept -> float {
        float rp = static_cast<float>(writePos_) - std::clamp(delay, 2.0f, static_cast<float>(kBufSize - 4));
        if (rp < 0.0f) rp += static_cast<float>(kBufSize);
        const int i0 = static_cast<int>(rp) & (kBufSize - 1);
        const int i1 = (i0 + 1) & (kBufSize - 1);
        const float f = rp - std::floor(rp);
        return buf[static_cast<size_t>(i0)] + f * (buf[static_cast<size_t>(i1)] - buf[static_cast<size_t>(i0)]);
    };

    const int n = buffer.getNumSamples();
    float* L = buffer.getWritePointer(0);
    float* R = buffer.getNumChannels() > 1 ? buffer.getWritePointer(1) : nullptr;
    for (int i = 0; i < n; ++i) {
        bufL_[static_cast<size_t>(writePos_)] = L[i];
        bufR_[static_cast<size_t>(writePos_)] = R ? R[i] : L[i];

        const auto wrap = [](double p) { p -= std::floor(p); return p; };
        const float pa0 = static_cast<float>(wrap(phaseA_));
        const float pa1 = static_cast<float>(wrap(phaseA_ + 0.5));
        const float wa0 = 0.5f - 0.5f * std::cos(pa0 * kTwoPi);
        const float wa1 = 0.5f - 0.5f * std::cos(pa1 * kTwoPi);
        const float sA = wa0 * readTap(bufL_, pa0 * winSamples) + wa1 * readTap(bufL_, pa1 * winSamples);

        const float pb0 = static_cast<float>(wrap(phaseB_));
        const float pb1 = static_cast<float>(wrap(phaseB_ + 0.5));
        const float wb0 = 0.5f - 0.5f * std::cos(pb0 * kTwoPi);
        const float wb1 = 0.5f - 0.5f * std::cos(pb1 * kTwoPi);
        const float sB = wb0 * readTap(bufR_, pb0 * winSamples) + wb1 * readTap(bufR_, pb1 * winSamples);

        L[i] = std::isfinite(sA + sB * (1.0f - spread01) * 0.5f) ? (sA * 0.7f + sB * (1.0f - spread01) * 0.3f) : 0.0f;
        if (R) R[i] = std::isfinite(sB * 0.7f + sA * (1.0f - spread01) * 0.3f) ? (sB * 0.7f + sA * (1.0f - spread01) * 0.3f) : 0.0f;
        phaseA_ = wrap(phaseA_ + incA);
        phaseB_ = wrap(phaseB_ + incB);
        writePos_ = (writePos_ + 1) & (kBufSize - 1);
        if ((i & 1) == 0) pushScopeSample(L[i]);
    }
}

// =============================================================================
// 5. VocoderDevice
// =============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout VocoderDevice::createParameterLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"carrier_hz", 1}, "Carrier Hz",
        juce::NormalisableRange<float>(55.0f, 880.0f, 0.5f, 0.45f), 110.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"formant_shift", 1}, "Formant",
        juce::NormalisableRange<float>(0.5f, 2.0f, 0.01f), 1.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"sibilance", 1}, "Sibilance",
        juce::NormalisableRange<float>(0.0f, 100.0f, 1.0f), 25.0f));
    layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"ext_carrier", 1}, "Ext Carrier", false));
    return layout;
}

VocoderDevice::VocoderDevice()
    : NativeDeviceBase(createParameterLayout(), true, true) {}

std::vector<NativeDeviceBase::FactoryPreset> VocoderDevice::getFactoryPresets() const {
    return {
        { "Robot Lead", { {"carrier_hz", 110.0f}, {"formant_shift", 1.0f}, {"sibilance", 25.0f} } },
        { "Bright Talkbox", { {"carrier_hz", 165.0f}, {"formant_shift", 1.25f}, {"sibilance", 40.0f} } }
    };
}

void VocoderDevice::prepareNative(double, int) { resetNative(); }
void VocoderDevice::resetNative() {
    for (auto& b : bands_) b = Band{};
    carrierPhase_ = 0.0;
}

void VocoderDevice::processNativeBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&, const MusicalContext&) {
    juce::ScopedNoDenormals noDenormals;
    const float sr = static_cast<float>(std::max(8000.0, getEffectiveProcessingSampleRate()));
    const float carHz = getParamValue("carrier_hz", 110.0f);
    const float formant = getParamValue("formant_shift", 1.0f);
    const float sib01 = getParamValue("sibilance", 25.0f) * 0.01f;
    const bool extCar = getParamValue("ext_carrier", 0.0f) >= 0.5f;
    const auto* scBuf = extCar ? getExternalSidechainBuffer() : nullptr;

    const int n = buffer.getNumSamples();
    float* L = buffer.getWritePointer(0);
    float* R = buffer.getNumChannels() > 1 ? buffer.getWritePointer(1) : nullptr;
    for (int i = 0; i < n; ++i) {
        const float modIn = 0.5f * (L[i] + (R ? R[i] : L[i]));
        rng_ = rng_ * 1664525u + 1013904223u;
        const float noise = static_cast<float>(static_cast<int32_t>(rng_)) / 2147483648.0f;
        carrierPhase_ += static_cast<double>(carHz) / sr;
        if (carrierPhase_ >= 1.0) carrierPhase_ -= 1.0;
        const float saw = static_cast<float>(2.0 * carrierPhase_ - 1.0) * 0.65f + noise * 0.15f * sib01;
        const float carL = (scBuf && scBuf->getNumSamples() > i) ? scBuf->getSample(0, i) : saw;
        const float carR = (scBuf && scBuf->getNumChannels() > 1 && scBuf->getNumSamples() > i) ? scBuf->getSample(1, i) : carL;

        float outL = 0.0f, outR = 0.0f;
        for (int b = 0; b < kBands; ++b) {
            const float fMod = 100.0f * std::pow(2.0f, static_cast<float>(b) * 0.42f);
            const float fCar = fMod * formant;
            auto& bd = bands_[static_cast<size_t>(b)];
            const float m = svfBp(modIn, fMod, 0.72f, sr, bd.modIc1, bd.modIc2);
            const float a = std::abs(m);
            bd.env += (a > bd.env ? 0.15f : 0.015f) * (a - bd.env);
            outL += svfBp(carL, fCar, 0.72f, sr, bd.carIc1L, bd.carIc2L) * bd.env * 2.2f;
            outR += svfBp(carR, fCar, 0.72f, sr, bd.carIc1R, bd.carIc2R) * bd.env * 2.2f;
        }
        L[i] = std::isfinite(outL) ? std::clamp(outL, -1.5f, 1.5f) : 0.0f;
        if (R) R[i] = std::isfinite(outR) ? std::clamp(outR, -1.5f, 1.5f) : 0.0f;
        if ((i & 1) == 0) pushScopeSample(L[i]);
    }
}

// =============================================================================
// 6. SignalScopeDevice
// =============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout SignalScopeDevice::createParameterLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"gain_db", 1}, "Trim",
        juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f));
    layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"invert_phase", 1}, "Invert Phase", false));
    return layout;
}

SignalScopeDevice::SignalScopeDevice()
    : NativeDeviceBase(createParameterLayout(), false, false) {}

std::vector<NativeDeviceBase::FactoryPreset> SignalScopeDevice::getFactoryPresets() const {
    return {
        { "Unity Scope", { {"gain_db", 0.0f}, {"invert_phase", 0.0f} } }
    };
}

void SignalScopeDevice::prepareNative(double, int) { resetNative(); }
void SignalScopeDevice::resetNative() {
    rmsDb_.store(-100.0f, std::memory_order_relaxed);
    peakDb_.store(-100.0f, std::memory_order_relaxed);
    corr_.store(1.0f, std::memory_order_relaxed);
}

void SignalScopeDevice::processNativeBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&, const MusicalContext&) {
    const int n = buffer.getNumSamples();
    if (n <= 0) return;
    const float gain = std::pow(10.0f, getParamValue("gain_db", 0.0f) / 20.0f) * (getParamValue("invert_phase", 0.0f) >= 0.5f ? -1.0f : 1.0f);
    double sumSq = 0.0, corrNum = 0.0, denL = 0.0, denR = 0.0;
    float peak = 0.0f;
    float* L = buffer.getWritePointer(0);
    float* R = buffer.getNumChannels() > 1 ? buffer.getWritePointer(1) : L;
    for (int i = 0; i < n; ++i) {
        L[i] *= gain;
        if (R != L) R[i] *= gain;
        const float l = L[i], r = R[i];
        sumSq += 0.5 * (l * l + r * r);
        peak = std::max(peak, std::max(std::abs(l), std::abs(r)));
        corrNum += l * r;
        denL += l * l;
        denR += r * r;
        if ((i & 1) == 0) pushScopeSample(0.5f * (l + r));
    }
    rmsDb_.store(linToDb(static_cast<float>(std::sqrt(sumSq / n))), std::memory_order_relaxed);
    peakDb_.store(linToDb(peak), std::memory_order_relaxed);
    const double den = std::sqrt(std::max(1e-12, denL * denR));
    corr_.store(static_cast<float>(std::clamp(corrNum / den, -1.0, 1.0)), std::memory_order_relaxed);
}

} // namespace angeldaw
