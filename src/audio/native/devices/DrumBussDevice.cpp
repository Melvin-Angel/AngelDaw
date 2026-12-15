#include "DrumBussDevice.h"
#include "../../../ui/theme/AngelDawLookAndFeel.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

namespace {
constexpr float kPi = 3.14159265358979323846f;

inline float shapeDrive(float x, float drive01, DrumBussDevice::DriveType type,
                        float& hardPrevX, float& hardPrevAD) noexcept {
    if (drive01 <= 0.001f) return x;
    switch (type) {
        case DrumBussDevice::DriveType::Soft: {
            const float g = 1.0f + drive01 * 4.5f;
            return std::tanh(x * g) / std::tanh(g);
        }
        case DrumBussDevice::DriveType::Medium: {
            // Smooth C1 asymmetric saturation with exact 0.0 at x = 0 (zero silence DC)
            const float g = 1.0f + drive01 * 6.0f;
            const float xd = x * g;
            const float asym = (xd >= 0.0f)
                ? std::tanh(xd * 1.15f)
                : (std::tanh(xd * 0.85f) / (1.0f + 0.15f * std::abs(xd)));
            const float norm = 1.0f / std::max(0.5f, std::tanh(g));
            return std::clamp(asym * norm, -1.25f, 1.25f);
        }
        case DrumBussDevice::DriveType::Hard: {
            const float g = 1.0f + drive01 * 10.0f;
            const float xd = x * g;
            const float ax = std::abs(xd);
            const float ad = (ax <= 1.0f) ? (0.5f * xd * xd) : (ax - 0.5f);
            const float dx = xd - hardPrevX;
            const float clipped = (std::abs(dx) > 1.0e-4f)
                ? ((ad - hardPrevAD) / dx)
                : std::clamp(0.5f * (xd + hardPrevX), -1.0f, 1.0f);
            hardPrevX = xd;
            hardPrevAD = ad;
            const float soft = (2.0f / kPi) * std::atan(xd * 1.4f);
            const float blended = 0.55f * clipped + 0.45f * soft;
            return blended / (1.0f + 0.4f * (g - 1.0f));
        }
        default:
            return x;
    }
}
} // namespace

DrumBussDevice::DrumBussDevice()
    : NativeDeviceBase(createParameterLayout(), false, true) {
    setOversamplingMode(OversamplingMode::x2);
    driveParam_ = registerSmoothedParam("drive_amount", 0.015);
    crunchParam_ = registerSmoothedParam("crunch", 0.015);
    dampParam_ = registerSmoothedParam("damp_hz", 0.015);
    transientsParam_ = registerSmoothedParam("transients", 0.015);
    boomLevelParam_ = registerSmoothedParam("boom_level", 0.015);
}

juce::Colour DrumBussDevice::getAccentColour() const {
    return Palette::accentAmber;
}

juce::AudioProcessorValueTreeState::ParameterLayout DrumBussDevice::createParameterLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"drive_amount", 1}, "Drive",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 20.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"drive_type", 1}, "Drive Type",
        juce::StringArray{"Soft", "Medium", "Hard"}, 1));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"crunch", 1}, "Crunch",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 15.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    juce::NormalisableRange<float> dampRange(500.0f, 20000.0f, 1.0f);
    dampRange.setSkewForCentre(4500.0f);
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"damp_hz", 1}, "Damp", dampRange, 14000.0f,
        juce::AudioParameterFloatAttributes().withLabel("Hz")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"transients", 1}, "Transients",
        juce::NormalisableRange<float>(-100.0f, 100.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    juce::NormalisableRange<float> atkRange(1.0f, 50.0f, 0.1f);
    atkRange.setSkewForCentre(10.0f);
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"trans_attack", 1}, "Attack", atkRange, 8.0f,
        juce::AudioParameterFloatAttributes().withLabel("ms")));

    juce::NormalisableRange<float> susRange(30.0f, 500.0f, 1.0f);
    susRange.setSkewForCentre(150.0f);
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"trans_sustain", 1}, "Sustain", susRange, 150.0f,
        juce::AudioParameterFloatAttributes().withLabel("ms")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"boom_level", 1}, "Boom",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    juce::NormalisableRange<float> decayRange(50.0f, 1500.0f, 1.0f);
    decayRange.setSkewForCentre(350.0f);
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"boom_decay", 1}, "Decay", decayRange, 350.0f,
        juce::AudioParameterFloatAttributes().withLabel("ms")));

    juce::NormalisableRange<float> freqRange(28.0f, 90.0f, 0.1f);
    freqRange.setSkewForCentre(50.0f);
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"boom_freq", 1}, "Freq", freqRange, 50.0f,
        juce::AudioParameterFloatAttributes().withLabel("Hz")));

    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"boom_key_lock", 1}, "Lock to Key", false));

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"boom_octave", 1}, "Boom Octave",
        juce::StringArray{"Sub (30-60 Hz)", "Low (60-120 Hz)"}, 0));

    addStandardMixOutputParams(layout, 100.0f, 0.0f);
    return layout;
}

