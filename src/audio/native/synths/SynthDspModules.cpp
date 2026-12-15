#include "SynthDspModules.h"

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
} // namespace

// =============================================================================
// SynthAdsr
// =============================================================================
void SynthAdsr::prepare(double sampleRate) noexcept {
    sampleRate_ = std::max(8000.0, sampleRate);
    setParameters(0.005f, 0.25f, 0.7f, 0.3f);
}

void SynthAdsr::setParameters(float attackSec, float decaySec, float sustainLevel, float releaseSec) noexcept {
    const float sr = static_cast<float>(sampleRate_);
    const float atkSamples = std::max(1.0f, attackSec * sr);
    attackRate_ = 1.0f / atkSamples;

    const float decSamples = std::max(8.0f, decaySec * sr);
    decayCoeff_ = std::exp(-4.5f / decSamples);

    sustain_ = std::clamp(sustainLevel, 0.0f, 1.0f);

    const float relSamples = std::max(8.0f, releaseSec * sr);
    releaseCoeff_ = std::exp(-5.0f / relSamples);
}

void SynthAdsr::noteOn() noexcept {
    stage_ = Stage::Attack;
}

void SynthAdsr::noteOff() noexcept {
    if (stage_ != Stage::Idle) {
        stage_ = Stage::Release;
    }
}

void SynthAdsr::reset() noexcept {
    stage_ = Stage::Idle;
    level_ = 0.0f;
}

float SynthAdsr::process() noexcept {
    switch (stage_) {
        case Stage::Idle:
            level_ = 0.0f;
            break;

        case Stage::Attack:
            level_ += attackRate_;
            if (level_ >= 1.0f) {
                level_ = 1.0f;
                stage_ = Stage::Decay;
            }
            break;

        case Stage::Decay:
            level_ = sustain_ + (level_ - sustain_) * decayCoeff_;
            if (std::abs(level_ - sustain_) < 1.0e-4f) {
                level_ = sustain_;
                stage_ = Stage::Sustain;
            }
            break;

        case Stage::Sustain:
            level_ = sustain_;
            break;

        case Stage::Release:
            level_ *= releaseCoeff_;
            if (level_ < 1.0e-5f) {
                level_ = 0.0f;
                stage_ = Stage::Idle;
            }
            break;
    }
    return level_;
}

// =============================================================================
// SynthLfo
// =============================================================================
void SynthLfo::prepare(double sampleRate) noexcept {
    sampleRate_ = std::max(8000.0, sampleRate);
    phase_ = 0.0;
}

void SynthLfo::reset(float phase01) noexcept {
    phase_ = phase01 - std::floor(phase01);
}

float SynthLfo::process(Shape shape, float rateHz, bool tempoSync, double bpm) noexcept {
    double freq = static_cast<double>(std::clamp(rateHz, 0.02f, 40.0f));
    if (tempoSync) {
        // Map rateHz as beat division feel around BPM
        const double beatHz = std::max(20.0, bpm) / 60.0;
        freq = beatHz * std::clamp(static_cast<double>(rateHz) * 0.5, 0.125, 8.0);
    }

    const double inc = freq / sampleRate_;
    const double prevPhase = phase_;
    phase_ += inc;
    if (phase_ >= 1.0) {
        phase_ -= std::floor(phase_);
        if (shape == Shape::SampleHold) {
            rngState_ = rngState_ * 1664525u + 1013904223u;
            shValue_ = static_cast<float>(static_cast<int32_t>(rngState_)) / 2147483648.0f;
        }
    }
    (void)prevPhase;

    const float p = static_cast<float>(phase_);
    switch (shape) {
        case Shape::Sine:
            return std::sin(static_cast<float>(kTwoPi) * p);
        case Shape::Triangle:
            return 1.0f - 4.0f * std::abs(p - 0.5f);
        case Shape::Saw:
            return 2.0f * p - 1.0f;
        case Shape::SampleHold:
            return shValue_;
        default:
            return 0.0f;
    }
}

// =============================================================================
// SynthZdfFilter
// =============================================================================
void SynthZdfFilter::prepare(double sampleRate) noexcept {
    sampleRate_ = std::max(8000.0, sampleRate);
    reset();
}

void SynthZdfFilter::reset() noexcept {
    ic1eq1_ = ic2eq1_ = 0.0f;
    ic1eq2_ = ic2eq2_ = 0.0f;
}

