#include "TrackHeaderComponent.h"

#include "../theme/AngelDawLookAndFeel.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

class TrackParamPill : public juce::Component,
                       public juce::SettableTooltipClient {
public:
    enum class Mode { Volume, Pan, Send };

    TrackParamPill(Mode mode, juce::String tag, float initialValue)
        : mode_(mode), tag_(std::move(tag)) {
        switch (mode_) {
            case Mode::Volume:
                minVal_ = -60.0f;
                maxVal_ = 6.0f;
                defaultVal_ = 0.0f;
                accent_ = Palette::accentTeal;
                break;
            case Mode::Pan:
                minVal_ = -1.0f;
                maxVal_ = 1.0f;
                defaultVal_ = 0.0f;
                accent_ = Palette::accentTeal;
                break;
            case Mode::Send:
                minVal_ = -60.0f;
                maxVal_ = 6.0f;
                defaultVal_ = -60.0f;
                accent_ = Palette::accentAmber;
                break;
        }
        value_ = std::clamp(initialValue, minVal_, maxVal_);
        setRepaintsOnMouseActivity(true);
        updateTooltipText();
    }

    float getValue() const noexcept { return value_; }

    void setValue(float v, juce::NotificationType notif = juce::dontSendNotification) {
        const float clamped = std::clamp(v, minVal_, maxVal_);
        if (std::abs(clamped - value_) > 0.0005f) {
            value_ = clamped;
            updateTooltipText();
            repaint();
            if (notif != juce::dontSendNotification && onValueChanged) {
                onValueChanged(value_);
            }
        }
    }

    std::function<void(float)> onValueChanged;

    void paint(juce::Graphics& g) override {
        const auto b = getLocalBounds().toFloat();
        g.setColour(Palette::recessedBg);
        g.fillRoundedRectangle(b, 3.0f);

        auto inner = b.reduced(1.0f);
        if (mode_ == Mode::Pan) {
            const float cx = inner.getCentreX();
            const float norm = std::clamp(value_, -1.0f, 1.0f);
            if (std::abs(norm) > 0.01f) {
                const float w = std::abs(norm) * (inner.getWidth() * 0.5f);
                const float fx = (norm >= 0.0f) ? cx : (cx - w);
                g.setColour(accent_.withAlpha(dragging_ ? 0.50f : 0.34f));
                g.fillRect(fx, inner.getY(), w, inner.getHeight());
            }
            const float ix = cx + norm * (inner.getWidth() * 0.5f - 1.0f);
            g.setColour(accent_);
            g.fillRect(ix - 0.75f, inner.getY() + 1.0f, 1.5f, inner.getHeight() - 2.0f);
        } else {
            const float norm = std::clamp((value_ - minVal_) / (maxVal_ - minVal_), 0.0f, 1.0f);
            if (norm > 0.002f) {
                auto fill = inner;
                fill.setWidth(inner.getWidth() * norm);
                g.setColour(accent_.withAlpha(dragging_ ? 0.50f : 0.34f));
                g.fillRoundedRectangle(fill, 2.0f);
                const float ix = inner.getX() + inner.getWidth() * norm;
                g.setColour(accent_);
                g.fillRect(ix - 1.0f, inner.getY() + 1.0f, 1.5f, inner.getHeight() - 2.0f);
            }
        }

        g.setColour((hovered_ || dragging_) ? accent_ : Palette::border);
        g.drawRoundedRectangle(b.reduced(0.5f), 3.0f, 1.0f);

        g.setFont(juce::FontOptions(dragging_ || hovered_ ? 10.5f : 10.0f,
                                    dragging_ ? juce::Font::bold : juce::Font::plain));
        if (mode_ == Mode::Send) {
            g.setColour(Palette::textMuted);
            g.drawText(tag_, getLocalBounds().reduced(4, 0), juce::Justification::centredLeft, false);
            g.setColour(value_ <= -59.95f ? Palette::textMuted : Palette::textPrimary);
            g.drawText(formatReadout(), getLocalBounds().reduced(4, 0), juce::Justification::centredRight, false);
        } else {
            g.setColour((mode_ == Mode::Volume && value_ <= -59.95f) ? Palette::textMuted : Palette::textPrimary);
            g.drawText(formatReadout(), getLocalBounds().reduced(3, 0), juce::Justification::centred, false);
        }
    }

    void mouseEnter(const juce::MouseEvent&) override {
        hovered_ = true;
        updateTooltipText();
        repaint();
    }

    void mouseExit(const juce::MouseEvent&) override {
        hovered_ = false;
        repaint();
    }

    void mouseDown(const juce::MouseEvent& e) override {
        if (e.mods.isPopupMenu()) return;
        dragging_ = true;
        dragStartPos_ = e.getPosition();
        dragStartVal_ = value_;
        setMouseCursor(juce::MouseCursor::LeftRightResizeCursor);
        repaint();
    }

    void mouseDrag(const juce::MouseEvent& e) override {
        if (!dragging_) return;
        const int dx = e.x - dragStartPos_.x;
        const int dy = dragStartPos_.y - e.y;
        const int deltaPx = (std::abs(dx) >= std::abs(dy)) ? dx : dy;
        const float sens = (mode_ == Mode::Pan)
                               ? (e.mods.isShiftDown() ? 0.004f : 0.016f)
                               : (e.mods.isShiftDown() ? 0.12f : 0.55f);
        setValue(dragStartVal_ + static_cast<float>(deltaPx) * sens, juce::sendNotification);
    }

    void mouseUp(const juce::MouseEvent&) override {
        if (dragging_) {
            dragging_ = false;
            setMouseCursor(juce::MouseCursor::NormalCursor);
            repaint();
        }
    }

    void mouseDoubleClick(const juce::MouseEvent& e) override {
        if (e.mods.isPopupMenu()) return;
        setValue(defaultVal_, juce::sendNotification);
    }

private:
    juce::String formatReadout() const {
        if (mode_ == Mode::Pan) {
            const int pct = static_cast<int>(std::round(value_ * 50.0f));
            if (pct == 0) return "C";
            return juce::String(std::abs(pct)) + (pct < 0 ? "L" : "R");
        }
        if (value_ <= -59.95f) return "-inf";
        if (mode_ == Mode::Volume) {
            return (value_ > 0.0f ? "+" : "") + juce::String(value_, 1) + " dB";
        }
        return (value_ > 0.0f ? "+" : "") + juce::String(value_, 1);
    }

    void updateTooltipText() {
        if (mode_ == Mode::Volume) {
            const juce::String dbStr = (value_ <= -59.95f) ? "-inf dB" : ((value_ > 0.0f ? "+" : "") + juce::String(value_, 1) + " dB");
            setTooltip("Volume: " + dbStr + " (Shift-drag fine, double-click 0.0 dB)");
        } else if (mode_ == Mode::Pan) {
            setTooltip("Pan: " + formatReadout() + " (Shift-drag fine, double-click Center)");
        } else {
            const float lin = (value_ <= -60.0f) ? 0.0f : std::pow(10.0f, value_ / 20.0f);
            const int pct = static_cast<int>(std::round(lin * 100.0f));
            const juce::String dbStr = (value_ <= -59.95f) ? "-inf dB" : ((value_ > 0.0f ? "+" : "") + juce::String(value_, 1) + " dB");
            setTooltip("Send " + tag_ + ": " + dbStr + " (" + juce::String(pct) + "%) — Shift-drag fine, double-click -inf");
        }
    }

    Mode mode_;
    juce::String tag_;
    float minVal_ = -60.0f;
    float maxVal_ = 6.0f;
    float defaultVal_ = 0.0f;
    float value_ = 0.0f;
    juce::Colour accent_;
    bool hovered_ = false;
    bool dragging_ = false;
    juce::Point<int> dragStartPos_;
    float dragStartVal_ = 0.0f;
};

