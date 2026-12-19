#pragma once

#include "../NativeDeviceBase.h"

namespace angeldaw {

/**
 * TransientShaperDevice: Dual-envelope differential transient designer (SPL / Smack Attack style).
 * Shapes Attack (-100%..+100%) and Sustain (-100%..+100%) with selectable detector speed
 * and optional transparent soft-clipper for punchy drums, 808s, plucks, and loops.
 */
class TransientShaperDevice : public NativeDeviceBase {
public:
    TransientShaperDevice();
    ~TransientShaperDevice() override = default;

    std::string getDeviceId() const override { return "angeldaw.transient_shaper"; }
    std::string getDeviceDisplayName() const override { return "Transient Shaper"; }
    std::string getDeviceCategory() const override { return "Dynamics"; }
    juce::Colour getAccentColour() const override { return juce::Colour(0xFFE07A5F); }

    std::vector<FactoryPreset> getFactoryPresets() const override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

protected:
    void prepareNative(double sampleRate, int maxBlockSize) override;
    void processNativeBlock(juce::AudioBuffer<float>& buffer,
                            juce::MidiBuffer& midiMessages,
                            const MusicalContext& ctx) override;
    void resetNative() override;

private:
    SmoothedParamHandle* attackSmooth_ = nullptr;
    SmoothedParamHandle* sustainSmooth_ = nullptr;
    SmoothedParamHandle* speedSmooth_ = nullptr;
    std::atomic<float>* softClipParam_ = nullptr;

    float fastEnv_ = 0.0f;
    float slowEnv_ = 0.0f;
    float sustainEnv_ = 0.0f;
    float gainSmooth_ = 1.0f;
};

} // namespace angeldaw
