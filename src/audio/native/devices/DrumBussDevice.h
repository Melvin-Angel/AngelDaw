#pragma once

#include "../NativeDeviceBase.h"

#include <array>
#include <atomic>

namespace angeldaw {

/**
 * Analog Drum Buss processor (always 2x oversampled):
 * - Drive (0..100%) with Soft / Medium / Hard saturation curves
 * - Crunch (0..100% mid-high 600 Hz..8 kHz saturation) + Damp (500 Hz..20 kHz 12 dB LP)
 * - Dual-envelope Transients shaper (Attack, Sustain, Transient Gain)
 * - Project-Key-Tuned Sub "Boom" self-resonating low-end exciter
 */
class DrumBussDevice : public NativeDeviceBase {
public:
    enum class DriveType : int {
        Soft = 0,
        Medium = 1,
        Hard = 2
    };

    enum class BoomOctave : int {
        Sub = 0, // 30 - 60 Hz
        Low = 1  // 60 - 120 Hz
    };

    DrumBussDevice();
    ~DrumBussDevice() override = default;

    std::string getDeviceId() const override { return "angeldaw.drum_buss"; }
    std::string getDeviceDisplayName() const override { return "Drum Buss"; }
    std::string getDeviceCategory() const override { return "Distortion"; }
    juce::Colour getAccentColour() const override;

    std::vector<FactoryPreset> getFactoryPresets() const override;

    // Lock-free telemetry for UI Boom badge
    float getActiveBoomFreqHz() const noexcept { return activeBoomFreqHz_.load(std::memory_order_relaxed); }
    int getActiveBoomKeyMidi() const noexcept { return activeBoomKeyMidi_.load(std::memory_order_relaxed); }

    static float computeProjectKeyFreqHz(int projectKeyRootMidi, BoomOctave octave) noexcept;

protected:
    void prepareNative(double sampleRate, int maxBlockSize) override;
    void processNativeBlock(juce::AudioBuffer<float>& buffer,
                            juce::MidiBuffer& midiMessages,
                            const MusicalContext& ctx) override;
    void resetNative() override;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    // Per-channel state for Crunch bandpass (1-pole HP 600 Hz + 1-pole LP 8 kHz)
    std::array<float, 2> crunchHpState_{};
    std::array<float, 2> crunchLpState_{};

    // Per-channel 1st-order ADAA state for Hard Drive + 18 Hz DC blocker after Drive/Crunch
    std::array<float, 2> hardPrevX_{};
    std::array<float, 2> hardPrevAD_{};
    std::array<float, 2> dcPrevIn_{};
    std::array<float, 2> dcPrevOut_{};

    // Per-channel state for 12 dB TPT LP Damp filter
    struct DampStage {
        float ic1eq = 0.0f;
        float ic2eq = 0.0f;
        void reset() noexcept { ic1eq = 0.0f; ic2eq = 0.0f; }
    };
    std::array<DampStage, 2> dampStage_{};

    // Dual-envelope transient shaper state (per channel)
    std::array<float, 2> fastEnv_{};
    std::array<float, 2> slowEnv_{};

    // Self-resonating Boom exciter state (mono sub)
    float boomPreLpState_ = 0.0f;
    float boomResIc1_ = 0.0f;
    float boomResIc2_ = 0.0f;

    SmoothedParamHandle* driveParam_ = nullptr;
    SmoothedParamHandle* crunchParam_ = nullptr;
    SmoothedParamHandle* dampParam_ = nullptr;
    SmoothedParamHandle* transientsParam_ = nullptr;
    SmoothedParamHandle* boomLevelParam_ = nullptr;

    std::atomic<float> activeBoomFreqHz_{50.0f};
    std::atomic<int> activeBoomKeyMidi_{0};
};

} // namespace angeldaw