TrackHeaderComponent::TrackHeaderComponent(const TrackModel& track,
                                           int nestingDepth,
                                           bool isSelected,
                                           const std::vector<std::string>& inputOptions,
                                           const std::string& outputBusLabel,
                                           const std::string& audioDeviceTooltip)
    : track_(track), nestingDepth_(nestingDepth), outputBusLabel_(outputBusLabel), isSelected_(isSelected) {
    if (track_.type == TrackType::Group) {
        foldBtn_.setIconId(track_.folded ? AngelIcons::IconId::Unfold : AngelIcons::IconId::Fold);
        foldBtn_.setTooltip(track_.folded ? "Unfold Group" : "Fold Group");
        foldBtn_.onClick = [this]() {
            if (onToggleFold) onToggleFold(track_.id);
        };
        addAndMakeVisible(foldBtn_);
    }

    nameLabel_.setText(track_.name, juce::dontSendNotification);
    nameLabel_.setFont(juce::FontOptions(12.0f, track_.type == TrackType::Group ? juce::Font::bold : juce::Font::plain));
    nameLabel_.setEditable(false, true, false);
    nameLabel_.setWantsKeyboardFocus(false);
    nameLabel_.onTextChange = [this]() {
        if (onRequestRenameTrack) onRequestRenameTrack(track_.id, nameLabel_.getText().trim().toStdString());
    };
    addAndMakeVisible(nameLabel_);

    if (track_.type != TrackType::Master) {
        muteBtn_.setClickingTogglesState(true);
        muteBtn_.setWantsKeyboardFocus(false);
        muteBtn_.setToggleState(track_.mute, juce::dontSendNotification);
        muteBtn_.setColour(juce::TextButton::buttonOnColourId, Palette::accentAmber);
        muteBtn_.setTooltip("Mute Track");
        muteBtn_.onClick = [this]() {
            if (onMuteChanged) onMuteChanged(track_.id, muteBtn_.getToggleState());
        };
        addAndMakeVisible(muteBtn_);

        soloBtn_.setClickingTogglesState(true);
        soloBtn_.setWantsKeyboardFocus(false);
        soloBtn_.setToggleState(track_.solo, juce::dontSendNotification);
        soloBtn_.setColour(juce::TextButton::buttonOnColourId, Palette::accentTeal);
        soloBtn_.setTooltip("Solo Track");
        soloBtn_.onClick = [this]() {
            if (onSoloChanged) onSoloChanged(track_.id, soloBtn_.getToggleState());
        };
        addAndMakeVisible(soloBtn_);
    }

    if (track_.type == TrackType::Audio || track_.type == TrackType::Midi) {
        armBtn_.setClickingTogglesState(true);
        armBtn_.setWantsKeyboardFocus(false);
        armBtn_.setToggleState(track_.recordArm, juce::dontSendNotification);
        armBtn_.setColour(juce::TextButton::buttonOnColourId, Palette::accentRed);
        armBtn_.setTooltip("Record Arm");
        armBtn_.onClick = [this]() {
            if (onArmChanged) onArmChanged(track_.id, armBtn_.getToggleState());
        };
        addAndMakeVisible(armBtn_);

        const std::string currentIn = (track_.type == TrackType::Audio) ? track_.audioInputChannel : track_.midiInputDevice;
        int selectedIdx = 1;
        for (size_t i = 0; i < inputOptions.size(); ++i) {
            inputCombo_.addItem(inputOptions[i], static_cast<int>(i + 1));
            if (inputOptions[i] == currentIn) {
                selectedIdx = static_cast<int>(i + 1);
            }
        }
        if (inputOptions.empty()) {
            inputCombo_.addItem(currentIn.empty() ? "All Ins" : currentIn, 1);
        }
        inputCombo_.setSelectedId(selectedIdx, juce::dontSendNotification);
        inputCombo_.setJustificationType(juce::Justification::centredLeft);
        inputCombo_.setWantsKeyboardFocus(false);
        if (track_.type == TrackType::Audio && !audioDeviceTooltip.empty()) {
            inputCombo_.setTooltip("Audio Device: " + juce::String(audioDeviceTooltip));
        } else if (track_.type == TrackType::Midi) {
            inputCombo_.setTooltip("MIDI Input Device");
        }
        inputCombo_.onChange = [this]() {
            const auto text = inputCombo_.getText().toStdString();
            if (track_.type == TrackType::Audio) {
                track_.audioInputChannel = text;
                if (onAudioInputChanged) onAudioInputChanged(track_.id, text);
            } else {
                track_.midiInputDevice = text;
                if (onMidiInputChanged) onMidiInputChanged(track_.id, text);
            }
        };
        addChildComponent(inputCombo_);

        auto syncMonButtons = [this]() {
            monInBtn_.setToggleState(track_.monitorMode == MonitorMode::In, juce::dontSendNotification);
            monAutoBtn_.setToggleState(track_.monitorMode == MonitorMode::Auto, juce::dontSendNotification);
            monOffBtn_.setToggleState(track_.monitorMode == MonitorMode::Off, juce::dontSendNotification);
        };
        monInBtn_.setWantsKeyboardFocus(false);
        monAutoBtn_.setWantsKeyboardFocus(false);
        monOffBtn_.setWantsKeyboardFocus(false);
        monInBtn_.setColour(juce::TextButton::buttonOnColourId, Palette::accentTeal);
        monAutoBtn_.setColour(juce::TextButton::buttonOnColourId, Palette::accentAmber);
        monOffBtn_.setColour(juce::TextButton::buttonOnColourId, Palette::border.brighter(0.2f));
        monInBtn_.setTooltip("Input Monitor: In");
        monAutoBtn_.setTooltip("Input Monitor: Auto");
        monOffBtn_.setTooltip("Input Monitor: Off");
        syncMonButtons();

        monInBtn_.onClick = [this, syncMonButtons]() {
            track_.monitorMode = MonitorMode::In;
            syncMonButtons();
            if (onMonitorModeChanged) onMonitorModeChanged(track_.id, MonitorMode::In);
        };
        monAutoBtn_.onClick = [this, syncMonButtons]() {
            track_.monitorMode = MonitorMode::Auto;
            syncMonButtons();
            if (onMonitorModeChanged) onMonitorModeChanged(track_.id, MonitorMode::Auto);
        };
        monOffBtn_.onClick = [this, syncMonButtons]() {
            track_.monitorMode = MonitorMode::Off;
            syncMonButtons();
            if (onMonitorModeChanged) onMonitorModeChanged(track_.id, MonitorMode::Off);
        };
        addChildComponent(monInBtn_);
        addChildComponent(monAutoBtn_);
        addChildComponent(monOffBtn_);
    }

    outputLabel_.setText("-> " + outputBusLabel_, juce::dontSendNotification);
    outputLabel_.setFont(Typography::fontSmall());
    outputLabel_.setColour(juce::Label::textColourId, Palette::textPrimary.withAlpha(0.88f));
    outputLabel_.setJustificationType(juce::Justification::centredLeft);
    addChildComponent(outputLabel_);

    volPill_ = std::make_unique<TrackParamPill>(TrackParamPill::Mode::Volume, "V", track_.volumeDb);
    volPill_->onValueChanged = [this](float val) {
        track_.volumeDb = val;
        if (onVolumeChanged) onVolumeChanged(track_.id, track_.volumeDb);
    };
    addChildComponent(*volPill_);

    panPill_ = std::make_unique<TrackParamPill>(TrackParamPill::Mode::Pan, "P", track_.pan);
    panPill_->onValueChanged = [this](float val) {
        track_.pan = val;
        if (onPanChanged) onPanChanged(track_.id, track_.pan);
    };
    addChildComponent(*panPill_);

    for (size_t si = 0; si < track_.sends.size(); ++si) {
        const auto& s = track_.sends[si];
        const auto tag = juce::String::charToString(static_cast<juce::juce_wchar>('A' + static_cast<int>(si)));
        auto pill = std::make_unique<TrackParamPill>(TrackParamPill::Mode::Send, tag, s.levelDb);
        const std::string retId = s.returnTrackId;
        pill->onValueChanged = [this, retId](float val) {
            for (auto& ts : track_.sends) {
                if (ts.returnTrackId == retId) ts.levelDb = val;
            }
            if (onSendChanged) onSendChanged(track_.id, retId, val);
        };
        addChildComponent(*pill);
        sendPills_.push_back(std::move(pill));
    }

    addMouseListener(this, true);
}

