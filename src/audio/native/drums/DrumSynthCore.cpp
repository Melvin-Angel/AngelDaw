#include "DrumSynthCore.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kTwoPi = 6.28318530717958647692;

inline float fastTanh(float x) noexcept {
    if (x < -4.0f) return -1.0f;
    if (x > 4.0f) return 1.0f;
    return std::tanh(x);
}

inline float nextWhite(uint32_t& rng) noexcept {
    rng = rng * 1664525u + 1013904223u;
    return (static_cast<float>(static_cast<int32_t>(rng)) / 2147483648.0f);
}

inline float svfBandpass(float input, float fc, float res01, float sr, float& ic1, float& ic2) noexcept {
    const float safeFc = std::clamp(fc, 40.0f, sr * 0.43f);
    const float g = std::tan(static_cast<float>(kPi) * safeFc / sr);
    const float k = 2.0f - 1.9f * std::clamp(res01, 0.0f, 0.94f);
    const float a1 = 1.0f / (1.0f + g * (g + k));
    const float a2 = g * a1;
    const float a3 = g * a2;
    const float v3 = input - ic2;
    const float v1 = a1 * ic1 + a2 * v3;
    const float v2 = ic2 + a2 * ic1 + a3 * v3;
    ic1 = 2.0f * v1 - ic1;
    ic2 = 2.0f * v2 - ic2;
    return v1;
}
} // namespace

void DrumSynthCore::prepare(double sampleRate) noexcept {
    sampleRate_ = std::max(8000.0, sampleRate);
    reset();
}

void DrumSynthCore::reset() noexcept {
    for (auto& v : voices_) {
        v.active = false;
        v.choking = false;
        v.chokeGain = 1.0f;
        v.ampEnv = 0.0f;
        v.noiseEnv = 0.0f;
        v.pitchEnv = 0.0f;
        v.svfIc1 = v.svfIc2 = 0.0f;
        v.svf2Ic1 = v.svf2Ic2 = 0.0f;
        v.hpPrev = v.hpOut = v.lpState = 0.0f;
        v.apState = 0.0f;
        v.crushHold = 0.0f;
        v.crushCounter = 0;
    }
}

bool DrumSynthCore::isActive() const noexcept {
    for (const auto& v : voices_) {
        if (v.active) return true;
    }
    return false;
}

void DrumSynthCore::choke() noexcept {
    for (auto& v : voices_) {
        if (v.active) {
            v.choking = true;
        }
    }
}

void DrumSynthCore::trigger(const DrumSynthParams& params, float velocity, float pitchOffsetSemis) noexcept {
    int chosen = -1;
    for (int i = 0; i < kMaxVoices; ++i) {
        if (!voices_[static_cast<size_t>(i)].active) {
            chosen = i;
            break;
        }
    }
    if (chosen < 0) {
        uint64_t oldest = UINT64_MAX;
        for (int i = 0; i < kMaxVoices; ++i) {
            if (voices_[static_cast<size_t>(i)].ageOrder < oldest) {
                oldest = voices_[static_cast<size_t>(i)].ageOrder;
                chosen = i;
            }
        }
        if (chosen < 0) chosen = 0;
    }

    auto& v = voices_[static_cast<size_t>(chosen)];
    v.active = true;
    v.params = params;
    v.velocity = std::clamp(velocity, 0.05f, 1.0f);
    v.pitchOffsetSemis = std::clamp(pitchOffsetSemis, -36.0f, 36.0f);
    v.ageSec = 0.0;
    v.ageOrder = ++ageCounter_;
    v.phase0 = 0.0;
    v.phase1 = 0.0;
    v.hatPhases.fill(0.0);
    v.pitchEnv = 1.0f;
    v.ampEnv = 1.0f;
    v.noiseEnv = 1.0f;
    v.chokeGain = 1.0f;
    v.choking = false;
    v.svfIc1 = v.svfIc2 = 0.0f;
    v.svf2Ic1 = v.svf2Ic2 = 0.0f;
    v.hpPrev = v.hpOut = v.lpState = 0.0f;
    v.apState = 0.0f;
    v.crushHold = 0.0f;
    v.crushCounter = 0;
    v.rng = 0x13572468u + static_cast<uint32_t>(v.ageOrder * 2654435761u);
}

