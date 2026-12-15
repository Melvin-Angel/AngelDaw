#pragma once

#include "../NativeDeviceBase.h"

#include <array>
#include <atomic>
#include <string>
#include <vector>

namespace angeldaw {

/**
 * Multi-stage Distortion & Saturation Engine ("Roar Distortion") with:
 * - 2x / 4x Oversampling
 * - Serial, Parallel, Multiband (LR4 3-band), and Mid/Side routing topologies
 * - 3 independent waveshaper stages (8 algorithms each)
 * - Built-in filtered feedback loop with soft-clipping & phase invert
 * - Post Low Cut, High Cut, Tilt EQ, Auto-Gain, Mix, Output & safety clipper
 */
class RoarDistortionDevice : public NativeDeviceBase {
public:
    static constexpr int kNumStages = 3;

    enum class RoutingMode : int {
        Serial = 0,
        Parallel,
        Multiband,
        MidSide
    };

    enum class ShaperType : int {
        SoftClip = 0,
        WarmTube,
        TapeSat,
        HardClip,
        Diode,
        Foldback,
        Bitcrush,
        Rectify
    };

    RoarDistortionDevice();
    ~RoarDistortionDevice() override = default;

    std::string getDeviceId() const override { return "angeldaw.roar_distortion"; }
    std::string getDeviceDisplayName() const override { return "Roar Distortion"; }
    std::string getDeviceCategory() const override { return "Distortion"; }
    juce::Colour getAccentColour() const override { return juce::Colour(0xffE09F3E); } // Palette::accentAmber

    std::vector<FactoryPreset> getFactoryPresets() const override;

    /** Evaluate a single shaper stage transfer function for UI curve rendering. */
    static float evaluateShaperSample(ShaperType type,
                                      float input,
                                      float driveDb,
                                      float bias,
                                      float amountPct) noexcept;

    static juce::String stageParamId(int stageIndex1Based, const char* suffix);

protected:
    void prepareNative(double sampleRate, int maxBlockSize) override;
    void processNativeBlock(juce::AudioBuffer<float>& buffer,
                            juce::MidiBuffer& midiMessages,
                            const MusicalContext& ctx) override;
    void resetNative() override;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    struct ShaperStageState {
        float prevX = 0.0f;
        float prevAD = 0.0f;
        float dcPrevIn = 0.0f;
        float dcPrevOut = 0.0f;
        float usLpState = 0.0f;
        float preLpState = 0.0f;

        void reset() noexcept {
            prevX = prevAD = 0.0f;
            dcPrevIn = dcPrevOut = 0.0f;
            usLpState = 0.0f;
            preLpState = 0.0f;
        }
    };

    static float processStageSample(ShaperType type,
                                    float input,
                                    float driveDb,
                                    float bias,
                                    float amountPct,
                                    ShaperStageState& state,
                                    float dcCoeff,
                                    float usLpAlpha) noexcept;

    struct StageParams {
        std::atomic<float>* shape = nullptr;
        SmoothedParamHandle* driveDb = nullptr;
        SmoothedParamHandle* bias = nullptr;
        SmoothedParamHandle* amountPct = nullptr;
    };

    // Simple 2nd-order Biquad for LR4 crossovers and post filters (zero allocation)
    struct Biquad {
        float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f;
        float a1 = 0.0f, a2 = 0.0f;
        float z1 = 0.0f, z2 = 0.0f;

        void reset() noexcept { z1 = 0.0f; z2 = 0.0f; }

        float process(float x) noexcept {
            const float y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }

        void setLowPass(double sr, float freqHz, float q = 0.70710678f) noexcept;
        void setHighPass(double sr, float freqHz, float q = 0.70710678f) noexcept;
        void setAllPass(double sr, float freqHz, float q = 0.70710678f) noexcept;
        void setLowShelf(double sr, float freqHz, float gainDb) noexcept;
        void setHighShelf(double sr, float freqHz, float gainDb) noexcept;
    };

    // LR4 = 2 cascaded Butterworth 2nd-order filters per band
    struct LR4Pair {
        Biquad lp1, lp2;
        Biquad hp1, hp2;

        void reset() noexcept {
            lp1.reset(); lp2.reset();
            hp1.reset(); hp2.reset();
        }
        void setCutoff(double sr, float freqHz) noexcept {
            lp1.setLowPass(sr, freqHz, 0.70710678f);
            lp2.setLowPass(sr, freqHz, 0.70710678f);
            hp1.setHighPass(sr, freqHz, 0.70710678f);
            hp2.setHighPass(sr, freqHz, 0.70710678f);
        }
        void split(float in, float& lowOut, float& highOut) noexcept {
            lowOut  = lp2.process(lp1.process(in));
            highOut = hp2.process(hp1.process(in));
        }
    };

    std::atomic<float>* oversamplingParam_ = nullptr;
    std::atomic<float>* routingParam_ = nullptr;
    std::array<StageParams, kNumStages> stageParams_{};

    SmoothedParamHandle* fbTimeMs_ = nullptr;
    SmoothedParamHandle* fbAmountPct_ = nullptr;
    std::atomic<float>* fbLpHz_ = nullptr;
    std::atomic<float>* fbHpHz_ = nullptr;
    std::atomic<float>* fbInvert_ = nullptr;

    std::atomic<float>* postLcHz_ = nullptr;
    std::atomic<float>* postHcHz_ = nullptr;
    std::atomic<float>* postTiltDb_ = nullptr;
    std::atomic<float>* autoGainParam_ = nullptr;

    // Pre-allocated feedback delay lines (sized for 4x oversampling up to 250ms)
    std::vector<float> fbDelayL_;
    std::vector<float> fbDelayR_;
    int fbMask_ = 0;
    int fbWritePos_ = 0;

    // 1-pole feedback filters & silence gate envelope
    float fbLpStateL_ = 0.0f, fbLpStateR_ = 0.0f;
    float fbHpStateL_ = 0.0f, fbHpStateR_ = 0.0f;
    float fbHpPrevInL_ = 0.0f, fbHpPrevInR_ = 0.0f;
    float fbGateEnv_ = 0.0f;

    // LR4 3-band crossover per channel (Low < 250 Hz, Mid 250..2500 Hz, High > 2500 Hz)
    // + 2500 Hz all-pass phase alignment on the Low band
    LR4Pair xoverLowL_, xoverLowR_;
    LR4Pair xoverHighL_, xoverHighR_;
    Biquad xoverLowApL_, xoverLowApR_;

    // Stateful per-stage ADAA, DC-blocker, and ultrasonic LPF (3 stages x 2 channels)
    std::array<std::array<ShaperStageState, 2>, kNumStages> stageState_{};

    // Post tone filters per channel
    Biquad postLcL_, postLcR_;
    Biquad postHcL_, postHcR_;
    Biquad postTiltLsL_, postTiltLsR_;
    Biquad postTiltHsL_, postTiltHsR_;

    double lastEffectiveSr_ = 0.0;
    float lastPostLc_ = -1.0f;
    float lastPostHc_ = -1.0f;
    float lastPostTilt_ = 999.0f;
};

} // namespace angeldaw