float SynthZdfFilter::process(float input, Mode mode, float cutoffHz, float resonance01, float drive01) noexcept {
    const float sr = static_cast<float>(sampleRate_);
    const float fc = std::clamp(cutoffHz, 20.0f, sr * 0.44f);
    const float res = std::clamp(resonance01, 0.0f, 0.96f);

    float x = input;
    if (drive01 > 0.001f || mode == Mode::WarmLadder) {
        const float preGain = 1.0f + drive01 * 2.5f + (mode == Mode::WarmLadder ? 0.35f : 0.0f);
        x = fastTanh(x * preGain);
    }

    const float g = std::tan(static_cast<float>(kPi) * fc / sr);
    const float k = 2.0f - 1.95f * res;
    const float a1 = 1.0f / (1.0f + g * (g + k));
    const float a2 = g * a1;
    const float a3 = g * a2;

    const float v3_1 = x - ic2eq1_;
    const float v1_1 = a1 * ic1eq1_ + a2 * v3_1;
    const float v2_1 = ic2eq1_ + a2 * ic1eq1_ + a3 * v3_1;
    ic1eq1_ = 2.0f * v1_1 - ic1eq1_;
    ic2eq1_ = 2.0f * v2_1 - ic2eq1_;

    const float lp1 = v2_1;
    const float bp1 = v1_1;
    const float hp1 = x - k * v1_1 - v2_1;

    if (mode == Mode::LP12) return lp1;
    if (mode == Mode::HP12) return hp1;
    if (mode == Mode::BP12) return bp1;
    if (mode == Mode::Notch12) return hp1 + lp1;

    // 2nd stage for LP24 / WarmLadder / Acid303
    const float stageIn = (mode == Mode::WarmLadder)
        ? fastTanh(lp1 * 1.15f)
        : (mode == Mode::Acid303 ? fastTanh(lp1 * (1.25f + res * 1.4f)) : lp1);
    const float k2 = (mode == Mode::Acid303) ? (2.0f - 1.92f * res) : (2.0f - 1.6f * res);
    const float a1_2 = 1.0f / (1.0f + g * (g + k2));
    const float a2_2 = g * a1_2;
    const float a3_2 = g * a2_2;

    const float v3_2 = stageIn - ic2eq2_;
    const float v1_2 = a1_2 * ic1eq2_ + a2_2 * v3_2;
    const float v2_2 = ic2eq2_ + a2_2 * ic1eq2_ + a3_2 * v3_2;
    ic1eq2_ = 2.0f * v1_2 - ic1eq2_;
    ic2eq2_ = 2.0f * v2_2 - ic2eq2_;

    return (mode == Mode::Acid303) ? fastTanh(v2_2 * 1.15f) : v2_2;
}

// =============================================================================
// SynthCombFilter
// =============================================================================
void SynthCombFilter::prepare(double sampleRate) {
    sampleRate_ = std::max(8000.0, sampleRate);
    buf_.assign(static_cast<size_t>(kBufSize), 0.0f);
    reset();
}

void SynthCombFilter::reset() noexcept {
    std::fill(buf_.begin(), buf_.end(), 0.0f);
    writePos_ = 0;
    dampState_ = 0.0f;
}

float SynthCombFilter::process(float input, float cutoffHz, float resonance01, bool negativeFeedback) noexcept {
    if (buf_.size() < static_cast<size_t>(kBufSize)) return input;
    const float sr = static_cast<float>(sampleRate_);
    const float fc = std::clamp(cutoffHz, 20.0f, sr * 0.44f);
    const float delaySamples = std::clamp(sr / fc, 2.0f, static_cast<float>(kBufSize - 6));

    const int d0 = static_cast<int>(delaySamples);
    const float frac = delaySamples - static_cast<float>(d0);
    const int r0 = (writePos_ - d0) & kBufMask;
    const int r1 = (writePos_ - d0 - 1) & kBufMask;
    const float delayed = buf_[static_cast<size_t>(r0)] + frac * (buf_[static_cast<size_t>(r1)] - buf_[static_cast<size_t>(r0)]);

    // 1-pole damping LPF in feedback path
    dampState_ += 0.45f * (delayed - dampState_);
    const float fbGain = std::clamp(resonance01, 0.0f, 1.0f) * 0.88f * (negativeFeedback ? -1.0f : 1.0f);
    const float y = fastTanh(input + dampState_ * fbGain);

    buf_[static_cast<size_t>(writePos_)] = y;
    writePos_ = (writePos_ + 1) & kBufMask;
    return y;
}

