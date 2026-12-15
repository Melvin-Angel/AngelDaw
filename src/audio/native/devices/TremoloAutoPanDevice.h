#pragma once

#include "../NativeDeviceBase.h"

#include <array>
#include <atomic>
#include <cstdint>

namespace angeldaw {

/**
 * Unified L/R LFO amplitude & auto-pan modulator.
 * - Synced or Free-running LFO (0.05..20 Hz / 1/32..2 Bar)
 * - 6 Waveforms (Sine, Tri, SawUp, SawDown, Square, Random S&H)
 * - Shape warp, anti-click Smooth, Phase offset (0° = Tremolo, 180° = Auto-Pan)
 * - Amount, Offset, Invert, and < 120 Hz LR2 Bass Mono Safe crossover
 */
class TremoloAutoPanDevice final : public NativeDeviceBase {
public:
    TremoloAutoPanDevice();
    ~TremoloAutoPanDevice() override = default;

    std::string getDeviceId() const override { return "angeldaw.tremolo_autopan"; }
    std::string getDeviceDisplayName() const override { return "Tremolo / Auto-Pan"; }
    std::string getDeviceCategory() const override { return "Modulation"; }
    juce::Colour getAccentColour() const override { return juce::Colour(0xff4EA8A1); } // Palette::accentTeal

    std::vector<FactoryPreset> getFactoryPresets() const override;

    // Lock-free telemetry for UI dual-channel L/R modulation curve
    static constexpr int kModHistorySize = 128;
    int copyModHistory(float* dstL, float* dstR, int maxCount) const noexcept;
    float getCurrentGainL() const noexcept { return currentGainL_.load(std::memory_order_relaxed); }
    float getCurrentGainR() const noexcept { return currentGainR_.load(std::memory_order_relaxed); }

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

protected:
    void prepareNative(double sampleRate, int maxBlockSize) override;
    void processNativeBlock(juce::AudioBuffer<float>& buffer,
                            juce::MidiBuffer& midiMessages,
                            const MusicalContext& ctx) override;
    void resetNative() override;

private:
    struct LR2Crossover {
        // 2nd-order Linkwitz-Riley (cascaded 1st-order Butterworths, Q = 0.5)
        // LP(s) = w0^2 / (s+w0)^2, HP_inv(s) = -s^2 / (s+w0)^2 => LP + HP_inv = allpass
        float b0L = 0.0f, b1L = 0.0f, b2L = 0.0f, a1L = 0.0f, a2L = 0.0f;
        float b0H = 0.0f, b1H = 0.0f, b2H = 0.0f;
        float z1L[2]{}, z2L[2]{};
        float z1H[2]{}, z2H[2]{};

        void prepare(double sampleRate, float cutoffHz) noexcept;
        void reset() noexcept;
        void process(int ch, float in, float& outLow, float& outHigh) noexcept;
    };

    static float evaluateWaveform(int waveformIdx, float phase01, float shape01,
                                  float randCurrent, float randPrev) noexcept;
    static double divisionIndexToBeats(int idx, const MusicalContext& ctx) noexcept;

    SmoothedParamHandle* rateParam_ = nullptr;
    SmoothedParamHandle* shapeParam_ = nullptr;
    SmoothedParamHandle* smoothParam_ = nullptr;
    SmoothedParamHandle* phaseParam_ = nullptr;
    SmoothedParamHandle* amountParam_ = nullptr;
    SmoothedParamHandle* offsetParam_ = nullptr;
    SmoothedParamHandle* mixParam_ = nullptr;
    SmoothedParamHandle* outputGainParam_ = nullptr;

    double sampleRate_ = 44100.0;
    double lfoPhase_ = 0.0;
    float smoothedLfoL_ = 1.0f;
    float smoothedLfoR_ = 1.0f;
    bool wasPlaying_ = false;
    int jumpSlewSamples_ = 0;

    // Sample & Hold state
    uint32_t rngState_ = 0x12345678u;
    float randCurrentL_ = 0.5f;
    float randPrevL_ = 0.5f;
    float randCurrentR_ = 0.5f;
    float randPrevR_ = 0.5f;
    double prevPhaseL_ = 0.0;
    double prevPhaseR_ = 0.0;

    LR2Crossover bassCrossover_;

    // Telemetry for UI
    std::array<float, kModHistorySize> modHistL_{};
    std::array<float, kModHistorySize> modHistR_{};
    std::atomic<int> modHistWritePos_{0};
    int telemetryDecimCounter_ = 0;
    std::atomic<float> currentGainL_{1.0f};
    std::atomic<float> currentGainR_{1.0f};
};

} // namespace angeldaw
