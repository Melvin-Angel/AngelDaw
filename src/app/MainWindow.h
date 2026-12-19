#pragma once

#include "../audio/AudioEngine.h"
#include "AgentBridge.h"
#include "../audio/ComputerMidiKeyboard.h"
#include "../model/ProjectCommands.h"
#include "../model/ProjectModel.h"
#include "../ui/arrangement/ArrangementView.h"
#include "../ui/bottom/BottomDockContainer.h"
#include "../ui/bottom/SplitterBar.h"
#include "../ui/browser/RightBrowserPanel.h"
#include "../ui/dialogs/AudioCleanupWindow.h"
#include "../ui/theme/AngelDawLookAndFeel.h"
#include "../ui/topbar/TransportBar.h"
#include "CommandManager.h"

#include <filesystem>
#include <memory>
#include <juce_gui_basics/juce_gui_basics.h>

namespace angeldaw {

class MainWorkspaceComponent : public juce::Component,
                               public juce::DragAndDropContainer,
                               private juce::Timer {
public:
    MainWorkspaceComponent();
    ~MainWorkspaceComponent() override;

    void paint(juce::Graphics& g) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress& key) override;
    bool keyStateChanged(bool isKeyDown) override;
    void mouseUp(const juce::MouseEvent& e) override;

    void dumpViewScreenshots(const juce::File& outputDir);

private:
    void timerCallback() override;
    void syncAllViews();
    void instantiateProjectPlugins();
    void captureProjectPluginStates();
    void pushUndoCheckpoint(const std::string& actionName, const ProjectStateSnapshot& before);
    void handleRecordToggled(bool recording);
    void newProject();
    void openProjectDialog();
    void saveProjectDialog();
    void openProjectFolder(const std::filesystem::path& folder);
    void setProjectDirty(bool dirty);
    void checkCrashRecovery();
    void exportWavDialog();
    void openAudioCleanupWindow(CleanupScope scope = CleanupScope::SelectedClips,
                                const std::string& trackId = "");

    AngelDawLookAndFeel lookAndFeel_;
    ProjectModel project_;
    AudioEngine audioEngine_;
    std::unique_ptr<AgentBridge> agentBridge_;
    AngelDawCommandManager commandManager_;

    TransportBar transportBar_;
    ArrangementView arrangementView_;
    BottomDockContainer bottomDock_;
    RightBrowserPanel rightBrowser_;

    SplitterBar dockSplitter_{true};
    SplitterBar browserSplitter_{false};
    bool browserVisible_ = true;
    int browserWidth_ = 275;

    std::filesystem::path currentProjectFolder_;
    ProjectStateSnapshot pendingUndoSnapshot_;
    bool hasPendingUndoSnapshot_ = false;
    double recordStartBeat_ = 0.0;
    std::vector<std::string> recordingTrackIds_;
    uint64_t lastRecordLoopWrapCount_ = 0;
    bool projectDirty_ = false;
    int64_t lastAutosaveMs_ = 0;
    ComputerMidiKeyboard computerMidi_;
    MidiScaleChordProcessor midiRecordProcessor_;
    std::string midiRecordTrackId_;
    std::unordered_map<std::string, std::string> activeMidiRecordClipIds_;
    std::unordered_map<std::string, std::unordered_map<int, std::pair<std::string, double>>> activeMidiRecordNotes_;
    std::unique_ptr<juce::FileChooser> fileChooser_;
    std::unique_ptr<AudioCleanupWindow> audioCleanupWindow_;
    juce::TooltipWindow tooltipWindow_{ this, 180 };
};

class MainWindow : public juce::DocumentWindow {
public:
    explicit MainWindow(const juce::String& name);
    void closeButtonPressed() override;
};

} // namespace angeldaw
