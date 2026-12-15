#pragma once

#include "../model/ScaleEngine.h"
#include "../model/TrackModel.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <juce_audio_basics/juce_audio_basics.h>

namespace angeldaw {

// Fixed-capacity scale/chord utilities and stateful live MIDI mapper. Callers
// must reserve the destination MidiBuffer before entering the audio callback.
class MidiScaleChordProcessor {
public:
    static constexpr int kMaxChordNotes = 8;

    struct ScaleView {
        int root = 0;
        int count = 7;
        std::array<int, 7> intervals{0, 2, 3, 5, 7, 8, 10};
        std::array<bool, 12> pitchClassMask{};
    };

    struct NoteList {
        std::array<int, kMaxChordNotes> notes{};
        int count = 0;
    };

    static ScaleView resolveScale(const TrackMidiPerformanceConfig& config,
                                  const KeySignature& projectKey) noexcept;
    static int mapNote(int note, const TrackMidiPerformanceConfig& config,
                       const ScaleView& scale, bool& muted) noexcept;
    static NoteList expandChord(int rootMidi, ChordShape shape,
                                ChordVoicing voicing, const ScaleView& scale) noexcept;
    static NoteList resolvePadChord(int padIndex,
                                   const TrackMidiPerformanceConfig& config,
                                   const KeySignature& projectKey) noexcept;

    // Transforms live note events into out. Non-note MIDI is copied unchanged.
    // expandChords=false is used by recording when the user asks to capture
    // the mapped trigger note instead of its generated chord voices.
    void processBlock(const juce::MidiBuffer& input, juce::MidiBuffer& out,
                      const TrackMidiPerformanceConfig& config,
                      const KeySignature& projectKey, double sampleRate,
                      int blockSamples, bool expandChords = true) noexcept;
    void reset() noexcept;

private:
    struct ActiveInputNote {
        std::array<int, kMaxChordNotes> notes{};
        std::array<int, kMaxChordNotes> strumOffsets{};
        uint8_t count = 0;
    };
    struct PendingEvent {
        juce::MidiMessage message;
        int samplesRemaining = 0;
    };

    void emitOrQueue(const juce::MidiMessage& message, int sampleOffset,
                     int blockSamples, juce::MidiBuffer& out) noexcept;
    static uint32_t nextRandom(uint32_t& state) noexcept;

    std::array<std::array<ActiveInputNote, 128>, 16> activeNotes_{};
    std::array<PendingEvent, 512> pending_{};
    int pendingCount_ = 0;
    uint32_t randomState_ = 0x9e3779b9u;
};

} // namespace angeldaw
