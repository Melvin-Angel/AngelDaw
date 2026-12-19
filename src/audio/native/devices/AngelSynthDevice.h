#pragma once

#include "../NativeDeviceBase.h"
#include "../synths/SynthDspModules.h"
#include "../synths/SynthArpeggiator.h"
#include "../synths/SynthModMatrix.h"
#include "../synths/SynthPresetTypes.h"
#include "../synths/SynthWavetableBank.h"
#include "AngelSynthPresets.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <vector>

namespace angeldaw {

/**
 * AngelSynth: 16-voice Atmospheric Hybrid Poly Synth
 * Built on SynthWavetableBank + SynthDspModules with 60 curated Afrobeats/R&B/Trap presets,
 * 6 Perform Macros (Brightness, Shape, Motion, Texture, Space, Warmth), and Mutate.
 */
class AngelSynthDevice : public NativeDeviceBase {
public:
    static constexpr int kMaxVoices = 16;

    AngelSynthDevice();
    ~AngelSynthDevice() override = default;

    std::string getDeviceId() const override { return "angeldaw.angel_synth"; }
    std::string getDeviceDisplayName() const override { return "AngelSynth"; }
    std::string getDeviceCategory() const override { return "Instruments"; }
    juce::Colour getAccentColour() const override { return juce::Colour(0xFF4FB3B8); }
    bool isNativeInstrument() const override { return true; }

    std::vector<FactoryPreset> getFactoryPresets() const override {
        return toNativeFactoryPresets(getAngelSynthPresets());
    }

    /**
     * Subtle musical randomization (+/-12-18%) on wavetable morph, FM depth,
     * filter cutoff, motion, texture, and warmth without breaking amp/volume.
     */
    void mutatePreset(uint32_t seed = 0);

    /**
     * Full smart musical randomizer: picks a curated sound archetype (Pluck, Pad, Keys,
     * Lead, Choir, World/Acoustic, Bass/Stab, Experimental FM), selects complementary
     * wavetables from all 32 tables, and builds a fresh playable patch in one click.
     * Returns a short display label describing the generated sound.
     */
    std::string inspirePreset(uint32_t seed = 0);

    // Lock-free UI audition
    void triggerPreviewNote(int midiNote, float velocity = 0.85f) noexcept;
    void releasePreviewNote(int midiNote) noexcept;

    int getActiveVoiceCount() const noexcept {
        return activeVoices_.load(std::memory_order_relaxed);
    }

    SynthModMatrix& getModMatrix() noexcept { return modMatrix_; }
    SynthMseg& getMseg() noexcept { return mseg_; }
    SynthArpeggiator& getArpeggiator() noexcept { return arp_; }
    UserWavetableSlot& getUserWavetable() noexcept { return userWavetable_; }

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

protected:
    void prepareNative(double sampleRate, int maxBlockSize) override;
    void processNativeBlock(juce::AudioBuffer<float>& buffer,
                            juce::MidiBuffer& midiMessages,
                            const MusicalContext& ctx) override;
    void resetNative() override;

private:
    struct Voice {
        bool active = false;
        bool held = false;
        int midiNote = 60;
        float velocity = 0.85f;
        float currentFreqHz = 261.63f;
        float targetFreqHz = 261.63f;
        uint64_t age = 0;

        SynthUnisonOsc osc;
        SynthSingleOsc osc2Single;
        SynthSingleOsc osc3;
        SynthSingleOsc osc4;
        double subPhase = 0.0;
        SynthTextureGenerator texture;
        SynthZdfFilter filterL;
        SynthZdfFilter filterR;
        SynthCombFilter combL;
        SynthCombFilter combR;
        SynthAdsr ampEnv;
        SynthAdsr fltEnv;
        SynthLfo lfo;
        SynthLfo lfo2;
        float pitchEnvLevel = 0.0f;
        float fmEnvLevel = 0.0f;
        float osc3EnvLevel = 0.0f;
    };

    struct PreviewEvent {
        int midiNote = 60;
        float velocity = 0.85f;
        bool isNoteOn = true;
    };

    void handleNoteOn(int midiNote, float velocity, bool monoLegato, float glideMs) noexcept;
    void handleNoteOff(int midiNote) noexcept;
    void flushPreviewQueue() noexcept;

    std::array<Voice, kMaxVoices> voices_{};
    std::array<int, 16> monoHeldNotes_{};
    int monoHeldCount_ = 0;
    uint64_t voiceAgeCounter_ = 0;
    float pitchBendSemis_ = 0.0f;
    double lastMonoFreqHz_ = 0.0;
    bool sustainPedal_ = false;

    SynthMasterFx masterFx_;
    SynthModMatrix modMatrix_;
    SynthMseg mseg_;
    SynthArpeggiator arp_;
    UserWavetableSlot userWavetable_;

    // Lock-free preview FIFO (UI -> audio thread)
    static constexpr int kPreviewQueueSize = 32;
    std::array<PreviewEvent, kPreviewQueueSize> previewQueue_{};
    std::atomic<int> previewWriteIdx_{0};
    std::atomic<int> previewReadIdx_{0};
    std::atomic<int> activeVoices_{0};

    uint32_t mutateCounter_ = 1u;

    // Smoothed parameters
    SmoothedParamHandle* pBrightness_ = nullptr;
    SmoothedParamHandle* pShape_ = nullptr;
    SmoothedParamHandle* pMotion_ = nullptr;
    SmoothedParamHandle* pTexture_ = nullptr;
    SmoothedParamHandle* pSpace_ = nullptr;
    SmoothedParamHandle* pWarmth_ = nullptr;
    SmoothedParamHandle* pCutoff_ = nullptr;
    SmoothedParamHandle* pMasterGain_ = nullptr;
};

} // namespace angeldaw
