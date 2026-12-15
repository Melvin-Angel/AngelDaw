#include "DrumSequencerPanel.h"

#include "../theme/AngelDawLookAndFeel.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

namespace {
juce::Colour parseHexOrDefault(const std::string& hex, juce::Colour fallback) {
    if (hex.size() >= 7 && hex[0] == '#') {
        return juce::Colour::fromString("ff" + juce::String(hex.substr(1)));
    }
    return fallback;
}
} // namespace

DrumSequencerPanel::DrumSequencerPanel(ProjectModel& project, AudioEngine& audioEngine)
    : project_(project), audioEngine_(audioEngine) {
    titleLabel_.setText("Drum Sequencer", juce::dontSendNotification);
    titleLabel_.setFont(juce::FontOptions(12.5f, juce::Font::bold));
    addAndMakeVisible(titleLabel_);

    playBtn_.onClick = [this]() { audioEngine_.getTransport().play(); };
    addAndMakeVisible(playBtn_);

    stopBtn_.onClick = [this]() { audioEngine_.getTransport().stopAndReturnToLastStart(); };
    addAndMakeVisible(stopBtn_);

    swingSlider_.setSliderStyle(juce::Slider::RotaryVerticalDrag);
    swingSlider_.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    swingSlider_.setRange(0.0, 100.0, 1.0);
    swingSlider_.setDoubleClickReturnValue(true, 0.0);
    swingSlider_.onValueChange = [this]() {
        if (auto* t = getTrack()) {
            t->drumRack.swingPercent = static_cast<float>(swingSlider_.getValue());
            audioEngine_.rebuildGraph(project_);
            repaint();
        }
    };
    addAndMakeVisible(swingSlider_);
    swingLabel_.setText("Swing", juce::dontSendNotification);
    swingLabel_.setFont(juce::FontOptions(10.5f));
    swingLabel_.setColour(juce::Label::textColourId, Palette::textMuted);
    addAndMakeVisible(swingLabel_);

    velSlider_.setSliderStyle(juce::Slider::RotaryVerticalDrag);
    velSlider_.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    velSlider_.setRange(0.1, 1.0, 0.01);
    velSlider_.setValue(0.85, juce::dontSendNotification);
    velSlider_.setDoubleClickReturnValue(true, 0.85);
    velSlider_.onValueChange = [this]() {
        if (auto* t = getTrack()) {
            t->drumRack.globalVelocity = static_cast<float>(velSlider_.getValue());
        }
    };
    addAndMakeVisible(velSlider_);
    velLabel_.setText("Velocity", juce::dontSendNotification);
    velLabel_.setFont(juce::FontOptions(10.5f));
    velLabel_.setColour(juce::Label::textColourId, Palette::textMuted);
    addAndMakeVisible(velLabel_);

    auto setPatternBars = [this](int bars) {
        if (auto* t = getTrack()) {
            if (onBeforeEdit) onBeforeEdit("Change Drum Pattern Length");
            t->drumRack.patternLengthBars = bars;
            if (auto* mc = getOrCreatePatternClip(false)) {
                const double newPatternBeats = static_cast<double>(bars) * 4.0;
                const double prevPatternBeats = (mc->loopLengthBeats > 0.05) ? mc->loopLengthBeats : mc->lengthBeats;
                mc->loopLengthBeats = newPatternBeats;
                if (mc->lengthBeats > prevPatternBeats + 0.05) {
                    mc->lengthBeats = std::max(mc->lengthBeats, newPatternBeats);
                } else {
                    mc->lengthBeats = newPatternBeats;
                }
            }
            if (onAfterEdit) onAfterEdit("Change Drum Pattern Length");
            if (onPatternMutated) onPatternMutated();
            rebuildLayout();
        }
    };

    for (auto* b : { &len1Btn_, &len2Btn_, &len4Btn_ }) {
        b->setClickingTogglesState(true);
        b->setRadioGroupId(401);
        b->setColour(juce::TextButton::buttonOnColourId, Palette::accentTeal);
        addAndMakeVisible(*b);
    }
    len1Btn_.setToggleState(true, juce::dontSendNotification);
    len1Btn_.onClick = [setPatternBars]() { setPatternBars(1); };
    len2Btn_.onClick = [setPatternBars]() { setPatternBars(2); };
    len4Btn_.onClick = [setPatternBars]() { setPatternBars(4); };

    gridCombo_.addItem("Grid: 1/16", 1);
    gridCombo_.addItem("Grid: 1/32", 2);
    gridCombo_.addItem("Grid: 1/8", 3);
    gridCombo_.addItem("Grid: 1/16T", 4);
    gridCombo_.setSelectedId(1, juce::dontSendNotification);
    gridCombo_.onChange = [this]() {
        switch (gridCombo_.getSelectedId()) {
            case 1: gridStepBeats_ = 0.25; break;
            case 2: gridStepBeats_ = 0.125; break;
            case 3: gridStepBeats_ = 0.5; break;
            case 4: gridStepBeats_ = 1.0 / 6.0; break;
            default: gridStepBeats_ = 0.25; break;
        }
        repaint();
    };
    addAndMakeVisible(gridCombo_);

    addRowBtn_.onClick = [this]() { addDrumRow(); };
    addAndMakeVisible(addRowBtn_);

    rackFxBtn_.setColour(juce::TextButton::buttonOnColourId, Palette::accentAmber);
    rackFxBtn_.onClick = [this]() {
        activeFxRowIndex_ = -1;
        if (onSelectRackFxRequested) onSelectRackFxRequested(trackId_);
        repaint();
    };
    addAndMakeVisible(rackFxBtn_);

    popOutBtn_.onClick = [this]() {
        if (onPopOutRequested) onPopOutRequested();
    };
    addAndMakeVisible(popOutBtn_);

    startTimerHz(30);
}

DrumSequencerPanel::~DrumSequencerPanel() {
    stopTimer();
}

