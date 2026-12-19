#include "AudioClipEditorPanel.h"

#include "../../audio/WarpEngine.h"
#include "../../model/ClipSegmentUtils.h"
#include "../theme/AngelDawLookAndFeel.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

AudioClipEditorPanel::AudioClipEditorPanel(ProjectModel& project, AudioClipCache* audioCache)
    : project_(project), audioCache_(audioCache) {
    setWantsKeyboardFocus(true);

    titleLabel_.setText("Audio Clip Editor", juce::dontSendNotification);
    titleLabel_.setFont(juce::FontOptions(12.5f, juce::Font::bold));
    addAndMakeVisible(titleLabel_);

    warpTabBtn_.onClick = [this]() { setActiveTab(false); };
    tuningTabBtn_.onClick = [this]() { setActiveTab(true); };
    addAndMakeVisible(warpTabBtn_);
    addAndMakeVisible(tuningTabBtn_);

    tuningCanvas_ = std::make_unique<ClipTuningCanvas>(project_);
    tuningCanvas_->onBeforeEdit = [this](const std::string& act) {
        if (onBeforeClipEdit) onBeforeClipEdit(act);
    };
    tuningCanvas_->onBlobsCommitted = [this](const std::vector<VocalNoteBlob>& updated, const std::string& act) {
        if (auto* c = getPrimaryClip()) {
            c->tuning.blobs = updated;
            if (editScope_ == EditScope::AllClipsUsingSource && !c->sourceId.empty()) {
                for (auto& t : project_.tracks) {
                    for (auto& ac : t.audioClips) {
                        if (ac.sourceId == c->sourceId) ac.tuning = c->tuning;
                    }
                }
            }
            if (audioCache_) audioCache_->invalidateTunedCache();
            if (onAfterClipEdit) onAfterClipEdit(act);
            if (onClipMutated) onClipMutated();
        }
    };
    addChildComponent(*tuningCanvas_);

    tuneEnableBtn_.setClickingTogglesState(true);
    tuneEnableBtn_.onClick = [this]() {
        if (auto* c = getPrimaryClip()) {
            if (onBeforeClipEdit) onBeforeClipEdit("Toggle Vocal Tuning");
            c->tuning.enabled = tuneEnableBtn_.getToggleState();
            if (c->tuning.enabled && c->tuning.blobs.empty()) {
                runBackgroundVocalAnalysis();
            } else {
                if (audioCache_) audioCache_->invalidateTunedCache();
                if (onClipMutated) onClipMutated();
            }
            if (onAfterClipEdit) onAfterClipEdit("Toggle Vocal Tuning");
        }
    };
    addChildComponent(tuneEnableBtn_);

    tuneAnalyzeBtn_.onClick = [this]() { runBackgroundVocalAnalysis(); };
    addChildComponent(tuneAnalyzeBtn_);

    tuneScaleSnapBtn_.setClickingTogglesState(true);
    tuneScaleSnapBtn_.setToggleState(true, juce::dontSendNotification);
    tuneScaleSnapBtn_.onClick = [this]() {
        if (tuningCanvas_) tuningCanvas_->setScaleSnap(tuneScaleSnapBtn_.getToggleState());
    };
    addChildComponent(tuneScaleSnapBtn_);

    auto setupTuneSlider = [&](juce::Slider& s, const juce::String& suffix) {
        s.setSliderStyle(juce::Slider::LinearHorizontal);
        s.setRange(0.0, 100.0, 1.0);
        s.setTextValueSuffix(suffix);
        s.setTextBoxStyle(juce::Slider::TextBoxRight, false, 44, 18);
        addChildComponent(s);
    };
    setupTuneSlider(tuneCenterSlider_, "% Ctr");
    setupTuneSlider(tuneDriftSlider_, "% Drft");
    tuneCenterSlider_.onValueChange = [this]() {
        if (auto* c = getPrimaryClip()) {
            c->tuning.globalPitchCenter = static_cast<float>(tuneCenterSlider_.getValue());
            if (audioCache_) audioCache_->invalidateTunedCache();
            if (onClipMutated) onClipMutated();
        }
    };
    tuneDriftSlider_.onValueChange = [this]() {
        if (auto* c = getPrimaryClip()) {
            c->tuning.globalPitchDrift = static_cast<float>(tuneDriftSlider_.getValue());
            if (audioCache_) audioCache_->invalidateTunedCache();
            if (onClipMutated) onClipMutated();
        }
    };

    static constexpr const char* kToolNames[6] = { "Pitch", "Vib", "Drift", "Form", "Gain", "Split" };
    for (int i = 0; i < 6; ++i) {
        tuneToolBtns_[static_cast<size_t>(i)].setButtonText(kToolNames[i]);
        tuneToolBtns_[static_cast<size_t>(i)].onClick = [this, i]() {
            if (tuningCanvas_) tuningCanvas_->setTool(static_cast<ClipTuningCanvas::Tool>(i));
            for (int j = 0; j < 6; ++j) {
                const bool on = (i == j);
                tuneToolBtns_[static_cast<size_t>(j)].setColour(
                    juce::TextButton::buttonColourId, on ? Palette::accentTeal.withAlpha(0.28f) : Palette::recessedBg);
                tuneToolBtns_[static_cast<size_t>(j)].setColour(
                    juce::TextButton::textColourOffId, on ? Palette::accentTeal : Palette::textMuted);
            }
        };
        addChildComponent(tuneToolBtns_[static_cast<size_t>(i)]);
    }
    tuneToolBtns_[0].triggerClick();

    tuneResetBtn_.onClick = [this]() {
        if (tuningCanvas_) tuningCanvas_->resetSelectedBlobs();
    };
    addChildComponent(tuneResetBtn_);

    knifeBtn_.setClickingTogglesState(true);
    knifeBtn_.setTooltip("Knife / Slice Tool (Click waveform to chop)");
    knifeBtn_.onClick = [this]() {
        knifeMode_ = knifeBtn_.getToggleState();
        hoverKnifeBeat_ = -1.0;
        repaint();
    };
    addAndMakeVisible(knifeBtn_);

    splitCursorBtn_.setTooltip("Split at Playhead / Cursor (Ctrl+E)");
    splitCursorBtn_.onClick = [this]() { splitAtPlayheadOrCursor(); };
    addAndMakeVisible(splitCursorBtn_);

    splitTransientsBtn_.setTooltip("Split at Transient / Warp Markers");
    splitTransientsBtn_.onClick = [this]() { splitAtTransientsOrMarkers(); };
    addAndMakeVisible(splitTransientsBtn_);

    reverseSegBtn_.setTooltip("Reverse Selected Section (R)");
    reverseSegBtn_.onClick = [this]() { reverseSelectedSegments(); };
    addAndMakeVisible(reverseSegBtn_);

    muteSegBtn_.setTooltip("Mute Selected Section (0)");
    muteSegBtn_.onClick = [this]() { toggleMuteSelectedSegments(); };
    addAndMakeVisible(muteSegBtn_);

    dupSegBtn_.setTooltip("Duplicate Selected Section (Ctrl+D)");
    dupSegBtn_.onClick = [this]() { duplicateSelectedSegments(); };
    addAndMakeVisible(dupSegBtn_);

    delSegBtn_.setTooltip("Delete Selected Section (Del / Backspace)");
    delSegBtn_.onClick = [this]() { deleteSelectedSegments(); };
    addAndMakeVisible(delSegBtn_);

    rippleBtn_.setClickingTogglesState(true);
    rippleBtn_.setTooltip("Ripple Delete (close time gap when deleting sections)");
    rippleBtn_.onClick = [this]() { rippleDelete_ = rippleBtn_.getToggleState(); };
    addAndMakeVisible(rippleBtn_);

    sliceToDrumRackBtn_.setTooltip("Slice to Drum Rack (C1..D#2)");
    sliceToDrumRackBtn_.onClick = [this]() { sliceToDrumRack(); };
    addAndMakeVisible(sliceToDrumRackBtn_);

    pitchLabel_.setText("Pitch", juce::dontSendNotification);
    addAndMakeVisible(pitchLabel_);
    pitchSlider_.setSliderStyle(juce::Slider::IncDecButtons);
    pitchSlider_.setRange(-24, 24, 1);
    pitchSlider_.setTextValueSuffix(" st");
    pitchSlider_.onDragStart = [this]() { if (onBeforeClipEdit) onBeforeClipEdit("Clip Pitch"); };
    pitchSlider_.onDragEnd = [this]() { if (onAfterClipEdit) onAfterClipEdit("Clip Pitch"); };
    pitchSlider_.onValueChange = [this]() {
        if (targetClipIds_.empty()) return;
        ClipEditPatch patch;
        patch.setPitchSemitones = true;
        patch.pitchSemitones = static_cast<int>(pitchSlider_.getValue());
        project_.applyClipEdit(targetClipIds_, patch, editScope_);
        if (onClipMutated) onClipMutated();
    };
    addAndMakeVisible(pitchSlider_);

    detectedBpmLabel_.setText("Detected: 120.0 BPM", juce::dontSendNotification);
    detectedBpmLabel_.setFont(juce::FontOptions(10.5f));
    detectedBpmLabel_.setColour(juce::Label::textColourId, Palette::textMuted);
    addAndMakeVisible(detectedBpmLabel_);

    bpmLabel_.setText("BPM", juce::dontSendNotification);
    addAndMakeVisible(bpmLabel_);

    bpmSlider_.setSliderStyle(juce::Slider::IncDecButtons);
    bpmSlider_.setRange(20.0, 400.0, 0.1);
    bpmSlider_.setNumDecimalPlacesToDisplay(1);
    bpmSlider_.setTextBoxStyle(juce::Slider::TextBoxLeft, false, 56, 20);
    bpmSlider_.setDoubleClickReturnValue(true, 120.0);
    bpmSlider_.onDragStart = [this]() { if (onBeforeClipEdit) onBeforeClipEdit("Override Clip BPM"); };
    bpmSlider_.onDragEnd = [this]() { if (onAfterClipEdit) onAfterClipEdit("Override Clip BPM"); };
    bpmSlider_.onValueChange = [this]() { applyBpmOverride(bpmSlider_.getValue(), false); };
    addAndMakeVisible(bpmSlider_);

    halfBpmBtn_.setTooltip("Halve clip BPM (/2)");
    halfBpmBtn_.onClick = [this]() {
        if (auto* c = getPrimaryClip()) applyBpmOverride(c->sourceBpm * 0.5);
    };
    addAndMakeVisible(halfBpmBtn_);

    doubleBpmBtn_.setTooltip("Double clip BPM (2x)");
    doubleBpmBtn_.onClick = [this]() {
        if (auto* c = getPrimaryClip()) applyBpmOverride(c->sourceBpm * 2.0);
    };
    addAndMakeVisible(doubleBpmBtn_);

    detectBpmBtn_.setButtonText("Auto");
    detectBpmBtn_.setTooltip("Re-detect clip BPM from filename & audio");
    detectBpmBtn_.onClick = [this]() { redetectBpm(); };
    addAndMakeVisible(detectBpmBtn_);

    detectKeyBtn_.setButtonText("Auto");
    detectKeyBtn_.setTooltip("Re-detect clip Key from filename & audio");
    detectKeyBtn_.onClick = [this]() { redetectKey(); };
    addAndMakeVisible(detectKeyBtn_);

    warpToggleBtn_.setClickingTogglesState(true);
    warpToggleBtn_.setTooltip("Enable/disable tempo warping to project BPM");
    warpToggleBtn_.onClick = [this]() {
        if (targetClipIds_.empty()) return;
        if (onBeforeClipEdit) onBeforeClipEdit("Toggle Warp");
        ClipEditPatch patch;
        patch.setWarped = true;
        patch.warped = warpToggleBtn_.getToggleState();
        project_.applyClipEdit(targetClipIds_, patch, editScope_);
        if (onAfterClipEdit) onAfterClipEdit("Toggle Warp");
        if (onClipMutated) onClipMutated();
        repaint();
    };
    addAndMakeVisible(warpToggleBtn_);

    warpModeCombo_.addItem("Beats", 1);
    warpModeCombo_.addItem("Repitch", 2);
    warpModeCombo_.addItem("Complex", 3);
    warpModeCombo_.setSelectedId(3, juce::dontSendNotification);
    warpModeCombo_.onChange = [this]() {
        if (targetClipIds_.empty()) return;
        if (onBeforeClipEdit) onBeforeClipEdit("Change Warp Mode");
        ClipEditPatch patch;
        patch.setWarpMode = true;
        patch.warpMode = static_cast<WarpMode>(warpModeCombo_.getSelectedId() - 1);
        project_.applyClipEdit(targetClipIds_, patch, editScope_);
        if (onAfterClipEdit) onAfterClipEdit("Change Warp Mode");
        if (onClipMutated) onClipMutated();
    };
    addAndMakeVisible(warpModeCombo_);

    keyOptions_ = ScaleEngine::getAllCommonKeys();
    for (size_t i = 0; i < keyOptions_.size(); ++i) {
        clipKeyCombo_.addItem(ScaleEngine::keyToString(keyOptions_[i]), static_cast<int>(i + 1));
    }
    clipKeyCombo_.onChange = [this]() {
        const int idx = clipKeyCombo_.getSelectedItemIndex();
        if (idx >= 0 && idx < static_cast<int>(keyOptions_.size()) && !targetClipIds_.empty()) {
            if (onBeforeClipEdit) onBeforeClipEdit("Override Clip Key");
            ClipEditPatch patch;
            patch.setSourceKeyOverride = true;
            patch.hasSourceKeyOverride = true;
            patch.sourceKeyOverride = keyOptions_[static_cast<size_t>(idx)];
            project_.applyClipEdit(targetClipIds_, patch, editScope_);
            if (auto* c = getPrimaryClip()) {
                pitchSlider_.setValue(c->pitchSemitones, juce::dontSendNotification);
            }
            if (onAfterClipEdit) onAfterClipEdit("Override Clip Key");
            if (onClipMutated) onClipMutated();
        }
    };
    addAndMakeVisible(clipKeyCombo_);

    scaleAdherenceBtn_.setClickingTogglesState(true);
    scaleAdherenceBtn_.onClick = [this]() {
        if (targetClipIds_.empty()) return;
        if (onBeforeClipEdit) onBeforeClipEdit("Toggle Scale Adherence");
        ClipEditPatch patch;
        patch.setScaleAdherence = true;
        patch.scaleAdherenceEnabled = scaleAdherenceBtn_.getToggleState();
        project_.applyClipEdit(targetClipIds_, patch, editScope_);
        if (onAfterClipEdit) onAfterClipEdit("Toggle Scale Adherence");
        if (onClipMutated) onClipMutated();
    };
    addAndMakeVisible(scaleAdherenceBtn_);

    gainSlider_.setSliderStyle(juce::Slider::RotaryVerticalDrag);
    gainSlider_.setTextBoxStyle(juce::Slider::TextBoxRight, false, 50, 18);
    gainSlider_.setRange(-36.0, 12.0, 0.2);
    gainSlider_.setTextValueSuffix(" dB");
    gainSlider_.onDragStart = [this]() { if (onBeforeClipEdit) onBeforeClipEdit("Clip Gain"); };
    gainSlider_.onDragEnd = [this]() { if (onAfterClipEdit) onAfterClipEdit("Clip Gain"); };
    gainSlider_.onValueChange = [this]() {
        if (targetClipIds_.empty()) return;
        ClipEditPatch patch;
        patch.setGainDb = true;
        patch.gainDb = static_cast<float>(gainSlider_.getValue());
        project_.applyClipEdit(targetClipIds_, patch, editScope_);
        if (onClipMutated) onClipMutated();
    };
    addAndMakeVisible(gainSlider_);

    // Per-segment controls
    segHeaderLabel_.setText("Section: None", juce::dontSendNotification);
    segHeaderLabel_.setFont(juce::FontOptions(10.5f, juce::Font::bold));
    segHeaderLabel_.setColour(juce::Label::textColourId, Palette::accentTeal);
    addAndMakeVisible(segHeaderLabel_);

    segPitchLabel_.setText("Sec Pitch", juce::dontSendNotification);
    segPitchLabel_.setFont(juce::FontOptions(10.5f));
    addAndMakeVisible(segPitchLabel_);

    segPitchSlider_.setSliderStyle(juce::Slider::IncDecButtons);
    segPitchSlider_.setRange(-24, 24, 1);
    segPitchSlider_.setTextValueSuffix(" st");
    segPitchSlider_.onDragStart = [this]() { if (onBeforeClipEdit) onBeforeClipEdit("Section Pitch"); };
    segPitchSlider_.onDragEnd = [this]() { if (onAfterClipEdit) onAfterClipEdit("Section Pitch"); };
    segPitchSlider_.onValueChange = [this]() {
        auto* c = getPrimaryClip();
        if (!c || selectedSegments_.empty()) return;
        ClipSegmentUtils::ensureSegmentsInitialized(*c);
        const int val = static_cast<int>(segPitchSlider_.getValue());
        for (size_t idx : selectedSegments_) {
            if (idx < c->segments.size()) c->segments[idx].pitchSemitones = val;
        }
        applySegmentPatch(*c, "Section Pitch");
    };
    addAndMakeVisible(segPitchSlider_);

    segGainLabel_.setText("Sec Gain", juce::dontSendNotification);
    segGainLabel_.setFont(juce::FontOptions(10.5f));
    addAndMakeVisible(segGainLabel_);

    segGainSlider_.setSliderStyle(juce::Slider::LinearHorizontal);
    segGainSlider_.setTextBoxStyle(juce::Slider::TextBoxRight, false, 48, 18);
    segGainSlider_.setRange(-36.0, 12.0, 0.2);
    segGainSlider_.setTextValueSuffix(" dB");
    segGainSlider_.onDragStart = [this]() { if (onBeforeClipEdit) onBeforeClipEdit("Section Gain"); };
    segGainSlider_.onDragEnd = [this]() { if (onAfterClipEdit) onAfterClipEdit("Section Gain"); };
    segGainSlider_.onValueChange = [this]() {
        auto* c = getPrimaryClip();
        if (!c || selectedSegments_.empty()) return;
        ClipSegmentUtils::ensureSegmentsInitialized(*c);
        const float val = static_cast<float>(segGainSlider_.getValue());
        for (size_t idx : selectedSegments_) {
            if (idx < c->segments.size()) c->segments[idx].gainDb = val;
        }
        applySegmentPatch(*c, "Section Gain");
    };
    addAndMakeVisible(segGainSlider_);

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

    updateSegmentControls();
}