// =============================================================================
// SynthSingleOsc
// =============================================================================
namespace {
inline float applyPhaseWarp(float p, OscWarpMode mode, float warp01) noexcept {
    p = p - std::floor(p);
    if (warp01 <= 0.001f || mode == OscWarpMode::None || mode == OscWarpMode::Wavefold || mode == OscWarpMode::HardSync) {
        return p;
    }
    if (mode == OscWarpMode::Pwm) {
        const float split = std::clamp(0.5f - 0.42f * warp01, 0.06f, 0.5f);
        if (p < split) {
            return 0.5f * (p / split);
        }
        return 0.5f + 0.5f * ((p - split) / (1.0f - split));
    }
    if (mode == OscWarpMode::AsymBend) {
        return std::pow(std::clamp(p, 0.0f, 1.0f), 1.0f + warp01 * 2.2f);
    }
    return p;
}

inline float applyPostWavefold(float s, OscWarpMode mode, float warp01) noexcept {
    if (mode == OscWarpMode::Wavefold && warp01 > 0.001f) {
        const float drive = 1.0f + warp01 * 4.5f;
        return std::sin(s * drive * 1.57079632679f) * (1.0f / (1.0f + 0.15f * warp01));
    }
    return s;
}
} // namespace

void SynthSingleOsc::prepare(double sampleRate) noexcept {
    sampleRate_ = std::max(8000.0, sampleRate);
    reset(0.0f);
}

void SynthSingleOsc::reset(float phase01) noexcept {
    phase_ = phase01 - std::floor(phase01);
    slavePhase_ = phase_;
}

float SynthSingleOsc::process(WavetableId wave,
                              float freqHz,
                              OscWarpMode warpMode,
                              float warpAmt01,
                              float extPhaseMod) noexcept {
    const float sr = static_cast<float>(sampleRate_);
    const float safeFreq = std::clamp(freqHz, 10.0f, sr * 0.45f);
    const double phaseInc = static_cast<double>(safeFreq) / sampleRate_;
    const float w = std::clamp(warpAmt01, 0.0f, 1.0f);

    phase_ += phaseInc;
    bool wrapped = false;
    if (phase_ >= 1.0) {
        phase_ -= std::floor(phase_);
        wrapped = true;
    }

    const auto& bank = SynthWavetableBank::instance();
    float out = 0.0f;
    if (warpMode == OscWarpMode::HardSync && w > 0.001f) {
        const float syncRatio = 1.0f + w * 4.0f;
        const float slaveFreq = std::clamp(safeFreq * syncRatio, 10.0f, sr * 0.45f);
        if (wrapped) {
            slavePhase_ = phase_ * static_cast<double>(syncRatio);
            slavePhase_ -= std::floor(slavePhase_);
        } else {
            slavePhase_ += static_cast<double>(slaveFreq) / sampleRate_;
            if (slavePhase_ >= 1.0) slavePhase_ -= std::floor(slavePhase_);
        }
        // Soft edge window near master wrap to tame aliasing
        const float edgeWin = std::clamp(static_cast<float>(phase_) * 18.0f, 0.0f, 1.0f)
                            * std::clamp((1.0f - static_cast<float>(phase_)) * 18.0f, 0.0f, 1.0f);
        out = bank.sample(wave, static_cast<float>(slavePhase_) + extPhaseMod, slaveFreq, sr) * (0.25f + 0.75f * edgeWin);
    } else {
        const float warpedP = applyPhaseWarp(static_cast<float>(phase_) + extPhaseMod, warpMode, w);
        out = bank.sample(wave, warpedP, safeFreq, sr);
        out = applyPostWavefold(out, warpMode, w);
    }
    return out;
}

// =============================================================================
// SynthTextureGenerator
// =============================================================================
void SynthTextureGenerator::prepare(double sampleRate, uint32_t seed) noexcept {
    sampleRate_ = std::max(8000.0, sampleRate);
    rng_ = (seed == 0u) ? 0x9E3779B9u : seed;
    reset();
}

void SynthTextureGenerator::reset() noexcept {
    b0_ = b1_ = b2_ = 0.0f;
    hpPrev_ = hpOut_ = 0.0f;
    lpState_ = 0.0f;
    shimmerPhase_ = 0.0f;
}

float SynthTextureGenerator::nextWhite() noexcept {
    rng_ ^= rng_ << 13;
    rng_ ^= rng_ >> 17;
    rng_ ^= rng_ << 5;
    return (static_cast<float>(rng_ & 0x00FFFFFFu) / 8388608.0f) - 1.0f;
}