void DrumSequencerPanel::timerCallback() {
    const int step = getTotalSteps() > 0
        ? static_cast<int>(std::floor(audioEngine_.getTransport().getPlayheadBeats() / getStepBeats())) % getTotalSteps()
        : -1;
    if (step != lastPlayheadStep_) {
        lastPlayheadStep_ = step;
        repaint();
    }
}

TrackModel* DrumSequencerPanel::getTrack() {
    return project_.findTrackById(trackId_);
}

const TrackModel* DrumSequencerPanel::getTrack() const {
    return project_.findTrackById(trackId_);
}

MidiClip* DrumSequencerPanel::getOrCreatePatternClip(bool createIfMissing) {
    auto* t = getTrack();
    if (!t) return nullptr;
    if (t->midiClips.empty() && createIfMissing) {
        MidiClip mc;
        mc.id = ProjectModel::generateId("mclip");
        mc.sourceId = "src_" + mc.id;
        mc.name = t->name + "_Pattern";
        mc.startBeat = 0.0;
        mc.lengthBeats = static_cast<double>(std::max(1, t->drumRack.patternLengthBars)) * 4.0;
        mc.loopLengthBeats = mc.lengthBeats;
        mc.scaleAdherenceEnabled = false;
        mc.colorHex = t->colorHex;
        t->midiClips.push_back(std::move(mc));
    }
    return t->midiClips.empty() ? nullptr : &t->midiClips.front();
}

const MidiClip* DrumSequencerPanel::getPatternClip() const {
    const auto* t = getTrack();
    if (!t || t->midiClips.empty()) return nullptr;
    return &t->midiClips.front();
}

void DrumSequencerPanel::setTargetTrack(const std::string& trackId) {
    trackId_ = trackId;
    if (auto* t = getTrack()) {
        if (!t->drumRack.enabled && t->type == TrackType::Midi && t->drumRack.slots.empty()) {
            // Keep disabled unless user enables or it's already a drum rack track
        }
        swingSlider_.setValue(t->drumRack.swingPercent, juce::dontSendNotification);
        velSlider_.setValue(t->drumRack.globalVelocity, juce::dontSendNotification);
        len1Btn_.setToggleState(t->drumRack.patternLengthBars == 1, juce::dontSendNotification);
        len2Btn_.setToggleState(t->drumRack.patternLengthBars == 2, juce::dontSendNotification);
        len4Btn_.setToggleState(t->drumRack.patternLengthBars == 4, juce::dontSendNotification);
    }
    rebuildLayout();
}

void DrumSequencerPanel::setActiveFxRowIndex(int rowIndex) {
    activeFxRowIndex_ = rowIndex;
    repaint();
}

double DrumSequencerPanel::getStepBeats() const noexcept {
    return std::max(0.0625, gridStepBeats_);
}

int DrumSequencerPanel::getTotalSteps() const noexcept {
    const auto* t = getTrack();
    const int bars = t ? std::clamp(t->drumRack.patternLengthBars, 1, 4) : 1;
    const double totalBeats = static_cast<double>(bars) * 4.0;
    return std::max(1, static_cast<int>(std::round(totalBeats / getStepBeats())));
}

void DrumSequencerPanel::rebuildLayout() {
    layouts_.clear();
    const auto* t = getTrack();
    if (t) {
        int y = kToolbarHeight + 4 - scrollY_;
        for (size_t i = 0; i < t->drumRack.slots.size(); ++i) {
            RowLayout rl;
            rl.rowIndex = static_cast<int>(i);
            rl.yTop = y;
            rl.rowHeight = kRowHeight;
            y += kRowHeight;
            if (expandedRows_.count(rl.rowIndex) > 0) {
                rl.pianoRollTop = y;
                rl.pianoRollHeight = kExpandedRollHeight;
                y += kExpandedRollHeight;
            }
            y += 2;
            layouts_.push_back(rl);
        }
    }
    repaint();
}

int DrumSequencerPanel::getRowIndexAtY(int y, bool* outInPianoRoll) const {
    for (const auto& rl : layouts_) {
        if (y >= rl.yTop && y < rl.yTop + rl.rowHeight) {
            if (outInPianoRoll) *outInPianoRoll = false;
            return rl.rowIndex;
        }
        if (rl.pianoRollHeight > 0 && y >= rl.pianoRollTop && y < rl.pianoRollTop + rl.pianoRollHeight) {
            if (outInPianoRoll) *outInPianoRoll = true;
            return rl.rowIndex;
        }
    }
    return -1;
}

int DrumSequencerPanel::getStepIndexAtX(int x) const {
    const int gridW = std::max(1, getWidth() - kLeftMargin - 8);
    const int steps = getTotalSteps();
    if (x < kLeftMargin || x >= kLeftMargin + gridW) return -1;
    const double frac = static_cast<double>(x - kLeftMargin) / static_cast<double>(gridW);
    return std::clamp(static_cast<int>(std::floor(frac * steps)), 0, steps - 1);
}

float DrumSequencerPanel::yToSemitoneOffset(int y, const RowLayout& rl) const {
    if (rl.pianoRollHeight <= 0) return 0.0f;
    const float norm = std::clamp(static_cast<float>(y - rl.pianoRollTop) / static_cast<float>(rl.pianoRollHeight), 0.0f, 1.0f);
    return std::round(24.0f - norm * 48.0f);
}

int DrumSequencerPanel::semitoneOffsetToY(float semi, const RowLayout& rl) const {
    const float norm = std::clamp((24.0f - semi) / 48.0f, 0.0f, 1.0f);
    return rl.pianoRollTop + static_cast<int>(std::round(norm * static_cast<float>(rl.pianoRollHeight)));
}

