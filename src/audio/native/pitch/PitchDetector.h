#pragma once

#include <array>
#include <cstdint>
#include <vector>

namespace angeldaw {

struct PitchFrame {
    float f0Hz = 0.0f;
    float midiFloat = 0.0f;
    float confidence = 0.0f;     // 0..1 periodicity clarity
    float rms = 0.0f;
    float zcr = 0.0f;            // zero-crossing rate
    float hfRatio = 0.0f;        // high-frequency energy ratio
    bool isVoiced = false;
    bool isSibilant = false;
};

/**
 * Zero-allocation (after prepare) YIN / McLeod Pitch Method (MPM) detector
 * supporting vocal range 65 Hz .. 1200 Hz (~C2 .. D6) with parabolic interpolation
 * (< 1 cent resolution) and voiced/unvoiced/sibilance classification.
 */
class PitchDetector {
public:
    enum class WindowMode : int {
        LowLatency = 0, // ~256-512 samples
        HighPrecision = 1 // ~1024-2048 samples
    };

    void prepare(double sampleRate, WindowMode mode = WindowMode::HighPrecision);
    void reset() noexcept;

    int getWindowSize() const noexcept { return windowSize_; }

    /**
     * Analyze a single contiguous frame of length >= windowSize_.
     * Zero allocations, zero locks.
     */
    PitchFrame detectFrame(const float* samples, int numSamples) noexcept;

    static float hzToMidi(float hz) noexcept;
    static float midiToHz(float midi) noexcept;

private:
    double sampleRate_ = 48000.0;
    WindowMode mode_ = WindowMode::HighPrecision;
    int windowSize_ = 1024;
    int minLag_ = 32;
    int maxLag_ = 740;

    std::vector<float> yinInput_;
    std::vector<float> yinDiff_;
    std::vector<float> cmndf_;

    // Octave-error continuity history (5-frame ring buffer for true sorted median)
    std::array<float, 5> recentMidi_{ 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
    int historyWriteIdx_ = 0;
    int historyCount_ = 0;

    // Schmitt-trigger voiced/unvoiced hysteresis state
    bool wasVoiced_ = false;
    int voicedHangoverFrames_ = 0;
};

} // namespace angeldaw
