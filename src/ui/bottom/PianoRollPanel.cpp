#include "PianoRollPanel.h"

#include "../../model/GroovePool.h"
#include "../theme/AngelDawLookAndFeel.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

namespace {

bool segmentsIntersect(juce::Point<float> p1, juce::Point<float> p2,
                       juce::Point<float> q1, juce::Point<float> q2) noexcept {
    auto cross = [](juce::Point<float> a, juce::Point<float> b, juce::Point<float> c) {
        return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
    };
    const float d1 = cross(q1, q2, p1);
    const float d2 = cross(q1, q2, p2);
    const float d3 = cross(p1, p2, q1);
    const float d4 = cross(p1, p2, q2);
    if (((d1 > 0 && d2 < 0) || (d1 < 0 && d2 > 0)) &&
        ((d3 > 0 && d4 < 0) || (d3 < 0 && d4 > 0))) {
        return true;
    }
    return false;
}

bool segmentIntersectsRect(juce::Point<float> a, juce::Point<float> b, juce::Rectangle<float> r) noexcept {
    if (r.contains(a) || r.contains(b)) return true;
    const juce::Point<float> tl(r.getX(), r.getY());
    const juce::Point<float> tr(r.getRight(), r.getY());
    const juce::Point<float> bl(r.getX(), r.getBottom());
    const juce::Point<float> br(r.getRight(), r.getBottom());
    return segmentsIntersect(a, b, tl, tr) || segmentsIntersect(a, b, tr, br) ||
           segmentsIntersect(a, b, br, bl) || segmentsIntersect(a, b, bl, tl);
}

class NotePropertiesCallout : public juce::Component {
public:
    NotePropertiesCallout(MidiNote note,
                          std::function<void(const MidiNote&)> onChanged)
        : note_(std::move(note)), onChanged_(std::move(onChanged)) {
        setSize(250, 175);

        title_.setText("Note Properties (" + juce::String(ScaleEngine::pitchClassToString(static_cast<PitchClass>(note_.pitch % 12))) +
                           juce::String(note_.pitch / 12 - 1) + ")",
                       juce::dontSendNotification);
        title_.setFont(juce::FontOptions(12.5f, juce::Font::bold));
        addAndMakeVisible(title_);

        auto setupSlider = [this](juce::Slider& s, juce::Label& l, const juce::String& name,
                                  double minV, double maxV, double step, double val) {
            l.setText(name, juce::dontSendNotification);
            l.setFont(juce::FontOptions(11.0f));
            addAndMakeVisible(l);
            s.setSliderStyle(juce::Slider::LinearHorizontal);
            s.setTextBoxStyle(juce::Slider::TextBoxRight, false, 48, 18);
            s.setRange(minV, maxV, step);
            s.setValue(val, juce::dontSendNotification);
            addAndMakeVisible(s);
        };

        setupSlider(velSlider_, velLabel_, "Velocity", 0.05, 1.0, 0.01, note_.velocity);
        setupSlider(panSlider_, panLabel_, "Pan", -1.0, 1.0, 0.02, note_.pan);
        setupSlider(fineSlider_, fineLabel_, "Fine Pitch", -12.0, 12.0, 0.05, note_.finePitchSemitones);

        velSlider_.onValueChange = [this]() {
            note_.velocity = static_cast<float>(velSlider_.getValue());
            if (onChanged_) onChanged_(note_);
        };
        panSlider_.onValueChange = [this]() {
            note_.pan = static_cast<float>(panSlider_.getValue());
            if (onChanged_) onChanged_(note_);
        };
        fineSlider_.onValueChange = [this]() {
            note_.finePitchSemitones = static_cast<float>(fineSlider_.getValue());
            if (onChanged_) onChanged_(note_);
        };

        slideToggle_.setButtonText("Slide");
        slideToggle_.setToggleState(note_.slide, juce::dontSendNotification);
        slideToggle_.onClick = [this]() {
            note_.slide = slideToggle_.getToggleState();
            if (onChanged_) onChanged_(note_);
        };
        addAndMakeVisible(slideToggle_);

        muteToggle_.setButtonText("Muted");
        muteToggle_.setToggleState(note_.muted, juce::dontSendNotification);
        muteToggle_.onClick = [this]() {
            note_.muted = muteToggle_.getToggleState();
            if (onChanged_) onChanged_(note_);
        };
        addAndMakeVisible(muteToggle_);
    }

    void resized() override {
        auto r = getLocalBounds().reduced(10, 8);
        title_.setBounds(r.removeFromTop(20));
        r.removeFromTop(4);
        auto row1 = r.removeFromTop(24);
        velLabel_.setBounds(row1.removeFromLeft(66));
        velSlider_.setBounds(row1);
        r.removeFromTop(4);
        auto row2 = r.removeFromTop(24);
        panLabel_.setBounds(row2.removeFromLeft(66));
        panSlider_.setBounds(row2);
        r.removeFromTop(4);
        auto row3 = r.removeFromTop(24);
        fineLabel_.setBounds(row3.removeFromLeft(66));
        fineSlider_.setBounds(row3);
        r.removeFromTop(8);
        auto row4 = r.removeFromTop(24);
        slideToggle_.setBounds(row4.removeFromLeft(110));
        muteToggle_.setBounds(row4);
    }

private:
    MidiNote note_;
    std::function<void(const MidiNote&)> onChanged_;
    juce::Label title_;
    juce::Label velLabel_, panLabel_, fineLabel_;
    juce::Slider velSlider_, panSlider_, fineSlider_;
    juce::ToggleButton slideToggle_, muteToggle_;
};

} // namespace

PianoRollPanel::PianoRollPanel(ProjectModel& project, AudioEngine* audioEngine)
    : project_(project), audioEngine_(audioEngine) {
    setWantsKeyboardFocus(true);

    titleLabel_.setText("Piano Roll", juce::dontSendNotification);
    titleLabel_.setFont(juce::FontOptions(12.5f, juce::Font::bold));
    addAndMakeVisible(titleLabel_);

    auto setupToolBtn = [this](juce::TextButton& btn, PianoRollTool tool, const juce::String& tip) {
        btn.setTooltip(tip);
        btn.onClick = [this, tool]() { setTool(tool); };
        addAndMakeVisible(btn);
    };
    setupToolBtn(drawBtn_, PianoRollTool::Draw, "Draw Tool (P)");
    setupToolBtn(paintBtn_, PianoRollTool::Paint, "Paint Brush (B)");
    setupToolBtn(sliceBtn_, PianoRollTool::Slice, "Slice / Cut Tool (C)");
    setupToolBtn(delBtn_, PianoRollTool::Delete, "Delete Tool (D)");
    setupToolBtn(selBtn_, PianoRollTool::Select, "Select / Marquee (E)");
    setupToolBtn(muteBtn_, PianoRollTool::Mute, "Mute Notes (T)");
    setupToolBtn(scrubBtn_, PianoRollTool::Scrub, "Playback Scrub (Y)");

    slideBtn_.setClickingTogglesState(true);
    slideBtn_.setTooltip("Toggle Slide Note Draw Mode (S)");
    slideBtn_.onClick = [this]() {
        slideDrawMode_ = slideBtn_.getToggleState();
        updateToolButtonStates();
    };
    addAndMakeVisible(slideBtn_);

    ghostBtn_.setClickingTogglesState(true);
    ghostBtn_.setToggleState(ghostChannelsEnabled_, juce::dontSendNotification);
    ghostBtn_.setTooltip("Ghost Channels (Alt+V)");
    ghostBtn_.onClick = [this]() {
        ghostChannelsEnabled_ = ghostBtn_.getToggleState();
        updateToolButtonStates();
        repaint();
    };
    addAndMakeVisible(ghostBtn_);

    scaleLockBtn_.setClickingTogglesState(true);
    scaleLockBtn_.setToggleState(scaleLockEnabled_, juce::dontSendNotification);
    scaleLockBtn_.setTooltip("Scale-Lock Chords & Notes (On/Off)");
    scaleLockBtn_.onClick = [this]() {
        scaleLockEnabled_ = scaleLockBtn_.getToggleState();
        updateToolButtonStates();
    };
    addAndMakeVisible(scaleLockBtn_);

    chordCombo_.addItem("Chord: Off", 1);
    chordCombo_.addItem("Major", 2);
    chordCombo_.addItem("Minor", 3);
    chordCombo_.addItem("Maj7", 4);
    chordCombo_.addItem("Min7", 5);
    chordCombo_.addItem("Dom7", 6);
    chordCombo_.addItem("Sus2", 7);
    chordCombo_.addItem("Sus4", 8);
    chordCombo_.addItem("Dim", 9);
    chordCombo_.addItem("Aug", 10);
    chordCombo_.setSelectedId(1, juce::dontSendNotification);
    chordCombo_.onChange = [this]() {
        chordStamp_ = static_cast<ChordStampType>(chordCombo_.getSelectedId() - 1);
    };
    addAndMakeVisible(chordCombo_);

    toolsBtn_.onClick = [this]() { showToolsMenu(); };
    addAndMakeVisible(toolsBtn_);

    gridCombo_.addItem("Auto", 1);
    gridCombo_.addItem("1/1", 2);
    gridCombo_.addItem("1/2", 3);
    gridCombo_.addItem("1/4", 4);
    gridCombo_.addItem("1/8", 5);
    gridCombo_.addItem("1/16", 6);
    gridCombo_.addItem("1/32", 7);
    gridCombo_.addItem("1/64", 8);
    gridCombo_.addItem("1/8T", 9);
    gridCombo_.addItem("1/16T", 10);
    gridCombo_.setSelectedId(1, juce::dontSendNotification);
    gridCombo_.onChange = [this]() {
        const int id = gridCombo_.getSelectedId();
        autoGrid_ = (id == 1);
        switch (id) {
            case 2: manualGridBeats_ = 4.0; break;
            case 3: manualGridBeats_ = 2.0; break;
            case 4: manualGridBeats_ = 1.0; break;
            case 5: manualGridBeats_ = 0.5; break;
            case 6: manualGridBeats_ = 0.25; break;
            case 7: manualGridBeats_ = 0.125; break;
            case 8: manualGridBeats_ = 0.0625; break;
            case 9: manualGridBeats_ = 1.0 / 3.0; break;
            case 10: manualGridBeats_ = 1.0 / 6.0; break;
            default: break;
        }
        repaint();
    };
    addAndMakeVisible(gridCombo_);

    zoomHOutBtn_.onClick = [this]() { pixelsPerBeat_ = std::max(16.0, pixelsPerBeat_ * 0.8); updateScrollBars(); repaint(); };
    zoomHInBtn_.onClick = [this]() { pixelsPerBeat_ = std::min(240.0, pixelsPerBeat_ * 1.25); updateScrollBars(); repaint(); };
    zoomVOutBtn_.onClick = [this]() { rowHeightPx_ = std::max(8.0, rowHeightPx_ - 2.0); updateScrollBars(); repaint(); };
    zoomVInBtn_.onClick = [this]() { rowHeightPx_ = std::min(32.0, rowHeightPx_ + 2.0); updateScrollBars(); repaint(); };
    addAndMakeVisible(zoomHOutBtn_);
    addAndMakeVisible(zoomHInBtn_);
    addAndMakeVisible(zoomVOutBtn_);
    addAndMakeVisible(zoomVInBtn_);

    scaleModeCombo_.addItem("All Keys", 1);
    scaleModeCombo_.addItem("Highlight Scale", 2);
    scaleModeCombo_.addItem("Scale-Only Keys", 3);
    scaleModeCombo_.setSelectedId(2, juce::dontSendNotification);
    scaleModeCombo_.onChange = [this]() {
        setScaleViewMode(static_cast<PianoScaleViewMode>(scaleModeCombo_.getSelectedId() - 1));
    };
    addAndMakeVisible(scaleModeCombo_);

    grooveCombo_.addItem("Groove: Straight", 1);
    const auto& grooves = GroovePool::getBuiltInTemplates();
    for (size_t i = 1; i < grooves.size(); ++i) {
        grooveCombo_.addItem(grooves[i].name, static_cast<int>(i + 1));
    }
    grooveCombo_.setSelectedId(1, juce::dontSendNotification);
    grooveCombo_.onChange = [this]() {
        const int idx = grooveCombo_.getSelectedId() - 1;
        const auto& list = GroovePool::getBuiltInTemplates();
        if (idx >= 0 && idx < static_cast<int>(list.size())) {
            applyTransform("Set Clip Groove", [&](MidiClip& mc) {
                mc.grooveId = (idx == 0) ? "" : list[static_cast<size_t>(idx)].id;
                mc.swingPercent = list[static_cast<size_t>(idx)].defaultSwingPercent;
            });
        }
    };
    addAndMakeVisible(grooveCombo_);

    scaleAdherenceBtn_.setClickingTogglesState(true);
    scaleAdherenceBtn_.onClick = [this]() {
        if (!clipId_.empty()) {
            if (onBeforeClipEdit) onBeforeClipEdit("Toggle Clip Scale Adherence");
            ClipEditPatch patch;
            patch.setScaleAdherence = true;
            patch.scaleAdherenceEnabled = scaleAdherenceBtn_.getToggleState();
            project_.applyClipEdit({ clipId_ }, patch, editScope_);
            if (onAfterClipEdit) onAfterClipEdit("Toggle Clip Scale Adherence");
            if (onClipMutated) onClipMutated();
        }
    };
    addAndMakeVisible(scaleAdherenceBtn_);

    scopeBtn_.setClickingTogglesState(true);
    scopeBtn_.onClick = [this]() {
        editScope_ = scopeBtn_.getToggleState() ? EditScope::AllClipsUsingSource : EditScope::InstanceOnly;
        scopeBtn_.setButtonText(editScope_ == EditScope::AllClipsUsingSource ? "All Source" : "Instance");
    };
    addAndMakeVisible(scopeBtn_);

    popOutBtn_.onClick = [this]() {
        if (onPopOutRequested) onPopOutRequested();
    };
    addAndMakeVisible(popOutBtn_);

    lanePropertyCombo_.addItem("Velocity", 1);
    lanePropertyCombo_.addItem("Pan", 2);
    lanePropertyCombo_.addItem("Fine Pitch", 3);
    lanePropertyCombo_.addItem("Mod (CC1)", 4);
    lanePropertyCombo_.addItem("Expression (CC11)", 5);
    lanePropertyCombo_.addItem("Sustain (CC64)", 6);
    lanePropertyCombo_.addItem("Pitch Bend", 7);
    lanePropertyCombo_.setSelectedId(1, juce::dontSendNotification);
    lanePropertyCombo_.onChange = [this]() {
        laneProperty_ = static_cast<ControlLaneProperty>(lanePropertyCombo_.getSelectedId() - 1);
        repaint();
    };
    addAndMakeVisible(lanePropertyCombo_);

    scaleMapBtn_.setClickingTogglesState(true);
    followProjectKeyBtn_.setClickingTogglesState(true);
    whiteKeyMapBtn_.setClickingTogglesState(true);
    chordModeBtn_.setClickingTogglesState(true);
    padChordsBtn_.setClickingTogglesState(true);
    recordExpandedChordsBtn_.setClickingTogglesState(true);
    for (auto* b : {&scaleMapBtn_, &followProjectKeyBtn_, &whiteKeyMapBtn_, &chordModeBtn_,
                    &padChordsBtn_, &recordExpandedChordsBtn_}) addAndMakeVisible(*b);

    for (int i = 0; i < 12; ++i) customRootCombo_.addItem(ScaleEngine::pitchClassToString(static_cast<PitchClass>(i)), i + 1);
    const juce::StringArray scaleNames{"Major", "Natural Minor", "Harmonic Minor", "Melodic Minor", "Dorian", "Phrygian", "Lydian", "Mixolydian", "Pentatonic Major", "Pentatonic Minor", "Blues"};
    for (int i = 0; i < scaleNames.size(); ++i) customScaleCombo_.addItem(scaleNames[i], i + 1);
    blackKeyModeCombo_.addItem("Black: Snap", 1);
    blackKeyModeCombo_.addItem("Black: Pass", 2);
    blackKeyModeCombo_.addItem("Black: Mute", 3);
    const juce::StringArray performanceShapes{"Triad", "7th", "Sus2", "Sus4", "Add9", "Octave"};
    for (int i = 0; i < performanceShapes.size(); ++i) performanceChordShapeCombo_.addItem(performanceShapes[i], i + 1);
    const juce::StringArray performanceVoicings{"Root", "1st Inv", "2nd Inv", "Drop-2", "+Bass Oct"};
    for (int i = 0; i < performanceVoicings.size(); ++i) performanceVoicingCombo_.addItem(performanceVoicings[i], i + 1);
    for (auto* c : {&customRootCombo_, &customScaleCombo_, &blackKeyModeCombo_,
                    &performanceChordShapeCombo_, &performanceVoicingCombo_}) addAndMakeVisible(*c);

    auto configurePerformanceSlider = [](juce::Slider& slider, double max, const juce::String& name) {
        slider.setRange(0.0, max, 0.1);
        slider.setSliderStyle(juce::Slider::LinearHorizontal);
        slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 40, 12);
        slider.setName(name);
        slider.setColour(juce::Slider::trackColourId, Palette::accentTeal);
    };
    configurePerformanceSlider(performanceStrumSlider_, 40.0, "Strum ms");
    configurePerformanceSlider(performanceHumanizeSlider_, 20.0, "Humanize %");
    addAndMakeVisible(performanceStrumSlider_);
    addAndMakeVisible(performanceHumanizeSlider_);

    auto configChanged = [this]() { if (!syncingPerformanceControls_) commitPerformanceConfig("Edit MIDI Performance"); };
    scaleMapBtn_.onClick = configChanged;
    followProjectKeyBtn_.onClick = configChanged;
    customRootCombo_.onChange = configChanged;
    customScaleCombo_.onChange = configChanged;
    whiteKeyMapBtn_.onClick = [this]() {
        if (syncingPerformanceControls_) return;
        if (!scaleMapBtn_.getToggleState()) {
            // Clicking White=Scale while Scale Map is off should activate Scale Map + White-Key Fold immediately
            scaleMapBtn_.setToggleState(true, juce::dontSendNotification);
            whiteKeyMapBtn_.setToggleState(true, juce::dontSendNotification);
        }
        commitPerformanceConfig("Toggle White-Key Scale Map");
    };
    blackKeyModeCombo_.onChange = configChanged;
    chordModeBtn_.onClick = configChanged;
    performanceChordShapeCombo_.onChange = configChanged;
    performanceVoicingCombo_.onChange = configChanged;
    recordExpandedChordsBtn_.onClick = configChanged;
    padChordsBtn_.onClick = [this]() {
        if (syncingPerformanceControls_) return;
        const auto* track = getPerformanceTrack();
        if (track) {
            auto cfg = track->midiPerformance;
            cfg.padChordsEnabled = padChordsBtn_.getToggleState();
            applyPerformanceConfig(cfg, "Toggle Pad Chords");
            padChordsPanel_.setVisible(cfg.padChordsEnabled);
            padChordsPanel_.setConfiguration(cfg);
        }
    };
    performanceStrumSlider_.onDragStart = [this]() {
        performanceGestureActive_ = true;
        if (onBeforeClipEdit) onBeforeClipEdit("Edit MIDI Strum");
    };
    performanceStrumSlider_.onValueChange = configChanged;
    performanceStrumSlider_.onDragEnd = [this]() {
        if (performanceGestureActive_ && onAfterClipEdit) onAfterClipEdit("Edit MIDI Strum");
        performanceGestureActive_ = false;
    };
    performanceHumanizeSlider_.onDragStart = [this]() {
        performanceGestureActive_ = true;
        if (onBeforeClipEdit) onBeforeClipEdit("Edit MIDI Humanize");
    };
    performanceHumanizeSlider_.onValueChange = configChanged;
    performanceHumanizeSlider_.onDragEnd = [this]() {
        if (performanceGestureActive_ && onAfterClipEdit) onAfterClipEdit("Edit MIDI Humanize");
        performanceGestureActive_ = false;
    };

    addAndMakeVisible(padChordsPanel_);
    padChordsPanel_.setVisible(false);
    padChordsPanel_.onConfigurationChanged = [this](const TrackMidiPerformanceConfig& config) {
        applyPerformanceConfig(config, "Edit Pad Chord Settings");
        syncPerformanceControls();
    };
    padChordsPanel_.onPadTriggered = [this](int pad) { triggerPad(pad); };
    padChordsPanel_.onPadReleased = [this](int pad) { releasePad(pad); };

    vScrollBar_.addListener(this);
    hScrollBar_.addListener(this);
    addAndMakeVisible(vScrollBar_);
    addAndMakeVisible(hScrollBar_);

    auto setupQaBtn = [this](juce::TextButton& b, const juce::String& tip, std::function<void()> fn) {
        b.setTooltip(tip);
        b.onClick = std::move(fn);
        addAndMakeVisible(b);
    };
    setupQaBtn(qaQuantizeBtn_, "Quantize notes to grid (Ctrl+Q)", [this]() {
        applyTransform("Quantize", [this](MidiClip& c) {
            PianoRollTransforms::quantizeNotes(c.notes, selectedNoteIds_, getEffectiveGridBeats(), 1.0f);
        });
    });
    setupQaBtn(qaChopBtn_, "Chop selected notes to grid (Ctrl+E)", [this]() { chopSelectedNotesToGrid(); });
    setupQaBtn(qaHumanizeBtn_, "Humanize timing & velocity (Alt+R)", [this]() {
        applyTransform("Humanize", [this](MidiClip& c) {
            PianoRollTransforms::humanizeNotes(c.notes, selectedNoteIds_, 0.03, 0.08f, static_cast<uint32_t>(juce::Time::currentTimeMillis()));
        });
    });
    setupQaBtn(qaLegatoBtn_, "Legato note lengths (Ctrl+L)", [this]() {
        applyTransform("Legato", [this](MidiClip& c) { PianoRollTransforms::legatoNotes(c.notes, selectedNoteIds_); });
    });
    setupQaBtn(qaDoubleBtn_, "Double note speed (2x)", [this]() {
        applyTransform("2x Speed", [this](MidiClip& c) { PianoRollTransforms::scaleNoteTiming(c.notes, selectedNoteIds_, 0.5); });
    });
    setupQaBtn(qaHalveBtn_, "Halve note speed (/2)", [this]() {
        applyTransform("Halve Speed", [this](MidiClip& c) { PianoRollTransforms::scaleNoteTiming(c.notes, selectedNoteIds_, 2.0); });
    });
    setupQaBtn(qaStrumBtn_, "Strum chord notes (Alt+S)", [this]() {
        applyTransform("Strum", [this](MidiClip& c) { PianoRollTransforms::strumNotes(c.notes, selectedNoteIds_, 0.0625, true, 0.12f); });
    });
    setupQaBtn(qaReverseBtn_, "Reverse note order", [this]() {
        applyTransform("Reverse Notes", [this](MidiClip& c) { PianoRollTransforms::flipHorizontal(c.notes, selectedNoteIds_); });
    });
    setupQaBtn(qaOctDownBtn_, "Shift down 1 octave (Shift+Down)", [this]() {
        applyTransform("Octave -1", [this](MidiClip& c) {
            for (auto& n : c.notes) {
                if (selectedNoteIds_.empty() || selectedNoteIds_.count(n.id) > 0) {
                    n.pitch = std::clamp(n.pitch - 12, 0, 127);
                }
            }
        });
    });
    setupQaBtn(qaOctUpBtn_, "Shift up 1 octave (Shift+Up)", [this]() {
        applyTransform("Octave +1", [this](MidiClip& c) {
            for (auto& n : c.notes) {
                if (selectedNoteIds_.empty() || selectedNoteIds_.count(n.id) > 0) {
                    n.pitch = std::clamp(n.pitch + 12, 0, 127);
                }
            }
        });
    });
    setupQaBtn(qaInvertBtn_, "Invert pitch vertically (Alt+Y)", [this]() {
        applyTransform("Invert Pitch", [this](MidiClip& c) {
            PianoRollTransforms::flipVertical(c.notes, selectedNoteIds_, project_.projectKey, scaleLockEnabled_ || scaleMode_ == PianoScaleViewMode::ScaleOnlyKeys);
        });
    });
    setupQaBtn(qaDuplicateBtn_, "Duplicate selected notes (Ctrl+D)", [this]() { duplicateSelectedNotes(); });
    setupQaBtn(qaVelDownBtn_, "Decrease velocity by 10%", [this]() {
        applyTransform("Velocity -10%", [this](MidiClip& c) { PianoRollTransforms::adjustVelocity(c.notes, selectedNoteIds_, -0.10f); });
    });
    setupQaBtn(qaVelUpBtn_, "Increase velocity by 10%", [this]() {
        applyTransform("Velocity +10%", [this](MidiClip& c) { PianoRollTransforms::adjustVelocity(c.notes, selectedNoteIds_, 0.10f); });
    });

    updateToolButtonStates();
    rebuildVisiblePitches();
    syncPerformanceControls();
    startTimerHz(20);
}

