#include "MultiSamplerUi.h"
#include "../theme/AngelDawLookAndFeel.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

namespace {
bool isBlackKey(int midi) noexcept {
    const int pc = midi % 12;
    return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
}

juce::String midiNoteName(int midi) {
    static constexpr const char* kNames[] = {
        "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"
    };
    const int clamped = std::clamp(midi, 0, 127);
    const int octave = (clamped / 12) - 1;
    return juce::String(kNames[clamped % 12]) + juce::String(octave);
}

juce::Colour zoneColourForIndex(int idx) noexcept {
    static constexpr uint32_t kPalette[] = {
        0xff4EA8A1, // Teal
        0xffE09F3E, // Amber
        0xff6FA86E, // Green
        0xff5B9BD5, // Steel Blue
        0xffB07CC6, // Violet
        0xffD97B59  // Terracotta
    };
    return juce::Colour(kPalette[static_cast<size_t>(std::abs(idx)) % 6]);
}

bool isSupportedAudioPath(const juce::String& path) {
    const auto ext = juce::File(path).getFileExtension().toLowerCase();
    return ext == ".wav" || ext == ".aif" || ext == ".aiff"
        || ext == ".flac" || ext == ".ogg" || ext == ".mp3";
}

void drawCard(juce::Graphics& g, juce::Rectangle<int> bounds, const juce::String& title) {
    auto bf = bounds.toFloat();
    g.setColour(Palette::cardBg);
    g.fillRoundedRectangle(bf, 6.0f);
    g.setColour(Palette::border);
    g.drawRoundedRectangle(bf.reduced(0.5f), 6.0f, 1.0f);

    if (title.isNotEmpty()) {
        g.setColour(Palette::textMuted);
        g.setFont(Typography::fontMicro(true));
        g.drawText(title, bounds.getX() + 8, bounds.getY() + 4, bounds.getWidth() - 16, 13,
                   juce::Justification::centredLeft, true);
    }
}
} // namespace

// =============================================================================
// MultiSamplerStripViz
// =============================================================================
MultiSamplerStripViz::MultiSamplerStripViz(MultiSamplerDevice& device)
    : device_(device) {
    startTimerHz(15);
}

MultiSamplerStripViz::~MultiSamplerStripViz() {
    stopTimer();
}

void MultiSamplerStripViz::timerCallback() {
    const int zCount = device_.getZoneCount();
    const int trigId = device_.getLastTriggeredZoneId();
    if (zCount != lastZoneCount_ || trigId != lastTriggeredId_) {
        lastZoneCount_ = zCount;
        lastTriggeredId_ = trigId;
        repaint();
    }
}

void MultiSamplerStripViz::paint(juce::Graphics& g) {
    auto b = getLocalBounds().toFloat();
    g.setColour(Palette::recessedBg);
    g.fillRoundedRectangle(b, 4.0f);
    g.setColour(Palette::border);
    g.drawRoundedRectangle(b.reduced(0.5f), 4.0f, 1.0f);

    auto inner = getLocalBounds().reduced(3);
    auto kbRect = inner.removeFromBottom(8);
    const float keyW = static_cast<float>(kbRect.getWidth()) / 128.0f;

    // Mini keyboard strip
    for (int k = 0; k < 128; ++k) {
        const float x = static_cast<float>(kbRect.getX()) + static_cast<float>(k) * keyW;
        g.setColour(isBlackKey(k) ? juce::Colour(0xff1A1D22) : juce::Colour(0xff3C424D));
        g.fillRect(x, static_cast<float>(kbRect.getY()), std::max(1.0f, keyW - 0.3f), static_cast<float>(kbRect.getHeight()));
    }

    const auto zones = device_.getZonesSnapshot();
    const int trigId = device_.getLastTriggeredZoneId();

    if (zones.empty()) {
        g.setColour(Palette::textMuted);
        g.setFont(Typography::fontMicro());
        g.drawText("EMPTY - DROP SAMPLES", inner, juce::Justification::centred, true);
    } else {
        const float areaW = static_cast<float>(inner.getWidth());
        const float areaH = static_cast<float>(inner.getHeight());
        for (size_t i = 0; i < zones.size(); ++i) {
            const auto& z = zones[i];
            const float x0 = static_cast<float>(inner.getX()) + (static_cast<float>(z.lowKey) / 128.0f) * areaW;
            const float x1 = static_cast<float>(inner.getX()) + (static_cast<float>(z.highKey + 1) / 128.0f) * areaW;
            const float yTop = static_cast<float>(inner.getY()) + (1.0f - static_cast<float>(z.highVel) / 127.0f) * areaH;
            const float yBot = static_cast<float>(inner.getY()) + (1.0f - static_cast<float>(z.lowVel - 1) / 127.0f) * areaH;

            const bool isTrig = (z.id == trigId);
            const auto col = isTrig ? Palette::accentAmber : zoneColourForIndex(static_cast<int>(i));
            g.setColour(col.withAlpha(isTrig ? 0.78f : 0.45f));
            g.fillRect(x0, yTop, std::max(2.0f, x1 - x0), std::max(2.0f, yBot - yTop));
            g.setColour(col.brighter(0.25f));
            g.drawRect(x0, yTop, std::max(2.0f, x1 - x0), std::max(2.0f, yBot - yTop), 0.75f);
        }
    }

    // Zone count badge
    const juce::String badgeText = zones.empty() ? "0 ZONES" : (juce::String(zones.size()) + " ZONES");
    auto badgeRect = juce::Rectangle<int>(inner.getRight() - 56, inner.getY() + 1, 54, 13);
    g.setColour(Palette::panelBg.withAlpha(0.85f));
    g.fillRoundedRectangle(badgeRect.toFloat(), 3.0f);
    g.setColour(Palette::accentTeal);
    g.setFont(Typography::fontMicro(true));
    g.drawText(badgeText, badgeRect, juce::Justification::centred, false);
}