void DrumSequencerPanel::resized() {
    auto top = getLocalBounds().removeFromTop(kToolbarHeight).reduced(6, 4);
    titleLabel_.setBounds(top.removeFromLeft(114));
    playBtn_.setBounds(top.removeFromLeft(26).reduced(1));
    stopBtn_.setBounds(top.removeFromLeft(26).reduced(1));
    top.removeFromLeft(6);
    swingSlider_.setBounds(top.removeFromLeft(26));
    swingLabel_.setBounds(top.removeFromLeft(42));
    velSlider_.setBounds(top.removeFromLeft(26));
    velLabel_.setBounds(top.removeFromLeft(50));
    top.removeFromLeft(6);
    len1Btn_.setBounds(top.removeFromLeft(44).reduced(1));
    len2Btn_.setBounds(top.removeFromLeft(48).reduced(1));
    len4Btn_.setBounds(top.removeFromLeft(48).reduced(1));
    top.removeFromLeft(6);
    gridCombo_.setBounds(top.removeFromLeft(100).reduced(1));

    popOutBtn_.setBounds(top.removeFromRight(24).reduced(1));
    rackFxBtn_.setBounds(top.removeFromRight(62).reduced(1));
    addRowBtn_.setBounds(top.removeFromRight(52).reduced(1));

    rebuildLayout();
}

