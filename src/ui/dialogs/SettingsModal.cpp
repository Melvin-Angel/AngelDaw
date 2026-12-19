#include "SettingsModal.h"

#include "../theme/AngelDawLookAndFeel.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

class SettingsModal::InputMonitorBarComponent : public juce::Component {
public:
    explicit InputMonitorBarComponent(AudioEngine& engine) : engine_(engine) {}

    void tickAndRepaint() {
        const float raw1 = engine_.getInputChannelPeak(0);
        const float raw2 = engine_.getInputChannelPeak(1);
        peak1_ = std::max(raw1, peak1_ * 0.80f);
        peak2_ = std::max(raw2, peak2_ * 0.80f);
        activeInCh_ = engine_.getActiveCallbackInputChannels();
        diagText_ = engine_.getAudioInputDiagnostics();
        repaint();
    }

    void paint(juce::Graphics& g) override {
        auto area = getLocalBounds().toFloat();
        g.setColour(Palette::recessedBg);
        g.fillRoundedRectangle(area, 4.0f);
        g.setColour(Palette::border);
        g.drawRoundedRectangle(area, 4.0f, 1.0f);

        auto inner = getLocalBounds().reduced(8, 5);
        auto topRow = inner.removeFromTop(18);
        g.setFont(juce::FontOptions(11.5f, juce::Font::bold));
        g.setColour(activeInCh_ > 0 ? Palette::accentTeal : Palette::accentAmber);
        g.drawText(diagText_, topRow, juce::Justification::centredLeft, true);

        inner.removeFromTop(4);
        auto drawChMeter = [&](juce::Rectangle<int> row, const juce::String& label, float peakLin) {
            auto lblBox = row.removeFromLeft(34);
            auto dbBox = row.removeFromRight(52);
            g.setFont(juce::FontOptions(11.0f, juce::Font::bold));
            g.setColour(Palette::textMuted);
            g.drawText(label, lblBox, juce::Justification::centredLeft);

            const float db = (peakLin > 1.0e-5f) ? (20.0f * std::log10(peakLin)) : -60.0f;
            const float norm = std::clamp((db + 60.0f) / 60.0f, 0.0f, 1.0f);

            const auto bar = row.reduced(4, 3).toFloat();
            g.setColour(Palette::panelBg);
            g.fillRoundedRectangle(bar, 2.5f);
            if (norm > 0.005f) {
                g.setColour(db > -1.5f ? Palette::accentRed : (db > -12.0f ? Palette::accentAmber : Palette::accentTeal));
                g.fillRoundedRectangle(bar.withWidth(bar.getWidth() * norm), 2.5f);
            }
            g.setColour(Palette::border);
            g.drawRoundedRectangle(bar, 2.5f, 1.0f);

            g.setFont(juce::FontOptions(10.5f));
            g.setColour(Palette::textMuted);
            g.drawText(db <= -59.5f ? "-inf dB" : juce::String(db, 1) + " dB", dbBox, juce::Justification::centredRight);
        };

        const int halfW = (inner.getWidth() - 12) / 2;
        auto leftMeter = inner.removeFromLeft(halfW);
        inner.removeFromLeft(12);
        drawChMeter(leftMeter, "In 1", peak1_);
        drawChMeter(inner, "In 2", peak2_);
    }

private:
    AudioEngine& engine_;
    float peak1_ = 0.0f;
    float peak2_ = 0.0f;
    int activeInCh_ = 0;
    std::string diagText_;
};

class SettingsModal::PluginPathsListModel : public juce::ListBoxModel {
public:
    explicit PluginPathsListModel(std::vector<std::string>& paths) : paths_(paths) {}
    int getNumRows() override { return static_cast<int>(paths_.size()); }
    void paintListBoxItem(int row, juce::Graphics& g, int width, int height, bool rowSelected) override {
        if (row < 0 || row >= static_cast<int>(paths_.size())) return;
        if (rowSelected) g.fillAll(Palette::accentTeal.withAlpha(0.22f));
        g.setColour(Palette::textPrimary);
        g.setFont(juce::FontOptions(12.0f));
        g.drawText(paths_[static_cast<size_t>(row)], 8, 0, width - 16, height, juce::Justification::centredLeft, true);
    }
private:
    std::vector<std::string>& paths_;
};

