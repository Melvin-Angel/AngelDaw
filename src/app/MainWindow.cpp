#include "MainWindow.h"

#include "../audio/WarpEngine.h"
#include "../model/ProjectSerializer.h"
#include "../ui/dialogs/ExportDialog.h"
#include "../ui/dialogs/KeyChangeModal.h"
#include "../ui/dialogs/SettingsModal.h"
#include "../ui/native/NativeDevicePopOutWindow.h"
#include "../audio/native/NativeDeviceRegistry.h"
#include "../ui/theme/WindowChromeHelper.h"

namespace angeldaw {

MainWorkspaceComponent::MainWorkspaceComponent()
    : project_(ProjectModel::createDefaultDemoProject()),
      transportBar_(project_, audioEngine_),
      arrangementView_(project_, audioEngine_),
      bottomDock_(project_, audioEngine_),
      rightBrowser_(audioEngine_) {
    setLookAndFeel(&lookAndFeel_);
    setWantsKeyboardFocus(true);

    addAndMakeVisible(transportBar_);
    addAndMakeVisible(arrangementView_);
    addAndMakeVisible(bottomDock_);
    addAndMakeVisible(rightBrowser_);
    addAndMakeVisible(dockSplitter_);
    addAndMakeVisible(browserSplitter_);

    currentProjectFolder_ = std::filesystem::path(
        PluginHostManager::getAppDataDir().getChildFile("DefaultProject").getFullPathName().toStdString());
    audioEngine_.getAudioCache().setProjectFolder(currentProjectFolder_);

    audioEngine_.initializeDefaultDevice();
    audioEngine_.rebuildGraph(project_);
    audioEngine_.onAudioDeviceChanged = [this]() {
        audioEngine_.rebuildGraph(project_);
        arrangementView_.rebuildFromProject();
    };

    dockSplitter_.onDragged = [this](int delta) {
        bottomDock_.adjustTotalHeight(delta, getHeight());
        resized();
    };

    browserSplitter_.onDragged = [this](int delta) {
        browserWidth_ = juce::jlimit(180, 480, browserWidth_ - delta);
        resized();
    };

    bottomDock_.onLayoutChanged = [this]() {
        resized();
    };

    // Wire CommandManager
    const auto keymapFile = std::filesystem::path(PluginHostManager::getAppDataDir().getFullPathName().toStdString()) / "keymap.json";
    if (std::filesystem::exists(keymapFile)) {
        commandManager_.loadKeymap(keymapFile);
        commandManager_.reloadKeymapToJuce();
    }
    arrangementView_.setCommandManager(&commandManager_);
    bottomDock_.getPianoRoll().setCommandManager(&commandManager_);

    commandManager_.getSelectedTrackTypeFn = [this]() -> TrackType {
        if (const auto* t = project_.findTrackById(arrangementView_.getSelectedTrackId())) {
            return t->type;
        }
        return TrackType::Audio;
    };

    commandManager_.onPanelStateChanged = [this](const BottomPanelState& st) {
        bottomDock_.applyPanelState(st);
        transportBar_.setDrumSequencerState(st.drumSequencerVisible);
        resized();
    };

    commandManager_.onSpaceTransportTriggered = [this]() {
        commandManager_.handleSpaceKey(audioEngine_.getTransport(), juce::Time::currentTimeMillis());
    };

    auto isPianoRollFocused = [this]() {
        return bottomDock_.getPianoRoll().isVisible() && bottomDock_.getPianoRoll().hasKeyboardFocus(true);
    };

    commandManager_.onGroupSelectedTracks = [this]() {
        arrangementView_.toggleGroupOrUngroupSelection();
    };

    commandManager_.onDuplicateSelection = [this, isPianoRollFocused]() {
        if (isPianoRollFocused()) {
            bottomDock_.getPianoRoll().duplicateSelectedNotes();
        } else if (!arrangementView_.getSelectedClipIds().empty()) {
            arrangementView_.duplicateSelectedClips();
        } else {
            arrangementView_.duplicateSelectedTrack();
        }
    };

    commandManager_.onSplitClipAtPlayhead = [this, isPianoRollFocused]() {
        if (isPianoRollFocused()) {
            bottomDock_.getPianoRoll().chopSelectedNotesToGrid();
        } else {
            arrangementView_.splitSelectedClipsAtBeat(audioEngine_.getTransport().getPlayheadBeats());
        }
    };

    commandManager_.onUndo = [this]() {
        project_.undo();
        syncAllViews();
    };

    commandManager_.onRedo = [this]() {
        project_.redo();
        syncAllViews();
    };

    commandManager_.onToggleLoop = [this]() {
        arrangementView_.toggleLoopForSelection();
    };

    commandManager_.onToggleMetronome = [this]() {
        audioEngine_.setMetronomeEnabled(!audioEngine_.isMetronomeEnabled());
        transportBar_.syncFromProject();
    };

    commandManager_.onCopySelection = [this, isPianoRollFocused]() {
        if (isPianoRollFocused()) bottomDock_.getPianoRoll().copySelectedNotes();
        else arrangementView_.copySelectedClips();
    };

    commandManager_.onCutSelection = [this]() {
        arrangementView_.cutSelectedClips();
    };

    commandManager_.onPasteSelection = [this, isPianoRollFocused]() {
        if (isPianoRollFocused()) bottomDock_.getPianoRoll().pasteNotes();
        else arrangementView_.pasteClipsAtBeat(audioEngine_.getTransport().getPlayheadBeats());
    };

    commandManager_.onSelectAll = [this, isPianoRollFocused]() {
        if (isPianoRollFocused()) bottomDock_.getPianoRoll().selectAllNotes();
        else arrangementView_.selectAllClips();
    };

    // Route registered shortcuts (undo/redo, copy/paste, tab, space, ...) to AngelDawCommandManager.
    // Without an explicit first target JUCE routes commands to JUCEApplication and they never fire.
    commandManager_.getJuceCommandManager().setFirstCommandTarget(&commandManager_);
    addKeyListener(commandManager_.getJuceCommandManager().getKeyMappings());
    juce::Desktop::getInstance().addGlobalMouseListener(this);

    // Wire TransportBar
    transportBar_.onBeforeEdit = [this](const std::string&) {
        pendingUndoSnapshot_ = ProjectStateSnapshot::capture(project_);
        hasPendingUndoSnapshot_ = true;
    };
    transportBar_.onAfterEdit = [this](const std::string& actionName) {
        if (hasPendingUndoSnapshot_) {
            pushUndoCheckpoint(actionName, pendingUndoSnapshot_);
            hasPendingUndoSnapshot_ = false;
        }
    };
    transportBar_.onBpmChanged = [this](double) {
        audioEngine_.rebuildGraph(project_);
    };

    transportBar_.onSnapChanged = [this](double beats) {
        arrangementView_.setSnapBeats(beats);
    };

    transportBar_.onKeyChangeRequested = [this](const KeySignature& newKey) {
        KeyChangeModal::show(
            this,
            newKey,
            [this, newKey](bool transposeScaleAware) {
                const auto before = ProjectStateSnapshot::capture(project_);
                project_.setProjectKey(newKey, transposeScaleAware);
                pushUndoCheckpoint("Change Project Key", before);
                syncAllViews();
            },
            {},
            {},
            project_.summarizeKeyChangeScope());
    };

    transportBar_.onRecordToggled = [this](bool rec) {
        handleRecordToggled(rec);
    };

    transportBar_.onToggleBrowserClicked = [this]() {
        browserVisible_ = !browserVisible_;
        transportBar_.setBrowserVisibleState(browserVisible_);
        resized();
    };

    transportBar_.onToggleDrumSequencerClicked = [this]() {
        for (const auto& t : project_.tracks) {
            if (t.drumRack.enabled) {
                bottomDock_.getDrumSequencer().setTargetTrack(t.id);
                break;
            }
        }
        if (const auto* sel = project_.findTrackById(arrangementView_.getSelectedTrackId())) {
            if (sel->drumRack.enabled) {
                bottomDock_.getDrumSequencer().setTargetTrack(sel->id);
            }
        }
        commandManager_.toggleDrumSequencer();
    };

    transportBar_.onToggleComputerMidiClicked = [this]() {
        const bool next = !computerMidi_.isEnabled();
        computerMidi_.setEnabled(next, [this](const juce::MidiMessage& msg) {
            audioEngine_.injectLiveMidiMessage(msg);
        });
        transportBar_.setComputerMidiState(computerMidi_.isEnabled(), computerMidi_.getOctaveLabel());
    };

    transportBar_.onFollowPlayheadToggled = [this](bool follow) {
        arrangementView_.setFollowPlayhead(follow);
    };

    transportBar_.onNewProject = [this]() { newProject(); };
    transportBar_.onOpenProject = [this]() { openProjectDialog(); };
    transportBar_.onOpenRecentProject = [this](const std::filesystem::path& folder) { openProjectFolder(folder); };
    transportBar_.getRecentProjectsFn = []() {
        const auto recFile = std::filesystem::path(PluginHostManager::getAppDataDir().getChildFile("recent_projects.json").getFullPathName().toStdString());
        return ProjectSerializer::loadRecentProjects(recFile);
    };
    transportBar_.onSaveProject = [this]() { saveProjectDialog(); };
    transportBar_.onExportWav = [this]() { exportWavDialog(); };
    transportBar_.onAddTrackRequested = [this](TrackType type, bool withDrumRack) {
        arrangementView_.addTrackOfType(type, withDrumRack);
    };
    transportBar_.getXRunCountFn = [this]() {
        return audioEngine_.getXrunCount();
    };
    transportBar_.onResetXRuns = [this]() {
        audioEngine_.resetXrunCount();
    };

    transportBar_.onSettingsClicked = [this]() {
        SettingsModal::show(this, audioEngine_, commandManager_, [this]() {
            rightBrowser_.refreshFxTree();
        });
    };
    transportBar_.onAudioCleanupClicked = [this]() {
        openAudioCleanupWindow(CleanupScope::SelectedClips, arrangementView_.getSelectedTrackId());
    };

    auto attachBrowserPluginToTrack = [this](const std::string& pluginId, const std::string& targetTrackId) {
        if (pluginId == "builtin:drum_rack") {
            const auto* t = project_.findTrackById(targetTrackId);
            if (t && t->type == TrackType::Midi) {
                arrangementView_.selectTrackExternal(targetTrackId);
                bottomDock_.getMixer().setSelectedTrack(targetTrackId);
                bottomDock_.getFxChain().replaceTrackInstrumentWithDrumRack(targetTrackId);
            } else {
                arrangementView_.addTrackOfType(TrackType::Midi, true);
            }
            return;
        }
        if (const auto* info = audioEngine_.getPluginHost().findPluginById(pluginId)) {
            arrangementView_.selectTrackExternal(targetTrackId);
            bottomDock_.getMixer().setSelectedTrack(targetTrackId);
            bottomDock_.getFxChain().addPluginToTrack(targetTrackId, *info);
        }
    };

    // Wire RightBrowserPanel
    rightBrowser_.onAddPluginRequested = [this, attachBrowserPluginToTrack](const DiscoveredPluginInfo& info) {
        attachBrowserPluginToTrack(info.id, arrangementView_.getSelectedTrackId());
    };

    rightBrowser_.onInsertFileRequested = [this](const juce::File& file) {
        arrangementView_.insertFileAtBeat(
            file,
            arrangementView_.getSelectedTrackId(),
            audioEngine_.getTransport().getPlayheadBeats());
    };

    rightBrowser_.onLoadRackRequested = [this](const std::string& rackName, bool append) {
        bottomDock_.getFxChain().loadFxRackByName(rackName, arrangementView_.getSelectedTrackId(), append);
    };

    rightBrowser_.onSaveCurrentChainAsRackRequested = [this]() {
        bottomDock_.getFxChain().saveCurrentChainAsRackPrompt();
    };

    // Wire ArrangementView
    arrangementView_.setRecorderInfo(&audioEngine_.getRecorder(), [this]() { return recordStartBeat_; });
    arrangementView_.onTrackSelectionChanged = [this](const std::string& tid) {
        bottomDock_.getFxChain().setSelectedTrack(tid);
        bottomDock_.getMixer().setSelectedTrack(tid);
        bottomDock_.getPianoRoll().setSelectedTrack(tid);
        const auto* t = project_.findTrackById(tid);
        if (t) {
            if (t->drumRack.enabled) {
                bottomDock_.getDrumSequencer().setTargetTrack(t->id);
            }
            if (!t->midiClips.empty()) {
                bottomDock_.getPianoRoll().setTargetClip(t->midiClips.front().id);
            }
            if (!t->audioClips.empty()) {
                bottomDock_.getAudioClipEditor().setTargetClips({ t->audioClips.front().id });
            }
        }
        commandManager_.validatePanelsForTrack(t);
        resized();
    };

    arrangementView_.onClipSelectionChanged = [this](const std::vector<std::string>& clipIds) {
        if (clipIds.empty()) {
            commandManager_.validatePanelsForTrack(project_.findTrackById(arrangementView_.getSelectedTrackId()));
            resized();
            return;
        }
        const bool isMidi = (project_.findMidiClipById(clipIds.front()) != nullptr);
        if (isMidi) {
            bottomDock_.getPianoRoll().setTargetClip(clipIds.front());
        } else {
            bottomDock_.getAudioClipEditor().setTargetClips(clipIds);
        }
        commandManager_.syncOpenClipEditorForTrackType(isMidi ? TrackType::Midi : TrackType::Audio);
        resized();
    };

    arrangementView_.onClipDoubleClicked = [this](const std::string& clipId, const std::string& tid, bool isMidi) {
        if (isMidi) {
            if (const auto* t = project_.findTrackById(tid); t && t->drumRack.enabled) {
                bottomDock_.getDrumSequencer().setTargetTrack(t->id);
                commandManager_.openDrumSequencer();
                return;
            }
            bottomDock_.getPianoRoll().setTargetClip(clipId);
        } else {
            bottomDock_.getAudioClipEditor().setTargetClips({ clipId });
        }
        commandManager_.openClipEditorForTrackType(isMidi ? TrackType::Midi : TrackType::Audio);
    };

    arrangementView_.onBeforeProjectEdit = [this](const std::string&) {
        pendingUndoSnapshot_ = ProjectStateSnapshot::capture(project_);
        hasPendingUndoSnapshot_ = true;
    };

    arrangementView_.onAfterProjectEdit = [this](const std::string& actionName) {
        if (hasPendingUndoSnapshot_) {
            pushUndoCheckpoint(actionName, pendingUndoSnapshot_);
            hasPendingUndoSnapshot_ = false;
        }
    };

    arrangementView_.onProjectMutated = [this]() {
        audioEngine_.rebuildGraph(project_);
        bottomDock_.getMixer().rebuildStrips();
        commandManager_.validatePanelsForTrack(project_.findTrackById(arrangementView_.getSelectedTrackId()));
        resized();
    };

    arrangementView_.onLoopStateChanged = [this]() {
        transportBar_.syncFromProject();
    };

    arrangementView_.onCopyTrackFxChain = [this](const std::string& tid) {
        bottomDock_.getFxChain().copyTrackFxChain(tid);
    };

    arrangementView_.onPasteTrackFxChain = [this](const std::string& tid) {
        bottomDock_.getFxChain().pasteTrackFxChain(tid);
    };

    arrangementView_.onPluginDroppedOnTrack = [this](const std::string& slotId, const std::string& targetTid, bool copy) {
        bottomDock_.getFxChain().transferPluginSlotToTrack(slotId, targetTid, copy);
    };

    arrangementView_.onFxRackDroppedOnTrack = [this](const std::string& rackName, const std::string& targetTid) {
        bottomDock_.getFxChain().loadFxRackByName(rackName, targetTid, false);
    };

    arrangementView_.onBrowserPluginDroppedOnTrack = attachBrowserPluginToTrack;

    arrangementView_.onOpenDrumSequencerForTrack = [this](const std::string& tid) {
        bottomDock_.getDrumSequencer().setTargetTrack(tid);
        bottomDock_.getFxChain().setSelectedDrumRackBus(tid);
        commandManager_.openDrumSequencer();
    };

    arrangementView_.onFreezeAndFlattenTrack = [this](const std::string& tid) {
        const auto* t = project_.findTrackById(tid);
        if (!t || (t->type != TrackType::Audio && t->type != TrackType::Midi)) return;

        double maxEnd = 16.0;
        for (const auto& ac : t->audioClips) maxEnd = std::max(maxEnd, ac.startBeat + ac.lengthBeats);
        for (const auto& mc : t->midiClips) maxEnd = std::max(maxEnd, mc.startBeat + mc.lengthBeats);

        const auto folder = currentProjectFolder_.empty()
            ? juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("AngelDaw").getChildFile("Frozen")
            : juce::File(currentProjectFolder_.string()).getChildFile("samples");
        folder.createDirectory();
        const auto wavFile = folder.getChildFile("frozen_" + juce::String(t->name).retainCharacters("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")
                                                   + "_" + juce::String(juce::Time::currentTimeMillis()) + ".wav");
        if (!audioEngine_.freezeTrackToWav(project_, tid, wavFile.getFullPathName().toStdString(), maxEnd)) {
            return;
        }

        const auto before = ProjectStateSnapshot::capture(project_);
        if (auto* trk = project_.findTrackById(tid)) {
            trk->type = TrackType::Audio;
            trk->midiClips.clear();
            trk->audioClips.clear();
            trk->pluginSlots.clear();

            AudioClip frozen;
            frozen.id = ProjectModel::generateId("aclip");
            frozen.sourceId = "src_" + frozen.id;
            frozen.name = trk->name + " [Frozen]";
            frozen.relativeFilePath = wavFile.getFullPathName().toStdString();
            frozen.startBeat = 0.0;
            frozen.lengthBeats = maxEnd;
            frozen.sourceBpm = project_.bpm;
            frozen.warped = true;
            frozen.looped = false;
            frozen.scaleAdherenceEnabled = false;
            frozen.colorHex = trk->colorHex;
            trk->audioClips.push_back(std::move(frozen));
        }
        pushUndoCheckpoint("Freeze & Flatten Track", before);
        syncAllViews();
    };

    arrangementView_.onBounceMidiClipToAudio = [this](const std::string& cid, const std::string& tid) {
        const auto* srcTrk = project_.findTrackById(tid);
        if (!srcTrk || srcTrk->type != TrackType::Midi) return;
        const MidiClip* targetMc = nullptr;
        for (const auto& mc : srcTrk->midiClips) {
            if (mc.id == cid) { targetMc = &mc; break; }
        }
        if (!targetMc || targetMc->lengthBeats <= 0.01) return;

        ProjectModel bounceProj;
        bounceProj.projectName = project_.projectName;
        bounceProj.bpm = project_.bpm;
        bounceProj.timeSigNumerator = project_.timeSigNumerator;
        bounceProj.timeSigDenominator = project_.timeSigDenominator;
        bounceProj.projectKey = project_.projectKey;
        bounceProj.tracks = project_.tracks;
        bounceProj.returns = project_.returns;
        bounceProj.master = project_.master;
        for (auto& bt : bounceProj.tracks) {
            if (bt.id == tid) {
                MidiClip shifted = *targetMc;
                shifted.startBeat = 0.0;
                bt.midiClips = { std::move(shifted) };
                bt.audioClips.clear();
            }
        }

        const auto folder = currentProjectFolder_.empty()
            ? juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("AngelDaw").getChildFile("Bounced")
            : juce::File(currentProjectFolder_.string()).getChildFile("samples");
        folder.createDirectory();
        const auto wavFile = folder.getChildFile("bounce_" + juce::String(targetMc->name).retainCharacters("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")
                                                   + "_" + juce::String(juce::Time::currentTimeMillis()) + ".wav");
        if (!audioEngine_.freezeTrackToWav(bounceProj, tid, wavFile.getFullPathName().toStdString(), targetMc->lengthBeats)) {
            return;
        }

        const auto before = ProjectStateSnapshot::capture(project_);
        TrackModel bouncedTrack;
        bouncedTrack.id = ProjectModel::generateId("trk");
        bouncedTrack.name = targetMc->name + " [Audio]";
        bouncedTrack.type = TrackType::Audio;
        bouncedTrack.colorHex = targetMc->colorHex;
        bouncedTrack.parentGroupId = srcTrk->parentGroupId;

        AudioClip ac;
        ac.id = ProjectModel::generateId("aclip");
        ac.sourceId = "src_" + ac.id;
        ac.name = targetMc->name + " [Bounce]";
        ac.relativeFilePath = wavFile.getFullPathName().toStdString();
        ac.startBeat = targetMc->startBeat;
        ac.lengthBeats = targetMc->lengthBeats;
        ac.sourceBpm = project_.bpm;
        ac.detectedBpm = project_.bpm;
        ac.warped = true;
        ac.looped = false;
        ac.scaleAdherenceEnabled = false;
        ac.colorHex = targetMc->colorHex;
        bouncedTrack.audioClips.push_back(std::move(ac));

        // Insert right after source track
        auto insertIt = project_.tracks.end();
        for (auto it = project_.tracks.begin(); it != project_.tracks.end(); ++it) {
            if (it->id == tid) { insertIt = std::next(it); break; }
        }
        project_.tracks.insert(insertIt, std::move(bouncedTrack));
        pushUndoCheckpoint("Bounce MIDI Clip to Audio", before);
        syncAllViews();
    };

    arrangementView_.onBounceTrackOrGroupToAudio = [this](const std::string& tid, double startBeat, double lengthBeats) {
        const auto* srcTrk = project_.findTrackById(tid);
        if (!srcTrk || (srcTrk->type != TrackType::Audio && srcTrk->type != TrackType::Midi && srcTrk->type != TrackType::Group)) return;
        const double safeStart = std::max(0.0, startBeat);
        const double safeLen = std::max(0.25, lengthBeats);

        const auto folder = currentProjectFolder_.empty()
            ? juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("AngelDaw").getChildFile("Bounced")
            : juce::File(currentProjectFolder_.string()).getChildFile("samples");
        folder.createDirectory();
        const auto safeName = juce::String(srcTrk->name).retainCharacters("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-");
        const auto wavFile = folder.getChildFile("bounce_" + (safeName.isEmpty() ? juce::String("track") : safeName)
                                                 + "_" + juce::String(juce::Time::currentTimeMillis()) + ".wav");
        if (!audioEngine_.freezeTrackToWav(project_, tid, wavFile.getFullPathName().toStdString(), safeLen, safeStart)) {
            return;
        }

        const auto before = ProjectStateSnapshot::capture(project_);
        const std::string srcName = srcTrk->name;
        const std::string srcColor = srcTrk->colorHex;
        const std::string srcParent = srcTrk->parentGroupId;
        const bool isGroup = (srcTrk->type == TrackType::Group);

        TrackModel bouncedTrack;
        bouncedTrack.id = ProjectModel::generateId("trk");
        bouncedTrack.name = srcName + " [Bounce]";
        bouncedTrack.type = TrackType::Audio;
        bouncedTrack.colorHex = srcColor;
        bouncedTrack.parentGroupId = srcParent;

        AudioClip ac;
        ac.id = ProjectModel::generateId("aclip");
        ac.sourceId = "src_" + ac.id;
        ac.name = srcName + " [Bounce]";
        ac.relativeFilePath = currentProjectFolder_.empty()
            ? wavFile.getFullPathName().toStdString()
            : ProjectSerializer::toPortableRelativePath(currentProjectFolder_, wavFile.getFullPathName().toStdString());
        ac.startBeat = safeStart;
        ac.lengthBeats = safeLen;
        ac.sourceBpm = project_.bpm;
        ac.detectedBpm = project_.bpm;
        ac.warped = true;
        ac.looped = false;
        ac.scaleAdherenceEnabled = false;
        ac.colorHex = srcColor;
        bouncedTrack.audioClips.push_back(std::move(ac));

        auto isDescendantOf = [&](const std::string& candidateId, const std::string& ancestorId) -> bool {
            std::string cur = candidateId;
            int guard = 0;
            while (!cur.empty() && guard++ < 16) {
                const auto* tr = project_.findTrackById(cur);
                if (!tr) break;
                if (tr->parentGroupId == ancestorId) return true;
                cur = tr->parentGroupId;
            }
            return false;
        };

        // Insert right after source track (or after the last descendant if bouncing a Group)
        size_t insertIdx = project_.tracks.size();
        for (size_t i = 0; i < project_.tracks.size(); ++i) {
            if (project_.tracks[i].id == tid || (isGroup && isDescendantOf(project_.tracks[i].id, tid))) {
                insertIdx = i + 1;
            }
        }
        project_.tracks.insert(project_.tracks.begin() + static_cast<std::ptrdiff_t>(insertIdx), std::move(bouncedTrack));
        pushUndoCheckpoint("Bounce to New Audio Track", before);
        syncAllViews();
    };

    arrangementView_.onCleanAudioClip = [this](const std::string&) {
        openAudioCleanupWindow(CleanupScope::SelectedClips, arrangementView_.getSelectedTrackId());
    };
    arrangementView_.onCleanTrackAudio = [this](const std::string& tid) {
        openAudioCleanupWindow(CleanupScope::EntireTrack, tid);
    };

    bottomDock_.getMixer().onTrackSelected = [this](const std::string& tid) {
        arrangementView_.selectTrackExternal(tid);
        bottomDock_.getFxChain().setSelectedTrack(tid);
        bottomDock_.getPianoRoll().setSelectedTrack(tid);
        const auto* t = project_.findTrackById(tid);
        if (t) {
            if (t->drumRack.enabled) {
                bottomDock_.getDrumSequencer().setTargetTrack(t->id);
            }
            if (!t->midiClips.empty()) {
                bottomDock_.getPianoRoll().setTargetClip(t->midiClips.front().id);
            }
            if (!t->audioClips.empty()) {
                bottomDock_.getAudioClipEditor().setTargetClips({ t->audioClips.front().id });
            }
        }
        commandManager_.validatePanelsForTrack(t);
        resized();
    };

    bottomDock_.getMixer().onCopyTrackFxChain = [this](const std::string& tid) {
        bottomDock_.getFxChain().copyTrackFxChain(tid);
    };

    bottomDock_.getMixer().onPasteTrackFxChain = [this](const std::string& tid) {
        bottomDock_.getFxChain().pasteTrackFxChain(tid);
    };

    bottomDock_.getMixer().onPluginDroppedOnTrack = [this](const std::string& slotId, const std::string& targetTid, bool copy) {
        bottomDock_.getFxChain().transferPluginSlotToTrack(slotId, targetTid, copy);
    };

    bottomDock_.getMixer().onFxRackDroppedOnTrack = [this](const std::string& rackName, const std::string& targetTid) {
        bottomDock_.getFxChain().loadFxRackByName(rackName, targetTid, false);
    };

    bottomDock_.getMixer().onBrowserPluginDroppedOnTrack = attachBrowserPluginToTrack;

    bottomDock_.getFxChain().onBeforeEdit = [this](const std::string&) {
        pendingUndoSnapshot_ = ProjectStateSnapshot::capture(project_);
        hasPendingUndoSnapshot_ = true;
    };
    bottomDock_.getFxChain().onAfterEdit = [this](const std::string& actionName) {
        if (hasPendingUndoSnapshot_) {
            pushUndoCheckpoint(actionName, pendingUndoSnapshot_);
            hasPendingUndoSnapshot_ = false;
        }
    };

    bottomDock_.getFxChain().onRackLibraryChanged = [this]() {
        rightBrowser_.refreshRacksTree();
    };

    bottomDock_.getFxChain().onChainMutated = [this]() {
        audioEngine_.rebuildGraph(project_);
    };

    bottomDock_.getFxChain().onOpenDrumSequencerRequested = [this](const std::string& tid) {
        bottomDock_.getDrumSequencer().setTargetTrack(tid);
        commandManager_.openDrumSequencer();
    };

    bottomDock_.getFxChain().onDrumRackMutated = [this](const std::string& tid) {
        arrangementView_.rebuildFromProject();
        bottomDock_.getDrumSequencer().setTargetTrack(tid);
    };

    bottomDock_.getFxChain().onAutomatePluginParam = [this](const std::string& tid, const std::string& slotId, int pIdx, const std::string& pName) {
        arrangementView_.selectOrAddAutomationLane(tid, AutomationTargetType::PluginParam, slotId, pIdx, pName, 0.0f, 1.0f);
    };
    bottomDock_.getFxChain().onAutomateGroupMacro = [this](const std::string& tid, const std::string& groupId, int macroIdx, const std::string& macroName) {
        arrangementView_.selectOrAddAutomationLane(tid, AutomationTargetType::GroupMacro, groupId, macroIdx, macroName, 0.0f, 1.0f);
    };

    bottomDock_.getDrumSequencer().onBeforeEdit = [this](const std::string&) {
        pendingUndoSnapshot_ = ProjectStateSnapshot::capture(project_);
        hasPendingUndoSnapshot_ = true;
    };
    bottomDock_.getDrumSequencer().onAfterEdit = [this](const std::string& actionName) {
        if (hasPendingUndoSnapshot_) {
            pushUndoCheckpoint(actionName, pendingUndoSnapshot_);
            hasPendingUndoSnapshot_ = false;
        }
    };
    bottomDock_.getDrumSequencer().onPatternMutated = [this]() {
        arrangementView_.rebuildFromProject();
        bottomDock_.getPianoRoll().repaint();
        audioEngine_.rebuildGraph(project_);
    };
    bottomDock_.getDrumSequencer().onSelectRowFxRequested = [this](const std::string& tid, int rowIdx) {
        bottomDock_.getFxChain().setSelectedDrumRow(tid, rowIdx);
    };
    bottomDock_.getDrumSequencer().onSelectRackFxRequested = [this](const std::string& tid) {
        bottomDock_.getFxChain().setSelectedDrumRackBus(tid);
    };

    bottomDock_.getMixer().onBeforeEdit = [this](const std::string&) {
        pendingUndoSnapshot_ = ProjectStateSnapshot::capture(project_);
        hasPendingUndoSnapshot_ = true;
    };
    bottomDock_.getMixer().onAfterEdit = [this](const std::string& actionName) {
        if (hasPendingUndoSnapshot_) {
            pushUndoCheckpoint(actionName, pendingUndoSnapshot_);
            hasPendingUndoSnapshot_ = false;
        }
    };

    bottomDock_.getMixer().onMixerMutated = [this]() {
        audioEngine_.syncAtomicParameters(project_);
    };
    bottomDock_.getMixer().onAddReturnTrackRequested = [this]() {
        const auto before = ProjectStateSnapshot::capture(project_);
        const char letter = static_cast<char>('A' + static_cast<int>(project_.returns.size()));
        const std::string name = std::string(1, letter) + " Return";
        project_.addReturnTrack(name);
        pushUndoCheckpoint("Add Return Track", before);
        syncAllViews();
    };
    bottomDock_.getMixer().onArmChanged = [this](const std::string&, bool) {
        arrangementView_.rebuildFromProject();
        audioEngine_.syncAtomicParameters(project_);
    };

    bottomDock_.getPianoRoll().onBeforeClipEdit = [this](const std::string&) {
        pendingUndoSnapshot_ = ProjectStateSnapshot::capture(project_);
        hasPendingUndoSnapshot_ = true;
    };

    bottomDock_.getPianoRoll().onAfterClipEdit = [this](const std::string& actionName) {
        if (hasPendingUndoSnapshot_) {
            pushUndoCheckpoint(actionName, pendingUndoSnapshot_);
            hasPendingUndoSnapshot_ = false;
        }
    };

    bottomDock_.getPianoRoll().onSwitchToClipRequested = [this](const std::string& cid, const std::string& tid) {
        bottomDock_.getPianoRoll().setTargetClip(cid);
        bottomDock_.getPianoRoll().setSelectedTrack(tid);
        bottomDock_.getFxChain().setSelectedTrack(tid);
    };

    bottomDock_.getPianoRoll().onClipMutated = [this]() {
        arrangementView_.rebuildFromProject();
        audioEngine_.rebuildGraph(project_);
    };

    bottomDock_.getAudioClipEditor().onBeforeClipEdit = [this](const std::string&) {
        pendingUndoSnapshot_ = ProjectStateSnapshot::capture(project_);
        hasPendingUndoSnapshot_ = true;
    };
    bottomDock_.getAudioClipEditor().onAfterClipEdit = [this](const std::string& actionName) {
        if (hasPendingUndoSnapshot_) {
            pushUndoCheckpoint(actionName, pendingUndoSnapshot_);
            hasPendingUndoSnapshot_ = false;
        }
    };

    bottomDock_.getAudioClipEditor().onClipMutated = [this]() {
        arrangementView_.rebuildFromProject();
        audioEngine_.rebuildGraph(project_);
    };

    bottomDock_.getAudioClipEditor().onSliceToDrumRack =
        [this](const AudioClip& clip,
               const std::vector<std::pair<std::string, std::shared_ptr<juce::AudioBuffer<float>>>>& slices,
               double sampleRate,
               const std::vector<double>& sliceBeats,
               const std::vector<double>& sliceLengths) {
        if (slices.empty()) return;
        const auto before = ProjectStateSnapshot::capture(project_);
        auto& drumTrack = project_.addDrumRackTrack(clip.name + " Slices");
        drumTrack.drumRack.slots.clear();

        const auto slicesDir = currentProjectFolder_.empty()
            ? juce::File()
            : juce::File(currentProjectFolder_.string()).getChildFile("samples").getChildFile("slices");
        if (slicesDir != juce::File()) slicesDir.createDirectory();

        juce::WavAudioFormat wavFmt;
        const size_t count = std::min<size_t>(16, slices.size());
        for (size_t i = 0; i < count; ++i) {
            const auto& sliceName = slices[i].first;
            const auto& sliceBuf = slices[i].second;
            if (!sliceBuf || sliceBuf->getNumSamples() <= 0) continue;

            std::string relPath = "./samples/slices/" + clip.id + "_s" + std::to_string(i + 1) + ".wav";
            if (slicesDir != juce::File()) {
                auto outFile = slicesDir.getChildFile(juce::String(clip.id) + "_s" + juce::String(static_cast<int>(i + 1)) + ".wav");
                outFile.deleteFile();
                if (auto stream = std::unique_ptr<juce::FileOutputStream>(outFile.createOutputStream())) {
                    if (auto writer = std::unique_ptr<juce::AudioFormatWriter>(
                            wavFmt.createWriterFor(stream.get(), sampleRate > 0.0 ? sampleRate : 44100.0,
                                                   static_cast<unsigned int>(sliceBuf->getNumChannels()), 24, {}, 0))) {
                        stream.release();
                        writer->writeFromAudioSampleBuffer(*sliceBuf, 0, sliceBuf->getNumSamples());
                    }
                }
                relPath = ProjectSerializer::toPortableRelativePath(currentProjectFolder_, std::filesystem::path(outFile.getFullPathName().toStdString()));
            }
            audioEngine_.getAudioCache().registerBuffer(relPath, sliceBuf, sampleRate > 0.0 ? sampleRate : 44100.0);

            DrumSlotModel pad;
            pad.slotId = ProjectModel::generateId("pad");
            pad.name = sliceName;
            pad.midiNote = 36 + static_cast<int>(i);
            pad.sampleFilePath = relPath;
            pad.colorHex = drumTrack.colorHex;
            pad.chokeGroup = 1;
            drumTrack.drumRack.slots.push_back(std::move(pad));
        }

        if (!drumTrack.midiClips.empty()) {
            auto& mc = drumTrack.midiClips.front();
            mc.notes.clear();
            const double startOffset = sliceBeats.empty() ? 0.0 : sliceBeats.front();
            for (size_t i = 0; i < count; ++i) {
                MidiNote n;
                n.id = ProjectModel::generateId("mn");
                n.pitch = 36 + static_cast<int>(i);
                n.startBeat = (i < sliceBeats.size()) ? std::max(0.0, sliceBeats[i] - startOffset) : static_cast<double>(i);
                n.lengthBeats = (i < sliceLengths.size()) ? std::max(0.125, sliceLengths[i]) : 0.5;
                n.velocity = 0.9f;
                mc.notes.push_back(std::move(n));
            }
        }

        pushUndoCheckpoint("Slice to Drum Rack", before);
        arrangementView_.selectTrackExternal(drumTrack.id);
        bottomDock_.getDrumSequencer().setTargetTrack(drumTrack.id);
        commandManager_.openDrumSequencer();
        syncAllViews();
    };

    // Initial plugin instantiation, selection & panel state
    instantiateProjectPlugins();
    for (const auto& t : project_.tracks) {
        if (t.name == "MIDI Keys" && !t.midiClips.empty()) {
            bottomDock_.getFxChain().setSelectedTrack(t.id);
            bottomDock_.getPianoRoll().setSelectedTrack(t.id);
            bottomDock_.getPianoRoll().setTargetClip(t.midiClips.front().id);
            break;
        }
    }
    bottomDock_.applyPanelState(commandManager_.getPanelState());
    audioEngine_.rebuildGraph(project_);
    lastAutosaveMs_ = juce::Time::currentTimeMillis();
    if (!juce::JUCEApplication::getInstance()->getCommandLineParameters().contains("--dump-screenshots")) {
        checkCrashRecovery();
        const auto appDir = std::filesystem::path(PluginHostManager::getAppDataDir().getFullPathName().toStdString());
        ProjectSerializer::writeSessionLock(appDir);
    }
    agentBridge_ = std::make_unique<AgentBridge>(project_, audioEngine_, [this]() {
        audioEngine_.rebuildGraph(project_);
        syncAllViews();
    });
    agentBridge_->start(47891);

    startTimerHz(30);
}

MainWorkspaceComponent::~MainWorkspaceComponent() {
    stopTimer();
    audioCleanupWindow_.reset();
    bottomDock_.getFxChain().closeAllNativePluginWindows();
    if (!juce::JUCEApplication::getInstance()->getCommandLineParameters().contains("--dump-screenshots")) {
        const auto appDir = std::filesystem::path(PluginHostManager::getAppDataDir().getFullPathName().toStdString());
        ProjectSerializer::clearSessionLockAndAutosave(appDir);
    }
    juce::Desktop::getInstance().removeGlobalMouseListener(this);
    commandManager_.getJuceCommandManager().setFirstCommandTarget(nullptr);
    removeKeyListener(commandManager_.getJuceCommandManager().getKeyMappings());
    setLookAndFeel(nullptr);
}

void MainWorkspaceComponent::pushUndoCheckpoint(const std::string& actionName, const ProjectStateSnapshot& before) {
    const auto after = ProjectStateSnapshot::capture(project_);
    project_.executeCommand(std::make_unique<ProjectSnapshotCommand>(actionName, before, after));
    setProjectDirty(true);
}

void MainWorkspaceComponent::setProjectDirty(bool dirty) {
    projectDirty_ = dirty;
    transportBar_.setProjectDirtyState(project_.projectName, dirty);
    if (auto* win = findParentComponentOfClass<juce::DocumentWindow>()) {
        const juce::String nm = project_.projectName.empty() ? "Untitled" : juce::String(project_.projectName);
        win->setName("AngelDaw - " + nm + (dirty ? "*" : ""));
    }
}

void MainWorkspaceComponent::checkCrashRecovery() {
    const auto appDir = std::filesystem::path(PluginHostManager::getAppDataDir().getFullPathName().toStdString());
    if (!ProjectSerializer::hasRecoverableAutosave(appDir)) return;
    juce::Component::SafePointer<MainWorkspaceComponent> safeThis(this);
    juce::MessageManager::callAsync([safeThis, appDir]() {
        if (!safeThis) return;
        juce::AlertWindow::showOkCancelBox(
            juce::MessageBoxIconType::QuestionIcon,
            "Recover Unsaved Session",
            "AngelDaw found an autosaved session from an unexpected exit. Restore it?",
            "Restore",
            "Discard",
            safeThis.getComponent(),
            juce::ModalCallbackFunction::create([safeThis, appDir](int res) {
                if (!safeThis) return;
                if (res == 1) {
                    ProjectModel recovered;
                    std::filesystem::path srcFolder;
                    if (ProjectSerializer::loadAutosave(appDir / "autosave", recovered, srcFolder)) {
                        safeThis->bottomDock_.getFxChain().closeAllNativePluginWindows();
                        safeThis->commandManager_.closeAllClipEditors();
                        safeThis->audioEngine_.getPluginHost().clearAllSlotInstances();
                        safeThis->project_ = std::move(recovered);
                        safeThis->currentProjectFolder_ = srcFolder;
                        if (!srcFolder.empty()) {
                            safeThis->audioEngine_.getAudioCache().setProjectFolder(srcFolder);
                        }
                        safeThis->project_.clearHistory();
                        safeThis->setProjectDirty(true);
                        safeThis->syncAllViews();
                    }
                } else {
                    std::error_code ec;
                    std::filesystem::remove_all(appDir / "autosave", ec);
                }
            }));
    });
}

void MainWorkspaceComponent::timerCallback() {
    if (audioEngine_.consumeGraphRebuildNeeded()) {
        audioEngine_.rebuildGraph(project_);
    }

    // Drain Hardware MIDI Learn bindings & RT CC updates
    {
        auto& ml = audioEngine_.getMidiLearn();
        int ch = 0, cc = 0;
        MidiLearnArmedTarget learned;
        if (ml.consumeLearnedCc(ch, cc, learned)) {
            const auto before = ProjectStateSnapshot::capture(project_);
            project_.midiMappings.erase(
                std::remove_if(project_.midiMappings.begin(), project_.midiMappings.end(),
                               [&](const MidiCcMapping& m) {
                                   return m.targetType == learned.targetType &&
                                          m.trackId == learned.trackId &&
                                          m.deviceId == learned.deviceId &&
                                          m.paramId == learned.paramId;
                               }),
                project_.midiMappings.end());
            MidiCcMapping nm;
            nm.id = ProjectModel::generateId("mcc");
            nm.midiChannel = ch;
            nm.ccNumber = cc;
            nm.targetType = learned.targetType;
            nm.trackId = learned.trackId;
            nm.deviceId = learned.deviceId;
            nm.paramId = learned.paramId;
            project_.midiMappings.push_back(std::move(nm));
            pushUndoCheckpoint("MIDI Learn CC" + std::to_string(cc), before);
            ml.syncMappings(project_.midiMappings);
            setProjectDirty(true);
            repaint();
        }

        MidiLearnManager::PendingUiUpdate updates[32];
        const int nUpd = ml.drainPendingUiUpdates(updates, 32);
        if (nUpd > 0) {
            bool anyTrackMod = false;
            for (int i = 0; i < nUpd; ++i) {
                const uint32_t idx = updates[i].mappingIndex;
                if (idx >= project_.midiMappings.size()) continue;
                const auto& m = project_.midiMappings[idx];
                const float norm = updates[i].normalizedValue;
                if (auto* trk = project_.findTrackById(m.trackId)) {
                    if (m.targetType == MidiTargetType::TrackVolume) {
                        trk->volumeDb = -60.0f + norm * 66.0f;
                        anyTrackMod = true;
                    } else if (m.targetType == MidiTargetType::TrackPan) {
                        trk->pan = -1.0f + norm * 2.0f;
                        anyTrackMod = true;
                    } else if (m.targetType == MidiTargetType::TrackSend) {
                        const int sIdx = std::atoi(m.paramId.c_str());
                        if (sIdx >= 0 && sIdx < static_cast<int>(trk->sends.size())) {
                            trk->sends[static_cast<size_t>(sIdx)].levelDb = -60.0f + norm * 66.0f;
                            anyTrackMod = true;
                        }
                    } else if (m.targetType == MidiTargetType::UtilityParam) {
                        if (m.paramId == "gain") trk->utility.gainDb = -24.0f + norm * 48.0f;
                        else if (m.paramId == "width") trk->utility.widthPercent = norm * 200.0f;
                        else if (m.paramId == "pan") trk->utility.pan = -1.0f + norm * 2.0f;
                        anyTrackMod = true;
                    } else if (m.targetType == MidiTargetType::DeviceParam) {
                        if (auto inst = audioEngine_.getPluginHost().getSlotInstance(m.deviceId)) {
                            const int pIdx = std::atoi(m.paramId.c_str());
                            const auto& params = inst->getParameters();
                            if (pIdx >= 0 && pIdx < params.size()) {
                                params[pIdx]->setValueNotifyingHost(norm);
                            }
                        }
                    }
                }
            }
            if (anyTrackMod) {
                audioEngine_.syncAtomicParameters(project_);
                bottomDock_.getMixer().rebuildStrips();
                arrangementView_.rebuildFromProject();
            }
        }
    }
    if (bottomDock_.getAudioClipEditor().isVisible()) {
        bottomDock_.getAudioClipEditor().setPlayheadBeat(audioEngine_.getTransport().getPlayheadBeats());
    }

    if (computerMidi_.isEnabled()) {
        computerMidi_.pollReleasedKeys([this](const juce::MidiMessage& msg) {
            audioEngine_.injectLiveMidiMessage(msg);
        });
    }

    const int64_t nowMs = juce::Time::currentTimeMillis();
    if (!audioEngine_.getTransport().isRecording() && (nowMs - lastAutosaveMs_ >= 30000)) {
        auto hasAnyPlugins = [&]() {
            auto trackHas = [](const TrackModel& t) {
                return !t.pluginSlots.empty() || !t.deviceGroups.empty() || t.drumRack.enabled;
            };
            if (trackHas(project_.master)) return true;
            for (const auto& t : project_.tracks) if (trackHas(t)) return true;
            for (const auto& r : project_.returns) if (trackHas(r)) return true;
            return false;
        };
        if (projectDirty_ || hasAnyPlugins()) {
            lastAutosaveMs_ = nowMs;
            captureProjectPluginStates();
            const auto appDir = std::filesystem::path(PluginHostManager::getAppDataDir().getFullPathName().toStdString());
            ProjectSerializer::saveAutosave(project_, appDir / "autosave", currentProjectFolder_);
        }
    }

    if (!audioEngine_.getTransport().isRecording()) return;

    // Loop recording -> archive completed passes for ALL armed tracks into TrackModel::takeLanes
    const uint64_t wrapCount = audioEngine_.getTransport().getLoopWrapCount();
    if (wrapCount != lastRecordLoopWrapCount_) {
        lastRecordLoopWrapCount_ = wrapCount;
        if (audioEngine_.getRecorder().isAudioRecording() && !recordingTrackIds_.empty()) {
            const auto completedTakes = audioEngine_.getRecorder().stopAllAudioRecording();
            const auto recDir = currentProjectFolder_.empty()
                ? std::filesystem::path(PluginHostManager::getAppDataDir().getChildFile("Recordings").getFullPathName().toStdString())
                : (currentProjectFolder_ / "recordings");
            std::vector<TrackRecordRequest> nextRequests;
            for (const auto& take : completedTakes) {
                if (auto* trk = project_.findTrackById(take.trackId)) {
                    TakeLane lane;
                    lane.id = ProjectModel::generateId("take");
                    lane.name = "Take " + std::to_string(trk->takeLanes.size() + 1);
                    if (std::filesystem::exists(take.filePath)) {
                        AudioClip ac;
                        ac.id = ProjectModel::generateId("aclip");
                        ac.sourceId = "rec_" + take.filePath.stem().string();
                        ac.name = lane.name;
                        ac.relativeFilePath = ProjectSerializer::toPortableRelativePath(currentProjectFolder_, take.filePath);
                        ac.startBeat = project_.loopStartBeat;
                        ac.lengthBeats = project_.loopLengthBeats;
                        ac.sourceBpm = project_.bpm;
                        ac.detectedBpm = project_.bpm;
                        ac.colorHex = trk->colorHex;
                        lane.audioClips.push_back(std::move(ac));
                    }
                    trk->takeLanes.push_back(std::move(lane));
                    trk->takeLanesExpanded = true;

                    TrackRecordRequest req;
                    req.trackId = trk->id;
                    req.recordingsDir = recDir;
                    req.fileStem = "take_" + trk->id + "_" + std::to_string(juce::Time::currentTimeMillis());
                    RecorderEngine::parseInputSpec(trk->audioInputChannel, req.startChannel, req.numChannels);
                    nextRequests.push_back(std::move(req));
                }
            }
            if (!nextRequests.empty()) {
                audioEngine_.getRecorder().startMultiAudioRecording(nextRequests, audioEngine_.getSampleRate());
            }
            arrangementView_.rebuildFromProject();
            setProjectDirty(true);
        }
    }

    // Drain recorded MIDI (hardware controller, QWERTY, and Pad Chords) into armed MIDI tracks
    {
        juce::MidiBuffer incomingRaw;
        juce::MidiBuffer incomingPad;
        audioEngine_.drainRecordedMidi(incomingRaw, &incomingPad);
        if (!incomingRaw.isEmpty() || !incomingPad.isEmpty()) {
            const double beat = audioEngine_.getTransport().getPlayheadBeats();
            const double sr = std::max(8000.0, audioEngine_.getSampleRate());
            const double bpm = std::max(20.0, project_.bpm);
            const double beatsPerSample = bpm / (60.0 * sr);
            const bool overdub = audioEngine_.getRecorder().isMidiOverdubEnabled();
            bool anyTrackUpdated = false;

            for (auto& t : project_.tracks) {
                if (t.type != TrackType::Midi || !t.recordArm || t.midiInputDevice == "None") continue;
                if (midiRecordTrackId_ != t.id) {
                    midiRecordProcessor_.reset();
                    midiRecordTrackId_ = t.id;
                }

                juce::MidiBuffer combined;
                combined.ensureSize(32768);
                if (!incomingRaw.isEmpty()) {
                    const int blockSize = std::max(1, audioEngine_.getBlockSize());
                    midiRecordProcessor_.processBlock(incomingRaw, combined, t.midiPerformance,
                                                      project_.projectKey, sr, blockSize,
                                                      t.midiPerformance.recordExpandedChords);
                }
                if (!incomingPad.isEmpty()) {
                    combined.addEvents(incomingPad, 0, -1, 0);
                }
                if (combined.isEmpty()) continue;

                // Locate or create the target MidiClip for this recording pass
                MidiClip* targetClip = nullptr;
                if (overdub) {
                    for (auto& c : t.midiClips) {
                        if (beat >= c.startBeat && beat <= c.startBeat + c.lengthBeats) {
                            targetClip = &c;
                            break;
                        }
                    }
                } else {
                    auto itClipId = activeMidiRecordClipIds_.find(t.id);
                    if (itClipId != activeMidiRecordClipIds_.end()) {
                        for (auto& c : t.midiClips) {
                            if (c.id == itClipId->second) { targetClip = &c; break; }
                        }
                    }
                }
                if (!targetClip) {
                    MidiClip mc;
                    mc.id = ProjectModel::generateId("mclip");
                    mc.sourceId = "src_" + mc.id;
                    mc.name = t.name + "_Take";
                    mc.startBeat = std::max(0.0, std::floor(std::min(beat, recordStartBeat_) / 4.0) * 4.0);
                    mc.lengthBeats = std::max(4.0, std::ceil((beat - mc.startBeat + 4.0) / 4.0) * 4.0);
                    mc.scaleAdherenceEnabled = t.scaleAwarenessEnabled;
                    mc.sourceKey = project_.projectKey;
                    mc.colorHex = t.colorHex;
                    t.midiClips.push_back(std::move(mc));
                    targetClip = &t.midiClips.back();
                    activeMidiRecordClipIds_[t.id] = targetClip->id;
                }

                auto& heldNotes = activeMidiRecordNotes_[t.id];
                for (const auto metadata : combined) {
                    const auto msg = metadata.getMessage();
                    const double absBeat = beat + static_cast<double>(metadata.samplePosition) * beatsPerSample;
                    const double relBeat = std::max(0.0, absBeat - targetClip->startBeat);
                    if (relBeat + 0.5 > targetClip->lengthBeats) {
                        targetClip->lengthBeats = std::ceil((relBeat + 4.0) / 4.0) * 4.0;
                    }
                    if (!overdub) {
                        // In replace (non-overdub) mode, remove/trim any existing clips underneath the new recording range
                        const std::string activeId = targetClip->id;
                        const double recStart = targetClip->startBeat;
                        const double recEnd = recStart + targetClip->lengthBeats;
                        for (auto cit = t.midiClips.begin(); cit != t.midiClips.end(); ) {
                            if (cit->id == activeId) { ++cit; continue; }
                            const double cStart = cit->startBeat;
                            const double cEnd = cStart + cit->lengthBeats;
                            if (cEnd <= recStart + 1e-6 || cStart >= recEnd - 1e-6) {
                                ++cit;
                                continue;
                            }
                            if (cStart >= recStart - 1e-6 && cEnd <= recEnd + 1e-6) {
                                cit = t.midiClips.erase(cit);
                                continue;
                            }
                            if (cStart < recStart - 1e-6 && cEnd > recEnd + 1e-6) {
                                // Recording falls strictly inside an existing clip: split into left + right halves
                                MidiClip rightHalf = *cit;
                                rightHalf.id = ProjectModel::generateId("mclip");
                                rightHalf.startBeat = recEnd;
                                rightHalf.lengthBeats = std::max(0.0625, cEnd - recEnd);
                                const double trimAmt = recEnd - cStart;
                                for (auto& n : rightHalf.notes) n.startBeat -= trimAmt;
                                rightHalf.notes.erase(std::remove_if(rightHalf.notes.begin(), rightHalf.notes.end(),
                                    [](const MidiNote& n) { return n.startBeat + n.lengthBeats <= 0.0; }),
                                    rightHalf.notes.end());
                                for (auto& n : rightHalf.notes) {
                                    if (n.startBeat < 0.0) {
                                        n.lengthBeats = std::max(0.0625, n.lengthBeats + n.startBeat);
                                        n.startBeat = 0.0;
                                    }
                                }
                                cit->lengthBeats = std::max(0.0625, recStart - cStart);
                                cit->notes.erase(std::remove_if(cit->notes.begin(), cit->notes.end(),
                                    [len = cit->lengthBeats](const MidiNote& n) { return n.startBeat >= len; }),
                                    cit->notes.end());
                                const size_t idx = static_cast<size_t>(std::distance(t.midiClips.begin(), cit));
                                t.midiClips.push_back(std::move(rightHalf));
                                cit = t.midiClips.begin() + static_cast<std::ptrdiff_t>(idx) + 1;
                                continue;
                            }
                            if (cStart < recStart) {
                                cit->lengthBeats = std::max(0.0625, recStart - cStart);
                                cit->notes.erase(std::remove_if(cit->notes.begin(), cit->notes.end(),
                                    [len = cit->lengthBeats](const MidiNote& n) { return n.startBeat >= len; }),
                                    cit->notes.end());
                            } else {
                                const double trimAmt = recEnd - cStart;
                                cit->startBeat = recEnd;
                                cit->lengthBeats = std::max(0.0625, cEnd - recEnd);
                                for (auto& n : cit->notes) n.startBeat -= trimAmt;
                                cit->notes.erase(std::remove_if(cit->notes.begin(), cit->notes.end(),
                                    [](const MidiNote& n) { return n.startBeat + n.lengthBeats <= 0.0; }),
                                    cit->notes.end());
                                for (auto& n : cit->notes) {
                                    if (n.startBeat < 0.0) {
                                        n.lengthBeats = std::max(0.0625, n.lengthBeats + n.startBeat);
                                        n.startBeat = 0.0;
                                    }
                                }
                            }
                            ++cit;
                        }
                        // Re-acquire targetClip pointer in case vector erased earlier elements
                        targetClip = nullptr;
                        for (auto& c : t.midiClips) {
                            if (c.id == activeId) { targetClip = &c; break; }
                        }
                        if (!targetClip) break;
                    }
                    if (msg.isNoteOn()) {
                        MidiNote n;
                        n.id = ProjectModel::generateId("n");
                        n.pitch = msg.getNoteNumber();
                        n.startBeat = relBeat;
                        n.lengthBeats = 0.25;
                        n.velocity = std::clamp(msg.getFloatVelocity(), 0.05f, 1.0f);
                        heldNotes[n.pitch] = { n.id, relBeat };
                        targetClip->notes.push_back(std::move(n));
                    } else if (msg.isNoteOff()) {
                        auto hit = heldNotes.find(msg.getNoteNumber());
                        if (hit != heldNotes.end()) {
                            const double dur = std::max(0.0625, relBeat - hit->second.second);
                            for (auto nit = targetClip->notes.rbegin(); nit != targetClip->notes.rend(); ++nit) {
                                if (nit->id == hit->second.first) {
                                    nit->lengthBeats = dur;
                                    break;
                                }
                            }
                            heldNotes.erase(hit);
                        }
                    }
                }

                if (arrangementView_.getSelectedTrackId() == t.id) {
                    bottomDock_.getPianoRoll().setTargetClip(targetClip->id);
                }
                anyTrackUpdated = true;
            }

            if (anyTrackUpdated) {
                arrangementView_.rebuildFromProject();
                bottomDock_.getPianoRoll().repaint();
                // Do NOT rebuild audio graph mid-recording: rebuilding resets live synth voices
                // and schedules premature Note-Offs for newly recorded notes while monitoring.
                setProjectDirty(true);
            }
        }
    }
}

void MainWorkspaceComponent::handleRecordToggled(bool recording) {
    if (recording) {
        recordStartBeat_ = audioEngine_.getTransport().getPlayheadBeats();
        lastRecordLoopWrapCount_ = audioEngine_.getTransport().getLoopWrapCount();
        recordingTrackIds_.clear();
        activeMidiRecordClipIds_.clear();
        activeMidiRecordNotes_.clear();
        midiRecordProcessor_.reset();
        audioEngine_.clearRecordedMidi();

        const auto recDir = currentProjectFolder_.empty()
            ? std::filesystem::path(PluginHostManager::getAppDataDir().getChildFile("Recordings").getFullPathName().toStdString())
            : (currentProjectFolder_ / "recordings");

        const auto diskCheck = RecorderEngine::checkFreeDiskSpaceBytes(recDir);
        if (!diskCheck.ok) {
            const double freeMb = static_cast<double>(diskCheck.availableBytes) / (1024.0 * 1024.0);
            juce::AlertWindow::showMessageBoxAsync(
                juce::MessageBoxIconType::WarningIcon,
                "Low Disk Space",
                "Available disk space on the recordings drive is low ("
                    + juce::String(freeMb, 0) + " MB free, recommended >= 500 MB). Recording may fail if the drive fills up.");
        }

        std::vector<TrackRecordRequest> requests;
        const auto stamp = std::to_string(juce::Time::currentTimeMillis());
        for (const auto& t : project_.tracks) {
            if (t.type == TrackType::Audio && t.recordArm && t.audioInputChannel != "None") {
                recordingTrackIds_.push_back(t.id);
                TrackRecordRequest req;
                req.trackId = t.id;
                req.recordingsDir = recDir;
                req.fileStem = "take_" + t.id + "_" + stamp;
                RecorderEngine::parseInputSpec(t.audioInputChannel, req.startChannel, req.numChannels);
                requests.push_back(std::move(req));
            }
        }
        if (!requests.empty()) {
            audioEngine_.getRecorder().startMultiAudioRecording(requests, audioEngine_.getSampleRate());
        }
        const int ciBars = audioEngine_.getTransport().getCountInBars();
        if (ciBars > 0 && !audioEngine_.getTransport().isPlaying()) {
            audioEngine_.getTransport().startCountIn(ciBars, project_.timeSigNumerator);
        } else {
            audioEngine_.getTransport().setRecording(true);
            if (!audioEngine_.getTransport().isPlaying()) {
                audioEngine_.getTransport().play();
            }
        }
    } else {
        audioEngine_.getTransport().setRecording(false);
        const bool hadMidiRec = !activeMidiRecordClipIds_.empty();
        activeMidiRecordClipIds_.clear();
        activeMidiRecordNotes_.clear();
        if (hadMidiRec) {
            arrangementView_.rebuildFromProject();
            bottomDock_.getPianoRoll().repaint();
            audioEngine_.rebuildGraph(project_);
        }
        if (audioEngine_.getRecorder().isAudioRecording()) {
            const auto completedTakes = audioEngine_.getRecorder().stopAllAudioRecording();
            const double rawEndBeat = std::max(recordStartBeat_ + 0.5, audioEngine_.getTransport().getPlayheadBeats());
            const double rawLen = rawEndBeat - recordStartBeat_;

            double clipOffsetBeats = 0.0;
            const double compStartBeat = AudioEngine::computeCompensatedClipStartBeat(
                recordStartBeat_,
                audioEngine_.getReportedInputLatencySamples(),
                audioEngine_.getManualLatencyOffsetMs(),
                audioEngine_.getSampleRate(),
                project_.bpm,
                clipOffsetBeats);

            const bool overdub = audioEngine_.getRecorder().isMidiOverdubEnabled();
            const auto before = ProjectStateSnapshot::capture(project_);
            bool anyAdded = false;
            for (const auto& take : completedTakes) {
                if (!std::filesystem::exists(take.filePath)) continue;
                if (auto* trk = project_.findTrackById(take.trackId)) {
                    AudioClip ac;
                    ac.id = ProjectModel::generateId("aclip");
                    ac.sourceId = "rec_" + take.filePath.stem().string();
                    ac.name = take.filePath.stem().string();
                    ac.relativeFilePath = ProjectSerializer::toPortableRelativePath(currentProjectFolder_, take.filePath);
                    ac.startBeat = compStartBeat;
                    ac.offsetBeats = clipOffsetBeats;
                    ac.lengthBeats = std::max(0.25, rawLen - clipOffsetBeats);
                    ac.sourceBpm = project_.bpm;
                    ac.detectedBpm = project_.bpm;
                    ac.warpMode = WarpMode::Complex;
                    ac.scaleAdherenceEnabled = trk->scaleAwarenessEnabled;
                    ac.colorHex = trk->colorHex;

                    if (!overdub) {
                        const double recStart = ac.startBeat;
                        const double recEnd = recStart + ac.lengthBeats;
                        std::vector<AudioClip> splitTails;
                        for (auto cit = trk->audioClips.begin(); cit != trk->audioClips.end(); ) {
                            const double cStart = cit->startBeat;
                            const double cEnd = cStart + cit->lengthBeats;
                            if (cEnd <= recStart + 1e-6 || cStart >= recEnd - 1e-6) {
                                ++cit;
                                continue;
                            }
                            if (cStart >= recStart - 1e-6 && cEnd <= recEnd + 1e-6) {
                                cit = trk->audioClips.erase(cit);
                                continue;
                            }
                            if (cStart < recStart - 1e-6 && cEnd > recEnd + 1e-6) {
                                AudioClip rightHalf = *cit;
                                rightHalf.id = ProjectModel::generateId("aclip");
                                rightHalf.startBeat = recEnd;
                                rightHalf.offsetBeats += (recEnd - cStart);
                                rightHalf.lengthBeats = std::max(0.0625, cEnd - recEnd);
                                cit->lengthBeats = std::max(0.0625, recStart - cStart);
                                splitTails.push_back(std::move(rightHalf));
                            } else if (cStart < recStart) {
                                cit->lengthBeats = std::max(0.0625, recStart - cStart);
                            } else {
                                const double trimAmt = recEnd - cStart;
                                cit->startBeat = recEnd;
                                cit->offsetBeats += trimAmt;
                                cit->lengthBeats = std::max(0.0625, cEnd - recEnd);
                            }
                            ++cit;
                        }
                        for (auto& tail : splitTails) {
                            trk->audioClips.push_back(std::move(tail));
                        }
                    }

                    trk->audioClips.push_back(std::move(ac));
                    anyAdded = true;
                }
            }
            if (anyAdded) {
                pushUndoCheckpoint("Record Audio", before);
                captureProjectPluginStates();
                const auto appDir = std::filesystem::path(PluginHostManager::getAppDataDir().getFullPathName().toStdString());
                ProjectSerializer::saveAutosave(project_, appDir / "autosave", currentProjectFolder_);
                syncAllViews();
            }
        }
    }
}

void MainWorkspaceComponent::newProject() {
    bottomDock_.getFxChain().closeAllNativePluginWindows();
    commandManager_.closeAllClipEditors();
    audioEngine_.getPluginHost().clearAllSlotInstances();
    project_ = ProjectModel::createBlankProject();
    currentProjectFolder_.clear();
    project_.clearHistory();
    setProjectDirty(false);
    syncAllViews();
}

void MainWorkspaceComponent::openProjectFolder(const std::filesystem::path& folder) {
    ProjectModel loaded;
    if (ProjectSerializer::loadProject(folder, loaded)) {
        bottomDock_.getFxChain().closeAllNativePluginWindows();
        commandManager_.closeAllClipEditors();
        audioEngine_.getPluginHost().clearAllSlotInstances();
        currentProjectFolder_ = folder;
        audioEngine_.getAudioCache().setProjectFolder(folder);
        project_ = std::move(loaded);
        project_.clearHistory();
        const auto recFile = std::filesystem::path(PluginHostManager::getAppDataDir().getChildFile("recent_projects.json").getFullPathName().toStdString());
        ProjectSerializer::recordRecentProject(recFile, project_.projectName, folder);
        setProjectDirty(false);
        syncAllViews();
    }
}

void MainWorkspaceComponent::openProjectDialog() {
    fileChooser_ = std::make_unique<juce::FileChooser>("Open AngelDaw Project Folder");
    juce::Component::SafePointer<MainWorkspaceComponent> safeThis(this);
    fileChooser_->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
        [safeThis](const juce::FileChooser& fc) {
            if (!safeThis) return;
            const auto res = fc.getResult();
            if (res.exists()) {
                safeThis->openProjectFolder(std::filesystem::path(res.getFullPathName().toStdString()));
            }
        });
}