void DrumSequencerPanel::paint(juce::Graphics& g) {
    g.fillAll(Palette::canvasBg);
    g.setColour(Palette::panelBg);
    g.fillRect(0, 0, getWidth(), kToolbarHeight);
    g.setColour(Palette::border);
    g.drawLine(0.0f, static_cast<float>(kToolbarHeight), static_cast<float>(getWidth()), static_cast<float>(kToolbarHeight));

    const auto* t = getTrack();
    if (!t || !t->drumRack.enabled) {
        g.setColour(Palette::textMuted);
        g.setFont(juce::FontOptions(12.5f));
        g.drawText("Select a Drum Rack track to edit steps, rolls, and per-row FX.",
                   getLocalBounds().withTrimmedTop(kToolbarHeight), juce::Justification::centred);
        return;
    }

    const int steps = getTotalSteps();
    const double stepBeats = getStepBeats();
    const int gridX = kLeftMargin;
    const int gridW = std::max(1, getWidth() - kLeftMargin - 8);
    const double stepW = static_cast<double>(gridW) / static_cast<double>(steps);
    const MidiClip* clip = getPatternClip();

    for (const auto& rl : layouts_) {
        if (rl.yTop + rl.rowHeight < kToolbarHeight || rl.yTop > getHeight()) continue;
        const auto& slot = t->drumRack.slots[static_cast<size_t>(rl.rowIndex)];
        const juce::Colour rowCol = parseHexOrDefault(slot.colorHex, Palette::accentAmber);

        // Left row control card
        juce::Rectangle<int> ctrlRect(4, rl.yTop, kRowControlsWidth - 6, rl.rowHeight);
        g.setColour(Palette::cardBg);
        g.fillRoundedRectangle(ctrlRect.toFloat(), 3.0f);
        g.setColour(rowCol);
        g.fillRoundedRectangle(static_cast<float>(ctrlRect.getX()), static_cast<float>(ctrlRect.getY()), 4.0f, static_cast<float>(ctrlRect.getHeight()), 2.0f);

        // Name
        g.setColour(slot.mute ? Palette::textMuted : Palette::textPrimary);
        g.setFont(juce::FontOptions(11.5f, juce::Font::bold));
        g.drawText(slot.name, ctrlRect.getX() + 10, rl.yTop, 92, rl.rowHeight, juce::Justification::centredLeft, true);

        // Micro M / S
        auto drawMiniBtn = [&](int bx, const juce::String& txt, bool active, juce::Colour onCol) {
            juce::Rectangle<int> r(bx, rl.yTop + 6, 20, 20);
            g.setColour(active ? onCol : Palette::recessedBg);
            g.fillRoundedRectangle(r.toFloat(), 3.0f);
            g.setColour(active ? Palette::canvasBg : Palette::textMuted);
            g.setFont(juce::FontOptions(10.0f, juce::Font::bold));
            g.drawText(txt, r, juce::Justification::centred);
        };
        drawMiniBtn(110, "M", slot.mute, Palette::accentRed);
        drawMiniBtn(132, "S", slot.solo, Palette::accentAmber);

        // Micro Gain & Pan rotary indicators (x: 156..196)
        auto drawMicroKnob = [&](int cx, int cy, float norm, juce::Colour col) {
            const float r = 8.0f;
            g.setColour(Palette::recessedBg);
            g.fillEllipse(cx - r, cy - r, r * 2.0f, r * 2.0f);
            g.setColour(Palette::border);
            g.drawEllipse(cx - r, cy - r, r * 2.0f, r * 2.0f, 1.0f);
            const float a = juce::jmap(std::clamp(norm, 0.0f, 1.0f), -2.356f, 2.356f) - juce::MathConstants<float>::halfPi;
            g.setColour(col);
            g.drawLine(static_cast<float>(cx), static_cast<float>(cy),
                       cx + std::cos(a) * (r - 1.5f), cy + std::sin(a) * (r - 1.5f), 1.8f);
        };
        const float gainNorm = std::clamp((slot.gainDb + 60.0f) / 66.0f, 0.0f, 1.0f);
        const float panNorm = std::clamp((slot.pan + 1.0f) * 0.5f, 0.0f, 1.0f);
        drawMicroKnob(166, rl.yTop + rl.rowHeight / 2, gainNorm, Palette::accentTeal);
        drawMicroKnob(188, rl.yTop + rl.rowHeight / 2, panNorm, Palette::accentAmber);

        drawMiniBtn(204, "FX", activeFxRowIndex_ == rl.rowIndex, Palette::accentTeal);
        const bool isExp = expandedRows_.count(rl.rowIndex) > 0;
        drawMiniBtn(228, isExp ? "v" : ">", isExp, Palette::accentTeal);

        // Roll subdivision badge column
        juce::Rectangle<int> rollBadge(kRowControlsWidth + 2, rl.yTop + 4, kRollComboWidth - 6, rl.rowHeight - 8);
        g.setColour(Palette::recessedBg);
        g.fillRoundedRectangle(rollBadge.toFloat(), 3.0f);
        g.setColour(Palette::border);
        g.drawRoundedRectangle(rollBadge.toFloat(), 3.0f, 1.0f);
        juce::String rollTxt = "None";
        if (slot.rollSubdivision == 16) rollTxt = "1/16";
        else if (slot.rollSubdivision == 32) rollTxt = "1/32";
        else if (slot.rollSubdivision == 64) rollTxt = "1/64";
        else if (slot.rollSubdivision == 12 || slot.rollSubdivision == 24) rollTxt = "Triplet";
        g.setColour(Palette::textPrimary);
        g.setFont(juce::FontOptions(10.0f));
        g.drawText(rollTxt, rollBadge, juce::Justification::centred);

        // Step grid cells
        for (int s = 0; s < steps; ++s) {
            const int sx = gridX + static_cast<int>(std::round(s * stepW));
            const int ex = gridX + static_cast<int>(std::round((s + 1) * stepW));
            juce::Rectangle<int> cell(sx + 1, rl.yTop + 2, std::max(4, ex - sx - 2), rl.rowHeight - 4);

            const bool oddBeatGroup = ((s / 4) % 2) == 1;
            const double cellStart = static_cast<double>(s) * stepBeats;
            const double cellEnd = cellStart + stepBeats;

            int hitsInCell = 0;
            float maxVel = 0.0f;
            if (clip) {
                for (const auto& n : clip->notes) {
                    if (!n.muted && n.pitch == slot.midiNote && n.startBeat >= cellStart - 1e-4 && n.startBeat < cellEnd - 1e-4) {
                        ++hitsInCell;
                        maxVel = std::max(maxVel, n.velocity);
                    }
                }
            }

            if (hitsInCell > 0) {
                g.setColour(rowCol.withAlpha(0.45f + 0.55f * maxVel));
                g.fillRoundedRectangle(cell.toFloat(), 3.0f);
                if (hitsInCell > 1) {
                    // Roll subdivision ticks
                    g.setColour(Palette::canvasBg.withAlpha(0.7f));
                    for (int k = 1; k < std::min(hitsInCell, 4); ++k) {
                        const float tx = static_cast<float>(cell.getX()) + (static_cast<float>(cell.getWidth()) * k) / static_cast<float>(std::min(hitsInCell, 4));
                        g.drawLine(tx, static_cast<float>(cell.getY() + 2), tx, static_cast<float>(cell.getBottom() - 2), 1.0f);
                    }
                }
            } else {
                g.setColour(oddBeatGroup ? Palette::panelBg : Palette::cardBg);
                g.fillRoundedRectangle(cell.toFloat(), 3.0f);
            }

            if (s == lastPlayheadStep_ && audioEngine_.getTransport().isPlaying()) {
                g.setColour(Palette::textPrimary.withAlpha(0.35f));
                g.drawRoundedRectangle(cell.toFloat(), 3.0f, 1.5f);
            }
        }

        // Expanded Row Piano Roll (+24 .. -24 semitones)
        if (rl.pianoRollHeight > 0) {
            juce::Rectangle<int> leftInfo(4, rl.pianoRollTop, kLeftMargin - 8, rl.pianoRollHeight);
            g.setColour(Palette::recessedBg);
            g.fillRoundedRectangle(leftInfo.toFloat(), 3.0f);
            g.setColour(Palette::textMuted);
            g.setFont(juce::FontOptions(10.0f));
            g.drawText(slot.name + " Pitch (+24..-24 st)", leftInfo.reduced(8, 4), juce::Justification::topLeft);
            g.drawText("+24 st", leftInfo.getRight() - 48, rl.pianoRollTop + 2, 42, 14, juce::Justification::centredRight);
            g.drawText("0 st", leftInfo.getRight() - 48, semitoneOffsetToY(0.0f, rl) - 7, 42, 14, juce::Justification::centredRight);
            g.drawText("-24 st", leftInfo.getRight() - 48, rl.pianoRollTop + rl.pianoRollHeight - 16, 42, 14, juce::Justification::centredRight);

            juce::Rectangle<int> rollArea(gridX, rl.pianoRollTop, gridW, rl.pianoRollHeight);
            g.setColour(Palette::recessedBg);
            g.fillRect(rollArea);
            g.setColour(Palette::border);
            g.drawRect(rollArea);

            // Center 0-semitone line & octave lines
            const int yZero = semitoneOffsetToY(0.0f, rl);
            g.setColour(Palette::accentTeal.withAlpha(0.28f));
            g.drawLine(static_cast<float>(gridX), static_cast<float>(yZero), static_cast<float>(gridX + gridW), static_cast<float>(yZero), 1.0f);
            for (int oct : { 12, -12 }) {
                const int yo = semitoneOffsetToY(static_cast<float>(oct), rl);
                g.setColour(Palette::border.withAlpha(0.5f));
                g.drawLine(static_cast<float>(gridX), static_cast<float>(yo), static_cast<float>(gridX + gridW), static_cast<float>(yo), 1.0f);
            }

            // Vertical step grid lines
            for (int s = 0; s <= steps; ++s) {
                const int sx = gridX + static_cast<int>(std::round(s * stepW));
                g.setColour((s % 4 == 0) ? Palette::border : Palette::border.withAlpha(0.35f));
                g.drawLine(static_cast<float>(sx), static_cast<float>(rl.pianoRollTop), static_cast<float>(sx), static_cast<float>(rl.pianoRollTop + rl.pianoRollHeight));
            }

            // Render notes for this drum row
            if (clip) {
                const double patternBeats = static_cast<double>(std::clamp(t->drumRack.patternLengthBars, 1, 4)) * 4.0;
                for (const auto& n : clip->notes) {
                    if (n.muted || n.pitch != slot.midiNote) continue;
                    const int nx = gridX + static_cast<int>(std::round((n.startBeat / patternBeats) * gridW));
                    const int nw = std::max(5, static_cast<int>(std::round((n.lengthBeats / patternBeats) * gridW)));
                    const int ny = semitoneOffsetToY(n.finePitchSemitones, rl) - 3;
                    juce::Rectangle<int> nr(nx, ny, nw, 6);
                    g.setColour(rowCol.withAlpha(0.55f + 0.45f * n.velocity));
                    g.fillRoundedRectangle(nr.toFloat(), 2.0f);
                    g.setColour(Palette::textPrimary.withAlpha(0.6f));
                    g.drawRoundedRectangle(nr.toFloat(), 2.0f, 0.8f);
                }
            }
        }
    }
}

