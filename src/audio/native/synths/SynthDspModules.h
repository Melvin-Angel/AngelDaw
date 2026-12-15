#pragma once

#include "../MusicalContext.h"
#include "SynthWavetableBank.h"

#include <array>
#include <cstdint>
#include <utility>
#include <vector>
#include <juce_audio_basics/juce_audio_basics.h>

namespace angeldaw {

// =============================================================================
// Click-Free Exponential/Linear ADSR Envelope
// =============================================================================
class SynthAdsr {
public:
    enum class Stage { Idle = 0, Attack, Decay, Sustain, Release };

    void prepare(double sampleRate) noexcept;
    void setParameters(float attackSec, float decaySec, float sustainLevel, float releaseSec) noexcept;
    void noteOn() noexcept;
    void noteOff() noexcept;
    void reset() noexcept;
    float process() noexcept;
    bool isActive() const noexcept { return stage_ != Stage::Idle; }
    float getCurrentLevel() const noexcept { return level_; }

private:
    double sampleRate_ = 44100.0;
    Stage stage_ = Stage::Idle;
    float level_ = 0.0f;

    float attackRate_ = 0.01f;
    float decayCoeff_ = 0.999f;
    float sustain_ = 0.8f;
    float releaseCoeff_ = 0.999f;
};

// =============================================================================
// Tempo-Synced / Free LFO
// =============================================================================
class SynthLfo {
public:
    enum class Shape : int { Sine = 0, Triangle, Saw, SampleHold };

    void prepare(double sampleRate) noexcept;
    void reset(float phase01 = 0.0f) noexcept;
    float process(Shape shape, float rateHz, bool tempoSync, double bpm) noexcept;

private:
    double sampleRate_ = 44100.0;
    double phase_ = 0.0;
    float shValue_ = 0.0f;
    uint32_t rngState_ = 0x12345678u;
};

// =============================================================================
// Per-Voice Zero-Delay-Feedback (TPT) Multimode Filter
// =============================================================================
class SynthZdfFilter {
public:
    enum class Mode : int {
        LP12 = 0,
        LP24,
        HP12,
        BP12,
        WarmLadder,
        Notch12,
        CombPos,
        CombNeg,
        Acid303
    };

    void prepare(double sampleRate) noexcept;
    void reset() noexcept;
    float process(float input, Mode mode, float cutoffHz, float resonance01, float drive01) noexcept;

private:
    double sampleRate_ = 44100.0;
    float ic1eq1_ = 0.0f;
    float ic2eq1_ = 0.0f;
    float ic1eq2_ = 0.0f;
    float ic2eq2_ = 0.0f;
};

// =============================================================================
// Pre-Allocated Per-Voice Tuned Comb / Karplus Resonator (Comb+ / Comb-)
// =============================================================================
class SynthCombFilter {
public:
    static constexpr int kBufSize = 4096;
    static constexpr int kBufMask = kBufSize - 1;

    void prepare(double sampleRate);
    void reset() noexcept;
    float process(float input, float cutoffHz, float resonance01, bool negativeFeedback) noexcept;

private:
    double sampleRate_ = 44100.0;
    std::vector<float> buf_;
    int writePos_ = 0;
    float dampState_ = 0.0f;
};

// =============================================================================
// Oscillator Phase-Warp Modes
// =============================================================================
enum class OscWarpMode : int {
    None = 0,
    Pwm,
    Wavefold,
    HardSync,
    AsymBend
};

// =============================================================================
// Lightweight Single-Voice Wavetable Oscillator with Phase-Warp
// =============================================================================
class SynthSingleOsc {
public:
    void prepare(double sampleRate) noexcept;
    void reset(float phase01 = 0.0f) noexcept;
    float process(WavetableId wave,
                  float freqHz,
                  OscWarpMode warpMode = OscWarpMode::None,
                  float warpAmt01 = 0.0f,
                  float extPhaseMod = 0.0f) noexcept;

private:
    double sampleRate_ = 44100.0;
    double phase_ = 0.0;
    double slavePhase_ = 0.0;
};

// =============================================================================
// Switchable Texture / Noise Layer (Vinyl / Air / Dust / Bell Shimmer)
// =============================================================================
class SynthTextureGenerator {
public:
    enum class Mode : int {
        VinylWarmth = 0,
        BreathyAir,
        PinkDust,
        BellShimmer
    };