void MainWorkspaceComponent::saveProjectDialog() {
    fileChooser_ = std::make_unique<juce::FileChooser>("Save AngelDaw Project Bundle Folder");
    juce::Component::SafePointer<MainWorkspaceComponent> safeThis(this);
    fileChooser_->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectDirectories,
        [safeThis](const juce::FileChooser& fc) {
            if (!safeThis) return;
            const auto res = fc.getResult();
            if (res.getFullPathName().isNotEmpty()) {
                const auto folder = std::filesystem::path(res.getFullPathName().toStdString());
                safeThis->captureProjectPluginStates();
                if (ProjectSerializer::saveProject(safeThis->project_, folder)) {
                    safeThis->currentProjectFolder_ = folder;
                    safeThis->audioEngine_.getAudioCache().setProjectFolder(folder);
                    const auto recFile = std::filesystem::path(PluginHostManager::getAppDataDir().getChildFile("recent_projects.json").getFullPathName().toStdString());
                    ProjectSerializer::recordRecentProject(recFile, safeThis->project_.projectName, folder);
                    safeThis->setProjectDirty(false);
                }
            }
        });
}

void MainWorkspaceComponent::exportWavDialog() {
    ExportDialog::show(this, project_, audioEngine_, arrangementView_.getSelectedTrackId());
}