void DrumSequencerPanel::mouseDown(const juce::MouseEvent& e) {
    auto* t = getTrack();
    if (!t || !t->drumRack.enabled || e.y < kToolbarHeight) return;

    bool inPianoRoll = false;
    const int rowIdx = getRowIndexAtY(e.y, &inPianoRoll);
    if (rowIdx < 0 || rowIdx >= static_cast<int>(t->drumRack.slots.size())) return;
    auto& slot = t->drumRack.slots[static_cast<size_t>(rowIdx)];

    // Left row controls click
    if (e.x < kRowControlsWidth) {
        if (e.mods.isPopupMenu()) {
            showRowContextMenu(rowIdx, 0, { e.getScreenX(), e.getScreenY() });
            return;
        }
        if (e.x >= 110 && e.x < 130) {
            slot.mute = !slot.mute;
            audioEngine_.syncAtomicParameters(project_);
            repaint();
        } else if (e.x >= 132 && e.x < 152) {
            slot.solo = !slot.solo;
            audioEngine_.syncAtomicParameters(project_);
            repaint();
        } else if (e.x >= 156 && e.x < 177) {
            if (e.getNumberOfClicks() >= 2) {
                slot.gainDb = 0.0f;
                audioEngine_.syncAtomicParameters(project_);
                repaint();
            } else {
                dragMode_ = DragMode::RowGain;
                dragRow_ = rowIdx;
                dragStartY_ = e.y;
                dragStartVal_ = slot.gainDb;
            }
        } else if (e.x >= 177 && e.x < 199) {
            if (e.getNumberOfClicks() >= 2) {
                slot.pan = 0.0f;
                audioEngine_.syncAtomicParameters(project_);
                repaint();
            } else {
                dragMode_ = DragMode::RowPan;
                dragRow_ = rowIdx;
                dragStartY_ = e.y;
                dragStartVal_ = slot.pan;
            }
        } else if (e.x >= 204 && e.x < 224) {
            activeFxRowIndex_ = rowIdx;
            if (onSelectRowFxRequested) onSelectRowFxRequested(trackId_, rowIdx);
            repaint();
        } else if (e.x >= 228 && e.x < 250) {
            if (expandedRows_.count(rowIdx) > 0) expandedRows_.erase(rowIdx);
            else expandedRows_.insert(rowIdx);
            rebuildLayout();
        } else {
            // Audition hit
            audioEngine_.triggerPreviewNote(slot.midiNote, t->drumRack.globalVelocity);
        }
        return;
    }

    // Roll subdivision dropdown click
    if (e.x >= kRowControlsWidth && e.x < kLeftMargin) {
        juce::PopupMenu menu;
        menu.addItem(16, "1/16", true, slot.rollSubdivision == 16);
        menu.addItem(32, "1/32", true, slot.rollSubdivision == 32);
        menu.addItem(64, "1/64", true, slot.rollSubdivision == 64);
        menu.addItem(12, "Triplets", true, slot.rollSubdivision == 12 || slot.rollSubdivision == 24);
        menu.addItem(1, "None", true, slot.rollSubdivision == 0);
        juce::Component::SafePointer<DrumSequencerPanel> safeThis(this);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea({ e.getScreenX(), e.getScreenY(), 1, 1 }),
            [safeThis, rowIdx](int res) {
                if (!safeThis || res == 0) return;
                if (auto* trk = safeThis->getTrack()) {
                    if (rowIdx < static_cast<int>(trk->drumRack.slots.size())) {
                        trk->drumRack.slots[static_cast<size_t>(rowIdx)].rollSubdivision = (res == 1) ? 0 : res;
                        safeThis->repaint();
                    }
                }
            });
        return;
    }

    const int stepIdx = getStepIndexAtX(e.x);
    if (stepIdx < 0) return;
    const double stepBeats = getStepBeats();
    const double stepStart = static_cast<double>(stepIdx) * stepBeats;

    if (inPianoRoll) {
        const auto& rl = layouts_[static_cast<size_t>(rowIdx)];
        const float semi = yToSemitoneOffset(e.y, rl);
        if (e.mods.isPopupMenu()) {
            showRowContextMenu(rowIdx, stepIdx, { e.getScreenX(), e.getScreenY() });
            return;
        }
        if (onBeforeEdit) onBeforeEdit("Edit Drum Row Pitch");
        undoCaptured_ = true;
        auto* clip = getOrCreatePatternClip(true);
        if (!clip) return;
        if (e.mods.isShiftDown() && slot.rollSubdivision > 0) {
            DrumPatternOps::applyDrumRoll(*clip, slot.midiNote, stepStart, stepBeats, slot.rollSubdivision,
                                          t->drumRack.globalVelocity * 0.6f, t->drumRack.globalVelocity,
                                          semi, semi);
        } else {
            DrumPatternOps::setDrumStep(*clip, slot.midiNote, stepStart, stepBeats * 0.85, t->drumRack.globalVelocity, semi);
        }
        dragMode_ = DragMode::PianoRollDraw;
        dragRow_ = rowIdx;
        lastDragStep_ = stepIdx;
        if (onPatternMutated) onPatternMutated();
        repaint();
        return;
    }

    if (e.mods.isPopupMenu()) {
        auto* clip = getPatternClip();
        if (clip && !e.mods.isShiftDown() && DrumPatternOps::hasDrumStepAt(*clip, slot.midiNote, stepStart, stepBeats * 0.45)) {
            if (onBeforeEdit) onBeforeEdit("Clear Drum Step");
            DrumPatternOps::removeDrumStepsInRange(*getOrCreatePatternClip(false), slot.midiNote, stepStart - 0.01, stepStart + stepBeats * 0.9);
            if (onAfterEdit) onAfterEdit("Clear Drum Step");
            if (onPatternMutated) onPatternMutated();
            dragMode_ = DragMode::EraseSteps;
            dragRow_ = rowIdx;
            lastDragStep_ = stepIdx;
            repaint();
        } else {
            showRowContextMenu(rowIdx, stepIdx, { e.getScreenX(), e.getScreenY() });
        }
        return;
    }

    if (onBeforeEdit) onBeforeEdit("Toggle Drum Step");
    undoCaptured_ = true;
    auto* clip = getOrCreatePatternClip(true);
    if (!clip) return;

    if (e.mods.isShiftDown() && slot.rollSubdivision > 0) {
        DrumPatternOps::applyDrumRoll(*clip, slot.midiNote, stepStart, stepBeats, slot.rollSubdivision,
                                      t->drumRack.globalVelocity * 0.55f, t->drumRack.globalVelocity, 0.0f, 0.0f);
        dragMode_ = DragMode::PaintSteps;
    } else {
        const bool wasOn = DrumPatternOps::hasDrumStepAt(*clip, slot.midiNote, stepStart, stepBeats * 0.45);
        DrumPatternOps::toggleDrumStep(*clip, slot.midiNote, stepStart, stepBeats * 0.85, t->drumRack.globalVelocity);
        dragMode_ = wasOn ? DragMode::EraseSteps : DragMode::PaintSteps;
        if (!wasOn) audioEngine_.triggerPreviewNote(slot.midiNote, t->drumRack.globalVelocity);
    }
    dragRow_ = rowIdx;
    lastDragStep_ = stepIdx;
    if (onPatternMutated) onPatternMutated();
    repaint();
}