// =============================================================================
// KeyzoneVelocityEditor
// =============================================================================
MultiSamplerPopOutView::KeyzoneVelocityEditor::KeyzoneVelocityEditor(MultiSamplerDevice& device)
    : device_(device) {
}

void MultiSamplerPopOutView::KeyzoneVelocityEditor::setZones(const std::vector<MultiSamplerDevice::SampleZone>& zones) {
    zones_ = zones;
    repaint();
}

void MultiSamplerPopOutView::KeyzoneVelocityEditor::setSelectedZoneId(int zoneId) {
    if (selectedZoneId_ != zoneId) {
        selectedZoneId_ = zoneId;
        repaint();
    }
}

void MultiSamplerPopOutView::KeyzoneVelocityEditor::setTriggeredZoneId(int zoneId) {
    if (triggeredZoneId_ != zoneId) {
        triggeredZoneId_ = zoneId;
        repaint();
    }
}

juce::Rectangle<float> MultiSamplerPopOutView::KeyzoneVelocityEditor::getGridBounds() const noexcept {
    auto b = getLocalBounds().toFloat().reduced(2.0f);
    b.removeFromBottom(22.0f);
    return b;
}

juce::Rectangle<float> MultiSamplerPopOutView::KeyzoneVelocityEditor::getKeyboardBounds() const noexcept {
    auto b = getLocalBounds().toFloat().reduced(2.0f);
    return b.removeFromBottom(22.0f);
}

juce::Rectangle<float> MultiSamplerPopOutView::KeyzoneVelocityEditor::zoneToRect(
    const MultiSamplerDevice::SampleZone& z) const noexcept {
    const auto grid = getGridBounds();
    const float keyW = grid.getWidth() / 128.0f;
    const float x0 = grid.getX() + static_cast<float>(z.lowKey) * keyW;
    const float x1 = grid.getX() + static_cast<float>(z.highKey + 1) * keyW;
    const float yTop = grid.getY() + (1.0f - static_cast<float>(z.highVel) / 127.0f) * grid.getHeight();
    const float yBot = grid.getY() + (1.0f - static_cast<float>(z.lowVel - 1) / 127.0f) * grid.getHeight();
    return juce::Rectangle<float>(x0, yTop, std::max(4.0f, x1 - x0), std::max(4.0f, yBot - yTop));
}

int MultiSamplerPopOutView::KeyzoneVelocityEditor::xToMidiNote(float x) const noexcept {
    const auto grid = getGridBounds();
    const float norm = std::clamp((x - grid.getX()) / std::max(1.0f, grid.getWidth()), 0.0f, 0.9999f);
    return std::clamp(static_cast<int>(norm * 128.0f), 0, 127);
}

int MultiSamplerPopOutView::KeyzoneVelocityEditor::yToVelocity(float y) const noexcept {
    const auto grid = getGridBounds();
    const float norm = 1.0f - std::clamp((y - grid.getY()) / std::max(1.0f, grid.getHeight()), 0.0f, 1.0f);
    return std::clamp(1 + juce::roundToInt(norm * 126.0f), 1, 127);
}

