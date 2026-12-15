#pragma once

#include "../../audio/AudioEngine.h"
#include "../../model/ProjectModel.h"
#include "../../model/ProjectSerializer.h"

#include <filesystem>
#include <functional>
#include <vector>
#include <juce_gui_basics/juce_gui_basics.h>

namespace angeldaw {

enum class TopBarIcon {
    FileMenu = 0,
    Metronome,
    CountIn,
    Overdub,
    Punch,
    Rewind,
    Play,
    Stop,
    Record,
    Loop,
    Follow,
    Drums,
    QwertyMidi,
    Browser,
    Settings
};

class TopBarIconButton : public juce::Button {
public:
    TopBarIconButton(TopBarIcon icon, const juce::String& name, juce::Colour activeColour);

    void setBadgeText(const juce::String& badge);
    void paintButton(juce::Graphics& g, bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override;
    void mouseUp(const juce::MouseEvent& e) override;

    std::function<void(const juce::MouseEvent&)> onRightClick;

private:
    TopBarIcon icon_;
    juce::Colour activeColour_;
    juce::String badge_;
};

class TransportBar : public juce::Component,
                     private juce::Timer {
public:
    TransportBar(ProjectModel& project, AudioEngine& audioEngine);
    ~TransportBar() override;

    void syncFromProject();
    void setBrowserVisibleState(bool visible);
    void setFollowPlayheadState(bool follow);
    void setDrumSequencerState(bool visible);
    void setComputerMidiState(bool enabled, const std::string& octaveLabel);
    void setProjectDirtyState(const std::string& projectName, bool dirty);
    void paint(juce::Graphics& g) override;
    void resized() override;

    std::function<void(const std::string& actionName)> onBeforeEdit;
    std::function<void(const std::string& actionName)> onAfterEdit;
    std::function<void(double newBpm)> onBpmChanged;
    std::function<void(const KeySignature& newKey)> onKeyChangeRequested;
    std::function<void(double snapBeats)> onSnapChanged;
    std::function<void(bool recording)> onRecordToggled;
    std::function<void()> onSettingsClicked;
    std::function<void()> onAudioCleanupClicked;
    std::function<void()> onToggleBrowserClicked;
    std::function<void()> onToggleDrumSequencerClicked;
    std::function<void()> onToggleComputerMidiClicked;
    std::function<void(bool enabled)> onMidiLearnToggled;
    std::function<void(bool follow)> onFollowPlayheadToggled;
    std::function<void()> onNewProject;
    std::function<void()> onOpenProject;
    std::function<void(const std::filesystem::path& folder)> onOpenRecentProject;
    std::function<std::vector<RecentProjectEntry>()> getRecentProjectsFn;
    std::function<void()> onSaveProject;
    std::function<void()> onExportWav;
    std::function<void(TrackType type, bool withDrumRack)> onAddTrackRequested;
    std::function<int()> getXRunCountFn;
    std::function<void()> onResetXRuns;

private:
    void timerCallback() override;
    void showFileMenu();
    void showMetronomePopover();

    class CpuXRunWidget : public juce::Component,
                          public juce::SettableTooltipClient {
    public:
        CpuXRunWidget() { setMouseCursor(juce::MouseCursor::PointingHandCursor); }
        void setStats(double cpuPercent, int xRuns) {
            if (std::abs(cpuPercent_ - cpuPercent) > 0.4 || xRuns_ != xRuns) {
                cpuPercent_ = cpuPercent;
                xRuns_ = xRuns;
                repaint();
            }
        }
        void paint(juce::Graphics& g) override;
        void mouseUp(const juce::MouseEvent& e) override {
            if (e.mods.isLeftButtonDown() && onResetClicked) onResetClicked();
        }
        std::function<void()> onResetClicked;
    private:
        double cpuPercent_ = 0.0;
        int xRuns_ = 0;
    };

    ProjectModel& project_;
    AudioEngine& audioEngine_;

    TopBarIconButton fileBtn_;
    juce::Label brandLabel_;
    juce::Label bpmLabel_;
    juce::Label timeSigLabel_;
    juce::ComboBox keyCombo_;
    TopBarIconButton metroBtn_;
    TopBarIconButton countInBtn_;
    TopBarIconButton overdubBtn_;
    TopBarIconButton punchBtn_;
    juce::ComboBox snapCombo_;

    TopBarIconButton rewBtn_;
    TopBarIconButton playBtn_;
    TopBarIconButton stopBtn_;
    TopBarIconButton recBtn_;
    juce::Label timeReadoutLabel_;
    TopBarIconButton loopBtn_;
    TopBarIconButton followBtn_;
    CpuXRunWidget cpuWidget_;
    int localXRuns_ = 0;
    TopBarIconButton drumsBtn_;
    TopBarIconButton keysBtn_;
    juce::TextButton midiLearnBtn_{"MIDI"};
    juce::TextButton cleanupBtn_{"Clean"};
    TopBarIconButton browserBtn_;
    TopBarIconButton settingsBtn_;

    std::vector<KeySignature> keyOptions_;
};

} // namespace angeldaw