    void prepare(double sampleRate, uint32_t seed = 0x9E3779B9u) noexcept;
    void reset() noexcept;
    float process(Mode mode) noexcept;

private:
    float nextWhite() noexcept;

    double sampleRate_ = 44100.0;
    uint32_t rng_ = 0x9E3779B9u;
    float b0_ = 0.0f, b1_ = 0.0f, b2_ = 0.0f;
    float hpPrev_ = 0.0f, hpOut_ = 0.0f;
    float lpState_ = 0.0f;
    float shimmerPhase_ = 0.0f;
};

// =============================================================================
// Up to 5-Voice Stereo Unison + 2-Op FM + Analog Drift Oscillator
// =============================================================================
class SynthUnisonOsc {
public:
    static constexpr int kMaxUnisonVoices = 5;

    void prepare(double sampleRate, uint32_t seedOffset = 1u) noexcept;
    void reset(float basePhase = 0.0f) noexcept;

    std::pair<float, float> process(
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
        float oscBPitchRatio = 1.0f,
        OscWarpMode warpMode = OscWarpMode::None,
        float warpAmt01 = 0.0f,
        float extPhaseMod = 0.0f) noexcept;

private:
    double sampleRate_ = 44100.0;
    std::array<double, kMaxUnisonVoices> phases_{};
    std::array<double, kMaxUnisonVoices> slavePhases_{};
    std::array<double, kMaxUnisonVoices> phasesB_{};
    std::array<double, kMaxUnisonVoices> modPhases_{};
    std::array<float, kMaxUnisonVoices> driftStates_{};
    uint32_t rng_ = 0xA5A5A5A5u;
};

// =============================================================================
// Pre-Allocated Built-In Stereo Master FX (Chorus + Tempo Delay + FDN Reverb + Tape Sat)
// =============================================================================
class SynthMasterFx {
public:
    void prepare(double sampleRate, int maxBlockSize);
    void reset() noexcept;

    void processBlock(juce::AudioBuffer<float>& buffer,
                      float chorusMix,
                      float delayMix,
                      float reverbMix,
                      float warmthDrive,
                      double bpm,
                      float phaserMix = 0.0f,
                      float lofiMix = 0.0f) noexcept;

private:
    double sampleRate_ = 44100.0;

    // 4-Stage Stereo Phaser
    std::array<float, 4> phaserApL_{};
    std::array<float, 4> phaserApR_{};
    float phaserFbL_ = 0.0f;
    float phaserFbR_ = 0.0f;
    double phaserLfoPhase_ = 0.0;

    // Lo-Fi Bitcrush / Downsample
    float lofiHoldL_ = 0.0f;
    float lofiHoldR_ = 0.0f;
    float lofiCounter_ = 0.0f;
    float lofiLpL_ = 0.0f;
    float lofiLpR_ = 0.0f;

    // Chorus (max 30 ms)
    std::vector<float> chorusBufL_;
    std::vector<float> chorusBufR_;
    int chorusWrite_ = 0;
    double chorusLfoPhase_ = 0.0;

    // Stereo Ping-Pong Delay (max 2.0 sec)
    std::vector<float> delayBufL_;
    std::vector<float> delayBufR_;
    int delayWrite_ = 0;
    float delayLpL_ = 0.0f;
    float delayLpR_ = 0.0f;

    // 4-Line FDN Ambient Reverb
    static constexpr int kNumFdnLines = 4;
    std::array<std::vector<float>, kNumFdnLines> fdnBufs_;
    std::array<int, kNumFdnLines> fdnLengths_{};
    std::array<int, kNumFdnLines> fdnWrite_{};
    std::array<float, kNumFdnLines> fdnLp_{};
    float reverbPreLp_ = 0.0f;
    float reverbHpPrevL_ = 0.0f, reverbHpOutL_ = 0.0f;
    float reverbHpPrevR_ = 0.0f, reverbHpOutR_ = 0.0f;
};

} // namespace angeldaw
