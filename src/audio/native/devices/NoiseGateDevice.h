#pragma once

#include "../NativeDeviceBase.h"

#include <array>
#include <atomic>
#include <vector>

namespace angeldaw {

/**
 * Ableton-inspired Noise Gate (angeldaw.noise_gate):
 * - Zero-latency tracking default + optional smoothed fractional Lookahead PDC (0..10 ms)
 * - Schmitt-trigger hysteresis state machine (Threshold / Return / Hold / Attack / Release)
 * - Adjustable Floor (-96..-0 dB), Flip mode, Sidechain HPF/LPF + SC Listen, External Sidechain
 * - Lock-free 128-bucket scrolling history for live UI visualization
 */
class NoiseGateDevice : public NativeDeviceBase {
public:
    static constexpr int kHistorySize = 128;

    NoiseGateDevice();
    ~NoiseGateDevice() override = default;

    std::string getDeviceId() const override { return "angeldaw.noise_gate"; }
    std::string getDeviceDisplayName() const override { return "Noise Gate"; }
    std::string getDeviceCategory() const override { return "Dynamics"; }
    juce::Colour getAccentColour() const override { return juce::Colour(0xff4FB3B8); } // Palette::accentTeal

    std::vector<FactoryPreset> getFactoryPresets() const override;

    // Lock-free telemetry for UI
    bool isGateOpen() const noexcept { return isGateOpen_.load(std::memory_order_relaxed); }
    float getCurrentGrDb() const noexcept { return currentGrDb_.load(std::memory_order_relaxed); }
    float getCurrentInputDb() const noexcept { return currentInputDb_.load(std::memory_order_relaxed); }
    int getHistoryWriteIndex() const noexcept { return historyWriteIdx_.load(std::memory_order_acquire); }
    float getInputHistoryDb(int idx) const noexcept {
        return inputHistoryDb_[static_cast<size_t>(idx & (kHistorySize - 1))].load(std::memory_order_relaxed);
    }
    float getGainHistoryDb(int idx) const noexcept {
        return gainHistoryDb_[static_cast<size_t>(idx & (kHistorySize - 1))].load(std::memory_order_relaxed);
    }

protected:
    void prepareNative(double sampleRate, int maxBlockSize) override;
    void processNativeBlock(juce::AudioBuffer<float>& buffer,
                            juce::MidiBuffer& midiMessages,
                            const MusicalContext& ctx) override;
    void resetNative() override;

private:
    struct BiquadFilter {
        float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f;
        float a1 = 0.0f, a2 = 0.0f;
        float z1 = 0.0f, z2 = 0.0f;

        void reset() noexcept { z1 = 0.0f; z2 = 0.0f; }

        void setHighpass(double sampleRate, float freqHz) noexcept {
            const double fs = std::max(8000.0, sampleRate);
            const double f = std::clamp(static_cast<double>(freqHz), 15.0, fs * 0.45);
            const double w0 = 2.0 * 3.14159265358979323846 * f / fs;
            const double cosW0 = std::cos(w0);
            const double sinW0 = std::sin(w0);
            const double alpha = sinW0 / (2.0 * 0.7071067811865476);

            const double invA0 = 1.0 / (1.0 + alpha);
            b0 = static_cast<float>(((1.0 + cosW0) * 0.5) * invA0);
            b1 = static_cast<float>(-(1.0 + cosW0) * invA0);
            b2 = b0;
            a1 = static_cast<float>((-2.0 * cosW0) * invA0);
            a2 = static_cast<float>((1.0 - alpha) * invA0);
        }

        void setLowpass(double sampleRate, float freqHz) noexcept {
            const double fs = std::max(8000.0, sampleRate);
            const double f = std::clamp(static_cast<double>(freqHz), 50.0, fs * 0.45);
            const double w0 = 2.0 * 3.14159265358979323846 * f / fs;
            const double cosW0 = std::cos(w0);
            const double sinW0 = std::sin(w0);
            const double alpha = sinW0 / (2.0 * 0.7071067811865476);

            const double invA0 = 1.0 / (1.0 + alpha);
            b0 = static_cast<float>(((1.0 - cosW0) * 0.5) * invA0);
            b1 = static_cast<float>((1.0 - cosW0) * invA0);
            b2 = b0;
            a1 = static_cast<float>((-2.0 * cosW0) * invA0);
            a2 = static_cast<float>((1.0 - alpha) * invA0);
        }

        float process(float x) noexcept {
            const float y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
    };

    enum class GateState : int {
        Closed = 0,
        Open = 1,
        Hold = 2
    };

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    // Smoothed parameter handles
    SmoothedParamHandle* threshParam_ = nullptr;
    SmoothedParamHandle* returnParam_ = nullptr;
    SmoothedParamHandle* floorParam_ = nullptr;
    SmoothedParamHandle* attackParam_ = nullptr;
    SmoothedParamHandle* holdParam_ = nullptr;
    SmoothedParamHandle* releaseParam_ = nullptr;

    // Pre-allocated lookahead delay line (up to 12 ms + margin)
    std::vector<float> lookaheadBufL_;
    std::vector<float> lookaheadBufR_;
    int lookaheadCap_ = 0;
    int lookaheadWritePos_ = 0;
    int lastLookaheadSamples_ = -1;
    float smoothedLookaheadSamples_ = 0.0f;

    // Sidechain conditioning filters (stereo)
    BiquadFilter scHpfL_, scHpfR_;
    BiquadFilter scLpfL_, scLpfR_;
    float lastScHpfHz_ = -1.0f;
    float lastScLpfHz_ = -1.0f;

    // Detector & Schmitt-trigger state machine
    float peakEnv_ = 0.0f;
    float rmsSq_ = 0.0f;
    GateState gateState_ = GateState::Closed;
    int holdSamplesRemaining_ = 0;
    float gateGain_ = 0.0f;
    float scListenSmooth_ = 0.0f;
    float flipSmooth_ = 0.0f;
    float mixSmooth_ = 1.0f;
    float outGainSmooth_ = 1.0f;

    // Lock-free telemetry
    std::atomic<bool> isGateOpen_{false};
    std::atomic<float> currentGrDb_{0.0f};
    std::atomic<float> currentInputDb_{-96.0f};
    std::array<std::atomic<float>, kHistorySize> inputHistoryDb_{};
    std::array<std::atomic<float>, kHistorySize> gainHistoryDb_{};
    std::atomic<int> historyWriteIdx_{0};
    int historySampleCounter_ = 0;
    float historyPeakInDb_ = -96.0f;
    float historyMinGainDb_ = 0.0f;
};

} // namespace angeldaw
