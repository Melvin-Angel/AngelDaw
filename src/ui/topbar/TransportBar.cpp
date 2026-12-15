#include "TransportBar.h"

#include "../theme/AngelDawLookAndFeel.h"

#include <cmath>

namespace angeldaw {

TopBarIconButton::TopBarIconButton(TopBarIcon icon, const juce::String& name, juce::Colour activeColour)
    : juce::Button(name), icon_(icon), activeColour_(activeColour) {}

void TopBarIconButton::setBadgeText(const juce::String& badge) {
    if (badge_ != badge) {
        badge_ = badge;
        repaint();
    }
}

void TopBarIconButton::mouseUp(const juce::MouseEvent& e) {
    if (e.mods.isPopupMenu() && onRightClick) {
        onRightClick(e);
        return;
    }
    juce::Button::mouseUp(e);
}

void TopBarIconButton::paintButton(juce::Graphics& g, bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) {
    const auto b = getLocalBounds().toFloat().reduced(1.0f);
    const bool on = getToggleState();

    juce::Colour bg = Palette::cardBg;
    if (on) bg = activeColour_;
    else if (shouldDrawButtonAsDown) bg = Palette::cardBg.brighter(0.18f);
    else if (shouldDrawButtonAsHighlighted) bg = Palette::cardBg.brighter(0.10f);

    g.setColour(bg);
    g.fillRoundedRectangle(b, 4.0f);
    g.setColour(on ? activeColour_.brighter(0.2f) : Palette::border);
    g.drawRoundedRectangle(b, 4.0f, 1.0f);

    const auto fg = on ? Palette::recessedBg : Palette::textPrimary;
    g.setColour(fg);

    const float cx = b.getCentreX();
    const float cy = b.getCentreY();

    switch (icon_) {
        case TopBarIcon::FileMenu: {
            // Folder / file menu icon
            juce::Path p;
            p.startNewSubPath(cx - 7.0f, cy - 4.0f);
            p.lineTo(cx - 2.0f, cy - 4.0f);
            p.lineTo(cx, cy - 2.0f);
            p.lineTo(cx + 7.0f, cy - 2.0f);
            p.lineTo(cx + 7.0f, cy + 5.0f);
            p.lineTo(cx - 7.0f, cy + 5.0f);
            p.closeSubPath();
            g.strokePath(p, juce::PathStrokeType(1.5f));
            break;
        }
        case TopBarIcon::Metronome: {
            // Metronome triangle + pendulum arm
            juce::Path p;
            p.addTriangle(cx - 6.0f, cy + 6.0f, cx, cy - 6.5f, cx + 6.0f, cy + 6.0f);
            g.strokePath(p, juce::PathStrokeType(1.4f));
            g.drawLine(cx, cy + 4.0f, cx + 4.5f, cy - 4.5f, 1.6f);
            break;
        }
        case TopBarIcon::CountIn: {
            // 1-2 count-in clock/pulse bars
            g.drawEllipse(cx - 6.0f, cy - 6.0f, 12.0f, 12.0f, 1.4f);
            g.drawLine(cx, cy, cx, cy - 4.0f, 1.5f);
            g.drawLine(cx, cy, cx + 3.5f, cy + 2.0f, 1.5f);
            break;
        }
        case TopBarIcon::Overdub: {
            // Overlapping circles (MIDI overdub / layer)
            g.drawEllipse(cx - 6.5f, cy - 4.0f, 8.0f, 8.0f, 1.4f);
            g.drawEllipse(cx - 1.5f, cy - 4.0f, 8.0f, 8.0f, 1.4f);
            break;
        }
        case TopBarIcon::Punch: {
            // Bracketed punch-in/out [•]
            g.drawLine(cx - 6.0f, cy - 5.0f, cx - 3.0f, cy - 5.0f, 1.4f);
            g.drawLine(cx - 6.0f, cy - 5.0f, cx - 6.0f, cy + 5.0f, 1.4f);
            g.drawLine(cx - 6.0f, cy + 5.0f, cx - 3.0f, cy + 5.0f, 1.4f);
            g.drawLine(cx + 3.0f, cy - 5.0f, cx + 6.0f, cy - 5.0f, 1.4f);
            g.drawLine(cx + 6.0f, cy - 5.0f, cx + 6.0f, cy + 5.0f, 1.4f);
            g.drawLine(cx + 3.0f, cy + 5.0f, cx + 6.0f, cy + 5.0f, 1.4f);
            g.fillEllipse(cx - 2.5f, cy - 2.5f, 5.0f, 5.0f);
            break;
        }
        case TopBarIcon::Rewind: {
            g.fillRect(cx - 6.5f, cy - 5.5f, 2.0f, 11.0f);
            juce::Path tri;
            tri.addTriangle(cx + 6.0f, cy - 5.5f, cx - 3.0f, cy, cx + 6.0f, cy + 5.5f);
            g.fillPath(tri);
            break;
        }
        case TopBarIcon::Play: {
            juce::Path tri;
            tri.addTriangle(cx - 4.5f, cy - 6.0f, cx + 6.5f, cy, cx - 4.5f, cy + 6.0f);
            g.fillPath(tri);
            break;
        }
        case TopBarIcon::Stop: {
            g.fillRoundedRectangle(cx - 5.0f, cy - 5.0f, 10.0f, 10.0f, 1.2f);
            break;
        }
        case TopBarIcon::Record: {
            g.setColour(on ? fg : Palette::accentRed);
            g.fillEllipse(cx - 5.5f, cy - 5.5f, 11.0f, 11.0f);
            break;
        }
        case TopBarIcon::Loop: {
            juce::Path p;
            p.startNewSubPath(cx - 6.0f, cy - 1.5f);
            p.lineTo(cx - 6.0f, cy - 4.0f);
            p.lineTo(cx + 5.0f, cy - 4.0f);
            p.startNewSubPath(cx + 6.0f, cy + 1.5f);
            p.lineTo(cx + 6.0f, cy + 4.0f);
            p.lineTo(cx - 5.0f, cy + 4.0f);
            g.strokePath(p, juce::PathStrokeType(1.5f));
            juce::Path a1, a2;
            a1.addTriangle(cx + 3.0f, cy - 6.5f, cx + 7.0f, cy - 4.0f, cx + 3.0f, cy - 1.5f);
            a2.addTriangle(cx - 3.0f, cy + 1.5f, cx - 7.0f, cy + 4.0f, cx - 3.0f, cy + 6.5f);
            g.fillPath(a1);
            g.fillPath(a2);
            break;
        }
        case TopBarIcon::Follow: {
            // Playhead cursor + arrow right
            g.drawLine(cx - 5.0f, cy - 6.0f, cx - 5.0f, cy + 6.0f, 1.6f);
            g.drawLine(cx - 2.0f, cy, cx + 6.0f, cy, 1.5f);
            juce::Path a;
            a.addTriangle(cx + 2.5f, cy - 3.5f, cx + 7.0f, cy, cx + 2.5f, cy + 3.5f);
            g.fillPath(a);
            break;
        }
        case TopBarIcon::Drums: {
            // 2x2 Drum Pad grid
            g.fillRoundedRectangle(cx - 6.0f, cy - 6.0f, 5.0f, 5.0f, 1.0f);
            g.fillRoundedRectangle(cx + 1.0f, cy - 6.0f, 5.0f, 5.0f, 1.0f);
            g.fillRoundedRectangle(cx - 6.0f, cy + 1.0f, 5.0f, 5.0f, 1.0f);
            g.fillRoundedRectangle(cx + 1.0f, cy + 1.0f, 5.0f, 5.0f, 1.0f);
            break;
        }
        case TopBarIcon::QwertyMidi: {
            // Piano / QWERTY keyboard keys icon
            g.drawRoundedRectangle(cx - 7.5f, cy - 5.0f, 15.0f, 10.0f, 1.5f, 1.3f);
            g.drawLine(cx - 2.5f, cy - 5.0f, cx - 2.5f, cy + 5.0f, 1.0f);
            g.drawLine(cx + 2.5f, cy - 5.0f, cx + 2.5f, cy + 5.0f, 1.0f);
            g.fillRect(cx - 4.0f, cy - 5.0f, 3.0f, 5.5f);
            g.fillRect(cx + 1.0f, cy - 5.0f, 3.0f, 5.5f);
            break;
        }
        case TopBarIcon::Browser: {
            // Right sidebar panel icon
            g.drawRoundedRectangle(cx - 7.0f, cy - 5.5f, 14.0f, 11.0f, 1.5f, 1.3f);
            g.fillRect(cx + 1.5f, cy - 5.0f, 5.0f, 10.0f);
            break;
        }
        case TopBarIcon::Settings: {
            // Gear icon
            g.drawEllipse(cx - 3.5f, cy - 3.5f, 7.0f, 7.0f, 1.5f);
            for (int k = 0; k < 6; ++k) {
                const float ang = static_cast<float>(k) * (juce::MathConstants<float>::pi / 3.0f);
                g.drawLine(cx + std::cos(ang) * 4.2f, cy + std::sin(ang) * 4.2f,
                           cx + std::cos(ang) * 6.8f, cy + std::sin(ang) * 6.8f, 1.8f);
            }
            break;
        }
    }

    if (badge_.isNotEmpty()) {
        g.setColour(on ? Palette::recessedBg : Palette::accentAmber);
        g.setFont(Typography::fontMicro(true));
        g.drawText(badge_, b.reduced(2.0f), juce::Justification::bottomRight, false);
    }
}

TransportBar::TransportBar(ProjectModel& project, AudioEngine& audioEngine)
    : project_(project),
      audioEngine_(audioEngine),
      fileBtn_(TopBarIcon::FileMenu, "File", Palette::accentTeal),
      metroBtn_(TopBarIcon::Metronome, "Metronome", Palette::accentTeal),
      countInBtn_(TopBarIcon::CountIn, "Count-In", Palette::accentAmber),
      overdubBtn_(TopBarIcon::Overdub, "Overdub", Palette::accentTeal),
      punchBtn_(TopBarIcon::Punch, "Punch", Palette::accentRed),
      rewBtn_(TopBarIcon::Rewind, "Rewind", Palette::accentTeal),
      playBtn_(TopBarIcon::Play, "Play", Palette::accentTeal),
      stopBtn_(TopBarIcon::Stop, "Stop", Palette::accentTeal),
      recBtn_(TopBarIcon::Record, "Record", Palette::accentRed),
      loopBtn_(TopBarIcon::Loop, "Loop", Palette::accentAmber),
      followBtn_(TopBarIcon::Follow, "Follow", Palette::accentTeal),
      drumsBtn_(TopBarIcon::Drums, "Drums", Palette::accentAmber),
      keysBtn_(TopBarIcon::QwertyMidi, "Computer MIDI", Palette::accentTeal),
      browserBtn_(TopBarIcon::Browser, "Browser", Palette::accentAmber),
      settingsBtn_(TopBarIcon::Settings, "Settings", Palette::accentTeal) {
    fileBtn_.setTooltip("File & Track Menu (New / Open / Save / Export / Add Track)");
    fileBtn_.onClick = [this]() { showFileMenu(); };
    addAndMakeVisible(fileBtn_);

    brandLabel_.setText("AngelDaw", juce::dontSendNotification);
    brandLabel_.setFont(Typography::fontHeader());
    brandLabel_.setColour(juce::Label::textColourId, Palette::textPrimary);
    addAndMakeVisible(brandLabel_);

    bpmLabel_.setEditable(true);
    bpmLabel_.setFont(Typography::fontTransport());
    bpmLabel_.setJustificationType(juce::Justification::centred);
    bpmLabel_.setColour(juce::Label::backgroundColourId, Palette::recessedBg);
    bpmLabel_.setTooltip("Project Tempo (BPM) - Click to edit");
    bpmLabel_.onTextChange = [this]() {
        const double val = juce::jlimit(20.0, 999.0, bpmLabel_.getText().getDoubleValue());
        if (std::abs(project_.bpm - val) > 1e-4) {
            if (onBeforeEdit) onBeforeEdit("Change Tempo");
            project_.bpm = val;
            audioEngine_.getTransport().setBpm(val);
            if (onAfterEdit) onAfterEdit("Change Tempo");
            if (onBpmChanged) onBpmChanged(val);
        }
        syncFromProject();
    };
    addAndMakeVisible(bpmLabel_);

    timeSigLabel_.setJustificationType(juce::Justification::centred);
    timeSigLabel_.setColour(juce::Label::backgroundColourId, Palette::recessedBg);
    timeSigLabel_.setTooltip("Project Time Signature");
    addAndMakeVisible(timeSigLabel_);

    keyOptions_ = ScaleEngine::getAllCommonKeys();
    for (size_t i = 0; i < keyOptions_.size(); ++i) {
        keyCombo_.addItem(ScaleEngine::keyToString(keyOptions_[i]), static_cast<int>(i + 1));
    }
    keyCombo_.setTooltip("Project Key & Scale");
    keyCombo_.onChange = [this]() {
        const int idx = keyCombo_.getSelectedItemIndex();
        if (idx >= 0 && idx < static_cast<int>(keyOptions_.size())) {
            const auto& chosen = keyOptions_[static_cast<size_t>(idx)];
            if (chosen != project_.projectKey && onKeyChangeRequested) {
                onKeyChangeRequested(chosen);
            }
        }
    };
    addAndMakeVisible(keyCombo_);

    metroBtn_.setClickingTogglesState(true);
    metroBtn_.setTooltip("Toggle Metronome Click (Ctrl+M) - Right-click for settings");
    metroBtn_.onClick = [this]() {
        audioEngine_.setMetronomeEnabled(metroBtn_.getToggleState());
    };
    metroBtn_.onRightClick = [this](const juce::MouseEvent&) {
        showMetronomePopover();
    };
    addAndMakeVisible(metroBtn_);

    countInBtn_.setTooltip("Metronome Count-In Bars (Click to cycle: Off / 1 / 2 / 4)");
    countInBtn_.onClick = [this]() {
        const int cur = audioEngine_.getTransport().getCountInBars();
        int next = 1;
        if (cur == 0) next = 1;
        else if (cur == 1) next = 2;
        else if (cur == 2) next = 4;
        else next = 0;
        audioEngine_.getTransport().setCountInBars(next);
        countInBtn_.setBadgeText(next == 0 ? "" : juce::String(next));
        countInBtn_.setToggleState(next > 0, juce::dontSendNotification);
    };
    addAndMakeVisible(countInBtn_);

    overdubBtn_.setClickingTogglesState(true);
    overdubBtn_.setTooltip("MIDI Overdub Recording Mode");
    overdubBtn_.onClick = [this]() {
        audioEngine_.getRecorder().setMidiOverdubEnabled(overdubBtn_.getToggleState());
    };
    addAndMakeVisible(overdubBtn_);

    punchBtn_.setClickingTogglesState(true);
    punchBtn_.setTooltip("Punch-In / Punch-Out on Loop Region");
    punchBtn_.onClick = [this]() {
        const bool p = punchBtn_.getToggleState();
        audioEngine_.getTransport().setPunchEnabled(p, p);
        audioEngine_.getTransport().setPunchRange(project_.loopStartBeat, project_.loopStartBeat + project_.loopLengthBeats);
    };
    addAndMakeVisible(punchBtn_);

    snapCombo_.addItem("1/1", 1);
    snapCombo_.addItem("1/2", 2);
    snapCombo_.addItem("1/4", 3);
    snapCombo_.addItem("1/8", 4);
    snapCombo_.addItem("1/16", 5);
    snapCombo_.addItem("1/32", 6);
    snapCombo_.setSelectedId(5, juce::dontSendNotification);
    snapCombo_.setTooltip("Arrangement Grid Snap");
    snapCombo_.onChange = [this]() {
        double beats = 0.25;
        switch (snapCombo_.getSelectedId()) {
            case 1: beats = 4.0; break;
            case 2: beats = 2.0; break;
            case 3: beats = 1.0; break;
            case 4: beats = 0.5; break;
            case 5: beats = 0.25; break;
            case 6: beats = 0.125; break;
            default: break;
        }
        if (onSnapChanged) onSnapChanged(beats);
    };
    addAndMakeVisible(snapCombo_);

    rewBtn_.setTooltip("Return Playhead to Start");
    rewBtn_.onClick = [this]() { audioEngine_.getTransport().setPlayheadBeats(0.0); };
    addAndMakeVisible(rewBtn_);

    playBtn_.setClickingTogglesState(true);
    playBtn_.setTooltip("Play / Pause (Space; Double-Space returns to start)");
    playBtn_.onClick = [this]() {
        if (audioEngine_.getTransport().isPlaying()) audioEngine_.getTransport().pause();
        else audioEngine_.getTransport().play();
    };
    addAndMakeVisible(playBtn_);

    stopBtn_.setTooltip("Stop and Return to Last Start");
    stopBtn_.onClick = [this]() {
        if (audioEngine_.getTransport().isRecording() || audioEngine_.getTransport().isCountingIn()) {
            if (onRecordToggled) onRecordToggled(false);
        }
        audioEngine_.getTransport().stopAndReturnToLastStart();
    };
    addAndMakeVisible(stopBtn_);

    recBtn_.setClickingTogglesState(true);
    recBtn_.setTooltip("Record Audio / MIDI");
    recBtn_.onClick = [this]() {
        const bool rec = recBtn_.getToggleState();
        if (onRecordToggled) onRecordToggled(rec);
    };
    addAndMakeVisible(recBtn_);

    timeReadoutLabel_.setJustificationType(juce::Justification::centred);
    timeReadoutLabel_.setColour(juce::Label::backgroundColourId, Palette::recessedBg);
    timeReadoutLabel_.setTooltip("Transport Time / Bar.Beat.Sixteenth");
    addAndMakeVisible(timeReadoutLabel_);

    loopBtn_.setClickingTogglesState(true);
    loopBtn_.setTooltip("Toggle Loop Playback (Ctrl+L)");
    loopBtn_.onClick = [this]() {
        project_.loopEnabled = loopBtn_.getToggleState();
        audioEngine_.getTransport().setLoopRegion(project_.loopStartBeat, project_.loopLengthBeats, project_.loopEnabled);
    };
    addAndMakeVisible(loopBtn_);

    followBtn_.setClickingTogglesState(true);
    followBtn_.setTooltip("Follow Playhead Auto-Scroll (Ctrl+Shift+F)");
    followBtn_.onClick = [this]() {
        if (onFollowPlayheadToggled) onFollowPlayheadToggled(followBtn_.getToggleState());
    };
    addAndMakeVisible(followBtn_);

    cpuWidget_.setTooltip("Audio Engine CPU Load & XRun LED (Click to reset XRun indicator)");
    cpuWidget_.onResetClicked = [this]() {
        localXRuns_ = 0;
        if (onResetXRuns) onResetXRuns();
        cpuWidget_.setStats(audioEngine_.getCpuLoadPercent(), 0);
    };
    addAndMakeVisible(cpuWidget_);

    drumsBtn_.setClickingTogglesState(true);
    drumsBtn_.setTooltip("Toggle Drum Rack Sequencer (Shift+D)");
    drumsBtn_.onClick = [this]() {
        if (onToggleDrumSequencerClicked) onToggleDrumSequencerClicked();
    };
    addAndMakeVisible(drumsBtn_);

    keysBtn_.setClickingTogglesState(true);
    keysBtn_.setBadgeText("C3");
    keysBtn_.setTooltip("Computer QWERTY MIDI Keyboard (Shift+K) — Z/X Octave, A-L Notes (Octave: C3)");
    keysBtn_.onClick = [this]() {
        if (onToggleComputerMidiClicked) onToggleComputerMidiClicked();
    };
    addAndMakeVisible(keysBtn_);

    midiLearnBtn_.setClickingTogglesState(true);
    midiLearnBtn_.setTooltip("Hardware MIDI Learn Mode (Ctrl+Shift+M) - Click a knob/fader, then move hardware CC");
    midiLearnBtn_.setColour(juce::TextButton::buttonColourId, Palette::cardBg);
    midiLearnBtn_.setColour(juce::TextButton::buttonOnColourId, Palette::accentAmber);
    midiLearnBtn_.setColour(juce::TextButton::textColourOffId, Palette::textPrimary);
    midiLearnBtn_.setColour(juce::TextButton::textColourOnId, Palette::recessedBg);
    midiLearnBtn_.onClick = [this]() {
        const bool on = midiLearnBtn_.getToggleState();
        audioEngine_.getMidiLearn().setLearnModeActive(on);
        if (!on) audioEngine_.getMidiLearn().cancelArm();
        if (onMidiLearnToggled) onMidiLearnToggled(on);
    };
    addAndMakeVisible(midiLearnBtn_);

    cleanupBtn_.setTooltip("Audio Cleanup (Hum Notch + Spectral Denoise)");
    cleanupBtn_.setColour(juce::TextButton::buttonColourId, Palette::cardBg);
    cleanupBtn_.setColour(juce::TextButton::textColourOffId, Palette::accentTeal);
    cleanupBtn_.onClick = [this]() {
        if (onAudioCleanupClicked) onAudioCleanupClicked();
    };
    addAndMakeVisible(cleanupBtn_);

    browserBtn_.setClickingTogglesState(true);
    browserBtn_.setToggleState(true, juce::dontSendNotification);
    browserBtn_.setTooltip("Toggle Right Browser (Ctrl+B)");
    browserBtn_.onClick = [this]() {
        if (onToggleBrowserClicked) onToggleBrowserClicked();
    };
    addAndMakeVisible(browserBtn_);

    settingsBtn_.setTooltip("Audio Device, Plugin & Shortcut Settings");
    settingsBtn_.onClick = [this]() {
        if (onSettingsClicked) onSettingsClicked();
    };
    addAndMakeVisible(settingsBtn_);

    syncFromProject();
    timerCallback();
    startTimerHz(15);
}

TransportBar::~TransportBar() {
    stopTimer();
}

void TransportBar::setBrowserVisibleState(bool visible) {
    browserBtn_.setToggleState(visible, juce::dontSendNotification);
}

void TransportBar::setFollowPlayheadState(bool follow) {
    followBtn_.setToggleState(follow, juce::dontSendNotification);
}

void TransportBar::setDrumSequencerState(bool visible) {
    drumsBtn_.setToggleState(visible, juce::dontSendNotification);
}

void TransportBar::setComputerMidiState(bool enabled, const std::string& octaveLabel) {
    keysBtn_.setToggleState(enabled, juce::dontSendNotification);
    keysBtn_.setBadgeText(juce::String(octaveLabel));
    keysBtn_.setTooltip("Computer QWERTY MIDI Keyboard (Shift+K) — Z/X Octave, A-L Notes (Octave: " + juce::String(octaveLabel) + ")");
}

void TransportBar::setProjectDirtyState(const std::string& projectName, bool dirty) {
    const juce::String nm = projectName.empty() ? "Untitled" : juce::String(projectName);
    brandLabel_.setTooltip("AngelDaw - " + nm + (dirty ? " (Unsaved*)" : ""));
    fileBtn_.setBadgeText(dirty ? "*" : "");
}

void TransportBar::showFileMenu() {
    juce::PopupMenu menu;
    menu.addItem(1, "New Project (Ctrl+N)");
    menu.addItem(2, "Open Project Folder... (Ctrl+O)");

    std::vector<RecentProjectEntry> recents;
    if (getRecentProjectsFn) recents = getRecentProjectsFn();
    juce::PopupMenu recentSub;
    if (recents.empty()) {
        recentSub.addItem(-1, "(No Recent Projects)", false);
    } else {
        for (size_t i = 0; i < recents.size(); ++i) {
            recentSub.addItem(100 + static_cast<int>(i),
                              juce::String(recents[i].name) + "  (" + juce::String(recents[i].folderPath) + ")");
        }
    }
    menu.addSubMenu("Open Recent", recentSub);

    menu.addItem(3, "Save Project Bundle... (Ctrl+S)");
    menu.addSeparator();
    menu.addItem(5, "Add Audio Track (Ctrl+T)");
    menu.addItem(6, "Add MIDI Track (Ctrl+Shift+T)");
    menu.addItem(7, "Add Drum Rack Track (Ctrl+Alt+T)");
    menu.addSeparator();
    menu.addItem(4, "Export / Bounce Audio / Stems / MIDI... (Ctrl+Shift+E)");

    juce::Component::SafePointer<TransportBar> safeThis(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&fileBtn_), [safeThis, recents](int res) {
        if (!safeThis) return;
        if (res >= 100 && res < 100 + static_cast<int>(recents.size())) {
            if (safeThis->onOpenRecentProject) {
                safeThis->onOpenRecentProject(std::filesystem::path(recents[static_cast<size_t>(res - 100)].folderPath));
            }
            return;
        }
        switch (res) {
            case 1: if (safeThis->onNewProject) safeThis->onNewProject(); break;
            case 2: if (safeThis->onOpenProject) safeThis->onOpenProject(); break;
            case 3: if (safeThis->onSaveProject) safeThis->onSaveProject(); break;
            case 4: if (safeThis->onExportWav) safeThis->onExportWav(); break;
            case 5: if (safeThis->onAddTrackRequested) safeThis->onAddTrackRequested(TrackType::Audio, false); break;
            case 6: if (safeThis->onAddTrackRequested) safeThis->onAddTrackRequested(TrackType::Midi, false); break;
            case 7: if (safeThis->onAddTrackRequested) safeThis->onAddTrackRequested(TrackType::Midi, true); break;
            default: break;
        }
    });
}