TrackHeaderComponent::~TrackHeaderComponent() {
    removeMouseListener(this);
}

void TrackHeaderComponent::setSelected(bool selected) {
    if (isSelected_ != selected) {
        isSelected_ = selected;
        repaint();
    }
}

void TrackHeaderComponent::setMeterReading(const TrackMeterReading& reading) {
    constexpr float kFalloff = 0.82f; // ~30 Hz exponential falloff
    const float prevL = displayPeakL_;
    const float prevR = displayPeakR_;
    const float prevHoldL = peakHoldL_;
    const float prevHoldR = peakHoldR_;
    const bool prevClipped = clipped_;

    displayPeakL_ = (reading.peakL >= displayPeakL_) ? reading.peakL : (displayPeakL_ * kFalloff);
    displayPeakR_ = (reading.peakR >= displayPeakR_) ? reading.peakR : (displayPeakR_ * kFalloff);
    if (displayPeakL_ < 0.0005f) displayPeakL_ = 0.0f;
    if (displayPeakR_ < 0.0005f) displayPeakR_ = 0.0f;

    peakHoldL_ = (reading.peakL >= peakHoldL_) ? reading.peakL : std::max(0.0f, peakHoldL_ * 0.96f);
    peakHoldR_ = (reading.peakR >= peakHoldR_) ? reading.peakR : std::max(0.0f, peakHoldR_ * 0.96f);
    if (peakHoldL_ < 0.0005f) peakHoldL_ = 0.0f;
    if (peakHoldR_ < 0.0005f) peakHoldR_ = 0.0f;

    if (reading.clippedL || reading.clippedR || reading.peakL > 1.0f || reading.peakR > 1.0f) {
        clipped_ = true;
    }

    if (std::abs(displayPeakL_ - prevL) > 0.001f || std::abs(displayPeakR_ - prevR) > 0.001f ||
        std::abs(peakHoldL_ - prevHoldL) > 0.001f || std::abs(peakHoldR_ - prevHoldR) > 0.001f ||
        clipped_ != prevClipped) {
        repaint(meterBounds_.expanded(2));
    }
}