void MainWorkspaceComponent::openAudioCleanupWindow(CleanupScope scope, const std::string& trackId) {
    if (audioCleanupWindow_) {
        audioCleanupWindow_->setInitialTarget(scope, trackId);
        audioCleanupWindow_->toFront(true);
        return;
    }

    AudioCleanupWindow::Callbacks cbs;
    cbs.getProjectDir = [this]() { return currentProjectFolder_; };
    cbs.getSelectedClipIds = [this]() { return arrangementView_.getSelectedClipIds(); };
    cbs.getSelectedTrackId = [this]() { return arrangementView_.getSelectedTrackId(); };
    cbs.onBeforeEdit = [this](const std::string&) {
        pendingUndoSnapshot_ = ProjectStateSnapshot::capture(project_);
        hasPendingUndoSnapshot_ = true;
    };
    cbs.onAfterEdit = [this](const std::string& actionName) {
        if (hasPendingUndoSnapshot_) {
            pushUndoCheckpoint(actionName, pendingUndoSnapshot_);
            hasPendingUndoSnapshot_ = false;
        }
    };
    cbs.onCleanupApplied = [this]() {
        syncAllViews();
    };
    cbs.onWindowClosed = [this]() {
        audioCleanupWindow_.reset();
    };

    audioCleanupWindow_ = std::make_unique<AudioCleanupWindow>(project_, audioEngine_, std::move(cbs));
    audioCleanupWindow_->setInitialTarget(scope, trackId);
}