SettingsModal::SettingsModal(AudioEngine& audioEngine, AngelDawCommandManager& commandManager)
    : audioEngine_(audioEngine), commandManager_(commandManager) {
    // 1. Audio Device tab (multi-channel interface + live per-channel input monitor)
    audioSelector_ = std::make_unique<juce::AudioDeviceSelectorComponent>(
        audioEngine_.getDeviceManager(), 0, 16, 0, 16, true, false, false, false);
    audioTab_.addAndMakeVisible(*audioSelector_);
    inputMonitorBar_ = std::make_unique<InputMonitorBarComponent>(audioEngine_);
    audioTab_.addAndMakeVisible(*inputMonitorBar_);

    reportedLatencyLabel_.setFont(juce::FontOptions(11.0f));
    reportedLatencyLabel_.setColour(juce::Label::textColourId, Palette::textMuted);
    audioTab_.addAndMakeVisible(reportedLatencyLabel_);

    manualOffsetLabel_.setText("Manual Latency Offset:", juce::dontSendNotification);
    manualOffsetLabel_.setFont(juce::FontOptions(11.0f));
    audioTab_.addAndMakeVisible(manualOffsetLabel_);

    manualOffsetSlider_.setSliderStyle(juce::Slider::LinearHorizontal);
    manualOffsetSlider_.setTextBoxStyle(juce::Slider::TextBoxRight, false, 64, 20);
    manualOffsetSlider_.setRange(-250.0, 250.0, 0.1);
    manualOffsetSlider_.setTextValueSuffix(" ms");
    manualOffsetSlider_.setValue(audioEngine_.getManualLatencyOffsetMs(), juce::dontSendNotification);
    manualOffsetSlider_.onValueChange = [this]() {
        audioEngine_.setManualLatencyOffsetMs(manualOffsetSlider_.getValue());
    };
    audioTab_.addAndMakeVisible(manualOffsetSlider_);

    loopbackBtn_.onClick = [this]() {
        audioEngine_.startLoopbackCalibration();
    };
    audioTab_.addAndMakeVisible(loopbackBtn_);

    applyLoopbackBtn_.onClick = [this]() {
        if (audioEngine_.hasLoopbackResult()) {
            const double measuredMs = audioEngine_.getLoopbackMeasuredMs();
            const double reportedMs = (static_cast<double>(audioEngine_.getReportedInputLatencySamples()) * 1000.0)
                                    / std::max(8000.0, audioEngine_.getSampleRate());
            const double delta = std::clamp(measuredMs - reportedMs, -250.0, 250.0);
            manualOffsetSlider_.setValue(delta, juce::sendNotification);
        }
    };
    audioTab_.addAndMakeVisible(applyLoopbackBtn_);

    loopbackStatusLabel_.setFont(juce::FontOptions(10.5f));
    loopbackStatusLabel_.setColour(juce::Label::textColourId, Palette::accentTeal);
    audioTab_.addAndMakeVisible(loopbackStatusLabel_);

    countInLabel_.setFont(juce::FontOptions(11.0f));
    audioTab_.addAndMakeVisible(countInLabel_);
    countInCombo_.addItem("Off", 1);
    countInCombo_.addItem("1 Bar", 2);
    countInCombo_.addItem("2 Bars", 3);
    countInCombo_.addItem("4 Bars", 4);
    const int curCountIn = audioEngine_.getTransport().getCountInBars();
    countInCombo_.setSelectedId(curCountIn == 1 ? 2 : (curCountIn == 2 ? 3 : (curCountIn == 4 ? 4 : 1)), juce::dontSendNotification);
    countInCombo_.onChange = [this]() {
        const int id = countInCombo_.getSelectedId();
        const int bars = (id == 2) ? 1 : (id == 3 ? 2 : (id == 4 ? 4 : 0));
        audioEngine_.getTransport().setCountInBars(bars);
    };
    audioTab_.addAndMakeVisible(countInCombo_);

    const auto metroSettings = audioEngine_.getTransport().getMetronomeSettings();
    metroVolLabel_.setFont(juce::FontOptions(11.0f));
    audioTab_.addAndMakeVisible(metroVolLabel_);
    metroVolSlider_.setSliderStyle(juce::Slider::LinearHorizontal);
    metroVolSlider_.setTextBoxStyle(juce::Slider::TextBoxRight, false, 40, 18);
    metroVolSlider_.setRange(0.0, 1.0, 0.02);
    metroVolSlider_.setValue(metroSettings.volume, juce::dontSendNotification);
    auto applyMetro = [this]() {
        MetronomeSettings next;
        next.volume = static_cast<float>(metroVolSlider_.getValue());
        next.tone = static_cast<MetronomeTone>(std::clamp(metroToneCombo_.getSelectedId() - 1, 0, 2));
        next.accentDownbeat = metroAccentToggle_.getToggleState();
        audioEngine_.getTransport().setMetronomeSettings(next);
    };
    metroVolSlider_.onValueChange = applyMetro;
    audioTab_.addAndMakeVisible(metroVolSlider_);

    metroToneCombo_.addItem("Digital", 1);
    metroToneCombo_.addItem("Woodblock", 2);
    metroToneCombo_.addItem("Soft Click", 3);
    metroToneCombo_.setSelectedId(static_cast<int>(metroSettings.tone) + 1, juce::dontSendNotification);
    metroToneCombo_.onChange = applyMetro;
    audioTab_.addAndMakeVisible(metroToneCombo_);

    metroAccentToggle_.setToggleState(metroSettings.accentDownbeat, juce::dontSendNotification);
    metroAccentToggle_.onClick = applyMetro;
    audioTab_.addAndMakeVisible(metroAccentToggle_);

    tabs_.addTab("Audio", Palette::panelBg, &audioTab_, false);

    // 2. Plugins tab
    pluginPaths_ = audioEngine_.getPluginHost().getSearchPaths();
    pluginPathsModel_ = std::make_unique<PluginPathsListModel>(pluginPaths_);
    pluginPathsList_.setModel(pluginPathsModel_.get());
    pluginPathsList_.setRowHeight(24);
    pluginPathsList_.setColour(juce::ListBox::backgroundColourId, Palette::recessedBg);
    pluginsTab_.addAndMakeVisible(pluginPathsList_);

    juce::Component::SafePointer<SettingsModal> safeThis(this);
    addFolderBtn_.onClick = [safeThis]() {
        if (!safeThis) return;
        safeThis->folderChooser_ = std::make_unique<juce::FileChooser>(
            "Select Plugin Search Folder", juce::File(), "");
        safeThis->folderChooser_->launchAsync(
            juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
            [safeThis](const juce::FileChooser& fc) {
                if (!safeThis) return;
                const auto f = fc.getResult();
                if (f.exists()) {
                    const auto pathStr = f.getFullPathName().toStdString();
                    if (std::find(safeThis->pluginPaths_.begin(), safeThis->pluginPaths_.end(), pathStr) == safeThis->pluginPaths_.end()) {
                        safeThis->pluginPaths_.push_back(pathStr);
                        safeThis->audioEngine_.getPluginHost().setSearchPaths(safeThis->pluginPaths_);
                        safeThis->pluginPathsList_.updateContent();
                    }
                }
            });
    };
    pluginsTab_.addAndMakeVisible(addFolderBtn_);

    removeFolderBtn_.onClick = [safeThis]() {
        if (!safeThis) return;
        const int row = safeThis->pluginPathsList_.getSelectedRow();
        if (row >= 0 && row < static_cast<int>(safeThis->pluginPaths_.size())) {
            safeThis->pluginPaths_.erase(safeThis->pluginPaths_.begin() + row);
            safeThis->audioEngine_.getPluginHost().setSearchPaths(safeThis->pluginPaths_);
            safeThis->pluginPathsList_.updateContent();
        }
    };
    pluginsTab_.addAndMakeVisible(removeFolderBtn_);

    sandboxWorkerToggle_.setToggleState(audioEngine_.getPluginHost().isSandboxingEnabled(), juce::dontSendNotification);
    sandboxWorkerToggle_.setTooltip("Host third-party plugins in an isolated out-of-process worker when supported");
    sandboxWorkerToggle_.onClick = [safeThis]() {
        if (safeThis) {
            safeThis->audioEngine_.getPluginHost().setSandboxingEnabled(safeThis->sandboxWorkerToggle_.getToggleState());
        }
    };
    pluginsTab_.addAndMakeVisible(sandboxWorkerToggle_);

    scanStatusLabel_.setText(
        "Cached: " + juce::String(audioEngine_.getPluginHost().getDiscoveredPlugins().size()) + " plugins.",
        juce::dontSendNotification);

    scanPluginsBtn_.onClick = [safeThis]() {
        if (!safeThis) return;
        safeThis->audioEngine_.getPluginHost().setSearchPaths(safeThis->pluginPaths_);
        safeThis->scanPluginsBtn_.setEnabled(false);
        safeThis->scanStatusLabel_.setText("Scanning out-of-process...", juce::dontSendNotification);

        safeThis->audioEngine_.getPluginHost().startAsyncScan(
            [safeThis](int done, int total, const std::string& name) {
                if (!safeThis) return;
                safeThis->scanStatusLabel_.setText(
                    "Scanning (" + juce::String(done) + "/" + juce::String(total) + "): " + juce::String(name),
                    juce::dontSendNotification);
            },
            [safeThis]() {
                if (!safeThis) return;
                safeThis->scanPluginsBtn_.setEnabled(true);
                safeThis->scanStatusLabel_.setText(
                    "Found " + juce::String(safeThis->audioEngine_.getPluginHost().getDiscoveredPlugins().size()) + " plugins.",
                    juce::dontSendNotification);
                if (safeThis->onPluginsScanned) safeThis->onPluginsScanned();
            });
    };
    pluginsTab_.addAndMakeVisible(scanPluginsBtn_);
    pluginsTab_.addAndMakeVisible(scanStatusLabel_);
    tabs_.addTab("Plugins (VST3/CLAP)", Palette::panelBg, &pluginsTab_, false);

    // 3. Keyboard Shortcuts tab (grouped by category, live search, conflict badge)
    shortcutSearchBox_.setTextToShowWhenEmpty("Search shortcuts...", Palette::textMuted);
    shortcutSearchBox_.onTextChange = [this]() { rebuildShortcutsList(); };
    shortcutsTab_.addAndMakeVisible(shortcutSearchBox_);

    conflictBadgeLabel_.setFont(juce::FontOptions(11.0f, juce::Font::bold));
    conflictBadgeLabel_.setJustificationType(juce::Justification::centredRight);
    shortcutsTab_.addAndMakeVisible(conflictBadgeLabel_);

    shortcutsViewport_.setViewedComponent(&shortcutsListComp_, false);
    shortcutsViewport_.setScrollBarsShown(true, false);
    shortcutsTab_.addAndMakeVisible(shortcutsViewport_);

    auto categorizeAction = [](const std::string& action) -> std::string {
        if (action.find("Play") != std::string::npos || action.find("Loop") != std::string::npos
            || action.find("Metronome") != std::string::npos || action.find("Follow") != std::string::npos
            || action.find("ComputerMidi") != std::string::npos) return "Transport";
        if (action.find("Toggle") != std::string::npos && (action.find("Mixer") != std::string::npos
            || action.find("FxChain") != std::string::npos || action.find("ClipEditor") != std::string::npos
            || action.find("Drum") != std::string::npos || action.find("Browser") != std::string::npos)) return "Panels";
        if (action.find("PianoRoll") != std::string::npos || action.find("Quantize") != std::string::npos) return "Piano Roll";
        if (action.find("Project") != std::string::npos || action.find("Track") != std::string::npos
            || action.find("Export") != std::string::npos) return "Project & Tracks";
        if (action.find("Grid") != std::string::npos || action.find("Snap") != std::string::npos
            || action.find("Zoom") != std::string::npos || action.find("Group") != std::string::npos
            || action.find("Automation") != std::string::npos || action.find("Fade") != std::string::npos) return "Arrangement";
        return "Edit";
    };

    for (const auto& [action, binding] : commandManager_.getKeymap()) {
        ShortcutRow row;
        row.action = action;
        row.category = categorizeAction(action);
        row.nameLabel = std::make_unique<juce::Label>("", action);
        row.editor = std::make_unique<juce::TextEditor>();
        row.editor->setText(binding, juce::dontSendNotification);
        row.editor->onTextChange = [this]() { updateShortcutConflicts(); };
        shortcutsListComp_.addAndMakeVisible(*row.nameLabel);
        shortcutsListComp_.addAndMakeVisible(*row.editor);
        shortcutRows_.push_back(std::move(row));
    }
    std::sort(shortcutRows_.begin(), shortcutRows_.end(), [](const ShortcutRow& a, const ShortcutRow& b) {
        if (a.category != b.category) return a.category < b.category;
        return a.action < b.action;
    });
    rebuildShortcutsList();
    updateShortcutConflicts();

    saveKeymapBtn_.onClick = [safeThis]() {
        if (!safeThis) return;
        for (const auto& row : safeThis->shortcutRows_) {
            safeThis->commandManager_.setShortcutForCommand(row.action, row.editor->getText().toStdString());
        }
        const auto appDir = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                                .getChildFile("AngelDaw");
        safeThis->commandManager_.saveKeymap(std::filesystem::path(appDir.getFullPathName().toStdString()) / "keymap.json");
        safeThis->commandManager_.reloadKeymapToJuce();
        safeThis->updateShortcutConflicts();
    };
    shortcutsTab_.addAndMakeVisible(saveKeymapBtn_);

    resetKeymapBtn_.onClick = [safeThis]() {
        if (!safeThis) return;
        safeThis->commandManager_.resetToDefaultKeymap();
        safeThis->commandManager_.reloadKeymapToJuce();
        for (auto& row : safeThis->shortcutRows_) {
            const auto key = safeThis->commandManager_.getShortcutForCommand(row.action);
            row.editor->setText(key, juce::dontSendNotification);
        }
        safeThis->updateShortcutConflicts();
    };
    shortcutsTab_.addAndMakeVisible(resetKeymapBtn_);
    tabs_.addTab("Shortcuts", Palette::panelBg, &shortcutsTab_, false);

    addAndMakeVisible(tabs_);
    setSize(720, 600);
    if (inputMonitorBar_) inputMonitorBar_->tickAndRepaint();
    startTimerHz(20);
}

