#pragma once

#include <array>
#include <optional>
#include <string>
#include <vector>
#include <juce_audio_basics/juce_audio_basics.h>

namespace angeldaw {

enum class PitchClass : int {
    C = 0, CSharp = 1, D = 2, DSharp = 3, E = 4, F = 5,
    FSharp = 6, G = 7, GSharp = 8, A = 9, ASharp = 10, B = 11
};

enum class ScaleType {
    Major = 0,
    NaturalMinor,
    HarmonicMinor,
    MelodicMinor,
    Dorian,
    Phrygian,
    Lydian,
    Mixolydian,
    PentatonicMajor,
    PentatonicMinor,
    Blues
};

struct KeySignature {
    PitchClass root = PitchClass::C;
    ScaleType scale = ScaleType::NaturalMinor;

    bool operator==(const KeySignature& other) const noexcept {
        return root == other.root && scale == other.scale;
    }
    bool operator!=(const KeySignature& other) const noexcept {
        return !(*this == other);
    }
};

struct KeyDetectionResult {
    KeySignature key { PitchClass::C, ScaleType::NaturalMinor };
    double confidence = 0.0; // [0.0, 1.0]
    bool isTonal = false;    // false for drums, percussion, noise, or ambiguous material
};

class ScaleEngine {
public:
    static std::string pitchClassToString(PitchClass pc);
    static PitchClass stringToPitchClass(const std::string& s);

    static std::string scaleTypeToString(ScaleType st);
    static ScaleType stringToScaleType(const std::string& s);

    static std::string keyToString(const KeySignature& key);
    static KeySignature stringToKey(const std::string& s);

    static std::vector<int> getScaleIntervals(ScaleType st);
    static std::vector<KeySignature> getAllCommonKeys();

    // Returns shortest signed semitone delta in [-6, +6] from `fromRoot` to `toRoot`
    static int shortestSemitoneDelta(PitchClass fromRoot, PitchClass toRoot) noexcept;

    // Checks if a MIDI note or pitch class belongs to the given key signature
    static bool isPitchClassInScale(int pitchClass, const KeySignature& key) noexcept;
    static bool isMidiNoteInScale(int midiNote, const KeySignature& key) noexcept;

    // Snaps an arbitrary MIDI note to the nearest note in `key`
    static int snapMidiNoteToScale(int midiNote, const KeySignature& key) noexcept;

    // Steps a MIDI note by `degreeSteps` scale degrees within `key`
    static int stepMidiNoteByScaleDegrees(int midiNote, int degreeSteps, const KeySignature& key) noexcept;

    // Transposes a MIDI note from `fromKey` to `toKey` using shortest root delta + optional scale snap
    static int transposeMidiNote(int midiNote, const KeySignature& fromKey, const KeySignature& toKey, bool snapToTargetScale = true) noexcept;

    // Extract key/scale token from sample/loop filename (e.g. "C#m", "F# minor", "D Dorian", "Bb maj", "A#m7")
    static std::optional<KeySignature> parseKeyFromFilename(const std::string& filename);

    // Chroma / template key estimation down to C1 (MIDI 24) with confidence scoring
    static KeyDetectionResult detectKeyFromAudioWithConfidence(const juce::AudioBuffer<float>& buffer, double sampleRate);

    // Lightweight chroma / Krumhansl-Schmuckler key estimation on audio buffer
    static KeySignature detectKeyFromAudio(const juce::AudioBuffer<float>& buffer, double sampleRate);
};

} // namespace angeldaw