void TrackHeaderComponent::paint(juce::Graphics& g) {
    auto accent = juce::Colour::fromString("ff" + juce::String(track_.colorHex).trimCharactersAtStart("#"));
    if (accent.isTransparent()) accent = Palette::accentTeal;
    const auto baseBg = Palette::panelBg.interpolatedWith(accent, isSelected_ ? 0.42f : 0.28f);
    g.fillAll(baseBg);

    if (isSelected_) {
        g.setColour(Palette::textPrimary.withAlpha(0.55f));
        g.drawRect(getLocalBounds().reduced(0, 1), 1);
    }

    if (dragHover_) {
        g.setColour(Palette::accentTeal.withAlpha(0.25f));
        g.fillAll();
        g.setColour(Palette::accentTeal);
        g.drawRect(getLocalBounds(), 2);
    }

    const int indentX = nestingDepth_ * 10;
    g.setColour(accent);
    g.fillRect(indentX, 0, 4, getHeight());

    // Stereo level meter + latching clip LED on right edge
    if (!meterBounds_.isEmpty()) {
        g.setColour(Palette::recessedBg);
        g.fillRect(meterBounds_);
        g.setColour(Palette::border.withAlpha(0.6f));
        g.drawRect(meterBounds_, 1);

        // Clipping LED cap at top
        g.setColour(clipped_ ? Palette::accentRed : Palette::recessedBg.brighter(0.08f));
        g.fillRect(clipLedBounds_);
        if (clipped_) {
            g.setColour(Palette::accentRed.brighter(0.25f));
            g.drawRect(clipLedBounds_, 1);
        }

        const auto barsArea = meterBounds_.withTop(clipLedBounds_.getBottom() + 1).reduced(1, 1);
        if (barsArea.getHeight() >= 4 && barsArea.getWidth() >= 5) {
            const int barW = std::max(2, (barsArea.getWidth() - 1) / 2);
            const int barH = barsArea.getHeight();
            const int leftX = barsArea.getX();
            const int rightX = leftX + barW + 1;

            juce::ColourGradient grad(Palette::accentAmber, 0.0f, static_cast<float>(barsArea.getY()),
                                      Palette::accentTeal, 0.0f, static_cast<float>(barsArea.getBottom()), false);
            grad.addColour(0.45, Palette::accentGreen);

            auto drawChannelBar = [&](int bx, float peak, float hold) {
                const float norm = juce::jlimit(0.0f, 1.0f, peak);
                const int fillH = static_cast<int>(norm * static_cast<float>(barH));
                if (fillH > 0) {
                    g.setGradientFill(grad);
                    g.fillRect(bx, barsArea.getBottom() - fillH, barW, fillH);
                    if (norm >= 0.98f) {
                        g.setColour(Palette::accentRed);
                        g.fillRect(bx, barsArea.getY(), barW, std::max(2, barH / 12));
                    }
                }
                const float hNorm = juce::jlimit(0.0f, 1.0f, hold);
                if (hNorm > 0.01f) {
                    const int hy = barsArea.getBottom() - std::max(1, static_cast<int>(hNorm * static_cast<float>(barH)));
                    g.setColour(hNorm >= 0.98f ? Palette::accentRed : Palette::textPrimary.withAlpha(0.8f));
                    g.fillRect(bx, hy, barW, 1);
                }
            };

            drawChannelBar(leftX, displayPeakL_, peakHoldL_);
            drawChannelBar(rightX, displayPeakR_, peakHoldR_);
        }
    }

    g.setColour(Palette::border);
    g.drawLine(0.0f, static_cast<float>(getHeight() - 1), static_cast<float>(getWidth()), static_cast<float>(getHeight() - 1));
}

