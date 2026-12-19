#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <juce_audio_basics/juce_audio_basics.h>

namespace angeldaw {

enum class DrumSynthModel : int {
    Kick = 0,
    Snare = 1,
    Clap = 2,
    ClosedHat = 3,
    OpenHat = 4,
    RimPerc = 5,
    Shaker = 6,
    TomConga = 7,
    CrashCymbal = 8,
    RideCymbal = 9,
    Cowbell = 10,
    WoodblockClave = 11,
    Count = 12
};

struct DrumSynthParams {
    DrumSynthModel model = DrumSynthModel::Kick;
    std::string presetName = "Punchy Trap Kick";
    float tuneSemis = 0.0f;   // -24 .. +24 st
    float decayMs = 350.0f;   // 20 .. 2500 ms
    float punch = 65.0f;      // 0 .. 100 %
    float tone = 50.0f;       // 0 .. 100 %
    float grit = 20.0f;       // 0 .. 100 %
    float gainDb = 0.0f;      // -24 .. +12 dB
    int character = 0;        // 0..2 per-model circuit flavor
    int gritMode = 0;         // 0=Warm Tube, 1=Hard Clip, 2=Lo-Fi Crunch
    float stereoWidth = 0.0f; // 0..100 %
};

inline const char* drumSynthModelToString(DrumSynthModel m) noexcept {
    switch (m) {
        case DrumSynthModel::Kick:      return "Kick";
        case DrumSynthModel::Snare:     return "Snare";
        case DrumSynthModel::Clap:      return "Clap";
        case DrumSynthModel::ClosedHat: return "Closed Hat";
        case DrumSynthModel::OpenHat:   return "Open Hat";
        case DrumSynthModel::RimPerc:   return "Rim / Perc";
        case DrumSynthModel::Shaker:    return "Shaker";
        case DrumSynthModel::TomConga:       return "Tom / Conga";
        case DrumSynthModel::CrashCymbal:    return "Crash Cymbal";
        case DrumSynthModel::RideCymbal:     return "Ride Cymbal";
        case DrumSynthModel::Cowbell:        return "Cowbell";
        case DrumSynthModel::WoodblockClave: return "Woodblock / Clave";
        default:                             return "Kick";
    }
}

inline const char* drumSynthModelBadge(DrumSynthModel m) noexcept {
    switch (m) {
        case DrumSynthModel::Kick:      return "KICK";
        case DrumSynthModel::Snare:     return "SNARE";
        case DrumSynthModel::Clap:      return "CLAP";
        case DrumSynthModel::ClosedHat: return "CH";
        case DrumSynthModel::OpenHat:   return "OH";
        case DrumSynthModel::RimPerc:   return "RIM";
        case DrumSynthModel::Shaker:    return "SHKR";
        case DrumSynthModel::TomConga:       return "TOM";
        case DrumSynthModel::CrashCymbal:    return "CRSH";
        case DrumSynthModel::RideCymbal:     return "RIDE";
        case DrumSynthModel::Cowbell:        return "COW";
        case DrumSynthModel::WoodblockClave: return "CLAV";
        default:                             return "KICK";
    }
}

/**
 * Zero-allocation, lock-free 12-model procedural drum synthesizer.
 * Shared by standalone AngelDrumsDevice and every DrumRackProcessor pad.
 */
class DrumSynthCore {
public:
    static constexpr int kMaxVoices = 4;

    void prepare(double sampleRate) noexcept;
    void reset() noexcept;

    void trigger(const DrumSynthParams& params, float velocity, float pitchOffsetSemis = 0.0f) noexcept;
    void choke() noexcept;

    void renderBlock(juce::AudioBuffer<float>& outBuffer,
                     int startSample,
                     int numSamples,
                     bool accumulate = true) noexcept;

    bool isActive() const noexcept;

    static void mutateParams(DrumSynthParams& params, uint32_t seed = 0) noexcept;

private:
    struct Voice {
        bool active = false;
        DrumSynthParams params{};
        float velocity = 0.85f;
        float pitchOffsetSemis = 0.0f;
        double ageSec = 0.0;
        uint64_t ageOrder = 0;

        // Oscillator & FM state
        double phase0 = 0.0;
        double phase1 = 0.0;
        std::array<double, 6> hatPhases{};
        float pitchEnv = 0.0f;
        float fastPitchEnv = 0.0f;
        float ampEnv = 0.0f;
        float noiseEnv = 0.0f;
        float chokeGain = 1.0f;
        bool choking = false;

        // Filter states (2-pole SVF for tone/body/wires + stereo/Lo-Fi state)
        float svfIc1 = 0.0f;
        float svfIc2 = 0.0f;
        float svf2Ic1 = 0.0f;
        float svf2Ic2 = 0.0f;
        float hpPrev = 0.0f;
        float hpOut = 0.0f;
        float lpState = 0.0f;
        float apState = 0.0f;
        float crushHold = 0.0f;
        int crushCounter = 0;

        uint32_t rng = 0x13572468u;
    };

    void renderVoiceSample(Voice& v, float& outL, float& outR) noexcept;

    double sampleRate_ = 44100.0;
    std::array<Voice, kMaxVoices> voices_{};
    uint64_t ageCounter_ = 0;
};

} // namespace angeldaw