void MultiSamplerPopOutView::KeyzoneVelocityEditor::paint(juce::Graphics& g) {
    auto full = getLocalBounds().toFloat();
    g.setColour(Palette::recessedBg);
    g.fillRoundedRectangle(full, 5.0f);
    g.setColour(Palette::border);
    g.drawRoundedRectangle(full.reduced(0.5f), 5.0f, 1.0f);

    const auto grid = getGridBounds();
    const auto kb = getKeyboardBounds();
    const float keyW = grid.getWidth() / 128.0f;

    // Velocity horizontal gridlines (32, 64, 96)
    g.setFont(Typography::fontMicro());
    for (int vel : { 32, 64, 96 }) {
        const float y = grid.getY() + (1.0f - static_cast<float>(vel) / 127.0f) * grid.getHeight();
        g.setColour(Palette::border.withAlpha(0.35f));
        g.drawHorizontalLine(juce::roundToInt(y), grid.getX(), grid.getRight());
        g.setColour(Palette::textMuted.withAlpha(0.55f));
        g.drawText(juce::String(vel), static_cast<int>(grid.getX()) + 3, juce::roundToInt(y) - 11, 24, 10,
                   juce::Justification::centredLeft, false);
    }

    // Octave vertical gridlines
    for (int k = 0; k < 128; k += 12) {
        const float x = grid.getX() + static_cast<float>(k) * keyW;
        g.setColour(Palette::border.withAlpha(0.4f));
        g.drawVerticalLine(juce::roundToInt(x), grid.getY(), grid.getBottom());
    }

    if (zones_.empty()) {
        g.setColour(Palette::textMuted);
        g.setFont(Typography::fontBody());
        g.drawText("Drop audio samples here to map across keys & velocity",
                   grid.toNearestInt(), juce::Justification::centred, true);
    }

    // Draw zones (unselected first, selected last on top)
    auto drawZone = [&](size_t idx) {
        const auto& z = zones_[idx];
        const auto rect = zoneToRect(z);
        const bool isSelected = (z.id == selectedZoneId_);
        const bool isTriggered = (z.id == triggeredZoneId_);
        const auto baseCol = zoneColourForIndex(static_cast<int>(idx));

        g.setColour(baseCol.withAlpha(isSelected ? 0.55f : (isTriggered ? 0.48f : 0.30f)));
        g.fillRoundedRectangle(rect, 3.0f);

        g.setColour(isSelected ? Palette::textPrimary
                               : (isTriggered ? Palette::accentAmber : baseCol.brighter(0.2f)));
        g.drawRoundedRectangle(rect, 3.0f, isSelected ? 1.8f : 1.0f);

        // Root key marker
        const float rootX = grid.getX() + (static_cast<float>(z.rootKey) + 0.5f) * keyW;
        if (rootX >= rect.getX() && rootX <= rect.getRight()) {
            g.setColour(Palette::accentAmber);
            g.fillEllipse(rootX - 2.5f, rect.getBottom() - 7.0f, 5.0f, 5.0f);
        }

        if (rect.getWidth() > 26.0f && rect.getHeight() > 14.0f) {
            g.setColour(Palette::textPrimary);
            g.setFont(Typography::fontMicro(isSelected));
            g.drawText(juce::String(z.displayName),
                       rect.reduced(3.0f, 2.0f).toNearestInt(),
                       juce::Justification::topLeft, true);
        }
    };

    for (size_t i = 0; i < zones_.size(); ++i) {
        if (zones_[i].id != selectedZoneId_) drawZone(i);
    }
    for (size_t i = 0; i < zones_.size(); ++i) {
        if (zones_[i].id == selectedZoneId_) drawZone(i);
    }

    // Piano keyboard strip at bottom
    for (int k = 0; k < 128; ++k) {
        const float x = kb.getX() + static_cast<float>(k) * keyW;
        const bool black = isBlackKey(k);
        const bool isAudition = (k == auditioningNote_);
        juce::Colour keyCol = black ? juce::Colour(0xff16191E) : juce::Colour(0xffCBD0DA);
        if (isAudition) keyCol = Palette::accentTeal;
        g.setColour(keyCol);
        g.fillRect(x, kb.getY(), std::max(1.0f, keyW - 0.4f), black ? kb.getHeight() * 0.65f : kb.getHeight());

        if (k % 12 == 0) {
            g.setColour(Palette::canvasBg);
            g.setFont(juce::FontOptions(8.0f, juce::Font::bold));
            g.drawText(midiNoteName(k), juce::roundToInt(x), juce::roundToInt(kb.getBottom() - 10.0f),
                       18, 10, juce::Justification::centredLeft, false);
        }
    }
}

void MultiSamplerPopOutView::KeyzoneVelocityEditor::mouseDown(const juce::MouseEvent& e) {
    const auto pos = e.position;
    if (getKeyboardBounds().contains(pos)) {
        const int note = xToMidiNote(pos.x);
        const int vel = 100;
        auditioningNote_ = note;
        device_.triggerPreviewNote(note, vel);
        repaint();
        return;
    }

    dragMode_ = DragMode::None;
    dragZoneId_ = -1;

    // Hit test zones in reverse draw order (selected first)
    auto hitTestZone = [&](const MultiSamplerDevice::SampleZone& z) -> bool {
        const auto r = zoneToRect(z);
        if (!r.expanded(3.0f).contains(pos)) return false;

        dragZoneId_ = z.id;
        dragStartZone_ = z;
        dragStartPos_ = pos;

        constexpr float edge = 6.0f;
        if (std::abs(pos.x - r.getX()) <= edge && r.getWidth() > 12.0f) {
            dragMode_ = DragMode::Left;
        } else if (std::abs(pos.x - r.getRight()) <= edge && r.getWidth() > 12.0f) {
            dragMode_ = DragMode::Right;
        } else if (std::abs(pos.y - r.getY()) <= edge && r.getHeight() > 12.0f) {
            dragMode_ = DragMode::Top;
        } else if (std::abs(pos.y - r.getBottom()) <= edge && r.getHeight() > 12.0f) {
            dragMode_ = DragMode::Bottom;
        } else {
            dragMode_ = DragMode::Move;
        }
        return true;
    };

    for (const auto& z : zones_) {
        if (z.id == selectedZoneId_ && hitTestZone(z)) break;
    }
    if (dragZoneId_ < 0) {
        for (auto it = zones_.rbegin(); it != zones_.rend(); ++it) {
            if (hitTestZone(*it)) break;
        }
    }

    if (dragZoneId_ >= 0 && dragZoneId_ != selectedZoneId_) {
        selectedZoneId_ = dragZoneId_;
        if (onZoneSelected) onZoneSelected(selectedZoneId_);
        repaint();
    }
}