void TrackHeaderComponent::resized() {
    auto full = getLocalBounds();
    meterBounds_ = full.removeFromRight(13).reduced(2, 3);
    clipLedBounds_ = meterBounds_.withHeight(5);

    auto area = full.reduced(4, 2);
    area.removeFromLeft(nestingDepth_ * 10 + 5);

    const bool isAudioOrMidi = (track_.type == TrackType::Audio || track_.type == TrackType::Midi);
    const int h = getHeight();
    const bool compactMode = (h < 50);
    const bool showIoRow = isAudioOrMidi && (h >= 72 || (h >= 56 && track_.recordArm));
    const bool showMixRow = (h >= 50);

    auto topRow = showMixRow ? area.removeFromTop(21) : area;

    if (track_.type == TrackType::Group) {
        foldBtn_.setBounds(topRow.removeFromLeft(18));
        topRow.removeFromLeft(2);
    }

    if (isAudioOrMidi) {
        armBtn_.setBounds(topRow.removeFromRight(22));
        topRow.removeFromRight(2);
    }
    if (track_.type != TrackType::Master) {
        soloBtn_.setBounds(topRow.removeFromRight(22));
        topRow.removeFromRight(2);
        muteBtn_.setBounds(topRow.removeFromRight(22));
        topRow.removeFromRight(4);
    }

    if (compactMode) {
        volPill_->setVisible(true);
        volPill_->setBounds(topRow.removeFromRight(54).reduced(0, 1));
        topRow.removeFromRight(4);
    }

    nameLabel_.setBounds(topRow);

    if (showIoRow) {
        area.removeFromTop(2);
        auto ioRow = area.removeFromTop(20);
        monOffBtn_.setVisible(true);
        monAutoBtn_.setVisible(true);
        monInBtn_.setVisible(true);
        inputCombo_.setVisible(true);

        monOffBtn_.setBounds(ioRow.removeFromRight(20));
        ioRow.removeFromRight(2);
        monAutoBtn_.setBounds(ioRow.removeFromRight(20));
        ioRow.removeFromRight(2);
        monInBtn_.setBounds(ioRow.removeFromRight(20));
        ioRow.removeFromRight(4);
        inputCombo_.setBounds(ioRow);
    } else {
        inputCombo_.setVisible(false);
        monInBtn_.setVisible(false);
        monAutoBtn_.setVisible(false);
        monOffBtn_.setVisible(false);
    }

    if (showMixRow) {
        area.removeFromTop(2);
        auto mixRow = area.removeFromTop(22);

        const size_t inlineSends = (h >= 66) ? std::min<size_t>(2, sendPills_.size()) : 0;
        for (size_t i = 0; i < sendPills_.size(); ++i) {
            sendPills_[i]->setVisible(false);
        }

        for (size_t i = 0; i < inlineSends; ++i) {
            const size_t idx = inlineSends - 1 - i;
            sendPills_[idx]->setVisible(true);
            sendPills_[idx]->setBounds(mixRow.removeFromRight(42));
            mixRow.removeFromRight(3);
        }

        panPill_->setVisible(true);
        panPill_->setBounds(mixRow.removeFromRight(38));
        mixRow.removeFromRight(3);

        volPill_->setVisible(true);
        volPill_->setBounds(mixRow.removeFromRight(54));
        mixRow.removeFromRight(4);

        outputLabel_.setVisible(mixRow.getWidth() >= 22);
        outputLabel_.setBounds(mixRow);

        if (h >= 96 && sendPills_.size() > 2) {
            area.removeFromTop(2);
            auto extraRow = area.removeFromTop(20);
            for (size_t i = 2; i < sendPills_.size(); ++i) {
                if (extraRow.getWidth() < 42) break;
                sendPills_[i]->setVisible(true);
                sendPills_[i]->setBounds(extraRow.removeFromLeft(44));
                extraRow.removeFromLeft(3);
            }
        }
    } else {
        outputLabel_.setVisible(false);
        panPill_->setVisible(false);
        if (!compactMode) volPill_->setVisible(false);
        for (auto& s : sendPills_) s->setVisible(false);
    }
}

