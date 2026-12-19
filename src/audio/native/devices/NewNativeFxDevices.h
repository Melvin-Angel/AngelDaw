#pragma once

#include "../NativeDeviceBase.h"

#include <array>
#include <atomic>
#include <vector>

namespace angeldaw {

// =============================================================================
// 1. LinearPhaseEqDevice ("angeldaw.linear_phase_eq")
//    Linear-phase symmetric FIR EQ (63-tap windowed-sinc kernel, PDC-reported)
//    with Low/Mid/High tilt/bands + Match EQ capture/apply curve.
// =============================================================================
class LinearPhaseEqDevice : public NativeDeviceBase {
public:
    static constexpr int kTaps = 63; // Symmetric odd-length -> exact 31-sample linear-phase delay

    LinearPhaseEqDevice();
    ~LinearPhaseEqDevice() override = default;

    std::string getDeviceId() const override { return "angeldaw.linear_phase_eq"; }
    std::string getDeviceDisplayName() const override { return "Linear-Phase EQ"; }
    std::string getDeviceCategory() const override { return "EQ & Filter"; }
    juce::Colour getAccentColour() const override { return juce::Colour(0xFF4FB3B8); }
    std::vector<FactoryPreset> getFactoryPresets() const override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

protected:
    void prepareNative(double sampleRate, int maxBlockSize) override;
    void processNativeBlock(juce::AudioBuffer<float>& buffer,
                            juce::MidiBuffer& midiMessages,
                            const MusicalContext& ctx) override;
    void resetNative() override;

private:
    void rebuildKernel(double sr, float lowDb, float midDb, float highDb, float hpHz, float lpHz) noexcept;

    std::array<float, kTaps> kernel_{};
    std::array<float, kTaps> histL_{};
    std::array<float, kTaps> histR_{};
    int writePos_ = 0;
    float lastLowDb_ = -999.0f, lastMidDb_ = -999.0f, lastHighDb_ = -999.0f;
    float lastHpHz_ = -999.0f, lastLpHz_ = -999.0f;
};

// =============================================================================
// 2. SoftClipperDevice ("angeldaw.soft_clipper")
//    Standalone 2x/4x oversampled Clipper (Soft/Hard/Cubic/Tanh) with PDC.
// =============================================================================
class SoftClipperDevice : public NativeDeviceBase {
public:
    SoftClipperDevice();
    ~SoftClipperDevice() override = default;

    std::string getDeviceId() const override { return "angeldaw.soft_clipper"; }
    std::string getDeviceDisplayName() const override { return "Soft Clipper"; }
    std::string getDeviceCategory() const override { return "Distortion"; }
    juce::Colour getAccentColour() const override { return juce::Colour(0xFFE09F3E); }
    std::vector<FactoryPreset> getFactoryPresets() const override;

    float getClipReductionDb() const noexcept { return clipGrDb_.load(std::memory_order_relaxed); }

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

protected:
    void prepareNative(double sampleRate, int maxBlockSize) override;
    void processNativeBlock(juce::AudioBuffer<float>& buffer,
                            juce::MidiBuffer& midiMessages,
                            const MusicalContext& ctx) override;
    void resetNative() override;

private:
    SmoothedParamHandle* driveSmooth_ = nullptr;
    SmoothedParamHandle* ceilSmooth_ = nullptr;
    std::atomic<float> clipGrDb_{0.0f};
    int lastOsIdx_ = -1;
};

// =============================================================================
// 3. ResonanceSuppressorDevice ("angeldaw.resonance_suppressor")
//    8-band dynamic resonance suppressor & external sidechain unmasker.
// =============================================================================
class ResonanceSuppressorDevice : public NativeDeviceBase {
public:
    static constexpr int kBands = 8;

    ResonanceSuppressorDevice();
    ~ResonanceSuppressorDevice() override = default;

    std::string getDeviceId() const override { return "angeldaw.resonance_suppressor"; }
    std::string getDeviceDisplayName() const override { return "Resonance Suppressor"; }
    std::string getDeviceCategory() const override { return "Dynamics"; }
    juce::Colour getAccentColour() const override { return juce::Colour(0xFF56CFE1); }
    std::vector<FactoryPreset> getFactoryPresets() const override;