std::vector<NativeDeviceBase::FactoryPreset> DrumBussDevice::getFactoryPresets() const {
    return {
        {"Init Punch", {
            {"drive_amount", 20.0f}, {"drive_type", 1.0f}, {"crunch", 15.0f}, {"damp_hz", 14000.0f},
            {"transients", 0.0f}, {"trans_attack", 8.0f}, {"trans_sustain", 150.0f},
            {"boom_level", 0.0f}, {"boom_decay", 350.0f}, {"boom_freq", 50.0f}, {"boom_key_lock", 0.0f}, {"boom_octave", 0.0f},
            {"mix", 100.0f}, {"output_gain", 0.0f}
        }},
        {"808 Key-Locked Sub", {
            {"drive_amount", 28.0f}, {"drive_type", 0.0f}, {"crunch", 10.0f}, {"damp_hz", 12000.0f},
            {"transients", 15.0f}, {"trans_attack", 8.0f}, {"trans_sustain", 150.0f},
            {"boom_level", 45.0f}, {"boom_decay", 550.0f}, {"boom_freq", 50.0f}, {"boom_key_lock", 1.0f}, {"boom_octave", 0.0f},
            {"mix", 100.0f}, {"output_gain", -1.0f}
        }},
        {"Punchy Drum Kit", {
            {"drive_amount", 35.0f}, {"drive_type", 1.0f}, {"crunch", 25.0f}, {"damp_hz", 15000.0f},
            {"transients", 35.0f}, {"trans_attack", 6.0f}, {"trans_sustain", 140.0f},
            {"boom_level", 18.0f}, {"boom_decay", 260.0f}, {"boom_freq", 52.0f}, {"boom_key_lock", 0.0f}, {"boom_octave", 0.0f},
            {"mix", 100.0f}, {"output_gain", -1.5f}
        }},
        {"Aggressive Breakbeat", {
            {"drive_amount", 65.0f}, {"drive_type", 2.0f}, {"crunch", 55.0f}, {"damp_hz", 9500.0f},
            {"transients", 50.0f}, {"trans_attack", 4.0f}, {"trans_sustain", 110.0f},
            {"boom_level", 12.0f}, {"boom_decay", 180.0f}, {"boom_freq", 50.0f}, {"boom_key_lock", 0.0f}, {"boom_octave", 0.0f},
            {"mix", 90.0f}, {"output_gain", -2.5f}
        }},
        {"Tight Techno Kick", {
            {"drive_amount", 40.0f}, {"drive_type", 0.0f}, {"crunch", 18.0f}, {"damp_hz", 11000.0f},
            {"transients", 25.0f}, {"trans_attack", 8.0f}, {"trans_sustain", 150.0f},
            {"boom_level", 55.0f}, {"boom_decay", 220.0f}, {"boom_freq", 50.0f}, {"boom_key_lock", 1.0f}, {"boom_octave", 0.0f},
            {"mix", 100.0f}, {"output_gain", -2.0f}
        }},
        {"Lo-Fi Tape Crunch", {
            {"drive_amount", 50.0f}, {"drive_type", 0.0f}, {"crunch", 40.0f}, {"damp_hz", 4200.0f},
            {"transients", -30.0f}, {"trans_attack", 8.0f}, {"trans_sustain", 150.0f},
            {"boom_level", 0.0f}, {"boom_decay", 350.0f}, {"boom_freq", 50.0f}, {"boom_key_lock", 0.0f}, {"boom_octave", 0.0f},
            {"mix", 100.0f}, {"output_gain", 0.0f}
        }}
    };
}

float DrumBussDevice::computeProjectKeyFreqHz(int projectKeyRootMidi, BoomOctave octave) noexcept {
    const int root = ((projectKeyRootMidi % 12) + 12) % 12;
    const int midi = 36 + root; // C2..B2 base
    float freq = 440.0f * std::pow(2.0f, static_cast<float>(midi - 69) / 12.0f);

    const float minHz = (octave == BoomOctave::Sub) ? 30.0f : 60.0f;
    const float maxHz = (octave == BoomOctave::Sub) ? 60.0f : 120.0f;
    while (freq < minHz) freq *= 2.0f;
    while (freq > maxHz) freq *= 0.5f;
    return freq;
}

void DrumBussDevice::prepareNative(double, int) {
    setOversamplingMode(OversamplingMode::x2);
    resetNative();
}