AudioClip* AudioClipEditorPanel::getPrimaryClip() {
    if (targetClipIds_.empty()) return nullptr;
    return project_.findAudioClipById(targetClipIds_.front());
}

const AudioClip* AudioClipEditorPanel::getPrimaryClip() const {
    if (targetClipIds_.empty()) return nullptr;
    return const_cast<ProjectModel&>(project_).findAudioClipById(targetClipIds_.front());
}

void AudioClipEditorPanel::setPlayheadBeat(double projectBeat) {
    if (const auto* c = getPrimaryClip()) {
        const double rel = projectBeat - c->startBeat;
        if (rel >= 0.0 && rel <= c->lengthBeats) {
            if (std::abs(playheadBeat_ - rel) > 1e-3) {
                playheadBeat_ = rel;
                if (tuningCanvas_) tuningCanvas_->setPlayheadBeat(rel);
                repaint();
            }
            return;
        }
    }
    if (playheadBeat_ >= 0.0) {
        playheadBeat_ = -1.0;
        repaint();
    }
}

void AudioClipEditorPanel::setCursorBeat(double clipRelativeBeat) {
    cursorBeat_ = std::max(0.0, clipRelativeBeat);
    repaint();
}

void AudioClipEditorPanel::updateDetectedBpmLabel(const AudioClip* c) {
    if (!c) {
        detectedBpmLabel_.setText("Detected: -- BPM", juce::dontSendNotification);
        return;
    }
    juce::String txt = "Detected: " + juce::String(c->detectedBpm, 1) + " BPM";
    if (std::abs(c->sourceBpm - c->detectedBpm) > 0.05) {
        txt += " (Override)";
    }
    detectedBpmLabel_.setText(txt, juce::dontSendNotification);
}