void MultiSamplerPopOutView::KeyzoneVelocityEditor::mouseDrag(const juce::MouseEvent& e) {
    if (auditioningNote_ >= 0) {
        const int note = xToMidiNote(e.position.x);
        if (note != auditioningNote_) {
            device_.stopPreviewNote(auditioningNote_);
            auditioningNote_ = note;
            device_.triggerPreviewNote(note, 100);
            repaint();
        }
        return;
    }

    if (dragMode_ == DragMode::None || dragZoneId_ < 0) return;

    const auto grid = getGridBounds();
    const float dx = e.position.x - dragStartPos_.x;
    const float dy = e.position.y - dragStartPos_.y;
    const int dKeys = juce::roundToInt((dx / std::max(1.0f, grid.getWidth())) * 128.0f);
    const int dVel = juce::roundToInt((-dy / std::max(1.0f, grid.getHeight())) * 126.0f);

    auto updated = dragStartZone_;
    switch (dragMode_) {
        case DragMode::Move: {
            const int spanK = dragStartZone_.highKey - dragStartZone_.lowKey;
            const int spanV = dragStartZone_.highVel - dragStartZone_.lowVel;
            const int newLowK = std::clamp(dragStartZone_.lowKey + dKeys, 0, 127 - spanK);
            const int actualDeltaK = newLowK - dragStartZone_.lowKey;
            updated.lowKey = newLowK;
            updated.highKey = newLowK + spanK;
            updated.rootKey = std::clamp(dragStartZone_.rootKey + actualDeltaK, 0, 127);

            const int newLowV = std::clamp(dragStartZone_.lowVel + dVel, 1, 127 - spanV);
            updated.lowVel = newLowV;
            updated.highVel = newLowV + spanV;
            break;
        }
        case DragMode::Left:
            updated.lowKey = std::clamp(dragStartZone_.lowKey + dKeys, 0, dragStartZone_.highKey);
            break;
        case DragMode::Right:
            updated.highKey = std::clamp(dragStartZone_.highKey + dKeys, dragStartZone_.lowKey, 127);
            break;
        case DragMode::Top:
            updated.highVel = std::clamp(dragStartZone_.highVel + dVel, dragStartZone_.lowVel, 127);
            break;
        case DragMode::Bottom:
            updated.lowVel = std::clamp(dragStartZone_.lowVel + dVel, 1, dragStartZone_.highVel);
            break;
        case DragMode::None:
            break;
    }

    device_.updateZone(dragZoneId_, updated);
}

void MultiSamplerPopOutView::KeyzoneVelocityEditor::mouseUp(const juce::MouseEvent&) {
    if (auditioningNote_ >= 0) {
        device_.stopPreviewNote(auditioningNote_);
        auditioningNote_ = -1;
        repaint();
    }
    dragMode_ = DragMode::None;
    dragZoneId_ = -1;
}

void MultiSamplerPopOutView::KeyzoneVelocityEditor::mouseDoubleClick(const juce::MouseEvent& e) {
    if (getGridBounds().contains(e.position)) {
        const int note = xToMidiNote(e.position.x);
        const int vel = yToVelocity(e.position.y);
        device_.triggerPreviewNote(note, vel);
    }
}

bool MultiSamplerPopOutView::KeyzoneVelocityEditor::isInterestedInFileDrag(const juce::StringArray& files) {
    for (const auto& f : files) {
        if (isSupportedAudioPath(f)) return true;
    }
    return false;
}

void MultiSamplerPopOutView::KeyzoneVelocityEditor::filesDropped(const juce::StringArray& files, int x, int y) {
    std::vector<juce::File> audioFiles;
    for (const auto& path : files) {
        if (isSupportedAudioPath(path)) {
            audioFiles.emplace_back(path);
        }
    }
    if (audioFiles.empty()) return;

    const int dropKey = xToMidiNote(static_cast<float>(x));
    const int dropVel = yToVelocity(static_cast<float>(y));
    device_.addSampleFiles(audioFiles, audioFiles.size() == 1 ? dropKey : -1,
                           audioFiles.size() == 1 ? dropVel : -1);
}

