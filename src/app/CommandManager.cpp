#include "CommandManager.h"

#include "../model/ProjectSerializer.h"

namespace angeldaw {

AngelDawCommandManager::AngelDawCommandManager() {
    resetToDefaultKeymap();
    juceCmdMgr_.registerAllCommandsForTarget(this);
}

void AngelDawCommandManager::resetToDefaultKeymap() {
    keymap_ = {
        {"PlayPauseOrReturn", "space"},
        {"ToggleClipEditorOrPianoRoll", "shift+tab"},
        {"ToggleMixer", "tab"},
        {"ToggleFxChain", "ctrl+tab"},
        {"ToggleFullScreenMixer", "F3"},
        {"GroupSelectedTracks", "ctrl+G"},
        {"DuplicateSelection", "ctrl+D"},
        {"SplitClipAtPlayhead", "ctrl+E"},
        {"UndoAction", "ctrl+Z"},
        {"RedoAction", "ctrl+shift+Z"},
        {"ToggleLoop", "ctrl+L"},
        {"ToggleMetronome", "ctrl+M"},
        {"CopySelection", "ctrl+C"},
        {"CutSelection", "ctrl+X"},
        {"PasteSelection", "ctrl+V"},
        {"SelectAll", "ctrl+A"},
        {"ConsolidateClips", "ctrl+J"},
        {"InsertSilence", "ctrl+I"},
        {"DuplicateTime", "ctrl+shift+D"},
        {"DeleteTime", "ctrl+shift+delete"},
        {"ToggleFollowPlayhead", "ctrl+shift+F"},
        {"ToggleFadeHandles", "F"},
        {"ToggleAutomationMode", "A"},
        {"NarrowGrid", "ctrl+1"},
        {"WidenGrid", "ctrl+2"},
        {"ToggleTripletGrid", "ctrl+3"},
        {"ToggleSnap", "ctrl+4"},
        {"ZoomToSelection", "Z"},
        {"ZoomBack", "X"},
        {"ToggleDrumSequencer", "shift+D"},
        {"ToggleComputerMidi", "shift+K"},
        {"ToggleMidiLearn", "ctrl+shift+M"},
        {"ToggleBrowser", "ctrl+B"},
        {"SaveProject", "ctrl+S"},
        {"OpenProject", "ctrl+O"},
        {"NewProject", "ctrl+N"},
        {"NewAudioTrack", "ctrl+T"},
        {"NewMidiTrack", "ctrl+shift+T"},
        {"NewDrumRackTrack", "ctrl+alt+T"},
        {"ExportAudio", "ctrl+shift+E"},
        {"ToggleMuteClips", "0"},
        {"ReverseClips", "R"},
        {"CropClips", "ctrl+shift+J"},
        {"ToggleAutomationLane", "shift+A"},
        {"PianoRollDraw", "P"},
        {"PianoRollBrush", "B"},
        {"PianoRollSlice", "C"},
        {"PianoRollDelete", "D"},
        {"PianoRollSelect", "E"},
        {"PianoRollMute", "T"},
        {"PianoRollScrub", "Y"},
        {"QuantizeNotes", "ctrl+Q"}
    };
}

bool AngelDawCommandManager::setShortcutForCommand(const std::string& actionName, const std::string& keyDescription) {
    if (keymap_.find(actionName) == keymap_.end()) return false;
    keymap_[actionName] = keyDescription;
    return true;
}

std::string AngelDawCommandManager::getShortcutForCommand(const std::string& actionName) const {
    auto it = keymap_.find(actionName);
    return (it != keymap_.end()) ? it->second : "";
}

bool AngelDawCommandManager::matchesAction(const juce::KeyPress& key, const std::string& actionName) const {
    const auto desc = getShortcutForCommand(actionName);
    if (desc.empty()) return false;
    const auto target = juce::KeyPress::createFromDescription(desc);
    if (!target.isValid()) return false;
    if (key.getModifiers().getRawFlags() != target.getModifiers().getRawFlags()) {
        // Allow Shift bit to match naturally for uppercase text chars when target has no modifiers
        if (key.getModifiers().isCtrlDown() != target.getModifiers().isCtrlDown() ||
            key.getModifiers().isAltDown() != target.getModifiers().isAltDown() ||
            key.getModifiers().isShiftDown() != target.getModifiers().isShiftDown()) {
            return false;
        }
    }
    auto normalise = [](int code) {
        return (code >= 'a' && code <= 'z') ? code - 'a' + 'A' : code;
    };
    const int k1 = normalise(key.getKeyCode());
    const int k2 = normalise(target.getKeyCode());
    if (k1 == k2) return true;
    const auto c1 = static_cast<char>(std::tolower(static_cast<unsigned char>(key.getTextCharacter())));
    const auto c2 = static_cast<char>(std::tolower(static_cast<unsigned char>(target.getTextCharacter())));
    return (c1 != 0 && c1 == c2);
}

void AngelDawCommandManager::reloadKeymapToJuce() {
    juceCmdMgr_.getKeyMappings()->resetToDefaultMappings();
    juceCmdMgr_.registerAllCommandsForTarget(this);
}

bool AngelDawCommandManager::saveKeymap(const std::filesystem::path& file) const {
    return ProjectSerializer::saveKeymap(keymap_, file);
}

bool AngelDawCommandManager::loadKeymap(const std::filesystem::path& file) {
    std::unordered_map<std::string, std::string> loaded;
    if (!ProjectSerializer::loadKeymap(file, loaded)) return false;
    for (const auto& [k, v] : loaded) {
        keymap_[k] = v;
    }
    return true;
}

void AngelDawCommandManager::toggleClipEditorForTrackType(TrackType selectedTrackType) {
    if (selectedTrackType == TrackType::Midi) {
        const bool next = !panelState_.pianoRollVisible;
        panelState_.pianoRollVisible = next;
        panelState_.audioClipEditorVisible = false;
        panelState_.drumSequencerVisible = false;
    } else {
        const bool next = !panelState_.audioClipEditorVisible;
        panelState_.audioClipEditorVisible = next;
        panelState_.pianoRollVisible = false;
        panelState_.drumSequencerVisible = false;
    }
    panelState_.fullScreenMixerMode = false;
    if (onPanelStateChanged) onPanelStateChanged(panelState_);
}

void AngelDawCommandManager::openClipEditorForTrackType(TrackType selectedTrackType) {
    panelState_.pianoRollVisible = (selectedTrackType == TrackType::Midi);
    panelState_.audioClipEditorVisible = (selectedTrackType != TrackType::Midi);
    panelState_.drumSequencerVisible = false;
    panelState_.fullScreenMixerMode = false;
    if (onPanelStateChanged) onPanelStateChanged(panelState_);
}

void AngelDawCommandManager::syncOpenClipEditorForTrackType(TrackType selectedTrackType) {
    if (!panelState_.pianoRollVisible && !panelState_.audioClipEditorVisible) {
        return;
    }
    const bool wantPiano = (selectedTrackType == TrackType::Midi);
    if (panelState_.pianoRollVisible == wantPiano && panelState_.audioClipEditorVisible == !wantPiano) {
        return;
    }
    panelState_.pianoRollVisible = wantPiano;
    panelState_.audioClipEditorVisible = !wantPiano;
    if (onPanelStateChanged) onPanelStateChanged(panelState_);
}

void AngelDawCommandManager::validatePanelsForTrack(const TrackModel* selectedTrack) {
    bool changed = false;
    if (panelState_.audioClipEditorVisible && (selectedTrack == nullptr || selectedTrack->type != TrackType::Audio)) {
        panelState_.audioClipEditorVisible = false;
        changed = true;
    }
    if (panelState_.pianoRollVisible && (selectedTrack == nullptr || selectedTrack->type != TrackType::Midi)) {
        panelState_.pianoRollVisible = false;
        changed = true;
    }
    if (panelState_.drumSequencerVisible && (selectedTrack == nullptr || !selectedTrack->drumRack.enabled)) {
        panelState_.drumSequencerVisible = false;
        changed = true;
    }
    if (changed && onPanelStateChanged) {
        onPanelStateChanged(panelState_);
    }
}

void AngelDawCommandManager::closeAllClipEditors() {
    if (!panelState_.audioClipEditorVisible && !panelState_.pianoRollVisible && !panelState_.drumSequencerVisible) {
        return;
    }
    panelState_.audioClipEditorVisible = false;
    panelState_.pianoRollVisible = false;
    panelState_.drumSequencerVisible = false;
    if (onPanelStateChanged) onPanelStateChanged(panelState_);
}

void AngelDawCommandManager::toggleDrumSequencer() {
    panelState_.drumSequencerVisible = !panelState_.drumSequencerVisible;
    if (panelState_.drumSequencerVisible) {
        panelState_.pianoRollVisible = false;
        panelState_.audioClipEditorVisible = false;
    }
    panelState_.fullScreenMixerMode = false;
    if (onPanelStateChanged) onPanelStateChanged(panelState_);
}

void AngelDawCommandManager::openDrumSequencer() {
    panelState_.drumSequencerVisible = true;
    panelState_.pianoRollVisible = false;
    panelState_.audioClipEditorVisible = false;
    panelState_.fullScreenMixerMode = false;
    if (onPanelStateChanged) onPanelStateChanged(panelState_);
}

void AngelDawCommandManager::toggleMixer() {
    panelState_.mixerVisible = !panelState_.mixerVisible;
    panelState_.fullScreenMixerMode = false;
    if (onPanelStateChanged) onPanelStateChanged(panelState_);
}

void AngelDawCommandManager::toggleFxChain() {
    panelState_.fxChainVisible = !panelState_.fxChainVisible;
    if (onPanelStateChanged) onPanelStateChanged(panelState_);
}

void AngelDawCommandManager::toggleFullScreenMixer() {
    panelState_.fullScreenMixerMode = !panelState_.fullScreenMixerMode;
    if (panelState_.fullScreenMixerMode) {
        panelState_.mixerVisible = true;
        panelState_.fxChainVisible = true;
    }
    if (onPanelStateChanged) onPanelStateChanged(panelState_);
}

void AngelDawCommandManager::handleSpaceKey(TransportEngine& transport, int64_t nowMs) {
    transport.handleSpaceKeyPress(nowMs);
}

void AngelDawCommandManager::getAllCommands(juce::Array<juce::CommandID>& commands) {
    const juce::CommandID ids[] = {
        CommandIds::PlayPauseOrReturn,
        CommandIds::ToggleClipEditorOrPianoRoll,
        CommandIds::ToggleMixer,
        CommandIds::ToggleFxChain,
        CommandIds::ToggleFullScreenMixer,
        CommandIds::GroupSelectedTracks,
        CommandIds::DuplicateSelection,
        CommandIds::SplitClipAtPlayhead,
        CommandIds::UndoAction,
        CommandIds::RedoAction,
        CommandIds::ToggleLoop,
        CommandIds::ToggleMetronome,
        CommandIds::CopySelection,
        CommandIds::CutSelection,
        CommandIds::PasteSelection,
        CommandIds::SelectAll,
        CommandIds::ToggleDrumSequencer
    };
    commands.addArray(ids, juce::numElementsInArray(ids));
}

void AngelDawCommandManager::getCommandInfo(juce::CommandID commandID, juce::ApplicationCommandInfo& result) {
    auto bindFromMap = [&](const std::string& name, const juce::String& desc, const juce::String& cat) {
        result.setInfo(name, desc, cat, 0);
        const auto kp = juce::KeyPress::createFromDescription(getShortcutForCommand(name));
        if (kp.isValid()) result.addDefaultKeypress(kp.getKeyCode(), kp.getModifiers());
    };

    switch (commandID) {
        case CommandIds::PlayPauseOrReturn:
            bindFromMap("PlayPauseOrReturn", "Play/Pause (Double-press: Return to Start)", "Transport");
            break;
        case CommandIds::ToggleClipEditorOrPianoRoll:
            bindFromMap("ToggleClipEditorOrPianoRoll", "Toggle Audio Clip Editor / Piano Roll", "Panels");
            break;
        case CommandIds::ToggleMixer:
            bindFromMap("ToggleMixer", "Toggle Mixer Panel", "Panels");
            break;
        case CommandIds::ToggleFxChain:
            bindFromMap("ToggleFxChain", "Toggle FX Chain Panel", "Panels");
            break;
        case CommandIds::ToggleFullScreenMixer:
            bindFromMap("ToggleFullScreenMixer", "Toggle Full-Screen Mixer + FX Chain", "Panels");
            break;
        case CommandIds::GroupSelectedTracks:
            bindFromMap("GroupSelectedTracks", "Group Selected Tracks", "Arrangement");
            break;
        case CommandIds::DuplicateSelection:
            bindFromMap("DuplicateSelection", "Duplicate Selected Clips/Notes", "Edit");
            break;
        case CommandIds::SplitClipAtPlayhead:
            bindFromMap("SplitClipAtPlayhead", "Split Clip at Playhead", "Edit");
            break;
        case CommandIds::UndoAction:
            bindFromMap("UndoAction", "Undo", "Edit");
            break;
        case CommandIds::RedoAction:
            bindFromMap("RedoAction", "Redo", "Edit");
            break;
        case CommandIds::ToggleLoop:
            bindFromMap("ToggleLoop", "Toggle Loop / Loop Selection", "Transport");
            break;
        case CommandIds::ToggleMetronome:
            bindFromMap("ToggleMetronome", "Toggle Metronome", "Transport");
            break;
        case CommandIds::CopySelection:
            bindFromMap("CopySelection", "Copy Selection", "Edit");
            break;
        case CommandIds::CutSelection:
            bindFromMap("CutSelection", "Cut Selection", "Edit");
            break;
        case CommandIds::PasteSelection:
            bindFromMap("PasteSelection", "Paste Selection", "Edit");
            break;
        case CommandIds::SelectAll:
            bindFromMap("SelectAll", "Select All", "Edit");
            break;
        case CommandIds::ToggleDrumSequencer:
            bindFromMap("ToggleDrumSequencer", "Toggle Drum Sequencer", "Panels");
            break;
        default:
            break;
    }
}

bool AngelDawCommandManager::perform(const InvocationInfo& info) {
    switch (info.commandID) {
        case CommandIds::PlayPauseOrReturn:
            if (onSpaceTransportTriggered) onSpaceTransportTriggered();
            return true;
        case CommandIds::ToggleClipEditorOrPianoRoll: {
            const TrackType tt = getSelectedTrackTypeFn ? getSelectedTrackTypeFn() : TrackType::Audio;
            toggleClipEditorForTrackType(tt);
            return true;
        }
        case CommandIds::ToggleMixer:
            toggleMixer();
            return true;
        case CommandIds::ToggleFxChain:
            toggleFxChain();
            return true;
        case CommandIds::ToggleFullScreenMixer:
            toggleFullScreenMixer();
            return true;
        case CommandIds::GroupSelectedTracks:
            if (onGroupSelectedTracks) onGroupSelectedTracks();
            return true;
        case CommandIds::DuplicateSelection:
            if (onDuplicateSelection) onDuplicateSelection();
            return true;
        case CommandIds::SplitClipAtPlayhead:
            if (onSplitClipAtPlayhead) onSplitClipAtPlayhead();
            return true;
        case CommandIds::UndoAction:
            if (onUndo) onUndo();
            return true;
        case CommandIds::RedoAction:
            if (onRedo) onRedo();
            return true;
        case CommandIds::ToggleLoop:
            if (onToggleLoop) onToggleLoop();
            return true;
        case CommandIds::ToggleMetronome:
            if (onToggleMetronome) onToggleMetronome();
            return true;
        case CommandIds::CopySelection:
            if (onCopySelection) onCopySelection();
            return true;
        case CommandIds::CutSelection:
            if (onCutSelection) onCutSelection();
            return true;
        case CommandIds::PasteSelection:
            if (onPasteSelection) onPasteSelection();
            return true;
        case CommandIds::SelectAll:
            if (onSelectAll) onSelectAll();
            return true;
        case CommandIds::ToggleDrumSequencer:
            toggleDrumSequencer();
            return true;
        default:
            return false;
    }
}

} // namespace angeldaw