PianoRollPanel::~PianoRollPanel() {
    stopTimer();
    vScrollBar_.removeListener(this);
    hScrollBar_.removeListener(this);
}

void PianoRollPanel::setTool(PianoRollTool tool) {
    activeTool_ = tool;
    updateToolButtonStates();
    repaint();
}

void PianoRollPanel::updateToolButtonStates() {
    auto styleTool = [](juce::TextButton& b, bool active) {
        b.setColour(juce::TextButton::buttonColourId, active ? Palette::accentAmber.withAlpha(0.32f) : Palette::cardBg);
        b.setColour(juce::TextButton::textColourOffId, active ? Palette::accentAmber : Palette::textPrimary);
    };
    styleTool(drawBtn_, activeTool_ == PianoRollTool::Draw);
    styleTool(paintBtn_, activeTool_ == PianoRollTool::Paint);
    styleTool(sliceBtn_, activeTool_ == PianoRollTool::Slice);
    styleTool(delBtn_, activeTool_ == PianoRollTool::Delete);
    styleTool(selBtn_, activeTool_ == PianoRollTool::Select);
    styleTool(muteBtn_, activeTool_ == PianoRollTool::Mute);
    styleTool(scrubBtn_, activeTool_ == PianoRollTool::Scrub);
    styleTool(ghostBtn_, ghostChannelsEnabled_);

    auto styleIconBtn = [](IconButton& b) {
        b.setColour(juce::TextButton::buttonColourId, Palette::cardBg);
        b.setColour(juce::TextButton::buttonOnColourId, Palette::accentAmber);
        b.repaint();
    };
    styleIconBtn(slideBtn_);
    styleIconBtn(scaleLockBtn_);
}

double PianoRollPanel::computeAutoGridBeats(double pixelsPerBeat) noexcept {
    if (pixelsPerBeat >= 120.0) return 0.0625; // 1/64
    if (pixelsPerBeat >= 72.0)  return 0.125;  // 1/32
    if (pixelsPerBeat >= 36.0)  return 0.25;   // 1/16
    if (pixelsPerBeat >= 20.0)  return 0.5;    // 1/8
    return 1.0;                                // 1/4
}

double PianoRollPanel::getEffectiveGridBeats() const noexcept {
    return autoGrid_ ? computeAutoGridBeats(pixelsPerBeat_) : manualGridBeats_;
}

void PianoRollPanel::setTargetClip(const std::string& clipId) {
    clipId_ = clipId;
    selectedNoteIds_.clear();
    if (auto* mc = project_.findMidiClipById(clipId_)) {
        titleLabel_.setText("Piano Roll - " + mc->name, juce::dontSendNotification);
        scaleAdherenceBtn_.setToggleState(mc->scaleAdherenceEnabled, juce::dontSendNotification);
    }
    rebuildVisiblePitches();
    updateScrollBars();
    repaint();
    syncPerformanceControls();
}

void PianoRollPanel::setSelectedTrack(const std::string& trackId) {
    selectedTrackId_ = trackId;
    if (const auto* t = project_.findTrackById(trackId); t && t->type == TrackType::Midi) {
        // Keep clipId_ pointing to a clip on this track if possible, or clear if none
        bool clipBelongsToTrack = false;
        for (const auto& c : t->midiClips) {
            if (c.id == clipId_) { clipBelongsToTrack = true; break; }
        }
        if (!clipBelongsToTrack) {
            if (!t->midiClips.empty()) {
                clipId_ = t->midiClips.front().id;
            } else {
                clipId_.clear();
            }
            selectedNoteIds_.clear();
        }
    }
    rebuildVisiblePitches();
    syncPerformanceControls();
    repaint();
}

TrackModel* PianoRollPanel::getPerformanceTrack() noexcept {
    if (!selectedTrackId_.empty()) {
        if (auto* sel = project_.findTrackById(selectedTrackId_); sel && sel->type == TrackType::Midi) {
            return sel;
        }
    }
    for (auto& track : project_.tracks) {
        for (const auto& clip : track.midiClips) if (clip.id == clipId_) return &track;
        for (auto& lane : track.takeLanes)
            for (const auto& clip : lane.midiClips) if (clip.id == clipId_) return &track;
    }
    return nullptr;
}

