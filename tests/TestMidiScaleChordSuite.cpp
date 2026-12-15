#ifdef NDEBUG
#undef NDEBUG
#endif

#include "audio/MidiScaleChordProcessor.h"
#include "model/ProjectModel.h"
#include "model/ProjectSerializer.h"

#include <cassert>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <nlohmann/json.hpp>

using namespace angeldaw;

namespace {
void assertSortedValid(const MidiScaleChordProcessor::NoteList& notes) {
    assert(notes.count > 0);
    for (int i = 0; i < notes.count; ++i) {
        assert(notes.notes[static_cast<size_t>(i)] >= 0 && notes.notes[static_cast<size_t>(i)] <= 127);
        if (i > 0) assert(notes.notes[static_cast<size_t>(i - 1)] < notes.notes[static_cast<size_t>(i)]);
    }
}
}

int main() {
    const KeySignature cMinor{PitchClass::C, ScaleType::NaturalMinor};
    TrackMidiPerformanceConfig config;
    config.scaleMapEnabled = true;
    config.followProjectScale = true;
    const auto scale = MidiScaleChordProcessor::resolveScale(config, cMinor);

    const int whitePitches[] = {48, 50, 52, 53, 55, 57, 59, 60};
    const int expected[] = {48, 50, 51, 53, 55, 56, 58, 60};
    for (size_t i = 0; i < std::size(whitePitches); ++i) {
        bool muted = false;
        const int mapped = MidiScaleChordProcessor::mapNote(whitePitches[i], config, scale, muted);
        assert(!muted && mapped == expected[i]);
        assert(scale.pitchClassMask[static_cast<size_t>(mapped % 12)]);
    }

    config.whiteKeysMapToScale = false;
    bool muted = false;
    config.blackKeyMode = BlackKeyMode::SnapToScale;
    assert(MidiScaleChordProcessor::mapNote(49, config, scale, muted) == 50 && !muted);
    config.blackKeyMode = BlackKeyMode::PassThrough;
    assert(MidiScaleChordProcessor::mapNote(49, config, scale, muted) == 49 && !muted);
    config.blackKeyMode = BlackKeyMode::Mute;
    assert(MidiScaleChordProcessor::mapNote(49, config, scale, muted) == 49 && muted);

    config.scaleMapEnabled = false;
    const auto major = MidiScaleChordProcessor::resolveScale(config, {PitchClass::C, ScaleType::Major});
    const std::array<std::pair<ChordShape, std::array<int, 4>>, 6> shapes{{
        {ChordShape::Triad, {60, 64, 67, -1}},
        {ChordShape::Seventh, {60, 64, 67, 71}},
        {ChordShape::Sus2, {60, 62, 67, -1}},
        {ChordShape::Sus4, {60, 65, 67, -1}},
        {ChordShape::Add9, {60, 64, 67, 74}},
        {ChordShape::Octave, {60, 72, -1, -1}}
    }};
    for (const auto& [shape, expectedNotes] : shapes) {
        const auto result = MidiScaleChordProcessor::expandChord(60, shape, ChordVoicing::Root, major);
        assert(result.count == static_cast<int>(std::count_if(expectedNotes.begin(), expectedNotes.end(), [](int n) { return n >= 0; })));
        for (int i = 0; i < result.count; ++i) assert(result.notes[static_cast<size_t>(i)] == expectedNotes[static_cast<size_t>(i)]);
        assertSortedValid(result);
    }
    for (int v = 0; v <= static_cast<int>(ChordVoicing::BassOctave); ++v) {
        const auto result = MidiScaleChordProcessor::expandChord(60, ChordShape::Seventh,
            static_cast<ChordVoicing>(v), major);
        assertSortedValid(result);
    }

    config.chordShape = ChordShape::Triad;
    config.chordVoicing = ChordVoicing::Root;
    config.padBankMode = PadBankMode::ScaleDegrees;
    auto pad = MidiScaleChordProcessor::resolvePadChord(0, config, cMinor);
    assert(pad.count == 3 && pad.notes[0] == 48 && pad.notes[1] == 51 && pad.notes[2] == 55);
    auto octavePad = MidiScaleChordProcessor::resolvePadChord(7, config, cMinor);
    assert(octavePad.notes[0] == 60);
    config.padBankMode = PadBankMode::Progression;
    config.progressionPresetIndex = 0;
    pad = MidiScaleChordProcessor::resolvePadChord(1, config, cMinor);
    assert(pad.count == 3 && pad.notes[0] == 56 && pad.notes[1] == 60 && pad.notes[2] == 63);
    config.progressionPresetIndex = 3;
    pad = MidiScaleChordProcessor::resolvePadChord(2, config, cMinor);
    assertSortedValid(pad);
    config.pads[2].degreeOffset = 1;
    config.pads[2].rootOffsetSemitones = -12;
    config.pads[2].chordShape = ChordShape::Octave;
    config.pads[2].chordVoicing = ChordVoicing::BassOctave;
    pad = MidiScaleChordProcessor::resolvePadChord(2, config, cMinor);
    assertSortedValid(pad);

    // Stateful note-off mapping survives input note numbers becoming mapped chords.
    config = {};
    config.scaleMapEnabled = true;
    config.followProjectScale = true;
    config.whiteKeysMapToScale = false;
    config.chordModeEnabled = true;
    config.chordShape = ChordShape::Triad;
    juce::MidiBuffer input, output;
    input.ensureSize(256);
    output.ensureSize(4096);
    input.addEvent(juce::MidiMessage::noteOn(1, 60, 0.8f), 0);
    input.addEvent(juce::MidiMessage::noteOff(1, 60), 96);
    MidiScaleChordProcessor processor;
    processor.processBlock(input, output, config, cMinor, 48000.0, 128);
    int noteOns = 0, noteOffs = 0;
    for (const auto metadata : output) {
        if (metadata.getMessage().isNoteOn()) ++noteOns;
        if (metadata.getMessage().isNoteOff()) ++noteOffs;
    }
    assert(noteOns == 3 && noteOffs == 3);

    // ProjectSerializer round-trip and legacy config-absent defaults.
    const auto tmp = std::filesystem::temp_directory_path() / "angeldaw_midi_scale_chord_test";
    std::error_code ec;
    std::filesystem::remove_all(tmp, ec);
    ProjectModel project;
    auto& track = project.addTrack(TrackType::Midi, "MIDI Test");
    track.midiPerformance = config;
    auto& saved = track.midiPerformance;
    saved.scaleMapEnabled = true;
    saved.followProjectScale = false;
    saved.customRootNote = 9;
    saved.customScaleId = static_cast<int>(ScaleType::Dorian);
    saved.whiteKeysMapToScale = false;
    saved.blackKeyMode = BlackKeyMode::Mute;
    saved.chordModeEnabled = true;
    saved.chordShape = ChordShape::Add9;
    saved.chordVoicing = ChordVoicing::Drop2;
    saved.padChordsEnabled = true;
    saved.padBankMode = PadBankMode::Progression;
    saved.progressionPresetIndex = 2;
    saved.strumMs = 17.5f;
    saved.humanizePct = 11.25f;
    saved.recordExpandedChords = false;
    saved.pads[15].degreeOffset = 13;
    saved.pads[15].rootOffsetSemitones = -5;
    saved.pads[15].chordShape = ChordShape::Sus4;
    saved.pads[15].chordVoicing = ChordVoicing::BassOctave;
    assert(ProjectSerializer::saveProject(project, tmp));
    ProjectModel loaded;
    assert(ProjectSerializer::loadProject(tmp, loaded));
    const auto& got = loaded.tracks.front().midiPerformance;
    assert(got.scaleMapEnabled && !got.followProjectScale && got.customRootNote == 9);
    assert(got.customScaleId == static_cast<int>(ScaleType::Dorian) && !got.whiteKeysMapToScale);
    assert(got.blackKeyMode == BlackKeyMode::Mute && got.chordModeEnabled);
    assert(got.chordShape == ChordShape::Add9 && got.chordVoicing == ChordVoicing::Drop2);
    assert(got.padChordsEnabled && got.padBankMode == PadBankMode::Progression && got.progressionPresetIndex == 2);
    assert(std::abs(got.strumMs - 17.5f) < 1.0e-5f && std::abs(got.humanizePct - 11.25f) < 1.0e-5f);
    assert(!got.recordExpandedChords && got.pads[15].degreeOffset == 13);
    assert(got.pads[15].rootOffsetSemitones == -5 && got.pads[15].chordShape == ChordShape::Sus4);
    assert(got.pads[15].chordVoicing == ChordVoicing::BassOctave);

    const auto projectFile = tmp / "project.angeldaw.json";
    nlohmann::json legacy;
    { std::ifstream in(projectFile); in >> legacy; }
    legacy["tracks"][0].erase("midiPerformance");
    { std::ofstream outFile(projectFile); outFile << legacy.dump(2); }
    ProjectModel legacyLoaded;
    assert(ProjectSerializer::loadProject(tmp, legacyLoaded));
    const auto& defaults = legacyLoaded.tracks.front().midiPerformance;
    assert(!defaults.scaleMapEnabled && defaults.followProjectScale);
    assert(defaults.customRootNote == 0 && defaults.customScaleId == 0);
    assert(defaults.recordExpandedChords && !defaults.pads[0].degreeOffset);
    std::filesystem::remove_all(tmp, ec);

    std::cout << "TestMidiScaleChordSuite passed.\n";
    return 0;
}
