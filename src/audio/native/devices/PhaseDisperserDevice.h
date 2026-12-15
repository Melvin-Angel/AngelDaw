#pragma once

#include "../NativeDeviceBase.h"

#include <array>
#include <atomic>
#include <string>
#include <vector>

namespace angeldaw {

/**
 * Phase Disperser & Comb ("Phase Disperser"):
 * Creative sound-shaping & morphing processor combining:
 * 1. 16-stage cascaded 2nd-order All-Pass Phase Disperser (liquid/laser transients & bass weight)
 * 2. Tuned Comb / Metallic Resonator (stereo detuned delay with damping & safe feedback)
 * 3. Ring Modulator / Harmonic Morph stage
 */
class PhaseDisperserDevice : public NativeDeviceBase {
public:
    static constexpr int kMaxAllPassStages = 16;

    PhaseDisperserDevice();
    ~PhaseDisperserDevice() override = default;

    std::string getDeviceId() const override { return "angeldaw.phase_disperser"; }
    std::string getDeviceDisplayName() const override { return "Phase Disperser"; }
    std::string getDeviceCategory() const override { return "Creative"; }
    juce::Colour getAccentColour() const override { return juce::Colour(0xff2EC4B6); }

    std::vector<FactoryPreset> getFactoryPresets() const override;

protected:
    void prepareNative(double sampleRate, int maxBlockSize) override;
    void processNativeBlock(juce::AudioBuffer<float>& buffer,
                            juce::MidiBuffer& midiMessages,
                            const MusicalContext& ctx) override;
    void resetNative() override;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    struct AllPassBiquad {
        float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f;
        float a1 = 0.0f, a2 = 0.0f;
        float z1 = 0.0f, z2 = 0.0f;

        void reset() noexcept { z1 = z2 = 0.0f; }
        void setAllPass(double sr, float freqHz, float q) noexcept;
        float process(float x) noexcept {
            const float y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
    };

    SmoothedParamHandle* dispFreqHz_ = nullptr;
    SmoothedParamHandle* dispPinch_ = nullptr;
    std::atomic<float>* dispStages_ = nullptr;

    SmoothedParamHandle* combMix_ = nullptr;
    SmoothedParamHandle* combFreqHz_ = nullptr;
    SmoothedParamHandle* combFeedback_ = nullptr;
    SmoothedParamHandle* combDampHz_ = nullptr;

    SmoothedParamHandle* ringMix_ = nullptr;
    SmoothedParamHandle* ringFreqHz_ = nullptr;

    std::array<AllPassBiquad, kMaxAllPassStages> apL_{};
    std::array<AllPassBiquad, kMaxAllPassStages> apR_{};

    std::vector<float> combBufL_;
    std::vector<float> combBufR_;
    int combMask_ = 0;
    int combWritePos_ = 0;
    float combLpL_ = 0.0f;
    float combLpR_ = 0.0f;

    double sampleRate_ = 44100.0;
    double ringPhase_ = 0.0;
    int coeffCounter_ = 0;
};

} // namespace angeldaw