// =============================================================================
// MultiSamplerPopOutView
// =============================================================================
MultiSamplerPopOutView::MultiSamplerPopOutView(std::shared_ptr<MultiSamplerDevice> device)
    : device_(std::move(device)),
      rrModeCombo_(device_->getApvts(), "rr_mode", "Round-Robin"),
      monoToggle_(device_->getApvts(), "mono_legato", "Mono", Palette::accentTeal),
      keyzoneEditor_(*device_),
      ampAttackKnob_(device_->getApvts(), "amp_attack", "Attack", Palette::accentTeal),
      ampDecayKnob_(device_->getApvts(), "amp_decay", "Decay", Palette::accentTeal),
      ampSustainKnob_(device_->getApvts(), "amp_sustain", "Sustain", Palette::accentTeal),
      ampReleaseKnob_(device_->getApvts(), "amp_release", "Release", Palette::accentTeal),
      filterEnableToggle_(device_->getApvts(), "filter_enabled", "Filter", Palette::accentTeal),
      filterTypeCombo_(device_->getApvts(), "filter_type", "Type"),
      filterCutoffKnob_(device_->getApvts(), "filter_cutoff", "Cutoff", Palette::accentTeal),
      filterResKnob_(device_->getApvts(), "filter_res", "Res", Palette::accentTeal),
      filterDriveKnob_(device_->getApvts(), "filter_drive", "Drive", Palette::accentAmber),
      filtEnvAmtKnob_(device_->getApvts(), "filt_env_amt", "Env Amt", Palette::accentTeal),
      lfoShapeCombo_(device_->getApvts(), "lfo_shape", "Shape"),
      lfoTargetCombo_(device_->getApvts(), "lfo_target", "Target"),
      lfoSyncToggle_(device_->getApvts(), "lfo_sync", "Sync", Palette::accentTeal),
      lfoSyncRateCombo_(device_->getApvts(), "lfo_rate_sync", "Sync Rate"),
      lfoRateHzKnob_(device_->getApvts(), "lfo_rate_hz", "Rate", Palette::accentTeal),
      lfoDepthKnob_(device_->getApvts(), "lfo_depth", "Depth", Palette::accentTeal),
      velToVolKnob_(device_->getApvts(), "vel_to_vol", "Vel->Vol", Palette::accentTeal),
      velToFiltKnob_(device_->getApvts(), "vel_to_filter", "Vel->Filt", Palette::accentTeal),
      maxPolyKnob_(device_->getApvts(), "max_poly", "Voices", Palette::accentTeal),
      glideMsKnob_(device_->getApvts(), "glide_ms", "Glide", Palette::accentTeal),
      transposeKnob_(device_->getApvts(), "transpose", "Trans", Palette::accentTeal),
      detuneKnob_(device_->getApvts(), "detune", "Detune", Palette::accentTeal),
      gainKnob_(device_->getApvts(), "gain", "Gain", Palette::accentTeal),
      panKnob_(device_->getApvts(), "pan", "Pan", Palette::accentTeal) {

    addAndMakeVisible(addSamplesBtn_);
    addAndMakeVisible(autoMapBtn_);
    addAndMakeVisible(rrModeCombo_);
    addAndMakeVisible(monoToggle_);

    addSamplesBtn_.onClick = [this] { openAddSamplesDialog(); };
    autoMapBtn_.onClick = [this] { showAutoMapMenu(); };

    addAndMakeVisible(keyzoneEditor_);
    keyzoneEditor_.onZoneSelected = [this](int zoneId) {
        selectedZoneId_ = zoneId;
        syncInspectorFromSelectedZone();
    };

    addAndMakeVisible(waveformEditor_);
    waveformEditor_.onFileDropped = [this](const juce::File& file) {
        device_->addSampleFiles({ file });
    };
    waveformEditor_.onStartEndChanged = [this](float s, float e) {
        for (const auto& z : cachedZones_) {
            if (z.id == selectedZoneId_) {
                auto upd = z;
                upd.startNorm = s;
                upd.endNorm = e;
                device_->updateZone(selectedZoneId_, upd);
                break;
            }
        }
    };
    waveformEditor_.onLoopRangeChanged = [this](float ls, float le) {
        for (const auto& z : cachedZones_) {
            if (z.id == selectedZoneId_) {
                auto upd = z;
                upd.loopStartNorm = ls;
                upd.loopEndNorm = le;
                device_->updateZone(selectedZoneId_, upd);
                break;
            }
        }
    };

    inspectorTitleLabel_.setText("ZONE INSPECTOR", juce::dontSendNotification);
    inspectorTitleLabel_.setFont(Typography::fontMicro(true));
    inspectorTitleLabel_.setColour(juce::Label::textColourId, Palette::textMuted);
    addAndMakeVisible(inspectorTitleLabel_);

    deleteZoneBtn_.setColour(juce::TextButton::textColourOffId, Palette::accentRed);
    deleteZoneBtn_.onClick = [this] {
        if (selectedZoneId_ >= 0) {
            device_->removeZone(selectedZoneId_);
        }
    };
    addAndMakeVisible(deleteZoneBtn_);

    auto setupSlider = [this](juce::Label& lbl, juce::Slider& s, const juce::String& title,
                              double minVal, double maxVal, double step) {
        lbl.setText(title, juce::dontSendNotification);
        lbl.setFont(Typography::fontMicro(true));
        lbl.setColour(juce::Label::textColourId, Palette::textMuted);
        addAndMakeVisible(lbl);

        s.setSliderStyle(juce::Slider::IncDecButtons);
        s.setRange(minVal, maxVal, step);
        s.setTextBoxStyle(juce::Slider::TextBoxLeft, false, 44, 18);
        s.onValueChange = [this] { applyInspectorToSelectedZone(); };
        addAndMakeVisible(s);
    };

    setupSlider(rootLbl_, rootSlider_, "Root", 0, 127, 1);
    setupSlider(lowKeyLbl_, lowKeySlider_, "Low Key", 0, 127, 1);
    setupSlider(highKeyLbl_, highKeySlider_, "High Key", 0, 127, 1);
    setupSlider(lowVelLbl_, lowVelSlider_, "Low Vel", 1, 127, 1);
    setupSlider(highVelLbl_, highVelSlider_, "High Vel", 1, 127, 1);
    setupSlider(rrLbl_, rrSlider_, "RR Grp", 1, 8, 1);
    setupSlider(gainLbl_, gainSlider_, "Gain dB", -24, 12, 0.5);
    setupSlider(panLbl_, panSlider_, "Pan", -1, 1, 0.05);
    setupSlider(tuneLbl_, tuneSlider_, "Tune st", -24, 24, 1);
    setupSlider(detuneLbl_, detuneSlider_, "Detune ct", -100, 100, 1);

    auto setupToggle = [this](juce::ToggleButton& tb) {
        tb.onClick = [this] { applyInspectorToSelectedZone(); };
        addAndMakeVisible(tb);
    };
    setupToggle(loopToggle_);
    setupToggle(oneShotToggle_);
    setupToggle(reverseToggle_);

    // Global bottom rack controls
    addAndMakeVisible(ampAttackKnob_);
    addAndMakeVisible(ampDecayKnob_);
    addAndMakeVisible(ampSustainKnob_);
    addAndMakeVisible(ampReleaseKnob_);
    addAndMakeVisible(filterEnableToggle_);
    addAndMakeVisible(filterTypeCombo_);
    addAndMakeVisible(filterCutoffKnob_);
    addAndMakeVisible(filterResKnob_);
    addAndMakeVisible(filterDriveKnob_);
    addAndMakeVisible(filtEnvAmtKnob_);

    addAndMakeVisible(lfoShapeCombo_);
    addAndMakeVisible(lfoTargetCombo_);
    addAndMakeVisible(lfoSyncToggle_);
    addAndMakeVisible(lfoSyncRateCombo_);
    addAndMakeVisible(lfoRateHzKnob_);
    {
        const bool syncOn = device_->getApvts().getRawParameterValue("lfo_sync")->load() >= 0.5f;
        lfoSyncRateCombo_.setVisible(syncOn);
        lfoRateHzKnob_.setVisible(!syncOn);
    }
    addAndMakeVisible(lfoDepthKnob_);
    addAndMakeVisible(velToVolKnob_);
    addAndMakeVisible(velToFiltKnob_);

    addAndMakeVisible(maxPolyKnob_);
    addAndMakeVisible(glideMsKnob_);
    addAndMakeVisible(transposeKnob_);
    addAndMakeVisible(detuneKnob_);
    addAndMakeVisible(gainKnob_);
    addAndMakeVisible(panKnob_);

    juce::Component::SafePointer<MultiSamplerPopOutView> safeThis(this);
    device_->onZonesChanged = [safeThis]() {
        if (auto* self = safeThis.getComponent()) {
            self->refreshZonesFromDevice();
        }
    };

    refreshZonesFromDevice();
    setSize(920, 640);
    startTimerHz(30);
}