void AudioClipEditorPanel::updateSegmentControls() {
    const auto* c = getPrimaryClip();
    const bool hasSel = c && !selectedSegments_.empty();
    segPitchSlider_.setEnabled(hasSel);
    segGainSlider_.setEnabled(hasSel);

    if (!hasSel) {
        segHeaderLabel_.setText("Section: None", juce::dontSendNotification);
        segPitchSlider_.setValue(0.0, juce::dontSendNotification);
        segGainSlider_.setValue(0.0, juce::dontSendNotification);
        return;
    }

    if (c->segments.empty()) {
        segHeaderLabel_.setText("Section: Full Clip", juce::dontSendNotification);
        segPitchSlider_.setValue(0.0, juce::dontSendNotification);
        segGainSlider_.setValue(0.0, juce::dontSendNotification);
        return;
    }

    const size_t firstIdx = *selectedSegments_.begin();
    if (firstIdx < c->segments.size()) {
        const auto& seg = c->segments[firstIdx];
        juce::String label = "Section #" + juce::String(static_cast<int>(firstIdx + 1));
        if (selectedSegments_.size() > 1) {
            label += " (+" + juce::String(static_cast<int>(selectedSegments_.size() - 1)) + ")";
        }
        segHeaderLabel_.setText(label, juce::dontSendNotification);
        segPitchSlider_.setValue(seg.pitchSemitones, juce::dontSendNotification);
        segGainSlider_.setValue(seg.gainDb, juce::dontSendNotification);
    }
}

void AudioClipEditorPanel::applyBpmOverride(double newBpm, bool recordUndo) {
    if (targetClipIds_.empty()) return;
    auto* primary = getPrimaryClip();
    const double oldBpm = (primary && primary->sourceBpm > 1.0) ? primary->sourceBpm : 120.0;
    const double clamped = std::clamp(newBpm, 20.0, 400.0);
    if (recordUndo && onBeforeClipEdit) onBeforeClipEdit("Override Clip BPM");
    ClipEditPatch patch;
    patch.setSourceBpm = true;
    patch.sourceBpm = clamped;
    if (primary && !primary->warpMarkers.empty() && std::abs(clamped - oldBpm) > 1e-4) {
        const double scale = clamped / oldBpm;
        patch.setWarpMarkers = true;
        patch.warpMarkers = primary->warpMarkers;
        for (auto& m : patch.warpMarkers) {
            m.beatPosition *= scale;
        }
    }
    project_.applyClipEdit(targetClipIds_, patch, editScope_);
    bpmSlider_.setValue(clamped, juce::dontSendNotification);
    updateDetectedBpmLabel(getPrimaryClip());
    if (recordUndo && onAfterClipEdit) onAfterClipEdit("Override Clip BPM");
    if (onClipMutated) onClipMutated();
}

void AudioClipEditorPanel::redetectBpm() {
    auto* c = getPrimaryClip();
    if (!c || targetClipIds_.empty()) return;

    const std::string fname = c->relativeFilePath.empty() ? c->name : c->relativeFilePath;
    const auto filenameBpm = WarpEngine::parseBpmFromFilename(fname);
    double detected = filenameBpm.value_or(c->detectedBpm);

    if (audioCache_) {
        double sr = 44100.0;
        if (auto raw = audioCache_->getRawBuffer(c->relativeFilePath, sr)) {
            detected = WarpEngine::estimateBpm(*raw, sr, filenameBpm);
        }
    }

    if (onBeforeClipEdit) onBeforeClipEdit("Detect Clip BPM");
    ClipEditPatch patch;
    patch.setDetectedBpm = true;
    patch.detectedBpm = detected;
    patch.setSourceBpm = true;
    patch.sourceBpm = detected;
    project_.applyClipEdit(targetClipIds_, patch, editScope_);
    bpmSlider_.setValue(detected, juce::dontSendNotification);
    bpmSlider_.setDoubleClickReturnValue(true, std::clamp(detected, 20.0, 400.0));
    updateDetectedBpmLabel(getPrimaryClip());
    if (onAfterClipEdit) onAfterClipEdit("Detect Clip BPM");
    if (onClipMutated) onClipMutated();
}

void AudioClipEditorPanel::redetectKey() {
    auto* c = getPrimaryClip();
    if (!c || targetClipIds_.empty()) return;

    const std::string fname = c->relativeFilePath.empty() ? c->name : c->relativeFilePath;
    const auto filenameKey = ScaleEngine::parseKeyFromFilename(fname);

    ClipEditPatch patch;
    patch.setDetectedKey = true;

    if (filenameKey.has_value()) {
        patch.detectedKey = *filenameKey;
    } else if (audioCache_) {
        double sr = 44100.0;
        if (auto raw = audioCache_->getRawBuffer(c->relativeFilePath, sr)) {
            const auto res = ScaleEngine::detectKeyFromAudioWithConfidence(*raw, sr);
            patch.detectedKey = res.key;
            if (!res.isTonal) {
                patch.setScaleAdherence = true;
                patch.scaleAdherenceEnabled = false;
            }
        } else {
            return;
        }
    } else {
        return;
    }

    if (onBeforeClipEdit) onBeforeClipEdit("Detect Clip Key");
    project_.applyClipEdit(targetClipIds_, patch, editScope_);
    if (auto* updated = getPrimaryClip()) {
        const KeySignature effKey = updated->getEffectiveSourceKey();
        for (size_t i = 0; i < keyOptions_.size(); ++i) {
            if (keyOptions_[i] == effKey) {
                clipKeyCombo_.setSelectedItemIndex(static_cast<int>(i), juce::dontSendNotification);
                break;
            }
        }
        scaleAdherenceBtn_.setToggleState(updated->scaleAdherenceEnabled, juce::dontSendNotification);
        pitchSlider_.setValue(updated->pitchSemitones, juce::dontSendNotification);
    }
    if (onAfterClipEdit) onAfterClipEdit("Detect Clip Key");
    if (onClipMutated) onClipMutated();
}