void TrackHeaderComponent::mouseMove(const juce::MouseEvent& e) {
    setMouseCursor(e.y >= getHeight() - 5 ? juce::MouseCursor::UpDownResizeCursor
                                          : juce::MouseCursor::NormalCursor);
}

bool TrackHeaderComponent::isInterestedInDragSource(const SourceDetails& dragSourceDetails) {
    const auto desc = dragSourceDetails.description.toString();
    if (desc.startsWith("track:")) {
        return track_.type != TrackType::Return && track_.type != TrackType::Master;
    }
    return desc.startsWith("fxslot:") || desc.startsWith("rack:") || desc.startsWith("plugin:");
}

void TrackHeaderComponent::itemDragEnter(const SourceDetails& dragSourceDetails) {
    const auto desc = dragSourceDetails.description.toString();
    if (desc.startsWith("track:")) {
        itemDragMove(dragSourceDetails);
        return;
    }
    dragHover_ = true;
    repaint();
}

void TrackHeaderComponent::itemDragMove(const SourceDetails& dragSourceDetails) {
    const auto desc = dragSourceDetails.description.toString();
    if (!desc.startsWith("track:")) return;
    const auto draggedId = desc.fromFirstOccurrenceOf("track:", false, false).toStdString();
    if (draggedId.empty() || draggedId == track_.id) return;

    const int h = std::max(1, getHeight());
    const int y = dragSourceDetails.localPosition.y;
    bool dropIntoGroup = false;
    bool insertAfter = false;
    if (track_.type == TrackType::Group && y >= h / 4 && y <= (h * 3) / 4) {
        dropIntoGroup = true;
    } else {
        insertAfter = (y >= h / 2);
    }
    if (onTrackDragHover) {
        onTrackDragHover(draggedId, track_.id, dropIntoGroup, insertAfter);
    }
}

void TrackHeaderComponent::itemDragExit(const SourceDetails& dragSourceDetails) {
    if (dragSourceDetails.description.toString().startsWith("track:")) {
        if (onTrackDragExit) onTrackDragExit();
        return;
    }
    dragHover_ = false;
    repaint();
}