MultiSamplerPopOutView::~MultiSamplerPopOutView() {
    stopTimer();
    if (device_) {
        device_->onZonesChanged = nullptr;
    }
}

void MultiSamplerPopOutView::openAddSamplesDialog() {
    fileChooser_ = std::make_unique<juce::FileChooser>(
        "Select Audio Samples",
        juce::File(),
        "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
    constexpr int flags = juce::FileBrowserComponent::openMode
                        | juce::FileBrowserComponent::canSelectFiles
                        | juce::FileBrowserComponent::canSelectMultipleItems;
    fileChooser_->launchAsync(flags, [this](const juce::FileChooser& fc) {
        const auto results = fc.getResults();
        std::vector<juce::File> files;
        for (const auto& f : results) {
            files.push_back(f);
        }
        if (!files.empty()) {
            device_->addSampleFiles(files);
        }
    });
}

void MultiSamplerPopOutView::showAutoMapMenu() {
    juce::PopupMenu menu;
    menu.addItem(1, "Auto-Map by Pitch (Root Key)");
    menu.addItem(2, "Auto-Map Chromatically (from C2 / 36)");
    menu.addItem(3, "Auto-Map Chromatically (from C1 / 24)");
    menu.addItem(4, "Auto-Map Velocity Layers");
    menu.addSeparator();
    menu.addItem(5, "Clear All Zones");

    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&autoMapBtn_),
                       [this](int result) {
        switch (result) {
            case 1: device_->autoMapByPitch(); break;
            case 2: device_->autoMapChromatically(36); break;
            case 3: device_->autoMapChromatically(24); break;
            case 4: device_->autoMapVelocityLayers(); break;
            case 5: device_->clearZones(); break;
            default: break;
        }
    });
}

void MultiSamplerPopOutView::refreshZonesFromDevice() {
    cachedZones_ = device_->getZonesSnapshot();
    keyzoneEditor_.setZones(cachedZones_);

    bool foundSelected = false;
    for (const auto& z : cachedZones_) {
        if (z.id == selectedZoneId_) {
            foundSelected = true;
            break;
        }
    }
    if (!foundSelected) {
        selectedZoneId_ = cachedZones_.empty() ? -1 : cachedZones_.front().id;
    }
    keyzoneEditor_.setSelectedZoneId(selectedZoneId_);
    syncInspectorFromSelectedZone();
    repaint();
}

