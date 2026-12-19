#pragma once

#include "../NativeDeviceBase.h"
#include <array>
#include <cstdint>
#include <vector>

namespace angeldaw {

/**
 * GranularCloudDevice: 8-grain stereo granular texture & pitch-cloud processor
 * (Portal / Crystallizer / Microcosm inspired). Supports pitch-shifted grains (-12..+12 st),
 * reverse grain probability, time spray, stereo scatter, and soft-limited feedback.
 */
class GranularCloudDevice : public NativeDeviceBase {
public:
    GranularCloudDevice();
    ~GranularCloudDevice() override = default;

    std::string getDeviceId() const override { return "angeldaw.granular_cloud"; }
    std::string getDeviceDisplayName() const override { return "Granular Cloud"; }
    std::string getDeviceCategory() const override { return "Creative"; }
    juce::Colour getAccentColour() const override { return juce::Colour(0xFF9B5DE5); }

    std::vector<FactoryPreset> getFactoryPresets() const override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

protected:
    void prepareNative(double sampleRate, int maxBlockSize) override;
    void processNativeBlock(juce::AudioBuffer<float>& buffer,
                            juce::MidiBuffer& midiMessages,
                            const MusicalContext& ctx) override;
    void resetNative() override;

private:
    struct Grain {
        bool active = false;
        double readPos = 0.0;
        double rate = 1.0;
        int age = 0;
        int length = 2048;
        float panL = 0.707f;
        float panR = 0.707f;
    };

    static constexpr int kMaxGrains = 8;

    float nextRand01() noexcept {
        rngState_ = rngState_ * 1664525u + 1013904223u;
        return static_cast<float>(rngState_ & 0x00FFFFFFu) / 16777216.0f;
    }

    SmoothedParamHandle* sizeMsSmooth_ = nullptr;
    SmoothedParamHandle* densitySmooth_ = nullptr;
    SmoothedParamHandle* pitchSmooth_ = nullptr;
    SmoothedParamHandle* reverseSmooth_ = nullptr;
    SmoothedParamHandle* spraySmooth_ = nullptr;
    SmoothedParamHandle* feedbackSmooth_ = nullptr;

    std::vector<float> bufL_;
    std::vector<float> bufR_;
    int writePos_ = 0;
    int spawnCountdown_ = 0;
    std::array<Grain, kMaxGrains> grains_{};
    uint32_t rngState_ = 0x517CC1B7u;
};

} // namespace angeldaw
