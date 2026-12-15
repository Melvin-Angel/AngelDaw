#pragma once

#include <array>
#include <cstdint>

namespace angeldaw {

enum class WavetableId : int {
    PureSine = 0,
    WarmTriangle,
    AnalogSaw,
    PulseSquare,
    SuperSaw,
    ElectricTine,
    GlassyBell,
    WoodyMarimba,
    VocalFormantAh,
    VocalFormantOo,
    LushString,
    DarkOrgan,
    HollowFlute,
    MetallicFM,
    WarmSub,
    GrittyReese,
    Count
};

/**
 * Band-limited, mip-mapped single-cycle wavetable bank.
 * Deterministic, zero-allocation at runtime, safe for audio thread.
 */
class SynthWavetableBank {
public:
    static constexpr int kNumTables = static_cast<int>(WavetableId::Count);
    static constexpr int kTableSize = 2048;
    static constexpr int kNumMipBands = 8;

    static const SynthWavetableBank& instance();

    /**
     * Sample a single wavetable with linear interpolation and octave mip-band selection.
     * phase01 is wrapped to [0, 1).
     */
    float sample(WavetableId id, float phase01, float freqHz, float sampleRate) const noexcept;

    /**
     * Smoothly morph between two wavetables (morph01 in [0, 1]).
     */
    float sampleMorphed(WavetableId idA, WavetableId idB, float morph01,
                        float phase01, float freqHz, float sampleRate) const noexcept;

    static const char* getName(WavetableId id) noexcept;

private:
    SynthWavetableBank();

    void generateTable(int tableIdx);
    static float harmonicAmplitude(WavetableId id, int harmonic) noexcept;
    static float harmonicPhase(WavetableId id, int harmonic) noexcept;

    // +1 guard sample at [kTableSize] == [0] for branchless linear interpolation
    std::array<std::array<std::array<float, kTableSize + 1>, kNumMipBands>, kNumTables> tables_{};
};

} // namespace angeldaw
