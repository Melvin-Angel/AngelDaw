#pragma once

#include "../NativeDeviceBase.h"

#include <array>
#include <atomic>
#include <vector>

namespace angeldaw {

/**
 * HalfTimeDevice ("angeldaw.half_time")
 *
 * Transport-synced time-stretcher / half-time processor with:
 * - Pre-allocated stereo circular write buffer (up to 4 Bars at 40 BPM = 24 s)
 * - Dual alternating Hermite-interpolated read heads with raised-cosine Smooth + Fade In/Out
 * - Linkwitz-Riley 4th-order (LR4) Band Split so frequencies outside [Low Split, High Split] stay dry
 * - Standard Mix & Output Gain via NativeDeviceBase
 */
class HalfTimeDevice : public NativeDeviceBase {
public:
    static constexpr int kWaveHistorySize = 256;

    HalfTimeDevice();
    ~HalfTimeDevice() override = default;

    std::string getDeviceId() const override { return "angeldaw.half_time"; }
    std::string getDeviceDisplayName() const override { return "Half-Time"; }
    std::string getDeviceCategory() const override { return "Creative & Lo-Fi"; }
    juce::Colour getAccentColour() const override;

    std::vector<FactoryPreset> getFactoryPresets() const override;

    // Lock-free UI telemetry for rolling dual-waveform display
    int copyDualWaveform(float* dryDst, float* wetDst, int maxCount) const noexcept;
    float getCurrentLoopPhase() const noexcept {
        return currentLoopPhase_.load(std::memory_order_relaxed);
    }

protected:
    void prepareNative(double sampleRate, int maxBlockSize) override;
    void processNativeBlock(juce::AudioBuffer<float>& buffer,
                            juce::MidiBuffer& midiMessages,
                            const MusicalContext& ctx) override;
    void resetNative() override;

private:
    struct Biquad {
        float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f;
        float a1 = 0.0f, a2 = 0.0f;
        float z1 = 0.0f, z2 = 0.0f;

        void reset() noexcept { z1 = 0.0f; z2 = 0.0f; }

        float process(float x) noexcept {
            const float y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
    };

    struct LR4Stereo {
        Biquad l1, l2, r1, r2;
        float lastFreq = -1.0f;

        void reset() noexcept {
            l1.reset(); l2.reset();
            r1.reset(); r2.reset();
        }

        void setCoefficients(double sampleRate, float freqHz, bool highPass) noexcept;

        void processStereo(float& l, float& r) noexcept {
            l = l2.process(l1.process(l));
            r = r2.process(r1.process(r));
        }
    };

    struct AllPassStereo {
        Biquad l, r;
        float lastFreq = -1.0f;

        void reset() noexcept { l.reset(); r.reset(); lastFreq = -1.0f; }
        void setCoefficients(double sampleRate, float freqHz) noexcept;
        void processStereo(float& chL, float& chR) noexcept {
            chL = l.process(chL);
            chR = r.process(chR);
        }
    };

    struct ReadHead {
        bool active = false;
        double offsetBehindWrite = 4.0;
        double fadeSamplesRemaining = 0.0;
        double fadeTotalSamples = 1.0;
    };

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    float readHermite(const std::vector<float>& buf, double pos) const noexcept;

    // Pre-allocated stereo circular write buffer
    std::vector<float> writeBufL_;
    std::vector<float> writeBufR_;
    int bufferSize_ = 0;
    int writePos_ = 0;

    // Transport / free-running phase state
    double freeRunningPhase_ = 0.0;
    double prevLoopPhase_ = 0.0;
    bool phaseInitialized_ = false;
    bool wasPlaying_ = false;
    double expectedPpq_ = 0.0;
    int64_t samplesSinceReset_ = 0;
    int prevLoopIdx_ = -1;
    int prevModeIdx_ = -1;
    float engageEnv_ = 0.0f;
    double engageFadeInRemaining_ = 0.0;
    double engageFadeInTotal_ = 1.0;
    float stopInputFollower_ = 0.0f;
    float lowSplitBlend_ = 0.0f;
    float highSplitBlend_ = 0.0f;
    int activeHeadIdx_ = 0;
    std::array<ReadHead, 2> heads_{};

    // LR4 crossover filters
    LR4Stereo lowSplitDryLpf_;
    LR4Stereo lowSplitWetHpf_;
    LR4Stereo highSplitDryHpf_;
    LR4Stereo highSplitWetLpf_;
    AllPassStereo lowDryAllPass_;

    // Smoothed parameters
    SmoothedParamHandle* smoothMsParam_ = nullptr;
    SmoothedParamHandle* fadeInParam_ = nullptr;
    SmoothedParamHandle* fadeOutParam_ = nullptr;
    SmoothedParamHandle* lowSplitParam_ = nullptr;
    SmoothedParamHandle* highSplitParam_ = nullptr;

    // Lock-free dual waveform ring for UI
    std::array<float, kWaveHistorySize> dryWaveRing_{};
    std::array<float, kWaveHistorySize> wetWaveRing_{};
    std::atomic<int> waveWritePos_{0};
    std::atomic<float> currentLoopPhase_{0.0f};
    int waveDecimCounter_ = 0;
    float waveAccumDry_ = 0.0f;
    float waveAccumWet_ = 0.0f;
};

} // namespace angeldaw
