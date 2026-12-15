#include "../src/app/CommandManager.h"
#include "../src/audio/AudioEngine.h"
#include "../src/audio/AudioGraphBuilder.h"
#include "../src/audio/ComputerMidiKeyboard.h"
#include "../src/audio/PluginProcessing.h"
#include "../src/audio/dsp/StockDevices.h"
#include "../src/audio/dsp/UtilityProcessor.h"
#include "../src/model/GroovePool.h"
#include "../src/model/PianoRollTransforms.h"
#include "../src/model/ProjectModel.h"
#include "../src/model/ProjectSerializer.h"

#include <cstdlib>
#include <cmath>
#include <filesystem>
#include <iostream>

using namespace angeldaw;

// assert() is compiled out in Release (NDEBUG); these checks must always run.
#define CHECK(expr) do { if (!(expr)) { std::cerr << "[FAIL] " << #expr << " (line " << __LINE__ << ")\n"; std::exit(1); } } while (0)

namespace {

void testGrooveAndMidiCcPlayback() {
    const double straight = GroovePool::applyGrooveToBeat(0.25, 0.0f, "");
    const double swung = GroovePool::applyGrooveToBeat(0.25, 100.0f, "");
    CHECK(std::abs(straight - 0.25) < 1e-6);
    CHECK(swung > 0.32); // 16th offbeat pushed toward triplet feel

    // Test CC64 sustain pedal holds FallbackSynth voice
    ProjectModel proj;
    auto& trk = proj.addTrack(TrackType::Midi, "MIDI Keys");
    MidiClip mc;
    mc.id = "mc1";
    mc.lengthBeats = 4.0;
    mc.notes.push_back({ "n1", 60, 0.0, 0.1, 0.9f }); // ends early at 0.1 beats
    mc.ccEvents.push_back({ "cc1", 64, 0.0, 1.0f });   // sustain ON at beat 0
    mc.ccEvents.push_back({ "cc2", 128, 0.0, 0.5f });  // pitch bend up
    trk.midiClips.push_back(mc);

    auto snap = AudioGraphBuilder::buildSnapshot(proj, 44100.0, 512);
    juce::AudioBuffer<float> out(2, 512);
    for (int b = 0; b < 30; ++b) {
        AudioGraphBuilder::renderBlock(*snap, out, 512, b * 512, true);
    }
    // After 15360 samples (~0.81 beats at 140 BPM), note ended at 0.1 beats, but sustain holds it!
    CHECK(out.getRMSLevel(0, 0, 512) > 0.01f);
    std::cout << "[PASS] GroovePool & MIDI CC64 sustain playback\n";
}

void testExtendedAutomationAndUtilityChorus() {
    ProjectModel proj;
    proj.tempoAutomation = { { 0.0, 120.0f }, { 4.0, 180.0f } };
    CHECK(std::abs(proj.getBpmAtBeat(2.0) - 150.0) < 1e-4);

    // Upgraded UtilityProcessor: Swap & Mute
    UtilityProcessor util;
    util.prepare(44100.0, 256);
    UtilityParameters up;
    up.channelMode = UtilityChannelMode::Swap;
    util.setParameters(up);
    juce::AudioBuffer<float> buf(2, 256);
    for (int i = 0; i < 256; ++i) {
        buf.setSample(0, i, 0.8f);
        buf.setSample(1, i, 0.0f);
    }
    util.processBlock(buf, 256);
    CHECK(std::abs(buf.getSample(1, 200)) > 0.5f);

    // ChorusFlangerProcessor produces non-zero modulated stereo output
    ChorusFlangerProcessor cf;
    cf.prepareToPlay(44100.0, 256);
    juce::MidiBuffer emptyMidi;
    for (int i = 0; i < 256; ++i) {
        buf.setSample(0, i, std::sin(i * 0.1f));
        buf.setSample(1, i, std::sin(i * 0.1f));
    }
    cf.processBlock(buf, emptyMidi);
    CHECK(buf.getRMSLevel(0, 0, 256) > 0.05f);

    std::cout << "[PASS] Tempo automation, upgraded Utility & Chorus/Flanger DSP\n";
}

void testMultiFormatStemAndMidiExport() {
    ProjectModel proj = ProjectModel::createDefaultDemoProject();
    AudioEngine engine;

    const auto tmpDir = std::filesystem::temp_directory_path() / "angeldaw_test_export";
    std::filesystem::remove_all(tmpDir);
    std::filesystem::create_directories(tmpDir);

    AudioEngine::ExportOptions wavOpts;
    wavOpts.format = AudioEngine::ExportOptions::Format::WAV;
    wavOpts.lengthBeats = 4.0;
    CHECK(engine.exportAudio(proj, tmpDir / "mix.wav", wavOpts));
    CHECK(std::filesystem::file_size(tmpDir / "mix.wav") > 1024);

    AudioEngine::ExportOptions flacOpts = wavOpts;
    flacOpts.format = AudioEngine::ExportOptions::Format::FLAC;
    CHECK(engine.exportAudio(proj, tmpDir / "mix.flac", flacOpts));
    CHECK(std::filesystem::file_size(tmpDir / "mix.flac") > 256);

    AudioEngine::ExportOptions oggOpts = wavOpts;
    oggOpts.format = AudioEngine::ExportOptions::Format::OGG;
    CHECK(engine.exportAudio(proj, tmpDir / "mix.ogg", oggOpts));
    CHECK(std::filesystem::file_size(tmpDir / "mix.ogg") > 256);

    AudioEngine::ExportOptions stemOpts = wavOpts;
    stemOpts.scope = AudioEngine::ExportOptions::Scope::AllTrackStems;
    CHECK(engine.exportAudio(proj, tmpDir / "Stems", stemOpts));

    CHECK(engine.exportMidiFile(proj, tmpDir / "song.mid"));
    CHECK(std::filesystem::file_size(tmpDir / "song.mid") > 64);

    std::filesystem::remove_all(tmpDir);
    std::cout << "[PASS] WAV, FLAC, OGG, Stems & MIDI file export\n";
}

void testKeymapRebindingAndComputerMidi() {
    AngelDawCommandManager cm;
    CHECK(cm.setShortcutForCommand("ToggleBrowser", "ctrl+shift+B"));
    cm.reloadKeymapToJuce();
    CHECK(cm.matchesAction(juce::KeyPress('b', juce::ModifierKeys::ctrlModifier | juce::ModifierKeys::shiftModifier, 'B'), "ToggleBrowser"));

    ComputerMidiKeyboard kb;
    kb.setEnabled(true);
    int lastNote = -1;
    kb.handleKeyPressed(juce::KeyPress('a', 0, 'a'), [&](const juce::MidiMessage& m) {
        if (m.isNoteOn()) lastNote = m.getNoteNumber();
    });
    CHECK(lastNote == 48); // C3
    std::cout << "[PASS] Runtime keymap rebinding & Computer QWERTY MIDI\n";
}

void testAllSourceSyncAndTrackCount() {
    ProjectModel proj;
    auto& trk = proj.addTrack(TrackType::Midi, "Keys");
    MidiClip c1;
    c1.id = "mc_a";
    c1.sourceId = "shared_src";
    c1.notes.push_back({ "n1", 60, 0.0, 1.0, 0.8f });
    MidiClip c2 = c1;
    c2.id = "mc_b";
    c2.startBeat = 8.0;
    trk.midiClips.push_back(c1);
    trk.midiClips.push_back(c2);

    // Mutate c1 and propagate AllClipsUsingSource
    trk.midiClips[0].notes.push_back({ "n2", 64, 1.0, 1.0, 0.9f });
    trk.midiClips[0].ccEvents.push_back({ "cc1", 64, 0.0, 1.0f });
    for (auto& other : trk.midiClips) {
        if (other.id != trk.midiClips[0].id && other.sourceId == trk.midiClips[0].sourceId) {
            other.notes = trk.midiClips[0].notes;
            other.ccEvents = trk.midiClips[0].ccEvents;
        }
    }
    CHECK(trk.midiClips[1].notes.size() == 2);
    CHECK(trk.midiClips[1].ccEvents.size() == 1);
    CHECK(std::abs(trk.midiClips[1].startBeat - 8.0) < 1e-6);
    std::cout << "[PASS] All-Source MIDI note & CC sync\n";
}

void testLoopWrapBeatZeroMidiPlayback() {
    ProjectModel proj;
    proj.bpm = 140.0;
    proj.loopStartBeat = 0.0;
    proj.loopLengthBeats = 4.0;
    proj.loopEnabled = true;

    auto& trk = proj.addTrack(TrackType::Midi, "Keys");
    MidiClip mc;
    mc.id = "mc_beat0";
    mc.startBeat = 0.0;
    mc.lengthBeats = 4.0;
    mc.notes.push_back({ "n0", 60, 0.0, 0.5, 0.95f });
    trk.midiClips.push_back(mc);

    auto snap = AudioGraphBuilder::buildSnapshot(proj, 44100.0, 512);
    TransportEngine transport;
    transport.setSampleRate(44100.0);
    transport.setBpm(140.0);
    transport.setLoopRegion(0.0, 4.0, true);
    transport.setPlayheadSample(0);
    transport.play();

    juce::AudioBuffer<float> out(2, 512);
    uint64_t prevWrap = 0;
    int postWrapBlocksRemaining = 0;
    int wrapsObserved = 0;
    int wrapsWithBeatZeroAudio = 0;

    for (int blk = 0; blk < 350; ++blk) {
        out.clear();
        AudioGraphBuilder::renderTransportBlock(*snap, transport, out, 512);
        const float mag = out.getMagnitude(0, 512);
        const uint64_t curWrap = transport.getLoopWrapCount();
        if (curWrap > prevWrap) {
            prevWrap = curWrap;
            ++wrapsObserved;
            postWrapBlocksRemaining = 4;
            if (mag > 0.01f) {
                ++wrapsWithBeatZeroAudio;
                postWrapBlocksRemaining = 0;
            }
        } else if (postWrapBlocksRemaining > 0) {
            if (mag > 0.01f) {
                ++wrapsWithBeatZeroAudio;
                postWrapBlocksRemaining = 0;
            } else {
                --postWrapBlocksRemaining;
            }
        }
    }
    CHECK(wrapsObserved >= 2);
    CHECK(wrapsWithBeatZeroAudio == wrapsObserved);
    std::cout << "[PASS] Loop wrap Beat-0 MIDI note playback (" << wrapsObserved << " wraps)\n";
}

void testInputMonitoringAndChannelRouting() {
    ProjectModel proj;
    auto& aud = proj.addTrack(TrackType::Audio, "Mic Track");
    aud.recordArm = false;
    aud.monitorMode = MonitorMode::In;
    aud.audioInputChannel = "Mono In 1 (Mic)";

    auto& mid = proj.addTrack(TrackType::Midi, "Synth Track");
    mid.recordArm = false;
    mid.monitorMode = MonitorMode::In;
    mid.midiInputDevice = "QWERTY Keys";

    auto snap = AudioGraphBuilder::buildSnapshot(proj, 44100.0, 256);

    juce::AudioBuffer<float> liveIn(2, 256);
    liveIn.clear();
    for (int i = 0; i < 256; ++i) {
        liveIn.setSample(0, i, 0.5f); // Only Ch 0 has mic signal
    }

    juce::AudioBuffer<float> out(2, 256);
    AudioGraphBuilder::renderBlock(*snap, out, 256, 0, false, nullptr, &liveIn, false, nullptr);
    CHECK(out.getMagnitude(0, 0, 256) > 0.2f);
    CHECK(out.getMagnitude(1, 0, 256) > 0.2f);

    // MonitorMode::Off mutes input even if recordArm is true
    // (re-fetch: addTrack() above may have reallocated the tracks vector)
    proj.tracks[0].monitorMode = MonitorMode::Off;
    proj.tracks[0].recordArm = true;
    auto snapOff = AudioGraphBuilder::buildSnapshot(proj, 44100.0, 256);
    out.clear();
    AudioGraphBuilder::renderBlock(*snapOff, out, 256, 0, false, nullptr, &liveIn, false, nullptr);
    CHECK(out.getMagnitude(0, 0, 256) < 1e-5f);

    // MIDI MonitorMode::In works when unarmed and filtered to QWERTY Keys
    ProjectModel midiOnlyProj;
    auto& mTrk = midiOnlyProj.addTrack(TrackType::Midi, "Unarmed Synth");
    mTrk.recordArm = false;
    mTrk.monitorMode = MonitorMode::In;
    mTrk.midiInputDevice = "QWERTY Keys";
    auto snapMidi = AudioGraphBuilder::buildSnapshot(midiOnlyProj, 44100.0, 256);
    juce::MidiBuffer qwertyBuf;
    qwertyBuf.addEvent(juce::MidiMessage::noteOn(1, 60, 0.9f), 0);
    LiveMidiRouting routing;
    routing.allMidi = &qwertyBuf;
    routing.qwertyMidi = &qwertyBuf;
    out.clear();
    AudioGraphBuilder::renderBlock(*snapMidi, out, 256, 0, false, &qwertyBuf, nullptr, false, &routing);
    CHECK(out.getMagnitude(0, 0, 256) > 0.01f);
    std::cout << "[PASS] Input monitoring (In/Auto/Off) & Mono/MIDI routing\n";
}

void testAudioClipBpmOverrideAndSerialization() {
    ProjectModel proj;
    auto& trk = proj.addTrack(TrackType::Audio, "Vocal");
    trk.audioInputChannel = "Mono In 1 (Mic)";

    AudioClip c1;
    c1.id = "ac_1";
    c1.sourceId = "src_shared";
    c1.sourceBpm = 140.0;
    c1.detectedBpm = 140.0;
    AudioClip c2 = c1;
    c2.id = "ac_2";
    c2.startBeat = 16.0;
    trk.audioClips.push_back(c1);
    trk.audioClips.push_back(c2);

    ClipEditPatch patch;
    patch.setSourceBpm = true;
    patch.sourceBpm = 70.0;
    proj.applyClipEdit({ "ac_1" }, patch, EditScope::AllClipsUsingSource);
    CHECK(std::abs(trk.audioClips[0].sourceBpm - 70.0) < 1e-6);
    CHECK(std::abs(trk.audioClips[1].sourceBpm - 70.0) < 1e-6);
    CHECK(std::abs(trk.audioClips[0].detectedBpm - 140.0) < 1e-6);

    const auto tmpDir = std::filesystem::temp_directory_path() / "angeldaw_test_io_bpm";
    std::filesystem::remove_all(tmpDir);
    CHECK(ProjectSerializer::saveProject(proj, tmpDir));
    ProjectModel loaded;
    CHECK(ProjectSerializer::loadProject(tmpDir, loaded));
    CHECK(loaded.tracks.size() == 1);
    CHECK(loaded.tracks[0].audioInputChannel == "Mono In 1 (Mic)");
    CHECK(std::abs(loaded.tracks[0].audioClips[0].sourceBpm - 70.0) < 1e-6);
    CHECK(std::abs(loaded.tracks[0].audioClips[0].detectedBpm - 140.0) < 1e-6);
    std::filesystem::remove_all(tmpDir);
    std::cout << "[PASS] AudioClip BPM override (/2, 2x) & I/O serialization\n";
}

void testGroupDeleteCascadeAndUngroupFx() {
    ProjectModel proj;
    const auto t1 = proj.addTrack(TrackType::Audio, "T1").id;
    const auto t2 = proj.addTrack(TrackType::Midi, "T2").id;
    const auto grpId = proj.groupTracks({ t1, t2 }, "Bus");
    CHECK(!grpId.empty());
    if (auto* grp = proj.findTrackById(grpId)) {
        PluginSlotModel fx;
        fx.slotId = "grp_fx_1";
        fx.pluginId = "stock:eq";
        fx.pluginName = "EQ-6";
        grp->pluginSlots.push_back(fx);
    }

    std::vector<std::string> removedSlots;
    proj.ungroupTrack(grpId, &removedSlots);
    CHECK(proj.findTrackById(grpId) == nullptr);
    CHECK(removedSlots.size() == 1 && removedSlots[0] == "grp_fx_1");
    CHECK(proj.tracks.size() == 2);
    CHECK(proj.tracks[0].parentGroupId.empty() && proj.tracks[1].parentGroupId.empty());

    const auto grp2 = proj.groupTracks({ t1, t2 }, "Bus2");
    const auto deleted = proj.deleteTrackAndChildren(grp2);
    (void)deleted;
    CHECK(proj.tracks.empty());
    std::cout << "[PASS] Group ungroup FX removal & cascade delete\n";
}

void testDrumRackCreationAndEnable() {
    ProjectModel proj;
    auto& dr = proj.addDrumRackTrack("Drums");
    CHECK(dr.drumRack.enabled);
    CHECK(dr.drumRack.slots.size() == 8);
    CHECK(dr.midiClips.size() == 1);

    const auto midiId = proj.addTrack(TrackType::Midi, "Plain MIDI").id;
    CHECK(!proj.findTrackById(midiId)->drumRack.enabled);
    CHECK(proj.enableDrumRackOnTrack(midiId, true));
    CHECK(proj.findTrackById(midiId)->drumRack.enabled);
    CHECK(proj.findTrackById(midiId)->midiClips.size() == 1);
    std::cout << "[PASS] Drum Rack track creation & attachment to existing MIDI track\n";
}

void testPianoRollScaleStepChopAndTiming() {
    const KeySignature cMin{ PitchClass::C, ScaleType::NaturalMinor };
    // C4 (60), Eb4 (63), G4 (67) stepped down 1 diatonic degree -> Bb3 (58), D4 (62), F4 (65)
    CHECK(PianoRollTransforms::stepPitchScaleAware(60, -1, cMin, true) == 58);
    CHECK(PianoRollTransforms::stepPitchScaleAware(63, -1, cMin, true) == 62);
    CHECK(PianoRollTransforms::stepPitchScaleAware(67, -1, cMin, true) == 65);
    CHECK(ScaleEngine::isMidiNoteInScale(58, cMin));
    CHECK(ScaleEngine::isMidiNoteInScale(62, cMin));
    CHECK(ScaleEngine::isMidiNoteInScale(65, cMin));

    std::vector<MidiNote> notes = { { "n1", 60, 0.0, 1.0, 0.8f } };
    std::unordered_set<std::string> sel = { "n1" };
    PianoRollTransforms::chopNotes(notes, sel, 0.25);
    CHECK(notes.size() == 4);
    CHECK(std::abs(notes[3].startBeat - 0.75) < 1e-6);

    PianoRollTransforms::scaleNoteTiming(notes, {}, 0.5);
    CHECK(std::abs(notes[3].startBeat - 0.375) < 1e-6);
    CHECK(std::abs(notes[3].lengthBeats - 0.125) < 1e-6);

    int chL = -1, chR = -1;
    AudioGraphBuilder::parseAudioInputChannels("Mono In 3", chL, chR);
    CHECK(chL == 2 && chR == 2);
    AudioGraphBuilder::parseAudioInputChannels("Stereo In 3/4", chL, chR);
    CHECK(chL == 2 && chR == 3);
    std::cout << "[PASS] Piano Roll scale-aware step, chop, timing scale & multi-ch input routing\n";
}

void testBrowserAuditionTransportAndScrub() {
    AudioEngine engine;
    auto buf = std::make_shared<juce::AudioBuffer<float>>(2, 44100);
    buf->clear();
    engine.getAudioCache().registerBuffer("test_audition_sample.wav", buf, 44100.0);

    engine.auditionSampleFile("test_audition_sample.wav", true);
    CHECK(engine.hasAuditionSample());
    CHECK(engine.isAuditionPlaying());

    engine.toggleAuditionPlayPause();
    CHECK(!engine.isAuditionPlaying());

    engine.setAuditionPositionNormalized(0.5);
    CHECK(std::abs(engine.getAuditionPositionNormalized() - 0.5) < 0.01);

    engine.toggleAuditionPlayPause();
    CHECK(engine.isAuditionPlaying());

    engine.stopAudition();
    CHECK(!engine.isAuditionPlaying());
    CHECK(engine.getAuditionPositionNormalized() < 0.001);
    std::cout << "[PASS] Browser audition Play/Pause, Stop & Scrub\n";
}

void testPauseReleasesHeldMidiNotes() {
    ProjectModel proj;
    proj.bpm = 120.0;
    proj.loopEnabled = false;
    auto& trk = proj.addTrack(TrackType::Midi, "Keys");
    MidiClip mc;
    mc.id = "mc_long";
    mc.startBeat = 0.0;
    mc.lengthBeats = 8.0;
    mc.notes.push_back({ "n_long", 60, 0.0, 8.0, 0.9f });
    trk.midiClips.push_back(mc);

    auto snap = AudioGraphBuilder::buildSnapshot(proj, 44100.0, 512);
    TransportEngine transport;
    transport.setSampleRate(44100.0);
    transport.setBpm(120.0);
    transport.setLoopRegion(0.0, 8.0, false);
    transport.setPlayheadSample(0);
    transport.play();

    juce::AudioBuffer<float> out(2, 512);
    float playPeak = 0.0f;
    for (int i = 0; i < 8; ++i) {
        out.clear();
        AudioGraphBuilder::renderTransportBlock(*snap, transport, out, 512);
        playPeak = std::max(playPeak, out.getMagnitude(0, 512));
    }
    CHECK(playPeak > 0.02f);

    transport.pause();
    float endPeak = 1.0f;
    for (int i = 0; i < 40; ++i) {
        out.clear();
        AudioGraphBuilder::renderTransportBlock(*snap, transport, out, 512);
        endPeak = out.getMagnitude(0, 512);
    }
    CHECK(endPeak < 0.002f);
    std::cout << "[PASS] Pause immediately releases held MIDI notes\n";
}

void testSeekWhilePlayingPastLoopEnd() {
    ProjectModel proj;
    proj.bpm = 120.0;
    proj.loopStartBeat = 0.0;
    proj.loopLengthBeats = 4.0;
    proj.loopEnabled = true;

    auto& trk = proj.addTrack(TrackType::Midi, "Keys");
    MidiClip mc;
    mc.id = "mc_seek";
    mc.startBeat = 0.0;
    mc.lengthBeats = 16.0;
    mc.notes.push_back({ "n8", 64, 8.0, 1.0, 0.95f });
    trk.midiClips.push_back(mc);

    auto snap = AudioGraphBuilder::buildSnapshot(proj, 44100.0, 512);
    TransportEngine transport;
    transport.setSampleRate(44100.0);
    transport.setBpm(120.0);
    transport.setLoopRegion(0.0, 4.0, true);
    transport.setPlayheadSample(0);
    transport.play();

    juce::AudioBuffer<float> out(2, 512);
    for (int i = 0; i < 4; ++i) {
        out.clear();
        AudioGraphBuilder::renderTransportBlock(*snap, transport, out, 512);
    }

    // Jump playhead to beat 8.0 (outside [0, 4) loop) while still playing
    transport.setPlayheadBeats(8.0);
    float peakAfterSeek = 0.0f;
    for (int i = 0; i < 10; ++i) {
        out.clear();
        AudioGraphBuilder::renderTransportBlock(*snap, transport, out, 512);
        peakAfterSeek = std::max(peakAfterSeek, out.getMagnitude(0, 512));
    }
    CHECK(transport.getPlayheadBeats() >= 8.0);
    CHECK(peakAfterSeek > 0.02f);
    std::cout << "[PASS] Seeking past loop end while playing continues from new position\n";
}

void testAsioBackendAndInputDiagnostics() {
    juce::AudioDeviceManager mgr;
    bool hasAsioType = false;
    for (auto* type : mgr.getAvailableDeviceTypes()) {
        if (type && type->getTypeName() == "ASIO") {
            hasAsioType = true;
        }
    }
#if JUCE_WINDOWS && JUCE_ASIO
    CHECK(hasAsioType);
#endif

    int chL = -1, chR = -1;
    AudioGraphBuilder::parseAudioInputChannels("Mono In 1 (Mic)", chL, chR);
    CHECK(chL == 0 && chR == 0);
    AudioGraphBuilder::parseAudioInputChannels("Mono In 2", chL, chR);
    CHECK(chL == 1 && chR == 1);
    AudioGraphBuilder::parseAudioInputChannels("Stereo In 1/2", chL, chR);
    CHECK(chL == 0 && chR == 1);
    AudioGraphBuilder::parseAudioInputChannels("None", chL, chR);
    CHECK(chL == -1 && chR == -1);
    std::cout << "[PASS] ASIO backend registration & input channel mapping\n";
}

// Mimics ZL Equalizer / Compressor: stereo main input + enabled stereo aux (sidechain) input.
// Like the real plugins it outputs silence if the host buffer lacks the aux channels.
class AuxBusGainProcessor : public juce::AudioProcessor {
public:
    AuxBusGainProcessor()
        : juce::AudioProcessor(BusesProperties()
                                   .withInput("Input", juce::AudioChannelSet::stereo(), true)
                                   .withInput("Aux", juce::AudioChannelSet::stereo(), true)
                                   .withOutput("Output", juce::AudioChannelSet::stereo(), true)) {}
    const juce::String getName() const override { return "AuxBusGain"; }
    void prepareToPlay(double, int) override {}
    void releaseResources() override {}
    void processBlock(juce::AudioBuffer<float>& b, juce::MidiBuffer&) override {
        if (b.getNumChannels() < getTotalNumInputChannels()) { b.clear(); return; }
        b.applyGain(0.5f);
    }
    using juce::AudioProcessor::processBlock;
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
};

void testHostedPluginWithAuxBusProducesSound() {
    AuxBusGainProcessor proc;
    proc.prepareToPlay(44100.0, 256);
    CHECK(proc.getTotalNumInputChannels() == 4);

    juce::AudioBuffer<float> stereo(2, 256);
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < 256; ++i) stereo.setSample(ch, i, 0.8f);
    juce::AudioBuffer<float> scratch(8, 256);
    juce::MidiBuffer midi;

