#pragma once

#include "../NativeDeviceBase.h"

#include <array>
#include <atomic>
#include <vector>

namespace angeldaw {

/**
 * 3-Mode Modulation Suite:
 * - Chorus: 2/4/6 voices, 5..30 ms cubic-interpolated delay, Width, Warmth LP, Feedback, BBD tanh
 * - Flanger: 0.1..15 ms stereo delay, Through-Zero toggle, bipolar Feedback, Stereo Phase, Damp
 * - Phaser: 2/4/6/8/12 cascaded 1st-order all-pass stages, Center Freq, Range, bipolar Feedback, Stereo Phase
 */
class ModulationSuiteDevice final : public NativeDeviceBase {
public:
    enum class Mode : int {
        Chorus  = 0,
        Flanger = 1,
        Phaser  = 2
    };

    struct UiTelemetry {
        int mode = 0;
        float lfoL = 0.0f;       // -1..+1
        float lfoR = 0.0f;       // -1..+1
        float feedback = 0.0f;   // -0.95..+0.95
        float depth = 0.55f;     // 0..1
        float delayMs = 14.0f;
        float centerFreq = 900.0f;
        float range = 0.7f;
        int voices = 4;
        int stages = 6;
        bool throughZero = false;
    };

    ModulationSuiteDevice();
    ~ModulationSuiteDevice() override = default;

    std::string getDeviceId() const override { return "angeldaw.phaser_chorus"; }
    std::string getDeviceDisplayName() const override { return "Modulation Suite"; }
    std::string getDeviceCategory() const override { return "Modulation"; }
    juce::Colour getAccentColour() const override { return juce::Colour(0xff4EA8A1); } // Palette::accentTeal

    std::vector<FactoryPreset> getFactoryPresets() const override;
    UiTelemetry getUiTelemetry() const noexcept;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

protected:
    void prepareNative(double sampleRate, int maxBlockSize) override;
    void processNativeBlock(juce::AudioBuffer<float>& buffer,
                            juce::MidiBuffer& midiMessages,
                            const MusicalContext& ctx) override;
    void resetNative() override;

private:
    static constexpr int kMaxPhaserStages = 12;
    static constexpr int kMaxChorusVoices = 6;

    struct OnePoleFilter {
        float z = 0.0f;
        float processLP(float x, float coeff) noexcept {
            z += coeff * (x - z);
            return z;
        }
        float processHP(float x, float coeff) noexcept {
            z += coeff * (x - z);
            return x - z;
        }
        void reset() noexcept { z = 0.0f; }
    };

    struct AllPassStage {
        float x1 = 0.0f;
        float y1 = 0.0f;
        float process(float x, float a) noexcept {
            const float y = -a * x + x1 + a * y1;
            x1 = x;
            y1 = y;
            return y;
        }
        void reset() noexcept { x1 = y1 = 0.0f; }
    };

    static float readCubic(const std::vector<float>& buf, int mask, int writePos, float delaySamples) noexcept;
    static double divisionIndexToBeats(int idx, const MusicalContext& ctx) noexcept;

    SmoothedParamHandle* rateParam_ = nullptr;
    SmoothedParamHandle* depthParam_ = nullptr;
    SmoothedParamHandle* hpWetParam_ = nullptr;
    SmoothedParamHandle* feedbackParam_ = nullptr;
    SmoothedParamHandle* stereoPhaseParam_ = nullptr;

    // Chorus params
    SmoothedParamHandle* chorusDelayParam_ = nullptr;
    SmoothedParamHandle* widthParam_ = nullptr;
    SmoothedParamHandle* warmthParam_ = nullptr;

    // Flanger params
    SmoothedParamHandle* flangerDelayParam_ = nullptr;
    SmoothedParamHandle* dampParam_ = nullptr;

    // Phaser params
    SmoothedParamHandle* centerFreqParam_ = nullptr;
    SmoothedParamHandle* rangeParam_ = nullptr;

    double sampleRate_ = 44100.0;
    double lfoPhase_ = 0.0;

    // Pre-allocated stereo delay lines (zero audio-thread allocations)
    std::vector<float> delayLineL_;
    std::vector<float> delayLineR_;
    int delayMask_ = 0;
    int delayWritePos_ = 0;

    // Feedback state
    float fbStateL_ = 0.0f;
    float fbStateR_ = 0.0f;

    // Filters
    OnePoleFilter warmthFilterL_;
    OnePoleFilter warmthFilterR_;
    OnePoleFilter dampFilterL_;
    OnePoleFilter dampFilterR_;
    OnePoleFilter hpWetFilterL_;
    OnePoleFilter hpWetFilterR_;

    // Phaser all-pass chains
    std::array<AllPassStage, kMaxPhaserStages> phaserL_{};
    std::array<AllPassStage, kMaxPhaserStages> phaserR_{};

    // UI Telemetry atomics
    std::atomic<int> telMode_{0};
    std::atomic<float> telLfoL_{0.0f};
    std::atomic<float> telLfoR_{0.0f};
    std::atomic<float> telFeedback_{0.0f};
    std::atomic<float> telDepth_{0.55f};
    std::atomic<float> telDelayMs_{14.0f};
    std::atomic<float> telCenterFreq_{900.0f};
    std::atomic<float> telRange_{0.7f};
    std::atomic<int> telVoices_{4};
    std::atomic<int> telStages_{6};
    std::atomic<bool> telThroughZero_{false};
};

} // namespace angeldaw
