#pragma once

#include "../NativeDeviceBase.h"

#include <array>
#include <atomic>
#include <string>
#include <vector>

namespace angeldaw {

/**
 * Formant & Vowel Morph ("Formant Morph"):
 * 3-band parallel resonant formant filter bank (F1/F2/F3) that smoothly morphs
 * across vowels A -> E -> I -> O -> U, with Formant Shift, Resonance, Drive,
 * Stereo Spread, and built-in LFO / Envelope Follower modulation.
 */
class FormantMorphDevice : public NativeDeviceBase {
public:
    FormantMorphDevice();
    ~FormantMorphDevice() override = default;

    std::string getDeviceId() const override { return "angeldaw.formant_morph"; }
    std::string getDeviceDisplayName() const override { return "Formant Morph"; }
    std::string getDeviceCategory() const override { return "Creative"; }
    juce::Colour getAccentColour() const override { return juce::Colour(0xff9B6BFF); }

    std::vector<FactoryPreset> getFactoryPresets() const override;

protected:
    void prepareNative(double sampleRate, int maxBlockSize) override;
    void processNativeBlock(juce::AudioBuffer<float>& buffer,
                            juce::MidiBuffer& midiMessages,
                            const MusicalContext& ctx) override;
    void resetNative() override;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    struct BandpassBiquad {
        float b0 = 0.0f, b1 = 0.0f, b2 = 0.0f;
        float a1 = 0.0f, a2 = 0.0f;
        float z1 = 0.0f, z2 = 0.0f;

        void reset() noexcept { z1 = z2 = 0.0f; }
        void setBandPass(double sr, float freqHz, float q) noexcept;
        float process(float x) noexcept {
            const float y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
    };

    SmoothedParamHandle* vowelMorph_ = nullptr;
    SmoothedParamHandle* formantShift_ = nullptr;
    SmoothedParamHandle* resonance_ = nullptr;
    SmoothedParamHandle* driveDb_ = nullptr;
    SmoothedParamHandle* spread_ = nullptr;
    SmoothedParamHandle* lfoRateHz_ = nullptr;
    SmoothedParamHandle* lfoDepth_ = nullptr;
    SmoothedParamHandle* envDepth_ = nullptr;

    std::array<BandpassBiquad, 3> filtersL_{};
    std::array<BandpassBiquad, 3> filtersR_{};
    double sampleRate_ = 44100.0;
    double lfoPhase_ = 0.0;
    float envFollower_ = 0.0f;
    int coeffUpdateCounter_ = 0;
};

} // namespace angeldaw