void PianoRollPanel::syncPerformanceControls() {
    auto* track = getPerformanceTrack();
    const bool enabled = track && track->type == TrackType::Midi;
    const std::array<juce::Component*, 13> performanceControls{
        &scaleMapBtn_, &followProjectKeyBtn_, &customRootCombo_, &customScaleCombo_,
        &whiteKeyMapBtn_, &blackKeyModeCombo_, &chordModeBtn_, &performanceChordShapeCombo_,
        &performanceVoicingCombo_, &padChordsBtn_, &recordExpandedChordsBtn_,
        &performanceStrumSlider_, &performanceHumanizeSlider_};
    for (auto* c : performanceControls)
        c->setEnabled(enabled);
    syncingPerformanceControls_ = true;
    if (enabled) {
        const auto& cfg = track->midiPerformance;
        scaleMapBtn_.setToggleState(cfg.scaleMapEnabled, juce::dontSendNotification);
        followProjectKeyBtn_.setToggleState(cfg.followProjectScale, juce::dontSendNotification);
        followProjectKeyBtn_.setButtonText(cfg.followProjectScale ? "Project Key" : "Custom Key");
        customRootCombo_.setSelectedId(std::clamp(cfg.customRootNote, 0, 11) + 1, juce::dontSendNotification);
        customScaleCombo_.setSelectedId(std::clamp(cfg.customScaleId, 0, 10) + 1, juce::dontSendNotification);
        customRootCombo_.setEnabled(!cfg.followProjectScale);
        customScaleCombo_.setEnabled(!cfg.followProjectScale);
        whiteKeyMapBtn_.setToggleState(cfg.whiteKeysMapToScale, juce::dontSendNotification);
        blackKeyModeCombo_.setSelectedId(static_cast<int>(cfg.blackKeyMode) + 1, juce::dontSendNotification);
        chordModeBtn_.setToggleState(cfg.chordModeEnabled, juce::dontSendNotification);
        performanceChordShapeCombo_.setSelectedId(static_cast<int>(cfg.chordShape) + 1, juce::dontSendNotification);
        performanceVoicingCombo_.setSelectedId(static_cast<int>(cfg.chordVoicing) + 1, juce::dontSendNotification);
        padChordsBtn_.setToggleState(cfg.padChordsEnabled, juce::dontSendNotification);
        recordExpandedChordsBtn_.setToggleState(cfg.recordExpandedChords, juce::dontSendNotification);
        recordExpandedChordsBtn_.setButtonText(cfg.recordExpandedChords ? "Rec: Chord" : "Rec: Note");
        performanceStrumSlider_.setValue(std::clamp(static_cast<double>(cfg.strumMs), 0.0, 40.0), juce::dontSendNotification);
        performanceHumanizeSlider_.setValue(std::clamp(static_cast<double>(cfg.humanizePct), 0.0, 20.0), juce::dontSendNotification);
        padChordsPanel_.setConfiguration(cfg);
        padChordsPanel_.setVisible(cfg.padChordsEnabled);
    } else {
        padChordsPanel_.setVisible(false);
    }
    syncingPerformanceControls_ = false;
}

void PianoRollPanel::applyPerformanceConfig(const TrackMidiPerformanceConfig& config, const char* label) {
    auto* track = getPerformanceTrack();
    if (!track || track->type != TrackType::Midi) return;
    if (!performanceGestureActive_ && onBeforeClipEdit) onBeforeClipEdit(label);
    track->midiPerformance = config;
    if (!performanceGestureActive_ && onAfterClipEdit) onAfterClipEdit(label);
    syncPerformanceControls();
    if (onClipMutated) onClipMutated();
    repaint();
}

void PianoRollPanel::commitPerformanceConfig(const char* label) {
    auto* track = getPerformanceTrack();
    if (!track) return;
    auto cfg = track->midiPerformance;
    cfg.scaleMapEnabled = scaleMapBtn_.getToggleState();
    cfg.followProjectScale = followProjectKeyBtn_.getToggleState();
    cfg.customRootNote = std::clamp(customRootCombo_.getSelectedId() - 1, 0, 11);
    cfg.customScaleId = std::clamp(customScaleCombo_.getSelectedId() - 1, 0, 10);
    cfg.whiteKeysMapToScale = whiteKeyMapBtn_.getToggleState();
    cfg.blackKeyMode = static_cast<BlackKeyMode>(std::clamp(blackKeyModeCombo_.getSelectedId() - 1, 0, 2));
    cfg.chordModeEnabled = chordModeBtn_.getToggleState();
    cfg.chordShape = static_cast<ChordShape>(std::clamp(performanceChordShapeCombo_.getSelectedId() - 1, 0, 5));
    cfg.chordVoicing = static_cast<ChordVoicing>(std::clamp(performanceVoicingCombo_.getSelectedId() - 1, 0, 4));
    cfg.padChordsEnabled = padChordsBtn_.getToggleState();
    cfg.strumMs = static_cast<float>(std::clamp(performanceStrumSlider_.getValue(), 0.0, 40.0));
    cfg.humanizePct = static_cast<float>(std::clamp(performanceHumanizeSlider_.getValue(), 0.0, 20.0));
    cfg.recordExpandedChords = recordExpandedChordsBtn_.getToggleState();
    applyPerformanceConfig(cfg, label);
}

void PianoRollPanel::triggerPad(int padIndex) {
    if (heldPadNoteCount_ > 0) releasePad(heldPadIndex_);
    auto* track = getPerformanceTrack();
    if (!track || !track->midiPerformance.padChordsEnabled || !audioEngine_) return;
    const auto chord = MidiScaleChordProcessor::resolvePadChord(padIndex, track->midiPerformance, project_.projectKey);
    if (chord.count <= 0) return;
    const float baseVelocity = 0.85f;
    const float humanize = std::clamp(track->midiPerformance.humanizePct, 0.0f, 20.0f) * 0.01f;
    const float centered = (static_cast<float>((padIndex * 37 + 13) % 17) / 8.0f) - 1.0f;
    const float velocity = std::clamp(baseVelocity + centered * humanize, 0.05f, 1.0f);
    heldPadTrackId_ = track->id;
    heldPadIndex_ = padIndex;
    heldPadNoteCount_ = std::min(chord.count, static_cast<int>(heldPadNotes_.size()));
    for (int i = 0; i < heldPadNoteCount_; ++i)
        heldPadNotes_[static_cast<size_t>(i)] = chord.notes[static_cast<size_t>(i)];
    audioEngine_->triggerPadNotes(heldPadTrackId_, heldPadNotes_.data(), heldPadNoteCount_, velocity);
}

void PianoRollPanel::releasePad(int padIndex) {
    if (!audioEngine_ || heldPadNoteCount_ <= 0 || padIndex != heldPadIndex_) return;
    audioEngine_->releasePadNotes(heldPadTrackId_, heldPadNotes_.data(), heldPadNoteCount_);
    heldPadNoteCount_ = 0;
    heldPadIndex_ = -1;
    heldPadTrackId_.clear();
}

void PianoRollPanel::setScaleViewMode(PianoScaleViewMode mode) {
    scaleMode_ = mode;
    rebuildVisiblePitches();
    updateScrollBars();
    repaint();
}

void PianoRollPanel::rebuildVisiblePitches() {
    visiblePitches_.clear();
    KeySignature key = project_.projectKey;
    if (const auto* track = getPerformanceTrack(); track && track->midiPerformance.scaleMapEnabled &&
        !track->midiPerformance.followProjectScale) {
        key.root = static_cast<PitchClass>(std::clamp(track->midiPerformance.customRootNote, 0, 11));
        key.scale = static_cast<ScaleType>(std::clamp(track->midiPerformance.customScaleId, 0, 10));
    }
    for (int p = 127; p >= 0; --p) {
        if (scaleMode_ == PianoScaleViewMode::ScaleOnlyKeys &&
            !ScaleEngine::isMidiNoteInScale(p, key)) {
            continue;
        }
        visiblePitches_.push_back(p);
    }
    auto it = std::find(visiblePitches_.begin(), visiblePitches_.end(), 60);
    if (it != visiblePitches_.end()) {
        const double idx = static_cast<double>(std::distance(visiblePitches_.begin(), it));
        scrollYRows_ = std::max(0.0, idx - 6.0);
    }
}

void PianoRollPanel::updateScrollBars() {
    const int gridH = std::max(1, getHeight() - kToolbarHeight - kControlLaneHeight - kScrollBarSize);
    const double visibleRows = static_cast<double>(gridH) / rowHeightPx_;
    const double totalRows = static_cast<double>(visiblePitches_.size());
    scrollYRows_ = std::clamp(scrollYRows_, 0.0, std::max(0.0, totalRows - visibleRows));
    vScrollBar_.setRangeLimits(0.0, std::max(1.0, totalRows));
    vScrollBar_.setCurrentRange(scrollYRows_, visibleRows, juce::dontSendNotification);

    const int gridW = std::max(1, getWidth() - getGridLeftX() - kScrollBarSize);
    const double visibleBeats = static_cast<double>(gridW) / pixelsPerBeat_;
    const double totalBeats = 64.0;
    scrollXBeats_ = std::clamp(scrollXBeats_, 0.0, std::max(0.0, totalBeats - visibleBeats));
    hScrollBar_.setRangeLimits(0.0, totalBeats);
    hScrollBar_.setCurrentRange(scrollXBeats_, visibleBeats, juce::dontSendNotification);
}

void PianoRollPanel::scrollBarMoved(juce::ScrollBar* bar, double newRangeStart) {
    if (bar == &vScrollBar_) scrollYRows_ = newRangeStart;
    else if (bar == &hScrollBar_) scrollXBeats_ = newRangeStart;
    repaint();
}

void PianoRollPanel::timerCallback() {
    syncPerformanceControls();
    if (audioEngine_ && audioEngine_->getTransport().isPlaying()) {
        repaint();
    }
}

int PianoRollPanel::yToVisualRow(int y) const noexcept {
    if (visiblePitches_.empty()) return 0;
    const double rowFloat = scrollYRows_ + static_cast<double>(y - kToolbarHeight) / rowHeightPx_;
    return std::clamp(static_cast<int>(std::floor(rowFloat)), 0, static_cast<int>(visiblePitches_.size()) - 1);
}

int PianoRollPanel::yToPitch(int y) const {
    if (visiblePitches_.empty()) return 60;
    return visiblePitches_[static_cast<size_t>(yToVisualRow(y))];
}

int PianoRollPanel::stepPitchByMode(int pitch, int steps) const noexcept {
    const bool scaleAware = (scaleMode_ == PianoScaleViewMode::ScaleOnlyKeys) || scaleLockEnabled_;
    return PianoRollTransforms::stepPitchScaleAware(pitch, steps, project_.projectKey, scaleAware);
}

int PianoRollPanel::pitchToY(int pitch) const {
    auto it = std::find(visiblePitches_.begin(), visiblePitches_.end(), pitch);
    if (it == visiblePitches_.end()) return -1000;
    const double row = static_cast<double>(std::distance(visiblePitches_.begin(), it));
    return kToolbarHeight + static_cast<int>(std::round((row - scrollYRows_) * rowHeightPx_));
}

double PianoRollPanel::xToBeat(int x) const {
    return std::max(0.0, scrollXBeats_ + static_cast<double>(x - getGridLeftX()) / pixelsPerBeat_);
}

int PianoRollPanel::beatToX(double beat) const {
    return getGridLeftX() + static_cast<int>(std::round((beat - scrollXBeats_) * pixelsPerBeat_));
}

double PianoRollPanel::snapBeat(double beat, bool bypassSnap) const {
    if (bypassSnap) return std::max(0.0, beat);
    const double g = getEffectiveGridBeats();
    return std::max(0.0, std::floor(beat / g) * g);
}

int PianoRollPanel::constrainPitchIfLocked(int pitch) const {
    pitch = std::clamp(pitch, 0, 127);
    if (scaleLockEnabled_) {
        return ScaleEngine::snapMidiNoteToScale(pitch, project_.projectKey);
    }
    return pitch;
}

void PianoRollPanel::propagateAllSourceSync(const MidiClip& sourceClip) {
    if (editScope_ != EditScope::AllClipsUsingSource || sourceClip.sourceId.empty()) return;
    for (auto& t : project_.tracks) {
        for (auto& other : t.midiClips) {
            if (other.id != sourceClip.id && other.sourceId == sourceClip.sourceId) {
                other.notes = sourceClip.notes;
                other.ccEvents = sourceClip.ccEvents;
                other.swingPercent = sourceClip.swingPercent;
                other.grooveId = sourceClip.grooveId;
            }
        }
    }
}

bool PianoRollPanel::isMidiCcLane() const noexcept {
    return laneProperty_ == ControlLaneProperty::ModWheel_CC1 ||
           laneProperty_ == ControlLaneProperty::Expression_CC11 ||
           laneProperty_ == ControlLaneProperty::Sustain_CC64 ||
           laneProperty_ == ControlLaneProperty::PitchBend;
}

int PianoRollPanel::getActiveCcController() const noexcept {
    switch (laneProperty_) {
        case ControlLaneProperty::ModWheel_CC1:    return 1;
        case ControlLaneProperty::Expression_CC11: return 11;
        case ControlLaneProperty::Sustain_CC64:    return 64;
        case ControlLaneProperty::PitchBend:       return 128;
        default:                                   return -1;
    }
}

void PianoRollPanel::applyTransform(const std::string& label, const std::function<void(MidiClip&)>& fn) {
    auto* mc = project_.findMidiClipById(clipId_);
    if (!mc) return;
    if (onBeforeClipEdit) onBeforeClipEdit(label);
    fn(*mc);
    propagateAllSourceSync(*mc);
    if (onAfterClipEdit) onAfterClipEdit(label);
    repaint();
    if (onClipMutated) onClipMutated();
}

void PianoRollPanel::showToolsMenu() {
    juce::PopupMenu menu;
    menu.addItem(1, "Quick Chop (Grid)  Ctrl+U");
    menu.addItem(2, "Chop 1/16");
    menu.addItem(3, "Chop 1/32 (Trap Roll)");
    menu.addItem(4, "Chop 1/64 (Fast Roll)");
    menu.addSeparator();
    menu.addItem(5, "Strum Chords  Alt+S");
    menu.addItem(6, "Arpeggiate Up  Alt+A");
    menu.addItem(7, "Arpeggiate Down");
    menu.addItem(8, "Arpeggiate Up-Down");
    menu.addItem(9, "Flam Grace Notes  Alt+F");
    menu.addItem(10, "Quick Legato  Ctrl+L");
    menu.addSeparator();
    menu.addItem(11, "Flip Horizontal (Retrograde)");
    menu.addItem(12, "Flip Vertical (Inversion)  Alt+Y");
    menu.addItem(13, "Humanize Timing & Vel  Alt+R");
    menu.addItem(14, "Quantize to Grid  Ctrl+Q");
    menu.addItem(15, "Quantize with Active Groove");
    menu.addSeparator();
    menu.addItem(16, "Trap Roll 4x (Velocity Ramp)");
    menu.addItem(17, "Trap Roll 6x (Triplet Pitch Drop)");

    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(toolsBtn_), [this](int res) {
        switch (res) {
            case 1: applyTransform("Quick Chop", [this](MidiClip& mc) { PianoRollTransforms::chopNotes(mc.notes, selectedNoteIds_, getEffectiveGridBeats()); }); break;
            case 2: applyTransform("Chop 1/16", [this](MidiClip& mc) { PianoRollTransforms::chopNotes(mc.notes, selectedNoteIds_, 0.25); }); break;
            case 3: applyTransform("Chop 1/32", [this](MidiClip& mc) { PianoRollTransforms::chopNotes(mc.notes, selectedNoteIds_, 0.125); }); break;
            case 4: applyTransform("Chop 1/64", [this](MidiClip& mc) { PianoRollTransforms::chopNotes(mc.notes, selectedNoteIds_, 0.0625); }); break;
            case 5: applyTransform("Strum", [this](MidiClip& mc) { PianoRollTransforms::strumNotes(mc.notes, selectedNoteIds_, 0.0625, true, 0.12f); }); break;
            case 6: applyTransform("Arp Up", [this](MidiClip& mc) { PianoRollTransforms::arpeggiateNotes(mc.notes, selectedNoteIds_, getEffectiveGridBeats(), ArpDirection::Up, 1); }); break;
            case 7: applyTransform("Arp Down", [this](MidiClip& mc) { PianoRollTransforms::arpeggiateNotes(mc.notes, selectedNoteIds_, getEffectiveGridBeats(), ArpDirection::Down, 1); }); break;
            case 8: applyTransform("Arp Up-Down", [this](MidiClip& mc) { PianoRollTransforms::arpeggiateNotes(mc.notes, selectedNoteIds_, getEffectiveGridBeats(), ArpDirection::UpDown, 2); }); break;
            case 9: applyTransform("Flam", [this](MidiClip& mc) { PianoRollTransforms::flamNotes(mc.notes, selectedNoteIds_, 0.0625, 0.65f); }); break;
            case 10: applyTransform("Legato", [this](MidiClip& mc) { PianoRollTransforms::legatoNotes(mc.notes, selectedNoteIds_); }); break;
            case 11: applyTransform("Flip Horizontal", [this](MidiClip& mc) { PianoRollTransforms::flipHorizontal(mc.notes, selectedNoteIds_); }); break;
            case 12: applyTransform("Flip Vertical", [this](MidiClip& mc) { PianoRollTransforms::flipVertical(mc.notes, selectedNoteIds_, project_.projectKey, scaleLockEnabled_); }); break;
            case 13: applyTransform("Humanize", [this](MidiClip& mc) { PianoRollTransforms::humanizeNotes(mc.notes, selectedNoteIds_, 0.03, 0.08f, static_cast<uint32_t>(juce::Time::currentTimeMillis())); }); break;
            case 16: applyTransform("Trap Roll 4x", [this](MidiClip& mc) { PianoRollTransforms::generateTrapRoll(mc.notes, selectedNoteIds_, 4, 0.42f, 1.0f, 0); }); break;
            case 17: applyTransform("Trap Roll 6x Drop", [this](MidiClip& mc) { PianoRollTransforms::generateTrapRoll(mc.notes, selectedNoteIds_, 6, 0.95f, 0.48f, -1); }); break;
            case 14: applyTransform("Quantize", [this](MidiClip& mc) { PianoRollTransforms::quantizeNotes(mc.notes, selectedNoteIds_, getEffectiveGridBeats(), 1.0f); }); break;
            case 15: applyTransform("Quantize with Groove", [this](MidiClip& mc) {
                PianoRollTransforms::quantizeNotes(mc.notes, selectedNoteIds_, getEffectiveGridBeats(), 1.0f);
                for (auto& n : mc.notes) {
                    if (selectedNoteIds_.empty() || selectedNoteIds_.count(n.id) > 0) {
                        n.startBeat = GroovePool::applyGrooveToBeat(n.startBeat, mc.swingPercent, mc.grooveId);
                    }
                }
            }); break;
            default: break;
        }
    });
}

