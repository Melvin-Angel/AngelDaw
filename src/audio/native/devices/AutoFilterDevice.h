#pragma once

#include "../NativeDeviceBase.h"

#include <array>
#include <atomic>
#include <cstdint>

namespace angeldaw {

/**
 * Zero-Delay Feedback (ZDF) TPT Multimode Auto Filter with:
 * - LP 12dB, LP 24dB, HP 12dB, HP 24dB, BP 12dB, Notch
 * - Pre/inter-stage Analog Drive (0..+24 dB) with optional 2x oversampling
 * - Tempo-synced or free stereo LFO (Sine, Triangle, Saw, Square, S&H)
 * - Bipolar Envelope Follower with Attack/Release and External Sidechain toggle
 */
class AutoFilterDevice : public NativeDeviceBase {
public:
    enum class FilterType : int {
        LP12 = 0,
        LP24 = 1,
        HP12 = 2,
        HP24 = 3,
        BP12 = 4,
        Notch = 5
    };

    enum class LfoShape : int {
        Sine = 0,
        Triangle = 1,
        Saw = 2,
        Square = 3,
        SampleAndHold = 4
    };

    AutoFilterDevice();
    ~AutoFilterDevice() override = default;

    std::string getDeviceId() const override { return "angeldaw.auto_filter"; }
    std::string getDeviceDisplayName() const override { return "Auto Filter"; }
    std::string getDeviceCategory() const override { return "EQ & Filter"; }
    juce::Colour getAccentColour() const override;

    std::vector<FactoryPreset> getFactoryPresets() const override;

    // Lock-free telemetry for UI ghost halo
    float getModulatedCutoffL() const noexcept { return modCutoffL_.load(std::memory_order_relaxed); }
    float getModulatedCutoffR() const noexcept { return modCutoffR_.load(std::memory_order_relaxed); }

    // Magnitude response helper for UI curve drawing (thread-safe, pure math)
    static float computeFilterMagnitudeDb(FilterType type, float freqHz, float cutoffHz,
                                          float resonancePct, double sampleRate) noexcept;

protected:
    void prepareNative(double sampleRate, int maxBlockSize) override;
    void processNativeBlock(juce::AudioBuffer<float>& buffer,
                            juce::MidiBuffer& midiMessages,
                            const MusicalContext& ctx) override;
    void resetNative() override;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    struct TptSvfStage {
        float ic1eq = 0.0f;
        float ic2eq = 0.0f;

        void reset() noexcept {
            ic1eq = 0.0f;
            ic2eq = 0.0f;
        }
    };

    float evalLfo(LfoShape shape, float phase01, bool isRightChannel) noexcept;

    std::array<TptSvfStage, 2> stage1_{}; // [ch]
    std::array<TptSvfStage, 2> stage2_{}; // [ch] for 24dB modes

    double lastSampleRate_ = 44100.0;
    float lfoPhase_ = 0.0f;
    float prevLfoPhaseL_ = 0.0f;
    float prevLfoPhaseR_ = 0.0f;
    float shValueL_ = 0.0f;
    float shValueR_ = 0.0f;
    uint32_t rngState_ = 0x12345678u;

    float envState_ = 0.0f;

    SmoothedParamHandle* cutoffParam_ = nullptr;
    SmoothedParamHandle* resonanceParam_ = nullptr;
    SmoothedParamHandle* driveParam_ = nullptr;
    SmoothedParamHandle* lfoDepthParam_ = nullptr;
    SmoothedParamHandle* envAmountParam_ = nullptr;

    std::atomic<float> modCutoffL_{1200.0f};
    std::atomic<float> modCutoffR_{1200.0f};
};

} // namespace angeldaw