float SynthTextureGenerator::process(Mode mode) noexcept {
    const float white = nextWhite();

    // Paul Kellet fast 3-pole pink filter
    b0_ = 0.99765f * b0_ + white * 0.0990460f;
    b1_ = 0.96300f * b1_ + white * 0.2965164f;
    b2_ = 0.57000f * b2_ + white * 1.0526913f;
    const float pink = (b0_ + b1_ + b2_ + white * 0.1848f) * 0.18f;

    // Simple 1-pole HP
    const float hp = 0.92f * (hpOut_ + white - hpPrev_);
    hpPrev_ = white;
    hpOut_ = hp;

    switch (mode) {
        case Mode::VinylWarmth: {
            // Warm pink bed + occasional soft vinyl crackle impulse
            float crackle = 0.0f;
            if ((rng_ & 0xFFFu) < 3u) {
                crackle = white * 0.45f;
            }
            lpState_ += 0.15f * ((pink * 0.45f + crackle) - lpState_);
            return lpState_;
        }

        case Mode::BreathyAir:
            lpState_ += 0.35f * (hp * 0.4f - lpState_);
            return lpState_;

        case Mode::PinkDust:
            return pink * 0.65f;

        case Mode::BellShimmer: {
            shimmerPhase_ += 3180.0f / static_cast<float>(sampleRate_);
            if (shimmerPhase_ >= 1.0f) shimmerPhase_ -= 1.0f;
            const float tone = std::sin(static_cast<float>(kTwoPi) * shimmerPhase_);
            return (hp * 0.25f + tone * 0.12f);
        }

        default:
            return pink * 0.4f;
    }
}

// =============================================================================
// SynthUnisonOsc
// =============================================================================
void SynthUnisonOsc::prepare(double sampleRate, uint32_t seedOffset) noexcept {
    sampleRate_ = std::max(8000.0, sampleRate);
    rng_ = 0xA5A51234u + seedOffset * 7919u;
    reset(0.0f);
}

void SynthUnisonOsc::reset(float basePhase) noexcept {
    for (int i = 0; i < kMaxUnisonVoices; ++i) {
        phases_[static_cast<size_t>(i)] = std::fmod(basePhase + static_cast<float>(i) * 0.19f, 1.0f);
        slavePhases_[static_cast<size_t>(i)] = phases_[static_cast<size_t>(i)];
        phasesB_[static_cast<size_t>(i)] = phases_[static_cast<size_t>(i)];
        modPhases_[static_cast<size_t>(i)] = phases_[static_cast<size_t>(i)];
        driftStates_[static_cast<size_t>(i)] = 0.0f;
    }
}