void TrackHeaderComponent::itemDropped(const SourceDetails& dragSourceDetails) {
    dragHover_ = false;
    repaint();
    const auto desc = dragSourceDetails.description.toString();
    if (desc.startsWith("track:")) {
        if (onTrackDragExit) onTrackDragExit();
        const auto draggedId = desc.fromFirstOccurrenceOf("track:", false, false).toStdString();
        if (draggedId.empty() || draggedId == track_.id) return;
        const int h = std::max(1, getHeight());
        const int y = dragSourceDetails.localPosition.y;
        bool dropIntoGroup = false;
        bool insertAfter = false;
        if (track_.type == TrackType::Group && y >= h / 4 && y <= (h * 3) / 4) {
            dropIntoGroup = true;
        } else {
            insertAfter = (y >= h / 2);
        }
        if (onTrackDropped) {
            onTrackDropped(draggedId, track_.id, dropIntoGroup, insertAfter);
        }
        return;
    }
    if (desc.startsWith("plugin:")) {
        const auto pluginId = desc.fromFirstOccurrenceOf("plugin:", false, false).toStdString();
        if (onBrowserPluginDropped && !pluginId.empty()) {
            onBrowserPluginDropped(pluginId, track_.id);
        }
        return;
    }
    if (desc.startsWith("rack:")) {
        const auto rackName = desc.fromFirstOccurrenceOf("rack:", false, false).toStdString();
        if (onFxRackDropped && !rackName.empty()) {
            onFxRackDropped(rackName, track_.id);
        }
        return;
    }
    if (!desc.startsWith("fxslot:")) return;
    const auto payload = desc.fromFirstOccurrenceOf("fxslot:", false, false);
    const auto slotId = payload.upToFirstOccurrenceOf("|", false, false).toStdString();
    const bool copy = payload.fromFirstOccurrenceOf("|", false, false) == "1";
    if (onPluginSlotDropped && !slotId.empty()) {
        onPluginSlotDropped(slotId, track_.id, copy);
    }
}

