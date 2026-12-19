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
        v.fastPitchEnv = 0.0f;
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
    v.fastPitchEnv = 1.0f;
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
            // 2-stage pitch envelope: ultra-fast transient snap + weighty sub-body sweep
            float baseFreq = 46.0f * pitchRatio;
            float fastSweepDepth = 4.5f + 8.0f * velPunch;
            float fastSweepTau = 0.0022f + 0.0018f * (1.0f - velPunch);
            float sweepDepth = 1.4f + 3.2f * velPunch;
            float sweepTau = 0.016f + 0.026f * (1.0f - 0.5f * velPunch);
            float clickDur = 0.0055f;
            float clickAmt = 0.22f + 0.52f * velTone;
            float chestAmt = 0.24f;
            float bodyHarm = 0.14f + 0.16f * velTone;

            if (character == 1) { // Hard Trap / 909: aggressive snap + 135 Hz chest knock + crisp beater
                baseFreq = 50.0f * pitchRatio;
                fastSweepDepth = 6.5f + 10.0f * velPunch;
                fastSweepTau = 0.0028f;
                sweepDepth = 1.8f + 3.8f * velPunch;
                sweepTau = 0.018f + 0.018f * (1.0f - 0.5f * velPunch);
                clickDur = 0.0075f;
                clickAmt = 0.38f + 0.65f * velTone;
                chestAmt = 0.42f;
                bodyHarm = 0.20f + 0.18f * velTone;
            } else if (character == 2) { // Boom Bap / Acoustic MPC: papery beater + woody 160 Hz shell + warm rolloff
                baseFreq = 56.0f * pitchRatio;
                fastSweepDepth = 2.8f + 4.5f * velPunch;
                fastSweepTau = 0.0032f;
                sweepDepth = 0.95f + 2.2f * velPunch;
                sweepTau = 0.011f + 0.014f * (1.0f - 0.5f * velPunch);
                clickDur = 0.0085f;
                clickAmt = 0.34f + 0.48f * velTone;
                chestAmt = 0.34f;
                bodyHarm = 0.18f;
            }

            v.fastPitchEnv *= std::exp(-dt / fastSweepTau);
            v.pitchEnv *= std::exp(-dt / sweepTau);

            const float freq = baseFreq * (1.0f + sweepDepth * v.pitchEnv + fastSweepDepth * v.fastPitchEnv);
            v.phase0 += static_cast<double>(freq) / sampleRate_;
            if (v.phase0 >= 1.0) v.phase0 -= 1.0;

            const float p0 = static_cast<float>(kTwoPi * v.phase0);
            // Rich harmonic sub-body (2nd/3rd harmonics so kick punches on all speakers)
            const float bodyRaw = std::sin(p0) + bodyHarm * std::sin(2.0f * p0) + (bodyHarm * 0.35f) * std::sin(3.0f * p0);
            const float body = fastTanh(bodyRaw * (1.15f + 0.35f * velPunch));

            float chest = 0.0f;
            if (chestAmt > 0.001f) {
                const float chestHz = (character == 2 ? 158.0f : 132.0f) * pitchRatio;
                v.phase1 += static_cast<double>(chestHz) / sampleRate_;
                if (v.phase1 >= 1.0) v.phase1 -= 1.0;
                const float chestEnv = std::exp(-static_cast<float>(v.ageSec) / (character == 2 ? 0.022f : 0.030f));
                chest = std::sin(static_cast<float>(kTwoPi * v.phase1)) * chestEnv * chestAmt;
            }

            const float clickEnv = (v.ageSec < clickDur) ? std::exp(-static_cast<float>(v.ageSec) / (clickDur * 0.38f)) : 0.0f;
            const float rawNoise = nextWhite(v.rng);
            const float clickFc = (character == 2) ? (1600.0f + 1800.0f * velTone) : (2600.0f + 3600.0f * velTone);
            const float clickSig = svfBandpass(rawNoise, clickFc, character == 2 ? 0.42f : 0.28f, sr, v.svfIc1, v.svfIc2);
            const float click = clickSig * clickEnv * clickAmt * 1.45f;

            const float ampCoeff = std::exp(-3.6f / (decaySec * sr));
            v.ampEnv *= ampCoeff;

            out = (body + chest + click) * v.ampEnv;
            if (character == 2) {
                // Warm MPC/tape high-end smoothing (~7.5 kHz)
                const float lpA = 1.0f - std::exp(-static_cast<float>(kTwoPi) * (5500.0f + 4500.0f * velTone) / sr);
                v.lpState += lpA * (out - v.lpState);
                out = v.lpState;
            }
            break;
        }

        case DrumSynthModel::Snare: {
            float bodyFreq = (character == 2 ? 182.0f : (character == 1 ? 208.0f : 192.0f)) * pitchRatio;
            const float pCoeff = std::exp(-dt / (character == 1 ? 0.009f : 0.016f));
            v.pitchEnv *= pCoeff;
            v.fastPitchEnv *= std::exp(-dt / 0.0025f);
            const float freq = bodyFreq * (1.0f + 0.65f * velPunch * v.pitchEnv + 1.8f * velPunch * v.fastPitchEnv);

            v.phase0 += static_cast<double>(freq) / sampleRate_;
            if (v.phase0 >= 1.0) v.phase0 -= 1.0;
            v.phase1 += static_cast<double>(freq * (character == 2 ? 1.86f : 1.58f)) / sampleRate_;
            if (v.phase1 >= 1.0) v.phase1 -= 1.0;

            const float shellDecay = std::max(0.024f, decaySec * (character == 2 ? 0.52f : 0.34f));
            const float shellEnv = std::exp(-static_cast<float>(v.ageSec) / shellDecay);
            const float shellRaw = 0.68f * std::sin(static_cast<float>(kTwoPi * v.phase0)) +
                                   0.32f * std::sin(static_cast<float>(kTwoPi * v.phase1));
            const float shell = fastTanh(shellRaw * (1.2f + 0.5f * velPunch)) * shellEnv;

            const float wireCoeff = std::exp(-4.0f / (decaySec * sr));
            v.noiseEnv *= wireCoeff;
            v.ampEnv = std::max(shellEnv, v.noiseEnv);

            const float white = nextWhite(v.rng);
            // Dual-layer snare wires: mid-body rattle + high-air crisp sizzle
            float midWireFc = 1800.0f + 2200.0f * velTone;
            float hiWireFc  = 5200.0f + 5200.0f * velTone;
            float midGain   = 0.58f + 0.45f * velTone;
            float hiGain    = 0.38f + 0.68f * velTone;
            float shellGain = 1.05f - 0.35f * velTone;

            if (character == 1) { // Hybrid Trap: razor-sharp crack + glassy 9 kHz sizzle
                midWireFc = 2400.0f + 2400.0f * velTone;
                hiWireFc  = 6800.0f + 5500.0f * velTone;
                midGain   = 0.72f + 0.55f * velTone;
                hiGain    = 0.55f + 0.85f * velTone;
                shellGain = 0.95f - 0.25f * velTone;
            } else if (character == 2) { // Boom Bap / Acoustic: fat wooden shell + dusty mid rattle + vintage room
                midWireFc = 1400.0f + 2000.0f * velTone;
                hiWireFc  = 4200.0f + 3200.0f * velTone;
                midGain   = 0.68f + 0.42f * velTone;
                hiGain    = 0.22f + 0.35f * velTone;
                shellGain = 1.28f - 0.22f * velTone;
            }

            const float midWires = svfBandpass(white, midWireFc, 0.34f, sr, v.svfIc1, v.svfIc2) * v.noiseEnv;
            const float hiWires  = svfBandpass(white, hiWireFc,  0.22f, sr, v.svf2Ic1, v.svf2Ic2) * v.noiseEnv;
            const float stickSnap = (v.ageSec < 0.004)
                ? (white * std::exp(-static_cast<float>(v.ageSec) / 0.0014f) * (character == 1 ? 0.95f : 0.65f) * velPunch)
                : 0.0f;

            out = fastTanh((shell * shellGain + midWires * midGain + hiWires * hiGain + stickSnap) * 1.15f);
            break;
        }

        case DrumSynthModel::Clap: {
            const float white = nextWhite(v.rng);
            const float bpMid = svfBandpass(white, (980.0f + 1300.0f * velTone) * std::clamp(pitchRatio, 0.5f, 2.2f),
                                            0.42f, sr, v.svfIc1, v.svfIc2);
            const float bpHi  = svfBandpass(white, (2600.0f + 3200.0f * velTone) * std::clamp(pitchRatio, 0.5f, 2.2f),
                                            0.28f, sr, v.svf2Ic1, v.svf2Ic2);
            const float clapNoise = bpMid * 0.72f + bpHi * (0.48f + 0.45f * velTone);

            // Organic uneven multi-hand flam timings (real hands are never robotically spaced)
            static constexpr float kFlamTimes[6] = { 0.0f, 0.0068f, 0.0152f, 0.0248f, 0.0365f, 0.0490f };
            int numBursts = 4;
            float timeScale = 0.85f + 0.45f * (1.0f - velPunch);
            float tailScale = 0.55f;
            if (character == 1) { // Tight Trap Snap / Drill
                numBursts = 3;
                timeScale = 0.52f + 0.25f * (1.0f - velPunch);
                tailScale = 0.34f;
            } else if (character == 2) { // Crowd / Boom Bap Wide
                numBursts = 6;
                timeScale = 1.10f + 0.55f * (1.0f - velPunch);
                tailScale = 0.75f;
            }

            const float t = static_cast<float>(v.ageSec);
            float burst = 0.0f;
            float panBurst = 0.0f;
            for (int b = 0; b < numBursts; ++b) {
                const float bt = t - kFlamTimes[b] * timeScale;
                if (bt >= 0.0f && bt < 0.016f) {
                    const float envB = std::exp(-bt / 0.0032f);
                    burst += envB;
                    panBurst += ((b % 2 == 0) ? 1.0f : -1.0f) * envB;
                }
            }
            const float tailStart = kFlamTimes[numBursts - 1] * timeScale + 0.004f;
            float tail = 0.0f;
            if (t >= tailStart) {
                tail = std::exp(-(t - tailStart) / std::max(0.022f, decaySec * tailScale));
            }
            v.ampEnv = (t < tailStart) ? 1.0f : tail;
            out = fastTanh(clapNoise * (burst * 0.78f + tail * (character == 1 ? 0.58f : 0.88f)) * 1.15f);
            if (width01 > 0.01f) {
                sideDiff = (clapNoise * panBurst * 0.55f + (bpHi - bpMid) * tail * 0.55f) * width01;
            }
            break;
        }

        case DrumSynthModel::ClosedHat:
        case DrumSynthModel::OpenHat: {
            // Inharmonic cross-FM bronze cymbal partials (eliminates robotic square-wave beep)
            static constexpr float kHatRatios[6] = { 1.0f, 1.342f, 1.618f, 2.094f, 2.571f, 3.117f };
            const float baseHatHz = 365.0f * pitchRatio;
            float metallic = 0.0f;
            float prevOsc = 0.0f;
            for (int k = 0; k < 6; ++k) {
                const float f = std::clamp(baseHatHz * kHatRatios[k], 80.0f, sr * 0.44f);
                v.hatPhases[static_cast<size_t>(k)] += static_cast<double>(f) / sampleRate_;
                if (v.hatPhases[static_cast<size_t>(k)] >= 1.0) v.hatPhases[static_cast<size_t>(k)] -= 1.0;
                const float ph = static_cast<float>(kTwoPi * v.hatPhases[static_cast<size_t>(k)]);
                const float osc = std::sin(ph + prevOsc * 1.35f);
                prevOsc = osc;
                metallic += osc * 0.18f;
            }
            const float white = nextWhite(v.rng);
            const float stickTick = (v.ageSec < 0.0022)
                ? (white * std::exp(-static_cast<float>(v.ageSec) / 0.0008f) * 0.55f * velPunch)
                : 0.0f;

            float raw = metallic * (0.58f + 0.22f * velPunch) + white * 0.42f + stickTick;
            if (character == 1) { // Modern Trap / Drill: glassy air-weighted sizzle + crisp tick
                raw = metallic * (0.36f + 0.18f * velPunch) + white * 0.68f + stickTick * 1.3f;
            } else if (character == 2) { // Boom Bap / Acoustic MPC: warm bronze + gentle 12-bit grit
                raw = metallic * 0.55f + white * 0.45f + stickTick * 0.7f;
                if (++v.crushCounter >= 2) {
                    v.crushCounter = 0;
                    v.crushHold = std::round(raw * 24.0f) / 24.0f;
                }
                raw = 0.55f * raw + 0.45f * v.crushHold;
            }

            // High-pass sheen
            const float hp = 0.92f * (v.hpOut + raw - v.hpPrev);
            v.hpPrev = raw;
            v.hpOut = hp;

            const float bpFc = (character == 1 ? 7800.0f : (character == 2 ? 4600.0f : 5600.0f)) + 5800.0f * velTone;
            const float bp = svfBandpass(hp, bpFc, 0.24f, sr, v.svfIc1, v.svfIc2);
            const float effDecay = (v.params.model == DrumSynthModel::ClosedHat)
                ? std::min(decaySec, 0.28f)
                : std::max(decaySec, 0.16f);
            v.ampEnv *= std::exp(-4.5f / (effDecay * sr));
            out = (hp * (character == 1 ? 0.62f : 0.44f) + bp * 0.88f) * v.ampEnv;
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

        case DrumSynthModel::CrashCymbal: {
            static constexpr float kCrashRatios[6] = { 1.0f, 1.44f, 1.71f, 2.34f, 2.91f, 3.63f };
            float metal = 0.0f;
            const float baseF = (290.0f + 160.0f * velTone) * pitchRatio;
            for (int k = 0; k < 6; ++k) {
                v.hatPhases[static_cast<size_t>(k)] += static_cast<double>(baseF * kCrashRatios[k]) / sampleRate_;
                if (v.hatPhases[static_cast<size_t>(k)] >= 1.0) v.hatPhases[static_cast<size_t>(k)] -= 1.0;
                metal += (v.hatPhases[static_cast<size_t>(k)] < 0.5) ? 0.16f : -0.16f;
            }
            const float hiss = nextWhite(v.rng) * (0.45f + 0.35f * velTone);
            const float bp = svfBandpass(metal + hiss, 4800.0f + 4500.0f * velTone, 0.20f, sr, v.svfIc1, v.svfIc2);
            const float shimmer = svfBandpass(metal * 0.6f + hiss * 0.8f, 9200.0f, 0.18f, sr, v.svf2Ic1, v.svf2Ic2);
            const float longDecay = std::max(0.35f, decaySec * 1.4f);
            v.ampEnv *= std::exp(-3.8f / (longDecay * sr));
            out = (bp * 0.72f + shimmer * (0.45f + 0.35f * velPunch)) * v.ampEnv;
            if (width01 > 0.01f) sideDiff = shimmer * 0.65f * v.ampEnv * width01;
            break;
        }

        case DrumSynthModel::RideCymbal: {
            static constexpr float kRideRatios[6] = { 1.0f, 1.38f, 1.93f, 2.71f, 3.19f, 4.12f };
            float ping = 0.0f;
            const float baseF = (440.0f + 220.0f * velTone) * pitchRatio;
            for (int k = 0; k < 6; ++k) {
                v.hatPhases[static_cast<size_t>(k)] += static_cast<double>(baseF * kRideRatios[k]) / sampleRate_;
                if (v.hatPhases[static_cast<size_t>(k)] >= 1.0) v.hatPhases[static_cast<size_t>(k)] -= 1.0;
                ping += (v.hatPhases[static_cast<size_t>(k)] < 0.5) ? 0.16f : -0.16f;
            }
            const float bellEnv = std::exp(-static_cast<float>(v.ageSec) / (0.045f + 0.06f * velPunch));
            const float bell = std::sin(static_cast<float>(kTwoPi * v.phase0)) * bellEnv;
            v.phase0 += static_cast<double>(baseF * 2.1f) / sampleRate_;
            if (v.phase0 >= 1.0) v.phase0 -= 1.0;
            const float body = svfBandpass(ping + nextWhite(v.rng) * 0.25f, 5200.0f + 3600.0f * velTone, 0.35f, sr, v.svfIc1, v.svfIc2);
            v.ampEnv *= std::exp(-3.6f / (std::max(0.25f, decaySec * 1.1f) * sr));
            out = (body * 0.65f + bell * (0.35f + 0.45f * velPunch)) * v.ampEnv;
            if (width01 > 0.01f) sideDiff = bell * 0.45f * v.ampEnv * width01;
            break;
        }

        case DrumSynthModel::Cowbell: {
            // Classic 808 dual-square detuned metallic cowbell (540 Hz & 800 Hz ratio)
            const float f0 = 540.0f * pitchRatio;
            const float f1 = 800.0f * pitchRatio;
            v.phase0 += static_cast<double>(f0) / sampleRate_;
            if (v.phase0 >= 1.0) v.phase0 -= 1.0;
            v.phase1 += static_cast<double>(f1) / sampleRate_;
            if (v.phase1 >= 1.0) v.phase1 -= 1.0;
            const float sq = ((v.phase0 < 0.5) ? 0.5f : -0.5f) + ((v.phase1 < 0.5) ? 0.5f : -0.5f);
            const float bp = svfBandpass(sq, 680.0f + 900.0f * velTone, 0.55f + 0.25f * velPunch, sr, v.svfIc1, v.svfIc2);
            v.ampEnv *= std::exp(-4.5f / (std::min(decaySec, 0.65f) * sr));
            out = bp * v.ampEnv * 1.1f;
            if (width01 > 0.01f) sideDiff = sq * 0.15f * v.ampEnv * width01;
            break;
        }

        case DrumSynthModel::WoodblockClave: {
            const float f0 = (character == 1 ? 2480.0f : 1920.0f) * pitchRatio;
            const float f1 = f0 * 1.49f;
            v.pitchEnv *= std::exp(-dt / 0.008f);
            v.phase0 += static_cast<double>(f0 * (1.0f + 0.18f * v.pitchEnv * velPunch)) / sampleRate_;
            if (v.phase0 >= 1.0) v.phase0 -= 1.0;
            v.phase1 += static_cast<double>(f1) / sampleRate_;
            if (v.phase1 >= 1.0) v.phase1 -= 1.0;
            const float tone = std::sin(static_cast<float>(kTwoPi * v.phase0)) * 0.72f
                             + std::sin(static_cast<float>(kTwoPi * v.phase1)) * 0.28f;
            const float click = (v.ageSec < 0.003) ? (nextWhite(v.rng) * 0.45f * velPunch) : 0.0f;
            v.ampEnv *= std::exp(-5.0f / (std::min(decaySec, 0.25f) * sr));
            out = (tone + click) * v.ampEnv;
            if (width01 > 0.01f) sideDiff = tone * 0.30f * v.ampEnv * width01;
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