std::pair<float, float> SynthUnisonOsc::process(
    WavetableId waveA,
    WavetableId waveB,
    float morph01,
    float freqHz,
    int unisonVoices,
    float detune01,
    float spread01,
    float fmRatio,
    float fmDepth01,
    float drift01,
    float oscBPitchRatio,
    OscWarpMode warpMode,
    float warpAmt01,
    float extPhaseMod) noexcept {
    const int n = std::clamp(unisonVoices, 1, kMaxUnisonVoices);
    const auto& bank = SynthWavetableBank::instance();
    const float sr = static_cast<float>(sampleRate_);
    const bool hasOscBOffset = std::abs(oscBPitchRatio - 1.0f) > 1.0e-4f;
    const float m = std::clamp(morph01, 0.0f, 1.0f);
    const float wAmt = std::clamp(warpAmt01, 0.0f, 1.0f);

    static constexpr float kDetuneOffsets[5][5] = {
        { 0.0f,  0.0f,  0.0f,  0.0f, 0.0f },
        { -0.5f, 0.5f,  0.0f,  0.0f, 0.0f },
        { -1.0f, 0.0f,  1.0f,  0.0f, 0.0f },
        { -1.0f, -0.33f, 0.33f, 1.0f, 0.0f },
        { -1.0f, -0.5f, 0.0f,  0.5f, 1.0f }
    };

    float sumL = 0.0f;
    float sumR = 0.0f;
    const float maxDetuneRatio = 0.032f * std::clamp(detune01, 0.0f, 1.0f); // up to ~55 cents
    const float spread = std::clamp(spread01, 0.0f, 1.0f);

    for (int v = 0; v < n; ++v) {
        const float offsetNorm = kDetuneOffsets[n - 1][v];

        float driftRatio = 0.0f;
        if (drift01 > 0.001f) {
            rng_ = rng_ * 1664525u + 1013904223u;
            const float noise = (static_cast<float>(static_cast<int32_t>(rng_)) / 2147483648.0f);
            driftStates_[static_cast<size_t>(v)] = 0.9992f * driftStates_[static_cast<size_t>(v)] + 0.0008f * noise;
            driftRatio = driftStates_[static_cast<size_t>(v)] * drift01 * 0.008f;
        }

        const float voiceFreq = std::clamp(freqHz * (1.0f + offsetNorm * maxDetuneRatio + driftRatio), 10.0f, sr * 0.45f);
        const double phaseInc = static_cast<double>(voiceFreq) / sampleRate_;

        double& ph = phases_[static_cast<size_t>(v)];
        double& sph = slavePhases_[static_cast<size_t>(v)];
        double& phB = phasesB_[static_cast<size_t>(v)];
        double& mph = modPhases_[static_cast<size_t>(v)];

        ph += phaseInc;
        bool wrapped = false;
        if (ph >= 1.0) {
            ph -= std::floor(ph);
            wrapped = true;
        }

        float fmOffset = extPhaseMod;
        if (fmDepth01 > 0.001f) {
            const float modFreq = std::clamp(voiceFreq * fmRatio, 10.0f, sr * 0.45f);
            mph += static_cast<double>(modFreq) / sampleRate_;
            if (mph >= 1.0) mph -= std::floor(mph);
            const float modSig = bank.sample(WavetableId::PureSine, static_cast<float>(mph), modFreq, sr);
            fmOffset += modSig * fmDepth01 * 0.38f;
        }

        float sampleVal = 0.0f;
        if (warpMode == OscWarpMode::HardSync && wAmt > 0.001f) {
            const float syncRatio = 1.0f + wAmt * 4.0f;
            const float slaveFreq = std::clamp(voiceFreq * syncRatio, 10.0f, sr * 0.45f);
            if (wrapped) {
                sph = ph * static_cast<double>(syncRatio);
                sph -= std::floor(sph);
            } else {
                sph += static_cast<double>(slaveFreq) / sampleRate_;
                if (sph >= 1.0) sph -= std::floor(sph);
            }
            const float edgeWin = std::clamp(static_cast<float>(ph) * 18.0f, 0.0f, 1.0f)
                                * std::clamp((1.0f - static_cast<float>(ph)) * 18.0f, 0.0f, 1.0f);
            sampleVal = bank.sample(waveA, static_cast<float>(sph) + fmOffset, slaveFreq, sr) * (0.25f + 0.75f * edgeWin);
        } else if (hasOscBOffset && m > 0.001f) {
            const float freqB = std::clamp(voiceFreq * oscBPitchRatio, 10.0f, sr * 0.45f);
            phB += static_cast<double>(freqB) / sampleRate_;
            if (phB >= 1.0) phB -= std::floor(phB);
            const float pA = applyPhaseWarp(static_cast<float>(ph) + fmOffset, warpMode, wAmt);
            const float a = applyPostWavefold(bank.sample(waveA, pA, voiceFreq, sr), warpMode, wAmt);
            const float b = bank.sample(waveB, static_cast<float>(phB) + fmOffset, freqB, sr);
            sampleVal = a + m * (b - a);
        } else {
            const float pA = applyPhaseWarp(static_cast<float>(ph) + fmOffset, warpMode, wAmt);
            sampleVal = applyPostWavefold(
                bank.sampleMorphed(waveA, waveB, m, pA, voiceFreq, sr), warpMode, wAmt);
        }

        const float pan = std::clamp(0.5f + 0.5f * offsetNorm * spread, 0.0f, 1.0f);
        const float gainL = std::cos(pan * static_cast<float>(kPi) * 0.5f);
        const float gainR = std::sin(pan * static_cast<float>(kPi) * 0.5f);

        sumL += sampleVal * gainL;
        sumR += sampleVal * gainR;
    }

    const float norm = 1.0f / std::sqrt(static_cast<float>(n));
    return { sumL * norm, sumR * norm };
}

// =============================================================================
// SynthMasterFx
// =============================================================================
void SynthMasterFx::prepare(double sampleRate, int /*maxBlockSize*/) {
    sampleRate_ = std::max(8000.0, sampleRate);

    const int chorusSize = static_cast<int>(sampleRate_ * 0.04) + 16;
    chorusBufL_.assign(static_cast<size_t>(chorusSize), 0.0f);
    chorusBufR_.assign(static_cast<size_t>(chorusSize), 0.0f);

    const int delaySize = static_cast<int>(sampleRate_ * 2.1) + 16;
    delayBufL_.assign(static_cast<size_t>(delaySize), 0.0f);
    delayBufR_.assign(static_cast<size_t>(delaySize), 0.0f);

    static constexpr double kFdnMs[kNumFdnLines] = { 29.7, 37.1, 41.1, 43.7 };
    for (int i = 0; i < kNumFdnLines; ++i) {
        fdnLengths_[static_cast<size_t>(i)] = std::max(64, static_cast<int>(sampleRate_ * kFdnMs[i] * 0.001));
        fdnBufs_[static_cast<size_t>(i)].assign(static_cast<size_t>(fdnLengths_[static_cast<size_t>(i)]), 0.0f);
    }

    reset();
}