void MultiSamplerPopOutView::syncInspectorFromSelectedZone() {
    updatingInspector_ = true;

    const MultiSamplerDevice::SampleZone* sel = nullptr;
    for (const auto& z : cachedZones_) {
        if (z.id == selectedZoneId_) {
            sel = &z;
            break;
        }
    }

    const bool hasSel = (sel != nullptr);
    deleteZoneBtn_.setEnabled(hasSel);
    rootSlider_.setEnabled(hasSel);
    lowKeySlider_.setEnabled(hasSel);
    highKeySlider_.setEnabled(hasSel);
    lowVelSlider_.setEnabled(hasSel);
    highVelSlider_.setEnabled(hasSel);
    rrSlider_.setEnabled(hasSel);
    gainSlider_.setEnabled(hasSel);
    panSlider_.setEnabled(hasSel);
    tuneSlider_.setEnabled(hasSel);
    detuneSlider_.setEnabled(hasSel);
    loopToggle_.setEnabled(hasSel);
    oneShotToggle_.setEnabled(hasSel);
    reverseToggle_.setEnabled(hasSel);

    if (sel) {
        inspectorTitleLabel_.setText("ZONE: " + juce::String(sel->displayName), juce::dontSendNotification);
        rootSlider_.setValue(sel->rootKey, juce::dontSendNotification);
        lowKeySlider_.setValue(sel->lowKey, juce::dontSendNotification);
        highKeySlider_.setValue(sel->highKey, juce::dontSendNotification);
        lowVelSlider_.setValue(sel->lowVel, juce::dontSendNotification);
        highVelSlider_.setValue(sel->highVel, juce::dontSendNotification);
        rrSlider_.setValue(sel->rrGroup, juce::dontSendNotification);
        gainSlider_.setValue(sel->gainDb, juce::dontSendNotification);
        panSlider_.setValue(sel->pan, juce::dontSendNotification);
        tuneSlider_.setValue(sel->transposeSt, juce::dontSendNotification);
        detuneSlider_.setValue(sel->detuneCt, juce::dontSendNotification);
        loopToggle_.setToggleState(sel->loopEnabled, juce::dontSendNotification);
        oneShotToggle_.setToggleState(sel->oneShot, juce::dontSendNotification);
        reverseToggle_.setToggleState(sel->reverse, juce::dontSendNotification);

        waveformEditor_.setSampleAsset(sel->asset);
        waveformEditor_.setStartEndNorm(sel->startNorm, sel->endNorm);
        waveformEditor_.setLoopRangeNorm(sel->loopEnabled, sel->loopStartNorm, sel->loopEndNorm);
    } else {
        inspectorTitleLabel_.setText("ZONE INSPECTOR (NO SELECTION)", juce::dontSendNotification);
        waveformEditor_.setSampleAsset(nullptr);
    }

    updatingInspector_ = false;
}

void MultiSamplerPopOutView::applyInspectorToSelectedZone() {
    if (updatingInspector_ || selectedZoneId_ < 0) return;

    for (const auto& z : cachedZones_) {
        if (z.id == selectedZoneId_) {
            auto upd = z;
            upd.rootKey = static_cast<int>(std::lround(rootSlider_.getValue()));
            upd.lowKey = static_cast<int>(std::lround(lowKeySlider_.getValue()));
            upd.highKey = static_cast<int>(std::lround(highKeySlider_.getValue()));
            upd.lowVel = static_cast<int>(std::lround(lowVelSlider_.getValue()));
            upd.highVel = static_cast<int>(std::lround(highVelSlider_.getValue()));
            upd.rrGroup = static_cast<int>(std::lround(rrSlider_.getValue()));
            upd.gainDb = static_cast<float>(gainSlider_.getValue());
            upd.pan = static_cast<float>(panSlider_.getValue());
            upd.transposeSt = static_cast<int>(std::lround(tuneSlider_.getValue()));
            upd.detuneCt = static_cast<float>(detuneSlider_.getValue());
            upd.loopEnabled = loopToggle_.getToggleState();
            upd.oneShot = oneShotToggle_.getToggleState();
            upd.reverse = reverseToggle_.getToggleState();
            device_->updateZone(selectedZoneId_, upd);
            break;
        }
    }
}

void MultiSamplerPopOutView::timerCallback() {
    keyzoneEditor_.setTriggeredZoneId(device_->getLastTriggeredZoneId());

    std::array<float, SamplerVoiceCore::kMaxPlayheadTelemetry> playheads{};
    device_->copyPlayheads(playheads);
    waveformEditor_.setPlayheads(playheads);

    const bool sync = device_->getApvts().getRawParameterValue("lfo_sync")->load() >= 0.5f;
    lfoSyncRateCombo_.setVisible(sync);
    lfoRateHzKnob_.setVisible(!sync);
}

void MultiSamplerPopOutView::paint(juce::Graphics& g) {
    g.fillAll(Palette::canvasBg);

    auto b = getLocalBounds().reduced(10);
    auto topBar = b.removeFromTop(34);
    b.removeFromTop(6);
    b.removeFromTop(158); // Keyzone editor
    b.removeFromTop(6);
    auto midArea = b.removeFromTop(156);
    const int waveW = (midArea.getWidth() * 54) / 100;
    midArea.removeFromLeft(waveW);
    midArea.removeFromLeft(8);
    drawCard(g, midArea, "");
    b.removeFromTop(6);

    // Bottom 3 cards
    const int gap = 8;
    const int cardW = (b.getWidth() - gap * 2) / 3;
    auto c1 = b.removeFromLeft(cardW);
    b.removeFromLeft(gap);
    auto c2 = b.removeFromLeft(cardW);
    b.removeFromLeft(gap);
    auto c3 = b;

    drawCard(g, c1, "AMP / FILTER");
    drawCard(g, c2, "LFO / MOD");
    drawCard(g, c3, "VOICE / GLIDE");

    // Top bar zone/voice badge
    g.setColour(Palette::textMuted);
    g.setFont(Typography::fontSmall(true));
    const juce::String status = juce::String(cachedZones_.size()) + " Zones  |  "
                              + juce::String(device_->getActiveVoiceCount()) + " Voices";
    g.drawText(status, topBar.getRight() - 160, topBar.getY(), 160, topBar.getHeight(),
               juce::Justification::centredRight, false);
}

