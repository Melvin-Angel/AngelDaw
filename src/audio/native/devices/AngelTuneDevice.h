#pragma once

#include "../NativeDeviceBase.h"
#include "../pitch/PitchDetector.h"
#include "../pitch/VocalPitchShifter.h"
#include "../../../model/ScaleEngine.h"

#include <array>
#include <atomic>
#include <vector>

namespace angeldaw {

/**
 * AngelTune: Real-time scale-aware vocal pitch-correction FX device.
 * Supports Low Latency (~6 ms TD-PSOLA) and Standard (~32 ms formant-preserving
 * PSOLA + sibilance bypass) modes with exact PDC reporting, Follow Project Key,
 * Flex-Tune, Humanize, Smoothing, Formant, Octave, and 12-note scale mask.
 */
class AngelTuneDevice : public NativeDeviceBase {
public:
    struct PitchTraceSample {
        float rawMidi = 0.0f;
        float correctedMidi = 0.0f;
        bool voiced = false;
    };

    struct TuneTelemetry {
        float detectedMidi = 0.0f;
        float targetMidi = 0.0f;
        float appliedMidi = 0.0f;
        float correctionCents = 0.0f;
        float latencyMs = 6.0f;
        bool isVoiced = false;
        int activeKeyRoot = 0;
        int activeScaleType = 0;
    };

    static constexpr int kTraceSize = 256;

    AngelTuneDevice();
    ~AngelTuneDevice() override = default;

    std::string getDeviceId() const override { return "angeldaw.angel_tune"; }
    std::string getDeviceDisplayName() const override { return "AngelTune"; }
    std::string getDeviceCategory() const override { return "Vocal & Pitch"; }
    juce::Colour getAccentColour() const override { return juce::Colour(0xFF4FB3B8); }

    std::vector<FactoryPreset> getFactoryPresets() const override;

    TuneTelemetry getTuneTelemetry() const noexcept;
    int copyPitchTrace(PitchTraceSample* dst, int maxCount) const noexcept;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

protected:
    void prepareNative(double sampleRate, int maxBlockSize) override;
    void processNativeBlock(juce::AudioBuffer<float>& buffer,
                            juce::MidiBuffer& midiMessages,
                            const MusicalContext& ctx) override;
    void resetNative() override;

private:
    float findNearestAllowedMidi(float rawMidi, int rootMidi, int scaleIdx,
                                 const std::array<bool, 12>& noteMask,
                                 float prevAllowedMidi, bool useHysteresis) const noexcept;
    static bool isNoteInScaleIdx(int pc, int rootMidi, int scaleIdx) noexcept;

    PitchDetector detectorLow_;
    PitchDetector detectorStd_;
    VocalPitchShifter shifter_;

    // Pre-allocated mono analysis ring for zero-alloc pitch detection
    static constexpr int kAnaRingSize = 4096;
    static constexpr int kAnaRingMask = kAnaRingSize - 1;
    std::array<float, kAnaRingSize> anaRing_{};
    std::array<float, 2048> anaLinear_{};
    int anaWritePos_ = 0;
    int samplesSinceLastDetect_ = 0;

    // Tracking state
    float lastF0Hz_ = 220.0f;
    float lastRawMidi_ = 60.0f;
    float smoothedTargetMidi_ = 60.0f;
    float appliedMidi_ = 60.0f;
    float sustainedSec_ = 0.0f;
    float prevTargetBaseMidi_ = 60.0f;
    bool lastVoiced_ = false;
    bool lastSibilant_ = false;

    // Telemetry (lock-free audio -> UI)
    std::atomic<float> telDetectedMidi_{ 0.0f };
    std::atomic<float> telTargetMidi_{ 0.0f };
    std::atomic<float> telAppliedMidi_{ 0.0f };
    std::atomic<float> telCorrCents_{ 0.0f };
    std::atomic<float> telLatencyMs_{ 32.0f };
    std::atomic<bool> telVoiced_{ false };
    std::atomic<int> telKeyRoot_{ 0 };
    std::atomic<int> telScaleType_{ 0 };

    std::array<PitchTraceSample, kTraceSize> traceRing_{};
    std::atomic<int> traceWritePos_{ 0 };

    SmoothedParamHandle* pRetuneMs_ = nullptr;
    SmoothedParamHandle* pFlexTune_ = nullptr;
    SmoothedParamHandle* pHumanize_ = nullptr;
    SmoothedParamHandle* pSmoothing_ = nullptr;
    SmoothedParamHandle* pFormant_ = nullptr;
    SmoothedParamHandle* pTranspose_ = nullptr;
    SmoothedParamHandle* pDetune_ = nullptr;
};

} // namespace angeldaw
