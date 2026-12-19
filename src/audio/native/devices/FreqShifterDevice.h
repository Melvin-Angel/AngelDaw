#pragma once

#include "../NativeDeviceBase.h"
#include <array>

namespace angeldaw {

/**
 * FreqShifterDevice: Hilbert-transform single-sideband Frequency Shifter & Ring Modulator
 * (Bode / Ableton Frequency Shifter style). Great for barberpole stereo detuning,
 * metallic/inharmonic sound design, and cyberpunk/dystopian textures.
 */
class FreqShifterDevice : public NativeDeviceBase {
public:
    FreqShifterDevice();
    ~FreqShifterDevice() override = default;

    std::string getDeviceId() const override { return "angeldaw.freq_shifter"; }
    std::string getDeviceDisplayName() const override { return "Freq Shifter"; }
    std::string getDeviceCategory() const override { return "Creative"; }
    juce::Colour getAccentColour() const override { return juce::Colour(0xFF00BBF9); }

    std::vector<FactoryPreset> getFactoryPresets() const override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

protected:
    void prepareNative(double sampleRate, int maxBlockSize) override;
    void processNativeBlock(juce::AudioBuffer<float>& buffer,
                            juce::MidiBuffer& midiMessages,
                            const MusicalContext& ctx) override;
    void resetNative() override;

private:
    struct Allpass1 {
        float x1 = 0.0f;
        float y1 = 0.0f;
        float process(float x, float a) noexcept {
            const float y = a * (x - y1) + x1;
            x1 = x;
            y1 = y;
            return y;
        }
        void reset() noexcept { x1 = 0.0f; y1 = 0.0f; }
    };

    struct HilbertPair {
        std::array<Allpass1, 4> apI{};
        std::array<Allpass1, 4> apQ{};
        float z1 = 0.0f;
        void reset() noexcept {
            for (auto& a : apI) a.reset();
            for (auto& a : apQ) a.reset();
            z1 = 0.0f;
        }
        void process(float x, float& outI, float& outQ) noexcept {
            static constexpr float kA[4] = { 0.6923878f, 0.9360654322959f, 0.9882295226860f, 0.9987488452737f };
            static constexpr float kB[4] = { 0.4021921162426f, 0.8561710882420f, 0.9722909545651f, 0.9952884791278f };
            float iVal = x;
            float qVal = x;
            for (int k = 0; k < 4; ++k) {
                iVal = apI[static_cast<size_t>(k)].process(iVal, kA[k]);
                qVal = apQ[static_cast<size_t>(k)].process(qVal, kB[k]);
            }
            outI = z1;
            z1 = iVal;
            outQ = qVal;
        }
    };

    SmoothedParamHandle* shiftHzSmooth_ = nullptr;
    SmoothedParamHandle* fineHzSmooth_ = nullptr;
    SmoothedParamHandle* spreadSmooth_ = nullptr;
    SmoothedParamHandle* lfoRateSmooth_ = nullptr;
    SmoothedParamHandle* lfoDepthSmooth_ = nullptr;
    std::atomic<float>* ringModParam_ = nullptr;

    HilbertPair hilbertL_;
    HilbertPair hilbertR_;
    double oscPhaseL_ = 0.0;
    double oscPhaseR_ = 0.0;
    double lfoPhase_ = 0.0;
};

} // namespace angeldaw