void DrumSynthCore::renderVoiceSample(Voice& v, float& outL, float& outR) noexcept {
    const float sr = static_cast<float>(sampleRate_);
    const float dt = 1.0f / sr;
    v.ageSec += static_cast<double>(dt);

    if (v.choking) {
        const float chokeCoeff = std::exp(-1.0f / (0.005f * sr));
        v.chokeGain *= chokeCoeff;
        if (v.chokeGain < 1.0e-4f) {
            v.active = false;
            outL = outR = 0.0f;
            return;
        }
    }

    const float pitchRatio = std::pow(2.0f, (v.params.tuneSemis + v.pitchOffsetSemis) / 12.0f);
    const float decaySec = std::clamp(v.params.decayMs * 0.001f, 0.015f, 3.0f);
    const float punch01 = std::clamp(v.params.punch * 0.01f, 0.0f, 1.0f);
    const float tone01 = std::clamp(v.params.tone * 0.01f, 0.0f, 1.0f);
    const float grit01 = std::clamp(v.params.grit * 0.01f, 0.0f, 1.0f);
    const float gainLin = juce::Decibels::decibelsToGain(std::clamp(v.params.gainDb, -24.0f, 12.0f));
    const int character = std::clamp(v.params.character, 0, 2);
    const int gritMode = std::clamp(v.params.gritMode, 0, 2);
    const float width01 = std::clamp(v.params.stereoWidth * 0.01f, 0.0f, 1.0f);

    const float velPunch = std::clamp(punch01 * (0.75f + 0.35f * v.velocity), 0.0f, 1.0f);
    const float velTone = std::clamp(tone01 * (0.80f + 0.30f * v.velocity), 0.0f, 1.0f);

    float out = 0.0f;
    float sideDiff = 0.0f;

    switch (v.params.model) {
        case DrumSynthModel::Kick: {
            float baseFreq = 50.0f * pitchRatio;
            float sweepDepth = 1.2f + 4.8f * velPunch;
            float sweepTau = 0.010f + 0.032f * (1.0f - 0.5f * velPunch);
            float clickDur = 0.006f;
            float clickAmt = 0.15f + 0.45f * velTone;
            float chestAmt = 0.0f;

            if (character == 1) { // Punch 909: harder high-freq click + 120-180 Hz mid-chest knock
                baseFreq = 54.0f * pitchRatio;
                sweepDepth = 1.8f + 5.2f * velPunch;
                sweepTau = 0.014f + 0.020f * (1.0f - 0.5f * velPunch);
                clickDur = 0.009f;
                clickAmt = 0.35f + 0.65f * velTone;
                chestAmt = 0.32f;
            } else if (character == 2) { // Acoustic / Afro: tight woody beater + shorter pitch drop
                baseFreq = 60.0f * pitchRatio;
                sweepDepth = 0.9f + 2.8f * velPunch;
                sweepTau = 0.007f + 0.012f * (1.0f - 0.5f * velPunch);
                clickDur = 0.004f;
                clickAmt = 0.25f + 0.40f * velTone;
                chestAmt = 0.18f;
            }

            const float pDecay = std::exp(-dt / sweepTau);
            v.pitchEnv *= pDecay;

            const float freq = baseFreq * (1.0f + sweepDepth * v.pitchEnv);
            v.phase0 += static_cast<double>(freq) / sampleRate_;
            if (v.phase0 >= 1.0) v.phase0 -= 1.0;

            const float body = std::sin(static_cast<float>(kTwoPi * v.phase0));
            float chest = 0.0f;
            if (chestAmt > 0.001f) {
                v.phase1 += static_cast<double>(145.0f * pitchRatio) / sampleRate_;
                if (v.phase1 >= 1.0) v.phase1 -= 1.0;
                const float chestEnv = std::exp(-static_cast<float>(v.ageSec) / 0.028f);
                chest = std::sin(static_cast<float>(kTwoPi * v.phase1)) * chestEnv * chestAmt;
            }

            const float clickEnv = (v.ageSec < clickDur) ? (1.0f - static_cast<float>(v.ageSec) / clickDur) : 0.0f;
            const float rawNoise = nextWhite(v.rng);
            const float clickSig = (character == 2)
                ? svfBandpass(rawNoise, 1100.0f + 1600.0f * velTone, 0.45f, sr, v.svfIc1, v.svfIc2)
                : rawNoise;
            const float click = clickSig * clickEnv * clickAmt;

            const float ampCoeff = std::exp(-3.8f / (decaySec * sr));
            v.ampEnv *= ampCoeff;

            out = (body + chest + click) * v.ampEnv;
            break;
        }

        case DrumSynthModel::Snare: {
            float bodyFreq = (character == 2 ? 225.0f : 185.0f) * pitchRatio;
            const float pCoeff = std::exp(-dt / (character == 1 ? 0.014f : 0.020f));
            v.pitchEnv *= pCoeff;
            const float freq = bodyFreq * (1.0f + 0.8f * velPunch * v.pitchEnv);

            v.phase0 += static_cast<double>(freq) / sampleRate_;
            if (v.phase0 >= 1.0) v.phase0 -= 1.0;
            v.phase1 += static_cast<double>(freq * (character == 2 ? 1.84f : 1.52f)) / sampleRate_;
            if (v.phase1 >= 1.0) v.phase1 -= 1.0;

            const float shellDecay = std::max(0.025f, decaySec * (character == 2 ? 0.55f : 0.38f));
            const float shellEnv = std::exp(-static_cast<float>(v.ageSec) / shellDecay);
            const float shell = (0.68f * std::sin(static_cast<float>(kTwoPi * v.phase0)) +
                                 0.32f * std::sin(static_cast<float>(kTwoPi * v.phase1))) * shellEnv;

            const float wireCoeff = std::exp(-4.2f / (decaySec * sr));
            v.noiseEnv *= wireCoeff;
            v.ampEnv = std::max(shellEnv, v.noiseEnv);

            const float white = nextWhite(v.rng);
            float wireFc = 1400.0f + 4200.0f * velTone;
            float wireRes = 0.25f;
            float wireGain = 0.55f + 0.75f * velTone;
            float shellGain = 1.0f - 0.45f * velTone;

            if (character == 1) { // Crisp 909 / Trap: tight high-passed snap + sharp crack
                wireFc = 2200.0f + 5600.0f * velTone;
                wireRes = 0.32f;
                wireGain = 0.75f + 0.85f * velTone;
                shellGain *= 0.85f;
            } else if (character == 2) { // Rim-Snare / Afro: prominent woody/metallic shell ping + tight dry wire
                wireFc = 1800.0f + 3200.0f * velTone;
                wireRes = 0.42f;
                wireGain = 0.32f + 0.45f * velTone;
                shellGain = 1.20f - 0.25f * velTone;
            }

            const float wires = svfBandpass(white, wireFc, wireRes, sr, v.svfIc1, v.svfIc2) * v.noiseEnv;
            const float crack = (v.ageSec < 0.003) ? (white * (character == 1 ? 0.75f : 0.50f) * velPunch) : 0.0f;
            out = shell * shellGain + wires * wireGain + crack;
            break;
        }

        case DrumSynthModel::Clap: {
            const float white = nextWhite(v.rng);
            const float bp = svfBandpass(white, (950.0f + 2200.0f * velTone) * std::clamp(pitchRatio, 0.5f, 2.2f),
                                         character == 1 ? 0.34f : 0.44f, sr, v.svfIc1, v.svfIc2);

            int numBursts = 3;
            float spacing = 0.009f + 0.005f * (1.0f - velPunch);
            float tailScale = 0.55f;
            if (character == 1) { // Tight Snap / Drill
                numBursts = 2;
                spacing = 0.0045f + 0.002f * (1.0f - velPunch);
                tailScale = 0.32f;
            } else if (character == 2) { // Crowd / Wide
                numBursts = 6;
                spacing = 0.014f + 0.008f * (1.0f - velPunch);
                tailScale = 0.72f;
            }

            const float t = static_cast<float>(v.ageSec);
            float burst = 0.0f;
            float panBurst = 0.0f;
            for (int b = 0; b < numBursts; ++b) {
                const float bt = t - static_cast<float>(b) * spacing;
                if (bt >= 0.0f && bt < spacing * 1.15f) {
                    const float envB = std::exp(-bt / 0.0035f);
                    burst += envB;
                    panBurst += ((b % 2 == 0) ? 1.0f : -1.0f) * envB;
                }
            }
            const float tailStart = static_cast<float>(numBursts) * spacing;
            float tail = 0.0f;
            if (t >= tailStart) {
                tail = std::exp(-(t - tailStart) / std::max(0.022f, decaySec * tailScale));
            }
            v.ampEnv = (t < tailStart) ? 1.0f : tail;
            out = bp * (burst * 0.72f + tail * (character == 1 ? 0.55f : 0.85f));
            if (width01 > 0.01f) {
                const float decorr = svfBandpass(nextWhite(v.rng), 1400.0f + 1800.0f * velTone, 0.3f, sr, v.svf2Ic1, v.svf2Ic2);
                sideDiff = (bp * panBurst * 0.55f + decorr * tail * 0.60f) * width01;
            }
            break;
        }

        case DrumSynthModel::ClosedHat:
        case DrumSynthModel::OpenHat: {
            static constexpr float kHatRatios[6] = { 1.0f, 1.447f, 1.617f, 1.926f, 2.502f, 2.663f };
            const float baseHatHz = 340.0f * pitchRatio;
            float metallic = 0.0f;
            for (int k = 0; k < 6; ++k) {
                const float f = std::clamp(baseHatHz * kHatRatios[k], 80.0f, sr * 0.44f);
                v.hatPhases[static_cast<size_t>(k)] += static_cast<double>(f) / sampleRate_;
                if (v.hatPhases[static_cast<size_t>(k)] >= 1.0) v.hatPhases[static_cast<size_t>(k)] -= 1.0;
                metallic += (v.hatPhases[static_cast<size_t>(k)] < 0.5) ? 0.16f : -0.16f;
            }
            const float white = nextWhite(v.rng);
            float raw = metallic * (0.65f + 0.25f * velPunch) + white * 0.35f;
            if (character == 1) { // Modern Trap / Drill: brighter noise-weighted sizzle
                raw = metallic * (0.40f + 0.20f * velPunch) + white * 0.65f;
            } else if (character == 2) { // Lo-Fi / Crushed: pre-filter sample-rate decimation
                if (++v.crushCounter >= 4) {
                    v.crushCounter = 0;
                    v.crushHold = std::round(raw * 12.0f) / 12.0f;
                }
                raw = v.crushHold;
            }

            // High-pass sheen
            const float hp = 0.90f * (v.hpOut + raw - v.hpPrev);
            v.hpPrev = raw;
            v.hpOut = hp;

            const float bpFc = (character == 1 ? 6800.0f : 4800.0f) + 6000.0f * velTone;
            const float bp = svfBandpass(hp, bpFc, 0.22f, sr, v.svfIc1, v.svfIc2);
            const float effDecay = (v.params.model == DrumSynthModel::ClosedHat)
                ? std::min(decaySec, 0.28f)
                : std::max(decaySec, 0.16f);
            v.ampEnv *= std::exp(-4.5f / (effDecay * sr));
            out = (hp * (character == 1 ? 0.55f : 0.42f) + bp * 0.85f) * v.ampEnv;
            if (width01 > 0.01f) {
                sideDiff = (hp * 0.35f - bp * 0.25f) * v.ampEnv * width01;
            }
            break;
        }

        case DrumSynthModel::RimPerc: {
            const float baseFreq = (character == 1 ? 340.0f : (character == 2 ? 520.0f : 420.0f)) * pitchRatio;
            const float fmRatio = (character == 2) ? 2.76f : (character == 1 ? 1.5f : 2.15f);
            v.phase1 += static_cast<double>(baseFreq * fmRatio) / sampleRate_;
            if (v.phase1 >= 1.0) v.phase1 -= 1.0;
            const float fm = std::sin(static_cast<float>(kTwoPi * v.phase1)) * (0.40f * velPunch * v.ampEnv);

            v.phase0 += static_cast<double>(baseFreq) / sampleRate_;
            if (v.phase0 >= 1.0) v.phase0 -= 1.0;

            const float wood = std::sin(static_cast<float>(kTwoPi * v.phase0 + fm));
            const float white = nextWhite(v.rng);
            float knock = svfBandpass(white, 1500.0f + 2200.0f * velTone,
                                      character == 2 ? 0.72f : 0.55f, sr, v.svfIc1, v.svfIc2);
            if (character == 1) { // Hollow / Afro Block: dual-bandpass hollow resonance
                const float res2 = svfBandpass(wood + white * 0.25f, baseFreq * 2.4f, 0.65f, sr, v.svf2Ic1, v.svf2Ic2);
                knock = knock * 0.5f + res2 * 0.85f;
            }

            v.ampEnv *= std::exp(-4.8f / (std::min(decaySec, 0.45f) * sr));
            out = (wood * (character == 2 ? 0.60f : 0.78f) + knock * 0.50f) * v.ampEnv;
            if (width01 > 0.01f) {
                sideDiff = knock * 0.45f * v.ampEnv * width01;
            }
            break;
        }

        case DrumSynthModel::Shaker: {
            const float white = nextWhite(v.rng);
            float fc = (4200.0f + 5200.0f * velTone) * std::clamp(pitchRatio, 0.6f, 1.8f);
            float res = 0.30f;
            float mod = 1.0f;

            if (character == 1) { // Cabasa / Gritty: modulated metallic bead texture
                v.phase0 += 48.0 / sampleRate_;
                if (v.phase0 >= 1.0) v.phase0 -= 1.0;
                mod = 0.65f + 0.35f * std::sin(static_cast<float>(kTwoPi * v.phase0));
                fc = (5200.0f + 5200.0f * velTone) * std::clamp(pitchRatio, 0.6f, 1.8f);
                res = 0.42f;
            } else if (character == 2) { // Shekere / Brush: broader mid-high resonant swish
                fc = (2600.0f + 3800.0f * velTone) * std::clamp(pitchRatio, 0.6f, 1.8f);
                res = 0.18f;
            }

            const float bp = svfBandpass(white, fc, res, sr, v.svfIc1, v.svfIc2);
            const float attackSec = 0.004f + 0.025f * (1.0f - velPunch);
            const float t = static_cast<float>(v.ageSec);
            const float atk = std::min(1.0f, t / attackSec);
            v.ampEnv *= std::exp(-4.2f / (std::min(decaySec, 0.50f) * sr));
            out = bp * atk * v.ampEnv * 1.15f * mod;
            if (width01 > 0.01f) {
                const float sideNoise = svfBandpass(nextWhite(v.rng), fc * 1.12f, res, sr, v.svf2Ic1, v.svf2Ic2);
                sideDiff = sideNoise * atk * v.ampEnv * 0.65f * width01;
            }
            break;
        }

        case DrumSynthModel::TomConga: {
            float baseFreq = 125.0f * pitchRatio;
            float sweepAmt = 0.65f + 1.4f * velPunch;
            float sweepTau = 0.028f;
            float overtoneRatio = 1.98f;
            if (character == 1) { // Hand Conga / Bongo: palm-slap + woody harmonic body
                baseFreq = 165.0f * pitchRatio;
                sweepAmt = 0.45f + 0.9f * velPunch;
                sweepTau = 0.018f;
                overtoneRatio = 1.58f;
            } else if (character == 2) { // Sub / Cinematic Tom: heavy low-end pitch drop
                baseFreq = 92.0f * pitchRatio;
                sweepAmt = 1.1f + 1.8f * velPunch;
                sweepTau = 0.042f;
                overtoneRatio = 2.0f;
            }

            v.pitchEnv *= std::exp(-dt / sweepTau);
            const float freq = baseFreq * (1.0f + sweepAmt * v.pitchEnv);

            v.phase0 += static_cast<double>(freq) / sampleRate_;
            if (v.phase0 >= 1.0) v.phase0 -= 1.0;
            v.phase1 += static_cast<double>(freq * overtoneRatio) / sampleRate_;
            if (v.phase1 >= 1.0) v.phase1 -= 1.0;

            const float body = std::sin(static_cast<float>(kTwoPi * v.phase0)) +
                               (0.18f + 0.25f * velTone) * std::sin(static_cast<float>(kTwoPi * v.phase1));
            const float slap = (v.ageSec < 0.005) ? (nextWhite(v.rng) * (character == 1 ? 0.55f : 0.35f) * velPunch) : 0.0f;

            v.ampEnv *= std::exp(-4.0f / (decaySec * sr));
            out = (body * 0.82f + slap) * v.ampEnv;
            if (width01 > 0.01f) {
                sideDiff = (std::sin(static_cast<float>(kTwoPi * v.phase1)) * 0.28f + slap * 0.5f) * v.ampEnv * width01;
            }
            break;
        }

        default:
            v.active = false;
            outL = outR = 0.0f;
            return;
    }

    if (v.ampEnv < 1.0e-4f && v.ageSec > 0.015) {
        v.active = false;
    }

    auto applyGrit = [&](float x) -> float {
        if (grit01 <= 0.001f) return x;
        switch (gritMode) {
            case 1: { // Hard Clip
                const float g = 1.0f + grit01 * 5.2f;
                return std::clamp(x * g, -0.92f, 0.92f) / (1.0f + 0.45f * grit01);
            }
            case 2: { // Lo-Fi Crunch
                const float g = 1.0f + grit01 * 2.8f;
                const float sat = fastTanh(x * g);
                const float steps = 24.0f - 16.0f * grit01;
                const float quant = std::round(sat * steps) / std::max(4.0f, steps);
                return (0.45f * sat + 0.55f * quant) / (1.0f + 0.30f * grit01);
            }
            case 0: // Warm Tube
            default: {
                const float g = 1.0f + grit01 * 3.5f;
                return fastTanh(x * g + 0.08f * grit01 * x * x) / (1.0f + 0.45f * grit01);
            }
        }
    };

    const float scale = v.velocity * v.chokeGain * gainLin * 0.85f;
    // Keep Kicks and Snares strictly mono-centered
    const bool allowStereo = (v.params.model != DrumSynthModel::Kick && v.params.model != DrumSynthModel::Snare);
    const float effSide = allowStereo ? sideDiff : 0.0f;

    outL = applyGrit(out + effSide) * scale;
    outR = applyGrit(out - effSide) * scale;
    if (!std::isfinite(outL)) outL = 0.0f;
    if (!std::isfinite(outR)) outR = 0.0f;
}