void SynthMasterFx::reset() noexcept {
    std::fill(chorusBufL_.begin(), chorusBufL_.end(), 0.0f);
    std::fill(chorusBufR_.begin(), chorusBufR_.end(), 0.0f);
    chorusWrite_ = 0;
    chorusLfoPhase_ = 0.0;

    std::fill(delayBufL_.begin(), delayBufL_.end(), 0.0f);
    std::fill(delayBufR_.begin(), delayBufR_.end(), 0.0f);
    delayWrite_ = 0;
    delayLpL_ = delayLpR_ = 0.0f;

    for (int i = 0; i < kNumFdnLines; ++i) {
        std::fill(fdnBufs_[static_cast<size_t>(i)].begin(), fdnBufs_[static_cast<size_t>(i)].end(), 0.0f);
        fdnWrite_[static_cast<size_t>(i)] = 0;
        fdnLp_[static_cast<size_t>(i)] = 0.0f;
    }
    reverbPreLp_ = 0.0f;
    reverbHpPrevL_ = reverbHpOutL_ = 0.0f;
    reverbHpPrevR_ = reverbHpOutR_ = 0.0f;

    phaserApL_.fill(0.0f);
    phaserApR_.fill(0.0f);
    phaserFbL_ = phaserFbR_ = 0.0f;
    phaserLfoPhase_ = 0.0;

    lofiHoldL_ = lofiHoldR_ = 0.0f;
    lofiCounter_ = 0.0f;
    lofiLpL_ = lofiLpR_ = 0.0f;
}