void DrumBussDevice::resetNative() {
    crunchHpState_.fill(0.0f);
    crunchLpState_.fill(0.0f);
    hardPrevX_.fill(0.0f);
    hardPrevAD_.fill(0.0f);
    dcPrevIn_.fill(0.0f);
    dcPrevOut_.fill(0.0f);
    for (auto& d : dampStage_) d.reset();
    fastEnv_.fill(0.0f);
    slowEnv_.fill(0.0f);
    boomPreLpState_ = 0.0f;
    boomResIc1_ = 0.0f;
    boomResIc2_ = 0.0f;
}

void DrumBussDevice::processNativeBlock(juce::AudioBuffer<float>& buffer,
                                        juce::MidiBuffer&,
                                        const MusicalContext& ctx) {
    const double fs = std::max(8000.0, ctx.sampleRate);
    const int numSamples = buffer.getNumSamples();
    const int numCh = std::min(2, buffer.getNumChannels());
    if (numSamples <= 0 || numCh <= 0) return;

    const auto driveType = static_cast<DriveType>(
        std::clamp(static_cast<int>(std::lround(getParamValue("drive_type", 1.0f))), 0, 2));
    const float transAtkMs = std::clamp(getParamValue("trans_attack", 8.0f), 1.0f, 50.0f);
    const float transSusMs = std::clamp(getParamValue("trans_sustain", 150.0f), 30.0f, 500.0f);

    const float fastAtkCoeff = std::exp(-1.0f / (0.001f * transAtkMs * static_cast<float>(fs)));
    const float fastRelCoeff = std::exp(-1.0f / (0.025f * static_cast<float>(fs)));
    const float slowAtkCoeff = std::exp(-1.0f / (0.001f * transSusMs * 0.5f * static_cast<float>(fs)));
    const float slowRelCoeff = std::exp(-1.0f / (0.001f * transSusMs * static_cast<float>(fs)));

    // Crunch bandpass coefficients (600 Hz HP, 8 kHz LP) + 18 Hz DC blocker
    const float crunchHpCoeff = std::exp(-2.0f * kPi * 600.0f / static_cast<float>(fs));
    const float crunchLpCoeff = std::exp(-2.0f * kPi * 8000.0f / static_cast<float>(fs));
    const float dcCoeff = std::exp(-2.0f * kPi * 18.0f / static_cast<float>(fs));

    // Boom parameters
    const bool keyLock = getParamValue("boom_key_lock", 0.0f) >= 0.5f;
    const auto boomOct = static_cast<BoomOctave>(
        std::clamp(static_cast<int>(std::lround(getParamValue("boom_octave", 0.0f))), 0, 1));
    const float boomFreqHz = keyLock
        ? computeProjectKeyFreqHz(ctx.projectKeyRootMidi, boomOct)
        : std::clamp(getParamValue("boom_freq", 50.0f), 28.0f, 90.0f);
    const float boomDecayMs = std::clamp(getParamValue("boom_decay", 350.0f), 50.0f, 1500.0f);

    activeBoomFreqHz_.store(boomFreqHz, std::memory_order_relaxed);
    activeBoomKeyMidi_.store(ctx.projectKeyRootMidi, std::memory_order_relaxed);

    // Boom exciter SVF resonator coefficients
    const float boomPreLpCoeff = std::exp(-2.0f * kPi * 150.0f / static_cast<float>(fs));
    const float boomG = std::tan(kPi * boomFreqHz / static_cast<float>(fs));
    // Map decayMs (50..1500) to resonator damping k (higher decay = smaller k)
    const float boomQ = std::clamp(0.001f * boomDecayMs * boomFreqHz * 0.45f, 3.0f, 45.0f);
    const float boomK = 1.0f / boomQ;
    const float boomA1 = 1.0f / (1.0f + boomG * (boomG + boomK));
    const float boomA2 = boomG * boomA1;
    const float boomA3 = boomG * boomA2;

    float* chL = buffer.getWritePointer(0);
    float* chR = (numCh > 1) ? buffer.getWritePointer(1) : nullptr;

    float maxTransientActivityDb = 0.0f;

    for (int i = 0; i < numSamples; ++i) {
        const float drive01 = (driveParam_ ? driveParam_->getNext() : 20.0f) * 0.01f;
        const float crunch01 = (crunchParam_ ? crunchParam_->getNext() : 15.0f) * 0.01f;
        const float dampHz = std::clamp(dampParam_ ? dampParam_->getNext() : 14000.0f,
                                        500.0f, std::min(20000.0f, 0.47f * static_cast<float>(fs)));
        const float transAmt = (transientsParam_ ? transientsParam_->getNext() : 0.0f) * 0.01f;
        const float boomLevel01 = (boomLevelParam_ ? boomLevelParam_->getNext() : 0.0f) * 0.01f;

        // Damp 12 dB TPT LP coefficients
        const float dampG = std::tan(kPi * dampHz / static_cast<float>(fs));
        constexpr float dampK = 1.41421356f; // Butterworth Q = 0.707
        const float dampA1 = 1.0f / (1.0f + dampG * (dampG + dampK));
        const float dampA2 = dampG * dampA1;
        const float dampA3 = dampG * dampA2;

        const float inL = chL[i];
        const float inR = chR ? chR[i] : inL;

        // Boom exciter (mono sub sum)
        float boomOut = 0.0f;
        if (boomLevel01 > 0.001f) {
            const float monoIn = 0.5f * (inL + inR);
            boomPreLpState_ = boomPreLpCoeff * boomPreLpState_ + (1.0f - boomPreLpCoeff) * monoIn;
            if (!std::isfinite(boomPreLpState_)) boomPreLpState_ = 0.0f;
            if (!std::isfinite(boomResIc1_) || !std::isfinite(boomResIc2_)) {
                boomResIc1_ = 0.0f;
                boomResIc2_ = 0.0f;
            }
            const float exciterIn = std::tanh(boomPreLpState_ * 1.5f);
            const float v3 = exciterIn - boomResIc2_;
            const float v1 = boomA1 * boomResIc1_ + boomA2 * v3;
            const float v2 = boomResIc2_ + boomA2 * boomResIc1_ + boomA3 * v3;
            boomResIc1_ = std::tanh(2.0f * v1 - boomResIc1_);
            boomResIc2_ = std::tanh(2.0f * v2 - boomResIc2_);
            boomOut = v1 * boomLevel01 * 0.75f;
        }

        auto processCh = [&](int ch, float x) -> float {
            const size_t c = static_cast<size_t>(ch);

            // 1. Transient Shaper (dual-envelope)
            const float rect = std::abs(x);
            const float fC = (rect > fastEnv_[c]) ? fastAtkCoeff : fastRelCoeff;
            const float sC = (rect > slowEnv_[c]) ? slowAtkCoeff : slowRelCoeff;
            fastEnv_[c] = fC * fastEnv_[c] + (1.0f - fC) * rect;
            slowEnv_[c] = sC * slowEnv_[c] + (1.0f - sC) * rect;

            if (std::abs(transAmt) > 0.005f) {
                const float diff = std::max(0.0f, fastEnv_[c] - slowEnv_[c]);
                const float ratio = std::clamp(diff / (slowEnv_[c] + 1e-4f), 0.0f, 2.5f);
                float tGain = 1.0f;
                if (transAmt > 0.0f) {
                    tGain = 1.0f + transAmt * 1.8f * ratio;
                } else {
                    tGain = 1.0f / (1.0f + (-transAmt) * 2.2f * ratio);
                }
                x *= tGain;
                const float activityDb = std::abs(20.0f * std::log10(std::max(tGain, 0.05f)));
                maxTransientActivityDb = std::max(maxTransientActivityDb, activityDb);
            }

            // 2. Main Drive (with 1st-order ADAA on Hard Drive)
            x = shapeDrive(x, drive01, driveType, hardPrevX_[c], hardPrevAD_[c]);

            // 3. Mid-High Crunch (600 Hz .. 8 kHz)
            if (crunch01 > 0.001f) {
                crunchHpState_[c] = crunchHpCoeff * crunchHpState_[c] + (1.0f - crunchHpCoeff) * x;
                const float hp = x - crunchHpState_[c];
                crunchLpState_[c] = crunchLpCoeff * crunchLpState_[c] + (1.0f - crunchLpCoeff) * hp;
                const float band = crunchLpState_[c];
                const float crunched = std::tanh(band * (1.0f + crunch01 * 7.5f));
                x += (crunched - band) * crunch01 * 0.65f;
            }

            // 3b. 18 Hz 1-pole DC blocker after Drive + Crunch
            const float dcOut = x - dcPrevIn_[c] + dcCoeff * dcPrevOut_[c];
            dcPrevIn_[c] = x;
            dcPrevOut_[c] = dcOut;
            x = dcOut;

            // 4. Damp 12 dB LP
            auto& ds = dampStage_[c];
            if (!std::isfinite(ds.ic1eq) || !std::isfinite(ds.ic2eq)) ds.reset();
            const float v3 = x - ds.ic2eq;
            const float v1 = dampA1 * ds.ic1eq + dampA2 * v3;
            const float v2 = ds.ic2eq + dampA2 * ds.ic1eq + dampA3 * v3;
            ds.ic1eq = 2.0f * v1 - ds.ic1eq;
            ds.ic2eq = 2.0f * v2 - ds.ic2eq;

            const float y = v2 + boomOut;
            return std::isfinite(y) ? y : 0.0f;
        };

        chL[i] = processCh(0, inL);
        if (chR) {
            chR[i] = processCh(1, inR);
        }
    }

    setGainReductionDb(std::clamp(maxTransientActivityDb, 0.0f, 24.0f));
}

} // namespace angeldaw