void DrumSequencerPanel::mouseDrag(const juce::MouseEvent& e) {
    if (dragMode_ == DragMode::None || dragRow_ < 0) return;
    auto* t = getTrack();
    if (!t || dragRow_ >= static_cast<int>(t->drumRack.slots.size())) return;

    if (dragMode_ == DragMode::RowGain) {
        auto& sl = t->drumRack.slots[static_cast<size_t>(dragRow_)];
        const float delta = static_cast<float>(dragStartY_ - e.y) * 0.35f;
        sl.gainDb = std::clamp(dragStartVal_ + delta, -60.0f, 6.0f);
        audioEngine_.syncAtomicParameters(project_);
        repaint();
        return;
    }
    if (dragMode_ == DragMode::RowPan) {
        auto& sl = t->drumRack.slots[static_cast<size_t>(dragRow_)];
        const float delta = static_cast<float>(dragStartY_ - e.y) * 0.015f;
        sl.pan = std::clamp(dragStartVal_ + delta, -1.0f, 1.0f);
        audioEngine_.syncAtomicParameters(project_);
        repaint();
        return;
    }

    auto* clip = getOrCreatePatternClip(false);
    if (!clip) return;

    const int stepIdx = getStepIndexAtX(e.x);
    if (stepIdx < 0) return;
    const auto& slot = t->drumRack.slots[static_cast<size_t>(dragRow_)];
    const double stepBeats = getStepBeats();
    const double stepStart = static_cast<double>(stepIdx) * stepBeats;

    if (dragMode_ == DragMode::PianoRollDraw) {
        const auto& rl = layouts_[static_cast<size_t>(dragRow_)];
        const float semi = yToSemitoneOffset(e.y, rl);
        DrumPatternOps::setDrumStep(*clip, slot.midiNote, stepStart, stepBeats * 0.85, t->drumRack.globalVelocity, semi);
        lastDragStep_ = stepIdx;
        if (onPatternMutated) onPatternMutated();
        repaint();
        return;
    }

    if (stepIdx == lastDragStep_) return;
    lastDragStep_ = stepIdx;

    if (dragMode_ == DragMode::PaintSteps) {
        DrumPatternOps::setDrumStep(*clip, slot.midiNote, stepStart, stepBeats * 0.85, t->drumRack.globalVelocity, 0.0f);
    } else if (dragMode_ == DragMode::EraseSteps) {
        DrumPatternOps::removeDrumStepsInRange(*clip, slot.midiNote, stepStart - 0.01, stepStart + stepBeats * 0.9);
    }
    if (onPatternMutated) onPatternMutated();
    repaint();
}

void DrumSequencerPanel::mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails& wheel) {
    int totalContentH = 0;
    for (const auto& rl : layouts_) {
        totalContentH += rl.rowHeight + rl.pianoRollHeight + 2;
    }
    const int availH = std::max(1, getHeight() - kToolbarHeight - 8);
    const int maxScroll = std::max(0, totalContentH - availH);
    scrollY_ = std::clamp(scrollY_ - static_cast<int>(std::round(wheel.deltaY * 48.0f)), 0, maxScroll);
    rebuildLayout();
    repaint();
}

void DrumSequencerPanel::mouseUp(const juce::MouseEvent&) {
    if (undoCaptured_) {
        if (onAfterEdit) onAfterEdit("Edit Drum Pattern");
        undoCaptured_ = false;
    }
    dragMode_ = DragMode::None;
    dragRow_ = -1;
    lastDragStep_ = -1;
}

