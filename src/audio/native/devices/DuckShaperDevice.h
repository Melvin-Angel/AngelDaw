#pragma once

#include "../NativeDeviceBase.h"

namespace angeldaw {

/**
 * DuckShaperDevice: Tempo-synced Volume & Filter Curve Shaper (Kickstart / ShaperBox style).
 * Zero-routing sidechain ducking, rhythmic gating, reverse swells, and filtered pad pulses
 * locked directly to project BPM and playhead phase.
 */
class DuckShaperDevice : public NativeDeviceBase {
public:
    DuckShaperDevice();
    ~DuckShaperDevice() override = default;

    std::string getDeviceId() const override { return "angeldaw.duck_shaper"; }
    std::string getDeviceDisplayName() const override { return "Duck Shaper"; }
    std::string getDeviceCategory() const override { return "Modulation"; }
    juce::Colour getAccentColour() const override { return juce::Colour(0xFF06D6A0); }

    std::vector<FactoryPreset> getFactoryPresets() const override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

protected:
    void prepareNative(double sampleRate, int maxBlockSize) override;
    void processNativeBlock(juce::AudioBuffer<float>& buffer,
                            juce::MidiBuffer& midiMessages,
                            const MusicalContext& ctx) override;
    void resetNative() override;

private:
    static float evaluateCurve(int shapeIdx, float phase01, float tension) noexcept;

    SmoothedParamHandle* depthSmooth_ = nullptr;
    SmoothedParamHandle* tensionSmooth_ = nullptr;
    SmoothedParamHandle* phaseOffSmooth_ = nullptr;
    SmoothedParamHandle* smoothMsSmooth_ = nullptr;
    std::atomic<float>* rateDivParam_ = nullptr;
    std::atomic<float>* shapeParam_ = nullptr;
    std::atomic<float>* targetParam_ = nullptr;

    double freePhase_ = 0.0;
    float envSmooth_ = 1.0f;
    float lpL_ = 0.0f;
    float lpR_ = 0.0f;
};

} // namespace angeldaw