std::vector<int> PianoRollPanel::resolveChordPitches(int rootPitch, ChordStampType type) const {
    if (scaleLockEnabled_) {
        return PianoRollTransforms::getDiatonicChordPitches(rootPitch, type, project_.projectKey);
    }
    const auto intervals = PianoRollTransforms::getChordIntervals(type);
    std::vector<int> pitches;
    pitches.reserve(intervals.size());
    for (int iv : intervals) {
        pitches.push_back(std::clamp(rootPitch + iv, 0, 127));
    }
    return pitches;
}

void PianoRollPanel::toggleSlideOnSelectedNotes() {
    if (selectedNoteIds_.empty()) return;
    applyTransform("Toggle Slide", [this](MidiClip& c) {
        bool anyNonSlide = false;
        for (const auto& n : c.notes) {
            if (selectedNoteIds_.count(n.id) > 0 && !n.slide) {
                anyNonSlide = true;
                break;
            }
        }
        const bool newSlide = anyNonSlide;
        for (auto& n : c.notes) {
            if (selectedNoteIds_.count(n.id) > 0) {
                n.slide = newSlide;
            }
        }
    });
}

void PianoRollPanel::showGridContextMenu(juce::Point<int> screenPos, double beat, int pitch,
                                         const std::string& clickedNoteId,
                                         juce::Rectangle<int> noteScreenBounds) {
    juce::PopupMenu menu;
    if (!clickedNoteId.empty()) {
        menu.addItem(6, "Toggle Slide (Alt+S)");
        menu.addItem(7, "Note Properties... (Alt+DblClick)");
        menu.addSeparator();
    }
    menu.addItem(1, "Paste Notes  Ctrl+V", !noteClipboard_.empty());
    menu.addItem(2, "Select All  Ctrl+A");
    menu.addSeparator();

    juce::PopupMenu chordSub;
    chordSub.addItem(101, "Major");
    chordSub.addItem(102, "Minor");
    chordSub.addItem(103, "Maj7");
    chordSub.addItem(104, "Min7");
    chordSub.addItem(105, "Dom7");
    chordSub.addItem(106, "Sus2");
    chordSub.addItem(107, "Sus4");
    chordSub.addItem(108, "Dim");
    chordSub.addItem(109, "Aug");
    menu.addSubMenu("Insert Chord Here", chordSub);

    juce::PopupMenu toolsSub;
    toolsSub.addItem(201, "Quick Chop (Grid)  Ctrl+U");
    toolsSub.addItem(202, "Roll 1/32 (Trap Roll)");
    toolsSub.addItem(210, "Roll 1/64");
    toolsSub.addItem(211, "Roll 1/16T (Triplet)");
    toolsSub.addItem(203, "Strum");
    toolsSub.addItem(204, "Arpeggiate  Alt+A");
    toolsSub.addItem(205, "Flam  Alt+F");
    toolsSub.addItem(206, "Legato  Ctrl+L");
    toolsSub.addItem(207, "Flip Vertical  Alt+Y");
    toolsSub.addItem(208, "Humanize  Alt+R");
    toolsSub.addItem(209, "Quantize  Ctrl+Q");
    menu.addSubMenu("Chop / Roll & Tools", toolsSub);

    juce::PopupMenu transposeSub;
    transposeSub.addItem(301, "+1 Semitone");
    transposeSub.addItem(302, "-1 Semitone");
    transposeSub.addItem(303, "+12 Octave Up");
    transposeSub.addItem(304, "-12 Octave Down");
    transposeSub.addItem(305, "Snap Selected to Scale");
    menu.addSubMenu("Transpose", transposeSub);

    juce::PopupMenu velSub;
    velSub.addItem(401, "Velocity: Soft (50%)");
    velSub.addItem(402, "Velocity: Medium (75%)");
    velSub.addItem(403, "Velocity: Hard (95%)");
    velSub.addItem(404, "Velocity: Max (100%)");
    velSub.addItem(405, "Velocity +10%");
    velSub.addItem(406, "Velocity -10%");
    menu.addSubMenu("Velocity", velSub);

    menu.addSeparator();
    menu.addItem(3, "Ghost Channels", true, ghostChannelsEnabled_);
    menu.addItem(4, "Scale Lock", true, scaleLockEnabled_);
    menu.addSeparator();
    menu.addItem(5, "Delete Selected Notes  Del", !selectedNoteIds_.empty());

    menu.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea({ screenPos.x, screenPos.y, 1, 1 }),
                       [this, beat, pitch, clickedNoteId, noteScreenBounds](int res) {
        if (res == 6) {
            toggleSlideOnSelectedNotes();
        } else if (res == 7 && !clickedNoteId.empty()) {
            showNotePropertiesCallout(clickedNoteId, noteScreenBounds);
        } else if (res == 1) {
            applyTransform("Paste Notes", [this, beat](MidiClip& mc) {
                if (noteClipboard_.empty()) return;
                double minB = noteClipboard_.front().startBeat;
                for (const auto& n : noteClipboard_) minB = std::min(minB, n.startBeat);
                const double dest = snapBeat(beat);
                selectedNoteIds_.clear();
                for (auto n : noteClipboard_) {
                    n.id = ProjectModel::generateId("n");
                    n.startBeat = std::max(0.0, dest + (n.startBeat - minB));
                    selectedNoteIds_.insert(n.id);
                    mc.notes.push_back(std::move(n));
                }
            });
        } else if (res == 2) {
            if (auto* mc = project_.findMidiClipById(clipId_)) {
                selectedNoteIds_.clear();
                for (const auto& n : mc->notes) selectedNoteIds_.insert(n.id);
                repaint();
            }
        } else if (res == 3) {
            ghostChannelsEnabled_ = !ghostChannelsEnabled_;
            ghostBtn_.setToggleState(ghostChannelsEnabled_, juce::dontSendNotification);
            updateToolButtonStates();
            repaint();
        } else if (res == 4) {
            scaleLockEnabled_ = !scaleLockEnabled_;
            scaleLockBtn_.setToggleState(scaleLockEnabled_, juce::dontSendNotification);
            updateToolButtonStates();
        } else if (res >= 101 && res <= 109) {
            const auto ctype = static_cast<ChordStampType>(res - 100);
            const auto pitches = resolveChordPitches(pitch, ctype);
            applyTransform("Insert Chord", [this, beat, &pitches](MidiClip& mc) {
                const double start = snapBeat(beat);
                selectedNoteIds_.clear();
                for (int p : pitches) {
                    MidiNote n;
                    n.id = ProjectModel::generateId("n");
                    n.pitch = std::clamp(p, 0, 127);
                    n.startBeat = start;
                    n.lengthBeats = std::max(getEffectiveGridBeats(), lastNoteLengthBeats_);
                    n.velocity = 0.85f;
                    n.slide = slideDrawMode_;
                    selectedNoteIds_.insert(n.id);
                    mc.notes.push_back(std::move(n));
                }
            });
        } else if (res == 201) {
            applyTransform("Quick Chop", [this](MidiClip& mc) { PianoRollTransforms::chopNotes(mc.notes, selectedNoteIds_, getEffectiveGridBeats()); });
        } else if (res == 202) {
            applyTransform("Chop 1/32", [this](MidiClip& mc) { PianoRollTransforms::chopNotes(mc.notes, selectedNoteIds_, 0.125); });
        } else if (res == 203) {
            applyTransform("Strum", [this](MidiClip& mc) { PianoRollTransforms::strumNotes(mc.notes, selectedNoteIds_, 0.0625, true, 0.12f); });
        } else if (res == 204) {
            applyTransform("Arpeggiate", [this](MidiClip& mc) { PianoRollTransforms::arpeggiateNotes(mc.notes, selectedNoteIds_, getEffectiveGridBeats(), ArpDirection::Up, 1); });
        } else if (res == 205) {
            applyTransform("Flam", [this](MidiClip& mc) { PianoRollTransforms::flamNotes(mc.notes, selectedNoteIds_, 0.0625, 0.65f); });
        } else if (res == 206) {
            applyTransform("Legato", [this](MidiClip& mc) { PianoRollTransforms::legatoNotes(mc.notes, selectedNoteIds_); });
        } else if (res == 207) {
            applyTransform("Flip Vertical", [this](MidiClip& mc) { PianoRollTransforms::flipVertical(mc.notes, selectedNoteIds_, project_.projectKey, scaleLockEnabled_); });
        } else if (res == 208) {
            applyTransform("Humanize", [this](MidiClip& mc) { PianoRollTransforms::humanizeNotes(mc.notes, selectedNoteIds_, 0.03, 0.08f, static_cast<uint32_t>(juce::Time::currentTimeMillis())); });
        } else if (res == 209) {
            applyTransform("Quantize", [this](MidiClip& mc) { PianoRollTransforms::quantizeNotes(mc.notes, selectedNoteIds_, getEffectiveGridBeats(), 1.0f); });
        } else if (res == 210) {
            applyTransform("Roll 1/64", [this](MidiClip& mc) { PianoRollTransforms::chopNotes(mc.notes, selectedNoteIds_, 0.0625); });
        } else if (res == 211) {
            applyTransform("Roll 1/16T", [this](MidiClip& mc) { PianoRollTransforms::chopNotes(mc.notes, selectedNoteIds_, 1.0 / 6.0); });
        } else if (res >= 301 && res <= 305) {
            const int delta = (res == 301) ? 1 : (res == 302) ? -1 : (res == 303) ? 12 : (res == 304) ? -12 : 0;
            applyTransform("Transpose Notes", [this, res, delta](MidiClip& mc) {
                for (auto& n : mc.notes) {
                    if (!selectedNoteIds_.empty() && selectedNoteIds_.count(n.id) == 0) continue;
                    if (res == 305) {
                        n.pitch = ScaleEngine::snapMidiNoteToScale(n.pitch, project_.projectKey);
                    } else {
                        n.pitch = std::clamp(n.pitch + delta, 0, 127);
                    }
                }
            });
        } else if (res >= 401 && res <= 406) {
            applyTransform("Edit Velocity", [this, res](MidiClip& mc) {
                for (auto& n : mc.notes) {
                    if (!selectedNoteIds_.empty() && selectedNoteIds_.count(n.id) == 0) continue;
                    if (res == 401) n.velocity = 0.50f;
                    else if (res == 402) n.velocity = 0.75f;
                    else if (res == 403) n.velocity = 0.95f;
                    else if (res == 404) n.velocity = 1.00f;
                    else if (res == 405) n.velocity = std::min(1.0f, n.velocity + 0.10f);
                    else if (res == 406) n.velocity = std::max(0.05f, n.velocity - 0.10f);
                }
            });
        } else if (res == 5) {
            applyTransform("Delete Notes", [this](MidiClip& mc) {
                mc.notes.erase(std::remove_if(mc.notes.begin(), mc.notes.end(),
                    [this](const MidiNote& n) { return selectedNoteIds_.count(n.id) > 0; }), mc.notes.end());
                selectedNoteIds_.clear();
            });
        }
    });
}

void PianoRollPanel::showNotePropertiesCallout(const std::string& noteId, juce::Rectangle<int> screenAnchor) {
    auto* mc = project_.findMidiClipById(clipId_);
    if (!mc) return;
    const MidiNote* target = nullptr;
    for (const auto& n : mc->notes) {
        if (n.id == noteId) {
            target = &n;
            break;
        }
    }
    if (!target) return;

    auto content = std::make_unique<NotePropertiesCallout>(*target, [this, noteId](const MidiNote& updated) {
        applyTransform("Edit Note Properties", [&noteId, &updated](MidiClip& clip) {
            for (auto& n : clip.notes) {
                if (n.id == noteId) {
                    n.velocity = updated.velocity;
                    n.pan = updated.pan;
                    n.finePitchSemitones = updated.finePitchSemitones;
                    n.slide = updated.slide;
                    n.muted = updated.muted;
                    break;
                }
            }
        });
    });
    juce::CallOutBox::launchAsynchronously(std::move(content), screenAnchor, nullptr);
}

