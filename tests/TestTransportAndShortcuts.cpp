#include "app/CommandManager.h"
#include "audio/AudioEngine.h"
#include "audio/RecorderEngine.h"
#include "audio/SmartParameterRanker.h"
#include "audio/TransportEngine.h"
#include "model/ProjectCommands.h"

#include <cassert>
#include <filesystem>
#include <iostream>

using namespace angeldaw;

int main() {
    // 1. Transport Space single-press play/pause & double-press return-to-last-start
    TransportEngine transport;
    transport.setSampleRate(44100.0);
    transport.setBpm(120.0);
    transport.setPlayheadSample(44100); // 1.0 sec

    // Single press Space at t=1000ms -> starts playing from 44100
    transport.handleSpaceKeyPress(1000);
    assert(transport.isPlaying());
    assert(transport.getLastPlayStartSample() == 44100);

    // Advance playhead during playback
    transport.advancePlayhead(22050);
    assert(transport.getPlayheadSample() == 66150);

    // Single press Space at t=2000ms (>300ms later) -> pauses at 66150
    transport.handleSpaceKeyPress(2000);
    assert(!transport.isPlaying());
    assert(transport.getPlayheadSample() == 66150);

    // Double press Space: t=3000ms (resumes from 66150), advance, then t=3150ms (<300ms) -> returns to last placed playhead (44100) and plays!
    transport.handleSpaceKeyPress(3000);
    assert(transport.isPlaying());
    transport.advancePlayhead(10000);
    assert(transport.getPlayheadSample() == 76150);
    transport.handleSpaceKeyPress(3150);
    assert(transport.isPlaying());
    assert(transport.getPlayheadSample() == 44100);

    // 2. Mutually exclusive Shift+Tab panel toggling & Tab / Ctrl+Tab / F3
    AngelDawCommandManager cmdMgr;
    // Toggle Shift+Tab on MIDI track -> turns off initial PianoRoll
    cmdMgr.toggleClipEditorForTrackType(TrackType::Midi);
    assert(!cmdMgr.getPanelState().pianoRollVisible);
    assert(!cmdMgr.getPanelState().audioClipEditorVisible);

    // Toggle Shift+Tab on Audio track -> turns ON AudioClipEditor, keeps PianoRoll OFF
    cmdMgr.toggleClipEditorForTrackType(TrackType::Audio);
    assert(cmdMgr.getPanelState().audioClipEditorVisible);
    assert(!cmdMgr.getPanelState().pianoRollVisible);

    // Toggle Shift+Tab on MIDI track -> turns ON PianoRoll, turns OFF AudioClipEditor (mutually exclusive!)
    cmdMgr.toggleClipEditorForTrackType(TrackType::Midi);
    assert(cmdMgr.getPanelState().pianoRollVisible);
    assert(!cmdMgr.getPanelState().audioClipEditorVisible);

    // Tab toggles Mixer
    const bool prevMixer = cmdMgr.getPanelState().mixerVisible;
    cmdMgr.toggleMixer();
    assert(cmdMgr.getPanelState().mixerVisible == !prevMixer);

    // 3. Keymap JSON persistence
    const auto tmpKeymap = std::filesystem::temp_directory_path() / "angeldaw_test_keymap.json";
    cmdMgr.setShortcutForCommand("ToggleMixer", "M");
    assert(cmdMgr.saveKeymap(tmpKeymap));

    AngelDawCommandManager cmdMgr2;
    assert(cmdMgr2.loadKeymap(tmpKeymap));
    assert(cmdMgr2.getShortcutForCommand("ToggleMixer") == "M");
    std::filesystem::remove(tmpKeymap);

    // 4. ProjectSnapshotCommand Undo / Redo round-trip
    ProjectModel proj;
    proj.bpm = 120.0;
    const auto before = ProjectStateSnapshot::capture(proj);
    proj.bpm = 145.0;
    proj.addTrack(TrackType::Midi, "Lead");
    const auto after = ProjectStateSnapshot::capture(proj);
    proj.executeCommand(std::make_unique<ProjectSnapshotCommand>("Test Change", before, after));
    assert(proj.bpm == 145.0 && proj.tracks.size() == 1);
    proj.undo();
    assert(proj.bpm == 120.0 && proj.tracks.empty());
    proj.redo();
    assert(proj.bpm == 145.0 && proj.tracks.size() == 1);

    // 5. Open & Auto-Switch Clip Editor when switching MIDI <-> Audio clips
    cmdMgr.openClipEditorForTrackType(TrackType::Midi);
    assert(cmdMgr.getPanelState().pianoRollVisible && !cmdMgr.getPanelState().audioClipEditorVisible);
    cmdMgr.syncOpenClipEditorForTrackType(TrackType::Audio);
    assert(!cmdMgr.getPanelState().pianoRollVisible && cmdMgr.getPanelState().audioClipEditorVisible);
    // When both closed, syncOpenClipEditorForTrackType keeps them closed
    cmdMgr.toggleClipEditorForTrackType(TrackType::Audio);
    assert(!cmdMgr.getPanelState().pianoRollVisible && !cmdMgr.getPanelState().audioClipEditorVisible);
    cmdMgr.syncOpenClipEditorForTrackType(TrackType::Midi);
    assert(!cmdMgr.getPanelState().pianoRollVisible && !cmdMgr.getPanelState().audioClipEditorVisible);

    // 6. SmartParameterRanker: 120 raw params -> prioritizes pinned, touched, non-default, core keywords
    std::vector<ParamInfo> rawParams;
    for (int i = 0; i < 120; ++i) {
        ParamInfo p;
        p.index = i;
        p.name = "MIDI CC " + std::to_string(i);
        p.value = 0.0f;
        p.defaultValue = 0.0f;
        rawParams.push_back(p);
    }
    rawParams[10].name = "Internal Bypass";
    rawParams[25].name = "Cutoff Frequency";
    rawParams[42].name = "Resonance";
    rawParams[77].name = "Drive";
    rawParams[88].name = "Mix";
    rawParams[95].name = "Obscure Param 95";
    rawParams[95].value = 0.75f; // non-default

    auto top = SmartParameterRanker::selectTopParameters(rawParams, { 99 }, { 77 }, 6);
    assert(top.size() == 6);
    assert(top[0] == 99); // Pinned always first
    assert(top[1] == 77); // Touched second
    assert(top[2] == 95); // Non-default third
    assert(std::find(top.begin(), top.end(), 25) != top.end());
    assert(std::find(top.begin(), top.end(), 42) != top.end());
    assert(std::find(top.begin(), top.end(), 88) != top.end());

    // 7. New QoL default shortcuts
    assert(cmdMgr.getShortcutForCommand("ToggleLoop") == "ctrl+L");
    assert(cmdMgr.getShortcutForCommand("ToggleMetronome") == "ctrl+M");
    assert(cmdMgr.getShortcutForCommand("CopySelection") == "ctrl+C");
    assert(cmdMgr.getShortcutForCommand("PasteSelection") == "ctrl+V");

    // 8. Grid/zoom snapping & non-stretch loop-restart notch math
    assert(std::abs(ClipLoopMath::snapBeatToGrid(1.13, 0.25, false, true, 24.0) - 1.25) < 1e-6);
    assert(std::abs(ClipLoopMath::snapBeatToGrid(1.13, 0.25, false, false, 24.0) - 1.13) < 1e-6);
    // Zoomed far out (4 px/beat, 0.25 snap = 1px < 3px): steps up to 1.0 beat grid
    assert(std::abs(ClipLoopMath::snapBeatToGrid(1.3, 0.25, false, true, 4.0) - 1.0) < 1e-6);

    // Loop boundaries: 4-beat content extended to 10 beats -> notches at 4.0 and 8.0
    const auto bounds1 = ClipLoopMath::computeLoopBoundaryOffsets(0.0, 10.0, 4.0);
    assert(bounds1.size() == 2 && std::abs(bounds1[0] - 4.0) < 1e-6 && std::abs(bounds1[1] - 8.0) < 1e-6);
    // With 1.5 beat left-trim offset, 4-beat content extended to 10 beats -> notches at 2.5 and 6.5
    const auto bounds2 = ClipLoopMath::computeLoopBoundaryOffsets(1.5, 10.0, 4.0);
    assert(bounds2.size() == 2 && std::abs(bounds2[0] - 2.5) < 1e-6 && std::abs(bounds2[1] - 6.5) < 1e-6);

    // 9. Playhead jump during playback bumps seek & all-notes-off epochs; recording guard
    transport.setSampleRate(44100.0);
    transport.setBpm(120.0);
    transport.play();
    const uint64_t seekBefore = transport.getSeekEpoch();
    const uint64_t notesOffBefore = transport.getAllNotesOffEpoch();
    transport.setPlayheadBeats(8.0);
    assert(transport.getSeekEpoch() == seekBefore + 1);
    assert(transport.getAllNotesOffEpoch() == notesOffBefore + 1);
    assert(std::abs(transport.getPlayheadBeats() - 8.0) < 1e-3);
    transport.pause();

    // 10. Input-latency compensation math
    {
        // 48000 Hz, 120 BPM (2 beats/sec = 24000 samples/beat).
        // 480 samples driver (10 ms) + 15.0 ms manual = 25 ms = 0.05 beats.
        double offsetBeats = 0.0;
        const double compStart1 = AudioEngine::computeCompensatedClipStartBeat(
            4.0, 480, 15.0, 48000.0, 120.0, offsetBeats);
        assert(std::abs(compStart1 - 3.95) < 1e-6);
        assert(std::abs(offsetBeats - 0.0) < 1e-6);

        // When recordStartBeat < latency (0.02 < 0.05), clamp start to 0.0 and trim offsetBeats by 0.03
        const double compStart2 = AudioEngine::computeCompensatedClipStartBeat(
            0.02, 480, 15.0, 48000.0, 120.0, offsetBeats);
        assert(std::abs(compStart2 - 0.0) < 1e-6);
        assert(std::abs(offsetBeats - 0.03) < 1e-6);
    }

    // 11. Mono/Stereo input spec parsing & simultaneous multi-track recording
    {
        int startCh = -1, numCh = 0;
        RecorderEngine::parseInputSpec("Mono In 1", startCh, numCh);
        assert(startCh == 0 && numCh == 1);
        RecorderEngine::parseInputSpec("Mono In 3", startCh, numCh);
        assert(startCh == 2 && numCh == 1);
        RecorderEngine::parseInputSpec("Stereo In 1/2", startCh, numCh);
        assert(startCh == 0 && numCh == 2);
        RecorderEngine::parseInputSpec("Stereo In 3/4", startCh, numCh);
        assert(startCh == 2 && numCh == 2);

        const auto recTmp = std::filesystem::temp_directory_path() / "angeldaw_test_multirec";
        std::error_code ec;
        std::filesystem::remove_all(recTmp, ec);
        std::filesystem::create_directories(recTmp, ec);

        RecorderEngine rec;
        std::vector<TrackRecordRequest> reqs;
        reqs.push_back({ "t_mono", recTmp, "take_mono", 0, 1 });
        reqs.push_back({ "t_stereo", recTmp, "take_stereo", 0, 2 });
        if (!rec.startMultiAudioRecording(reqs, 44100.0)) return 1;
        if (!rec.isRecording()) return 1;

        // Push 512 samples of 2-channel audio
        float ch0[512]{};
        float ch1[512]{};
        for (int i = 0; i < 512; ++i) {
            ch0[i] = 0.25f;
            ch1[i] = -0.25f;
        }
        const float* ptrs[2] = { ch0, ch1 };
        rec.pushAudioSamples(ptrs, 2, 512);
        // Allow background writer thread brief flush
        juce::Thread::sleep(40);
        const auto results = rec.stopAllAudioRecording();
        assert(results.size() == 2);
        assert(results[0].trackId == "t_mono" && results[0].numChannels == 1);
        assert(results[1].trackId == "t_stereo" && results[1].numChannels == 2);
        assert(std::filesystem::exists(recTmp / "take_mono.wav"));
        assert(std::filesystem::exists(recTmp / "take_stereo.wav"));

        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        if (auto readerMono = std::unique_ptr<juce::AudioFormatReader>(fm.createReaderFor(juce::File((recTmp / "take_mono.wav").string())))) {
            assert(readerMono->numChannels == 1 && readerMono->lengthInSamples > 0);
        } else {
            assert(false);
        }
        if (auto readerStereo = std::unique_ptr<juce::AudioFormatReader>(fm.createReaderFor(juce::File((recTmp / "take_stereo.wav").string())))) {
            assert(readerStereo->numChannels == 2 && readerStereo->lengthInSamples > 0);
        } else {
            assert(false);
        }
        std::filesystem::remove_all(recTmp, ec);
    }

    std::cout << "TestTransportAndShortcuts passed.\n";
    return 0;
}
