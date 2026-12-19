#include "../src/audio/AudioGraphBuilder.h"
#include "../src/audio/dsp/StockDevices.h"
#include "../src/model/DrumRackModel.h"
#include "../src/model/GroovePool.h"
#include "../src/model/ProjectModel.h"
#include "../src/model/ProjectSerializer.h"

#include <cassert>
#include <cmath>
#include <filesystem>
#include <iostream>

using namespace angeldaw;

namespace {

void testMidiToRowMappingAndRolls() {
    DrumRackModel rack = DrumRackModel::createDefault8SlotKit();
    assert(rack.slots.size() == 8);
    assert(rack.findSlotIndexForNote(36) == 0);
    assert(rack.findSlotIndexForNote(39) == 3);
    assert(rack.findSlotIndexForNote(99) == -1);

    MidiClip clip;
    clip.id = "mc_test";
    clip.lengthBeats = 4.0;

    // Toggle step on/off
    DrumPatternOps::toggleDrumStep(clip, 36, 0.0, 0.25, 0.9f);
    assert(DrumPatternOps::hasDrumStepAt(clip, 36, 0.0));
    DrumPatternOps::toggleDrumStep(clip, 36, 0.0, 0.25, 0.9f);
    assert(!DrumPatternOps::hasDrumStepAt(clip, 36, 0.0));

    // Fill every 4 steps (4 hits in 4 beats at 1/16 = 0.25)
    DrumPatternOps::fillDrumRowEveryNSteps(clip, 36, 4.0, 4, 0.25, 0.85f);
    assert(clip.notes.size() == 4);

    // Apply 1/32 roll over 1.0 beat -> 8 hits with velocity & pitch ramp
    DrumPatternOps::applyDrumRoll(clip, 38, 1.0, 1.0, 32, 0.2f, 1.0f, 0.0f, 7.0f);
    std::vector<MidiNote> row38;
    for (const auto& n : clip.notes) {
        if (n.pitch == 38) row38.push_back(n);
    }
    assert(row38.size() == 8);
    assert(row38.front().velocity < row38.back().velocity);
    assert(std::abs(row38.front().finePitchSemitones - 0.0f) < 1e-4f);
    assert(std::abs(row38.back().finePitchSemitones - 7.0f) < 1e-4f);

    // Clear row
    DrumPatternOps::clearDrumRow(clip, 38);
    for (const auto& n : clip.notes) assert(n.pitch != 38);

    std::cout << "[PASS] Drum MIDI-to-row mapping & roll/ramp generation\n";
}

void testPerRowFxIsolationAndRackSumming() {
    ProjectModel proj;
    auto& trk = proj.addTrack(TrackType::Midi, "Drums");
    trk.drumRack = DrumRackModel::createDefault8SlotKit();

    // Add a Saturator FX on row 0 (808 Kick, note 36) with -18 dB output gain
    PluginSlotModel row0Fx;
    row0Fx.slotId = "row0_sat";
    row0Fx.pluginId = "stock:saturator";
    row0Fx.pluginName = "Saturator";
    trk.drumRack.slots[0].fxSlots.push_back(row0Fx);

    auto sat = createStockPluginInstance("stock:saturator");
    sat->getParameters()[2]->setValue(0.0f); // mix 0%
    sat->getParameters()[3]->setValue(0.0f); // output -18 dB
    sat->prepareToPlay(44100.0, 512);

    // Trigger only row 1 (Snare, note 37) -> row 0 FX must NOT attenuate row 1!
    MidiClip clip;
    clip.id = "c1";
    clip.lengthBeats = 4.0;
    clip.notes.push_back({ "n1", 37, 0.0, 0.25, 0.9f });
    trk.midiClips.push_back(clip);

    auto snapNoRackMute = AudioGraphBuilder::buildSnapshot(
        proj, 44100.0, 512,
        [&](const std::string& id) { return (id == "row0_sat") ? sat : nullptr; },
        nullptr);

    juce::AudioBuffer<float> outRow1(2, 512);
    AudioGraphBuilder::renderBlock(*snapNoRackMute, outRow1, 512);
    const float row1Rms = outRow1.getRMSLevel(0, 0, 512);
    assert(row1Rms > 0.01f);

    // Now mute rack-wide Utility -> must silence ALL rows!
    trk.drumRack.rackUtility.mute = true;
    auto snapMuted = AudioGraphBuilder::buildSnapshot(
        proj, 44100.0, 512,
        [&](const std::string& id) { return (id == "row0_sat") ? sat : nullptr; },
        nullptr);
    juce::AudioBuffer<float> outMuted(2, 512);
    AudioGraphBuilder::renderBlock(*snapMuted, outMuted, 512);
    assert(outMuted.getRMSLevel(0, 0, 512) < 1e-6f);

    std::cout << "[PASS] DrumRack per-row FX isolation & rack-wide Utility summing\n";
}

void testDrumRackSerializationRoundTrip() {
    ProjectModel proj;
    auto& trk = proj.addTrack(TrackType::Midi, "DrumKit");
    trk.drumRack = DrumRackModel::createDefault8SlotKit();
    trk.drumRack.patternLengthBars = 2;
    trk.drumRack.swingPercent = 32.0f;
    trk.drumRack.slots[0].gainDb = -3.5f;
    trk.drumRack.slots[0].chokeGroup = 2;
    trk.drumRack.rackUtility.bassMonoEnabled = true;

    const auto tmpDir = std::filesystem::temp_directory_path() / "angeldaw_test_drum_serial";
    std::filesystem::remove_all(tmpDir);
    assert(ProjectSerializer::saveProject(proj, tmpDir));

    ProjectModel loaded;
    assert(ProjectSerializer::loadProject(tmpDir, loaded));
    assert(loaded.tracks.size() == 1);
    assert(loaded.tracks[0].drumRack.enabled);
    assert(loaded.tracks[0].drumRack.patternLengthBars == 2);
    assert(std::abs(loaded.tracks[0].drumRack.swingPercent - 32.0f) < 1e-4f);
    assert(loaded.tracks[0].drumRack.slots.size() == 8);
    assert(std::abs(loaded.tracks[0].drumRack.slots[0].gainDb - (-3.5f)) < 1e-4f);
    assert(loaded.tracks[0].drumRack.slots[0].chokeGroup == 2);
    assert(loaded.tracks[0].drumRack.rackUtility.bassMonoEnabled);
    std::filesystem::remove_all(tmpDir);

    std::cout << "[PASS] DrumRack serialization round-trip\n";
}

void testControllerPadAutoMapping() {
    DrumRackModel rack = DrumRackModel::createDefault8SlotKit();
    assert(rack.autoMapControllerPads);
    // Exact Bank A match (36..43 -> rows 0..7)
    assert(rack.resolveControllerNoteToSlotIndex(36) == 0);
    assert(rack.resolveControllerNoteToSlotIndex(43) == 7);
    // Bank B / higher octave controller pads auto-map onto assigned rows
    assert(rack.resolveControllerNoteToSlotIndex(44) == 0);
    assert(rack.resolveControllerNoteToSlotIndex(51) == 7);
    assert(rack.resolveControllerNoteToSlotIndex(52) == 0);
    // Lower octave / raw pad indices auto-map cleanly
    assert(rack.resolveControllerNoteToSlotIndex(0) == 4);
    assert(rack.resolveControllerNoteToSlotIndex(28) == 0);

    // When disabled, non-matching notes return -1
    rack.autoMapControllerPads = false;
    assert(rack.resolveControllerNoteToSlotIndex(36) == 0);
    assert(rack.resolveControllerNoteToSlotIndex(44) == -1);

    std::cout << "[PASS] DrumRack MIDI controller pad auto-mapping\n";
}

void testPhase4EuclideanAndGrooveExtraction() {
    MidiClip clip;
    clip.lengthBeats = 4.0;
    DrumPatternOps::generateEuclideanRow(clip, 36, 5, 16, 0, 0.25, 0.9f);
    if (clip.notes.size() != 5) {
        std::cerr << "FAIL: Euclidean(5,16) expected 5 notes, got " << clip.notes.size() << "\n";
        std::exit(1);
    }
    const GrooveTemplate extracted = GroovePool::extractGrooveFromTransients(
        "TestBreak", { 0.0, 0.29, 0.5, 0.79, 1.0 }, { 1.1f, 0.7f, 1.0f, 0.75f, 1.05f }, 0.25);
    if (extracted.defaultSwingPercent < 30.0f) {
        std::cerr << "FAIL: Expected swing > 30% from delayed offbeats, got " << extracted.defaultSwingPercent << "\n";
        std::exit(1);
    }
    if (extracted.accentOdd <= extracted.accentEven) {
        std::cerr << "FAIL: Expected odd accent > even accent\n";
        std::exit(1);
    }
    std::cout << "[PASS] Phase 4 Euclidean generator & Groove extraction\n";
}

} // namespace

int main() {
    testMidiToRowMappingAndRolls();
    testPerRowFxIsolationAndRackSumming();
    testDrumRackSerializationRoundTrip();
    testControllerPadAutoMapping();
    testPhase4EuclideanAndGrooveExtraction();
    return 0;
}
