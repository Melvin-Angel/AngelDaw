#pragma once

#include "../../app/CommandManager.h"
#include "../../audio/AudioEngine.h"

#include <functional>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_gui_basics/juce_gui_basics.h>

namespace angeldaw {

class SettingsModal : public juce::Component,
                      private juce::Timer {
public:
    SettingsModal(AudioEngine& audioEngine, AngelDawCommandManager& commandManager);
    ~SettingsModal() override;

    void paint(juce::Graphics& g) override;
    void resized() override;
    void selectTab(int i) { tabs_.setCurrentTabIndex(i); }

    std::function<void()> onPluginsScanned;

    static void show(juce::Component* parent,
                     AudioEngine& audioEngine,
                     AngelDawCommandManager& commandManager,
                     std::function<void()> onPluginsScanned = nullptr);

private:
    void timerCallback() override;
    void rebuildShortcutsList();
    void updateShortcutConflicts();

    AudioEngine& audioEngine_;
    AngelDawCommandManager& commandManager_;

    // Declared before tabs_ so tabs_ is destroyed first
    class InputMonitorBarComponent;
    class PluginPathsListModel;
    juce::Component audioTab_;
    std::unique_ptr<juce::AudioDeviceSelectorComponent> audioSelector_;
    std::unique_ptr<InputMonitorBarComponent> inputMonitorBar_;
    juce::Label reportedLatencyLabel_;
    juce::Label manualOffsetLabel_;
    juce::Slider manualOffsetSlider_;
    juce::TextButton loopbackBtn_{"Calibrate Loopback"};
    juce::TextButton applyLoopbackBtn_{"Apply"};
    juce::Label loopbackStatusLabel_;
    juce::Label countInLabel_{{}, "Count-In:"};
    juce::ComboBox countInCombo_;
    juce::Label metroVolLabel_{{}, "Metro Vol:"};
    juce::Slider metroVolSlider_;
    juce::ComboBox metroToneCombo_;
    juce::ToggleButton metroAccentToggle_{"Accent"};

    juce::Component pluginsTab_;
    std::vector<std::string> pluginPaths_;
    std::unique_ptr<PluginPathsListModel> pluginPathsModel_;
    juce::ListBox pluginPathsList_;
    juce::TextButton addFolderBtn_{"Add Folder..."};
    juce::TextButton removeFolderBtn_{"Remove"};
    juce::ToggleButton sandboxWorkerToggle_{"Sandboxed Out-of-Process Plugin Worker"};
    std::unique_ptr<juce::FileChooser> folderChooser_;
    juce::TextButton scanPluginsBtn_{"Scan VST3 / CLAP Plugins"};
    juce::Label scanStatusLabel_;

    juce::Component shortcutsTab_;
    juce::TextEditor shortcutSearchBox_;
    juce::Label conflictBadgeLabel_;
    juce::Viewport shortcutsViewport_;
    juce::Component shortcutsListComp_;
    struct ShortcutRow {
        std::string action;
        std::string category;
        std::unique_ptr<juce::Label> nameLabel;
        std::unique_ptr<juce::TextEditor> editor;
    };
    std::vector<std::unique_ptr<juce::Label>> shortcutCategoryHeaders_;
    std::vector<ShortcutRow> shortcutRows_;
    juce::TextButton saveKeymapBtn_{"Apply & Save Keymap"};
    juce::TextButton resetKeymapBtn_{"Reset Defaults"};

    juce::TabbedComponent tabs_{juce::TabbedButtonBar::TabsAtTop};
};

} // namespace angeldaw