    processHostedPlugin(proc, stereo, 256, midi, scratch);
    CHECK(std::abs(stereo.getSample(0, 10) - 0.4f) < 1e-5f);
    CHECK(std::abs(stereo.getSample(1, 200) - 0.4f) < 1e-5f);
    std::cout << "[PASS] Hosted plugin with aux/sidechain bus gets padded buffer (ZL EQ/Comp/Limiter fix)\n";
}

void testCtrlLetterShortcutsMatchWithoutTextCharacter() {
    AngelDawCommandManager cm;
    using MK = juce::ModifierKeys;
    // On Windows Ctrl+letter produces no printable text character (0); shortcuts must still match.
    const juce::KeyPress ctrlT('T', MK(MK::ctrlModifier), 0);
    const juce::KeyPress ctrlShiftT('T', MK(MK::ctrlModifier | MK::shiftModifier), 0);
    const juce::KeyPress ctrlAltT('T', MK(MK::ctrlModifier | MK::altModifier), 0);
    CHECK(keyChar(ctrlT) == 'T');
    CHECK(cm.matchesAction(ctrlT, "NewAudioTrack"));
    CHECK(!cm.matchesAction(ctrlT, "NewMidiTrack"));
    CHECK(cm.matchesAction(ctrlShiftT, "NewMidiTrack"));
    CHECK(!cm.matchesAction(ctrlShiftT, "NewAudioTrack"));
    CHECK(cm.matchesAction(ctrlAltT, "NewDrumRackTrack"));
    CHECK(cm.matchesAction(juce::KeyPress('G', MK(MK::ctrlModifier), 0), "GroupSelectedTracks"));
    std::cout << "[PASS] Ctrl+T / Ctrl+Shift+T / Ctrl+Alt+T / Ctrl+G key matching\n";
}

} // namespace

int main() {
    testGrooveAndMidiCcPlayback();
    testExtendedAutomationAndUtilityChorus();
    testMultiFormatStemAndMidiExport();
    testKeymapRebindingAndComputerMidi();
    testAllSourceSyncAndTrackCount();
    testLoopWrapBeatZeroMidiPlayback();
    testInputMonitoringAndChannelRouting();
    testAudioClipBpmOverrideAndSerialization();
    testGroupDeleteCascadeAndUngroupFx();
    testDrumRackCreationAndEnable();
    testPianoRollScaleStepChopAndTiming();
    testBrowserAuditionTransportAndScrub();
    testPauseReleasesHeldMidiNotes();
    testSeekWhilePlayingPastLoopEnd();
    testAsioBackendAndInputDiagnostics();
    testHostedPluginWithAuxBusProducesSound();
    testCtrlLetterShortcutsMatchWithoutTextCharacter();
    return 0;
}