SettingsModal::~SettingsModal() {
    stopTimer();
    tabs_.clearTabs();
}

void SettingsModal::paint(juce::Graphics& g) {
    g.fillAll(Palette::canvasBg);
}

void SettingsModal::timerCallback() {
    if (inputMonitorBar_) inputMonitorBar_->tickAndRepaint();
    const int repSmp = audioEngine_.getReportedInputLatencySamples();
    const double repMs = (static_cast<double>(repSmp) * 1000.0) / std::max(8000.0, audioEngine_.getSampleRate());
    reportedLatencyLabel_.setText("Driver In Latency: " + juce::String(repMs, 1) + " ms (" + juce::String(repSmp) + " smp)",
                                  juce::dontSendNotification);
    loopbackStatusLabel_.setText(audioEngine_.getLoopbackStatusText(), juce::dontSendNotification);
    applyLoopbackBtn_.setEnabled(audioEngine_.hasLoopbackResult());
}

void SettingsModal::rebuildShortcutsList() {
    shortcutCategoryHeaders_.clear();
    const auto query = shortcutSearchBox_.getText().trim().toLowerCase().toStdString();
    const int listW = std::max(460, shortcutsViewport_.getWidth() - 18);
    int y = 4;
    std::string lastCat;

    for (auto& row : shortcutRows_) {
        const auto actionLow = juce::String(row.action).toLowerCase().toStdString();
        const auto catLow = juce::String(row.category).toLowerCase().toStdString();
        const auto bindLow = row.editor->getText().toLowerCase().toStdString();
        const bool match = query.empty()
            || actionLow.find(query) != std::string::npos
            || catLow.find(query) != std::string::npos
            || bindLow.find(query) != std::string::npos;

        row.nameLabel->setVisible(match);
        row.editor->setVisible(match);
        if (!match) continue;

        if (row.category != lastCat) {
            lastCat = row.category;
            auto hdr = std::make_unique<juce::Label>("", lastCat);
            hdr->setFont(juce::FontOptions(11.5f, juce::Font::bold));
            hdr->setColour(juce::Label::textColourId, Palette::accentTeal);
            hdr->setBounds(4, y, listW - 8, 22);
            shortcutsListComp_.addAndMakeVisible(*hdr);
            shortcutCategoryHeaders_.push_back(std::move(hdr));
            y += 24;
        }

        row.nameLabel->setBounds(14, y, 250, 24);
        row.editor->setBounds(274, y, 180, 24);
        y += 28;
    }
    shortcutsListComp_.setSize(listW, y + 8);
}