void MainWorkspaceComponent::instantiateProjectPlugins() {
    auto initSlot = [this](const PluginSlotModel& slot) {
        if (!audioEngine_.getPluginHost().getSlotInstance(slot.slotId)) {
            if (const auto* info = audioEngine_.getPluginHost().findPluginById(slot.pluginId)) {
                auto inst = audioEngine_.getPluginHost().createPluginInstance(
                    slot.slotId, *info, audioEngine_.getSampleRate(), audioEngine_.getBlockSize());
                if (inst && !slot.stateBase64.empty()) {
                    PluginHostManager::restorePluginStateBase64(*inst, slot.stateBase64);
                }
            }
        }
    };
    auto initTrackSlots = [&](TrackModel& t) {
        for (const auto& slot : t.pluginSlots) initSlot(slot);
        for (const auto& grp : t.deviceGroups) {
            for (const auto& child : grp.childDevices) initSlot(child);
        }
        if (t.drumRack.enabled) {
            for (const auto& rfx : t.drumRack.rackFxSlots) initSlot(rfx);
            for (const auto& dr : t.drumRack.slots) {
                for (const auto& fx : dr.fxSlots) initSlot(fx);
                if (!dr.instrumentSlotId.empty() && !dr.instrumentPluginId.empty() &&
                    !audioEngine_.getPluginHost().getSlotInstance(dr.instrumentSlotId)) {
                    if (const auto* info = audioEngine_.getPluginHost().findPluginById(dr.instrumentPluginId)) {
                        audioEngine_.getPluginHost().createPluginInstance(
                            dr.instrumentSlotId, *info, audioEngine_.getSampleRate(), audioEngine_.getBlockSize());
                    }
                }
            }
        }
    };
    for (auto& t : project_.tracks) initTrackSlots(t);
    for (auto& r : project_.returns) initTrackSlots(r);
    initTrackSlots(project_.master);
}