void MultiSamplerPopOutView::resized() {
    auto b = getLocalBounds().reduced(10);

    // Top bar
    auto topBar = b.removeFromTop(34);
    addSamplesBtn_.setBounds(topBar.removeFromLeft(110).reduced(0, 4));
    topBar.removeFromLeft(6);
    autoMapBtn_.setBounds(topBar.removeFromLeft(90).reduced(0, 4));
    topBar.removeFromLeft(10);
    rrModeCombo_.setBounds(topBar.removeFromLeft(130));
    topBar.removeFromLeft(8);
    monoToggle_.setBounds(topBar.removeFromLeft(74).reduced(0, 4));

    b.removeFromTop(6);
    keyzoneEditor_.setBounds(b.removeFromTop(158));
    b.removeFromTop(6);

    // Middle: Waveform + Zone Inspector
    auto midArea = b.removeFromTop(156);
    const int waveW = (midArea.getWidth() * 54) / 100;
    waveformEditor_.setBounds(midArea.removeFromLeft(waveW));
    midArea.removeFromLeft(8);

    auto insp = midArea.reduced(8, 6);
    auto inspHeader = insp.removeFromTop(20);
    deleteZoneBtn_.setBounds(inspHeader.removeFromRight(36));
    inspectorTitleLabel_.setBounds(inspHeader);
    insp.removeFromTop(4);

    // 2 columns of 5 sliders
    auto rowArea = insp.removeFromTop(112);
    const int colW = (rowArea.getWidth() - 8) / 2;
    auto colL = rowArea.removeFromLeft(colW);
    rowArea.removeFromLeft(8);
    auto colR = rowArea;

    auto layoutRow = [](juce::Rectangle<int>& col, juce::Label& l, juce::Slider& s) {
        auto r = col.removeFromTop(20);
        l.setBounds(r.removeFromLeft(60));
        s.setBounds(r);
        col.removeFromTop(2);
    };
    layoutRow(colL, rootLbl_, rootSlider_);
    layoutRow(colL, lowKeyLbl_, lowKeySlider_);
    layoutRow(colL, highKeyLbl_, highKeySlider_);
    layoutRow(colL, lowVelLbl_, lowVelSlider_);
    layoutRow(colL, highVelLbl_, highVelSlider_);

    layoutRow(colR, rrLbl_, rrSlider_);
    layoutRow(colR, gainLbl_, gainSlider_);
    layoutRow(colR, panLbl_, panSlider_);
    layoutRow(colR, tuneLbl_, tuneSlider_);
    layoutRow(colR, detuneLbl_, detuneSlider_);

    auto toggleRow = insp.removeFromTop(22);
    const int tw = toggleRow.getWidth() / 3;
    loopToggle_.setBounds(toggleRow.removeFromLeft(tw));
    oneShotToggle_.setBounds(toggleRow.removeFromLeft(tw));
    reverseToggle_.setBounds(toggleRow);

    b.removeFromTop(6);

    // Bottom 3 cards
    const int gap = 8;
    const int cardW = (b.getWidth() - gap * 2) / 3;
    auto c1 = b.removeFromLeft(cardW).reduced(6, 14);
    b.removeFromLeft(gap);
    auto c2 = b.removeFromLeft(cardW).reduced(6, 14);
    b.removeFromLeft(gap);
    auto c3 = b.reduced(6, 14);

    // Card 1: AMP / FILTER (2 rows of 5 controls)
    {
        auto r1 = c1.removeFromTop(c1.getHeight() / 2);
        auto r2 = c1;
        const int kw1 = r1.getWidth() / 4;
        ampAttackKnob_.setBounds(r1.removeFromLeft(kw1));
        ampDecayKnob_.setBounds(r1.removeFromLeft(kw1));
        ampSustainKnob_.setBounds(r1.removeFromLeft(kw1));
        ampReleaseKnob_.setBounds(r1);

        auto fLeft = r2.removeFromLeft(68);
        filterEnableToggle_.setBounds(fLeft.removeFromTop(20).reduced(1));
        filterTypeCombo_.setBounds(fLeft);
        const int kw2 = r2.getWidth() / 4;
        filterCutoffKnob_.setBounds(r2.removeFromLeft(kw2));
        filterResKnob_.setBounds(r2.removeFromLeft(kw2));
        filterDriveKnob_.setBounds(r2.removeFromLeft(kw2));
        filtEnvAmtKnob_.setBounds(r2);
    }

    // Card 2: LFO / MOD
    {
        auto r1 = c2.removeFromTop(34);
        const int cw = r1.getWidth() / 3;
        lfoShapeCombo_.setBounds(r1.removeFromLeft(cw).reduced(2, 0));
        lfoTargetCombo_.setBounds(r1.removeFromLeft(cw).reduced(2, 0));
        lfoSyncToggle_.setBounds(r1.reduced(4, 6));

        auto r2 = c2;
        const int kw = r2.getWidth() / 4;
        auto rateRect = r2.removeFromLeft(kw);
        lfoRateHzKnob_.setBounds(rateRect);
        lfoSyncRateCombo_.setBounds(rateRect.reduced(2, 10));
        lfoDepthKnob_.setBounds(r2.removeFromLeft(kw));
        velToVolKnob_.setBounds(r2.removeFromLeft(kw));
        velToFiltKnob_.setBounds(r2);
    }

    // Card 3: VOICE / GLIDE
    {
        auto r1 = c3.removeFromTop(c3.getHeight() / 2);
        auto r2 = c3;
        const int kw = r1.getWidth() / 3;
        maxPolyKnob_.setBounds(r1.removeFromLeft(kw));
        glideMsKnob_.setBounds(r1.removeFromLeft(kw));
        transposeKnob_.setBounds(r1);

        detuneKnob_.setBounds(r2.removeFromLeft(kw));
        gainKnob_.setBounds(r2.removeFromLeft(kw));
        panKnob_.setBounds(r2);
    }
}

} // namespace angeldaw