void SettingsModal::updateShortcutConflicts() {
    std::unordered_map<std::string, int> counts;
    for (const auto& row : shortcutRows_) {
        const auto norm = row.editor->getText().trim().toLowerCase().toStdString();
        if (!norm.empty()) counts[norm]++;
    }
    int conflictCount = 0;
    for (auto& row : shortcutRows_) {
        const auto norm = row.editor->getText().trim().toLowerCase().toStdString();
        const bool dup = (!norm.empty() && counts[norm] > 1);
        if (dup) ++conflictCount;
        row.editor->setColour(juce::TextEditor::outlineColourId, dup ? Palette::accentRed : Palette::border);
        row.editor->setColour(juce::TextEditor::textColourId, dup ? Palette::accentRed : Palette::textPrimary);
        row.editor->repaint();
    }
    if (conflictCount > 0) {
        conflictBadgeLabel_.setColour(juce::Label::textColourId, Palette::accentRed);
        conflictBadgeLabel_.setText("Warning: " + juce::String(conflictCount) + " conflicting binding(s)", juce::dontSendNotification);
    } else {
        conflictBadgeLabel_.setColour(juce::Label::textColourId, Palette::accentTeal);
        conflictBadgeLabel_.setText("No conflicts", juce::dontSendNotification);
    }
}

