#pragma once

#include "SampleAsset.h"
#include "../MusicalContext.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>

namespace angeldaw {

/**
 * Parameter snapshot passed into SamplerVoiceCore::renderBlock().
 * Pure POD — zero allocations, zero locks.
 */
struct SamplerVoiceParams {
    enum class PlaybackMode : int { Classic = 0, OneShot = 1, Gate = 2 };
    enum class LoopMode     : int { Off = 0, Forward = 1, PingPong = 2 };
    enum class WarpMode     : int { Repitch = 0, Beats = 1, Complex = 2 };
    enum class FilterType   : int { Lp12 = 0, Lp24 = 1, Hp12 = 2, Hp24 = 3, Bp12 = 4, Notch = 5 };
    enum class LfoShape     : int { Sine = 0, Tri = 1, Saw = 2, Square = 3, SampleHold = 4 };
    enum class LfoTarget    : int { None = 0, Pitch = 1, Filter = 2, Volume = 3, Pan = 4 };

    PlaybackMode playbackMode = PlaybackMode::Classic;
    bool reverse = false;
    int startSample = 0;
    int endSample = -1; // -1 = full asset length

    LoopMode loopMode = LoopMode::Off;
    int loopStartSample = 0;
    int loopEndSample = -1;
    int loopCrossfadeSamples = 256;

    int fadeInSamples = 32;
    int fadeOutSamples = 64;

    int rootKeyMidi = 60;
    int transposeSemitones = 0;
    float detuneCents = 0.0f;
    bool fixedPitch = false; // If true (e.g. Slice mode), MIDI note selects slice without repitching

    bool monoLegato = false;
    float glideMs = 0.0f;
    float pitchBendSemitones = 0.0f;
    WarpMode warpMode = WarpMode::Repitch;
    float sourceBpm = 120.0f;

    // Filter
    bool filterEnabled = true;
    FilterType filterType = FilterType::Lp24;
    float filterCutoffHz = 18000.0f;
    float filterRes = 0.15f;
    float filterDriveDb = 0.0f;
    float filterKeyTrack = 0.0f; // 0..1

    // Amp ADSR
    float ampAttackMs = 2.0f;
    float ampDecayMs = 180.0f;
    float ampSustain = 1.0f;
    float ampReleaseMs = 60.0f;

    // Filter ADSR
    float filtAttackMs = 5.0f;
    float filtDecayMs = 250.0f;
    float filtSustain = 0.5f;
    float filtReleaseMs = 150.0f;
    float filtEnvAmt = 0.0f; // -1..+1

    // Pitch Env (punch)
    float pitchEnvDecayMs = 45.0f;
    float pitchEnvAmtSt = 0.0f; // -24..+24

    // LFO 1
    LfoShape lfoShape = LfoShape::Sine;
    LfoTarget lfoTarget = LfoTarget::None;
    bool lfoSync = false;
    float lfoRateHz = 2.0f;
    float lfoBeats = 0.5f;
    float lfoDepth = 0.0f; // 0..1

    // LFO 2
    LfoShape lfo2Shape = LfoShape::Sine;
    LfoTarget lfo2Target = LfoTarget::None;
    bool lfo2Sync = false;
    float lfo2RateHz = 0.7f;
    float lfo2Beats = 1.0f;
    float lfo2Depth = 0.0f; // 0..1

    // Velocity routing
    float velToVol = 0.8f;
    float velToFilter = 0.0f;
    float velToStart = 0.0f;

    float gainLinear = 1.0f;
    float pan = 0.0f;
    int maxPolyphony = 32;
};

/**
 * Pre-allocated 32-voice sampler engine shared by QuickSampler, MultiSampler, and DrumRack.
 * Zero heap allocations, zero locks, zero I/O on the audio thread.
 */
class SamplerVoiceCore {
public:
    static constexpr int kMaxVoices = 32;
    static constexpr int kMaxPlayheadTelemetry = 8;

    void prepare(double hostSampleRate) noexcept;
    void reset() noexcept;

    void noteOn(const SampleAsset* asset,
                int midiNote,
                float velocity,
                const SamplerVoiceParams& params,
                int chokeGroup = 0,
                bool isSlideNote = false,
                float finePitchSemitones = 0.0f) noexcept;

    void noteOff(int midiNote, const SamplerVoiceParams& params) noexcept;
    void chokeAll(int chokeGroup = -1) noexcept;
    void allNotesOff() noexcept;

    void renderBlock(juce::AudioBuffer<float>& outBuffer,
                     int startSample,
                     int numSamples,
                     const SamplerVoiceParams& params,
                     const MusicalContext& ctx) noexcept;

    int getActiveVoiceCount() const noexcept;
    void copyPlayheads(std::array<float, kMaxPlayheadTelemetry>& dst) const noexcept;

private:
    struct AdsrState {
        enum class Stage { Idle = 0, Attack, Decay, Sustain, Release };
        Stage stage = Stage::Idle;
        float level = 0.0f;

        void trigger() noexcept { stage = Stage::Attack; }
        void release() noexcept { if (stage != Stage::Idle) stage = Stage::Release; }
        float nextSample(double sr, float aMs, float dMs, float sus, float rMs) noexcept;
    };

    struct ZdfSvf {
        float ic1eq = 0.0f;
        float ic2eq = 0.0f;
        void reset() noexcept { ic1eq = 0.0f; ic2eq = 0.0f; }
        void process(float x, float g, float k, int type, float& out) noexcept;
    };

    struct Voice {
        bool active = false;
        const SampleAsset* asset = nullptr;
        int midiNote = 60;
        int chokeGroup = 0;
        float velocity = 1.0f;
        double readPos = 0.0;
        bool pingPongBack = false;

        double currentPitchMidi = 60.0;
        double targetPitchMidi = 60.0;
        double glideCoeff = 1.0;

        AdsrState ampEnv;
        AdsrState filtEnv;
        float pitchEnvLevel = 0.0f;
        float pitchEnvCoeff = 0.999f;

        int loopStart = 0;
        int loopEnd = 0;
        int startBound = 0;
        int endBound = 0;
        bool reverse = false;
        bool fixedPitch = false;
        SamplerVoiceParams::PlaybackMode mode = SamplerVoiceParams::PlaybackMode::Classic;
        SamplerVoiceParams::LoopMode loopMode = SamplerVoiceParams::LoopMode::Off;
        int loopXfade = 0;

        ZdfSvf svf1L, svf1R, svf2L, svf2R;
        float chokeFadeGain = 1.0f;
        bool choking = false;
        uint64_t age = 0;

        // Zero-alloc real-time granular warp state
        double grainPhase = 0.0;
        double grainBasePos0 = 0.0;
        double grainBasePos1 = 0.0;
        float voiceGainLinear = 1.0f;
        float voicePanOffset = 0.0f;
        float voiceCutoffOctOffset = 0.0f;
    };

    static float readHermite(const float* data, int numSamples, double pos) noexcept;

    double sampleRate_ = 44100.0;
    std::array<Voice, kMaxVoices> voices_{};
    uint64_t voiceCounter_ = 0;
    double lfoPhase_ = 0.0;
    float lfoShValue_ = 0.0f;
    double lfo2Phase_ = 0.0;
    float lfo2ShValue_ = 0.0f;
    uint32_t rngState_ = 0x24681357u;
    std::array<std::atomic<float>, kMaxPlayheadTelemetry> playheads_{};
};

} // namespace angeldaw
