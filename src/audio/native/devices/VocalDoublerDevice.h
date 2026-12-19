#pragma once

#include "../NativeDeviceBase.h"
#include <vector>

namespace angeldaw {

/**
 * VocalDoublerDevice: Studio Micro-Shift / Stereo Vocal Doubler & Harmony Stacker.
 * Generates 2 pitch-detuned & micro-delayed stereo double voices (L/R) around the dry center,
 * with warm tone shaping for Travis Scott / Don Toliver / James Blake stacked hooks & ad-libs.
 */
class VocalDoublerDevice : public NativeDeviceBase {
public:
    VocalDoublerDevice();
    ~VocalDoublerDevice() override = default;

    std::string getDeviceId() const override { return "angeldaw.vocal_doubler"; }
    std::string getDeviceDisplayName() const override { return "Vocal Doubler"; }
    std::string getDeviceCategory() const override { return "Creative"; }
    juce::Colour getAccentColour() const override { return juce::Colour(0xFFF72585); }

    std::vector<FactoryPreset> getFactoryPresets() const override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

protected:
    void prepareNative(double sampleRate, int maxBlockSize) override;
    void processNativeBlock(juce::AudioBuffer<float>& buffer,
                            juce::MidiBuffer& midiMessages,
                            const MusicalContext& ctx) override;
    void resetNative() override;

private:
    SmoothedParamHandle* detuneSmooth_ = nullptr;
    SmoothedParamHandle* delayMsSmooth_ = nullptr;
    SmoothedParamHandle* widthSmooth_ = nullptr;
    SmoothedParamHandle* toneSmooth_ = nullptr;

    std::vector<float> bufL_;
    std::vector<float> bufR_;
    int writePos_ = 0;
    float pitchPhaseL_ = 0.0f;
    float pitchPhaseR_ = 0.37f;
    float lpL_ = 0.0f;
    float lpR_ = 0.0f;
};

} // namespace angeldaw