void TransportBar::CpuXRunWidget::paint(juce::Graphics& g) {
    const auto b = getLocalBounds().toFloat().reduced(0.5f);
    g.setColour(Palette::recessedBg);
    g.fillRoundedRectangle(b, 4.0f);
    g.setColour(Palette::border);
    g.drawRoundedRectangle(b, 4.0f, 1.0f);

    // XRun LED on the right
    const auto ledArea = b.withLeft(b.getRight() - 12.0f).withSizeKeepingCentre(7.0f, 7.0f);
    const bool hasXRun = (xRuns_ > 0);
    g.setColour(hasXRun ? Palette::accentRed : Palette::accentGreen.withAlpha(0.35f));
    g.fillEllipse(ledArea);
    if (hasXRun) {
        g.setColour(Palette::accentRed.withAlpha(0.4f));
        g.drawEllipse(ledArea.expanded(1.5f), 1.0f);
    }

    // CPU percentage + mini bar
    auto left = b.withRight(b.getRight() - 14.0f).reduced(4.0f, 3.0f);
    auto barArea = left.removeFromBottom(4.0f);
    g.setColour(Palette::panelBg);
    g.fillRoundedRectangle(barArea, 1.5f);

    const float norm = static_cast<float>(juce::jlimit(0.0, 100.0, cpuPercent_) / 100.0);
    const auto barCol = (cpuPercent_ >= 85.0) ? Palette::accentRed
                      : (cpuPercent_ >= 60.0) ? Palette::accentAmber
                                              : Palette::accentTeal;
    g.setColour(barCol);
    g.fillRoundedRectangle(barArea.withWidth(barArea.getWidth() * norm), 1.5f);

    g.setColour(Palette::textPrimary);
    g.setFont(juce::FontOptions(10.0f, juce::Font::bold));
    g.drawText(juce::String(static_cast<int>(std::round(cpuPercent_))) + "%", left, juce::Justification::centred, false);
}

