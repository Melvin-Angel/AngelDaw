#pragma once

#include "../NativeDeviceBase.h"

#include <array>
#include <atomic>
#include <vector>

namespace angeldaw {

/**
 * Multi-topology compressor (VCA / FET / Opto) with external sidechain,
 * sidechain HPF, lookahead, auto-gain, and parallel mix.
 */
class MultiCompDevice : public NativeDeviceBase {
public:
    enum class Topology : int {
        VCA = 0,
        FET = 1,
        Opto = 2,
        Electro = 3
    };

    MultiCompDevice();
    ~MultiCompDevice() override = default;

    std::string getDeviceId() const override { return "angeldaw.multi_comp"; }
    std::string getDeviceDisplayName() const override { return "Multi Comp"; }
    std::string getDeviceCategory() const override { return "Dynamics"; }
    juce::Colour getAccentColour() const override { return juce::Colour(0xffE09F3E); } // Palette::accentAmber

    std::vector<FactoryPreset> getFactoryPresets() const override;

    // Lock-free telemetry for UI
    float getCurrentGrDb() const noexcept { return currentGrDb_.load(std::memory_order_relaxed); }
    float getDetectorLevelDb() const noexcept { return detectorDb_.load(std::memory_order_relaxed); }

protected:
    void prepareNative(double sampleRate, int maxBlockSize) override;
    void processNativeBlock(juce::AudioBuffer<float>& buffer,
                            juce::MidiBuffer& midiMessages,
                            const MusicalContext& ctx) override;
    void resetNative() override;

private:
    struct BiquadFilter {
        float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f;
        float a1 = 0.0f, a2 = 0.0f;
        float z1 = 0.0f, z2 = 0.0f;

        void reset() noexcept { z1 = 0.0f; z2 = 0.0f; }

        void setHighpass(double sampleRate, float freqHz) noexcept {
            const double fs = std::max(8000.0, sampleRate);
            const double f = std::clamp(static_cast<double>(freqHz), 15.0, fs * 0.45);
            const double w0 = 2.0 * 3.14159265358979323846 * f / fs;
            const double cosW0 = std::cos(w0);
            const double sinW0 = std::sin(w0);
            const double alpha = sinW0 / (2.0 * 0.7071067811865476); // Butterworth Q

            const double a0 = 1.0 + alpha;
            const double invA0 = 1.0 / a0;
            b0 = static_cast<float>(((1.0 + cosW0) * 0.5) * invA0);
            b1 = static_cast<float>(-(1.0 + cosW0) * invA0);
            b2 = b0;
            a1 = static_cast<float>((-2.0 * cosW0) * invA0);
            a2 = static_cast<float>((1.0 - alpha) * invA0);
        }

        float process(float x) noexcept {
            const float y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
    };

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    static float computeGainReductionDb(float envDb, float threshDb, float ratio, float kneeDb) noexcept;

    // Smoothed parameter handles
    SmoothedParamHandle* threshParam_ = nullptr;
    SmoothedParamHandle* ratioParam_ = nullptr;
    SmoothedParamHandle* attackParam_ = nullptr;
    SmoothedParamHandle* releaseParam_ = nullptr;
    SmoothedParamHandle* kneeParam_ = nullptr;
    SmoothedParamHandle* makeupParam_ = nullptr;
    SmoothedParamHandle* gateThreshParam_ = nullptr;

    // Pre-allocated lookahead delay line (up to 5 ms + margin)
    std::vector<float> lookaheadL_;
    std::vector<float> lookaheadR_;
    int lookaheadCap_ = 0;
    int lookaheadWritePos_ = 0;
    int lastLookaheadSamples_ = -1;
    float smoothedLookaheadSamples_ = 0.0f;

    // Sidechain HPF (stereo)
    BiquadFilter scHpfL_;
    BiquadFilter scHpfR_;
    float lastScHpfHz_ = -1.0f;

    // Detector states
    float envFast_ = 0.0f;
    float envSlow_ = 0.0f;
    float vcaRmsSq_ = 0.0f;
    float optoGrFastDb_ = 0.0f;
    float optoGrSlowDb_ = 0.0f;
    float electroGrDb_ = 0.0f;
    float gateEnv_ = 0.0f;
    float gateGainSmoothed_ = 1.0f;
    float arcActivity_ = 0.0f;
    float lastCompGain_ = 1.0f;

    // Per-channel 1st-order ADAA state for FET / Opto tanh saturation
    struct AdaaTanhState {
        float prevX = 0.0f;
        float prevAD = 0.0f;
        void reset() noexcept { prevX = prevAD = 0.0f; }
    };
    std::array<AdaaTanhState, 2> satAdaa_{};

    std::atomic<float> currentGrDb_{0.0f};
    std::atomic<float> detectorDb_{-90.0f};
};

} // namespace angeldaw