void SynthMasterFx::processBlock(juce::AudioBuffer<float>& buffer,
                                 float chorusMix,
                                 float delayMix,
                                 float reverbMix,
                                 float warmthDrive,
                                 double bpm,
                                 float phaserMix,
                                 float lofiMix) noexcept {
    const int numSamples = buffer.getNumSamples();
    if (numSamples <= 0 || buffer.getNumChannels() < 2) return;

    float* chL = buffer.getWritePointer(0);
    float* chR = buffer.getWritePointer(1);

    const int chorusSize = static_cast<int>(chorusBufL_.size());
    const int delaySize = static_cast<int>(delayBufL_.size());

    // Dotted 8th delay in samples
    const double safeBpm = std::clamp(bpm, 40.0, 240.0);
    const double dotted8thSec = (60.0 / safeBpm) * 0.75;
    const int delaySamplesL = std::clamp(static_cast<int>(dotted8thSec * sampleRate_), 64, std::max(64, delaySize - 2));
    const int delaySamplesR = std::clamp(static_cast<int>(dotted8thSec * 0.6667 * sampleRate_), 64, std::max(64, delaySize - 2));

    const float cMix = std::clamp(chorusMix, 0.0f, 1.0f);
    const float dMix = std::clamp(delayMix, 0.0f, 1.0f);
    const float rMix = std::clamp(reverbMix, 0.0f, 1.0f);
    const float drive = std::clamp(warmthDrive, 0.0f, 1.0f);
    const float pMix = std::clamp(phaserMix, 0.0f, 1.0f);
    const float lMix = std::clamp(lofiMix, 0.0f, 1.0f);

    const double chorusInc = 0.45 / sampleRate_;
    const double phaserInc = 0.35 / sampleRate_;
    const float lofiLpAlpha = 1.0f - std::exp(-static_cast<float>(kTwoPi * 9000.0 / sampleRate_));
    const float lofiRateRatio = (lMix > 0.001f)
        ? std::max(1.0f, static_cast<float>(sampleRate_) / std::max(3500.0f, static_cast<float>(sampleRate_) * (1.0f - 0.90f * lMix)))
        : 1.0f;
    const float lofiLevels = std::pow(2.0f, 16.0f - 11.0f * lMix); // 16-bit down to 5-bit

    const float revHpCoeff = std::exp(-static_cast<float>(kTwoPi * 180.0 / sampleRate_));
    const bool allDry = (cMix <= 0.001f && dMix <= 0.001f && rMix <= 0.001f && drive <= 0.001f && pMix <= 0.001f && lMix <= 0.001f);

    for (int i = 0; i < numSamples; ++i) {
        float l = chL[i];
        float r = chR[i];

        // 0. Lo-Fi Bitcrush / Downsample
        if (lMix > 0.001f) {
            lofiCounter_ += 1.0f;
            if (lofiCounter_ >= lofiRateRatio) {
                lofiCounter_ -= lofiRateRatio;
                lofiHoldL_ = std::round(std::clamp(l, -1.5f, 1.5f) * lofiLevels) / lofiLevels;
                lofiHoldR_ = std::round(std::clamp(r, -1.5f, 1.5f) * lofiLevels) / lofiLevels;
            }
            lofiLpL_ += lofiLpAlpha * (lofiHoldL_ - lofiLpL_);
            lofiLpR_ += lofiLpAlpha * (lofiHoldR_ - lofiLpR_);
            l = l + lMix * (lofiLpL_ - l);
            r = r + lMix * (lofiLpR_ - r);
        }

        // 0b. 4-Stage Stereo Phaser
        if (pMix > 0.001f) {
            phaserLfoPhase_ += phaserInc;
            if (phaserLfoPhase_ >= 1.0) phaserLfoPhase_ -= 1.0;
            const float sL = 0.5f + 0.5f * std::sin(static_cast<float>(kTwoPi * phaserLfoPhase_));
            const float sR = 0.5f + 0.5f * std::cos(static_cast<float>(kTwoPi * phaserLfoPhase_));
            const float fcL = 220.0f * std::pow(16.0f, sL); // 220 Hz .. 3520 Hz
            const float fcR = 220.0f * std::pow(16.0f, sR);
            const float tL = std::tan(static_cast<float>(kPi) * std::min(fcL, static_cast<float>(sampleRate_ * 0.42)) / static_cast<float>(sampleRate_));
            const float tR = std::tan(static_cast<float>(kPi) * std::min(fcR, static_cast<float>(sampleRate_ * 0.42)) / static_cast<float>(sampleRate_));
            const float aL = (1.0f - tL) / (1.0f + tL);
            const float aR = (1.0f - tR) / (1.0f + tR);

            float xL = l + phaserFbL_ * 0.45f;
            float xR = r + phaserFbR_ * 0.45f;
            for (int st = 0; st < 4; ++st) {
                const float yL = -aL * xL + phaserApL_[static_cast<size_t>(st)];
                phaserApL_[static_cast<size_t>(st)] = xL + aL * yL;
                xL = yL;

                const float yR = -aR * xR + phaserApR_[static_cast<size_t>(st)];
                phaserApR_[static_cast<size_t>(st)] = xR + aR * yR;
                xR = yR;
            }
            phaserFbL_ = fastTanh(xL);
            phaserFbR_ = fastTanh(xR);
            l = l * (1.0f - 0.5f * pMix) + xL * (0.5f * pMix);
            r = r * (1.0f - 0.5f * pMix) + xR * (0.5f * pMix);
        }

        // 1. Warm Tape Saturation
        if (drive > 0.001f) {
            const float g = 1.0f + drive * 2.2f;
            l = fastTanh(l * g + 0.04f * drive * l * l) / (1.0f + drive * 0.45f);
            r = fastTanh(r * g + 0.04f * drive * r * r) / (1.0f + drive * 0.45f);
        }

        // 2. Stereo Chorus
        if (chorusSize > 4 && cMix > 0.001f) {
            chorusBufL_[static_cast<size_t>(chorusWrite_)] = l;
            chorusBufR_[static_cast<size_t>(chorusWrite_)] = r;

            chorusLfoPhase_ += chorusInc;
            if (chorusLfoPhase_ >= 1.0) chorusLfoPhase_ -= 1.0;
            const float lfoL = 0.5f + 0.5f * std::sin(static_cast<float>(kTwoPi * chorusLfoPhase_));
            const float lfoR = 0.5f + 0.5f * std::cos(static_cast<float>(kTwoPi * chorusLfoPhase_));

            const float dL = (0.005f + 0.008f * lfoL) * static_cast<float>(sampleRate_);
            const float dR = (0.006f + 0.008f * lfoR) * static_cast<float>(sampleRate_);

            auto readInterp = [&](const std::vector<float>& buf, float delaySamples) -> float {
                float rPos = static_cast<float>(chorusWrite_) - delaySamples;
                if (rPos < 0.0f) rPos += static_cast<float>(chorusSize);
                const int i0 = static_cast<int>(rPos) % chorusSize;
                const int i1 = (i0 + 1) % chorusSize;
                const float frac = rPos - std::floor(rPos);
                return buf[static_cast<size_t>(i0)] + frac * (buf[static_cast<size_t>(i1)] - buf[static_cast<size_t>(i0)]);
            };

            const float wetL = readInterp(chorusBufL_, dL);
            const float wetR = readInterp(chorusBufR_, dR);
            l = l * (1.0f - 0.5f * cMix) + wetL * (0.65f * cMix);
            r = r * (1.0f - 0.5f * cMix) + wetR * (0.65f * cMix);

            chorusWrite_ = (chorusWrite_ + 1) % chorusSize;
        }

        // 3. Tempo-Synced Stereo Ping-Pong Delay
        if (delaySize > 4 && dMix > 0.001f) {
            int rIdxL = delayWrite_ - delaySamplesL;
            if (rIdxL < 0) rIdxL += delaySize;
            int rIdxR = delayWrite_ - delaySamplesR;
            if (rIdxR < 0) rIdxR += delaySize;

            const float tapL = delayBufL_[static_cast<size_t>(rIdxL)];
            const float tapR = delayBufR_[static_cast<size_t>(rIdxR)];

            delayLpL_ += 0.35f * (tapL - delayLpL_);
            delayLpR_ += 0.35f * (tapR - delayLpR_);

            delayBufL_[static_cast<size_t>(delayWrite_)] = l + delayLpR_ * 0.42f;
            delayBufR_[static_cast<size_t>(delayWrite_)] = r + delayLpL_ * 0.42f;
            delayWrite_ = (delayWrite_ + 1) % delaySize;

            l += delayLpL_ * (dMix * 0.48f);
            r += delayLpR_ * (dMix * 0.48f);
        }

        // 4. 4-Line Hadamard FDN Ambient Reverb with ~180 Hz HP on wet return
        if (rMix > 0.001f && fdnLengths_[0] > 0) {
            const float monoIn = 0.5f * (l + r);
            reverbPreLp_ += 0.45f * (monoIn - reverbPreLp_);

            std::array<float, kNumFdnLines> outs{};
            for (int k = 0; k < kNumFdnLines; ++k) {
                const int w = fdnWrite_[static_cast<size_t>(k)];
                const float raw = fdnBufs_[static_cast<size_t>(k)][static_cast<size_t>(w)];
                fdnLp_[static_cast<size_t>(k)] += 0.35f * (raw - fdnLp_[static_cast<size_t>(k)]);
                outs[static_cast<size_t>(k)] = fdnLp_[static_cast<size_t>(k)];
            }

            // Hadamard 4x4 orthogonal mixing * feedback
            const float fb = 0.42f; // 0.5 * 0.84
            const float h0 = (outs[0] + outs[1] + outs[2] + outs[3]) * fb;
            const float h1 = (outs[0] - outs[1] + outs[2] - outs[3]) * fb;
            const float h2 = (outs[0] + outs[1] - outs[2] - outs[3]) * fb;
            const float h3 = (outs[0] - outs[1] - outs[2] + outs[3]) * fb;
            const std::array<float, kNumFdnLines> nextIn = {
                reverbPreLp_ + h0, reverbPreLp_ + h1, reverbPreLp_ + h2, reverbPreLp_ + h3
            };

            for (int k = 0; k < kNumFdnLines; ++k) {
                const int len = fdnLengths_[static_cast<size_t>(k)];
                int& w = fdnWrite_[static_cast<size_t>(k)];
                fdnBufs_[static_cast<size_t>(k)][static_cast<size_t>(w)] = nextIn[static_cast<size_t>(k)];
                w = (w + 1) % len;
            }

            const float rawRevL = (outs[0] + outs[2]) * 0.5f;
            const float rawRevR = (outs[1] + outs[3]) * 0.5f;
            reverbHpOutL_ = revHpCoeff * (reverbHpOutL_ + rawRevL - reverbHpPrevL_);
            reverbHpPrevL_ = rawRevL;
            reverbHpOutR_ = revHpCoeff * (reverbHpOutR_ + rawRevR - reverbHpPrevR_);
            reverbHpPrevR_ = rawRevR;

            l += reverbHpOutL_ * (rMix * 0.55f);
            r += reverbHpOutR_ * (rMix * 0.55f);
        }

        // Transparent when completely dry; safety soft limiter only above unity or with FX
        if (allDry && std::abs(l) <= 1.0f && std::abs(r) <= 1.0f) {
            chL[i] = l;
            chR[i] = r;
        } else {
            chL[i] = 1.4f * fastTanh(l / 1.4f);
            chR[i] = 1.4f * fastTanh(r / 1.4f);
        }
    }
}

} // namespace angeldaw