void PianoRollPanel::paint(juce::Graphics& g) {
    g.fillAll(Palette::canvasBg);

    // Toolbar
    g.setColour(Palette::panelBg);
    g.fillRect(0, 0, getWidth(), kToolbarHeight);
    g.setColour(Palette::border);
    g.drawLine(0.0f, static_cast<float>(kToolbarHeight), static_cast<float>(getWidth()), static_cast<float>(kToolbarHeight));

    const int gridTop = kToolbarHeight;
    const int gridLeft = getGridLeftX();
    const int velTop = getHeight() - kControlLaneHeight - kScrollBarSize;
    const int gridRight = getWidth() - kScrollBarSize;

    // Ableton-style Left Quick-Actions sidebar background & section headers
    g.setColour(Palette::panelBg);
    g.fillRect(0, gridTop, kQuickPanelWidth, std::max(1, velTop - gridTop));
    g.setColour(Palette::border);
    g.drawVerticalLine(kQuickPanelWidth - 1, static_cast<float>(gridTop), static_cast<float>(velTop));
    g.setColour(Palette::textMuted);
    g.setFont(juce::FontOptions(9.5f, juce::Font::bold));
    g.drawText("TRANSFORM", 6, gridTop + 4, kQuickPanelWidth - 12, 12, juce::Justification::centredLeft);
    g.drawText("PITCH / VEL", 6, gridTop + 104, kQuickPanelWidth - 12, 12, juce::Justification::centredLeft);

    auto* activeClip = project_.findMidiClipById(clipId_);
    KeySignature notePaintKey = project_.projectKey;
    if (const auto* perfTrack = getPerformanceTrack(); perfTrack && perfTrack->midiPerformance.scaleMapEnabled) {
        const auto& cfg = perfTrack->midiPerformance;
        if (!cfg.followProjectScale) {
            notePaintKey.root = static_cast<PitchClass>(std::clamp(cfg.customRootNote, 0, 11));
            notePaintKey.scale = static_cast<ScaleType>(std::clamp(cfg.customScaleId, 0, 10));
        }
    }

    {
        juce::Graphics::ScopedSaveState ss(g);
        g.reduceClipRegion(kQuickPanelWidth, gridTop, gridRight - kQuickPanelWidth, std::max(1, velTop - gridTop));

        // Rows + Keyboard
        for (size_t i = 0; i < visiblePitches_.size(); ++i) {
            const float y = static_cast<float>(gridTop) + static_cast<float>((static_cast<double>(i) - scrollYRows_) * rowHeightPx_);
            if (y + rowHeightPx_ < gridTop || y > velTop) continue;

            const int pitch = visiblePitches_[i];
            const bool inScale = ScaleEngine::isMidiNoteInScale(pitch, notePaintKey);
            const int pc = pitch % 12;
            const bool isBlack = (pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10);
            const bool isRoot = (pc == static_cast<int>(notePaintKey.root));

            juce::Colour rowCol = isBlack ? juce::Colour(0xff12151A) : juce::Colour(0xff1D2229);
            if (scaleMode_ == PianoScaleViewMode::HighlightScale) {
                if (inScale) {
                    if (isRoot) {
                        rowCol = juce::Colour(0xff2B3F46);
                    } else {
                        rowCol = isBlack ? juce::Colour(0xff222F36) : juce::Colour(0xff28373F);
                    }
                } else {
                    rowCol = isBlack ? juce::Colour(0xff0E1014) : juce::Colour(0xff14171C);
                }
            }
            g.setColour(rowCol);
            g.fillRect(static_cast<float>(gridLeft), y, static_cast<float>(gridRight - gridLeft), static_cast<float>(rowHeightPx_));
            g.setColour(pc == 0 ? Palette::border.withAlpha(0.55f) : Palette::border.withAlpha(0.32f));
            g.drawHorizontalLine(static_cast<int>(y), static_cast<float>(gridLeft), static_cast<float>(gridRight));

            // Piano key
            juce::Colour keyCol = isBlack ? juce::Colour(0xff121417) : juce::Colour(0xffD4D8DF);
            if (scaleMode_ == PianoScaleViewMode::HighlightScale) {
                if (isBlack) keyCol = inScale ? juce::Colour(0xff233138) : juce::Colour(0xff0C0E12);
                else         keyCol = inScale ? juce::Colour(0xffE2E7EE) : juce::Colour(0xff9CA3AE);
            }
            g.setColour(keyCol);
            g.fillRect(static_cast<float>(kQuickPanelWidth), y, static_cast<float>(kKeyboardWidth - 1), static_cast<float>(rowHeightPx_) - 0.5f);
            if (scaleMode_ != PianoScaleViewMode::AllKeys && inScale) {
                g.setColour(isRoot ? Palette::accentAmber : Palette::accentTeal);
                g.fillRect(static_cast<float>(gridLeft - 5), y + 1.0f, 3.0f, std::max(2.0f, static_cast<float>(rowHeightPx_) - 2.0f));
            }
            if (rowHeightPx_ >= 10.0 || pc == 0) {
                const juce::String keyName = juce::String(ScaleEngine::pitchClassToString(static_cast<PitchClass>(pc))) + juce::String(pitch / 12 - 1);
                g.setColour(isBlack ? juce::Colour(0xffCBD2DC) : juce::Colour(0xff181B20));
                g.setFont(juce::FontOptions(rowHeightPx_ >= 13.0 ? 9.5f : 8.0f, (pc == 0 || isRoot) ? juce::Font::bold : juce::Font::plain));
                g.drawText(keyName, kQuickPanelWidth + 2, static_cast<int>(y), kKeyboardWidth - 8, static_cast<int>(rowHeightPx_), juce::Justification::centredRight, false);
            }
        }

        // Subdivision & beat grid lines
        const double gridStep = getEffectiveGridBeats();
        const double startBeat = std::floor(scrollXBeats_ / gridStep) * gridStep;
        for (double b = startBeat; b <= 64.0; b += gridStep) {
            const int x = beatToX(b);
            if (x > gridRight) break;
            if (x < gridLeft) continue;
            const bool isBar = std::abs(std::fmod(b, 4.0)) < 1e-4;
            const bool isBeat = std::abs(std::fmod(b, 1.0)) < 1e-4;
            g.setColour(isBar ? Palette::border.brighter(0.25f) : (isBeat ? Palette::border.withAlpha(0.65f) : Palette::border.withAlpha(0.24f)));
            g.drawVerticalLine(x, static_cast<float>(gridTop), static_cast<float>(velTop));
        }

        // Ghost Channels (other MIDI tracks' overlapping clips)
        if (ghostChannelsEnabled_ && activeClip) {
            for (const auto& t : project_.tracks) {
                if (t.type != TrackType::Midi) continue;
                for (const auto& otherMc : t.midiClips) {
                    if (otherMc.id == activeClip->id) continue;
                    const double relOffset = otherMc.startBeat - activeClip->startBeat;
                    for (const auto& gn : otherMc.notes) {
                        const double beatInActive = relOffset + gn.startBeat;
                        if (beatInActive + gn.lengthBeats < 0.0 || beatInActive > activeClip->lengthBeats + 32.0) continue;
                        const int gy = pitchToY(gn.pitch);
                        if (gy + rowHeightPx_ < gridTop || gy > velTop) continue;
                        const int gx = beatToX(beatInActive);
                        const int gw = std::max(5, static_cast<int>(gn.lengthBeats * pixelsPerBeat_));
                        if (gx + gw < gridLeft || gx > gridRight) continue;

                        g.setColour(Palette::textMuted.withAlpha(0.22f));
                        g.fillRoundedRectangle(static_cast<float>(gx), static_cast<float>(gy + 2),
                                               static_cast<float>(gw), std::max(2.0f, static_cast<float>(rowHeightPx_) - 4.0f), 2.0f);
                        g.setColour(Palette::textMuted.withAlpha(0.35f));
                        g.drawRoundedRectangle(static_cast<float>(gx), static_cast<float>(gy + 2),
                                               static_cast<float>(gw), std::max(2.0f, static_cast<float>(rowHeightPx_) - 4.0f), 2.0f, 1.0f);
                    }
                }
            }
        }

        // Active clip notes
        if (activeClip) {
            for (const auto& n : activeClip->notes) {
                const int y = pitchToY(n.pitch);
                if (y + rowHeightPx_ < gridTop || y > velTop) continue;
                const int x = beatToX(n.startBeat);
                const int w = std::max(6, static_cast<int>(n.lengthBeats * pixelsPerBeat_));
                if (x + w < gridLeft || x > gridRight) continue;
                const bool isSel = selectedNoteIds_.count(n.id) > 0;

                juce::Colour fillCol = n.muted ? Palette::cardBg
                                               : (isSel ? Palette::accentAmber
                                                        : (n.slide ? Palette::accentTeal.interpolatedWith(juce::Colour(0xff9B6DFF), 0.38f)
                                                                   : Palette::accentTeal));
                if (!n.muted) {
                    fillCol = fillCol.withAlpha(0.55f + 0.45f * std::clamp(n.velocity, 0.0f, 1.0f));
                }

                const float nh = std::max(3.0f, static_cast<float>(rowHeightPx_) - 2.0f);
                g.setColour(fillCol);
                g.fillRoundedRectangle(static_cast<float>(x), static_cast<float>(y + 1), static_cast<float>(w), nh, 2.0f);
                g.setColour(n.muted ? Palette::textMuted.withAlpha(0.5f)
                                    : (n.slide ? juce::Colour(0xffC4B5FD).withAlpha(0.85f)
                                               : Palette::textPrimary.withAlpha(0.75f)));
                g.drawRoundedRectangle(static_cast<float>(x), static_cast<float>(y + 1), static_cast<float>(w), nh, 2.0f, 1.0f);

                // FL Studio right-pointing Slide triangle glyph inside the note bar
                if (n.slide && w >= 8) {
                    const float ts = std::clamp(nh - 4.0f, 4.0f, 9.0f);
                    const float tx = static_cast<float>(x + w) - ts - 3.0f;
                    const float ty = static_cast<float>(y + 1) + (nh - ts) * 0.5f;
                    juce::Path tri;
                    tri.addTriangle(tx, ty, tx + ts, ty + ts * 0.5f, tx, ty + ts);
                    g.setColour(isSel ? Palette::recessedBg : Palette::textPrimary);
                    g.fillPath(tri);
                }
            }
        }

        // Playhead inside Piano Roll
        if (audioEngine_ && activeClip) {
            const double relBeat = audioEngine_->getTransport().getPlayheadBeats() - activeClip->startBeat;
            if (relBeat >= 0.0 && relBeat <= activeClip->lengthBeats) {
                const int px = beatToX(relBeat);
                if (px >= gridLeft && px <= gridRight) {
                    g.setColour(Palette::textPrimary);
                    g.drawVerticalLine(px, static_cast<float>(gridTop), static_cast<float>(velTop));
                }
            }
        }

        if (dragMode_ == DragMode::Marquee) {
            g.setColour(Palette::accentAmber.withAlpha(0.2f));
            g.fillRect(marqueeRect_);
            g.setColour(Palette::accentAmber);
            g.drawRect(marqueeRect_, 1);
        } else if (dragMode_ == DragMode::Slicing) {
            g.setColour(Palette::accentRed);
            float dashes[] = { 5.0f, 3.0f };
            g.drawDashedLine(juce::Line<float>(dragStart_.toFloat(), dragCurrent_.toFloat()), dashes, 2, 2.0f);
        }
    }

    // Bottom Control Lane
    g.setColour(Palette::recessedBg);
    g.fillRect(0, velTop, gridRight, kControlLaneHeight);
    g.setColour(Palette::border);
    g.drawLine(0.0f, static_cast<float>(velTop), static_cast<float>(gridRight), static_cast<float>(velTop));

    if (laneProperty_ != ControlLaneProperty::Velocity) {
        const int midY = velTop + kControlLaneHeight / 2;
        g.setColour(Palette::border.withAlpha(0.55f));
        g.drawHorizontalLine(midY, static_cast<float>(gridLeft), static_cast<float>(gridRight));
    }

    if (activeClip) {
        if (isMidiCcLane()) {
            const int ctrl = getActiveCcController();
            std::vector<MidiCCPoint> pts;
            for (const auto& cc : activeClip->ccEvents) {
                if (cc.controller == ctrl) pts.push_back(cc);
            }
            std::sort(pts.begin(), pts.end(), [](const MidiCCPoint& a, const MidiCCPoint& b) { return a.beat < b.beat; });
            auto valToY = [&](float val) -> float {
                const float norm = (ctrl == 128) ? (val * 0.5f + 0.5f) : std::clamp(val, 0.0f, 1.0f);
                return static_cast<float>(velTop + kControlLaneHeight - 5) - norm * static_cast<float>(kControlLaneHeight - 10);
            };
            if (!pts.empty()) {
                juce::Path ccPath;
                const float baseY = (ctrl == 128) ? static_cast<float>(velTop + kControlLaneHeight / 2) : static_cast<float>(velTop + kControlLaneHeight - 4);
                for (size_t i = 0; i < pts.size(); ++i) {
                    const float px = static_cast<float>(beatToX(pts[i].beat));
                    const float py = valToY(pts[i].value);
                    if (i == 0) {
                        ccPath.startNewSubPath(px, baseY);
                        ccPath.lineTo(px, py);
                    } else {
                        if (ctrl == 64) {
                            ccPath.lineTo(px, valToY(pts[i - 1].value));
                        }
                        ccPath.lineTo(px, py);
                    }
                }
                const float lastX = static_cast<float>(beatToX(pts.back().beat));
                ccPath.lineTo(lastX, baseY);
                ccPath.closeSubPath();
                g.setColour(Palette::accentTeal.withAlpha(0.28f));
                g.fillPath(ccPath);

                g.setColour(Palette::accentTeal);
                for (size_t i = 0; i < pts.size(); ++i) {
                    const float px = static_cast<float>(beatToX(pts[i].beat));
                    const float py = valToY(pts[i].value);
                    if (i + 1 < pts.size()) {
                        const float nx = static_cast<float>(beatToX(pts[i + 1].beat));
                        const float ny = valToY(pts[i + 1].value);
                        if (ctrl == 64) {
                            g.drawLine(px, py, nx, py, 1.8f);
                            g.drawLine(nx, py, nx, ny, 1.8f);
                        } else {
                            g.drawLine(px, py, nx, ny, 1.8f);
                        }
                    }
                    g.fillEllipse(px - 3.0f, py - 3.0f, 6.0f, 6.0f);
                }
            }
        } else {
            for (const auto& n : activeClip->notes) {
                const int x = beatToX(n.startBeat);
                if (x < gridLeft || x > gridRight) continue;
                const bool isSel = selectedNoteIds_.count(n.id) > 0;
                const juce::Colour c = n.muted ? Palette::textMuted : (isSel ? Palette::accentAmber : Palette::accentTeal);
                g.setColour(c);

                if (laneProperty_ == ControlLaneProperty::Velocity) {
                    const int stalkH = static_cast<int>(n.velocity * static_cast<float>(kControlLaneHeight - 10));
                    const int topY = velTop + kControlLaneHeight - 4 - stalkH;
                    g.fillRect(x, topY, 4, stalkH);
                    g.fillEllipse(static_cast<float>(x - 1), static_cast<float>(topY - 3), 6.0f, 6.0f);
                } else {
                    const float norm = (laneProperty_ == ControlLaneProperty::Pan)
                        ? (n.pan * 0.5f + 0.5f)
                        : (std::clamp(n.finePitchSemitones / 12.0f, -1.0f, 1.0f) * 0.5f + 0.5f);
                    const int midY = velTop + kControlLaneHeight / 2;
                    const int targetY = velTop + kControlLaneHeight - 6 - static_cast<int>(norm * static_cast<float>(kControlLaneHeight - 12));
                    const int topY = std::min(midY, targetY);
                    const int h = std::max(2, std::abs(targetY - midY));
                    g.fillRect(x, topY, 4, h);
                    g.fillEllipse(static_cast<float>(x - 1), static_cast<float>(targetY - 3), 6.0f, 6.0f);
                }
            }
        }
    }

    if (dragMode_ == DragMode::ControlRamp) {
        g.setColour(Palette::accentAmber);
        g.drawLine(static_cast<float>(dragStart_.x), static_cast<float>(dragStart_.y),
                   static_cast<float>(dragCurrent_.x), static_cast<float>(dragCurrent_.y), 2.0f);
    }
}