void TransportBar::showMetronomePopover() {
    class MetroPopover : public juce::Component {
    public:
        MetroPopover(TransportEngine& transport) : transport_(transport) {
            const auto s = transport_.getMetronomeSettings();

            volLabel_.setText("Volume", juce::dontSendNotification);
            volLabel_.setFont(juce::FontOptions(11.0f));
            addAndMakeVisible(volLabel_);

            volSlider_.setSliderStyle(juce::Slider::LinearHorizontal);
            volSlider_.setTextBoxStyle(juce::Slider::TextBoxRight, false, 40, 18);
            volSlider_.setRange(0.0, 1.0, 0.02);
            volSlider_.setValue(s.volume, juce::dontSendNotification);
            volSlider_.onValueChange = [this]() { apply(); };
            addAndMakeVisible(volSlider_);

            toneLabel_.setText("Tone", juce::dontSendNotification);
            toneLabel_.setFont(juce::FontOptions(11.0f));
            addAndMakeVisible(toneLabel_);

            toneCombo_.addItem("Digital", 1);
            toneCombo_.addItem("Woodblock", 2);
            toneCombo_.addItem("Soft Click", 3);
            toneCombo_.setSelectedId(static_cast<int>(s.tone) + 1, juce::dontSendNotification);
            toneCombo_.onChange = [this]() { apply(); };
            addAndMakeVisible(toneCombo_);

            accentToggle_.setButtonText("Accent Downbeat");
            accentToggle_.setToggleState(s.accentDownbeat, juce::dontSendNotification);
            accentToggle_.onClick = [this]() { apply(); };
            addAndMakeVisible(accentToggle_);

            setSize(220, 108);
        }

        void resized() override {
            auto area = getLocalBounds().reduced(10);
            auto r1 = area.removeFromTop(24);
            volLabel_.setBounds(r1.removeFromLeft(52));
            volSlider_.setBounds(r1);
            area.removeFromTop(6);
            auto r2 = area.removeFromTop(24);
            toneLabel_.setBounds(r2.removeFromLeft(52));
            toneCombo_.setBounds(r2);
            area.removeFromTop(6);
            accentToggle_.setBounds(area.removeFromTop(24));
        }

    private:
        void apply() {
            MetronomeSettings next;
            next.volume = static_cast<float>(volSlider_.getValue());
            next.tone = static_cast<MetronomeTone>(std::clamp(toneCombo_.getSelectedId() - 1, 0, 2));
            next.accentDownbeat = accentToggle_.getToggleState();
            transport_.setMetronomeSettings(next);
        }

        TransportEngine& transport_;
        juce::Label volLabel_, toneLabel_;
        juce::Slider volSlider_;
        juce::ComboBox toneCombo_;
        juce::ToggleButton accentToggle_;
    };

    auto pop = std::make_unique<MetroPopover>(audioEngine_.getTransport());
    juce::CallOutBox::launchAsynchronously(std::move(pop), metroBtn_.getScreenBounds(), nullptr);
}

