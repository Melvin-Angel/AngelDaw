#pragma once

#include <array>
#include <atomic>
#include <vector>
#include <juce_core/juce_core.h>
#include <juce_dsp/juce_dsp.h>

namespace angeldaw {

class MasteringMeter {
public:
    static constexpr int kRingCapacity = 32768;
    static constexpr int kFftOrder = 12;
    static constexpr int kFftSize = 1 << kFftOrder; // 4096
    static constexpr int kNumSpectrumBands = 96;

    enum class SlopeMode {
        Flat = 0,
        Tilt3dB = 1,
        Tilt45dB = 2
    };

    struct LoudnessSnapshot {
        float momentaryLufs = -70.0f;
        float shortTermLufs = -70.0f;
        float integratedLufs = -70.0f;
        float samplePeakDb = -70.0f;
        float truePeakDb = -70.0f;
        float truePeakHoldDb = -70.0f;
        bool clipped = false;
    };

    MasteringMeter();

    void prepare(double sampleRate);

    // Real-time audio thread safe: ZERO allocations, ZERO locks.
    void pushSamples(const float* left, const float* right, int numSamples) noexcept;

    // UI / test thread: drains lock-free FIFO, updates LUFS & FFT state.
    void processAvailableSamples();

    void resetIntegrated();
    void resetClipIndicator();

    void setSlopeMode(SlopeMode mode) noexcept { slopeMode_ = mode; }
    SlopeMode getSlopeMode() const noexcept { return slopeMode_; }

    LoudnessSnapshot getLoudness() const noexcept { return loudness_; }
    const std::array<float, kNumSpectrumBands>& getSpectrumDb() const noexcept { return smoothedSpectrumDb_; }
    const std::array<float, kNumSpectrumBands>& getSpectrumPeakHoldDb() const noexcept { return peakHoldSpectrumDb_; }
    static float bandIndexToFreqHz(int bandIndex) noexcept;

private:
    struct BiquadState {
        double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
        double z1 = 0.0, z2 = 0.0;

        void reset() noexcept { z1 = 0.0; z2 = 0.0; }
        double process(double x) noexcept {
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
    };

    void updateKWeightingCoefficients(double sampleRate);
    void computeFftSpectrum();
    void updateLoudnessFromSubBlock(double energySum);

    double sampleRate_ = 44100.0;
    SlopeMode slopeMode_ = SlopeMode::Tilt3dB;

    // Lock-free SPSC FIFO (audio thread writes, UI thread reads)
    juce::AbstractFifo fifo_{ kRingCapacity };
    std::array<float, kRingCapacity> ringL_{};
    std::array<float, kRingCapacity> ringR_{};

    // UI-thread scratch for draining FIFO
    std::vector<float> drainL_;
    std::vector<float> drainR_;

    // K-weighting biquads (Stage 1: High-shelf, Stage 2: High-pass RLB)
    BiquadState stage1L_, stage1R_;
    BiquadState stage2L_, stage2R_;

    // 100 ms sub-block energy accumulator
    int subBlockSizeSamples_ = 4410;
    int subBlockPos_ = 0;
    double subBlockEnergyAcc_ = 0.0;
    std::array<double, 30> subBlockHistory_{}; // 30 x 100ms = 3.0s
    int subBlockHistoryCount_ = 0;
    int subBlockHistoryWriteIdx_ = 0;
    std::vector<double> gated400msEnergies_;

    // Peak & True-Peak history (4-tap Catmull-Rom)
    std::array<float, 4> tpHistL_{};
    std::array<float, 4> tpHistR_{};
    float blockSamplePeak_ = 0.0f;
    float blockTruePeak_ = 0.0f;

    LoudnessSnapshot loudness_;

    // FFT analyzer state (UI thread)
    juce::dsp::FFT fft_{ kFftOrder };
    juce::dsp::WindowingFunction<float> window_{ kFftSize, juce::dsp::WindowingFunction<float>::hann };
    std::array<float, kFftSize> monoFftRing_{};
    int monoFftWritePos_ = 0;
    int samplesSinceLastFft_ = 0;
    std::array<float, kFftSize * 2> fftBuffer_{};
    std::array<float, kNumSpectrumBands> rawSpectrumDb_{};
    std::array<float, kNumSpectrumBands> smoothedSpectrumDb_{};
    std::array<float, kNumSpectrumBands> peakHoldSpectrumDb_{};
};

} // namespace angeldaw