void PianoRollPanel::resized() {
    auto full = getLocalBounds().removeFromTop(kToolbarHeight).reduced(6, 3);
    auto row1 = full.removeFromTop(22);
    full.removeFromTop(2);
    auto row2 = full.removeFromTop(22);

    // Row 1: Core Editing Tools, Chord/Tools/Grid, Ghost/ScaleLock/PopOut
    titleLabel_.setBounds(row1.removeFromLeft(122));
    popOutBtn_.setBounds(row1.removeFromRight(22));
    row1.removeFromRight(4);
    scaleLockBtn_.setBounds(row1.removeFromRight(28));
    row1.removeFromRight(3);
    ghostBtn_.setBounds(row1.removeFromRight(46));
    row1.removeFromRight(6);

    auto placeTool = [&](juce::Component& b, int w) {
        b.setBounds(row1.removeFromLeft(w));
        row1.removeFromLeft(2);
    };
    placeTool(drawBtn_, 40);
    placeTool(selBtn_, 34);
    placeTool(sliceBtn_, 40);
    placeTool(slideBtn_, 34);
    row1.removeFromLeft(4);
    chordCombo_.setBounds(row1.removeFromLeft(88));
    row1.removeFromLeft(4);
    toolsBtn_.setBounds(row1.removeFromLeft(50));
    row1.removeFromLeft(4);
    gridCombo_.setBounds(row1.removeFromLeft(66));

    // Hide redundant tool/zoom buttons (still reachable via hotkeys B/D/T/Y & scroll-wheel zoom)
    paintBtn_.setVisible(false);
    delBtn_.setVisible(false);
    muteBtn_.setVisible(false);
    scrubBtn_.setVisible(false);
    zoomHOutBtn_.setVisible(false);
    zoomHInBtn_.setVisible(false);
    zoomVOutBtn_.setVisible(false);
    zoomVInBtn_.setVisible(false);

    // Row 2: Unified Scale & Performance Strip (compact, non-crowded)
    auto placePerf = [](juce::Rectangle<int>& area, juce::Component& component, int width) {
        component.setBounds(area.removeFromLeft(width).reduced(1, 0));
        area.removeFromLeft(2);
    };
    placePerf(row2, scaleMapBtn_, 56);
    placePerf(row2, followProjectKeyBtn_, 68);
    placePerf(row2, customRootCombo_, 52);
    placePerf(row2, customScaleCombo_, 92);
    placePerf(row2, chordModeBtn_, 54);
    placePerf(row2, performanceChordShapeCombo_, 68);
    placePerf(row2, padChordsBtn_, 74);

    scopeBtn_.setBounds(row2.removeFromRight(60));
    row2.removeFromRight(4);
    scaleModeCombo_.setBounds(row2.removeFromRight(98));
    row2.removeFromRight(4);
    grooveCombo_.setBounds(row2.removeFromRight(100));

    // Hide secondary/redundant performance controls to keep toolbar clean & spacious
    scaleAdherenceBtn_.setVisible(false);
    whiteKeyMapBtn_.setVisible(false);
    blackKeyModeCombo_.setVisible(false);
    performanceVoicingCombo_.setVisible(false);
    performanceStrumSlider_.setVisible(false);
    performanceHumanizeSlider_.setVisible(false);
    recordExpandedChordsBtn_.setVisible(false);

    const int velTop = getHeight() - kControlLaneHeight - kScrollBarSize;
    lanePropertyCombo_.setBounds(6, velTop + 4, kQuickPanelWidth + kKeyboardWidth - 10, 22);
    padChordsPanel_.setBounds(std::max(getGridLeftX(), getWidth() - 300),
                              kToolbarHeight + 10, 288,
                              std::max(180, getHeight() - kToolbarHeight - kControlLaneHeight - kScrollBarSize - 20));
    vScrollBar_.setBounds(getWidth() - kScrollBarSize, kToolbarHeight, kScrollBarSize, std::max(1, velTop - kToolbarHeight));
    hScrollBar_.setBounds(getGridLeftX(), getHeight() - kScrollBarSize, std::max(1, getWidth() - getGridLeftX() - kScrollBarSize), kScrollBarSize);

    // Quick-Actions sidebar grid (2 columns inside kQuickPanelWidth)
    const int qTop = kToolbarHeight + 18;
    const int bw = 58;
    const int bh = 19;
    auto placeQaRow = [&](int y, juce::TextButton& left, juce::TextButton& right) {
        left.setBounds(5, y, bw, bh);
        right.setBounds(5 + bw + 4, y, bw, bh);
    };
    placeQaRow(qTop + 0,  qaQuantizeBtn_, qaChopBtn_);
    placeQaRow(qTop + 21, qaHumanizeBtn_, qaLegatoBtn_);
    placeQaRow(qTop + 42, qaDoubleBtn_,   qaHalveBtn_);
    placeQaRow(qTop + 63, qaStrumBtn_,    qaReverseBtn_);

    const int qPitchTop = kToolbarHeight + 118;
    placeQaRow(qPitchTop + 0,  qaOctDownBtn_, qaOctUpBtn_);
    placeQaRow(qPitchTop + 21, qaInvertBtn_,  qaDuplicateBtn_);
    placeQaRow(qPitchTop + 42, qaVelDownBtn_, qaVelUpBtn_);

    updateScrollBars();
}

void PianoRollPanel::mouseMove(const juce::MouseEvent& e) {
    if (activeTool_ == PianoRollTool::Slice) {
        setMouseCursor(juce::MouseCursor::CrosshairCursor);
        return;
    }
    auto* mc = project_.findMidiClipById(clipId_);
    if (mc && e.y > kToolbarHeight && e.x >= getGridLeftX()) {
        for (const auto& n : mc->notes) {
            const int nx = beatToX(n.startBeat);
            const int nw = std::max(6, static_cast<int>(n.lengthBeats * pixelsPerBeat_));
            const int ny = pitchToY(n.pitch);
            const int nh = static_cast<int>(rowHeightPx_);
            if (e.x >= nx && e.x <= nx + nw && e.y >= ny && e.y <= ny + nh) {
                const bool onEdge = (e.x >= nx + nw - 6) || (nw >= 14 && e.x <= nx + 6);
                setMouseCursor(onEdge ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::DraggingHandCursor);
                return;
            }
        }
    }
    setMouseCursor(juce::MouseCursor::NormalCursor);
}

void PianoRollPanel::mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) {
    // Alt + Wheel over a note adjusts its active lane property (Vel / Pan / Fine Pitch)
    if (e.mods.isAltDown() && !e.mods.isCtrlDown() && e.y > kToolbarHeight && e.x >= getGridLeftX()) {
        if (auto* mc = project_.findMidiClipById(clipId_)) {
            const float step = (wheel.deltaY >= 0.0f) ? 0.06f : -0.06f;
            for (auto& n : mc->notes) {
                const int nx = beatToX(n.startBeat);
                const int nw = std::max(6, static_cast<int>(n.lengthBeats * pixelsPerBeat_));
                const int ny = pitchToY(n.pitch);
                const int nh = static_cast<int>(rowHeightPx_);
                if (e.x >= nx && e.x <= nx + nw && e.y >= ny && e.y <= ny + nh) {
                    if (onBeforeClipEdit) onBeforeClipEdit("Adjust Note Property");
                    if (laneProperty_ == ControlLaneProperty::Velocity) {
                        n.velocity = std::clamp(n.velocity + step, 0.05f, 1.0f);
                    } else if (laneProperty_ == ControlLaneProperty::Pan) {
                        n.pan = std::clamp(n.pan + step * 2.0f, -1.0f, 1.0f);
                    } else {
                        n.finePitchSemitones = std::clamp(n.finePitchSemitones + step * 4.0f, -12.0f, 12.0f);
                    }
                    if (onAfterClipEdit) onAfterClipEdit("Adjust Note Property");
                    repaint();
                    if (onClipMutated) onClipMutated();
                    return;
                }
            }
        }
        rowHeightPx_ = std::clamp(rowHeightPx_ + wheel.deltaY * 3.0, 8.0, 32.0);
    } else if (e.mods.isCtrlDown()) {
        pixelsPerBeat_ = std::clamp(pixelsPerBeat_ * (1.0 + wheel.deltaY * 0.25), 16.0, 240.0);
    } else if (e.mods.isShiftDown() || std::abs(wheel.deltaX) > std::abs(wheel.deltaY)) {
        const double d = (std::abs(wheel.deltaX) > 0.0f) ? wheel.deltaX : wheel.deltaY;
        scrollXBeats_ = std::max(0.0, scrollXBeats_ - d * 2.0);
    } else {
        scrollYRows_ = std::max(0.0, scrollYRows_ - wheel.deltaY * 4.0);
    }
    updateScrollBars();
    repaint();
}

void PianoRollPanel::mouseDoubleClick(const juce::MouseEvent& e) {
    auto* mc = project_.findMidiClipById(clipId_);
    if (!mc || e.y <= kToolbarHeight || e.x < getGridLeftX()) return;

    // Double right-click on a ghost note switches Piano Roll directly to that ghost clip
    if (e.mods.isRightButtonDown() && ghostChannelsEnabled_) {
        for (const auto& t : project_.tracks) {
            if (t.type != TrackType::Midi) continue;
            for (const auto& otherMc : t.midiClips) {
                if (otherMc.id == mc->id) continue;
                const double relOffset = otherMc.startBeat - mc->startBeat;
                for (const auto& gn : otherMc.notes) {
                    const int gx = beatToX(relOffset + gn.startBeat);
                    const int gw = std::max(6, static_cast<int>(gn.lengthBeats * pixelsPerBeat_));
                    const int gy = pitchToY(gn.pitch);
                    const int gh = static_cast<int>(rowHeightPx_);
                    if (e.x >= gx && e.x <= gx + gw && e.y >= gy && e.y <= gy + gh) {
                        if (onSwitchToClipRequested) {
                            onSwitchToClipRequested(otherMc.id, t.id);
                        } else {
                            setTargetClip(otherMc.id);
                        }
                        return;
                    }
                }
            }
        }
    }

    if (e.mods.isLeftButtonDown()) {
        for (auto it = mc->notes.begin(); it != mc->notes.end(); ++it) {
            const int nx = beatToX(it->startBeat);
            const int nw = std::max(6, static_cast<int>(it->lengthBeats * pixelsPerBeat_));
            const int ny = pitchToY(it->pitch);
            const int nh = static_cast<int>(rowHeightPx_);
            if (e.x >= nx && e.x <= nx + nw && e.y >= ny && e.y <= ny + nh) {
                if (e.mods.isAltDown()) {
                    const auto screenTopLeft = localPointToGlobal(juce::Point<int>(nx, ny));
                    showNotePropertiesCallout(it->id, { screenTopLeft.x, screenTopLeft.y, nw, nh });
                    return;
                }
                if (onBeforeClipEdit) onBeforeClipEdit("Delete Note");
                selectedNoteIds_.erase(it->id);
                mc->notes.erase(it);
                propagateAllSourceSync(*mc);
                if (onAfterClipEdit) onAfterClipEdit("Delete Note");
                if (onClipMutated) onClipMutated();
                dragMode_ = DragMode::None;
                dragOrigins_.clear();
                undoCapturedForDrag_ = false;
                repaint();
                return;
            }
        }
    }
}

void PianoRollPanel::mouseDown(const juce::MouseEvent& e) {
    grabKeyboardFocus();
    auto* mc = project_.findMidiClipById(clipId_);
    if (!mc || e.y <= kToolbarHeight || e.x < kQuickPanelWidth) return;

    if (e.x < getGridLeftX()) {
        const int velTop = getHeight() - kControlLaneHeight - kScrollBarSize;
        if (e.y < velTop && audioEngine_) {
            audioEngine_->triggerPreviewNote(yToPitch(e.y), 0.85f);
        }
        return;
    }

    undoCapturedForDrag_ = false;
    const int velTop = getHeight() - kControlLaneHeight - kScrollBarSize;
    if (e.y >= velTop && e.y < velTop + kControlLaneHeight) {
        dragStart_ = e.getPosition();
        dragCurrent_ = e.getPosition();
        dragMode_ = e.mods.isRightButtonDown() ? DragMode::ControlRamp : DragMode::ControlEdit;
        if (onBeforeClipEdit) {
            onBeforeClipEdit("Edit Note Lane");
            undoCapturedForDrag_ = true;
        }
        if (dragMode_ == DragMode::ControlEdit) {
            mouseDrag(e);
        }
        return;
    }

    const double clickBeat = xToBeat(e.x);
    const int clickPitch = constrainPitchIfLocked(yToPitch(e.y));

    if (activeTool_ == PianoRollTool::Scrub) {
        dragMode_ = DragMode::Scrubbing;
        lastScrubPitch_ = -1;
        mouseDrag(e);
        return;
    }

    if (activeTool_ == PianoRollTool::Slice) {
        dragMode_ = DragMode::Slicing;
        dragStart_ = e.getPosition();
        dragCurrent_ = e.getPosition();
        repaint();
        return;
    }

    // Hit-test existing notes
    for (auto it = mc->notes.begin(); it != mc->notes.end(); ++it) {
        const int nx = beatToX(it->startBeat);
        const int nw = std::max(6, static_cast<int>(it->lengthBeats * pixelsPerBeat_));
        const int ny = pitchToY(it->pitch);
        const int nh = static_cast<int>(rowHeightPx_);
        if (e.x >= nx && e.x <= nx + nw && e.y >= ny && e.y <= ny + nh) {
            // Pure RMB context menu without needing to switch tools first
            if (e.mods.isRightButtonDown()) {
                if (selectedNoteIds_.count(it->id) == 0) {
                    selectedNoteIds_.clear();
                    selectedNoteIds_.insert(it->id);
                    repaint();
                }
                const auto screenTopLeft = localPointToGlobal(juce::Point<int>(nx, ny));
                showGridContextMenu({ e.getScreenX(), e.getScreenY() }, clickBeat, clickPitch,
                                    it->id, { screenTopLeft.x, screenTopLeft.y, nw, nh });
                return;
            }
            if (activeTool_ == PianoRollTool::Delete) {
                if (onBeforeClipEdit) { onBeforeClipEdit("Delete Note"); undoCapturedForDrag_ = true; }
                selectedNoteIds_.erase(it->id);
                mc->notes.erase(it);
                dragMode_ = DragMode::Deleting;
                repaint();
                return;
            }
            if (activeTool_ == PianoRollTool::Mute) {
                if (onBeforeClipEdit) { onBeforeClipEdit("Mute Note"); undoCapturedForDrag_ = true; }
                it->muted = !it->muted;
                dragMode_ = DragMode::MuteSweep;
                repaint();
                return;
            }

            if (e.mods.isShiftDown()) {
                // Shift + Left-Click toggles note in/out of multi-selection
                if (selectedNoteIds_.count(it->id) > 0) {
                    selectedNoteIds_.erase(it->id);
                    repaint();
                    return;
                }
                selectedNoteIds_.insert(it->id);
            } else if (selectedNoteIds_.count(it->id) == 0) {
                selectedNoteIds_.clear();
                selectedNoteIds_.insert(it->id);
            }

            activeNoteId_ = it->id;
            lastNoteLengthBeats_ = it->lengthBeats;

            dragOrigins_.clear();
            for (const auto& n : mc->notes) {
                if (selectedNoteIds_.count(n.id) > 0) {
                    dragOrigins_.push_back({ n.id, n.startBeat, n.pitch, n.lengthBeats });
                }
            }
            dragStartBeat_ = clickBeat;
            dragStartPitch_ = yToPitch(e.y);
            dragStartRow_ = yToVisualRow(e.y);
            if (e.x >= nx + nw - 6) {
                dragMode_ = DragMode::Resizing;
            } else if (nw >= 14 && e.x <= nx + 6) {
                dragMode_ = DragMode::ResizingLeft;
            } else {
                dragMode_ = DragMode::Moving;
            }
            repaint();
            return;
        }
    }

    if (e.mods.isRightButtonDown()) {
        // Right click on empty grid opens FL context menu (or double right click on ghost handled in mouseDoubleClick)
        showGridContextMenu({ e.getScreenX(), e.getScreenY() }, clickBeat, clickPitch);
        return;
    }

    if (activeTool_ == PianoRollTool::Select || e.mods.isCommandDown() || e.mods.isCtrlDown()) {
        dragMode_ = DragMode::Marquee;
        dragStart_ = e.getPosition();
        marqueeRect_ = { dragStart_.x, dragStart_.y, 0, 0 };
        repaint();
        return;
    }

    if (activeTool_ == PianoRollTool::Delete) {
        dragMode_ = DragMode::Deleting;
        return;
    }
    if (activeTool_ == PianoRollTool::Mute) {
        dragMode_ = DragMode::MuteSweep;
        return;
    }

    if (activeTool_ == PianoRollTool::Draw) {
        // Defer between Left-Click/drag-right (place note) vs Left-Drag (marquee box-select)
        dragStart_ = e.getPosition();
        dragCurrent_ = e.getPosition();
        dragStartBeat_ = clickBeat;
        dragStartPitch_ = clickPitch;
        dragMode_ = DragMode::PendingEmptyClick;
        return;
    }

    // Paint new note(s)
    if (onBeforeClipEdit) { onBeforeClipEdit("Draw Note"); undoCapturedForDrag_ = true; }
    const double snapped = snapBeat(clickBeat, e.mods.isAltDown());
    const double noteLen = std::max(getEffectiveGridBeats(), lastNoteLengthBeats_);
    const auto pitches = resolveChordPitches(clickPitch, chordStamp_);

    selectedNoteIds_.clear();
    for (size_t idx = 0; idx < pitches.size(); ++idx) {
        MidiNote n;
        n.id = ProjectModel::generateId("n");
        n.pitch = pitches[idx];
        n.startBeat = snapped;
        n.lengthBeats = noteLen;
        n.velocity = 0.85f;
        n.slide = slideDrawMode_;
        if (idx == 0) activeNoteId_ = n.id;
        selectedNoteIds_.insert(n.id);
        mc->notes.push_back(std::move(n));
    }

    lastPaintBeat_ = snapped;
    lastPaintPitch_ = clickPitch;
    dragMode_ = (activeTool_ == PianoRollTool::Paint) ? DragMode::Painting : DragMode::Drawing;
    if (audioEngine_) audioEngine_->triggerPreviewNote(pitches.empty() ? clickPitch : pitches.front(), 0.85f);
    repaint();
}