void TransportBar::syncFromProject() {
    bpmLabel_.setText(juce::String(project_.bpm, 2), juce::dontSendNotification);
    timeSigLabel_.setText(juce::String(project_.timeSigNumerator) + "/" + juce::String(project_.timeSigDenominator),
                          juce::dontSendNotification);
    loopBtn_.setToggleState(project_.loopEnabled, juce::dontSendNotification);
    metroBtn_.setToggleState(audioEngine_.isMetronomeEnabled(), juce::dontSendNotification);
    audioEngine_.setTimeSigNumerator(project_.timeSigNumerator);

    for (size_t i = 0; i < keyOptions_.size(); ++i) {
        if (keyOptions_[i] == project_.projectKey) {
            keyCombo_.setSelectedItemIndex(static_cast<int>(i), juce::dontSendNotification);
            break;
        }
    }
}

void TransportBar::timerCallback() {
    const double beats = audioEngine_.getTransport().getPlayheadBeats();
    const int bar = static_cast<int>(beats / project_.timeSigNumerator) + 1;
    const int beat = static_cast<int>(beats) % project_.timeSigNumerator + 1;
    const int sixteenth = static_cast<int>(beats * 4.0) % 4 + 1;

    const double sec = (beats * 60.0) / std::max(1.0, project_.bpm);
    const int mins = static_cast<int>(sec) / 60;
    const double remSec = sec - mins * 60.0;

    timeReadoutLabel_.setText(
        juce::String::formatted("%02d:%05.2f / Bar %d.%d.%d", mins, remSec, bar, beat, sixteenth),
        juce::dontSendNotification);

    playBtn_.setToggleState(audioEngine_.getTransport().isPlaying(), juce::dontSendNotification);
    recBtn_.setToggleState(audioEngine_.getTransport().isRecording(), juce::dontSendNotification);
    const double cpu = audioEngine_.getCpuLoadPercent();
    if (getXRunCountFn) {
        localXRuns_ = getXRunCountFn();
    } else if (cpu >= 98.0) {
        ++localXRuns_;
    }
    cpuWidget_.setStats(cpu, localXRuns_);
}

