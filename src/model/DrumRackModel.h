#pragma once

#include "ClipModel.h"
#include "DeviceModel.h"
#include "../audio/native/drums/DrumSynthCore.h"

#include <algorithm>
#include <string>
#include <vector>

namespace angeldaw {

enum class PadSourceType : int {
    Sample = 0,
    DrumSynth = 1
};

struct DrumSlotModel {
    std::string slotId;
    std::string name = "Drum";
    std::string colorHex = "#E09F3E";
    int midiNote = 36;
    PadSourceType sourceType = PadSourceType::DrumSynth;
    DrumSynthParams drumSynth;
    std::string sampleFilePath;
    float sampleStartNorm = 0.0f;
    float sampleEndNorm = 1.0f;
    float sampleAttackMs = 0.5f;
    float sampleDecayMs = 800.0f;
    bool sampleReverse = false;
    bool sampleOneShot = true;
    std::string instrumentPluginId;
    std::string instrumentSlotId;

    bool mute = false;
    bool solo = false;
    float gainDb = 0.0f;
    float pan = 0.0f;
    float pitchSemitones = 0.0f;
    int chokeGroup = 0; // 0 = None, 1..8 = choke group
    int rollSubdivision = 16; // 0=None, 16=1/16, 32=1/32, 64=1/64, 12=Triplets

    // Phase 4: Dual-layering, per-pad RR layers, FX sends & polymeter step length
    bool layerBothSources = false;
    float sendAGainDb = -100.0f;
    float sendBGainDb = -100.0f;
    int rowStepLength = 16; // 1..64 independent polymeter row length
    int rrMode = 0;         // 0=Off, 1=Sequential, 2=Random
    std::vector<std::string> rrSamplePaths; // Up to 4 velocity/RR layers

    std::vector<PluginSlotModel> fxSlots;
};

struct DrumRackModel {
    bool enabled = false;
    int baseMidiNote = 36;
    int patternLengthBars = 1; // 1, 2, or 4
    float swingPercent = 0.0f; // 0..100
    float globalVelocity = 0.85f; // 0.05..1.0
    bool autoMapControllerPads = true;
    bool collapsed = false;

    std::vector<DrumSlotModel> slots;
    std::vector<PluginSlotModel> rackFxSlots;
    UtilityParameters rackUtility;

    int findSlotIndexForNote(int midiNote) const noexcept;
    int resolveControllerNoteToSlotIndex(int incomingMidiNote) const noexcept;
    static DrumRackModel createDefault8SlotKit();
    static DrumRackModel createFromKitPreset(int kitIndex);
};

// Pure single-source-of-truth MIDI clip editing helpers for the Drum Sequencer
namespace DrumPatternOps {
    bool hasDrumStepAt(const MidiClip& clip, int midiNote, double stepBeat, double tolerance = 0.02);
    void toggleDrumStep(MidiClip& clip, int midiNote, double stepBeat, double stepLengthBeats, float velocity);
    void setDrumStep(MidiClip& clip, int midiNote, double stepBeat, double stepLengthBeats, float velocity, float finePitchSemitones = 0.0f);
    void removeDrumStepsInRange(MidiClip& clip, int midiNote, double startBeat, double endBeat);

    // Subdivides [startBeat, startBeat + spanBeats) into `subdivision` (16=1/16, 32=1/32, 64=1/64, 12=1/12T, 24=1/24T, 48=1/48T)
    // with linearly interpolated velocity and semitone pitch slope.
    void applyDrumRoll(MidiClip& clip,
                       int midiNote,
                       double startBeat,
                       double spanBeats,
                       int subdivision,
                       float velocityStart,
                       float velocityEnd,
                       float pitchStartSemitones,
                       float pitchEndSemitones);

    void fillDrumRowEveryNSteps(MidiClip& clip,
                                int midiNote,
                                double patternBeats,
                                int everyNSteps,
                                double stepBeats,
                                float velocity);

    void clearDrumRow(MidiClip& clip, int midiNote);
    void duplicateDrumRowPattern(MidiClip& clip, int srcMidiNote, int dstMidiNote);

    // Phase 4: Euclidean rhythm generator (Bjorklund-style evenly distributed pulses)
    inline void generateEuclideanRow(MidiClip& clip,
                                     int midiNote,
                                     int hits,
                                     int steps,
                                     int rotation,
                                     double stepBeats,
                                     float velocity) {
        if (steps <= 0 || stepBeats <= 0.0) return;
        const int clampedHits = std::clamp(hits, 0, steps);
        removeDrumStepsInRange(clip, midiNote, 0.0, static_cast<double>(steps) * stepBeats);
        if (clampedHits <= 0) return;
        for (int i = 0; i < steps; ++i) {
            const int shifted = (i - rotation + steps * 64) % steps;
            if (((shifted * clampedHits) % steps) < clampedHits) {
                setDrumStep(clip, midiNote, static_cast<double>(i) * stepBeats, stepBeats * 0.9, velocity);
            }
        }
    }
} // namespace DrumPatternOps

} // namespace angeldaw
