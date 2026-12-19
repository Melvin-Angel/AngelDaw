#pragma once

#include "../NativeDeviceBase.h"
#include "../synths/SynthDspModules.h"
#include "../synths/SynthModMatrix.h"
#include "../synths/SynthPresetTypes.h"
#include "../synths/SynthWavetableBank.h"
#include "AngelBassPresets.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <vector>

namespace angeldaw {

/**
 * AngelBass: Dedicated 808, Log Drum, Sub/Moog & Reese bass powerhouse.
 * Features mono/legato FL-style overlapping note slides, +/-12 st pitch bend,
 * 24 curated factory presets, and a <120 Hz mono-safe sub crossover in Reese mode.
 */
class AngelBassDevice : public NativeDeviceBase {
public:
    enum class Flavor : int {
        Bass808 = 0,
        LogDrum = 1,
        SubMoog = 2,
        Reese   = 3
    };

    AngelBassDevice();
    ~AngelBassDevice() override = default;

    std::string getDeviceId() const override { return "angeldaw.angel_bass"; }
    std::string getDeviceDisplayName() const override { return "AngelBass"; }
    std::string getDeviceCategory() const override { return "Instruments"; }
    juce::Colour getAccentColour() const override { return juce::Colour(0xFFE09F3E); }
    bool isNativeInstrument() const override { return true; }

    std::vector<FactoryPreset> getFactoryPresets() const override {
        return toNativeFactoryPresets(getAngelBassPresets());
    }

    void mutatePreset(uint32_t seed = 0);

    /**
     * Full smart bass randomizer: generates a fresh playable 808, Log Drum, Sub/Moog,
     * Reese, or Dystopian Neuro Bass patch in one click. Returns a short display label.
     */
    std::string inspirePreset(uint32_t seed = 0);

    // Lock-free UI audition
    void triggerPreviewNote(int midiNote, float velocity = 0.90f) noexcept;
    void releasePreviewNote(int midiNote) noexcept;

    float getSubMonoCorrelation() const noexcept {
        return subMonoCorrelation_.load(std::memory_order_relaxed);
    }

    SynthModMatrix& getModMatrix() noexcept { return modMatrix_; }
    SynthMseg& getMseg() noexcept { return mseg_; }

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

protected:
    void prepareNative(double sampleRate, int maxBlockSize) override;
    void processNativeBlock(juce::AudioBuffer<float>& buffer,
                            juce::MidiBuffer& midiMessages,
                            const MusicalContext& ctx) override;
    void resetNative() override;

private:
    struct PreviewEvent {
        int midiNote = 36;
        float velocity = 0.90f;
        bool isNoteOn = true;
    };

    void handleNoteOn(int midiNote, float velocity, float glideMs) noexcept;
    void handleNoteOff(int midiNote) noexcept;
    void flushPreviewQueue() noexcept;

    // Mono/Legato voice state
    bool noteActive_ = false;
    int heldNotesCount_ = 0;
    std::array<int, 16> heldNoteStack_{};
    float currentFreqHz_ = 55.0f;
    float targetFreqHz_ = 55.0f;
    float velocity_ = 0.9f;
    float pitchBendSemis_ = 0.0f;
    float smoothedBendSemis_ = 0.0f;

    // Phase & envelope state
    double subPhase_ = 0.0;
    double subOctPhase_ = 0.0;
    double knockModPhase_ = 0.0;
    double osc3Phase_ = 0.0;
    double osc3ModPhase_ = 0.0;
    float pitchEnvLevel_ = 0.0f;
    float knockEnvLevel_ = 0.0f;
    float osc3EnvLevel_ = 0.0f;

    SynthSingleOsc osc2_;
    SynthUnisonOsc reeseOsc_;
    SynthAdsr ampEnv_;
    SynthAdsr fltEnv_;
    SynthZdfFilter mainFilterL_;
    SynthZdfFilter mainFilterR_;

    // 2nd-order RBJ 65 Hz Low-Shelf EQ for true club sub_boost
    struct LowShelfBiquad {
        float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;
        float z1 = 0.0f, z2 = 0.0f;
        void reset() noexcept { z1 = z2 = 0.0f; }
        void set(double sr, float freqHz, float gainDb) noexcept;
        float process(float x) noexcept {
            const float y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
    };
    LowShelfBiquad subShelfL_, subShelfR_;
    float lastSubBoostDb_ = -999.0f;
    double lastSr_ = 0.0;

    // 120 Hz mono-safe crossover filters (2nd-order TPT)
    SynthZdfFilter xoverLpL_;
    SynthZdfFilter xoverLpR_;
    SynthLfo reeseLfo_;
    SynthLfo modLfo_;
    SynthMseg mseg_;
    SynthModMatrix modMatrix_;
    SynthZdfFilter driveXoverL_;
    SynthZdfFilter driveXoverR_;
    SynthZdfFilter reeseNotchL_;
    SynthZdfFilter reeseNotchR_;

    // Pre-allocated >120 Hz stereo bass chorus
    std::vector<float> chorusBufL_;
    std::vector<float> chorusBufR_;
    int chorusWrite_ = 0;
    double chorusPhase_ = 0.0;

    // Lock-free preview FIFO
    static constexpr int kPreviewQueueSize = 32;
    std::array<PreviewEvent, kPreviewQueueSize> previewQueue_{};
    std::atomic<int> previewWriteIdx_{0};
    std::atomic<int> previewReadIdx_{0};
    std::atomic<float> subMonoCorrelation_{1.0f};

    uint32_t mutateCounter_ = 1u;

    SmoothedParamHandle* pPunch_ = nullptr;
    SmoothedParamHandle* pDecay_ = nullptr;
    SmoothedParamHandle* pDrive_ = nullptr;
    SmoothedParamHandle* pTone_ = nullptr;
    SmoothedParamHandle* pWidth_ = nullptr;
    SmoothedParamHandle* pGlide_ = nullptr;
    SmoothedParamHandle* pSubBoost_ = nullptr;
    SmoothedParamHandle* pOutGain_ = nullptr;
};

} // namespace angeldaw
