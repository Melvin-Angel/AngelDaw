#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <juce_audio_basics/juce_audio_basics.h>

namespace angeldaw {

enum class FallbackVoiceType {
    PolyKeys = 0,
    Bass808,
    Snare,
    HiHat
};

class FallbackSynth {
public:
    static FallbackVoiceType inferVoiceType(const std::string& trackName);

    void prepare(double sampleRate) noexcept;
    void setVoiceType(FallbackVoiceType type) noexcept { voiceType_ = type; }
    void reset() noexcept;

    void noteOnDetailed(int note, float velocity, float pan = 0.0f, float finePitchSemitones = 0.0f) noexcept;
    void triggerSlide(int targetPitch, float finePitchSemitones, double durationSec) noexcept;
    void noteOff(int note) noexcept;
    void allNotesOff() noexcept;
    void setSustainPedal(bool down) noexcept;
    void setPitchBendNorm(float bendMinusOneToPlusOne) noexcept;

    // Zero-allocation, lock-free MIDI -> stereo audio rendering
    void processBlock(juce::AudioBuffer<float>& buffer, const juce::MidiBuffer& midi, int numSamples) noexcept;
    void renderRange(juce::AudioBuffer<float>& buffer, int startSample, int numSamples) noexcept;

private:
    struct Voice {
        bool active = false;
        int midiNote = 60;
        float velocity = 0.0f;
        float pan = 0.0f;
        double phase = 0.0;
        double freq = 440.0;
        double startFreq = 440.0;
        double targetFreq = 440.0;
        double slideDurationSec = 0.0;
        double slideElapsedSec = 0.0;
        bool sliding = false;
        double ageSec = 0.0;
        bool releasing = false;
        bool sustained = false;
        float env = 0.0f;
        uint32_t rng = 0x12345678u;
    };

    void noteOn(int note, float velocity) noexcept;

    static constexpr int kMaxVoices = 16;
    std::array<Voice, kMaxVoices> voices_{};
    double sampleRate_ = 44100.0;
    FallbackVoiceType voiceType_ = FallbackVoiceType::PolyKeys;
    bool sustainDown_ = false;
    float pitchBendSemitones_ = 0.0f;
};

} // namespace angeldaw
