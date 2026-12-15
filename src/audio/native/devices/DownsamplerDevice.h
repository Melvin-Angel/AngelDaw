#pragma once

#include "../NativeDeviceBase.h"

#include <cstdint>

namespace angeldaw {

/**
 * DownsamplerDevice ("angeldaw.downsampler")
 *
 * Lo-Fi sample-rate & bit-depth reducer with:
 * - Fractional Zero-Order Hold Sample Rate (200 Hz .. 44.1 kHz log) + Clock Jitter (0..100%)
 * - Optional Pre-Filter anti-aliasing LPF
 * - Continuous Bit Depth (1..24 bits) + Drive + TPDF Dither
 * - Post HP (20..2000 Hz) & Post LP (500..20000 Hz)
 * - Standard Mix & Output Gain via NativeDeviceBase (Mix = 0% is bit-exact dry)
 */
class DownsamplerDevice : public NativeDeviceBase {
public:
    DownsamplerDevice();
    ~DownsamplerDevice() override = default;

    std::string getDeviceId() const override { return "angeldaw.downsampler"; }
    std::string getDeviceDisplayName() const override { return "Downsampler"; }
    std::string getDeviceCategory() const override { return "Creative & Lo-Fi"; }
    juce::Colour getAccentColour() const override;

    std::vector<FactoryPreset> getFactoryPresets() const override;

protected:
    void prepareNative(double sampleRate, int maxBlockSize) override;
    void processNativeBlock(juce::AudioBuffer<float>& buffer,
                            juce::MidiBuffer& midiMessages,
                            const MusicalContext& ctx) override;
    void resetNative() override;

private:
    struct BiquadStereo {
        float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f;
        float a1 = 0.0f, a2 = 0.0f;
        float z1L = 0.0f, z2L = 0.0f;
        float z1R = 0.0f, z2R = 0.0f;
        float lastFreq = -1.0f;

        void reset() noexcept {
            z1L = z2L = 0.0f;
            z1R = z2R = 0.0f;
        }

        void setButterworth(double sampleRate, float freqHz, bool highPass) noexcept;

        void processStereo(float& l, float& r) noexcept {
            const float outL = b0 * l + z1L;
            z1L = b1 * l - a1 * outL + z2L;
            z2L = b2 * l - a2 * outL;
            l = outL;

            const float outR = b0 * r + z1R;
            z1R = b1 * r - a1 * outR + z2R;
            z2R = b2 * r - a2 * outR;
            r = outR;
        }
    };

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    // Fast lock-free xorshift32 PRNG returning uniform [-0.5f, 0.5f]
    float nextUniformSigned() noexcept {
        rngState_ ^= rngState_ << 13;
        rngState_ ^= rngState_ >> 17;
        rngState_ ^= rngState_ << 5;
        return static_cast<float>(static_cast<int32_t>(rngState_)) * 2.3283064365386963e-10f;
    }

    // ZOH state
    double zohPhase_ = 1.0;
    float heldL_ = 0.0f;
    float heldR_ = 0.0f;
    float prevPreL_ = 0.0f;
    float prevPreR_ = 0.0f;
    float jitterStepFactor_ = 1.0f;
    float jitterWalk_ = 0.0f;
    uint32_t rngState_ = 0x12345678u;

    // Auto-silence dither gate, 1st-order ADAA Drive, and 15 Hz DC blocker state
    float ditherEnv_ = 0.0f;
    float adaaPrevUL_ = 0.0f;
    float adaaPrevUR_ = 0.0f;
    float adaaPrevF1L_ = 0.0f;
    float adaaPrevF1R_ = 0.0f;
    float dcPrevInL_ = 0.0f;
    float dcPrevInR_ = 0.0f;
    float dcPrevOutL_ = 0.0f;
    float dcPrevOutR_ = 0.0f;

    // Filters
    BiquadStereo preLpf_;
    BiquadStereo reconLpf_;
    BiquadStereo postHpf_;
    BiquadStereo postLpf_;

    // Smoothed parameters
    SmoothedParamHandle* sampleRateParam_ = nullptr;
    SmoothedParamHandle* jitterParam_     = nullptr;
    SmoothedParamHandle* bitDepthParam_   = nullptr;
    SmoothedParamHandle* driveParam_      = nullptr;
    SmoothedParamHandle* postHpParam_     = nullptr;
    SmoothedParamHandle* postLpParam_     = nullptr;
};

} // namespace angeldaw
