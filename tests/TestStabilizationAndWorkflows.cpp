#include "app/CommandManager.h"
#include "audio/AudioCache.h"
#include "audio/AudioGraphBuilder.h"
#include "audio/MidiSlideTranslator.h"
#include "audio/PluginProcessing.h"
#include "audio/dsp/FallbackSynth.h"
#include "audio/sandbox/SandboxedPluginInstance.h"
#include "model/ClipSegmentUtils.h"
#include "model/CompingUtils.h"
#include "model/PianoRollTransforms.h"
#include "model/ProjectCommands.h"
#include "model/ProjectModel.h"
#include "model/ProjectSerializer.h"
#include "model/ScaleEngine.h"

#include <cassert>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <limits>
#include <memory>

using namespace angeldaw;

#define CHECK(cond)                                                                                   \
    do {                                                                                              \
        if (!(cond)) {                                                                                \
            std::cerr << "FAILED: " << #cond << " at line " << __LINE__ << "\n";                      \
            std::exit(1);                                                                             \
        }                                                                                             \
    } while (0)

namespace {

class MultiBusNaNGuardPlugin : public juce::AudioPluginInstance {
public:
    explicit MultiBusNaNGuardPlugin(int maxBlock, int latency)
        : AudioPluginInstance(BusesProperties()
              .withInput("Input", juce::AudioChannelSet::stereo(), true)
              .withInput("Aux", juce::AudioChannelSet::stereo(), true)
              .withOutput("Output", juce::AudioChannelSet::stereo(), true)
              .withOutput("AuxOut", juce::AudioChannelSet::stereo(), true)),
          maxAllowedBlock_(maxBlock),
          latencySamples_(latency) {
        setLatencySamples(latencySamples_);
    }

    void fillInPluginDescription(juce::PluginDescription& d) const override {
        d.name = "MultiBusNaNGuardPlugin";
        d.pluginFormatName = "VST3";
    }
    const juce::String getName() const override { return "MultiBusNaNGuardPlugin"; }
    void prepareToPlay(double, int) override {}
    void releaseResources() override {}

    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override {
        ++calls;
        if (buffer.getNumSamples() > maxAllowedBlock_) {
            exceededMaxBlock = true;
        }
        // Verify aux channels 2..N-1 are zero-cleared before processBlock
        for (int ch = 2; ch < buffer.getNumChannels(); ++ch) {
            for (int i = 0; i < buffer.getNumSamples(); ++i) {
                if (std::abs(buffer.getSample(ch, i)) > 1e-6f) {
                    sawNonZeroAux = true;
                }
            }
        }
        // Inject NaN/Inf at sample 0 to verify sanitization
        if (buffer.getNumSamples() > 1) {
            buffer.setSample(0, 0, std::numeric_limits<float>::quiet_NaN());
            buffer.setSample(1, 0, std::numeric_limits<float>::infinity());
        }
    }

