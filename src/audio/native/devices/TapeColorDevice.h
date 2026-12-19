#pragma once

#include "../NativeDeviceBase.h"
#include <cstdint>
#include <vector>

namespace angeldaw {

/**
 * TapeColorDevice: RC-20-inspired vintage tape & lo-fi color machine.
 * Combines dual-LFO wow/flutter pitch wobble, asymmetric magnetic tape saturation,
 * subtle vinyl/tape noise bed, and vintage head HF rolloff.
 */
class TapeColorDevice : public NativeDeviceBase {
public:
    TapeColorDevice();
    ~TapeColorDevice() override = default;

    std::string getDeviceId() const override { return "angeldaw.tape_color"; }
    std::string getDeviceDisplayName() const override { return "Tape Color"; }
    std::string getDeviceCategory() const override { return "Creative"; }
    juce::Colour getAccentColour() const override { return juce::Colour(0xFFF4A261); }

    std::vector<FactoryPreset> getFactoryPresets() const override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

protected:
    void prepareNative(double sampleRate, int maxBlockSize) override;
    void processNativeBlock(juce::AudioBuffer<float>& buffer,
                            juce::MidiBuffer& midiMessages,
                            const MusicalContext& ctx) override;
    void resetNative() override;

private:
    SmoothedParamHandle* wobbleSmooth_ = nullptr;
    SmoothedParamHandle* driveSmooth_ = nullptr;
    SmoothedParamHandle* noiseSmooth_ = nullptr;
    SmoothedParamHandle* toneSmooth_ = nullptr;

    std::vector<float> delayL_;
    std::vector<float> delayR_;
    int writePos_ = 0;
    float wowPhase_ = 0.0f;
    float flutterPhase_ = 0.0f;
    float lpL_ = 0.0f;
    float lpR_ = 0.0f;
    float noiseLp_ = 0.0f;
    uint32_t rngState_ = 0x9E3779B9u;
};

} // namespace angeldaw