void MainWorkspaceComponent::captureProjectPluginStates() {
    auto captureSlot = [this](PluginSlotModel& slot) {
        if (auto inst = audioEngine_.getPluginHost().getSlotInstance(slot.slotId)) {
            slot.stateBase64 = PluginHostManager::savePluginStateBase64(*inst);
        }
    };
    auto captureTrackSlots = [&](TrackModel& t) {
        for (auto& slot : t.pluginSlots) captureSlot(slot);
        for (auto& grp : t.deviceGroups) {
            for (auto& child : grp.childDevices) captureSlot(child);
        }
        if (t.drumRack.enabled) {
            for (auto& rfx : t.drumRack.rackFxSlots) captureSlot(rfx);
            for (auto& dr : t.drumRack.slots) {
                for (auto& fx : dr.fxSlots) captureSlot(fx);
            }
        }
    };
    for (auto& t : project_.tracks) captureTrackSlots(t);
    for (auto& r : project_.returns) captureTrackSlots(r);
    captureTrackSlots(project_.master);
}

void MainWorkspaceComponent::syncAllViews() {
    instantiateProjectPlugins();
    transportBar_.syncFromProject();
    arrangementView_.rebuildFromProject();
    bottomDock_.getMixer().rebuildStrips();
    bottomDock_.getFxChain().rebuildChain();
    bottomDock_.getDrumSequencer().repaint();
    bottomDock_.getPianoRoll().repaint();
    bottomDock_.getAudioClipEditor().repaint();
    commandManager_.validatePanelsForTrack(project_.findTrackById(arrangementView_.getSelectedTrackId()));
    resized();
    audioEngine_.syncAtomicParameters(project_);
    audioEngine_.rebuildGraph(project_);
}