    double getTailLengthSeconds() const override { return 0.0; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override {}
    void setStateInformation(const void*, int) override {}

    int calls = 0;
    bool exceededMaxBlock = false;
    bool sawNonZeroAux = false;

private:
    int maxAllowedBlock_ = 128;
    int latencySamples_ = 0;
};

void testPdcAuxZeroingChunkingAndNaNSanitization() {
    MultiBusNaNGuardPlugin proc(128, 64);
    proc.prepareToPlay(44100.0, 128);

    juce::AudioBuffer<float> stereo(2, 300);
    for (int ch = 0; ch < 2; ++ch) {
        for (int i = 0; i < 300; ++i) stereo.setSample(ch, i, 0.5f);
    }
    // Pre-dirty scratch channels 2..3 to confirm processHostedPlugin zero-clears them
    juce::AudioBuffer<float> scratch(4, 300);
    for (int ch = 2; ch < 4; ++ch) {
        for (int i = 0; i < 300; ++i) scratch.setSample(ch, i, 9.9f);
    }
    juce::MidiBuffer midi;

    processHostedPlugin(proc, stereo, 300, midi, scratch, nullptr, 1.0f, 128);
    CHECK(proc.calls == 3); // 128 + 128 + 44
    CHECK(!proc.exceededMaxBlock);
    CHECK(!proc.sawNonZeroAux);
    CHECK(std::isfinite(stereo.getSample(0, 0)) && stereo.getSample(0, 0) == 0.0f);
    CHECK(std::isfinite(stereo.getSample(1, 0)) && stereo.getSample(1, 0) == 0.0f);
    CHECK(std::abs(stereo.getSample(0, 1) - 0.5f) < 1e-5f);

    // PdcDelayLine exactness check
    PdcDelayLine pdc;
    pdc.prepare(16, 64);
    juce::AudioBuffer<float> buf(2, 64);
    buf.clear();
    buf.setSample(0, 0, 1.0f);
    buf.setSample(1, 0, -1.0f);
    pdc.processInPlace(buf, 64);
    CHECK(std::abs(buf.getSample(0, 16) - 1.0f) < 1e-6f);
    CHECK(std::abs(buf.getSample(1, 16) + 1.0f) < 1e-6f);
    std::cout << "[PASS] PDC, aux channel zeroing, sub-block chunking, and NaN/Inf sanitization\n";
}

void testSandboxedPluginCrashIsolation() {
    juce::PluginDescription desc;
    desc.name = "TestSandboxedVST3";
    desc.pluginFormatName = "VST3";
    desc.isInstrument = false;

    SandboxedPluginInstance inst(desc, 44100.0, 256, "VST3", "fake.vst3");
    inst.simulateCrashForTesting();
    CHECK(inst.isCrashed());

    juce::AudioBuffer<float> audio(2, 256);
    for (int ch = 0; ch < 2; ++ch) {
        for (int i = 0; i < 256; ++i) audio.setSample(ch, i, 0.75f);
    }
    juce::MidiBuffer midi;
    inst.processBlock(audio, midi);
    for (int ch = 0; ch < 2; ++ch) {
        for (int i = 0; i < 256; ++i) {
            CHECK(audio.getSample(ch, i) == 0.0f);
        }
    }
    std::cout << "[PASS] SandboxedPluginInstance crash isolation outputs clean silence without stall\n";
}

void testQuickSwipeCompingAndSerialization() {
    // Equal-power crossfade math check
    for (int i = 0; i <= 10; ++i) {
        const double t = static_cast<double>(i) / 10.0;
        const double fi = CompingUtils::equalPowerFadeIn(t);
        const double fo = CompingUtils::equalPowerFadeOut(t);
        CHECK(std::abs((fi * fi + fo * fo) - 1.0) < 1e-6);
    }

    ProjectModel proj;
    auto& t = proj.addTrack(TrackType::Audio, "Lead Vocal");

    TakeLane t1;
    t1.id = "take_1";
    t1.name = "Take 1";
    t1.colorHex = "#4EA8A1";
    AudioClip c1;
    c1.id = "c1";
    c1.startBeat = 0.0;
    c1.lengthBeats = 8.0;
    c1.relativeFilePath = "./recordings/t1.wav";
    t1.audioClips.push_back(c1);

    TakeLane t2;
    t2.id = "take_2";
    t2.name = "Take 2";
    t2.colorHex = "#E09F3E";
    AudioClip c2 = c1;
    c2.id = "c2";
    c2.relativeFilePath = "./recordings/t2.wav";
    t2.audioClips.push_back(c2);

    t.takeLanes.push_back(t1);
    t.takeLanes.push_back(t2);
    t.takeLanesExpanded = true;

    CompingUtils::applySwipeToCompRegions(t, "take_1", 0.0, 8.0, 7.5);
    CompingUtils::applySwipeToCompRegions(t, "take_2", 2.0, 6.0, 7.5);
    CHECK(t.compRegions.size() == 3);
    CHECK(t.compRegions[0].takeLaneId == "take_1" && std::abs(t.compRegions[0].endBeat - 2.0) < 1e-6);
    CHECK(t.compRegions[1].takeLaneId == "take_2" && std::abs(t.compRegions[1].startBeat - 2.0) < 1e-6 && std::abs(t.compRegions[1].endBeat - 6.0) < 1e-6);
    CHECK(t.compRegions[2].takeLaneId == "take_1" && std::abs(t.compRegions[2].startBeat - 6.0) < 1e-6);
    CHECK(t.audioClips.size() == 3);

    const auto tmpDir = std::filesystem::temp_directory_path() / "angeldaw_test_comping";
    std::error_code ec;
    std::filesystem::remove_all(tmpDir, ec);
    CHECK(ProjectSerializer::saveProject(proj, tmpDir));
    ProjectModel loaded;
    CHECK(ProjectSerializer::loadProject(tmpDir, loaded));
    CHECK(loaded.tracks.size() == 1);
    CHECK(loaded.tracks[0].takeLanes.size() == 2);
    CHECK(loaded.tracks[0].compRegions.size() == 3);
    std::filesystem::remove_all(tmpDir, ec);
    std::cout << "[PASS] Quick-swipe comping splice generation, equal-power crossfades, and serialization\n";
}

void testBitwigClipEditorSegmentsAndUndo() {
    ProjectModel proj;
    auto& t = proj.addTrack(TrackType::Audio, "Chopped Vox");
    AudioClip ac;
    ac.id = "clip_chop";
    ac.sourceId = "src_chop";
    ac.relativeFilePath = "./samples/test_chop.wav";
    ac.startBeat = 0.0;
    ac.lengthBeats = 4.0;
    ac.warped = true;
    ac.sourceBpm = 120.0;
    t.audioClips.push_back(ac);

    const auto beforeSnap = ProjectStateSnapshot::capture(proj);
    auto& clip = proj.tracks[0].audioClips[0];
    ClipSegmentUtils::ensureSegmentsInitialized(clip);
    CHECK(clip.segments.size() == 1);
    CHECK(ClipSegmentUtils::splitSegmentAtBeat(clip, 2.0));
    CHECK(clip.segments.size() == 2);
    ClipSegmentUtils::reverseSegments(clip, { 1 });
    CHECK(!clip.segments[0].reversed && clip.segments[1].reversed);
    ClipSegmentUtils::toggleMuteSegments(clip, { 0 });
    CHECK(clip.segments[0].muted);
    const auto afterSnap = ProjectStateSnapshot::capture(proj);
    proj.executeCommand(std::make_unique<ProjectSnapshotCommand>("Chop & Reverse", beforeSnap, afterSnap));
    CHECK(proj.tracks[0].audioClips[0].segments.size() == 2);

    proj.undo();
    CHECK(proj.tracks[0].audioClips[0].segments.empty());
    proj.redo();
    CHECK(proj.tracks[0].audioClips[0].segments.size() == 2);
    CHECK(proj.tracks[0].audioClips[0].segments[1].reversed);

    // Render segmented buffer via AudioClipCache with micro-crossfade
    AudioClipCache cache;
    auto raw = std::make_shared<juce::AudioBuffer<float>>(2, 88200);
    for (int i = 0; i < 88200; ++i) {
        const float v = static_cast<float>(i) / 88200.0f;
        raw->setSample(0, i, v);
        raw->setSample(1, i, v);
    }
    cache.registerBuffer(clip.relativeFilePath, raw, 44100.0);
    auto rendered = cache.getWarpedBufferForClip(proj.tracks[0].audioClips[0], 120.0, 44100.0);
    CHECK(rendered && rendered->getNumSamples() > 0);
    // First half is muted -> silence; second half is reversed -> non-zero
    CHECK(std::abs(rendered->getSample(0, 1000)) < 1e-6f);
    CHECK(std::abs(rendered->getSample(0, rendered->getNumSamples() - 1000)) > 0.05f);

    const auto tmpDir = std::filesystem::temp_directory_path() / "angeldaw_test_segments";
    std::error_code ec;
    std::filesystem::remove_all(tmpDir, ec);
    CHECK(ProjectSerializer::saveProject(proj, tmpDir));
    ProjectModel loaded;
    CHECK(ProjectSerializer::loadProject(tmpDir, loaded));
    CHECK(loaded.tracks[0].audioClips[0].segments.size() == 2);
    CHECK(loaded.tracks[0].audioClips[0].segments[0].muted);
    CHECK(loaded.tracks[0].audioClips[0].segments[1].reversed);
    std::filesystem::remove_all(tmpDir, ec);
    std::cout << "[PASS] Bitwig-style Clip Editor internal segments, Undo/Redo, micro-crossfade render, and serialization\n";
}

void testScaleLockedChordsAnd808Slides() {
    const KeySignature cMinor{ PitchClass::C, ScaleType::NaturalMinor };
    // Verify diatonic triads across all 7 degrees of C Natural Minor:
    // C-Eb-G, D-F-Ab, Eb-G-Bb, F-Ab-C, G-Bb-D, Ab-C-Eb, Bb-D-F
    const int roots[7] = { 60, 62, 63, 65, 67, 68, 70 };
    const int expected[7][3] = {
        { 60, 63, 67 },
        { 62, 65, 68 },
        { 63, 67, 70 },
        { 65, 68, 72 },
        { 67, 70, 74 },
        { 68, 72, 75 },
        { 70, 74, 77 }
    };
    for (int d = 0; d < 7; ++d) {
        const auto pitches = PianoRollTransforms::getDiatonicChordPitches(roots[d], ChordStampType::Major, cMinor);
        CHECK(pitches.size() == 3);
        CHECK(pitches[0] == expected[d][0] && pitches[1] == expected[d][1] && pitches[2] == expected[d][2]);
    }

    // FallbackSynth Bass808 sequential slides
    FallbackSynth synth;
    synth.setVoiceType(FallbackVoiceType::Bass808);
    synth.prepare(44100.0);
    synth.noteOnDetailed(36, 1.0f, 0.0f, 0.0f);
    juce::AudioBuffer<float> buf(2, 512);
    buf.clear();
    synth.renderRange(buf, 0, 512);
    synth.triggerSlide(48, 0.0f, 0.05);
    buf.clear();
    synth.renderRange(buf, 0, 512);
    float maxAbs = 0.0f;
    for (int i = 0; i < 512; ++i) maxAbs = std::max(maxAbs, std::abs(buf.getSample(0, i)));
    CHECK(maxAbs > 0.05f);

    // MidiSlideTranslator VST3 pitch bend translation + reset on parent noteOff
    std::vector<RuntimeMidiNote> notes;
    RuntimeMidiNote parent;
    parent.pitch = 36;
    parent.startSample = 0;
    parent.endSample = 1000;
    parent.velocity = 0.9f;
    parent.slide = false;

    RuntimeMidiNote slide;
    slide.pitch = 48; // +12 semitones
    slide.startSample = 200;
    slide.endSample = 600;
    slide.velocity = 0.9f;
    slide.slide = true;
    notes.push_back(parent);
    notes.push_back(slide);

    juce::MidiBuffer outMidi;
    std::array<bool, 128> active{};
    MidiSlideTranslator::translateBlock(notes, 0, 1100, outMidi, &active, 12.0f, 1, 16);

    bool sawNoteOn = false;
    bool sawTopBend = false;
    bool sawResetBend = false;
    bool sawNoteOff = false;
    for (const auto meta : outMidi) {
        const auto m = meta.getMessage();
        if (m.isNoteOn() && m.getNoteNumber() == 36) sawNoteOn = true;
        if (m.isPitchWheel() && m.getPitchWheelValue() >= 16300) sawTopBend = true;
        if (m.isPitchWheel() && meta.samplePosition == 1000 && m.getPitchWheelValue() == 8192) sawResetBend = true;
        if (m.isNoteOff() && m.getNoteNumber() == 36) sawNoteOff = true;
    }
    CHECK(sawNoteOn && sawTopBend && sawResetBend && sawNoteOff);
    std::cout << "[PASS] Scale-locked diatonic chords and FL-style 808 slides (FallbackSynth + VST3 PitchBend)\n";
}

void testPanelAutoCloseStateMachine() {
    AngelDawCommandManager cm;
    TrackModel audioTrk;
    audioTrk.id = "t_aud";
    audioTrk.type = TrackType::Audio;

    TrackModel midiTrk;
    midiTrk.id = "t_mid";
    midiTrk.type = TrackType::Midi;
    midiTrk.drumRack.enabled = false;

    TrackModel drumTrk;
    drumTrk.id = "t_drm";
    drumTrk.type = TrackType::Midi;
    drumTrk.drumRack.enabled = true;

    cm.openClipEditorForTrackType(TrackType::Audio);
    CHECK(cm.getPanelState().audioClipEditorVisible);
    cm.validatePanelsForTrack(&midiTrk);
    CHECK(!cm.getPanelState().audioClipEditorVisible);

    cm.openClipEditorForTrackType(TrackType::Midi);
    CHECK(cm.getPanelState().pianoRollVisible);
    cm.validatePanelsForTrack(&audioTrk);
    CHECK(!cm.getPanelState().pianoRollVisible);

    cm.openDrumSequencer();
    CHECK(cm.getPanelState().drumSequencerVisible);
    cm.validatePanelsForTrack(&midiTrk);
    CHECK(!cm.getPanelState().drumSequencerVisible);

    cm.openDrumSequencer();
    cm.validatePanelsForTrack(&drumTrk);
    CHECK(cm.getPanelState().drumSequencerVisible);

    // Null track (last track deleted) closes all clip/sequencer panels
    cm.validatePanelsForTrack(nullptr);
    CHECK(!cm.getPanelState().audioClipEditorVisible);
    CHECK(!cm.getPanelState().pianoRollVisible);
    CHECK(!cm.getPanelState().drumSequencerVisible);
    std::cout << "[PASS] Bottom panel auto-close state machine on track switch and delete\n";
}

} // namespace

int main() {
    juce::ScopedJuceInitialiser_GUI juceInit;
    testPdcAuxZeroingChunkingAndNaNSanitization();
    testSandboxedPluginCrashIsolation();
    testQuickSwipeCompingAndSerialization();
    testBitwigClipEditorSegmentsAndUndo();
    testScaleLockedChordsAnd808Slides();
    testPanelAutoCloseStateMachine();
    std::cout << "TestStabilizationAndWorkflows passed.\n";
    return 0;
}
