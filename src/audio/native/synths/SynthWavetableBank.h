#pragma once

#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <mutex>
#include <vector>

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
    AcidSquelch,
    BowedCello,
    HarpPluck,
    ChoirEnsemble,
    FmRhodes,
    Clavinet,
    BrassHorn,
    KalimbaTine,
    CrystalGlass,
    SubGrowl,
    AcousticPluck,
    SitarTwang,
    PipeOrgan,
    TapeSynth,
    VocalFormantEe,
    MetallicGong,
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

/**
 * Lock-free double-buffered custom user .wav single-cycle wavetable slot.
 * Resampled & mip-mapped on a background/message thread; audio thread reads lock-free.
 */
class UserWavetableSlot {
public:
    static constexpr int kTableSize = SynthWavetableBank::kTableSize;

    void loadFromSamples(const float* src, int numSamples) {
        if (!src || numSamples <= 0) return;
        std::lock_guard<std::mutex> lock(writeMutex_);
        const int next = 1 - activeSlot_.load(std::memory_order_relaxed);
        auto& dst = slots_[static_cast<size_t>(next)];
        float peak = 0.0f;
        for (int i = 0; i < kTableSize; ++i) {
            const float pos = (static_cast<float>(i) / static_cast<float>(kTableSize)) * static_cast<float>(numSamples - 1);
            const int i0 = static_cast<int>(pos);
            const int i1 = (i0 + 1 < numSamples) ? (i0 + 1) : i0;
            const float f = pos - static_cast<float>(i0);
            const float v = src[i0] + f * (src[i1] - src[i0]);
            dst[static_cast<size_t>(i)] = v;
            peak = std::max(peak, std::abs(v));
        }
        if (peak > 1e-4f) {
            const float norm = 1.0f / peak;
            for (int i = 0; i < kTableSize; ++i) dst[static_cast<size_t>(i)] *= norm;
        }
        dst[static_cast<size_t>(kTableSize)] = dst[0];
        loaded_[static_cast<size_t>(next)] = true;
        activeSlot_.store(next, std::memory_order_release);
    }

    bool hasCustomTable() const noexcept {
        return loaded_[static_cast<size_t>(activeSlot_.load(std::memory_order_acquire))];
    }

    float sample(float phase01) const noexcept {
        const int idx = activeSlot_.load(std::memory_order_acquire);
        if (!loaded_[static_cast<size_t>(idx)]) return 0.0f;
        const float p = phase01 - std::floor(phase01);
        const float fp = p * static_cast<float>(kTableSize);
        const int i0 = static_cast<int>(fp);
        const float frac = fp - static_cast<float>(i0);
        const auto& tbl = slots_[static_cast<size_t>(idx)];
        return tbl[static_cast<size_t>(i0)] + frac * (tbl[static_cast<size_t>(i0 + 1)] - tbl[static_cast<size_t>(i0)]);
    }

private:
    std::array<std::array<float, kTableSize + 1>, 2> slots_{};
    std::array<bool, 2> loaded_{ { false, false } };
    std::atomic<int> activeSlot_{0};
    mutable std::mutex writeMutex_;
};

} // namespace angeldaw