void MainWorkspaceComponent::paint(juce::Graphics& g) {
    g.fillAll(Palette::canvasBg);
}

void MainWorkspaceComponent::resized() {
    auto area = getLocalBounds();
    transportBar_.setBounds(area.removeFromTop(44));

    if (browserVisible_) {
        rightBrowser_.setVisible(true);
        browserSplitter_.setVisible(true);
        rightBrowser_.setBounds(area.removeFromRight(browserWidth_));
        browserSplitter_.setBounds(area.removeFromRight(4));
    } else {
        rightBrowser_.setVisible(false);
        browserSplitter_.setVisible(false);
    }

    const int dockH = bottomDock_.getPreferredHeight(getHeight());
    if (dockH > 0) {
        bottomDock_.setVisible(true);
        bottomDock_.setBounds(area.removeFromBottom(dockH));
        dockSplitter_.setVisible(!commandManager_.getPanelState().fullScreenMixerMode);
        if (dockSplitter_.isVisible()) {
            dockSplitter_.setBounds(area.removeFromBottom(4));
        }
    } else {
        bottomDock_.setVisible(false);
        dockSplitter_.setVisible(false);
    }

    arrangementView_.setVisible(!commandManager_.getPanelState().fullScreenMixerMode);
    if (arrangementView_.isVisible()) {
        arrangementView_.setBounds(area);
    }
}

bool MainWorkspaceComponent::keyStateChanged(bool /*isKeyDown*/) {
    if (computerMidi_.isEnabled()) {
        computerMidi_.pollReleasedKeys([this](const juce::MidiMessage& msg) {
            audioEngine_.injectLiveMidiMessage(msg);
        });
    }
    return false;
}

void MainWorkspaceComponent::mouseUp(const juce::MouseEvent& e) {
    // Buttons / combo boxes keep keyboard focus after a click and swallow Space/Return/arrows, which
    // breaks global shortcuts (play, new track, ...). Hand focus back to the workspace afterwards.
    if (e.eventComponent == nullptr || !isParentOf(e.eventComponent)) return;
    juce::Component::SafePointer<MainWorkspaceComponent> safeThis(this);
    juce::MessageManager::callAsync([safeThis]() {
        if (safeThis == nullptr) return;
        auto* focused = juce::Component::getCurrentlyFocusedComponent();
        if (focused == nullptr || !safeThis->isParentOf(focused)) return;
        if (dynamic_cast<juce::Button*>(focused) == nullptr && dynamic_cast<juce::ComboBox*>(focused) == nullptr) return;
        if (safeThis->arrangementView_.isParentOf(focused)) safeThis->arrangementView_.grabKeyboardFocus();
        else if (safeThis->bottomDock_.getPianoRoll().isParentOf(focused)) safeThis->bottomDock_.getPianoRoll().grabKeyboardFocus();
        else safeThis->grabKeyboardFocus();
    });
}