void DrumSequencerPanel::showRowContextMenu(int rowIndex, int stepIndex, juce::Point<int> screenPos) {
    auto* t = getTrack();
    if (!t || rowIndex < 0 || rowIndex >= static_cast<int>(t->drumRack.slots.size())) return;
    const auto& slot = t->drumRack.slots[static_cast<size_t>(rowIndex)];

    juce::PopupMenu menu;
    menu.addItem(1, "Fill Every 2 Steps");
    menu.addItem(2, "Fill Every 4 Steps");
    menu.addItem(3, "Fill Every 8 Steps");
    menu.addSeparator();

    juce::PopupMenu rollMenu;
    rollMenu.addItem(10, "1/16 Roll (Flat)");
    rollMenu.addItem(11, "1/32 Roll (Vel Ramp Up)");
    rollMenu.addItem(12, "1/64 Roll (Vel Ramp Up)");
    rollMenu.addItem(13, "1/32 Roll (Pitch Up +12 st)");
    rollMenu.addItem(14, "1/32 Roll (Pitch Down -12 st)");
    rollMenu.addItem(15, "Triplet Roll (1/24T)");
    menu.addSubMenu("Apply Roll at Step", rollMenu);

    juce::PopupMenu chokeMenu;
    chokeMenu.addItem(20, "None", true, slot.chokeGroup == 0);
    for (int cg = 1; cg <= 4; ++cg) {
        chokeMenu.addItem(20 + cg, "Choke Group " + juce::String(cg), true, slot.chokeGroup == cg);
    }
    menu.addSubMenu("Choke / Cut Group", chokeMenu);

    menu.addSeparator();
    menu.addItem(30, "Load Sample...");
    menu.addItem(31, "Rename Row...");
    menu.addItem(32, "Select Row FX Chain");
    menu.addItem(33, "Duplicate Row");
    menu.addItem(34, "Clear Row");
    menu.addItem(35, "Remove Row", t->drumRack.slots.size() > 1);

    juce::Component::SafePointer<DrumSequencerPanel> safeThis(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea({ screenPos.x, screenPos.y, 1, 1 }),
        [safeThis, rowIndex, stepIndex](int res) {
            if (!safeThis || res == 0) return;
            auto* trk = safeThis->getTrack();
            if (!trk || rowIndex >= static_cast<int>(trk->drumRack.slots.size())) return;
            auto& sl = trk->drumRack.slots[static_cast<size_t>(rowIndex)];
            const double stepBeats = safeThis->getStepBeats();
            const double patternBeats = static_cast<double>(std::clamp(trk->drumRack.patternLengthBars, 1, 4)) * 4.0;
            const float vel = trk->drumRack.globalVelocity;

            if (res >= 20 && res <= 24) {
                sl.chokeGroup = res - 20;
                safeThis->audioEngine_.rebuildGraph(safeThis->project_);
                return;
            }
            if (res == 30) { safeThis->loadSampleForRowPrompt(rowIndex); return; }
            if (res == 31) { safeThis->renameRowPrompt(rowIndex); return; }
            if (res == 32) {
                safeThis->activeFxRowIndex_ = rowIndex;
                if (safeThis->onSelectRowFxRequested) safeThis->onSelectRowFxRequested(safeThis->trackId_, rowIndex);
                safeThis->repaint();
                return;
            }

            if (safeThis->onBeforeEdit) safeThis->onBeforeEdit("Drum Row Action");
            auto* clip = safeThis->getOrCreatePatternClip(true);
            if (res == 1 && clip) DrumPatternOps::fillDrumRowEveryNSteps(*clip, sl.midiNote, patternBeats, 2, stepBeats, vel);
            else if (res == 2 && clip) DrumPatternOps::fillDrumRowEveryNSteps(*clip, sl.midiNote, patternBeats, 4, stepBeats, vel);
            else if (res == 3 && clip) DrumPatternOps::fillDrumRowEveryNSteps(*clip, sl.midiNote, patternBeats, 8, stepBeats, vel);
            else if (res == 10 && clip) DrumPatternOps::applyDrumRoll(*clip, sl.midiNote, stepIndex * stepBeats, stepBeats * 2.0, 16, vel, vel, 0.0f, 0.0f);
            else if (res == 11 && clip) DrumPatternOps::applyDrumRoll(*clip, sl.midiNote, stepIndex * stepBeats, stepBeats * 2.0, 32, vel * 0.35f, vel, 0.0f, 0.0f);
            else if (res == 12 && clip) DrumPatternOps::applyDrumRoll(*clip, sl.midiNote, stepIndex * stepBeats, stepBeats * 2.0, 64, vel * 0.35f, vel, 0.0f, 0.0f);
            else if (res == 13 && clip) DrumPatternOps::applyDrumRoll(*clip, sl.midiNote, stepIndex * stepBeats, stepBeats * 2.0, 32, vel * 0.6f, vel, 0.0f, 12.0f);
            else if (res == 14 && clip) DrumPatternOps::applyDrumRoll(*clip, sl.midiNote, stepIndex * stepBeats, stepBeats * 2.0, 32, vel, vel * 0.6f, 0.0f, -12.0f);
            else if (res == 15 && clip) DrumPatternOps::applyDrumRoll(*clip, sl.midiNote, stepIndex * stepBeats, stepBeats * 2.0, 24, vel * 0.6f, vel, 0.0f, 0.0f);
            else if (res == 33) {
                DrumSlotModel dup = sl;
                dup.slotId = ProjectModel::generateId("dslot");
                dup.name = sl.name + " Copy";
                dup.midiNote = trk->drumRack.baseMidiNote + static_cast<int>(trk->drumRack.slots.size());
                dup.fxSlots.clear();
                if (clip) DrumPatternOps::duplicateDrumRowPattern(*clip, sl.midiNote, dup.midiNote);
                trk->drumRack.slots.push_back(std::move(dup));
            } else if (res == 34 && clip) {
                DrumPatternOps::clearDrumRow(*clip, sl.midiNote);
            } else if (res == 35 && trk->drumRack.slots.size() > 1) {
                if (clip) DrumPatternOps::clearDrumRow(*clip, sl.midiNote);
                trk->drumRack.slots.erase(trk->drumRack.slots.begin() + rowIndex);
            }
            if (safeThis->onAfterEdit) safeThis->onAfterEdit("Drum Row Action");
            if (safeThis->onPatternMutated) safeThis->onPatternMutated();
            safeThis->rebuildLayout();
        });
}

