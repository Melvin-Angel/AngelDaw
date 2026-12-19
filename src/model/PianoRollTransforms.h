#pragma once

#include "ClipModel.h"

#include <cstdint>
#include <string>
#include <unordered_set>
#include <vector>

namespace angeldaw {

enum class ArpDirection {
    Up = 0,
    Down,
    UpDown
};

enum class ChordStampType {
    Off = 0,
    Major,
    Minor,
    Maj7,
    Min7,
    Dom7,
    Sus2,
    Sus4,
    Dim,
    Aug
};

class PianoRollTransforms {
public:
    static std::vector<int> getChordIntervals(ChordStampType type);
    static std::vector<int> getDiatonicChordPitches(int rootMidiPitch, ChordStampType type, const KeySignature& key);

    static void chopNotes(std::vector<MidiNote>& notes,
                          const std::unordered_set<std::string>& selectedIds,
                          double stepBeats);

    // Trap Hi-Hat Roll: subdivides selected notes into fast rolls (e.g. 1/32 or 1/24T)
    // with musical velocity ramp (startVelScale -> endVelScale) and optional pitch drop.
    static void generateTrapRoll(std::vector<MidiNote>& notes,
                                 const std::unordered_set<std::string>& selectedIds,
                                 int subdivisions = 4,
                                 float startVelScale = 0.45f,
                                 float endVelScale = 1.0f,
                                 int pitchStepPerHit = 0);

    static void strumNotes(std::vector<MidiNote>& notes,
                           const std::unordered_set<std::string>& selectedIds,
                           double offsetPerVoiceBeats,
                           bool upward = true,
                           float velocitySlope = 0.0f);

    static void arpeggiateNotes(std::vector<MidiNote>& notes,
                                const std::unordered_set<std::string>& selectedIds,
                                double stepBeats,
                                ArpDirection mode = ArpDirection::Up,
                                int octaves = 1);

    static void flamNotes(std::vector<MidiNote>& notes,
                          const std::unordered_set<std::string>& selectedIds,
                          double preDelayBeats = 0.0625,
                          float velocityRatio = 0.65f);

    static void legatoNotes(std::vector<MidiNote>& notes,
                            const std::unordered_set<std::string>& selectedIds);

    static void flipHorizontal(std::vector<MidiNote>& notes,
                               const std::unordered_set<std::string>& selectedIds);

    static void flipVertical(std::vector<MidiNote>& notes,
                             const std::unordered_set<std::string>& selectedIds,
                             const KeySignature& scaleKey,
                             bool snapToScale);

    static void humanizeNotes(std::vector<MidiNote>& notes,
                              const std::unordered_set<std::string>& selectedIds,
                              double timingRangeBeats = 0.03,
                              float velocityRange = 0.08f,
                              uint32_t seed = 0x5EED1234u);

    static void quantizeNotes(std::vector<MidiNote>& notes,
                              const std::unordered_set<std::string>& selectedIds,
                              double gridBeats,
                              float strength01 = 1.0f);

    static void scaleNoteTiming(std::vector<MidiNote>& notes,
                                const std::unordered_set<std::string>& selectedIds,
                                double factor);

    static void adjustVelocity(std::vector<MidiNote>& notes,
                               const std::unordered_set<std::string>& selectedIds,
                               float delta);

    static int stepPitchScaleAware(int pitch, int steps, const KeySignature& scaleKey, bool scaleAware) noexcept;
};

} // namespace angeldaw