void DrumSynthCore::renderBlock(juce::AudioBuffer<float>& outBuffer,
                                int startSample,
                                int numSamples,
                                bool accumulate) noexcept {
    juce::ScopedNoDenormals noDenormals;
    if (numSamples <= 0 || outBuffer.getNumChannels() <= 0) return;

    const int nCh = outBuffer.getNumChannels();
    if (!accumulate) {
        for (int ch = 0; ch < nCh; ++ch) {
            outBuffer.clear(ch, startSample, numSamples);
        }
    }

    for (auto& v : voices_) {
        if (!v.active) continue;
        for (int i = 0; i < numSamples; ++i) {
            if (!v.active) break;
            float sL = 0.0f, sR = 0.0f;
            renderVoiceSample(v, sL, sR);
            const int idx = startSample + i;
            if (nCh == 1) {
                outBuffer.addSample(0, idx, 0.5f * (sL + sR));
            } else {
                outBuffer.addSample(0, idx, sL);
                outBuffer.addSample(1, idx, sR);
                for (int ch = 2; ch < nCh; ++ch) {
                    outBuffer.addSample(ch, idx, 0.5f * (sL + sR));
                }
            }
        }
    }
}

void DrumSynthCore::mutateParams(DrumSynthParams& params, uint32_t seed) noexcept {
    uint32_t rng = (seed != 0u) ? seed : 0x9E3779B9u;
    auto nextFloat = [&rng]() -> float {
        rng = rng * 1664525u + 1013904223u;
        return (static_cast<float>(static_cast<int32_t>(rng)) / 2147483648.0f);
    };

    params.tuneSemis = std::clamp(params.tuneSemis + nextFloat() * 3.5f, -24.0f, 24.0f);
    params.decayMs = std::clamp(params.decayMs * (1.0f + nextFloat() * 0.22f), 25.0f, 2400.0f);
    params.punch = std::clamp(params.punch + nextFloat() * 14.0f, 5.0f, 98.0f);
    params.tone = std::clamp(params.tone + nextFloat() * 14.0f, 5.0f, 98.0f);
    params.grit = std::clamp(params.grit + nextFloat() * 12.0f, 0.0f, 95.0f);
}

} // namespace angeldaw