void DrumSequencerPanel::loadSampleForRowPrompt(int rowIndex) {
    fileChooser_ = std::make_unique<juce::FileChooser>("Select Drum Sample", juce::File(), "*.wav;*.aiff;*.flac;*.ogg;*.mp3");
    juce::Component::SafePointer<DrumSequencerPanel> safeThis(this);
    fileChooser_->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [safeThis, rowIndex](const juce::FileChooser& fc) {
            if (!safeThis) return;
            const auto f = fc.getResult();
            if (!f.existsAsFile()) return;
            if (auto* t = safeThis->getTrack()) {
                if (rowIndex >= 0 && rowIndex < static_cast<int>(t->drumRack.slots.size())) {
                    if (safeThis->onBeforeEdit) safeThis->onBeforeEdit("Load Drum Sample");
                    auto& sl = t->drumRack.slots[static_cast<size_t>(rowIndex)];
                    sl.sampleFilePath = f.getFullPathName().toStdString();
                    sl.name = f.getFileNameWithoutExtension().toStdString();
                    if (safeThis->onAfterEdit) safeThis->onAfterEdit("Load Drum Sample");
                    if (safeThis->onPatternMutated) safeThis->onPatternMutated();
                    safeThis->repaint();
                }
            }
        });
}

void DrumSequencerPanel::renameRowPrompt(int rowIndex) {
    auto* t = getTrack();
    if (!t || rowIndex < 0 || rowIndex >= static_cast<int>(t->drumRack.slots.size())) return;
    auto* aw = new juce::AlertWindow("Rename Drum Slot", "Slot name:", juce::MessageBoxIconType::NoIcon);
    aw->addTextEditor("name", t->drumRack.slots[static_cast<size_t>(rowIndex)].name);
    aw->addButton("OK", 1, juce::KeyPress(juce::KeyPress::returnKey));
    aw->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));

    juce::Component::SafePointer<DrumSequencerPanel> safeThis(this);
    aw->enterModalState(true, juce::ModalCallbackFunction::create([safeThis, rowIndex, aw](int res) {
        if (res == 1 && safeThis) {
            if (auto* trk = safeThis->getTrack()) {
                const auto name = aw->getTextEditorContents("name").trim().toStdString();
                if (!name.empty() && rowIndex < static_cast<int>(trk->drumRack.slots.size())) {
                    trk->drumRack.slots[static_cast<size_t>(rowIndex)].name = name;
                    safeThis->repaint();
                }
            }
        }
        delete aw;
    }), true);
}

void DrumSequencerPanel::addDrumRow() {
    auto* t = getTrack();
    if (!t) return;
    if (onBeforeEdit) onBeforeEdit("Add Drum Row");
    t->drumRack.enabled = true;
    DrumSlotModel s;
    s.slotId = ProjectModel::generateId("dslot");
    s.name = "Perc " + std::to_string(t->drumRack.slots.size() + 1);
    s.colorHex = "#4EA8A1";
    s.midiNote = t->drumRack.baseMidiNote + static_cast<int>(t->drumRack.slots.size());
    t->drumRack.slots.push_back(std::move(s));
    if (onAfterEdit) onAfterEdit("Add Drum Row");
    if (onPatternMutated) onPatternMutated();
    rebuildLayout();
}

bool DrumSequencerPanel::isInterestedInFileDrag(const juce::StringArray& files) {
    for (const auto& f : files) {
        if (f.endsWithIgnoreCase(".wav") || f.endsWithIgnoreCase(".aif") || f.endsWithIgnoreCase(".aiff") ||
            f.endsWithIgnoreCase(".flac") || f.endsWithIgnoreCase(".ogg") || f.endsWithIgnoreCase(".mp3")) {
            return true;
        }
    }
    return false;
}

void DrumSequencerPanel::filesDropped(const juce::StringArray& files, int, int y) {
    if (files.isEmpty()) return;
    auto* t = getTrack();
    if (!t || !t->drumRack.enabled) return;
    int rowIdx = getRowIndexAtY(y, nullptr);
    if (rowIdx < 0 || rowIdx >= static_cast<int>(t->drumRack.slots.size())) {
        rowIdx = 0;
    }
    if (t->drumRack.slots.empty()) return;

    const juce::File f(files[0]);
    if (onBeforeEdit) onBeforeEdit("Drop Drum Sample");
    auto& sl = t->drumRack.slots[static_cast<size_t>(rowIdx)];
    sl.sampleFilePath = f.getFullPathName().toStdString();
    sl.name = f.getFileNameWithoutExtension().toStdString();
    if (onAfterEdit) onAfterEdit("Drop Drum Sample");
    if (onPatternMutated) onPatternMutated();
    repaint();
}

bool DrumSequencerPanel::isInterestedInDragSource(const SourceDetails& details) {
    const auto desc = details.description.toString();
    if (!desc.startsWith("file:")) return false;
    return isInterestedInFileDrag(juce::StringArray(desc.fromFirstOccurrenceOf("file:", false, false)));
}

void DrumSequencerPanel::itemDropped(const SourceDetails& details) {
    const auto desc = details.description.toString();
    if (!desc.startsWith("file:")) return;
    const auto path = desc.fromFirstOccurrenceOf("file:", false, false);
    filesDropped(juce::StringArray(path), details.localPosition.x, details.localPosition.y);
}

} // namespace angeldaw
