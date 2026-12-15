#include "ExportDialog.h"

#include "../theme/AngelDawLookAndFeel.h"

#include <algorithm>

namespace angeldaw {

ExportDialog::ExportDialog(ProjectModel& project, AudioEngine& audioEngine, const std::string& selectedTrackId)
    : project_(project), audioEngine_(audioEngine), selectedTrackId_(selectedTrackId) {

    addAndMakeVisible(scopeLabel_);
    scopeCombo_.addItem("Master Mix", 1);
    scopeCombo_.addItem("All Track Stems", 2);
    scopeCombo_.addItem("Selected Track", 3);
    scopeCombo_.addItem("MIDI File (.mid)", 4);
    scopeCombo_.setSelectedId(1, juce::dontSendNotification);
    scopeCombo_.onChange = [this]() { updateControlsForScope(); };
    addAndMakeVisible(scopeCombo_);

    addAndMakeVisible(rangeLabel_);
    rangeCombo_.addItem("Entire Song", 1);
    rangeCombo_.addItem("Loop Brace", 2);
    rangeCombo_.addItem("Custom Bar Range", 3);
    rangeCombo_.setSelectedId(1, juce::dontSendNotification);
    rangeCombo_.onChange = [this]() { updateControlsForScope(); };
    addAndMakeVisible(rangeCombo_);

    startBarEdit_.setText("1", juce::dontSendNotification);
    startBarEdit_.setInputRestrictions(4, "0123456789");
    endBarEdit_.setText("9", juce::dontSendNotification);
    endBarEdit_.setInputRestrictions(4, "0123456789");
    addAndMakeVisible(startBarEdit_);
    addAndMakeVisible(endBarEdit_);

    addAndMakeVisible(tailLabel_);
    tailCombo_.addItem("None (Exact Cut)", 1);
    tailCombo_.addItem("Fixed 1 s", 2);
    tailCombo_.addItem("Fixed 2 s", 3);
    tailCombo_.addItem("Fixed 4 s", 4);
    tailCombo_.addItem("Fixed 8 s", 5);
    tailCombo_.addItem("Auto-Detect Silence (max 15 s)", 6);
    tailCombo_.setSelectedId(6, juce::dontSendNotification);
    addAndMakeVisible(tailCombo_);

    addAndMakeVisible(formatLabel_);
    formatCombo_.addItem("WAV", 1);
    formatCombo_.addItem("FLAC", 2);
    formatCombo_.addItem("OGG Vorbis", 3);
    formatCombo_.addItem("MP3 (requires lame.exe)", 4);
    formatCombo_.setSelectedId(1, juce::dontSendNotification);
    formatCombo_.onChange = [this]() { updateControlsForScope(); };
    addAndMakeVisible(formatCombo_);

    addAndMakeVisible(srLabel_);
    srCombo_.addItem("44100 Hz", 1);
    srCombo_.addItem("48000 Hz", 2);
    srCombo_.addItem("88200 Hz", 3);
    srCombo_.addItem("96000 Hz", 4);
    srCombo_.setSelectedId(audioEngine_.getSampleRate() >= 47999.0 ? 2 : 1, juce::dontSendNotification);
    addAndMakeVisible(srCombo_);

    addAndMakeVisible(depthLabel_);
    depthCombo_.addItem("16-bit", 1);
    depthCombo_.addItem("24-bit", 2);
    depthCombo_.addItem("32-bit float", 3);
    depthCombo_.setSelectedId(2, juce::dontSendNotification);
    depthCombo_.onChange = [this]() { updateControlsForScope(); };
    addAndMakeVisible(depthCombo_);

    addAndMakeVisible(ditherLabel_);
    ditherCombo_.addItem("Off", 1);
    ditherCombo_.addItem("TPDF (1-LSB)", 2);
    ditherCombo_.addItem("Noise-Shaped", 3);
    ditherCombo_.setSelectedId(2, juce::dontSendNotification);
    addAndMakeVisible(ditherCombo_);

    addAndMakeVisible(normalizeBtn_);

    pathPreviewLabel_.setFont(juce::FontOptions(11.0f));
    pathPreviewLabel_.setColour(juce::Label::backgroundColourId, Palette::recessedBg);
    pathPreviewLabel_.setColour(juce::Label::textColourId, Palette::textMuted);
    pathPreviewLabel_.setJustificationType(juce::Justification::centredLeft);
    addAndMakeVisible(pathPreviewLabel_);

    progressBar_.setColour(juce::ProgressBar::backgroundColourId, Palette::recessedBg);
    progressBar_.setColour(juce::ProgressBar::foregroundColourId, Palette::accentTeal);
    addAndMakeVisible(progressBar_);

    exportBtn_.setColour(juce::TextButton::buttonColourId, Palette::accentTeal);
    exportBtn_.setColour(juce::TextButton::textColourOffId, Palette::canvasBg);
    exportBtn_.onClick = [this]() { performExport(); };
    addAndMakeVisible(exportBtn_);

    cancelBtn_.onClick = [this]() {
        if (auto* dw = findParentComponentOfClass<juce::DialogWindow>()) {
            dw->exitModalState(0);
        }
    };
    addAndMakeVisible(cancelBtn_);

    statusLabel_.setColour(juce::Label::textColourId, Palette::textMuted);
    addAndMakeVisible(statusLabel_);

    updateControlsForScope();
    setSize(460, 455);
}

void ExportDialog::updateControlsForScope() {
    const bool isMidi = (scopeCombo_.getSelectedId() == 4);
    const bool isCustomRange = (rangeCombo_.getSelectedId() == 3);
    const bool is32Float = (depthCombo_.getSelectedId() == 3);
    rangeLabel_.setEnabled(!isMidi);
    rangeCombo_.setEnabled(!isMidi);
    startBarEdit_.setVisible(isCustomRange);
    endBarEdit_.setVisible(isCustomRange);
    tailLabel_.setEnabled(!isMidi);
    tailCombo_.setEnabled(!isMidi);
    formatLabel_.setEnabled(!isMidi);
    formatCombo_.setEnabled(!isMidi);
    srLabel_.setEnabled(!isMidi);
    srCombo_.setEnabled(!isMidi);
    depthLabel_.setEnabled(!isMidi);
    depthCombo_.setEnabled(!isMidi);
    ditherLabel_.setEnabled(!isMidi && !is32Float);
    ditherCombo_.setEnabled(!isMidi && !is32Float);
    normalizeBtn_.setEnabled(!isMidi);

    juce::String ext = ".wav";
    if (isMidi) {
        ext = ".mid";
    } else {
        switch (formatCombo_.getSelectedId()) {
            case 2: ext = ".flac"; break;
            case 3: ext = ".ogg"; break;
            case 4: ext = ".mp3"; break;
            default: ext = ".wav"; break;
        }
    }
    const juce::String baseName = project_.projectName.empty() ? "Untitled" : juce::String(project_.projectName);
    const bool isStems = (scopeCombo_.getSelectedId() == 2);
    const juce::String preview = isStems
        ? ("Output: <Selected Folder>/" + baseName + "_<Track>" + ext)
        : ("Output: <Choose File>/" + baseName + ext);
    pathPreviewLabel_.setText(preview, juce::dontSendNotification);
}

void ExportDialog::performExport() {
    AudioEngine::ExportOptions opts;
    opts.scope = static_cast<AudioEngine::ExportOptions::Scope>(scopeCombo_.getSelectedId() - 1);
    opts.format = static_cast<AudioEngine::ExportOptions::Format>(formatCombo_.getSelectedId() - 1);
    switch (srCombo_.getSelectedId()) {
        case 2: opts.sampleRate = 48000.0; break;
        case 3: opts.sampleRate = 88200.0; break;
        case 4: opts.sampleRate = 96000.0; break;
        default: opts.sampleRate = 44100.0; break;
    }
    switch (depthCombo_.getSelectedId()) {
        case 1: opts.bitDepth = 16; break;
        case 3: opts.bitDepth = 32; break;
        default: opts.bitDepth = 24; break;
    }
    opts.normalize = normalizeBtn_.getToggleState();
    opts.normalizeTargetDb = -0.3f;
    opts.selectedTrackId = selectedTrackId_;

    switch (tailCombo_.getSelectedId()) {
        case 2: opts.tailMode = AudioEngine::ExportTailMode::FixedSeconds; opts.fixedTailSeconds = 1.0; break;
        case 3: opts.tailMode = AudioEngine::ExportTailMode::FixedSeconds; opts.fixedTailSeconds = 2.0; break;
        case 4: opts.tailMode = AudioEngine::ExportTailMode::FixedSeconds; opts.fixedTailSeconds = 4.0; break;
        case 5: opts.tailMode = AudioEngine::ExportTailMode::FixedSeconds; opts.fixedTailSeconds = 8.0; break;
        case 6: opts.tailMode = AudioEngine::ExportTailMode::AutoDetectSilence; break;
        default: opts.tailMode = AudioEngine::ExportTailMode::None; break;
    }

    if (opts.bitDepth >= 32) {
        opts.ditherMode = AudioEngine::DitherMode::Off;
    } else {
        opts.ditherMode = static_cast<AudioEngine::DitherMode>(std::clamp(ditherCombo_.getSelectedId() - 1, 0, 2));
    }

    const double beatsPerBar = std::max(1.0, static_cast<double>(project_.timeSigNumerator) * (4.0 / std::max(1, project_.timeSigDenominator)));
    if (rangeCombo_.getSelectedId() == 2) {
        opts.startBeat = std::max(0.0, project_.loopStartBeat);
        opts.lengthBeats = std::max(1.0, project_.loopLengthBeats);
    } else if (rangeCombo_.getSelectedId() == 3) {
        const int sb = std::max(1, startBarEdit_.getText().getIntValue());
        const int eb = std::max(sb + 1, endBarEdit_.getText().getIntValue());
        opts.startBeat = static_cast<double>(sb - 1) * beatsPerBar;
        opts.lengthBeats = static_cast<double>(eb - sb) * beatsPerBar;
    } else {
        double maxBeat = 16.0;
        for (const auto& t : project_.tracks) {
            for (const auto& ac : t.audioClips) maxBeat = std::max(maxBeat, ac.startBeat + ac.lengthBeats);
            for (const auto& mc : t.midiClips) maxBeat = std::max(maxBeat, mc.startBeat + mc.lengthBeats);
        }
        opts.startBeat = 0.0;
        opts.lengthBeats = maxBeat;
    }

    juce::String ext = "*.wav";
    if (opts.scope == AudioEngine::ExportOptions::Scope::MidiFile) ext = "*.mid";
    else if (opts.format == AudioEngine::ExportOptions::Format::FLAC) ext = "*.flac";
    else if (opts.format == AudioEngine::ExportOptions::Format::OGG) ext = "*.ogg";
    else if (opts.format == AudioEngine::ExportOptions::Format::MP3) ext = "*.mp3";

    const bool isFolder = (opts.scope == AudioEngine::ExportOptions::Scope::AllTrackStems);
    fileChooser_ = std::make_unique<juce::FileChooser>(
        isFolder ? "Select Folder for Track Stems" : "Export Audio / MIDI",
        juce::File(),
        isFolder ? "" : ext);

    juce::Component::SafePointer<ExportDialog> safeThis(this);
    const int flags = isFolder
        ? (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectDirectories)
        : (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles);

    fileChooser_->launchAsync(flags, [safeThis, opts](const juce::FileChooser& fc) {
        if (!safeThis) return;
        auto res = fc.getResult();
        if (res.getFullPathName().isEmpty()) return;

        safeThis->pathPreviewLabel_.setText("Output: " + res.getFullPathName(), juce::dontSendNotification);
        safeThis->exportProgress_ = -1.0; // indeterminate while rendering
        safeThis->statusLabel_.setColour(juce::Label::textColourId, Palette::textMuted);
        safeThis->statusLabel_.setText("Exporting...", juce::dontSendNotification);

        std::string err;
        const bool ok = safeThis->audioEngine_.exportAudio(
            safeThis->project_,
            std::filesystem::path(res.getFullPathName().toStdString()),
            opts,
            &err);
        if (ok) {
            safeThis->exportProgress_ = 1.0;
            safeThis->statusLabel_.setColour(juce::Label::textColourId, Palette::accentTeal);
            safeThis->statusLabel_.setText("Export complete!", juce::dontSendNotification);
        } else {
            safeThis->exportProgress_ = 0.0;
            safeThis->statusLabel_.setColour(juce::Label::textColourId, Palette::accentRed);
            safeThis->statusLabel_.setText(err.empty() ? "Export failed." : juce::String(err), juce::dontSendNotification);
        }
    });
}

void ExportDialog::paint(juce::Graphics& g) {
    g.fillAll(Palette::canvasBg);
}

void ExportDialog::resized() {
    auto area = getLocalBounds().reduced(16);
    auto row = [&](juce::Label& lbl, juce::Component& ctrl) {
        auto r = area.removeFromTop(28);
        lbl.setBounds(r.removeFromLeft(110));
        ctrl.setBounds(r);
        area.removeFromTop(8);
    };
    row(scopeLabel_, scopeCombo_);
    {
        auto r = area.removeFromTop(28);
        rangeLabel_.setBounds(r.removeFromLeft(110));
        if (rangeCombo_.getSelectedId() == 3) {
            rangeCombo_.setBounds(r.removeFromLeft(175));
            r.removeFromLeft(6);
            startBarEdit_.setBounds(r.removeFromLeft(58));
            r.removeFromLeft(6);
            endBarEdit_.setBounds(r.removeFromLeft(58));
        } else {
            rangeCombo_.setBounds(r);
        }
        area.removeFromTop(6);
    }
    row(tailLabel_, tailCombo_);
    row(formatLabel_, formatCombo_);
    row(srLabel_, srCombo_);
    row(depthLabel_, depthCombo_);
    row(ditherLabel_, ditherCombo_);
    normalizeBtn_.setBounds(area.removeFromTop(26));
    area.removeFromTop(8);
    pathPreviewLabel_.setBounds(area.removeFromTop(24));
    area.removeFromTop(8);
    progressBar_.setBounds(area.removeFromTop(14));
    area.removeFromTop(6);
    statusLabel_.setBounds(area.removeFromTop(22));

    auto btns = area.removeFromBottom(30);
    cancelBtn_.setBounds(btns.removeFromRight(90));
    btns.removeFromRight(8);
    exportBtn_.setBounds(btns.removeFromRight(120));
}

void ExportDialog::show(juce::Component* parent,
                        ProjectModel& project,
                        AudioEngine& audioEngine,
                        const std::string& selectedTrackId) {
    auto* dlg = new ExportDialog(project, audioEngine, selectedTrackId);
    juce::DialogWindow::LaunchOptions opts;
    opts.content.setOwned(dlg);
    opts.dialogTitle = "Export Audio / Stems / MIDI";
    opts.dialogBackgroundColour = Palette::canvasBg;
    opts.escapeKeyTriggersCloseButton = true;
    opts.useNativeTitleBar = false;
    opts.resizable = false;
    opts.componentToCentreAround = parent;
    opts.launchAsync();
}

} // namespace angeldaw
