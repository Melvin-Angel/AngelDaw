#pragma once

#include "../NativeDeviceBase.h"

#include <array>
#include <atomic>
#include <string>
#include <vector>

namespace angeldaw {

/**
 * 8-Band Dynamic Equalizer with ZDF/TPT State-Variable Filters,
 * Stereo/Mid/Side/Left/Right per-band routing, internal or external
 * sidechain detection, per-band solo, and 4096-pt pre/post FFT metering.
 */
class DynamicEqDevice : public NativeDeviceBase {
public:
    static constexpr int kNumBands = 8;

    enum class BandType : int {
        Bell = 0,
        LowShelf,
        HighShelf,
        LowCut12,
        LowCut24,
        LowCut48,
        HighCut12,
        HighCut24,
        HighCut48,
        Notch,
        BandPass
    };

    enum class ChannelMode : int {
        Stereo = 0,
        Mid,
        Side,
        Left,
        Right
    };

    DynamicEqDevice();
    ~DynamicEqDevice() override = default;

    std::string getDeviceId() const override { return "angeldaw.dynamic_eq"; }
    std::string getDeviceDisplayName() const override { return "Dynamic EQ"; }
    std::string getDeviceCategory() const override { return "EQ & Filter"; }
    juce::Colour getAccentColour() const override { return juce::Colour(0xff4EA8A1); } // Palette::accentTeal

    std::vector<FactoryPreset> getFactoryPresets() const override;

    /** Lock-free per-band dynamic gain offset in dB for UI visualization. */
    float getBandDynamicGainDb(int bandIndex) const noexcept {
        if (bandIndex < 0 || bandIndex >= kNumBands) return 0.0f;
        return bandDynGainDb_[static_cast<size_t>(bandIndex)].load(std::memory_order_relaxed);
    }

    /** Evaluate a single band's magnitude response (in dB) at freqHz for UI curve drawing. */
    static float evaluateBandMagnitudeDb(BandType type,
                                         float bandFreqHz,
                                         float bandGainDb,
                                         float bandQ,
                                         float evalFreqHz,
                                         double sampleRate = 44100.0) noexcept;

    /** Evaluate combined static + dynamic magnitude response (in dB) at evalFreqHz. */
    float evaluateTotalMagnitudeDb(float evalFreqHz, bool includeDynamic) const noexcept;

    static juce::String bandParamId(int band, const char* suffix);

protected:
    void prepareNative(double sampleRate, int maxBlockSize) override;
    void processNativeBlock(juce::AudioBuffer<float>& buffer,
                            juce::MidiBuffer& midiMessages,
                            const MusicalContext& ctx) override;
    void resetNative() override;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    struct TptSvfCoeffs {
        float a1 = 0.0f;
        float a2 = 0.0f;
        float a3 = 0.0f;
        float m0 = 1.0f;
        float m1 = 0.0f;
        float m2 = 0.0f;
    };

    struct TptSvfState {
        float ic1eq = 0.0f;
        float ic2eq = 0.0f;

        void reset() noexcept {
            ic1eq = 0.0f;
            ic2eq = 0.0f;
        }

        float process(float v0, const TptSvfCoeffs& c) noexcept {
            const float v3 = v0 - ic2eq;
            const float v1 = c.a1 * ic1eq + c.a2 * v3;
            const float v2 = ic2eq + c.a2 * ic1eq + c.a3 * v3;
            ic1eq = 2.0f * v1 - ic1eq;
            ic2eq = 2.0f * v2 - ic2eq;
            return c.m0 * v0 + c.m1 * v1 + c.m2 * v2;
        }
    };

    static TptSvfCoeffs computeCoeffs(BandType type,
                                      float freqHz,
                                      float gainDb,
                                      float q,
                                      double sampleRate) noexcept;

    struct BandParams {
        std::atomic<float>* enabled = nullptr;
        std::atomic<float>* type = nullptr;
        SmoothedParamHandle* freq = nullptr;
        SmoothedParamHandle* gain = nullptr;
        SmoothedParamHandle* q = nullptr;
        std::atomic<float>* dynEnable = nullptr;
        std::atomic<float>* dynThresh = nullptr;
        std::atomic<float>* dynRange = nullptr;
        std::atomic<float>* attackMs = nullptr;
        std::atomic<float>* releaseMs = nullptr;
        std::atomic<float>* chMode = nullptr;
        std::atomic<float>* solo = nullptr;
        std::atomic<float>* extSc = nullptr;
    };

    struct BandDsp {
        // Up to 4 cascaded SVF stages per channel (for 48 dB/oct cuts)
        std::array<TptSvfState, 4> stagesL{};
        std::array<TptSvfState, 4> stagesR{};
        TptSvfState scFilter{};
        float envelope = 0.0f;
        float smoothedDynGainDb = 0.0f;

        void reset() noexcept {
            for (auto& s : stagesL) s.reset();
            for (auto& s : stagesR) s.reset();
            scFilter.reset();
            envelope = 0.0f;
            smoothedDynGainDb = 0.0f;
        }
    };

    std::array<BandParams, kNumBands> bandParams_{};
    std::array<BandDsp, kNumBands> bandDsp_{};
    std::array<std::atomic<float>, kNumBands> bandDynGainDb_{};

    std::vector<float> preMonoScratch_;
    std::vector<float> soloAccumL_;
    std::vector<float> soloAccumR_;
    std::array<TptSvfState, kNumBands> soloFilterL_{};
    std::array<TptSvfState, kNumBands> soloFilterR_{};
    float soloMix_ = 0.0f;
};

} // namespace angeldaw