void SettingsModal::resized() {
    tabs_.setBounds(getLocalBounds().reduced(8));

    auto aArea = audioTab_.getLocalBounds().reduced(8);
    auto meterRow = aArea.removeFromBottom(52);
    aArea.removeFromBottom(6);
    auto metroRow = aArea.removeFromBottom(24);
    aArea.removeFromBottom(4);
    auto loopbackRow = aArea.removeFromBottom(24);
    aArea.removeFromBottom(4);
    auto latRow = aArea.removeFromBottom(24);
    aArea.removeFromBottom(6);
    if (inputMonitorBar_) inputMonitorBar_->setBounds(meterRow);

    countInLabel_.setBounds(metroRow.removeFromLeft(64));
    countInCombo_.setBounds(metroRow.removeFromLeft(88));
    metroRow.removeFromLeft(12);
    metroVolLabel_.setBounds(metroRow.removeFromLeft(66));
    metroVolSlider_.setBounds(metroRow.removeFromLeft(140));
    metroRow.removeFromLeft(8);
    metroToneCombo_.setBounds(metroRow.removeFromLeft(110));
    metroRow.removeFromLeft(8);
    metroAccentToggle_.setBounds(metroRow);

    reportedLatencyLabel_.setBounds(latRow.removeFromLeft(210));
    manualOffsetLabel_.setBounds(latRow.removeFromLeft(138));
    manualOffsetSlider_.setBounds(latRow);

    loopbackBtn_.setBounds(loopbackRow.removeFromLeft(134));
    loopbackRow.removeFromLeft(6);
    applyLoopbackBtn_.setBounds(loopbackRow.removeFromLeft(56));
    loopbackRow.removeFromLeft(8);
    loopbackStatusLabel_.setBounds(loopbackRow);

    if (audioSelector_) audioSelector_->setBounds(aArea);

    auto pArea = pluginsTab_.getLocalBounds().reduced(12);
    auto pBottom = pArea.removeFromBottom(32);
    scanPluginsBtn_.setBounds(pBottom.removeFromLeft(200));
    pBottom.removeFromLeft(12);
    scanStatusLabel_.setBounds(pBottom);
    pArea.removeFromBottom(8);

    auto pTools = pArea.removeFromBottom(26);
    addFolderBtn_.setBounds(pTools.removeFromLeft(110));
    pTools.removeFromLeft(6);
    removeFolderBtn_.setBounds(pTools.removeFromLeft(90));
    pTools.removeFromLeft(16);
    sandboxWorkerToggle_.setBounds(pTools);
    pArea.removeFromBottom(8);
    pluginPathsList_.setBounds(pArea);

    auto sArea = shortcutsTab_.getLocalBounds().reduced(12);
    auto sTop = sArea.removeFromTop(26);
    conflictBadgeLabel_.setBounds(sTop.removeFromRight(220));
    sTop.removeFromRight(8);
    shortcutSearchBox_.setBounds(sTop);
    sArea.removeFromTop(8);

    auto sBottom = sArea.removeFromBottom(32);
    saveKeymapBtn_.setBounds(sBottom.removeFromLeft(160));
    sBottom.removeFromLeft(8);
    resetKeymapBtn_.setBounds(sBottom.removeFromLeft(130));
    sArea.removeFromBottom(8);
    shortcutsViewport_.setBounds(sArea);
    rebuildShortcutsList();
}

void SettingsModal::show(juce::Component* parent,
                         AudioEngine& audioEngine,
                         AngelDawCommandManager& commandManager,
                         std::function<void()> onPluginsScanned) {
    auto* modal = new SettingsModal(audioEngine, commandManager);
    modal->onPluginsScanned = std::move(onPluginsScanned);
    juce::DialogWindow::LaunchOptions opts;
    opts.content.setOwned(modal);
    opts.dialogTitle = "AngelDaw Settings";
    opts.dialogBackgroundColour = Palette::canvasBg;
    opts.escapeKeyTriggersCloseButton = true;
    opts.useNativeTitleBar = true;
    opts.resizable = true;
    opts.componentToCentreAround = parent;
    if (auto* dlg = opts.launchAsync()) {
        dlg->setAlwaysOnTop(true);
        dlg->toFront(true);
        dlg->grabKeyboardFocus();
    }
}

} // namespace angeldaw