void AudioClipEditorPanel::applySegmentPatch(const AudioClip& clip, const std::string& actionName) {
    if (targetClipIds_.empty()) return;
    if (editScope_ == EditScope::AllClipsUsingSource) {
        ClipEditPatch patch;
        patch.setSegments = true;
        patch.segments = clip.segments;
        patch.setLengthBeats = true;
        patch.lengthBeats = clip.lengthBeats;
        project_.applyClipEdit(targetClipIds_, patch, editScope_);
    }
    juce::ignoreUnused(actionName);
    if (onClipMutated) onClipMutated();
    repaint();
}

void AudioClipEditorPanel::applyWarpMarkersPatch(const AudioClip& clip, const std::string& actionName) {
    if (targetClipIds_.empty()) return;
    if (editScope_ == EditScope::AllClipsUsingSource) {
        ClipEditPatch patch;
        patch.setWarpMarkers = true;
        patch.warpMarkers = clip.warpMarkers;
        project_.applyClipEdit(targetClipIds_, patch, editScope_);
    }
    juce::ignoreUnused(actionName);
    if (onClipMutated) onClipMutated();
    repaint();
}

void AudioClipEditorPanel::setTargetClips(const std::vector<std::string>& clipIds) {
    targetClipIds_ = clipIds;
    selectedSegments_.clear();
    selRangeStartBeat_ = -1.0;
    selRangeEndBeat_ = -1.0;

    if (auto* c = getPrimaryClip()) {
        titleLabel_.setText("Audio Clip Editor - " + c->name, juce::dontSendNotification);
        pitchSlider_.setValue(c->pitchSemitones, juce::dontSendNotification);
        bpmSlider_.setValue(c->sourceBpm, juce::dontSendNotification);
        bpmSlider_.setDoubleClickReturnValue(true, std::clamp(c->detectedBpm, 20.0, 400.0));
        syncTuningCanvasFromClip();
        updateDetectedBpmLabel(c);
        warpToggleBtn_.setToggleState(c->warped, juce::dontSendNotification);
        warpModeCombo_.setSelectedId(static_cast<int>(c->warpMode) + 1, juce::dontSendNotification);
        scaleAdherenceBtn_.setToggleState(c->scaleAdherenceEnabled, juce::dontSendNotification);
        gainSlider_.setValue(c->gainDb, juce::dontSendNotification);

        const auto effKey = c->getEffectiveSourceKey();
        for (size_t i = 0; i < keyOptions_.size(); ++i) {
            if (keyOptions_[i] == effKey) {
                clipKeyCombo_.setSelectedItemIndex(static_cast<int>(i), juce::dontSendNotification);
                break;
            }
        }
        cursorBeat_ = std::clamp(cursorBeat_, 0.0, std::max(0.25, c->lengthBeats));
    } else {
        titleLabel_.setText("Audio Clip Editor", juce::dontSendNotification);
    }
    updateSegmentControls();
    repaint();
}

juce::Rectangle<int> AudioClipEditorPanel::getWaveformBounds() const {
    return getLocalBounds().withTrimmedTop(28).withTrimmedLeft(248).reduced(6);
}

juce::Rectangle<int> AudioClipEditorPanel::getRulerBounds() const {
    auto wf = getWaveformBounds();
    return wf.removeFromTop(18);
}

juce::Rectangle<int> AudioClipEditorPanel::getWaveformBodyBounds() const {
    auto wf = getWaveformBounds();
    wf.removeFromTop(18);
    return wf;
}

double AudioClipEditorPanel::xToBeat(int x, const juce::Rectangle<int>& area, double totalBeats) const {
    const double norm = juce::jlimit(0.0, 1.0,
        static_cast<double>(x - area.getX()) / static_cast<double>(std::max(1, area.getWidth())));
    return norm * std::max(0.25, totalBeats);
}

int AudioClipEditorPanel::beatToX(double beat, const juce::Rectangle<int>& area, double totalBeats) const {
    const double norm = juce::jlimit(0.0, 1.0, beat / std::max(0.25, totalBeats));
    return area.getX() + static_cast<int>(std::round(norm * area.getWidth()));
}

double AudioClipEditorPanel::snapBeat(double beat, bool bypassSnap) const {
    if (bypassSnap) return std::max(0.0, beat);
    return std::round(beat * 4.0) * 0.25; // 1/16th note (0.25 beat) snap
}