bool MainWorkspaceComponent::keyPressed(const juce::KeyPress& key) {
    if (dynamic_cast<juce::TextEditor*>(juce::Component::getCurrentlyFocusedComponent()) != nullptr) {
        return false;
    }

    if (commandManager_.matchesAction(key, "ToggleComputerMidi")) {
        const bool next = !computerMidi_.isEnabled();
        computerMidi_.setEnabled(next, [this](const juce::MidiMessage& msg) {
            audioEngine_.injectLiveMidiMessage(msg);
        });
        transportBar_.setComputerMidiState(computerMidi_.isEnabled(), computerMidi_.getOctaveLabel());
        return true;
    }

    if (commandManager_.matchesAction(key, "ToggleMidiLearn")) {
        const bool next = !audioEngine_.getMidiLearn().isLearnModeActive();
        audioEngine_.getMidiLearn().setLearnModeActive(next);
        if (!next) audioEngine_.getMidiLearn().cancelArm();
        repaint();
        return true;
    }

    if (computerMidi_.isEnabled() &&
        computerMidi_.handleKeyPressed(key, [this](const juce::MidiMessage& msg) {
            audioEngine_.injectLiveMidiMessage(msg);
        })) {
        transportBar_.setComputerMidiState(true, computerMidi_.getOctaveLabel());
        return true;
    }

    if (commandManager_.matchesAction(key, "NewAudioTrack")) { arrangementView_.addTrackOfType(TrackType::Audio, false); return true; }
    if (commandManager_.matchesAction(key, "NewMidiTrack")) { arrangementView_.addTrackOfType(TrackType::Midi, false); return true; }
    if (commandManager_.matchesAction(key, "NewDrumRackTrack")) { arrangementView_.addTrackOfType(TrackType::Midi, true); return true; }
    if (commandManager_.matchesAction(key, "GroupSelectedTracks")) { arrangementView_.toggleGroupOrUngroupSelection(); return true; }

    if (commandManager_.matchesAction(key, "ToggleDrumSequencer")) {
        commandManager_.toggleDrumSequencer();
        return true;
    }
    if (commandManager_.matchesAction(key, "ToggleBrowser")) {
        browserVisible_ = !browserVisible_;
        transportBar_.setBrowserVisibleState(browserVisible_);
        resized();
        return true;
    }
    if (commandManager_.matchesAction(key, "SaveProject")) { saveProjectDialog(); return true; }
    if (commandManager_.matchesAction(key, "OpenProject")) { openProjectDialog(); return true; }
    if (commandManager_.matchesAction(key, "NewProject")) { newProject(); return true; }
    if (commandManager_.matchesAction(key, "ExportAudio")) { exportWavDialog(); return true; }
    if (commandManager_.matchesAction(key, "ToggleMuteClips")) { arrangementView_.toggleMuteSelectedClips(); return true; }
    if (commandManager_.matchesAction(key, "ReverseClips")) { arrangementView_.reverseSelectedAudioClips(); return true; }
    if (commandManager_.matchesAction(key, "CropClips")) { arrangementView_.cropSelectedClips(); return true; }
    if (commandManager_.matchesAction(key, "ToggleAutomationLane")) { arrangementView_.toggleAutomationLane(); return true; }
    if (commandManager_.matchesAction(key, "ToggleAutomationMode")) { arrangementView_.toggleAutomationMode(); return true; }
    if (commandManager_.matchesAction(key, "ToggleFadeHandles")) { arrangementView_.toggleFadeHandles(); return true; }
    if (commandManager_.matchesAction(key, "ZoomToSelection")) { arrangementView_.zoomToSelection(); return true; }
    if (commandManager_.matchesAction(key, "ZoomBack")) { arrangementView_.zoomBack(); return true; }

    if (key.getKeyCode() == juce::KeyPress::spaceKey) {
        commandManager_.handleSpaceKey(audioEngine_.getTransport(), juce::Time::currentTimeMillis());
        return true;
    }
    if (key.getKeyCode() == juce::KeyPress::tabKey) {
        if (key.getModifiers().isShiftDown()) {
            const TrackType tt = commandManager_.getSelectedTrackTypeFn ? commandManager_.getSelectedTrackTypeFn() : TrackType::Audio;
            commandManager_.toggleClipEditorForTrackType(tt);
            return true;
        }
        if (key.getModifiers().isCtrlDown()) {
            commandManager_.toggleFxChain();
            return true;
        }
        commandManager_.toggleMixer();
        return true;
    }
    if (key.getKeyCode() == juce::KeyPress::F3Key) {
        commandManager_.toggleFullScreenMixer();
        return true;
    }
    if (key.getKeyCode() == juce::KeyPress::deleteKey || key.getKeyCode() == juce::KeyPress::backspaceKey) {
        if (key.getModifiers().isCtrlDown() && key.getModifiers().isShiftDown()) {
            arrangementView_.deleteTimeSelection();
            return true;
        }
        arrangementView_.deleteSelectedElementsFromKey();
        return true;
    }
    if (key.getKeyCode() == juce::KeyPress::leftKey) {
        arrangementView_.nudgeSelectedClips(-arrangementView_.getSnapBeats(), 0);
        return true;
    }
    if (key.getKeyCode() == juce::KeyPress::rightKey) {
        arrangementView_.nudgeSelectedClips(arrangementView_.getSnapBeats(), 0);
        return true;
    }
    if (key.getKeyCode() == juce::KeyPress::upKey) {
        arrangementView_.nudgeSelectedClips(0.0, -1);
        return true;
    }
    if (key.getKeyCode() == juce::KeyPress::downKey) {
        arrangementView_.nudgeSelectedClips(0.0, 1);
        return true;
    }
    if (key.getModifiers().isCtrlDown()) {
        const auto ch = keyChar(key);
        if (ch == 't' || ch == 'T') {
            if (key.getModifiers().isAltDown()) arrangementView_.addTrackOfType(TrackType::Midi, true);
            else if (key.getModifiers().isShiftDown()) arrangementView_.addTrackOfType(TrackType::Midi, false);
            else arrangementView_.addTrackOfType(TrackType::Audio, false);
            return true;
        }
        if (ch == 'g' || ch == 'G') { arrangementView_.toggleGroupOrUngroupSelection(); return true; }
        if (ch == 'b' || ch == 'B') {
            browserVisible_ = !browserVisible_;
            transportBar_.setBrowserVisibleState(browserVisible_);
            resized();
            return true;
        }
        if (ch == 's' || ch == 'S') { saveProjectDialog(); return true; }
        if (ch == 'o' || ch == 'O') { openProjectDialog(); return true; }
        if (ch == 'n' || ch == 'N') { newProject(); return true; }
        if (ch == 'l' || ch == 'L') { arrangementView_.toggleLoopForSelection(); return true; }
        if (ch == 'm' || ch == 'M') {
            audioEngine_.setMetronomeEnabled(!audioEngine_.isMetronomeEnabled());
            transportBar_.syncFromProject();
            return true;
        }
        if (ch == 'c' || ch == 'C') { arrangementView_.copySelectedClips(); return true; }
        if (ch == 'x' || ch == 'X') { arrangementView_.cutSelectedClips(); return true; }
        if (ch == 'v' || ch == 'V') { arrangementView_.pasteClipsAtBeat(audioEngine_.getTransport().getPlayheadBeats()); return true; }
        if (ch == 'a' || ch == 'A') { arrangementView_.selectAllClips(); return true; }
        if (ch == 'j' || ch == 'J') {
            if (key.getModifiers().isShiftDown()) arrangementView_.cropSelectedClips();
            else arrangementView_.consolidateSelectedClips();
            return true;
        }
        if (ch == 'i' || ch == 'I') { arrangementView_.insertSilenceAtSelection(); return true; }
        if (ch == 'd' || ch == 'D') {
            if (key.getModifiers().isShiftDown()) arrangementView_.duplicateTimeSelection();
            else if (!arrangementView_.getSelectedClipIds().empty()) arrangementView_.duplicateSelectedClips();
            else arrangementView_.duplicateSelectedTrack();
            return true;
        }
        if (ch == 'f' || ch == 'F') {
            if (key.getModifiers().isShiftDown()) {
                const bool next = !arrangementView_.isFollowPlayhead();
                arrangementView_.setFollowPlayhead(next);
                transportBar_.setFollowPlayheadState(next);
                return true;
            }
        }
        if (key.getKeyCode() == '1') { arrangementView_.narrowGrid(); return true; }
        if (key.getKeyCode() == '2') { arrangementView_.widenGrid(); return true; }
        if (key.getKeyCode() == '3') { arrangementView_.toggleTripletGrid(); return true; }
        if (key.getKeyCode() == '4') { arrangementView_.toggleSnapEnabled(); return true; }
        if (ch == 'e' || ch == 'E') {
            if (key.getModifiers().isShiftDown()) exportWavDialog();
            else arrangementView_.splitSelectedClipsAtBeat(audioEngine_.getTransport().getPlayheadBeats());
            return true;
        }
    }
    if (!key.getModifiers().isCtrlDown() && !key.getModifiers().isAltDown()) {
        const auto ch = keyChar(key);
        if (ch == '0') { arrangementView_.toggleMuteSelectedClips(); return true; }
        if (ch == 'r' || ch == 'R') { arrangementView_.reverseSelectedAudioClips(); return true; }
        if (ch == 'f' || ch == 'F') { arrangementView_.toggleFadeHandles(); return true; }
        if (ch == 'a' || ch == 'A') {
            if (key.getModifiers().isShiftDown()) arrangementView_.toggleAutomationLane();
            else arrangementView_.toggleAutomationMode();
            return true;
        }
        if (ch == 'z' || ch == 'Z') { arrangementView_.zoomToSelection(); return true; }
        if (ch == 'x' || ch == 'X') { arrangementView_.zoomBack(); return true; }
    }
    return false;
}

