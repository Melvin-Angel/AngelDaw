#pragma once

#include "../NativeDeviceBase.h"

#include <array>
#include <atomic>
#include <vector>

namespace angeldaw {

/**
 * 4x Oversampled True-Peak Brickwall Limiter with lookahead,
 * dual-stage release envelope, Transparent/Punchy/Clip-Limit modes,
 * Delta auditioning, and short-term LUFS / dBTP metering.
 */
class TruePeakLimiterDevice : public NativeDeviceBase {
public:
    enum class LimiterMode : int {
        Transparent = 0,
        Punchy = 1,
        ClipLimit = 2
    };

    static constexpr int kGrHistorySize = 128;

    TruePeakLimiterDevice();
    ~TruePeakLimiterDevice() override = default;

    std::string getDeviceId() const override { return "angeldaw.true_peak_limiter"; }
    std::string getDeviceDisplayName() const override { return "True Peak Limiter"; }
    std::string getDeviceCategory() const override { return "Dynamics"; }
    juce::Colour getAccentColour() const override { return juce::Colour(0xffE09F3E); } // Palette::accentAmber

    std::vector<FactoryPreset> getFactoryPresets() const override;

    // Lock-free telemetry for UI
    float getShortTermLufs() const noexcept { return shortTermLufs_.load(std::memory_order_relaxed); }
    float getTruePeakDbtp() const noexcept { return truePeakDbtp_.load(std::memory_order_relaxed); }
    float getCurrentGrDb() const noexcept { return currentGrDb_.load(std::memory_order_relaxed); }
    int copyGrHistory(float* dst, int maxCount) const noexcept;

protected:
    void prepareNative(double sampleRate, int maxBlockSize) override;
    void processNativeBlock(juce::AudioBuffer<float>& buffer,
                            juce::MidiBuffer& midiMessages,
                            const MusicalContext& ctx) override;
    void resetNative() override;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    SmoothedParamHandle* gainParam_ = nullptr;
    SmoothedParamHandle* ceilingParam_ = nullptr;
    SmoothedParamHandle* releaseParam_ = nullptr;
    SmoothedParamHandle* stereoLinkParam_ = nullptr;

    // Pre-allocated lookahead delay & monotonic-deque peak tracker (sized for 4x OS @ 10 ms)
    std::vector<float> delayL_;
    std::vector<float> delayR_;
    int delayCap_ = 0;
    int delayWritePos_ = 0;

    std::vector<int64_t> dequeIdxL_;
    std::vector<float> dequeValL_;
    int dequeHeadL_ = 0;
    int dequeTailL_ = 0;

    std::vector<int64_t> dequeIdxR_;
    std::vector<float> dequeValR_;
    int dequeHeadR_ = 0;
    int dequeTailR_ = 0;

    int64_t sampleCounter_ = 0;

    // Dual-stage gain-reduction envelopes (linear gain <= 1.0)
    float gainEnvFastL_ = 1.0f;
    float gainEnvSlowL_ = 1.0f;
    float gainEnvFastR_ = 1.0f;
    float gainEnvSlowR_ = 1.0f;
    float autoRelHold_ = 0.0f;

    // Short-term LUFS (3s exponential RMS) + ITU-R BS.1770-4 K-Weighting sidechain filters
    struct KWeightBiquad {
        float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;
        float z1 = 0.0f, z2 = 0.0f;
        void reset() noexcept { z1 = z2 = 0.0f; }
        void setHighShelf(double sr, float freqHz, float q, float gainDb) noexcept;
        void setHighPass(double sr, float freqHz, float q) noexcept;
        float process(float x) noexcept {
            const float y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
    };
    KWeightBiquad kShelfL_, kShelfR_;
    KWeightBiquad kHpfL_, kHpfR_;
    double lastKWeightSr_ = 0.0;
    float lufsMeanSq_ = 0.0f;
    float smoothedLookaheadSamples_ = 0.0f;

    int lastLookaheadBaseSamples_ = -1;
    bool lastTp4x_ = true;

    std::atomic<float> shortTermLufs_{-60.0f};
    std::atomic<float> truePeakDbtp_{-90.0f};
    std::atomic<float> currentGrDb_{0.0f};

    std::array<float, kGrHistorySize> grHistory_{};
    std::atomic<int> grHistoryWritePos_{0};
};

} // namespace angeldaw