int AudioClipEditorPanel::findSegmentIndexAtBeat(const AudioClip& clip, double beat) const {
    if (clip.segments.empty()) return 0;
    for (size_t i = 0; i < clip.segments.size(); ++i) {
        const auto& s = clip.segments[i];
        if (beat >= s.startBeat - 1e-4 && beat <= s.startBeat + s.lengthBeats + 1e-4) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

void AudioClipEditorPanel::splitAtBeat(double clipRelativeBeat) {
    auto* c = getPrimaryClip();
    if (!c) return;
    if (onBeforeClipEdit) onBeforeClipEdit("Split Audio Section");
    if (ClipSegmentUtils::splitSegmentAtBeat(*c, clipRelativeBeat)) {
        applySegmentPatch(*c, "Split Audio Section");
        updateSegmentControls();
    }
    if (onAfterClipEdit) onAfterClipEdit("Split Audio Section");
}

void AudioClipEditorPanel::splitAtPlayheadOrCursor() {
    auto* c = getPrimaryClip();
    if (!c) return;
    const double targetBeat = (playheadBeat_ > 1e-4 && playheadBeat_ < c->lengthBeats - 1e-4)
        ? playheadBeat_
        : cursorBeat_;
    splitAtBeat(targetBeat);
}

void AudioClipEditorPanel::splitAtTransientsOrMarkers() {
    auto* c = getPrimaryClip();
    if (!c) return;

    std::vector<double> beats;
    if (!c->warpMarkers.empty()) {
        for (const auto& m : c->warpMarkers) {
            if (m.beatPosition > 1e-3 && m.beatPosition < c->lengthBeats - 1e-3) {
                beats.push_back(m.beatPosition);
            }
        }
    } else if (audioCache_) {
        double sr = 44100.0;
        if (auto raw = audioCache_->getRawBuffer(c->relativeFilePath, sr)) {
            auto detected = WarpEngine::detectTransients(*raw, sr, c->sourceBpm);
            for (const auto& m : detected) {
                if (m.beatPosition > 1e-3 && m.beatPosition < c->lengthBeats - 1e-3) {
                    beats.push_back(m.beatPosition);
                }
            }
        }
    }

    if (beats.empty()) return;
    if (onBeforeClipEdit) onBeforeClipEdit("Split at Transients");
    if (ClipSegmentUtils::splitSegmentsAtBeats(*c, beats) > 0) {
        applySegmentPatch(*c, "Split at Transients");
        updateSegmentControls();
    }
    if (onAfterClipEdit) onAfterClipEdit("Split at Transients");
}

void AudioClipEditorPanel::reverseSelectedSegments() {
    auto* c = getPrimaryClip();
    if (!c) return;
    if (selectedSegments_.empty() && c->segments.empty()) {
        selectedSegments_.insert(0);
    }
    if (selectedSegments_.empty()) return;

    if (onBeforeClipEdit) onBeforeClipEdit("Reverse Section");
    std::vector<size_t> idxs(selectedSegments_.begin(), selectedSegments_.end());
    if (ClipSegmentUtils::reverseSegments(*c, idxs)) {
        applySegmentPatch(*c, "Reverse Section");
        updateSegmentControls();
    }
    if (onAfterClipEdit) onAfterClipEdit("Reverse Section");
}

void AudioClipEditorPanel::toggleMuteSelectedSegments() {
    auto* c = getPrimaryClip();
    if (!c) return;
    if (selectedSegments_.empty() && c->segments.empty()) {
        selectedSegments_.insert(0);
    }
    if (selectedSegments_.empty()) return;

    if (onBeforeClipEdit) onBeforeClipEdit("Mute Section");
    std::vector<size_t> idxs(selectedSegments_.begin(), selectedSegments_.end());
    if (ClipSegmentUtils::toggleMuteSegments(*c, idxs)) {
        applySegmentPatch(*c, "Mute Section");
        updateSegmentControls();
    }
    if (onAfterClipEdit) onAfterClipEdit("Mute Section");
}

void AudioClipEditorPanel::deleteSelectedSegments() {
    auto* c = getPrimaryClip();
    if (!c || selectedSegments_.empty()) return;

    if (onBeforeClipEdit) onBeforeClipEdit("Delete Section");
    std::vector<size_t> idxs(selectedSegments_.begin(), selectedSegments_.end());
    if (ClipSegmentUtils::deleteSegments(*c, idxs, rippleDelete_)) {
        selectedSegments_.clear();
        applySegmentPatch(*c, "Delete Section");
        updateSegmentControls();
    }
    if (onAfterClipEdit) onAfterClipEdit("Delete Section");
}

void AudioClipEditorPanel::duplicateSelectedSegments() {
    auto* c = getPrimaryClip();
    if (!c) return;
    if (selectedSegments_.empty() && c->segments.empty()) {
        selectedSegments_.insert(0);
    }
    if (selectedSegments_.empty()) return;

    if (onBeforeClipEdit) onBeforeClipEdit("Duplicate Section");
    std::vector<size_t> idxs(selectedSegments_.begin(), selectedSegments_.end());
    if (ClipSegmentUtils::duplicateSegments(*c, idxs)) {
        applySegmentPatch(*c, "Duplicate Section");
        updateSegmentControls();
    }
    if (onAfterClipEdit) onAfterClipEdit("Duplicate Section");
}

void AudioClipEditorPanel::sliceToDrumRack() {
    auto* c = getPrimaryClip();
    if (!c || !audioCache_ || !onSliceToDrumRack) return;

    constexpr double kSampleRate = 44100.0;
    auto buf = audioCache_->getWarpedBufferForClip(*c, project_.bpm, kSampleRate);
    if (!buf || buf->getNumSamples() <= 0) return;

    const double effBpm = c->warped ? project_.bpm : c->sourceBpm;
    const double samplesPerBeat = (kSampleRate * 60.0) / std::max(20.0, effBpm);
    const double totalClipBeats = std::max(0.25, c->lengthBeats);

    struct SliceRange {
        double startBeat = 0.0;
        double lengthBeats = 0.25;
    };
    std::vector<SliceRange> ranges;

    if (c->segments.size() > 1) {
        for (const auto& s : c->segments) {
            if (!s.muted && s.lengthBeats > 0.02) {
                ranges.push_back({ s.startBeat, s.lengthBeats });
            }
        }
    } else if (!c->warpMarkers.empty()) {
        std::vector<double> pts;
        for (const auto& m : c->warpMarkers) {
            if (m.beatPosition >= 0.0 && m.beatPosition < totalClipBeats) {
                pts.push_back(m.beatPosition);
            }
        }
        std::sort(pts.begin(), pts.end());
        pts.erase(std::unique(pts.begin(), pts.end(), [](double a, double b) { return std::abs(a - b) < 1e-3; }), pts.end());
        if (pts.empty() || pts.front() > 1e-3) pts.insert(pts.begin(), 0.0);
        pts.push_back(totalClipBeats);
        for (size_t i = 0; i + 1 < pts.size(); ++i) {
            if (pts[i + 1] - pts[i] > 0.02) {
                ranges.push_back({ pts[i], pts[i + 1] - pts[i] });
            }
        }
    } else {
        auto transients = WarpEngine::detectTransients(*buf, kSampleRate, effBpm);
        std::vector<double> pts;
        for (const auto& m : transients) {
            if (m.beatPosition >= 0.0 && m.beatPosition < totalClipBeats) {
                pts.push_back(m.beatPosition);
            }
        }
        if (pts.size() >= 2) {
            if (pts.front() > 1e-3) pts.insert(pts.begin(), 0.0);
            pts.push_back(totalClipBeats);
            for (size_t i = 0; i + 1 < pts.size(); ++i) {
                if (pts[i + 1] - pts[i] > 0.02) {
                    ranges.push_back({ pts[i], pts[i + 1] - pts[i] });
                }
            }
        }
    }

    if (ranges.empty()) {
        const int numSlices = std::min(16, std::max(1, static_cast<int>(std::round(totalClipBeats))));
        const double step = totalClipBeats / static_cast<double>(numSlices);
        for (int i = 0; i < numSlices; ++i) {
            ranges.push_back({ i * step, step });
        }
    }

    if (ranges.size() > 16) {
        ranges.resize(16); // C1..D#2 (MIDI 36..51)
    }

    std::vector<std::pair<std::string, std::shared_ptr<juce::AudioBuffer<float>>>> slices;
    std::vector<double> sliceBeats;
    std::vector<double> sliceLengths;
    const int numCh = std::max(1, buf->getNumChannels());
    const int totalSamples = buf->getNumSamples();
    const int declickSamples = static_cast<int>(std::round(kSampleRate * 0.003)); // 3 ms de-click fade

    for (size_t i = 0; i < ranges.size(); ++i) {
        const int s0 = std::clamp(static_cast<int>(std::round(ranges[i].startBeat * samplesPerBeat)), 0, totalSamples - 1);
        const int s1 = std::clamp(static_cast<int>(std::round((ranges[i].startBeat + ranges[i].lengthBeats) * samplesPerBeat)), s0 + 1, totalSamples);
        const int len = s1 - s0;
        if (len <= 0) continue;

        auto sliceBuf = std::make_shared<juce::AudioBuffer<float>>(numCh, len);
        for (int ch = 0; ch < numCh; ++ch) {
            sliceBuf->copyFrom(ch, 0, *buf, ch, s0, len);
        }

        const int fade = std::min(declickSamples, len / 4);
        if (fade > 0) {
            for (int ch = 0; ch < numCh; ++ch) {
                float* ptr = sliceBuf->getWritePointer(ch);
                for (int k = 0; k < fade; ++k) {
                    const float g = static_cast<float>(k) / static_cast<float>(fade);
                    ptr[k] *= g;
                    ptr[len - 1 - k] *= g;
                }
            }
        }

        const std::string sliceName = c->name + " Slice " + std::to_string(i + 1);
        slices.emplace_back(sliceName, std::move(sliceBuf));
        sliceBeats.push_back(ranges[i].startBeat);
        sliceLengths.push_back(ranges[i].lengthBeats);
    }

    if (!slices.empty()) {
        onSliceToDrumRack(*c, slices, kSampleRate, sliceBeats, sliceLengths);
    }
}

void AudioClipEditorPanel::showWaveformContextMenu(juce::Point<int> screenPos) {
    juce::PopupMenu menu;
    menu.addItem(1, "Split at Cursor (Ctrl+E)");
    menu.addItem(2, "Split at Transient / Warp Markers");
    menu.addSeparator();
    menu.addItem(3, "Reverse Section (R)", !selectedSegments_.empty());
    menu.addItem(4, "Mute Section (0)", !selectedSegments_.empty());
    menu.addItem(5, "Duplicate Section (Ctrl+D)", !selectedSegments_.empty());
    menu.addItem(6, rippleDelete_ ? "Ripple Delete Section (Del)" : "Delete Section (Del)", !selectedSegments_.empty());
    menu.addSeparator();
    menu.addItem(7, "Slice to Drum Rack", onSliceToDrumRack != nullptr);

    menu.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea({ screenPos.x, screenPos.y, 1, 1 }),
                       [this](int result) {
                           switch (result) {
                               case 1: splitAtPlayheadOrCursor(); break;
                               case 2: splitAtTransientsOrMarkers(); break;
                               case 3: reverseSelectedSegments(); break;
                               case 4: toggleMuteSelectedSegments(); break;
                               case 5: duplicateSelectedSegments(); break;
                               case 6: deleteSelectedSegments(); break;
                               case 7: sliceToDrumRack(); break;
                               default: break;
                           }
                       });
}

void AudioClipEditorPanel::paint(juce::Graphics& g) {
    g.fillAll(Palette::panelBg);
    g.setColour(Palette::border);
    g.drawLine(0.0f, 0.0f, static_cast<float>(getWidth()), 0.0f);

    if (tuningTabActive_) return;

    const auto wf = getWaveformBounds();
    const auto ruler = getRulerBounds();
    const auto body = getWaveformBodyBounds();

    g.setColour(Palette::recessedBg);
    g.fillRoundedRectangle(wf.toFloat(), 4.0f);

    auto* primaryClip = getPrimaryClip();
    const double totalBeats = primaryClip ? std::max(0.25, primaryClip->lengthBeats) : 16.0;

    // Beat Ruler
    g.setColour(Palette::cardBg);
    g.fillRect(ruler);
    g.setColour(Palette::border);
    g.drawLine(static_cast<float>(ruler.getX()), static_cast<float>(ruler.getBottom()),
               static_cast<float>(ruler.getRight()), static_cast<float>(ruler.getBottom()));

    const double step = (totalBeats > 32.0) ? 4.0 : (totalBeats > 16.0 ? 2.0 : 1.0);
    g.setFont(juce::FontOptions(9.5f));
    for (double b = 0.0; b <= totalBeats + 1e-4; b += step) {
        const int tx = beatToX(b, ruler, totalBeats);
        const bool isBar = std::fmod(b, 4.0) < 1e-3;
        g.setColour(isBar ? Palette::textPrimary.withAlpha(0.55f) : Palette::border);
        g.drawVerticalLine(tx, static_cast<float>(isBar ? ruler.getY() + 2 : ruler.getY() + 9),
                           static_cast<float>(ruler.getBottom()));
        if (isBar || totalBeats <= 16.0) {
            g.setColour(Palette::textMuted);
            const int bar = static_cast<int>(std::floor(b / 4.0)) + 1;
            const int beatInBar = static_cast<int>(std::floor(std::fmod(b, 4.0))) + 1;
            const juce::String lbl = (beatInBar == 1) ? juce::String(bar)
                                                      : (juce::String(bar) + "." + juce::String(beatInBar));
            g.drawText(lbl, tx + 2, ruler.getY() + 1, 28, ruler.getHeight() - 2, juce::Justification::left, false);
        }
        // Subtle grid line in waveform body
        g.setColour(Palette::border.withAlpha(isBar ? 0.45f : 0.20f));
        g.drawVerticalLine(tx, static_cast<float>(body.getY()), static_cast<float>(body.getBottom()));
    }

    // Time-range selection highlight
    if (selRangeStartBeat_ >= 0.0 && selRangeEndBeat_ > selRangeStartBeat_) {
        const int x0 = beatToX(selRangeStartBeat_, body, totalBeats);
        const int x1 = beatToX(selRangeEndBeat_, body, totalBeats);
        g.setColour(Palette::accentTeal.withAlpha(0.16f));
        g.fillRect(x0, body.getY(), std::max(2, x1 - x0), body.getHeight());
    }

    // Segment backgrounds & selection highlights
    if (primaryClip && !primaryClip->segments.empty()) {
        for (size_t i = 0; i < primaryClip->segments.size(); ++i) {
            const auto& seg = primaryClip->segments[i];
            const int sx0 = beatToX(seg.startBeat, body, totalBeats);
            const int sx1 = beatToX(seg.startBeat + seg.lengthBeats, body, totalBeats);
            const juce::Rectangle<int> segRect(sx0, body.getY(), std::max(2, sx1 - sx0), body.getHeight());

            const bool isSel = selectedSegments_.count(i) > 0;
            if (seg.muted) {
                g.setColour(Palette::canvasBg.withAlpha(0.55f));
                g.fillRect(segRect);
            } else if (isSel) {
                g.setColour(Palette::accentAmber.withAlpha(0.14f));
                g.fillRect(segRect);
            }

            if (isSel) {
                g.setColour(Palette::accentAmber.withAlpha(0.85f));
                g.drawRect(segRect, 1);
            }
        }
    }

    // Real waveform rendering from AudioClipCache (fallback to stylized if unavailable)
    const int midY = body.getCentreY();
    std::shared_ptr<const juce::AudioBuffer<float>> buf;
    if (primaryClip && audioCache_) {
        double sr = 44100.0;
        buf = audioCache_->getWarpedBufferForClip(*primaryClip, project_.bpm, sr);
        if (!buf) buf = audioCache_->getRawBuffer(primaryClip->relativeFilePath, sr);
    }

    g.setColour(Palette::accentAmber.withAlpha(0.85f));
    if (buf && buf->getNumSamples() > 0) {
        const int numSamples = buf->getNumSamples();
        const float* ch0 = buf->getReadPointer(0);
        const int w = std::max(1, body.getWidth() - 8);
        for (int px = 0; px < w; ++px) {
            const int s0 = static_cast<int>((static_cast<int64_t>(px) * numSamples) / w);
            const int s1 = std::max(s0 + 1, static_cast<int>((static_cast<int64_t>(px + 1) * numSamples) / w));
            float peak = 0.0f;
            const int stepSamples = std::max(1, (s1 - s0) / 32);
            for (int s = s0; s < s1 && s < numSamples; s += stepSamples) {
                peak = std::max(peak, std::abs(ch0[s]));
            }
            const int h = std::max(1, static_cast<int>(std::min(1.0f, peak) * body.getHeight() * 0.44f));
            g.drawVerticalLine(body.getX() + 4 + px, static_cast<float>(midY - h), static_cast<float>(midY + h));
        }
    } else {
        for (int x = body.getX() + 4; x < body.getRight() - 4; x += 2) {
            const float t = static_cast<float>(x - body.getX()) / static_cast<float>(std::max(1, body.getWidth()));
            const float env = 0.2f + 0.7f * std::abs(std::sin(t * 28.0f) * std::cos(t * 9.0f));
            const int h = static_cast<int>(env * body.getHeight() * 0.42f);
            g.drawVerticalLine(x, static_cast<float>(midY - h), static_cast<float>(midY + h));
        }
    }

    // Segment chop boundaries & per-segment status badges
    if (primaryClip && !primaryClip->segments.empty()) {
        g.setFont(juce::FontOptions(9.5f, juce::Font::bold));
        for (size_t i = 0; i < primaryClip->segments.size(); ++i) {
            const auto& seg = primaryClip->segments[i];
            const int sx0 = beatToX(seg.startBeat, body, totalBeats);
            const int sx1 = beatToX(seg.startBeat + seg.lengthBeats, body, totalBeats);
            if (i > 0) {
                g.setColour(Palette::textPrimary.withAlpha(0.75f));
                g.drawVerticalLine(sx0, static_cast<float>(body.getY()), static_cast<float>(body.getBottom()));
            }

            if (sx1 - sx0 >= 28) {
                int badgeX = sx0 + 4;
                const int badgeY = body.getY() + 4;
                auto drawBadge = [&](const juce::String& text, juce::Colour col) {
                    const int bw = std::max(24, text.length() * 6 + 8);
                    if (badgeX + bw > sx1 - 2) return;
                    g.setColour(col.withAlpha(0.85f));
                    g.fillRoundedRectangle(static_cast<float>(badgeX), static_cast<float>(badgeY),
                                           static_cast<float>(bw), 14.0f, 3.0f);
                    g.setColour(Palette::recessedBg);
                    g.drawText(text, badgeX, badgeY, bw, 14, juce::Justification::centred, false);
                    badgeX += bw + 3;
                };

                if (seg.muted) drawBadge("MUTE", Palette::accentRed);
                if (seg.reversed) drawBadge("REV", Palette::accentTeal);
                if (seg.pitchSemitones != 0) {
                    drawBadge((seg.pitchSemitones > 0 ? "+" : "") + juce::String(seg.pitchSemitones) + "st", Palette::accentAmber);
                }
                if (std::abs(seg.gainDb) > 0.15f) {
                    drawBadge((seg.gainDb > 0 ? "+" : "") + juce::String(seg.gainDb, 1) + "dB", Palette::textPrimary);
                }
            }
        }
    }

    // Warp / slice markers
    if (primaryClip) {
        for (const auto& m : primaryClip->warpMarkers) {
            if (m.beatPosition < 0.0 || m.beatPosition > totalBeats) continue;
            const int mx = beatToX(m.beatPosition, body, totalBeats);
            g.setColour(m.isAutoDetected ? Palette::accentTeal : Palette::accentAmber);
            g.drawVerticalLine(mx, static_cast<float>(body.getY()), static_cast<float>(body.getBottom()));
            g.fillRect(mx - 4, body.getY(), 8, 8);
        }
    }

    // Cursor line
    if (cursorBeat_ >= 0.0 && cursorBeat_ <= totalBeats) {
        const int cx = beatToX(cursorBeat_, wf, totalBeats);
        g.setColour(Palette::accentTeal.withAlpha(0.9f));
        g.drawVerticalLine(cx, static_cast<float>(wf.getY()), static_cast<float>(wf.getBottom()));
    }

    // Playhead line
    if (playheadBeat_ >= 0.0 && playheadBeat_ <= totalBeats) {
        const int px = beatToX(playheadBeat_, wf, totalBeats);
        g.setColour(Palette::accentGreen);
        g.drawVerticalLine(px, static_cast<float>(wf.getY()), static_cast<float>(wf.getBottom()));
    }

    // Knife hover guide
    if (knifeMode_ && hoverKnifeBeat_ > 0.0 && hoverKnifeBeat_ < totalBeats) {
        const int kx = beatToX(hoverKnifeBeat_, body, totalBeats);
        g.setColour(Palette::accentRed.withAlpha(0.9f));
        g.drawVerticalLine(kx, static_cast<float>(body.getY()), static_cast<float>(body.getBottom()));
    }

    g.setColour(Palette::border);
    g.drawRoundedRectangle(wf.toFloat(), 4.0f, 1.0f);
}

void AudioClipEditorPanel::setActiveTab(bool tuningTab) {
    tuningTabActive_ = tuningTab;
    warpTabBtn_.setColour(juce::TextButton::buttonColourId, !tuningTab ? Palette::accentTeal.withAlpha(0.28f) : Palette::recessedBg);
    warpTabBtn_.setColour(juce::TextButton::textColourOffId, !tuningTab ? Palette::accentTeal : Palette::textMuted);
    tuningTabBtn_.setColour(juce::TextButton::buttonColourId, tuningTab ? Palette::accentAmber.withAlpha(0.28f) : Palette::recessedBg);
    tuningTabBtn_.setColour(juce::TextButton::textColourOffId, tuningTab ? Palette::accentAmber : Palette::textMuted);

    const bool wVis = !tuningTab;
    knifeBtn_.setVisible(wVis);
    splitCursorBtn_.setVisible(wVis);
    splitTransientsBtn_.setVisible(wVis);
    reverseSegBtn_.setVisible(wVis);
    muteSegBtn_.setVisible(wVis);
    dupSegBtn_.setVisible(wVis);
    delSegBtn_.setVisible(wVis);
    rippleBtn_.setVisible(wVis);
    sliceToDrumRackBtn_.setVisible(wVis);
    pitchLabel_.setVisible(wVis);
    pitchSlider_.setVisible(wVis);
    detectedBpmLabel_.setVisible(wVis);
    detectBpmBtn_.setVisible(wVis);
    bpmLabel_.setVisible(wVis);
    bpmSlider_.setVisible(wVis);
    halfBpmBtn_.setVisible(wVis);
    doubleBpmBtn_.setVisible(wVis);
    warpToggleBtn_.setVisible(wVis);
    warpModeCombo_.setVisible(wVis);
    clipKeyCombo_.setVisible(wVis);
    detectKeyBtn_.setVisible(wVis);
    scaleAdherenceBtn_.setVisible(wVis);
    gainSlider_.setVisible(wVis);
    segHeaderLabel_.setVisible(wVis);
    segPitchLabel_.setVisible(wVis);
    segPitchSlider_.setVisible(wVis);
    segGainLabel_.setVisible(wVis);
    segGainSlider_.setVisible(wVis);

    tuneEnableBtn_.setVisible(tuningTab);
    tuneAnalyzeBtn_.setVisible(tuningTab);
    tuneScaleSnapBtn_.setVisible(tuningTab);
    tuneCenterSlider_.setVisible(tuningTab);
    tuneDriftSlider_.setVisible(tuningTab);
    for (auto& b : tuneToolBtns_) b.setVisible(tuningTab);
    tuneResetBtn_.setVisible(tuningTab);
    if (tuningCanvas_) tuningCanvas_->setVisible(tuningTab);

    if (tuningTab) {
        syncTuningCanvasFromClip();
        if (auto* c = getPrimaryClip()) {
            if (c->tuning.enabled && c->tuning.blobs.empty()) {
                runBackgroundVocalAnalysis();
            }
        }
    }
    resized();
    repaint();
}

void AudioClipEditorPanel::syncTuningCanvasFromClip() {
    auto* c = getPrimaryClip();
    tuneEnableBtn_.setToggleState(c ? c->tuning.enabled : false, juce::dontSendNotification);
    tuneCenterSlider_.setValue(c ? c->tuning.globalPitchCenter : 0.0, juce::dontSendNotification);
    tuneDriftSlider_.setValue(c ? c->tuning.globalPitchDrift : 0.0, juce::dontSendNotification);
    std::shared_ptr<const juce::AudioBuffer<float>> raw;
    double sr = 44100.0;
    if (c && audioCache_) raw = audioCache_->getRawBuffer(c->relativeFilePath, sr);
    if (tuningCanvas_) tuningCanvas_->setClipData(c, raw, sr);
}

void AudioClipEditorPanel::runBackgroundVocalAnalysis() {
    auto* c = getPrimaryClip();
    if (!c || !audioCache_) return;
    double sr = 44100.0;
    auto raw = audioCache_->getRawBuffer(c->relativeFilePath, sr);
    if (!raw || raw->getNumSamples() <= 0) return;

    const std::string clipId = c->id;
    if (tuningCanvas_) tuningCanvas_->setAnalyzing(true, 0.25);

    juce::Component::SafePointer<AudioClipEditorPanel> safeThis(this);
    juce::Thread::launch([safeThis, raw, sr, clipId]() {
        auto result = VocalNoteAnalyzer::analyzeAudioBuffer(*raw, sr);
        juce::MessageManager::callAsync([safeThis, result = std::move(result), clipId]() mutable {
            if (!safeThis) return;
            if (auto* clip = safeThis->project_.findAudioClipById(clipId)) {
                clip->tuning.enabled = true;
                clip->tuning.blobs = std::move(result.blobs);
                clip->tuning.analyzedKeyRootMidi = static_cast<int>(safeThis->project_.projectKey.root);
                clip->tuning.analyzedScaleType = static_cast<int>(safeThis->project_.projectKey.scale);
            }
            if (safeThis->audioCache_) safeThis->audioCache_->invalidateTunedCache();
            if (safeThis->tuningCanvas_) safeThis->tuningCanvas_->setAnalyzing(false, 1.0);
            safeThis->syncTuningCanvasFromClip();
            if (safeThis->onClipMutated) safeThis->onClipMutated();
        });
    });
}

void AudioClipEditorPanel::resized() {
    auto area = getLocalBounds();
    auto topBar = area.removeFromTop(28).reduced(6, 3);
    warpTabBtn_.setBounds(topBar.removeFromLeft(88));
    topBar.removeFromLeft(3);
    tuningTabBtn_.setBounds(topBar.removeFromLeft(64));
    topBar.removeFromLeft(6);
    titleLabel_.setBounds(topBar.removeFromLeft(150));

    popOutBtn_.setBounds(topBar.removeFromRight(22));
    topBar.removeFromRight(4);
    scopeBtn_.setBounds(topBar.removeFromRight(80));
    topBar.removeFromRight(8);

    if (tuningTabActive_) {
        auto placeT = [&](juce::Component& comp, int w) {
            comp.setBounds(topBar.removeFromLeft(w));
            topBar.removeFromLeft(3);
        };
        placeT(tuneEnableBtn_, 88);
        placeT(tuneAnalyzeBtn_, 74);
        placeT(tuneScaleSnapBtn_, 72);
        placeT(tuneCenterSlider_, 110);
        placeT(tuneDriftSlider_, 110);
        for (auto& b : tuneToolBtns_) placeT(b, 42);
        placeT(tuneResetBtn_, 64);

        if (tuningCanvas_) tuningCanvas_->setBounds(area.reduced(4, 2));
        return;
    }

    // Editing toolbar buttons
    auto placeBtn = [&](juce::Component& comp, int w) {
        comp.setBounds(topBar.removeFromLeft(w));
        topBar.removeFromLeft(3);
    };
    placeBtn(knifeBtn_, 26);
    placeBtn(splitCursorBtn_, 46);
    splitTransientsBtn_.setButtonText("Slices");
    placeBtn(splitTransientsBtn_, 54);
    placeBtn(reverseSegBtn_, 26);
    placeBtn(muteSegBtn_, 26);
    placeBtn(dupSegBtn_, 38);
    placeBtn(delSegBtn_, 26);
    placeBtn(rippleBtn_, 52);
    placeBtn(sliceToDrumRackBtn_, 26);

    auto sidebar = area.removeFromLeft(252).reduced(8, 3);
    auto row1 = sidebar.removeFromTop(20);
    pitchLabel_.setBounds(row1.removeFromLeft(40));
    pitchSlider_.setBounds(row1);
    sidebar.removeFromTop(2);

    auto detBpmRow = sidebar.removeFromTop(18);
    detectBpmBtn_.setBounds(detBpmRow.removeFromRight(48));
    detBpmRow.removeFromRight(4);
    detectedBpmLabel_.setBounds(detBpmRow);
    sidebar.removeFromTop(2);

    auto bpmRow = sidebar.removeFromTop(20);
    bpmLabel_.setBounds(bpmRow.removeFromLeft(34));
    doubleBpmBtn_.setBounds(bpmRow.removeFromRight(28));
    bpmRow.removeFromRight(2);
    halfBpmBtn_.setBounds(bpmRow.removeFromRight(28));
    bpmRow.removeFromRight(3);
    bpmSlider_.setBounds(bpmRow);
    sidebar.removeFromTop(3);

    auto warpRow = sidebar.removeFromTop(20);
    warpToggleBtn_.setBounds(warpRow.removeFromLeft(52));
    warpRow.removeFromLeft(4);
    warpModeCombo_.setBounds(warpRow);
    sidebar.removeFromTop(3);
    auto keyRow = sidebar.removeFromTop(20);
    detectKeyBtn_.setBounds(keyRow.removeFromRight(76));
    keyRow.removeFromRight(4);
    clipKeyCombo_.setBounds(keyRow);
    sidebar.removeFromTop(3);
    scaleAdherenceBtn_.setBounds(sidebar.removeFromTop(20));
    sidebar.removeFromTop(3);
    gainSlider_.setBounds(sidebar.removeFromTop(26));
    sidebar.removeFromTop(4);

    // Per-section controls
    segHeaderLabel_.setBounds(sidebar.removeFromTop(14));
    sidebar.removeFromTop(2);
    auto secRow1 = sidebar.removeFromTop(20);
    segPitchLabel_.setBounds(secRow1.removeFromLeft(56));
    segPitchSlider_.setBounds(secRow1);
    sidebar.removeFromTop(2);
    auto secRow2 = sidebar.removeFromTop(20);
    segGainLabel_.setBounds(secRow2.removeFromLeft(56));
    segGainSlider_.setBounds(secRow2);
}

void AudioClipEditorPanel::mouseDoubleClick(const juce::MouseEvent& e) {
    const auto body = getWaveformBodyBounds();
    auto* c = getPrimaryClip();
    if (!c || !body.contains(e.getPosition()) || knifeMode_) return;

    const double beatPos = xToBeat(e.x, body, c->lengthBeats);
    if (onBeforeClipEdit) onBeforeClipEdit("Add Warp Marker");
    c->warpMarkers.push_back({ static_cast<int64_t>(beatPos * 22050.0), beatPos, false });
    applyWarpMarkersPatch(*c, "Add Warp Marker");
    if (onAfterClipEdit) onAfterClipEdit("Add Warp Marker");
}

void AudioClipEditorPanel::mouseDown(const juce::MouseEvent& e) {
    grabKeyboardFocus();
    auto* c = getPrimaryClip();
    if (!c) return;

    const auto ruler = getRulerBounds();
    const auto body = getWaveformBodyBounds();
    const double totalBeats = std::max(0.25, c->lengthBeats);

    if (e.mods.isPopupMenu() && getWaveformBounds().contains(e.getPosition())) {
        showWaveformContextMenu(e.getScreenPosition());
        return;
    }

    if (ruler.contains(e.getPosition())) {
        cursorBeat_ = snapBeat(xToBeat(e.x, ruler, totalBeats), e.mods.isShiftDown());
        repaint();
        return;
    }

    if (!body.contains(e.getPosition())) return;

    const double clickBeat = xToBeat(e.x, body, totalBeats);

    if (knifeMode_) {
        const double splitBeat = snapBeat(clickBeat, e.mods.isShiftDown());
        splitAtBeat(splitBeat);
        return;
    }

    // Check warp marker hit first
    for (size_t i = 0; i < c->warpMarkers.size(); ++i) {
        const int mx = beatToX(c->warpMarkers[i].beatPosition, body, totalBeats);
        if (std::abs(e.x - mx) <= 6) {
            if (e.mods.isRightButtonDown()) {
                if (onBeforeClipEdit) onBeforeClipEdit("Remove Warp Marker");
                c->warpMarkers.erase(c->warpMarkers.begin() + static_cast<ptrdiff_t>(i));
                applyWarpMarkersPatch(*c, "Remove Warp Marker");
                if (onAfterClipEdit) onAfterClipEdit("Remove Warp Marker");
                return;
            }
            if (onBeforeClipEdit) onBeforeClipEdit("Move Warp Marker");
            draggingMarkerIdx_ = static_cast<int>(i);
            return;
        }
    }

    // Select segment and begin potential time-range drag
    cursorBeat_ = snapBeat(clickBeat, e.mods.isShiftDown());
    const int segIdx = findSegmentIndexAtBeat(*c, clickBeat);
    if (!e.mods.isShiftDown() && !e.mods.isCommandDown()) {
        selectedSegments_.clear();
    }
    if (segIdx >= 0) {
        const size_t uIdx = static_cast<size_t>(segIdx);
        if (e.mods.isCommandDown() && selectedSegments_.count(uIdx) > 0) {
            selectedSegments_.erase(uIdx);
        } else {
            selectedSegments_.insert(uIdx);
        }
    }

    isDraggingRange_ = true;
    dragRangeAnchorBeat_ = clickBeat;
    selRangeStartBeat_ = -1.0;
    selRangeEndBeat_ = -1.0;
    updateSegmentControls();
    repaint();
}

void AudioClipEditorPanel::mouseDrag(const juce::MouseEvent& e) {
    auto* c = getPrimaryClip();
    const auto body = getWaveformBodyBounds();
    if (!c) return;

    const double totalBeats = std::max(0.25, c->lengthBeats);

    if (draggingMarkerIdx_ >= 0 && draggingMarkerIdx_ < static_cast<int>(c->warpMarkers.size())) {
        const double beatPos = xToBeat(e.x, body, totalBeats);
        c->warpMarkers[static_cast<size_t>(draggingMarkerIdx_)].beatPosition = beatPos;
        c->warpMarkers[static_cast<size_t>(draggingMarkerIdx_)].isAutoDetected = false;
        repaint();
        return;
    }

    if (isDraggingRange_) {
        const double curBeat = xToBeat(e.x, body, totalBeats);
        if (std::abs(curBeat - dragRangeAnchorBeat_) > 0.05) {
            selRangeStartBeat_ = std::min(dragRangeAnchorBeat_, curBeat);
            selRangeEndBeat_ = std::max(dragRangeAnchorBeat_, curBeat);

            selectedSegments_.clear();
            if (c->segments.empty()) {
                selectedSegments_.insert(0);
            } else {
                for (size_t i = 0; i < c->segments.size(); ++i) {
                    const auto& s = c->segments[i];
                    if (s.startBeat + s.lengthBeats > selRangeStartBeat_ && s.startBeat < selRangeEndBeat_) {
                        selectedSegments_.insert(i);
                    }
                }
            }
            updateSegmentControls();
            repaint();
        }
    }
}

void AudioClipEditorPanel::mouseUp(const juce::MouseEvent&) {
    if (draggingMarkerIdx_ >= 0) {
        if (auto* c = getPrimaryClip()) {
            applyWarpMarkersPatch(*c, "Move Warp Marker");
        }
        if (onAfterClipEdit) onAfterClipEdit("Move Warp Marker");
    }
    draggingMarkerIdx_ = -1;
    isDraggingRange_ = false;
}

void AudioClipEditorPanel::mouseMove(const juce::MouseEvent& e) {
    const auto body = getWaveformBodyBounds();
    if (knifeMode_ && body.contains(e.getPosition())) {
        setMouseCursor(juce::MouseCursor::CrosshairCursor);
        if (const auto* c = getPrimaryClip()) {
            hoverKnifeBeat_ = snapBeat(xToBeat(e.x, body, c->lengthBeats), e.mods.isShiftDown());
            repaint();
        }
    } else {
        setMouseCursor(juce::MouseCursor::NormalCursor);
        if (hoverKnifeBeat_ >= 0.0) {
            hoverKnifeBeat_ = -1.0;
            repaint();
        }
    }
}

void AudioClipEditorPanel::mouseExit(const juce::MouseEvent&) {
    setMouseCursor(juce::MouseCursor::NormalCursor);
    if (hoverKnifeBeat_ >= 0.0) {
        hoverKnifeBeat_ = -1.0;
        repaint();
    }
}

bool AudioClipEditorPanel::keyPressed(const juce::KeyPress& key) {
    if (key == juce::KeyPress('e', juce::ModifierKeys::commandModifier, 0)) {
        splitAtPlayheadOrCursor();
        return true;
    }
    if (key == juce::KeyPress('d', juce::ModifierKeys::commandModifier, 0)) {
        duplicateSelectedSegments();
        return true;
    }
    if (key == juce::KeyPress('r', juce::ModifierKeys::noModifiers, 0) || key.getTextCharacter() == 'r' || key.getTextCharacter() == 'R') {
        reverseSelectedSegments();
        return true;
    }
    if (key.getTextCharacter() == '0') {
        toggleMuteSelectedSegments();
        return true;
    }
    if (key == juce::KeyPress::deleteKey || key == juce::KeyPress::backspaceKey) {
        deleteSelectedSegments();
        return true;
    }
    return false;
}

} // namespace angeldaw
