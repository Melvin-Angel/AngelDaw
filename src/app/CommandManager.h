#pragma once

#include "../audio/TransportEngine.h"
#include "../model/TrackModel.h"

#include <filesystem>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>
#include <juce_gui_basics/juce_gui_basics.h>

namespace angeldaw {

enum class BottomPanelSlot {
    ClipEditor = 0, // Mutually exclusive: AudioClipEditorPanel OR PianoRollPanel
    Mixer,
    FxChain
};

struct BottomPanelState {
    bool audioClipEditorVisible = false;
    bool pianoRollVisible = true;
    bool drumSequencerVisible = false;
    bool mixerVisible = false;
    bool fxChainVisible = true;
    bool fullScreenMixerMode = false;

    bool isAnyDockedVisible() const noexcept {
        return audioClipEditorVisible || pianoRollVisible || drumSequencerVisible || mixerVisible || fxChainVisible || fullScreenMixerMode;
    }
};

// Layout/modifier-independent key letter. On Windows, KeyPress::getTextCharacter() is a control
// character (or 0) while Ctrl is held, so letter shortcuts must be derived from the key code.
inline juce::juce_wchar keyChar(const juce::KeyPress& key) noexcept {
    const int code = key.getKeyCode();
    if (code >= 'A' && code <= 'Z') return static_cast<juce::juce_wchar>(code);
    if (code >= 'a' && code <= 'z') return static_cast<juce::juce_wchar>(code - 'a' + 'A');
    return key.getTextCharacter();
}

namespace CommandIds {
    inline constexpr int PlayPauseOrReturn = 0x1001;
    inline constexpr int ToggleClipEditorOrPianoRoll = 0x1002;
    inline constexpr int ToggleMixer = 0x1003;
    inline constexpr int ToggleFxChain = 0x1004;
    inline constexpr int ToggleFullScreenMixer = 0x1005;
    inline constexpr int GroupSelectedTracks = 0x1006;
    inline constexpr int DuplicateSelection = 0x1007;
    inline constexpr int SplitClipAtPlayhead = 0x1008;
    inline constexpr int UndoAction = 0x1009;
    inline constexpr int RedoAction = 0x100A;
    inline constexpr int ToggleLoop = 0x100B;
    inline constexpr int ToggleMetronome = 0x100C;
    inline constexpr int CopySelection = 0x100D;
    inline constexpr int CutSelection = 0x100E;
    inline constexpr int PasteSelection = 0x100F;
    inline constexpr int SelectAll = 0x1010;
    inline constexpr int ToggleDrumSequencer = 0x1011;
}

class AngelDawCommandManager : public juce::ApplicationCommandTarget {
public:
    AngelDawCommandManager();

    juce::ApplicationCommandManager& getJuceCommandManager() noexcept { return juceCmdMgr_; }

    // Default keymap & persistence
    void resetToDefaultKeymap();
    bool setShortcutForCommand(const std::string& actionName, const std::string& keyDescription);
    std::string getShortcutForCommand(const std::string& actionName) const;
    bool matchesAction(const juce::KeyPress& key, const std::string& actionName) const;
    void reloadKeymapToJuce();
    const std::unordered_map<std::string, std::string>& getKeymap() const { return keymap_; }

    bool saveKeymap(const std::filesystem::path& file) const;
    bool loadKeymap(const std::filesystem::path& file);

    // Panel visibility state machine (Shift+Tab, Tab, Ctrl+Tab, F3)
    const BottomPanelState& getPanelState() const noexcept { return panelState_; }
    void toggleClipEditorForTrackType(TrackType selectedTrackType);
    void openClipEditorForTrackType(TrackType selectedTrackType);
    void syncOpenClipEditorForTrackType(TrackType selectedTrackType);
    void validatePanelsForTrack(const TrackModel* selectedTrack);
    void closeAllClipEditors();
    void toggleDrumSequencer();
    void openDrumSequencer();
    void toggleMixer();
    void toggleFxChain();
    void toggleFullScreenMixer();

    // Transport Space / Double-Space delegation
    void handleSpaceKey(TransportEngine& transport, int64_t nowMs);

    // Callbacks for UI / Project integration
    std::function<TrackType()> getSelectedTrackTypeFn;
    std::function<void(const BottomPanelState&)> onPanelStateChanged;
    std::function<void()> onSpaceTransportTriggered;
    std::function<void()> onGroupSelectedTracks;
    std::function<void()> onDuplicateSelection;
    std::function<void()> onSplitClipAtPlayhead;
    std::function<void()> onUndo;
    std::function<void()> onRedo;
    std::function<void()> onToggleLoop;
    std::function<void()> onToggleMetronome;
    std::function<void()> onCopySelection;
    std::function<void()> onCutSelection;
    std::function<void()> onPasteSelection;
    std::function<void()> onSelectAll;

    // juce::ApplicationCommandTarget
    juce::ApplicationCommandTarget* getNextCommandTarget() override { return nullptr; }
    void getAllCommands(juce::Array<juce::CommandID>& commands) override;
    void getCommandInfo(juce::CommandID commandID, juce::ApplicationCommandInfo& result) override;
    bool perform(const InvocationInfo& info) override;

private:
    juce::ApplicationCommandManager juceCmdMgr_;
    std::unordered_map<std::string, std::string> keymap_;
    BottomPanelState panelState_;
};

} // namespace angeldaw