void PianoRollPanel::mouseDrag(const juce::MouseEvent& e) {
    auto* mc = project_.findMidiClipById(clipId_);
    if (!mc) return;

    const double curBeat = xToBeat(e.x);
    const double grid = getEffectiveGridBeats();
    dragCurrent_ = e.getPosition();

    if (dragMode_ == DragMode::ControlEdit) {
        const int velTop = getHeight() - kControlLaneHeight - kScrollBarSize;
        const float norm = juce::jlimit(0.0f, 1.0f, 1.0f - static_cast<float>(e.y - velTop) / static_cast<float>(kControlLaneHeight));
        if (isMidiCcLane()) {
            const int ctrl = getActiveCcController();
            const double beat = std::max(0.0, snapBeat(curBeat, e.mods.isAltDown()));
            float val = (ctrl == 128) ? (norm * 2.0f - 1.0f) : ((ctrl == 64) ? (norm >= 0.5f ? 1.0f : 0.0f) : norm);
            bool updatedExisting = false;
            for (auto& cc : mc->ccEvents) {
                if (cc.controller == ctrl && std::abs(cc.beat - beat) < 0.08) {
                    cc.beat = beat;
                    cc.value = val;
                    updatedExisting = true;
                    break;
                }
            }
            if (!updatedExisting) {
                mc->ccEvents.push_back({ ProjectModel::generateId("cc"), ctrl, beat, val });
            }
            repaint();
            return;
        }
        for (auto& n : mc->notes) {
            if (std::abs(beatToX(n.startBeat) - e.x) < 10) {
                if (laneProperty_ == ControlLaneProperty::Velocity) {
                    n.velocity = std::max(0.05f, norm);
                } else if (laneProperty_ == ControlLaneProperty::Pan) {
                    n.pan = norm * 2.0f - 1.0f;
                } else {
                    n.finePitchSemitones = (norm * 2.0f - 1.0f) * 12.0f;
                }
            }
        }
        repaint();
        return;
    }

    if (dragMode_ == DragMode::ControlRamp) {
        repaint();
        return;
    }

    if (dragMode_ == DragMode::Scrubbing) {
        const double scrubBeat = std::max(0.0, curBeat);
        if (audioEngine_) {
            const double absBeat = mc->startBeat + scrubBeat;
            const int64_t samp = static_cast<int64_t>(std::llround((absBeat * 60.0 / std::max(20.0, project_.bpm)) * audioEngine_->getSampleRate()));
            audioEngine_->getTransport().setPlayheadSample(samp);
            for (const auto& n : mc->notes) {
                if (scrubBeat >= n.startBeat && scrubBeat <= n.startBeat + n.lengthBeats && n.pitch != lastScrubPitch_) {
                    lastScrubPitch_ = n.pitch;
                    audioEngine_->triggerPreviewNote(n.pitch, n.velocity);
                    break;
                }
            }
        }
        repaint();
        return;
    }

    if (dragMode_ == DragMode::Slicing) {
        repaint();
        return;
    }

    if (dragMode_ == DragMode::Deleting) {
        const int p = yToPitch(e.y);
        mc->notes.erase(
            std::remove_if(mc->notes.begin(), mc->notes.end(), [&](const MidiNote& n) {
                return n.pitch == p && curBeat >= n.startBeat && curBeat <= n.startBeat + n.lengthBeats;
            }),
            mc->notes.end());
        repaint();
        return;
    }

    if (dragMode_ == DragMode::MuteSweep) {
        const int p = yToPitch(e.y);
        for (auto& n : mc->notes) {
            if (n.pitch == p && curBeat >= n.startBeat && curBeat <= n.startBeat + n.lengthBeats) {
                n.muted = true;
            }
        }
        repaint();
        return;
    }

    if (dragMode_ == DragMode::Marquee) {
        marqueeRect_ = juce::Rectangle<int>(dragStart_, e.getPosition());
        selectedNoteIds_.clear();
        for (const auto& n : mc->notes) {
            const int nx = beatToX(n.startBeat);
            const int nw = std::max(6, static_cast<int>(std::round(n.lengthBeats * pixelsPerBeat_)));
            const int ny = pitchToY(n.pitch);
            const int nh = std::max(4, static_cast<int>(std::round(rowHeightPx_)));
            if (marqueeRect_.intersects(juce::Rectangle<int>(nx, ny, nw, nh))) {
                selectedNoteIds_.insert(n.id);
            }
        }
        repaint();
        return;
    }

    if (dragMode_ == DragMode::Painting) {
        const double snapped = snapBeat(curBeat, e.mods.isAltDown());
        const int pitch = constrainPitchIfLocked(yToPitch(e.y));
        if (std::abs(snapped - lastPaintBeat_) >= grid * 0.5 || pitch != lastPaintPitch_) {
            bool exists = false;
            for (const auto& existing : mc->notes) {
                if (existing.pitch == pitch && std::abs(existing.startBeat - snapped) < grid * 0.4) {
                    exists = true;
                    break;
                }
            }
            if (!exists) {
                MidiNote n;
                n.id = ProjectModel::generateId("n");
                n.pitch = pitch;
                n.startBeat = snapped;
                n.lengthBeats = grid;
                n.velocity = 0.85f;
                n.slide = slideDrawMode_;
                selectedNoteIds_.insert(n.id);
                mc->notes.push_back(std::move(n));
                if (audioEngine_) audioEngine_->triggerPreviewNote(pitch, 0.8f);
            }
            lastPaintBeat_ = snapped;
            lastPaintPitch_ = pitch;
            repaint();
        }
        return;
    }

    if (dragMode_ == DragMode::PendingEmptyClick) {
        const int dx = e.x - dragStart_.x;
        const int dy = std::abs(e.y - dragStart_.y);
        if (dy > std::max(6, static_cast<int>(std::round(rowHeightPx_ * 0.75))) || dx < -5) {
            dragMode_ = DragMode::Marquee;
            if (!e.mods.isShiftDown()) selectedNoteIds_.clear();
            marqueeRect_ = juce::Rectangle<int>(dragStart_, e.getPosition());
            repaint();
            return;
        }
        if (dx > 5) {
            if (onBeforeClipEdit) { onBeforeClipEdit("Draw Note"); undoCapturedForDrag_ = true; }
            const double snapped = snapBeat(dragStartBeat_, e.mods.isAltDown());
            const double noteLen = std::max(getEffectiveGridBeats(), lastNoteLengthBeats_);
            const auto pitches = resolveChordPitches(dragStartPitch_, chordStamp_);
            selectedNoteIds_.clear();
            for (size_t idx = 0; idx < pitches.size(); ++idx) {
                MidiNote n;
                n.id = ProjectModel::generateId("n");
                n.pitch = pitches[idx];
                n.startBeat = snapped;
                n.lengthBeats = noteLen;
                n.velocity = 0.85f;
                n.slide = slideDrawMode_;
                if (idx == 0) activeNoteId_ = n.id;
                selectedNoteIds_.insert(n.id);
                mc->notes.push_back(std::move(n));
            }
            dragMode_ = DragMode::Drawing;
            if (audioEngine_) audioEngine_->triggerPreviewNote(pitches.empty() ? dragStartPitch_ : pitches.front(), 0.85f);
            // Fall through to DragMode::Drawing below so duration updates immediately
        } else {
            return;
        }
    }

    if (dragMode_ == DragMode::Drawing) {
        for (auto& n : mc->notes) {
            if (n.id != activeNoteId_) continue;
            const double rawLen = e.mods.isAltDown() ? (curBeat - n.startBeat) : (snapBeat(curBeat) - n.startBeat + grid);
            n.lengthBeats = std::max(e.mods.isAltDown() ? 0.0625 : grid, rawLen);
            lastNoteLengthBeats_ = n.lengthBeats;
            break;
        }
        repaint();
        return;
    }

    if (dragMode_ == DragMode::Resizing) {
        if (!undoCapturedForDrag_ && onBeforeClipEdit) {
            onBeforeClipEdit("Resize Notes");
            undoCapturedForDrag_ = true;
        }
        const double deltaBeats = curBeat - dragStartBeat_;
        const bool bypass = e.mods.isAltDown();
        const double minLen = bypass ? 0.0625 : grid;
        for (const auto& orig : dragOrigins_) {
            for (auto& n : mc->notes) {
                if (n.id == orig.id) {
                    const double rawEnd = orig.startBeat + orig.lengthBeats + deltaBeats;
                    const double snappedEnd = bypass ? rawEnd : snapBeat(rawEnd, false);
                    n.lengthBeats = std::max(minLen, snappedEnd - orig.startBeat);
                    if (n.id == activeNoteId_) lastNoteLengthBeats_ = n.lengthBeats;
                }
            }
        }
        repaint();
        return;
    }

    if (dragMode_ == DragMode::ResizingLeft) {
        if (!undoCapturedForDrag_ && onBeforeClipEdit) {
            onBeforeClipEdit("Resize Note Start");
            undoCapturedForDrag_ = true;
        }
        const double deltaBeats = curBeat - dragStartBeat_;
        const bool bypass = e.mods.isAltDown();
        const double minLen = bypass ? 0.0625 : grid;
        for (const auto& orig : dragOrigins_) {
            for (auto& n : mc->notes) {
                if (n.id == orig.id) {
                    const double origEnd = orig.startBeat + orig.lengthBeats;
                    const double rawStart = std::clamp(orig.startBeat + deltaBeats, 0.0, origEnd - minLen);
                    const double snappedStart = std::clamp(bypass ? rawStart : snapBeat(rawStart, false), 0.0, origEnd - minLen);
                    n.startBeat = snappedStart;
                    n.lengthBeats = std::max(minLen, origEnd - snappedStart);
                }
            }
        }
        repaint();
        return;
    }

    if (dragMode_ == DragMode::Moving) {
        const double rawDeltaBeat = curBeat - dragStartBeat_;
        const int deltaSteps = dragStartRow_ - yToVisualRow(e.y);
        const bool bypass = e.mods.isAltDown();
        double snappedDeltaBeat = rawDeltaBeat;
        for (const auto& orig : dragOrigins_) {
            if (orig.id == activeNoteId_ || dragOrigins_.size() == 1) {
                const double rawStart = std::max(0.0, orig.startBeat + rawDeltaBeat);
                const double snappedStart = bypass ? rawStart : snapBeat(rawStart, false);
                snappedDeltaBeat = snappedStart - orig.startBeat;
                break;
            }
        }
        if (!undoCapturedForDrag_ && (std::abs(snappedDeltaBeat) > 1e-6 || deltaSteps != 0)) {
            if (onBeforeClipEdit) {
                onBeforeClipEdit("Move Notes");
                undoCapturedForDrag_ = true;
            }
        }
        for (const auto& orig : dragOrigins_) {
            for (auto& n : mc->notes) {
                if (n.id == orig.id) {
                    n.startBeat = std::max(0.0, orig.startBeat + snappedDeltaBeat);
                    n.pitch = stepPitchByMode(orig.pitch, deltaSteps);
                }
            }
        }
        repaint();
    }
}

