#pragma once

#include "../NativeDeviceBase.h"

namespace angeldaw {

/**
 * DeEsserDevice: Split-band vocal sibilance controller (4..12 kHz).
 * Uses a clean bandpass sidechain detector + dynamic high-shelf attenuation
 * with Listen (sibilance solo) mode and 4 instant vocal presets.
 */
class DeEsserDevice : public NativeDeviceBase {
public:
    DeEsserDevice();
    ~DeEsserDevice() override = default;

    std::string getDeviceId() const override { return "angeldaw.de_esser"; }
    std::string getDeviceDisplayName() const override { return "De-Esser"; }
    std::string getDeviceCategory() const override { return "Dynamics"; }
    juce::Colour getAccentColour() const override { return juce::Colour(0xFF4CC9F0); }

    std::vector<FactoryPreset> getFactoryPresets() const override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

protected:
    void prepareNative(double sampleRate, int maxBlockSize) override;
    void processNativeBlock(juce::AudioBuffer<float>& buffer,
                            juce::MidiBuffer& midiMessages,
                            const MusicalContext& ctx) override;
    void resetNative() override;

private:
    struct SvfChannel {
        float ic1eq = 0.0f;
        float ic2eq = 0.0f;
        void reset() noexcept { ic1eq = 0.0f; ic2eq = 0.0f; }
        void process(float v0, float g, float k, float& lp, float& bp, float& hp) noexcept {
            const float a1 = 1.0f / (1.0f + g * (g + k));
            const float a2 = g * a1;
            const float a3 = g * a2;
            const float v3 = v0 - ic2eq;
            const float v1 = a1 * ic1eq + a2 * v3;
            const float v2 = ic2eq + a2 * ic1eq + a3 * v3;
            ic1eq = 2.0f * v1 - ic1eq;
            ic2eq = 2.0f * v2 - ic2eq;
            lp = v2;
            bp = v1;
            hp = v0 - k * v1 - v2;
        }
    };

    SmoothedParamHandle* threshSmooth_ = nullptr;
    SmoothedParamHandle* rangeSmooth_ = nullptr;
    SmoothedParamHandle* freqSmooth_ = nullptr;
    SmoothedParamHandle* qSmooth_ = nullptr;
    std::atomic<float>* listenParam_ = nullptr;

    SvfChannel detSvfL_;
    SvfChannel detSvfR_;
    SvfChannel splitSvfL_;
    SvfChannel splitSvfR_;
    float env_ = 0.0f;
    float gainSmooth_ = 1.0f;
};

} // namespace angeldaw
