#include "DrumRackModel.h"
#include "ProjectModel.h"
#include "../audio/native/drums/DrumSynthPresets.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

int DrumRackModel::findSlotIndexForNote(int midiNote) const noexcept {
    for (size_t i = 0; i < slots.size(); ++i) {
        if (slots[i].midiNote == midiNote) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

int DrumRackModel::resolveControllerNoteToSlotIndex(int incomingMidiNote) const noexcept {
    const int exact = findSlotIndexForNote(incomingMidiNote);
    if (exact >= 0) return exact;
    if (!autoMapControllerPads || slots.empty()) return -1;

    const int n = static_cast<int>(slots.size());
    if (incomingMidiNote < baseMidiNote) {
        return ((incomingMidiNote % n) + n) % n;
    }
    return (incomingMidiNote - baseMidiNote) % n;
}

DrumRackModel DrumRackModel::createDefault8SlotKit() {
    return createFromKitPreset(0);
}

DrumRackModel DrumRackModel::createFromKitPreset(int kitIndex) {
    DrumRackModel rack;
    rack.enabled = true;
    rack.baseMidiNote = 36;
    rack.patternLengthBars = 1;
    rack.swingPercent = 8.0f;
    rack.globalVelocity = 0.85f;

    const auto& kits = getDrumRackKitPresets();
    if (!kits.empty()) {
        const int idx = std::clamp(kitIndex, 0, static_cast<int>(kits.size()) - 1);
        const auto& kit = kits[static_cast<size_t>(idx)];
        for (const auto& pad : kit.pads) {
            DrumSlotModel s;
            s.slotId = ProjectModel::generateId("dslot");
            s.name = pad.name;
            s.colorHex = pad.colorHex;
            s.midiNote = pad.midiNote;
            s.chokeGroup = pad.chokeGroup;
            s.sourceType = PadSourceType::DrumSynth;
            s.drumSynth = pad.params;
            s.rollSubdivision = (pad.params.model == DrumSynthModel::ClosedHat) ? 16 : 0;
            rack.slots.push_back(std::move(s));
        }
    }
    return rack;
}

namespace DrumPatternOps {

bool hasDrumStepAt(const MidiClip& clip, int midiNote, double stepBeat, double tolerance) {
    for (const auto& n : clip.notes) {
        if (n.muted) continue;
        if (n.pitch == midiNote && std::abs(n.startBeat - stepBeat) <= tolerance) {
            return true;
        }
    }
    return false;
}

void removeDrumStepsInRange(MidiClip& clip, int midiNote, double startBeat, double endBeat) {
    clip.notes.erase(
        std::remove_if(clip.notes.begin(), clip.notes.end(),
                       [&](const MidiNote& n) {
                           return n.pitch == midiNote && n.startBeat >= (startBeat - 1e-4) && n.startBeat < (endBeat - 1e-4);
                       }),
        clip.notes.end());
}

void setDrumStep(MidiClip& clip, int midiNote, double stepBeat, double stepLengthBeats, float velocity, float finePitchSemitones) {
    removeDrumStepsInRange(clip, midiNote, stepBeat, stepBeat + std::max(0.01, stepLengthBeats * 0.9));
    MidiNote n;
    n.id = ProjectModel::generateId("note");
    n.pitch = std::clamp(midiNote, 0, 127);
    n.startBeat = std::max(0.0, stepBeat);
    n.lengthBeats = std::max(0.03125, stepLengthBeats);
    n.velocity = std::clamp(velocity, 0.05f, 1.0f);
    n.finePitchSemitones = std::clamp(finePitchSemitones, -24.0f, 24.0f);
    clip.notes.push_back(std::move(n));
}

void toggleDrumStep(MidiClip& clip, int midiNote, double stepBeat, double stepLengthBeats, float velocity) {
    if (hasDrumStepAt(clip, midiNote, stepBeat, std::max(0.02, stepLengthBeats * 0.45))) {
        removeDrumStepsInRange(clip, midiNote, stepBeat - 0.01, stepBeat + std::max(0.02, stepLengthBeats * 0.9));
    } else {
        setDrumStep(clip, midiNote, stepBeat, stepLengthBeats, velocity, 0.0f);
    }
}

void applyDrumRoll(MidiClip& clip,
                   int midiNote,
                   double startBeat,
                   double spanBeats,
                   int subdivision,
                   float velocityStart,
                   float velocityEnd,
                   float pitchStartSemitones,
                   float pitchEndSemitones) {
    if (spanBeats <= 0.0 || subdivision <= 0) return;

    // 4 beats per bar: 1/16 -> 0.25 beats, 1/32 -> 0.125, 1/64 -> 0.0625, 1/12T -> 4/12 = 1/3 beat, 1/24T -> 1/6, 1/48T -> 1/12
    const double stepBeats = 4.0 / static_cast<double>(subdivision);
    const int count = std::max(1, static_cast<int>(std::floor((spanBeats + 1e-6) / stepBeats)));

    removeDrumStepsInRange(clip, midiNote, startBeat, startBeat + spanBeats);

    for (int i = 0; i < count; ++i) {
        const float t = (count > 1) ? static_cast<float>(i) / static_cast<float>(count - 1) : 0.0f;
        const float vel = std::clamp(velocityStart + t * (velocityEnd - velocityStart), 0.05f, 1.0f);
        const float semi = std::clamp(pitchStartSemitones + t * (pitchEndSemitones - pitchStartSemitones), -24.0f, 24.0f);

        MidiNote n;
        n.id = ProjectModel::generateId("note");
        n.pitch = std::clamp(midiNote, 0, 127);
        n.startBeat = startBeat + static_cast<double>(i) * stepBeats;
        n.lengthBeats = std::max(0.03125, stepBeats * 0.85);
        n.velocity = vel;
        n.finePitchSemitones = semi;
        clip.notes.push_back(std::move(n));
    }
}

void fillDrumRowEveryNSteps(MidiClip& clip,
                            int midiNote,
                            double patternBeats,
                            int everyNSteps,
                            double stepBeats,
                            float velocity) {
    clearDrumRow(clip, midiNote);
    const int stepCount = std::max(1, static_cast<int>(std::round(patternBeats / std::max(0.03125, stepBeats))));
    const int stride = std::max(1, everyNSteps);
    for (int i = 0; i < stepCount; i += stride) {
        setDrumStep(clip, midiNote, static_cast<double>(i) * stepBeats, stepBeats * 0.85, velocity, 0.0f);
    }
}

void clearDrumRow(MidiClip& clip, int midiNote) {
    clip.notes.erase(
        std::remove_if(clip.notes.begin(), clip.notes.end(),
                       [midiNote](const MidiNote& n) { return n.pitch == midiNote; }),
        clip.notes.end());
}

void duplicateDrumRowPattern(MidiClip& clip, int srcMidiNote, int dstMidiNote) {
    if (srcMidiNote == dstMidiNote) return;
    clearDrumRow(clip, dstMidiNote);
    std::vector<MidiNote> clones;
    for (const auto& n : clip.notes) {
        if (n.pitch == srcMidiNote) {
            MidiNote c = n;
            c.id = ProjectModel::generateId("note");
            c.pitch = std::clamp(dstMidiNote, 0, 127);
            clones.push_back(std::move(c));
        }
    }
    clip.notes.insert(clip.notes.end(), std::make_move_iterator(clones.begin()), std::make_move_iterator(clones.end()));
}

} // namespace DrumPatternOps

} // namespace angeldaw