void TrackHeaderComponent::mouseDown(const juce::MouseEvent& e) {
    if (clipLedBounds_.expanded(2).contains(e.getPosition()) && clipped_) {
        clipped_ = false;
        if (onResetClipLatch) onResetClipLatch(track_.id);
        repaint(meterBounds_.expanded(2));
        return;
    }
    if (onSelectTrack) {
        onSelectTrack(track_.id, e.mods.isShiftDown(), e.mods.isCommandDown() || e.mods.isCtrlDown());
    }

    if (e.mods.isPopupMenu()) {
        juce::PopupMenu menu;
        menu.addItem(10, "Rename Track");
        if (track_.type != TrackType::Master) {
            menu.addItem(11, "Duplicate Track (Ctrl+D)");
        }
        if (track_.type == TrackType::Midi) {
            menu.addItem(16, track_.drumRack.enabled ? "Disable Drum Rack Sequencer" : "Enable Drum Rack Sequencer");
        }
        if (track_.type == TrackType::Audio || track_.type == TrackType::Midi) {
            menu.addItem(14, "Freeze & Flatten Track to Audio");
        }
        if (track_.type == TrackType::Audio || track_.type == TrackType::Midi || track_.type == TrackType::Group) {
            menu.addItem(19, track_.type == TrackType::Group
                                 ? "Bounce Group to New Audio Track (with FX)"
                                 : "Bounce Track to New Audio Track (with FX)");
        }
        if (track_.type == TrackType::Audio) {
            menu.addItem(18, "Clean Track Audio (Hum + Denoise)...");
        }
        menu.addItem(15, "Reset Track Height");
        menu.addSeparator();
        menu.addItem(12, "Copy FX Chain");
        menu.addItem(13, "Paste FX Chain");
        menu.addSeparator();
        menu.addItem(1, "Scale Awareness: " + juce::String(track_.scaleAwarenessEnabled ? "ON (Turn Off)" : "OFF (Turn On)"));
        menu.addItem(2, "Group Selected Tracks (Ctrl+G)");
        if (track_.type == TrackType::Group) {
            menu.addItem(3, "Ungroup (Remove Group FX) (Ctrl+G)");
        }

        juce::PopupMenu colorMenu;
        const std::pair<const char*, const char*> colors[] = {
            {"Slate Teal", "#4E827F"},
            {"Dusty Amber", "#B57845"},
            {"Muted Violet", "#7666B5"},
            {"Sage Olive", "#898E4B"},
            {"Terracotta", "#A85D52"},
            {"Steel Blue", "#4F6F94"},
            {"Warm Gold", "#9E844B"},
            {"Charcoal", "#5A6270"}
        };
        for (int i = 0; i < 8; ++i) {
            colorMenu.addItem(100 + i, colors[i].first);
        }
        menu.addSubMenu("Track Color", colorMenu);

        menu.addSeparator();
        menu.addItem(4, "Add Audio Track (Ctrl+T)");
        menu.addItem(5, "Add MIDI Track (Ctrl+Shift+T)");
        menu.addItem(17, "Add Drum Rack Track (Ctrl+Alt+T)");
        menu.addItem(6, "Add Return Track");
        if (track_.type != TrackType::Master) {
            menu.addSeparator();
            menu.addItem(7, track_.type == TrackType::Group ? "Delete Group & Child Tracks" : "Delete Track");
        }

        juce::Component::SafePointer<TrackHeaderComponent> safeThis(this);
        const std::string trackIdCopy = track_.id;
        const bool curScaleAware = track_.scaleAwarenessEnabled;
        const juce::Rectangle<int> anchor(e.getScreenX(), e.getScreenY(), 1, 1);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea(anchor),
            [safeThis, trackIdCopy, curScaleAware](int res) {
                if (!safeThis) return;
                if (res >= 100 && res < 108) {
                    static const char* kHex[] = { "#4E827F", "#B57845", "#7666B5", "#898E4B", "#A85D52", "#4F6F94", "#9E844B", "#5A6270" };
                    if (safeThis->onRequestChangeColor) safeThis->onRequestChangeColor(trackIdCopy, kHex[res - 100]);
                    return;
                }
                switch (res) {
                    case 1: if (safeThis->onScaleAwarenessToggled) safeThis->onScaleAwarenessToggled(trackIdCopy, !curScaleAware); break;
                    case 2: if (safeThis->onRequestGroupSelected) safeThis->onRequestGroupSelected(trackIdCopy); break;
                    case 3: if (safeThis->onRequestUngroup) safeThis->onRequestUngroup(trackIdCopy); break;
                    case 4: if (safeThis->onRequestAddTrack) safeThis->onRequestAddTrack(TrackType::Audio); break;
                    case 5: if (safeThis->onRequestAddTrack) safeThis->onRequestAddTrack(TrackType::Midi); break;
                    case 6: if (safeThis->onRequestAddTrack) safeThis->onRequestAddTrack(TrackType::Return); break;
                    case 7: if (safeThis->onRequestDeleteTrack) safeThis->onRequestDeleteTrack(trackIdCopy); break;
                    case 10: safeThis->nameLabel_.showEditor(); break;
                    case 11: if (safeThis->onRequestDuplicateTrack) safeThis->onRequestDuplicateTrack(trackIdCopy); break;
                    case 12: if (safeThis->onRequestCopyFxChain) safeThis->onRequestCopyFxChain(trackIdCopy); break;
                    case 13: if (safeThis->onRequestPasteFxChain) safeThis->onRequestPasteFxChain(trackIdCopy); break;
                    case 14: if (safeThis->onRequestFreezeAndFlatten) safeThis->onRequestFreezeAndFlatten(trackIdCopy); break;
                    case 19: if (safeThis->onRequestBounceToNewTrack) safeThis->onRequestBounceToNewTrack(trackIdCopy); break;
                    case 15: if (safeThis->onTrackHeightChanged) safeThis->onTrackHeightChanged(trackIdCopy, 76, false, true); break;
                    case 16: if (safeThis->onRequestToggleDrumRack) safeThis->onRequestToggleDrumRack(trackIdCopy); break;
                    case 17: if (safeThis->onRequestAddDrumRackTrack) safeThis->onRequestAddDrumRackTrack(); break;
                    case 18: if (safeThis->onRequestCleanTrackAudio) safeThis->onRequestCleanTrackAudio(trackIdCopy); break;
                    default: break;
                }
            });
        return;
    }

    if (e.originalComponent != this) {
        return;
    }

    resizingHeight_ = false;
    draggingReorder_ = false;
    dragStartLocalPos_ = e.getPosition();
    if (e.y >= getHeight() - 5) {
        resizingHeight_ = true;
        resizeStartScreenY_ = e.getScreenY();
        resizeStartHeight_ = getHeight();
        return;
    }
}

void TrackHeaderComponent::mouseDrag(const juce::MouseEvent& e) {
    if (e.originalComponent != this || e.mods.isPopupMenu()) {
        return;
    }
    if (resizingHeight_ && onTrackHeightChanged) {
        const int newH = std::clamp(resizeStartHeight_ + (e.getScreenY() - resizeStartScreenY_), 36, 140);
        onTrackHeightChanged(track_.id, newH, e.mods.isAltDown(), false);
        return;
    }
    if (!draggingReorder_ && track_.type != TrackType::Return && track_.type != TrackType::Master
        && e.getDistanceFromDragStart() > 5) {
        if (auto* container = juce::DragAndDropContainer::findParentDragContainerFor(this)) {
            draggingReorder_ = true;
            container->startDragging("track:" + juce::String(track_.id), this);
        }
    }
}

void TrackHeaderComponent::mouseUp(const juce::MouseEvent& e) {
    if (e.originalComponent != this) {
        return;
    }
    if (resizingHeight_ && onTrackHeightChanged) {
        const int newH = std::clamp(resizeStartHeight_ + (e.getScreenY() - resizeStartScreenY_), 36, 140);
        onTrackHeightChanged(track_.id, newH, e.mods.isAltDown(), true);
    }
    resizingHeight_ = false;
    draggingReorder_ = false;
}

} // namespace angeldaw
