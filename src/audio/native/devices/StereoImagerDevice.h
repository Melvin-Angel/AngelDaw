#pragma once

#include "../NativeDeviceBase.h"
#include <vector>

namespace angeldaw {

/**
 * StereoImagerDevice: Frequency-split Stereo Imager & Mono-Bass utility.
 * Collapses low frequencies below the crossover to mono while widening highs
 * with Mid/Side width and optional Haas micro-delay.
 */
class StereoImagerDevice : public NativeDeviceBase {
public:
    StereoImagerDevice();
    ~StereoImagerDevice() override = default;

    std::string getDeviceId() const override { return "angeldaw.stereo_imager"; }
    std::string getDeviceDisplayName() const override { return "Stereo Imager"; }
    std::string getDeviceCategory() const override { return "Utility"; }
    juce::Colour getAccentColour() const override { return juce::Colour(0xFF56CFE1); }

    std::vector<FactoryPreset> getFactoryPresets() const override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

protected:
    void prepareNative(double sampleRate, int maxBlockSize) override;
    void processNativeBlock(juce::AudioBuffer<float>& buffer,
                            juce::MidiBuffer& midiMessages,
                            const MusicalContext& ctx) override;
    void resetNative() override;

private:
    SmoothedParamHandle* widthSmooth_ = nullptr;
    SmoothedParamHandle* monoFreqSmooth_ = nullptr;
    SmoothedParamHandle* haasSmooth_ = nullptr;
    SmoothedParamHandle* balanceSmooth_ = nullptr;

    float lpL_ = 0.0f;
    float lpR_ = 0.0f;
    std::vector<float> haasBufR_;
    int haasWritePos_ = 0;
};

} // namespace angeldaw
