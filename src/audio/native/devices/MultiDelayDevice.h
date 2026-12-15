#pragma once

#include "../NativeDeviceBase.h"

#include <array>
#include <atomic>
#include <vector>

namespace angeldaw {

/**
 * MultiDelayDevice ("angeldaw.multi_delay")
 * Stereo multi-mode delay (Digital, Tape, Ping-Pong) with tempo sync,
 * pre/feedback HP+LP filtering, BBD/tape saturation + wow/flutter,
 * and built-in auto-ducker (dry or external sidechain).
 */
class MultiDelayDevice : public NativeDeviceBase {
public:
    enum class DelayMode : int {
        Digital  = 0,
        Tape     = 1,
        PingPong = 2
    };

    MultiDelayDevice();
    ~MultiDelayDevice() override = default;

    std::string getDeviceId() const override { return "angeldaw.multi_delay"; }
    std::string getDeviceDisplayName() const override { return "Multi Delay"; }
    std::string getDeviceCategory() const override { return "Space & Delay"; }
    juce::Colour getAccentColour() const override;
    double getTailLengthSeconds() const override { return 8.0; }

    std::vector<FactoryPreset> getFactoryPresets() const override;

    // Lock-free telemetry for UI
    float getLastDelayMsL() const noexcept { return lastDelayMsL_.load(std::memory_order_relaxed); }
    float getLastDelayMsR() const noexcept { return lastDelayMsR_.load(std::memory_order_relaxed); }
    float getLastDuckGrDb() const noexcept { return lastDuckGrDb_.load(std::memory_order_relaxed); }

protected:
    void prepareNative(double sampleRate, int maxBlockSize) override;
    void processNativeBlock(juce::AudioBuffer<float>& buffer,
                            juce::MidiBuffer& midiMessages,
                            const MusicalContext& ctx) override;
    void resetNative() override;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    static float divisionIndexToBeats(int index) noexcept;

    struct SimpleSvf {
        float ic1eq = 0.0f;
        float ic2eq = 0.0f;
        void reset() noexcept { ic1eq = 0.0f; ic2eq = 0.0f; }

        void process(float x, float g, float k, float& lp, float& hp) noexcept {
            const float a1 = 1.0f / (1.0f + g * (g + k));
            const float a2 = g * a1;
            const float a3 = g * a2;
            const float v3 = x - ic2eq;
            const float v1 = a1 * ic1eq + a2 * v3;
            const float v2 = ic2eq + a2 * ic1eq + a3 * v3;
            ic1eq = 2.0f * v1 - ic1eq;
            ic2eq = 2.0f * v2 - ic2eq;
            lp = v2;
            hp = x - k * v1 - v2;
        }
    };

    float readDelayHermite(const std::vector<float>& buf, int writePos, float delaySamples) const noexcept;

    double sampleRate_ = 44100.0;

    // Pre-allocated power-of-two delay lines
    std::vector<float> delayBufL_;
    std::vector<float> delayBufR_;
    int delayMask_ = 0;
    int writePos_ = 0;

    // Smoothed delay times in samples
    float currentDelaySamplesL_ = 15435.0f;
    float currentDelaySamplesR_ = 15435.0f;
    float delaySmoothCoeff_ = 0.002f;
    bool delayInitialized_ = false;
    double lastSyncBpm_ = -1.0;
    int lastSyncDivIdx_ = -1;

    // Tape wow & flutter LFO phases
    float wowPhase_ = 0.0f;
    float flutterPhase_ = 0.0f;

    // Pre-filters & feedback filters
    SimpleSvf preHpL_, preHpR_;
    SimpleSvf preLpL_, preLpR_;
    SimpleSvf fbHpL_, fbHpR_;
    SimpleSvf fbLpL_, fbLpR_;

    // Auto-ducker envelope follower
    float duckEnv_ = 0.0f;
    float duckAttackCoeff_ = 0.0f;

    // Raw & smoothed parameter handles
    std::atomic<float>* modeParam_ = nullptr;
    std::atomic<float>* syncParam_ = nullptr;
    std::atomic<float>* divisionParam_ = nullptr;
    std::atomic<float>* linkParam_ = nullptr;

    SmoothedParamHandle* timeLSmooth_ = nullptr;
    SmoothedParamHandle* timeRSmooth_ = nullptr;
    SmoothedParamHandle* feedbackSmooth_ = nullptr;
    SmoothedParamHandle* offsetSmooth_ = nullptr;
    SmoothedParamHandle* widthSmooth_ = nullptr;
    SmoothedParamHandle* wowSmooth_ = nullptr;
    SmoothedParamHandle* hpSmooth_ = nullptr;
    SmoothedParamHandle* lpSmooth_ = nullptr;
    SmoothedParamHandle* duckAmountSmooth_ = nullptr;
    SmoothedParamHandle* duckThreshSmooth_ = nullptr;
    SmoothedParamHandle* duckReleaseSmooth_ = nullptr;

    std::atomic<float> lastDelayMsL_{350.0f};
    std::atomic<float> lastDelayMsR_{350.0f};
    std::atomic<float> lastDuckGrDb_{0.0f};
};

} // namespace angeldaw
