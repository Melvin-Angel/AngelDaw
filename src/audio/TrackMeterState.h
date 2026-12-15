#pragma once

#include <algorithm>
#include <atomic>
#include <cmath>

namespace angeldaw {

struct TrackMeterReading {
    float peakL = 0.0f;
    float peakR = 0.0f;
    float prePeakL = 0.0f;
    float prePeakR = 0.0f;
    bool clippedL = false;
    bool clippedR = false;
};

struct TrackMeterAtomics {
    std::atomic<float> peakL{0.0f};
    std::atomic<float> peakR{0.0f};
    std::atomic<float> prePeakL{0.0f};
    std::atomic<float> prePeakR{0.0f};
    std::atomic<bool> clippedL{false};
    std::atomic<bool> clippedR{false};

    void updateFromAudioThread(float l, float r, float preL, float preR) noexcept {
        peakL.store(l, std::memory_order_relaxed);
        peakR.store(r, std::memory_order_relaxed);
        prePeakL.store(preL, std::memory_order_relaxed);
        prePeakR.store(preR, std::memory_order_relaxed);
        if (l > 1.0f) clippedL.store(true, std::memory_order_relaxed);
        if (r > 1.0f) clippedR.store(true, std::memory_order_relaxed);
    }

    TrackMeterReading read() const noexcept {
        TrackMeterReading r;
        r.peakL = peakL.load(std::memory_order_relaxed);
        r.peakR = peakR.load(std::memory_order_relaxed);
        r.prePeakL = prePeakL.load(std::memory_order_relaxed);
        r.prePeakR = prePeakR.load(std::memory_order_relaxed);
        r.clippedL = clippedL.load(std::memory_order_relaxed);
        r.clippedR = clippedR.load(std::memory_order_relaxed);
        return r;
    }

    void resetClip() noexcept {
        clippedL.store(false, std::memory_order_relaxed);
        clippedR.store(false, std::memory_order_relaxed);
    }
};

} // namespace angeldaw