void MainWorkspaceComponent::dumpViewScreenshots(const juce::File& outputDir) {
    outputDir.createDirectory();
    setSize(1440, 860);

    // Showcase non-stretch loop-restart notches on a looped clip in Arrangement
    for (auto& t : project_.tracks) {
        if (t.name == "MIDI Keys" && !t.midiClips.empty()) {
            auto& mc = t.midiClips.front();
            if (mc.loopLengthBeats <= 0.05) mc.loopLengthBeats = 4.0;
            mc.lengthBeats = 12.0;
            break;
        }
    }
    arrangementView_.rebuildFromProject();

    auto saveSnap = [&](const juce::String& filename) {
        resized();
        auto img = createComponentSnapshot(getLocalBounds());
        auto outFile = outputDir.getChildFile(filename);
        if (outFile.existsAsFile()) outFile.deleteFile();
        if (auto stream = outFile.createOutputStream()) {
            juce::PNGImageFormat png;
            png.writeImageToStream(img, *stream);
        }
    };

    auto saveComp = [&](juce::Component& c, const juce::String& filename) {
        if (c.getWidth() <= 0 || c.getHeight() <= 0) return;
        auto img = c.createComponentSnapshot(c.getLocalBounds());
        auto outFile = outputDir.getChildFile(filename);
        if (outFile.existsAsFile()) outFile.deleteFile();
        if (auto stream = outFile.createOutputStream()) {
            juce::PNGImageFormat png;
            png.writeImageToStream(img, *stream);
        }
    };

    // 1. Arrangement + FL Piano Roll (370px default) + FX Chain + Racks Browser
    rightBrowser_.setActiveTab(2);
    saveSnap("view1_arrangement_pianoroll_fx.png");
    saveComp(transportBar_, "crop_transport.png");
    saveComp(bottomDock_.getPianoRoll(), "crop_pianoroll.png");
    saveComp(rightBrowser_, "crop_browser_racks.png");

    // 2. Arrangement (with folded DRUMS group overview) + Mixer (240px default) + FX Chain + Files Browser
    rightBrowser_.setActiveTab(0);
    for (auto& t : project_.tracks) {
        if (t.type == TrackType::Group) { t.folded = true; break; }
    }
    arrangementView_.rebuildFromProject();
    commandManager_.toggleClipEditorForTrackType(TrackType::Midi); // hide Piano Roll
    commandManager_.toggleMixer();                                  // show Mixer
    saveSnap("view2_arrangement_mixer_fx.png");
    saveComp(bottomDock_.getMixer(), "crop_mixer.png");
    saveComp(rightBrowser_, "crop_browser_files.png");
    for (auto& t : project_.tracks) {
        if (t.type == TrackType::Group) { t.folded = false; break; }
    }
    arrangementView_.rebuildFromProject();

    // 3. Full-Screen Mixer + FX Chain (F3)
    commandManager_.toggleFullScreenMixer();
    saveSnap("view3_fullscreen_mixer_fx.png");

    // 4. Arrangement (with Fade Handles) + Audio Clip Editor (235px) + Stock EQ-6/Compressor FX Chain + FX Browser
    commandManager_.toggleFullScreenMixer(); // exit full-screen
    commandManager_.toggleMixer();           // hide Mixer
    rightBrowser_.setActiveTab(1);
    arrangementView_.toggleFadeHandles();
    for (auto& t : project_.tracks) {
        if (t.name == "Sample Loop" && !t.audioClips.empty()) {
            if (!t.pluginSlots.empty()) t.pluginSlots.front().collapsed = true;
            bottomDock_.getFxChain().setSelectedTrack(t.id);
            bottomDock_.getAudioClipEditor().setTargetClips({ t.audioClips.front().id });
            break;
        }
    }
    commandManager_.toggleClipEditorForTrackType(TrackType::Audio);
    saveSnap("view4_arrangement_audioclip_fx.png");
    saveComp(bottomDock_.getAudioClipEditor(), "crop_audioeditor.png");
    saveComp(bottomDock_.getFxChain(), "crop_fxchain_eq_comp.png");
    saveComp(rightBrowser_, "crop_browser_fx.png");

    // 5. Drum Sequencer (280px, expanded per-row piano roll) + Collapsible Inline FX Chain + Utility
    for (auto& t : project_.tracks) {
        if (t.drumRack.enabled) {
            if (!t.drumRack.rackFxSlots.empty()) t.drumRack.rackFxSlots.front().collapsed = true;
            bottomDock_.getDrumSequencer().setTargetTrack(t.id);
            bottomDock_.getDrumSequencer().setRowExpanded(2, true);
            bottomDock_.getFxChain().setSelectedDrumRackBus(t.id);
            break;
        }
    }
    commandManager_.openDrumSequencer();
    saveSnap("view5_drum_sequencer_rich_fx.png");
    saveComp(bottomDock_.getDrumSequencer(), "crop_drumseq.png");

    {
        SettingsModal sm(audioEngine_, commandManager_);
        sm.setSize(700, 560);
        sm.selectTab(0); saveComp(sm, "dlg_settings_audio.png");
        sm.selectTab(1); saveComp(sm, "dlg_settings_plugins.png");
        sm.selectTab(2); saveComp(sm, "dlg_settings_shortcuts.png");
    }
    {
        ExportDialog ed(project_, audioEngine_, arrangementView_.getSelectedTrackId());
        ed.setSize(420, 290); saveComp(ed, "dlg_export.png");
    }
    {
        KeySignature k;
        KeyChangeModal km(k, [](bool) {});
        km.setSize(460, 150); saveComp(km, "dlg_keychange.png");
    }
    rightBrowser_.setActiveTab(2);
    commandManager_.toggleMixer();
    saveSnap("view6_mixer_racks_tab.png");

    // 6. Native FX Pop-Out UI Snapshots
    auto dumpNativeUi = [&](const std::string& deviceId, const juce::String& fileName) {
        if (auto dev = NativeDeviceRegistry::createDevice(deviceId)) {
            dev->prepareToPlay(48000.0, 512);
            if (auto ui = createNativeDevicePopOutComponent(dev)) {
                ui->setLookAndFeel(&lookAndFeel_);
                ui->resized();
                saveComp(*ui, fileName);
                ui->setLookAndFeel(nullptr);
            }
        }
    };
    dumpNativeUi("angeldaw.dynamic_eq", "native_dynamic_eq.png");
    dumpNativeUi("angeldaw.roar_distortion", "native_roar_distortion.png");
    dumpNativeUi("angeldaw.true_peak_limiter", "native_true_peak_limiter.png");
    dumpNativeUi("angeldaw.multi_reverb", "native_multi_reverb.png");
    dumpNativeUi("angeldaw.drum_buss", "native_drum_buss.png");
    dumpNativeUi("angeldaw.ott_multiband", "native_ott_multiband.png");
    dumpNativeUi("angeldaw.multi_delay", "native_multi_delay.png");
    dumpNativeUi("angeldaw.auto_filter", "native_auto_filter.png");
    dumpNativeUi("angeldaw.multi_comp", "native_multi_comp.png");
    dumpNativeUi("angeldaw.phaser_chorus", "native_modulation_suite.png");

    // Wave 3A / 3B / 3C Native Instruments
    dumpNativeUi("angeldaw.quick_sampler", "native_quick_sampler.png");
    dumpNativeUi("angeldaw.multi_sampler", "native_multi_sampler.png");
    dumpNativeUi("angeldaw.angel_synth", "native_angel_synth.png");
    dumpNativeUi("angeldaw.angel_bass", "native_angel_bass.png");
    dumpNativeUi("angeldaw.angel_drums", "native_angel_drums.png");

    // Wave 4 & v1.0.0 Candidate 1 Screenshots
    // 7. AngelTune Pop-Out (populated with live pitch trace) & Docked Strip
    if (auto dev = NativeDeviceRegistry::createDevice("angeldaw.angel_tune")) {
        dev->prepareToPlay(48000.0, 256);
        juce::AudioBuffer<float> tuneBuf(2, 256);
        juce::MidiBuffer tuneMidi;
        double phase = 0.0;
        for (int b = 0; b < 24; ++b) {
            for (int i = 0; i < 256; ++i) {
                const float s = 0.5f * std::sin(static_cast<float>(phase));
                phase += 6.28318530717958647692 * 452.0 / 48000.0;
                tuneBuf.setSample(0, i, s);
                tuneBuf.setSample(1, i, s);
            }
            dev->processBlock(tuneBuf, tuneMidi);
        }
        if (auto ui = createNativeDevicePopOutComponent(dev)) {
            ui->setLookAndFeel(&lookAndFeel_);
            ui->resized();
            saveComp(*ui, "shot_angeltune_popout.png");
            ui->setLookAndFeel(nullptr);
        }
    }
    for (auto& t : project_.tracks) {
        if (t.type == TrackType::Audio) {
            if (auto dev = NativeDeviceRegistry::createDevice("angeldaw.angel_tune")) {
                dev->prepareToPlay(48000.0, 512);
                PluginSlotModel slot;
                slot.slotId = "slot_angeltune_demo";
                slot.pluginName = "AngelTune";
                slot.pluginId = "angeldaw.angel_tune";
                slot.formatName = "Stock";
                t.pluginSlots.insert(t.pluginSlots.begin(), slot);
                bottomDock_.getFxChain().setSelectedTrack(t.id);
                saveComp(bottomDock_.getFxChain(), "shot_angeltune_strip.png");
                t.pluginSlots.erase(t.pluginSlots.begin());
                break;
            }
        }
    }

    // 8. Clip Editor Tuning Tab (Melodyne-style Note Blobs)
    for (auto& t : project_.tracks) {
        if (t.name == "Sample Loop" && !t.audioClips.empty()) {
            auto& ac = t.audioClips.front();
            ac.tuning.enabled = true;
            if (ac.tuning.blobs.empty()) {
                auto makeBlob = [](int id, int64_t s, int64_t e, float pitch, float vib) {
                    VocalNoteBlob b;
                    b.id = id;
                    b.startSample = s;
                    b.endSample = e;
                    b.detectedMidiPitch = pitch;
                    b.editedMidiPitch = pitch;
                    b.pitchDriftAmount = 0.35f;
                    b.vibratoDepth = vib;
                    b.isVoiced = true;
                    b.pitchCurveCents = { -12.0f, -4.0f, 3.0f, 8.0f, 2.0f, -5.0f, 0.0f };
                    return b;
                };
                ac.tuning.blobs.push_back(makeBlob(1, 0, 22050, 60.0f, 0.6f));
                ac.tuning.blobs.push_back(makeBlob(2, 23000, 44100, 62.0f, 0.8f));
                ac.tuning.blobs.push_back(makeBlob(3, 45000, 72000, 64.0f, 1.0f));
                ac.tuning.blobs.push_back(makeBlob(4, 73000, 96000, 67.0f, 0.7f));
            }
            bottomDock_.getAudioClipEditor().setTargetClips({ ac.id });
            bottomDock_.getAudioClipEditor().setActiveTab(true);
            bottomDock_.getAudioClipEditor().syncTuningCanvasFromClip();
            saveComp(bottomDock_.getAudioClipEditor(), "shot_clip_tuning_tab.png");
            bottomDock_.getAudioClipEditor().setActiveTab(false);
            break;
        }
    }

    // 9. Curved Automation Handles in ArrangementView
    if (!arrangementView_.isAutomationMode()) {
        arrangementView_.toggleAutomationMode();
    }
    for (auto& t : project_.tracks) {
        if (t.type == TrackType::Audio || t.type == TrackType::Midi) {
            t.volumeAutomation.clear();
            AutomationPoint p1{ 0.0, 0.25f, 0.65f, CurveShape::Standard };
            AutomationPoint p2{ 4.0, 0.85f, -0.55f, CurveShape::SCurve };
            AutomationPoint p3{ 8.0, 0.45f, 0.0f, CurveShape::Standard };
            t.volumeAutomation = { p1, p2, p3 };
            break;
        }
    }
    arrangementView_.rebuildFromProject();
    saveComp(arrangementView_, "shot_curved_automation.png");
    if (arrangementView_.isAutomationMode()) {
        arrangementView_.toggleAutomationMode();
    }

    // 10. Hardware MIDI Learn Mode
    audioEngine_.getMidiLearn().setLearnModeActive(true);
    saveSnap("shot_midi_learn.png");
    audioEngine_.getMidiLearn().setLearnModeActive(false);

    // 11. Updated FX Browser (19 Native Devices, 0 bundled VST3s)
    rightBrowser_.setActiveTab(1);
    saveComp(rightBrowser_, "shot_browser_fx_v1.png");

    // 12. Upgraded Export Dialog (Range, Tail, Dither)
    {
        ExportDialog ed(project_, audioEngine_, arrangementView_.getSelectedTrackId());
        ed.setSize(460, 420);
        saveComp(ed, "shot_export_dialog_v1.png");
    }

    // 13. Multi Reverb Convolution Mode
    if (auto dev = NativeDeviceRegistry::createDevice("angeldaw.multi_reverb")) {
        dev->prepareToPlay(48000.0, 512);
        if (auto* p = dev->getApvts().getParameter("mode")) {
            p->setValueNotifyingHost(1.0f); // Convolution mode
        }
        if (auto ui = createNativeDevicePopOutComponent(dev)) {
            ui->setLookAndFeel(&lookAndFeel_);
            ui->resized();
            saveComp(*ui, "shot_reverb_convolution.png");
            ui->setLookAndFeel(nullptr);
        }
    }

    // 14. v1.0.0 Candidate 3: Noise Gate Pop-Out (scrolling level/envelope visualizer + Threshold/Return + OPEN badge)
    if (auto dev = NativeDeviceRegistry::createDevice("angeldaw.noise_gate")) {
        dev->prepareToPlay(48000.0, 512);
        juce::AudioBuffer<float> ngBuf(2, 512);
        juce::MidiBuffer ngMidi;
        double phase = 0.0;
        for (int b = 0; b < 48; ++b) {
            const float amp = (b < 14 || (b >= 30 && b < 38)) ? 0.002f : 0.35f;
            for (int i = 0; i < 512; ++i) {
                const float s = amp * std::sin(static_cast<float>(phase));
                phase += 6.28318530717958647692 * 220.0 / 48000.0;
                ngBuf.setSample(0, i, s);
                ngBuf.setSample(1, i, s);
            }
            dev->processBlock(ngBuf, ngMidi);
        }
        if (auto ui = createNativeDevicePopOutComponent(dev)) {
            ui->setLookAndFeel(&lookAndFeel_);
            ui->resized();
            saveComp(*ui, "shot_noise_gate.png");
            ui->setLookAndFeel(nullptr);
        }
    }

    // 15. v1.0.0 Candidate 3: Multi-Comp (ELECTRO + ARC + CEILING + GATE + RVox Upfront Vocal preset)
    if (auto dev = NativeDeviceRegistry::createDevice("angeldaw.multi_comp")) {
        dev->prepareToPlay(48000.0, 512);
        for (int i = 0; i < dev->getNumPrograms(); ++i) {
            if (dev->getProgramName(i) == "RVox Upfront Vocal") {
                dev->loadPreset(i);
                break;
            }
        }
        juce::AudioBuffer<float> mcBuf(2, 512);
        juce::MidiBuffer mcMidi;
        double phase = 0.0;
        for (int b = 0; b < 24; ++b) {
            for (int i = 0; i < 512; ++i) {
                const float s = 0.35f * std::sin(static_cast<float>(phase));
                phase += 6.28318530717958647692 * 240.0 / 48000.0;
                mcBuf.setSample(0, i, s);
                mcBuf.setSample(1, i, s);
            }
            dev->processBlock(mcBuf, mcMidi);
        }
        if (auto ui = createNativeDevicePopOutComponent(dev)) {
            ui->setLookAndFeel(&lookAndFeel_);
            ui->resized();
            saveComp(*ui, "shot_multicomp_arc.png");
            ui->setLookAndFeel(nullptr);
        }
    }

    // 16. v1.0.0 Candidate 3: PadChordsPanel + Per-Track MIDI Scale Mapping in PianoRoll
    if (commandManager_.getPanelState().mixerVisible) {
        commandManager_.toggleMixer();
    }
    if (commandManager_.getPanelState().drumSequencerVisible) {
        commandManager_.toggleDrumSequencer();
    }
    commandManager_.toggleClipEditorForTrackType(TrackType::Midi);
    for (auto& t : project_.tracks) {
        if (t.name == "MIDI Keys" && !t.midiClips.empty()) {
            const auto savedPerf = t.midiPerformance;
            t.midiPerformance.scaleMapEnabled = true;
            t.midiPerformance.followProjectScale = true;
            t.midiPerformance.whiteKeysMapToScale = true;
            t.midiPerformance.chordModeEnabled = true;
            t.midiPerformance.chordShape = ChordShape::Seventh;
            t.midiPerformance.chordVoicing = ChordVoicing::Drop2;
            t.midiPerformance.padChordsEnabled = true;
            t.midiPerformance.padBankMode = PadBankMode::Progression;
            t.midiPerformance.progressionPresetIndex = 0;
            bottomDock_.getPianoRoll().setTargetClip(t.midiClips.front().id);
            resized();
            saveComp(bottomDock_.getPianoRoll(), "shot_pad_chords.png");
            t.midiPerformance = savedPerf;
            bottomDock_.getPianoRoll().setTargetClip(t.midiClips.front().id);
            break;
        }
    }

    // 17. v1.0.0 Candidate 3: ArrangementView with Nested Group Tracks & Bar-1 Playhead
    {
        std::string drumsId, kickId, snareId;
        for (const auto& t : project_.tracks) {
            if (t.type == TrackType::Group && t.name == "DRUMS") drumsId = t.id;
            else if (t.name == "808 Kick") kickId = t.id;
            else if (t.name == "Trap Snare") snareId = t.id;
        }
        if (!drumsId.empty() && !kickId.empty() && !snareId.empty()) {
            const auto punchBusId = project_.groupTracks({ kickId, snareId }, "PUNCH BUS");
            if (!punchBusId.empty()) {
                project_.moveTrack(punchBusId, drumsId, true, false);
            }
        }
        audioEngine_.getTransport().setPlayheadBeats(0.0);
        arrangementView_.rebuildFromProject();
        resized();
        saveComp(arrangementView_, "shot_arrangement_groups.png");
    }
}

MainWindow::MainWindow(const juce::String& name)
    : DocumentWindow(name, Palette::canvasBg, DocumentWindow::allButtons) {
    setUsingNativeTitleBar(true);
    setContentOwned(new MainWorkspaceComponent(), true);
    setResizable(true, true);
    centreWithSize(1440, 860);
    setVisible(true);
    applyDarkTitleBar(this);
}

void MainWindow::closeButtonPressed() {
    juce::JUCEApplication::getInstance()->systemRequestedQuit();
}

} // namespace angeldaw