void PianoRollPanel::mouseUp(const juce::MouseEvent& e) {
    auto* mc = project_.findMidiClipById(clipId_);
    if (mc && dragMode_ == DragMode::PendingEmptyClick) {
        if (onBeforeClipEdit) { onBeforeClipEdit("Draw Note"); undoCapturedForDrag_ = true; }
        const double snapped = snapBeat(dragStartBeat_, e.mods.isAltDown());
        const double noteLen = std::max(getEffectiveGridBeats(), lastNoteLengthBeats_);
        const auto pitches = resolveChordPitches(dragStartPitch_, chordStamp_);
        selectedNoteIds_.clear();
        for (size_t idx = 0; idx < pitches.size(); ++idx) {
            MidiNote n;
            n.id = ProjectModel::generateId("n");
            n.pitch = pitches[idx];
            n.startBeat = snapped;
            n.lengthBeats = noteLen;
            n.velocity = 0.85f;
            n.slide = slideDrawMode_;
            if (idx == 0) activeNoteId_ = n.id;
            selectedNoteIds_.insert(n.id);
            mc->notes.push_back(std::move(n));
        }
        if (audioEngine_) audioEngine_->triggerPreviewNote(pitches.empty() ? dragStartPitch_ : pitches.front(), 0.85f);
    } else if (mc && dragMode_ == DragMode::ControlRamp) {
        const int velTop = getHeight() - kControlLaneHeight - kScrollBarSize;
        const int x1 = std::min(dragStart_.x, e.x);
        const int x2 = std::max(dragStart_.x, e.x);
        if (isMidiCcLane()) {
            const int ctrl = getActiveCcController();
            if (x2 <= x1 + 4) {
                const double clickB = xToBeat(e.x);
                mc->ccEvents.erase(
                    std::remove_if(mc->ccEvents.begin(), mc->ccEvents.end(),
                                   [&](const MidiCCPoint& pt) { return pt.controller == ctrl && std::abs(pt.beat - clickB) < 0.25; }),
                    mc->ccEvents.end());
            } else {
                const double b1 = std::max(0.0, xToBeat(x1));
                const double b2 = std::max(b1 + 0.125, xToBeat(x2));
                const float n1 = juce::jlimit(0.0f, 1.0f, 1.0f - static_cast<float>(dragStart_.y - velTop) / static_cast<float>(kControlLaneHeight));
                const float n2 = juce::jlimit(0.0f, 1.0f, 1.0f - static_cast<float>(e.y - velTop) / static_cast<float>(kControlLaneHeight));
                const int steps = std::max(2, static_cast<int>(std::round((b2 - b1) / 0.25)));
                for (int i = 0; i <= steps; ++i) {
                    const float t = static_cast<float>(i) / static_cast<float>(steps);
                    const double b = b1 + t * (b2 - b1);
                    const float nm = n1 + t * (n2 - n1);
                    const float val = (ctrl == 128) ? (nm * 2.0f - 1.0f) : nm;
                    mc->ccEvents.push_back({ ProjectModel::generateId("cc"), ctrl, b, val });
                }
            }
        } else if (x2 > x1 + 2) {
            for (auto& n : mc->notes) {
                const int nx = beatToX(n.startBeat);
                if (nx >= x1 && nx <= x2) {
                    const float t = static_cast<float>(nx - dragStart_.x) / static_cast<float>(e.x - dragStart_.x);
                    const float y = static_cast<float>(dragStart_.y) + std::clamp(t, 0.0f, 1.0f) * static_cast<float>(e.y - dragStart_.y);
                    const float norm = juce::jlimit(0.0f, 1.0f, 1.0f - (y - static_cast<float>(velTop)) / static_cast<float>(kControlLaneHeight));
                    if (laneProperty_ == ControlLaneProperty::Velocity) {
                        n.velocity = std::max(0.05f, norm);
                    } else if (laneProperty_ == ControlLaneProperty::Pan) {
                        n.pan = norm * 2.0f - 1.0f;
                    } else {
                        n.finePitchSemitones = (norm * 2.0f - 1.0f) * 12.0f;
                    }
                }
            }
        }
    } else if (mc && dragMode_ == DragMode::Slicing) {
        if (onBeforeClipEdit) { onBeforeClipEdit("Slice Notes"); undoCapturedForDrag_ = true; }
        std::vector<MidiNote> updated;
        updated.reserve(mc->notes.size() + 8);
        for (const auto& n : mc->notes) {
            const float nx = static_cast<float>(beatToX(n.startBeat));
            const float nw = static_cast<float>(std::max(6, static_cast<int>(n.lengthBeats * pixelsPerBeat_)));
            const float ny = static_cast<float>(pitchToY(n.pitch));
            const float nh = static_cast<float>(rowHeightPx_);
            const juce::Rectangle<float> nr(nx, ny, nw, nh);
            if (segmentIntersectsRect(dragStart_.toFloat(), dragCurrent_.toFloat(), nr)) {
                const float denom = static_cast<float>(dragCurrent_.y - dragStart_.y);
                float hitX = static_cast<float>(dragStart_.x);
                if (std::abs(denom) > 1e-3f) {
                    const float t = ((ny + nh * 0.5f) - static_cast<float>(dragStart_.y)) / denom;
                    hitX = static_cast<float>(dragStart_.x) + std::clamp(t, 0.0f, 1.0f) * static_cast<float>(dragCurrent_.x - dragStart_.x);
                }
                const double splitBeat = snapBeat(xToBeat(static_cast<int>(hitX)), e.mods.isAltDown());
                if (splitBeat > n.startBeat + 0.03125 && splitBeat < n.startBeat + n.lengthBeats - 0.03125) {
                    MidiNote left = n;
                    left.lengthBeats = splitBeat - n.startBeat;
                    MidiNote right = n;
                    right.id = ProjectModel::generateId("n");
                    right.startBeat = splitBeat;
                    right.lengthBeats = (n.startBeat + n.lengthBeats) - splitBeat;
                    updated.push_back(std::move(left));
                    updated.push_back(std::move(right));
                    continue;
                }
            }
            updated.push_back(n);
        }
        mc->notes = std::move(updated);
    }

    if (dragMode_ != DragMode::None) {
        if (mc && dragMode_ != DragMode::Marquee && dragMode_ != DragMode::Scrubbing) {
            propagateAllSourceSync(*mc);
        }
        if (undoCapturedForDrag_ && onAfterClipEdit) {
            onAfterClipEdit("Piano Roll Edit");
        }
        if (onClipMutated) onClipMutated();
    }
    undoCapturedForDrag_ = false;
    dragOrigins_.clear();
    dragMode_ = DragMode::None;
    repaint();
}

bool PianoRollPanel::keyPressed(const juce::KeyPress& key) {
    auto* mc = project_.findMidiClipById(clipId_);
    if (!mc) return false;

    if (commandManager_) {
        if (commandManager_->matchesAction(key, "PianoRollDraw")) { setTool(PianoRollTool::Draw); return true; }
        if (commandManager_->matchesAction(key, "PianoRollBrush")) { setTool(PianoRollTool::Paint); return true; }
        if (commandManager_->matchesAction(key, "PianoRollSlice")) { setTool(PianoRollTool::Slice); return true; }
        if (commandManager_->matchesAction(key, "PianoRollDelete")) { setTool(PianoRollTool::Delete); return true; }
        if (commandManager_->matchesAction(key, "PianoRollSelect")) { setTool(PianoRollTool::Select); return true; }
        if (commandManager_->matchesAction(key, "PianoRollMute")) { setTool(PianoRollTool::Mute); return true; }
        if (commandManager_->matchesAction(key, "PianoRollScrub")) { setTool(PianoRollTool::Scrub); return true; }
        if (commandManager_->matchesAction(key, "QuantizeNotes")) {
            applyTransform("Quantize", [this](MidiClip& c) { PianoRollTransforms::quantizeNotes(c.notes, selectedNoteIds_, getEffectiveGridBeats(), 1.0f); });
            return true;
        }
    }

    const auto ch = keyChar(key);
    const bool ctrl = key.getModifiers().isCtrlDown() || key.getModifiers().isCommandDown();
    const bool alt = key.getModifiers().isAltDown();
    const bool shift = key.getModifiers().isShiftDown();

    if (key.getKeyCode() == juce::KeyPress::deleteKey || key.getKeyCode() == juce::KeyPress::backspaceKey) {
        if (selectedNoteIds_.empty()) return false;
        applyTransform("Delete Notes", [this](MidiClip& c) {
            c.notes.erase(
                std::remove_if(c.notes.begin(), c.notes.end(),
                               [&](const MidiNote& n) { return selectedNoteIds_.count(n.id) > 0; }),
                c.notes.end());
            selectedNoteIds_.clear();
        });
        return true;
    }

    // Single-key tool switching (FL Studio standard)
    if (!ctrl && !alt) {
        if (ch == 'p' || ch == 'P') { setTool(PianoRollTool::Draw); return true; }
        if (ch == 'b' || ch == 'B') { setTool(PianoRollTool::Paint); return true; }
        if (ch == 'c' || ch == 'C') { setTool(PianoRollTool::Slice); return true; }
        if (ch == 'd' || ch == 'D') { setTool(PianoRollTool::Delete); return true; }
        if (ch == 'e' || ch == 'E') { setTool(PianoRollTool::Select); return true; }
        if (ch == 't' || ch == 'T') { setTool(PianoRollTool::Mute); return true; }
        if (ch == 'y' || ch == 'Y') { setTool(PianoRollTool::Scrub); return true; }
        if (ch == 's' || ch == 'S') {
            slideDrawMode_ = !slideDrawMode_;
            slideBtn_.setToggleState(slideDrawMode_, juce::dontSendNotification);
            updateToolButtonStates();
            return true;
        }
    }

    // Alt shortcuts (FL Studio transform & ghost channels)
    if (alt && !ctrl) {
        if (ch == 'v' || ch == 'V') {
            ghostChannelsEnabled_ = !ghostChannelsEnabled_;
            ghostBtn_.setToggleState(ghostChannelsEnabled_, juce::dontSendNotification);
            updateToolButtonStates();
            repaint();
            return true;
        }
        if (ch == 'u' || ch == 'U') { applyTransform("Chop 1/32", [this](MidiClip& c) { PianoRollTransforms::chopNotes(c.notes, selectedNoteIds_, 0.125); }); return true; }
        if (ch == 's' || ch == 'S') { toggleSlideOnSelectedNotes(); return true; }
        if (ch == 'a' || ch == 'A') { applyTransform("Arpeggiate", [this](MidiClip& c) { PianoRollTransforms::arpeggiateNotes(c.notes, selectedNoteIds_, getEffectiveGridBeats(), ArpDirection::Up, 1); }); return true; }
        if (ch == 'f' || ch == 'F') { applyTransform("Flam", [this](MidiClip& c) { PianoRollTransforms::flamNotes(c.notes, selectedNoteIds_, 0.0625, 0.65f); }); return true; }
        if (ch == 'y' || ch == 'Y') { applyTransform("Flip Vertical", [this](MidiClip& c) { PianoRollTransforms::flipVertical(c.notes, selectedNoteIds_, project_.projectKey, scaleLockEnabled_); }); return true; }
        if (ch == 'r' || ch == 'R') { applyTransform("Humanize", [this](MidiClip& c) { PianoRollTransforms::humanizeNotes(c.notes, selectedNoteIds_, 0.03, 0.08f, static_cast<uint32_t>(juce::Time::currentTimeMillis())); }); return true; }
        if (key.getKeyCode() == juce::KeyPress::leftKey || key.getKeyCode() == juce::KeyPress::rightKey) {
            const double delta = (key.getKeyCode() == juce::KeyPress::rightKey) ? 0.0625 : -0.0625;
            applyTransform("Nudge Notes", [this, delta](MidiClip& c) {
                for (auto& n : c.notes) {
                    if (selectedNoteIds_.empty() || selectedNoteIds_.count(n.id) > 0) {
                        n.startBeat = std::max(0.0, n.startBeat + delta);
                    }
                }
            });
            return true;
        }
    }

    if (ctrl) {
        if (ch == 'a' || ch == 'A') { selectAllNotes(); return true; }
        if (ch == 'q' || ch == 'Q') {
            applyTransform("Quantize", [this](MidiClip& c) {
                PianoRollTransforms::quantizeNotes(c.notes, selectedNoteIds_, getEffectiveGridBeats(), 1.0f);
            });
            return true;
        }
        if (ch == 'e' || ch == 'E') { chopSelectedNotesToGrid(); return true; }
        if (ch == 'u' || ch == 'U') { chopSelectedNotesToGrid(); return true; }
        if (ch == 'l' || ch == 'L') {
            applyTransform("Quick Legato", [this](MidiClip& c) {
                PianoRollTransforms::legatoNotes(c.notes, selectedNoteIds_);
            });
            return true;
        }
        if (ch == 'c' || ch == 'C') { copySelectedNotes(); return true; }
        if (ch == 'v' || ch == 'V') { pasteNotes(); return true; }
        if (ch == 'd' || ch == 'D') {
            if (selectedNoteIds_.empty()) return false;
            duplicateSelectedNotes();
            return true;
        }
    }

    if (selectedNoteIds_.empty()) return false;

    if (key.getKeyCode() == juce::KeyPress::upKey || key.getKeyCode() == juce::KeyPress::downKey) {
        const bool isUp = (key.getKeyCode() == juce::KeyPress::upKey);
        if (ctrl || shift) {
            const int octDelta = isUp ? 12 : -12;
            applyTransform("Transpose Octave", [this, octDelta](MidiClip& c) {
                for (auto& n : c.notes) {
                    if (selectedNoteIds_.count(n.id)) {
                        n.pitch = std::clamp(n.pitch + octDelta, 0, 127);
                    }
                }
            });
        } else {
            const int stepDelta = isUp ? 1 : -1;
            applyTransform("Transpose Notes", [this, stepDelta](MidiClip& c) {
                for (auto& n : c.notes) {
                    if (selectedNoteIds_.count(n.id)) {
                        n.pitch = stepPitchByMode(n.pitch, stepDelta);
                    }
                }
            });
        }
        return true;
    }
    return false;
}

void PianoRollPanel::selectAllNotes() {
    auto* mc = project_.findMidiClipById(clipId_);
    if (!mc) return;
    selectedNoteIds_.clear();
    for (const auto& n : mc->notes) selectedNoteIds_.insert(n.id);
    repaint();
}

void PianoRollPanel::copySelectedNotes() {
    auto* mc = project_.findMidiClipById(clipId_);
    if (!mc) return;
    noteClipboard_.clear();
    for (const auto& n : mc->notes) {
        if (selectedNoteIds_.count(n.id) > 0) noteClipboard_.push_back(n);
    }
}

void PianoRollPanel::pasteNotes() {
    if (noteClipboard_.empty()) return;
    applyTransform("Paste Notes", [this](MidiClip& c) {
        double minB = noteClipboard_.front().startBeat;
        for (const auto& n : noteClipboard_) minB = std::min(minB, n.startBeat);
        double targetStart = minB + getEffectiveGridBeats();
        if (audioEngine_) {
            const double relPlay = audioEngine_->getTransport().getPlayheadBeats() - c.startBeat;
            if (relPlay >= 0.0 && relPlay <= c.lengthBeats) {
                targetStart = snapBeat(relPlay, false);
            }
        }
        const double offset = targetStart - minB;
        selectedNoteIds_.clear();
        for (auto n : noteClipboard_) {
            n.id = ProjectModel::generateId("n");
            n.startBeat = std::max(0.0, n.startBeat + offset);
            selectedNoteIds_.insert(n.id);
            c.notes.push_back(std::move(n));
        }
    });
}

void PianoRollPanel::duplicateSelectedNotes() {
    auto* mc = project_.findMidiClipById(clipId_);
    if (!mc || selectedNoteIds_.empty()) return;
    applyTransform("Duplicate Notes", [this](MidiClip& c) {
        std::vector<MidiNote> dupes;
        double minB = 1e9, maxB = 0.0;
        for (const auto& n : c.notes) {
            if (selectedNoteIds_.count(n.id) > 0) {
                minB = std::min(minB, n.startBeat);
                maxB = std::max(maxB, n.startBeat + n.lengthBeats);
                dupes.push_back(n);
            }
        }
        const double span = std::max(getEffectiveGridBeats(), maxB - minB);
        selectedNoteIds_.clear();
        for (auto n : dupes) {
            n.id = ProjectModel::generateId("n");
            n.startBeat += span;
            selectedNoteIds_.insert(n.id);
            c.notes.push_back(std::move(n));
        }
    });
}

void PianoRollPanel::chopSelectedNotesToGrid() {
    applyTransform("Chop Notes to Grid", [this](MidiClip& c) {
        PianoRollTransforms::chopNotes(c.notes, selectedNoteIds_, getEffectiveGridBeats());
    });
}

} // namespace angeldaw
