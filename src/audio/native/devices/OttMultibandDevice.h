#pragma once

#include "../NativeDeviceBase.h"

#include <array>
#include <atomic>

namespace angeldaw {

/**
 * 3-Band Upward / Downward OTT-style Multiband Dynamics Processor
 * with phase-coherent Linkwitz-Riley 4th-Order (LR4) crossover.
 */
class OttMultibandDevice : public NativeDeviceBase {
public:
    enum Band : int {
        Low = 0,
        Mid = 1,
        High = 2,
        NumBands = 3
    };

    OttMultibandDevice();
    ~OttMultibandDevice() override = default;

    std::string getDeviceId() const override { return "angeldaw.ott_multiband"; }
    std::string getDeviceDisplayName() const override { return "OTT Multiband"; }
    std::string getDeviceCategory() const override { return "Dynamics"; }
    juce::Colour getAccentColour() const override { return juce::Colour(0xff4EA8A1); } // Palette::accentTeal

    std::vector<FactoryPreset> getFactoryPresets() const override;

    // Lock-free per-band telemetry for UI (band: 0=Low, 1=Mid, 2=High)
    float getBandUpBoostDb(int band) const noexcept {
        if (band < 0 || band >= NumBands) return 0.0f;
        return bandUpBoostDb_[static_cast<size_t>(band)].load(std::memory_order_relaxed);
    }
    float getBandDownCutDb(int band) const noexcept {
        if (band < 0 || band >= NumBands) return 0.0f;
        return bandDownCutDb_[static_cast<size_t>(band)].load(std::memory_order_relaxed);
    }
    float getBandLevelDb(int band) const noexcept {
        if (band < 0 || band >= NumBands) return -90.0f;
        return bandLevelDb_[static_cast<size_t>(band)].load(std::memory_order_relaxed);
    }

protected:
    void prepareNative(double sampleRate, int maxBlockSize) override;
    void processNativeBlock(juce::AudioBuffer<float>& buffer,
                            juce::MidiBuffer& midiMessages,
                            const MusicalContext& ctx) override;
    void resetNative() override;

private:
    struct Biquad {
        float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f;
        float a1 = 0.0f, a2 = 0.0f;
        float z1 = 0.0f, z2 = 0.0f;

        void reset() noexcept { z1 = 0.0f; z2 = 0.0f; }

        void setButterworthLP(double fs, float freqHz) noexcept;
        void setButterworthHP(double fs, float freqHz) noexcept;
        void setAllpass2(double fs, float freqHz) noexcept;

        float process(float x) noexcept {
            const float y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
    };

    struct LR4CrossoverChannel {
        Biquad lp1a, lp1b;
        Biquad hp1a, hp1b;
        Biquad ap2;
        Biquad lp2a, lp2b;
        Biquad hp2a, hp2b;

        void reset() noexcept {
            lp1a.reset(); lp1b.reset();
            hp1a.reset(); hp1b.reset();
            ap2.reset();
            lp2a.reset(); lp2b.reset();
            hp2a.reset(); hp2b.reset();
        }

        void updateCoeffs(double fs, float lowMidHz, float midHighHz) noexcept {
            lp1a.setButterworthLP(fs, lowMidHz);
            lp1b.setButterworthLP(fs, lowMidHz);
            hp1a.setButterworthHP(fs, lowMidHz);
            hp1b.setButterworthHP(fs, lowMidHz);
            ap2.setAllpass2(fs, midHighHz);
            lp2a.setButterworthLP(fs, midHighHz);
            lp2b.setButterworthLP(fs, midHighHz);
            hp2a.setButterworthHP(fs, midHighHz);
            hp2b.setButterworthHP(fs, midHighHz);
        }

        void split(float in, float& outLow, float& outMid, float& outHigh) noexcept {
            const float lowRaw = lp1b.process(lp1a.process(in));
            outLow = ap2.process(lowRaw);
            const float midHigh = hp1b.process(hp1a.process(in));
            outMid = lp2b.process(lp2a.process(midHigh));
            outHigh = hp2b.process(hp2a.process(midHigh));
        }
    };

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    std::array<LR4CrossoverChannel, 2> xover_{};
    float lastLowMidHz_ = -1.0f;
    float lastMidHighHz_ = -1.0f;

    std::array<float, NumBands> bandEnv_{};
    float lowBandRmsSq_ = 0.0f;
    std::array<float, NumBands> bandGainLin_{ 1.0f, 1.0f, 1.0f };
    std::array<float, NumBands> bandActiveGain_{ 1.0f, 1.0f, 1.0f };

    SmoothedParamHandle* depthParam_ = nullptr;
    SmoothedParamHandle* inGainParam_ = nullptr;
    SmoothedParamHandle* outGainParam_ = nullptr;

    std::array<std::atomic<float>, NumBands> bandUpBoostDb_{};
    std::array<std::atomic<float>, NumBands> bandDownCutDb_{};
    std::array<std::atomic<float>, NumBands> bandLevelDb_{};
};

} // namespace angeldaw