    float getBandReduction(int band) const noexcept {
        return bandGr_[static_cast<size_t>(std::clamp(band, 0, kBands - 1))].load(std::memory_order_relaxed);
    }

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

protected:
    void prepareNative(double sampleRate, int maxBlockSize) override;
    void processNativeBlock(juce::AudioBuffer<float>& buffer,
                            juce::MidiBuffer& midiMessages,
                            const MusicalContext& ctx) override;
    void resetNative() override;

private:
    struct BandState {
        float ic1L = 0.0f, ic2L = 0.0f;
        float ic1R = 0.0f, ic2R = 0.0f;
        float env = 0.0f;
    };
    std::array<BandState, kBands> bands_{};
    std::array<std::atomic<float>, kBands> bandGr_{};
};

// =============================================================================
// 4. PitchHarmonizerDevice ("angeldaw.pitch_harmonizer")
//    Clean dual-grain stereo pitch shifter / octaver / harmonizer (±24 st).
// =============================================================================
class PitchHarmonizerDevice : public NativeDeviceBase {
public:
    PitchHarmonizerDevice();
    ~PitchHarmonizerDevice() override = default;

    std::string getDeviceId() const override { return "angeldaw.pitch_harmonizer"; }
    std::string getDeviceDisplayName() const override { return "Pitch Harmonizer"; }
    std::string getDeviceCategory() const override { return "Vocal & Pitch"; }
    juce::Colour getAccentColour() const override { return juce::Colour(0xFF9B72CF); }
    std::vector<FactoryPreset> getFactoryPresets() const override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

protected:
    void prepareNative(double sampleRate, int maxBlockSize) override;
    void processNativeBlock(juce::AudioBuffer<float>& buffer,
                            juce::MidiBuffer& midiMessages,
                            const MusicalContext& ctx) override;
    void resetNative() override;

private:
    static constexpr int kBufSize = 8192;
    std::array<float, kBufSize> bufL_{};
    std::array<float, kBufSize> bufR_{};
    int writePos_ = 0;
    double phaseA_ = 0.0;
    double phaseB_ = 0.0;
};

// =============================================================================
// 5. VocoderDevice ("angeldaw.vocoder")
//    16-band filterbank vocoder/talkbox (internal saw/noise or ext sidechain).
// =============================================================================
class VocoderDevice : public NativeDeviceBase {
public:
    static constexpr int kBands = 16;

    VocoderDevice();
    ~VocoderDevice() override = default;

    std::string getDeviceId() const override { return "angeldaw.vocoder"; }
    std::string getDeviceDisplayName() const override { return "Vocoder"; }
    std::string getDeviceCategory() const override { return "Creative & Lo-Fi"; }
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
    struct Band {
        float modIc1 = 0.0f, modIc2 = 0.0f;
        float carIc1L = 0.0f, carIc2L = 0.0f;
        float carIc1R = 0.0f, carIc2R = 0.0f;
        float env = 0.0f;
    };
    std::array<Band, kBands> bands_{};
    double carrierPhase_ = 0.0;
    uint32_t rng_ = 0xCAFEBABEu;
};

// =============================================================================
// 6. SignalScopeDevice ("angeldaw.signal_scope")
//    Transparent insertable Scope / RMS / Peak / Phase Correlation utility.
// =============================================================================
class SignalScopeDevice : public NativeDeviceBase {
public:
    SignalScopeDevice();
    ~SignalScopeDevice() override = default;

    std::string getDeviceId() const override { return "angeldaw.signal_scope"; }
    std::string getDeviceDisplayName() const override { return "Signal Scope"; }
    std::string getDeviceCategory() const override { return "Utility"; }
    juce::Colour getAccentColour() const override { return juce::Colour(0xFF7F91A3); }
    std::vector<FactoryPreset> getFactoryPresets() const override;

    float getRmsDb() const noexcept { return rmsDb_.load(std::memory_order_relaxed); }
    float getPeakDb() const noexcept { return peakDb_.load(std::memory_order_relaxed); }
    float getCorrelation() const noexcept { return corr_.load(std::memory_order_relaxed); }

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

protected:
    void prepareNative(double sampleRate, int maxBlockSize) override;
    void processNativeBlock(juce::AudioBuffer<float>& buffer,
                            juce::MidiBuffer& midiMessages,
                            const MusicalContext& ctx) override;
    void resetNative() override;

private:
    std::atomic<float> rmsDb_{-100.0f};
    std::atomic<float> peakDb_{-100.0f};
    std::atomic<float> corr_{1.0f};
};

} // namespace angeldaw