void TransportBar::paint(juce::Graphics& g) {
    g.fillAll(Palette::panelBg);
    g.setColour(Palette::border);
    g.drawLine(0.0f, static_cast<float>(getHeight() - 1), static_cast<float>(getWidth()), static_cast<float>(getHeight() - 1));

    // Crisp AngelDaw triangle icon
    juce::Path logo;
    logo.addTriangle(14.0f, 30.0f, 22.0f, 12.0f, 30.0f, 30.0f);
    g.setColour(Palette::accentTeal);
    g.fillPath(logo);
}

void TransportBar::resized() {
    auto area = getLocalBounds().reduced(8, 6);
    area.removeFromLeft(28); // space for vector logo
    brandLabel_.setBounds(area.removeFromLeft(76));
    area.removeFromLeft(4);
    fileBtn_.setBounds(area.removeFromLeft(30));
    area.removeFromLeft(6);
    bpmLabel_.setBounds(area.removeFromLeft(56));
    area.removeFromLeft(4);
    timeSigLabel_.setBounds(area.removeFromLeft(36));
    area.removeFromLeft(6);
    keyCombo_.setBounds(area.removeFromLeft(136));
    area.removeFromLeft(6);
    metroBtn_.setBounds(area.removeFromLeft(28));
    area.removeFromLeft(3);
    countInBtn_.setBounds(area.removeFromLeft(28));
    area.removeFromLeft(3);
    overdubBtn_.setBounds(area.removeFromLeft(28));
    area.removeFromLeft(3);
    punchBtn_.setBounds(area.removeFromLeft(28));
    area.removeFromLeft(5);
    snapCombo_.setBounds(area.removeFromLeft(72));

    settingsBtn_.setBounds(area.removeFromRight(30));
    area.removeFromRight(4);
    browserBtn_.setBounds(area.removeFromRight(30));
    area.removeFromRight(4);
    keysBtn_.setBounds(area.removeFromRight(34));
    area.removeFromRight(4);
    midiLearnBtn_.setBounds(area.removeFromRight(38));
    area.removeFromRight(4);
    cleanupBtn_.setBounds(area.removeFromRight(44));
    area.removeFromRight(4);
    drumsBtn_.setBounds(area.removeFromRight(30));
    area.removeFromRight(6);
    cpuWidget_.setBounds(area.removeFromRight(58));

    // Center transport cluster
    const int clusterW = 30 * 4 + 3 * 3 + 152 + 30 * 2 + 18;
    const int centerX = std::max(area.getX() + 8, (getWidth() - clusterW) / 2);
    int x = centerX;
    const int y = area.getY();
    const int h = area.getHeight();
    rewBtn_.setBounds(x, y, 30, h); x += 33;
    playBtn_.setBounds(x, y, 32, h); x += 35;
    stopBtn_.setBounds(x, y, 30, h); x += 33;
    recBtn_.setBounds(x, y, 30, h); x += 36;
    timeReadoutLabel_.setBounds(x, y, 152, h); x += 158;
    loopBtn_.setBounds(x, y, 30, h); x += 33;
    followBtn_.setBounds(x, y, 30, h);
}

} // namespace angeldaw
