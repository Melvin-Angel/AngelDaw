#include "MixerPanel.h"

#include "../theme/AngelDawLookAndFeel.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

class MixerSendBar : public juce::Component,
                     public juce::SettableTooltipClient {
public:
    MixerSendBar(juce::String shortTag, juce::String returnName, float initialDb)
        : shortTag_(std::move(shortTag)),
          returnName_(std::move(returnName)),
          valueDb_(std::clamp(initialDb, -60.0f, 6.0f)) {
        setRepaintsOnMouseActivity(true);
        updateTooltipText();
    }

    float getValueDb() const noexcept { return valueDb_; }

    void setValueDb(float db, juce::NotificationType notif = juce::dontSendNotification) {
        const float clamped = std::clamp(db, -60.0f, 6.0f);
        if (std::abs(clamped - valueDb_) > 0.001f) {
            valueDb_ = clamped;
            updateTooltipText();
            repaint();
            if (notif != juce::dontSendNotification && onValueChanged) {
                onValueChanged(valueDb_);
            }
        }
    }

    std::function<void()> onDragStart;
    std::function<void()> onDragEnd;
    std::function<void(float)> onValueChanged;

    void paint(juce::Graphics& g) override {
        const auto bounds = getLocalBounds().toFloat();
        g.setColour(Palette::recessedBg);
        g.fillRoundedRectangle(bounds, 2.5f);

        const float norm = std::clamp((valueDb_ + 60.0f) / 66.0f, 0.0f, 1.0f);
        if (norm > 0.002f) {
            auto fillRect = bounds.reduced(1.0f);
            fillRect.setWidth(fillRect.getWidth() * norm);
            g.setColour(Palette::accentAmber.withAlpha(dragging_ ? 0.55f : 0.36f));
            g.fillRoundedRectangle(fillRect, 2.0f);

            const float indX = bounds.getX() + 1.0f + (bounds.getWidth() - 2.0f) * norm;
            g.setColour(Palette::accentAmber);
            g.fillRect(indX - 1.0f, bounds.getY() + 1.5f, 1.5f, bounds.getHeight() - 3.0f);
        }

        g.setColour((hovered_ || dragging_) ? Palette::accentAmber : Palette::border);
        g.drawRoundedRectangle(bounds.reduced(0.5f), 2.5f, 1.0f);

        g.setFont(juce::FontOptions(9.5f));
        g.setColour(Palette::textMuted);
        g.drawText(shortTag_, getLocalBounds().reduced(3, 0), juce::Justification::centredLeft, false);

        g.setColour(valueDb_ <= -59.95f ? Palette::textMuted : Palette::textPrimary);
        g.drawText(formatShortDb(valueDb_), getLocalBounds().reduced(3, 0), juce::Justification::centredRight, false);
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
        dragMoved_ = false;
        dragStartPos_ = e.getPosition();
        dragStartDb_ = valueDb_;
        setMouseCursor(juce::MouseCursor::LeftRightResizeCursor);
        repaint();
    }

    void mouseDrag(const juce::MouseEvent& e) override {
        if (!dragging_) return;
        const int dx = e.x - dragStartPos_.x;
        const int dy = dragStartPos_.y - e.y;
        const int deltaPx = (std::abs(dx) >= std::abs(dy)) ? dx : dy;
        if (std::abs(deltaPx) < 1 && !dragMoved_) return;

        if (!dragMoved_) {
            dragMoved_ = true;
            if (onDragStart) onDragStart();
        }
        const float sensitivity = e.mods.isShiftDown() ? 0.12f : 0.55f;
        const float newDb = std::clamp(dragStartDb_ + static_cast<float>(deltaPx) * sensitivity, -60.0f, 6.0f);
        setValueDb(newDb, juce::sendNotification);
    }

    void mouseUp(const juce::MouseEvent&) override {
        if (dragging_) {
            dragging_ = false;
            setMouseCursor(juce::MouseCursor::NormalCursor);
            if (dragMoved_ && onDragEnd) onDragEnd();
            dragMoved_ = false;
            repaint();
        }
    }

    void mouseDoubleClick(const juce::MouseEvent& e) override {
        if (e.mods.isPopupMenu()) return;
        if (onDragStart) onDragStart();
        setValueDb(-60.0f, juce::sendNotification);
        if (onDragEnd) onDragEnd();
    }

private:
    static juce::String formatShortDb(float db) {
        if (db <= -59.95f) return "-inf";
        return (db > 0.0f ? "+" : "") + juce::String(db, 1);
    }

    void updateTooltipText() {
        const float lin = (valueDb_ <= -60.0f) ? 0.0f : std::pow(10.0f, valueDb_ / 20.0f);
        const int pct = static_cast<int>(std::round(lin * 100.0f));
        const juce::String dbStr = (valueDb_ <= -59.95f) ? "-inf dB"
                                                         : ((valueDb_ > 0.0f ? "+" : "") + juce::String(valueDb_, 1) + " dB");
        setTooltip("Send " + shortTag_ + " (" + returnName_ + "): " + dbStr + " (" + juce::String(pct) + "%) — Shift-drag fine, double-click -inf");
    }

    juce::String shortTag_;
    juce::String returnName_;
    float valueDb_ = -60.0f;
    bool hovered_ = false;
    bool dragging_ = false;
    bool dragMoved_ = false;
    juce::Point<int> dragStartPos_;
    float dragStartDb_ = -60.0f;
};

ChannelStripComponent::ChannelStripComponent(const TrackModel& track,
                                             const std::vector<TrackModel>& returns,
                                             bool fullScreenMode,
                                             bool showSends,
                                             bool isSelected)
    : track_(track), fullScreenMode_(fullScreenMode), showSends_(showSends), isSelected_(isSelected) {
    nameLabel_.setText(track_.name, juce::dontSendNotification);
    nameLabel_.setFont(Typography::fontSmall(true));
    nameLabel_.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(nameLabel_);

    if (track_.type == TrackType::Group) {
        foldGroupBtn_.setButtonText(track_.folded ? juce::String::fromUTF8("\xe2\x96\xb8") : juce::String::fromUTF8("\xe2\x96\xbe"));
        foldGroupBtn_.setTooltip(track_.folded ? "Unfold Group Tracks" : "Fold Group Tracks");
        foldGroupBtn_.onClick = [this]() {
            if (onToggleGroupFold) onToggleGroupFold(track_.id);
        };
        addAndMakeVisible(foldGroupBtn_);
    }

    trimSlider_.setSliderStyle(juce::Slider::RotaryVerticalDrag);
    trimSlider_.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    trimSlider_.setRange(-24.0, 24.0, 0.1);
    trimSlider_.setDoubleClickReturnValue(true, 0.0);
    trimSlider_.setValue(track_.inputGainDb, juce::dontSendNotification);
    trimSlider_.setTooltip("Pre-FX Input Gain Trim (-24..+24 dB, double-click reset)");
    trimSlider_.onDragStart = [this]() { if (onBeforeEdit) onBeforeEdit("Mixer Input Trim"); };
    trimSlider_.onDragEnd = [this]() { if (onAfterEdit) onAfterEdit("Mixer Input Trim"); };
    trimSlider_.onValueChange = [this]() {
        if (onInputGainChanged) onInputGainChanged(track_.id, static_cast<float>(trimSlider_.getValue()));
    };
    addAndMakeVisible(trimSlider_);

    panSlider_.setSliderStyle(juce::Slider::RotaryVerticalDrag);
    panSlider_.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    panSlider_.setRange(-1.0, 1.0, 0.01);
    panSlider_.setDoubleClickReturnValue(true, 0.0);
    panSlider_.setValue(track_.pan, juce::dontSendNotification);
    panSlider_.setTooltip("Pan (double-click reset)");
    panSlider_.onDragStart = [this]() { if (onBeforeEdit) onBeforeEdit("Mixer Pan"); };
    panSlider_.onDragEnd = [this]() { if (onAfterEdit) onAfterEdit("Mixer Pan"); };
    panSlider_.onValueChange = [this]() {
        if (onPanChanged) onPanChanged(track_.id, static_cast<float>(panSlider_.getValue()));
    };
    addAndMakeVisible(panSlider_);

    fader_.setSliderStyle(juce::Slider::LinearVertical);
    fader_.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 54, 16);
    fader_.setRange(-60.0, 6.0, 0.1);
    fader_.setDoubleClickReturnValue(true, 0.0);
    fader_.textFromValueFunction = [](double v) -> juce::String {
        if (v <= -59.95) return "-inf";
        return (v > 0.0 ? "+" : "") + juce::String(v, 1) + " dB";
    };
    fader_.valueFromTextFunction = [](const juce::String& t) -> double {
        if (t.trim().equalsIgnoreCase("-inf") || t.trim().equalsIgnoreCase("inf")) return -60.0;
        return t.trim().upToFirstOccurrenceOf(" ", false, false).getDoubleValue();
    };
    fader_.setValue(track_.volumeDb, juce::dontSendNotification);
    fader_.onDragStart = [this]() { if (onBeforeEdit) onBeforeEdit("Mixer Volume"); };
    fader_.onDragEnd = [this]() { if (onAfterEdit) onAfterEdit("Mixer Volume"); };
    fader_.onValueChange = [this]() {
        if (onVolumeChanged) onVolumeChanged(track_.id, static_cast<float>(fader_.getValue()));
    };
    addAndMakeVisible(fader_);

    if (track_.type != TrackType::Master) {
        muteBtn_.setClickingTogglesState(true);
        muteBtn_.setToggleState(track_.mute, juce::dontSendNotification);
        muteBtn_.setColour(juce::TextButton::buttonOnColourId, Palette::accentAmber);
        muteBtn_.setTooltip("Mute Track");
        muteBtn_.onClick = [this]() {
            if (onMuteChanged) onMuteChanged(track_.id, muteBtn_.getToggleState());
        };
        addAndMakeVisible(muteBtn_);

        soloBtn_.setClickingTogglesState(true);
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
        armBtn_.setToggleState(track_.recordArm, juce::dontSendNotification);
        armBtn_.setColour(juce::TextButton::buttonOnColourId, Palette::accentRed);
        armBtn_.setTooltip("Record Arm");
        armBtn_.onClick = [this]() {
            if (onArmChanged) onArmChanged(track_.id, armBtn_.getToggleState());
        };
        addAndMakeVisible(armBtn_);
    }

    if (track_.type != TrackType::Return && track_.type != TrackType::Master) {
        for (size_t ri = 0; ri < returns.size(); ++ri) {
            const auto& ret = returns[ri];
            float initDb = -60.0f;
            for (const auto& s : track_.sends) {
                if (s.returnTrackId == ret.id) {
                    initDb = s.levelDb;
                    break;
                }
            }
            const auto tag = juce::String::charToString(static_cast<juce::juce_wchar>('A' + static_cast<int>(ri)));
            auto bar = std::make_unique<MixerSendBar>(tag, juce::String(ret.name), initDb);
            const std::string retId = ret.id;
            bar->onDragStart = [this]() { if (onBeforeEdit) onBeforeEdit("Mixer Send"); };
            bar->onDragEnd = [this]() { if (onAfterEdit) onAfterEdit("Mixer Send"); };
            bar->onValueChanged = [this, retId](float db) {
                if (onSendChanged) onSendChanged(track_.id, retId, db);
            };
            addAndMakeVisible(*bar);
            sendBars_.push_back(std::move(bar));
        }
    }
    addMouseListener(this, true);
}

ChannelStripComponent::~ChannelStripComponent() {
    removeMouseListener(this);
}

void ChannelStripComponent::setSelected(bool selected) {
    if (isSelected_ != selected) {
        isSelected_ = selected;
        repaint();
    }
}

void ChannelStripComponent::setShowSends(bool show) {
    if (showSends_ != show) {
        showSends_ = show;
        resized();
        repaint();
    }
}

void ChannelStripComponent::setPeakLevels(float postL, float postR, float preL, float preR) {
    peakL_ = postL;
    peakR_ = postR;
    peakHoldL_ = (postL >= peakHoldL_) ? postL : std::max(0.0f, peakHoldL_ * 0.96f);
    peakHoldR_ = (postR >= peakHoldR_) ? postR : std::max(0.0f, peakHoldR_ * 0.96f);
    prePeakL_ = preL;
    prePeakR_ = preR;
    if (postL >= 0.999f || postR >= 0.999f || preL >= 0.999f || preR >= 0.999f) {
        clipped_ = true;
    }
    repaint();
}

void ChannelStripComponent::setMeterReading(const TrackMeterReading& reading) {
    if (reading.clippedL || reading.clippedR) {
        clipped_ = true;
    }
    setPeakLevels(reading.peakL, reading.peakR, reading.prePeakL, reading.prePeakR);
}

void ChannelStripComponent::paint(juce::Graphics& g) {
    auto accent = juce::Colour::fromString("ff" + juce::String(track_.colorHex).trimCharactersAtStart("#"));
    if (accent.isTransparent()) accent = Palette::accentTeal;
    const auto baseBg = Palette::cardBg.interpolatedWith(accent, isSelected_ ? 0.42f : 0.28f);
    g.fillAll(baseBg);
    if (dragHover_) {
        g.setColour(Palette::accentTeal.withAlpha(0.22f));
        g.fillAll();
    }
    g.setColour(dragHover_ || isSelected_ ? Palette::textPrimary.withAlpha(0.75f) : Palette::border);
    g.drawRect(getLocalBounds(), (dragHover_ || isSelected_) ? 2 : 1);

    g.setColour(accent);
    g.fillRect(0, 0, getWidth(), 3);

    // Trim / Pan micro labels
    const int knobLabelY = 22;
    g.setColour(Palette::textMuted.withAlpha(0.85f));
    g.setFont(Typography::fontMicro());
    g.drawText("TRIM", 4, knobLabelY, (getWidth() - 8) / 2, 10, juce::Justification::centred, false);
    g.drawText("PAN", 4 + (getWidth() - 8) / 2, knobLabelY, (getWidth() - 8) / 2, 10, juce::Justification::centred, false);

    // Pre-fader + Post-fader peak meters & Clip/Headroom LED beside fader
    const int meterX = getWidth() - 18;
    const int meterTop = meterTopY_;
    const int meterH = std::max(20, meterHeightPx_);

    // Clip / headroom LED at top of meter
    const float maxPeak = std::max({ peakL_, peakR_, prePeakL_, prePeakR_ });
    const juce::Colour ledCol = clipped_ ? Palette::accentRed
                              : (maxPeak > 0.707f ? Palette::accentAmber : Palette::recessedBg);
    g.setColour(ledCol);
    g.fillRect(meterX, meterTop - 5, 13, 3);

    // Pre-fader peak (thin cyan bar on left)
    g.setColour(Palette::recessedBg);
    g.fillRect(meterX, meterTop, 3, meterH);
    const float preMax = juce::jlimit(0.0f, 1.0f, std::max(prePeakL_, prePeakR_));
    const int preH = static_cast<int>(preMax * static_cast<float>(meterH));
    g.setColour(preMax > 0.95f ? Palette::accentRed : Palette::accentTeal.withAlpha(0.85f));
    g.fillRect(meterX, meterTop + meterH - preH, 3, preH);

    // Post-fader L/R peak bars (recessed housing + dB scale ticks + peak-hold)
    g.setColour(Palette::recessedBg);
    g.fillRect(meterX + 4, meterTop, 4, meterH);
    g.fillRect(meterX + 9, meterTop, 4, meterH);
    g.setColour(Palette::border.withAlpha(0.55f));
    g.drawRect(meterX + 4, meterTop, 9, meterH, 1);

    // dB scale ticks (0, -6, -12, -24, -48 dB mapped linearly in normalized amplitude)
    static constexpr float kTickFracs[] = { 1.0f, 0.501f, 0.251f, 0.063f };
    g.setColour(Palette::textMuted.withAlpha(0.45f));
    for (float tf : kTickFracs) {
        const int ty = meterTop + meterH - static_cast<int>(tf * static_cast<float>(meterH));
        g.drawHorizontalLine(ty, static_cast<float>(meterX + 4), static_cast<float>(meterX + 13));
    }

    const float hL = juce::jlimit(0.0f, 1.0f, peakL_) * static_cast<float>(meterH);
    const float hR = juce::jlimit(0.0f, 1.0f, peakR_) * static_cast<float>(meterH);
    auto barCol = [](float p) {
        if (p >= 0.98f) return Palette::accentRed;
        if (p >= 0.707f) return Palette::accentAmber;
        return Palette::accentGreen;
    };
    g.setColour(barCol(peakL_));
    g.fillRect(meterX + 4, meterTop + meterH - static_cast<int>(hL), 4, static_cast<int>(hL));
    g.setColour(barCol(peakR_));
    g.fillRect(meterX + 9, meterTop + meterH - static_cast<int>(hR), 4, static_cast<int>(hR));

    // Peak-hold bars (legible at idle as baseline indicator)
    const float holdL = juce::jlimit(0.0f, 1.0f, peakHoldL_);
    const float holdR = juce::jlimit(0.0f, 1.0f, peakHoldR_);
    const int holdYL = meterTop + meterH - std::max(2, static_cast<int>(holdL * static_cast<float>(meterH)));
    const int holdYR = meterTop + meterH - std::max(2, static_cast<int>(holdR * static_cast<float>(meterH)));
    g.setColour(holdL > 0.01f ? barCol(holdL).brighter(0.25f) : Palette::textMuted.withAlpha(0.45f));
    g.fillRect(meterX + 4, holdYL, 4, 2);
    g.setColour(holdR > 0.01f ? barCol(holdR).brighter(0.25f) : Palette::textMuted.withAlpha(0.45f));
    g.fillRect(meterX + 9, holdYR, 4, 2);
}

void ChannelStripComponent::resized() {
    auto area = getLocalBounds().reduced(4);
    area.removeFromTop(2);
    auto hdrRow = area.removeFromTop(16);
    if (track_.type == TrackType::Group) {
        foldGroupBtn_.setBounds(hdrRow.removeFromLeft(16));
    }
    nameLabel_.setBounds(hdrRow);

    auto knobRow = area.removeFromTop(32);
    knobRow.removeFromTop(9); // space for TRIM / PAN micro-labels
    trimSlider_.setBounds(knobRow.removeFromLeft(knobRow.getWidth() / 2));
    panSlider_.setBounds(knobRow);

    if (showSends_ && !sendBars_.empty()) {
        area.removeFromTop(2);
        const bool twoCols = (sendBars_.size() > 2 && !fullScreenMode_);
        const int barH = fullScreenMode_ ? 16 : 14;
        if (twoCols) {
            const int numRows = static_cast<int>((sendBars_.size() + 1) / 2);
            auto sendBlock = area.removeFromTop(numRows * (barH + 2));
            for (size_t i = 0; i < sendBars_.size(); i += 2) {
                auto row = sendBlock.removeFromTop(barH);
                const int halfW = (row.getWidth() - 2) / 2;
                sendBars_[i]->setVisible(true);
                sendBars_[i]->setBounds(row.removeFromLeft(halfW));
                if (i + 1 < sendBars_.size()) {
                    row.removeFromLeft(2);
                    sendBars_[i + 1]->setVisible(true);
                    sendBars_[i + 1]->setBounds(row);
                }
                sendBlock.removeFromTop(2);
            }
        } else {
            for (auto& bar : sendBars_) {
                bar->setVisible(true);
                bar->setBounds(area.removeFromTop(barH));
                area.removeFromTop(2);
            }
        }
    } else {
        for (auto& bar : sendBars_) bar->setVisible(false);
    }

    auto msRow = area.removeFromBottom(18);
    if (track_.type != TrackType::Master) {
        const bool hasArm = (track_.type == TrackType::Audio || track_.type == TrackType::Midi);
        const int numBtns = hasArm ? 3 : 2;
        const int bw = msRow.getWidth() / numBtns;
        muteBtn_.setBounds(msRow.removeFromLeft(bw).reduced(1, 0));
        if (hasArm) {
            soloBtn_.setBounds(msRow.removeFromLeft(bw).reduced(1, 0));
            armBtn_.setBounds(msRow.reduced(1, 0));
        } else {
            soloBtn_.setBounds(msRow.reduced(1, 0));
        }
    }

    area.removeFromTop(6); // space for clip LED above meter
    meterTopY_ = area.getY();
    meterHeightPx_ = std::max(20, area.getHeight() - 18);
    area.removeFromRight(18);
    fader_.setBounds(area);
}

void ChannelStripComponent::mouseDown(const juce::MouseEvent& e) {
    if (onSelectTrack) onSelectTrack(track_.id);
    if (e.x >= getWidth() - 20 && e.y >= meterTopY_ - 10 && e.y <= meterTopY_ + 8 && clipped_) {
        clipped_ = false;
        if (onResetClipLatch) onResetClipLatch(track_.id);
        repaint();
    }
    if (e.mods.isPopupMenu()) {
        juce::PopupMenu menu;
        menu.addItem(1, "Reset Volume & Pan");
        menu.addItem(4, "Reset Input Trim (0.0 dB)");
        menu.addItem(5, "Clear Clip Indicator");
        menu.addSeparator();
        menu.addItem(2, "Copy FX Chain");
        menu.addItem(3, "Paste FX Chain");

        juce::Component::SafePointer<ChannelStripComponent> safeThis(this);
        const std::string tid = track_.id;
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea({ e.getScreenX(), e.getScreenY(), 1, 1 }),
            [safeThis, tid](int res) {
                if (!safeThis) return;
                switch (res) {
                    case 1:
                        if (safeThis->onBeforeEdit) safeThis->onBeforeEdit("Reset Volume & Pan");
                        safeThis->fader_.setValue(0.0, juce::sendNotification);
                        safeThis->panSlider_.setValue(0.0, juce::sendNotification);
                        if (safeThis->onAfterEdit) safeThis->onAfterEdit("Reset Volume & Pan");
                        break;
                    case 4:
                        if (safeThis->onBeforeEdit) safeThis->onBeforeEdit("Reset Input Trim");
                        safeThis->trimSlider_.setValue(0.0, juce::sendNotification);
                        if (safeThis->onAfterEdit) safeThis->onAfterEdit("Reset Input Trim");
                        break;
                    case 5:
                        safeThis->clipped_ = false;
                        if (safeThis->onResetClipLatch) safeThis->onResetClipLatch(tid);
                        safeThis->repaint();
                        break;
                    case 2:
                        if (safeThis->onCopyFxChain) safeThis->onCopyFxChain(tid);
                        break;
                    case 3:
                        if (safeThis->onPasteFxChain) safeThis->onPasteFxChain(tid);
                        break;
                    default: break;
                }
            });
    }
}

bool ChannelStripComponent::isInterestedInDragSource(const SourceDetails& dragSourceDetails) {
    const auto desc = dragSourceDetails.description.toString();
    return desc.startsWith("fxslot:") || desc.startsWith("rack:") || desc.startsWith("plugin:");
}

void ChannelStripComponent::itemDropped(const SourceDetails& dragSourceDetails) {
    dragHover_ = false;
    repaint();
    const auto desc = dragSourceDetails.description.toString();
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

MasteringAnalyzerComponent::MasteringAnalyzerComponent(AudioEngine& audioEngine)
    : audioEngine_(audioEngine) {
    sourceBtn_.setTooltip("Toggle analyzer source between Master and Selected Track");
    sourceBtn_.onClick = [this]() {
        followSelectedTrack_ = !followSelectedTrack_;
        if (followSelectedTrack_ && !selectedTrackId_.empty()) {
            audioEngine_.setAnalyzerSourceTrackId(selectedTrackId_);
            sourceBtn_.setButtonText("Src: " + juce::String(selectedTrackName_).substring(0, 8));
        } else {
            followSelectedTrack_ = false;
            audioEngine_.setAnalyzerSourceTrackId("");
            sourceBtn_.setButtonText("Src: Master");
        }
        audioEngine_.getMasteringMeter().resetIntegrated();
        repaint();
    };
    addAndMakeVisible(sourceBtn_);

    slopeBtn_.setTooltip("Cycle FFT spectral tilt (Flat, +3 dB/oct, +4.5 dB/oct)");
    slopeBtn_.onClick = [this]() {
        auto& meter = audioEngine_.getMasteringMeter();
        using SM = MasteringMeter::SlopeMode;
        const auto cur = meter.getSlopeMode();
        if (cur == SM::Flat) {
            meter.setSlopeMode(SM::Tilt3dB);
            slopeBtn_.setButtonText("+3 dB/oct");
        } else if (cur == SM::Tilt3dB) {
            meter.setSlopeMode(SM::Tilt45dB);
            slopeBtn_.setButtonText("+4.5 dB/oct");
        } else {
            meter.setSlopeMode(SM::Flat);
            slopeBtn_.setButtonText("Flat");
        }
        repaint();
    };
    addAndMakeVisible(slopeBtn_);

    resetBtn_.setTooltip("Reset Integrated LUFS and True-Peak Hold");
    resetBtn_.onClick = [this]() {
        audioEngine_.getMasteringMeter().resetIntegrated();
        repaint();
    };
    addAndMakeVisible(resetBtn_);
}

void MasteringAnalyzerComponent::setSelectedTrackInfo(const std::string& trackId, const std::string& trackName) {
    selectedTrackId_ = trackId;
    selectedTrackName_ = trackName.empty() ? "Track" : trackName;
    if (followSelectedTrack_) {
        audioEngine_.setAnalyzerSourceTrackId(selectedTrackId_);
        sourceBtn_.setButtonText("Src: " + juce::String(selectedTrackName_).substring(0, 8));
    }
}

void MasteringAnalyzerComponent::refreshFromMeter() {
    audioEngine_.getMasteringMeter().processAvailableSamples();
    repaint();
}

void MasteringAnalyzerComponent::paint(juce::Graphics& g) {
    auto bounds = getLocalBounds().toFloat();
    g.setColour(Palette::cardBg);
    g.fillRoundedRectangle(bounds, 4.0f);
    g.setColour(Palette::border);
    g.drawRoundedRectangle(bounds.reduced(0.5f), 4.0f, 1.0f);

    const auto& meter = audioEngine_.getMasteringMeter();
    const auto loud = meter.getLoudness();

    // Loudness readout row below top toolbar
    auto content = getLocalBounds().reduced(6);
    content.removeFromTop(22); // toolbar
    auto lufsRow = content.removeFromTop(30);
    const int colW = lufsRow.getWidth() / 4;

    auto drawMetric = [&](juce::Rectangle<int> r, const char* label, float val, const char* unit, juce::Colour valCol) {
        g.setColour(Palette::textMuted);
        g.setFont(juce::FontOptions(9.0f));
        g.drawText(label, r.removeFromTop(11), juce::Justification::centred, false);
        g.setColour(valCol);
        g.setFont(juce::FontOptions(11.5f, juce::Font::bold));
        const juce::String txt = (val <= -69.5f) ? "--" : (juce::String(val, 1) + unit);
        g.drawText(txt, r, juce::Justification::centred, false);
    };

    const juce::Colour tpCol = loud.clipped ? Palette::accentRed
                             : (loud.truePeakHoldDb > -1.0f ? Palette::accentAmber : Palette::accentGreen);
    drawMetric(lufsRow.removeFromLeft(colW), "MOMENTARY", loud.momentaryLufs, "", Palette::textPrimary);
    drawMetric(lufsRow.removeFromLeft(colW), "SHORT-TERM", loud.shortTermLufs, "", Palette::textPrimary);
    drawMetric(lufsRow.removeFromLeft(colW), "INTEGRATED", loud.integratedLufs, "", Palette::accentTeal);
    drawMetric(lufsRow, loud.clipped ? "TP CLIP!" : "TRUE PEAK", loud.truePeakHoldDb, " dB", tpCol);

    // FFT Spectrum plot (20 Hz - 20 kHz log axis, -70..0 dB)
    auto plot = content.reduced(0, 2);
    if (plot.getWidth() < 40 || plot.getHeight() < 36) return;

    g.setColour(Palette::recessedBg);
    g.fillRoundedRectangle(plot.toFloat(), 3.0f);

    const float px = static_cast<float>(plot.getX());
    const float py = static_cast<float>(plot.getY());
    const float pw = static_cast<float>(plot.getWidth());
    const float ph = static_cast<float>(plot.getHeight());

    auto dbToY = [&](float db) {
        const float norm = juce::jlimit(0.0f, 1.0f, (db - (-66.0f)) / 66.0f);
        return py + ph * (1.0f - norm);
    };

    // dB gridlines
    g.setFont(juce::FontOptions(8.0f));
    for (int db : { 0, -12, -24, -36, -48 }) {
        const float y = dbToY(static_cast<float>(db));
        g.setColour(Palette::border.withAlpha(db == 0 ? 0.65f : 0.35f));
        g.drawHorizontalLine(static_cast<int>(y), px, px + pw);
    }

    // Frequency gridlines (log 20..20k)
    const float logMin = std::log10(20.0f);
    const float logSpan = std::log10(20000.0f) - logMin;
    for (float hz : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f }) {
        const float t = (std::log10(hz) - logMin) / logSpan;
        const float x = px + t * pw;
        g.setColour(Palette::border.withAlpha(0.32f));
        g.drawVerticalLine(static_cast<int>(x), py, py + ph);
    }

    const auto& spec = meter.getSpectrumDb();
    const auto& peakHold = meter.getSpectrumPeakHoldDb();

    juce::Path fillPath;
    juce::Path linePath;
    juce::Path peakPath;
    for (int i = 0; i < MasteringMeter::kNumSpectrumBands; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(MasteringMeter::kNumSpectrumBands - 1);
        const float x = px + t * pw;
        const float y = dbToY(spec[static_cast<size_t>(i)]);
        const float yp = dbToY(peakHold[static_cast<size_t>(i)]);
        if (i == 0) {
            fillPath.startNewSubPath(x, py + ph);
            fillPath.lineTo(x, y);
            linePath.startNewSubPath(x, y);
            peakPath.startNewSubPath(x, yp);
        } else {
            fillPath.lineTo(x, y);
            linePath.lineTo(x, y);
            peakPath.lineTo(x, yp);
        }
    }
    fillPath.lineTo(px + pw, py + ph);
    fillPath.closeSubPath();

    g.setColour(Palette::accentTeal.withAlpha(0.22f));
    g.fillPath(fillPath);
    g.setColour(Palette::accentAmber.withAlpha(0.45f));
    g.strokePath(peakPath, juce::PathStrokeType(1.0f));
    g.setColour(Palette::accentTeal);
    g.strokePath(linePath, juce::PathStrokeType(1.4f));

    g.setColour(Palette::textMuted.withAlpha(0.75f));
    g.drawText("20Hz", static_cast<int>(px + 2), static_cast<int>(py + ph - 11), 30, 10, juce::Justification::left, false);
    g.drawText("1k", static_cast<int>(px + pw * 0.56f - 10), static_cast<int>(py + ph - 11), 22, 10, juce::Justification::centred, false);
    g.drawText("20kHz", static_cast<int>(px + pw - 34), static_cast<int>(py + ph - 11), 32, 10, juce::Justification::right, false);
}

void MasteringAnalyzerComponent::resized() {
    auto top = getLocalBounds().reduced(6).removeFromTop(20);
    const int btnW = (top.getWidth() - 8) / 3;
    sourceBtn_.setBounds(top.removeFromLeft(btnW));
    top.removeFromLeft(4);
    slopeBtn_.setBounds(top.removeFromLeft(btnW));
    top.removeFromLeft(4);
    resetBtn_.setBounds(top);
}

void MixerPanel::StripsContainer::paint(juce::Graphics& g) {
    for (const auto& gb : groupBrackets) {
        const int w = std::max(4, gb.xEnd - gb.xStart);
        g.setColour(gb.colour.withAlpha(0.65f));
        g.fillRect(gb.xStart, 0, w, 2);
        g.fillRect(gb.xStart, getHeight() - 2, w, 2);
        g.setColour(gb.colour.withAlpha(0.18f));
        g.drawRect(gb.xStart, 0, w, getHeight(), 1);
    }
    g.setColour(Palette::border.brighter(0.25f));
    for (int x : dividerXs) {
        g.fillRect(x, 6, 1, std::max(1, getHeight() - 12));
    }
}

MixerPanel::MixerPanel(ProjectModel& project, AudioEngine& audioEngine)
    : project_(project), audioEngine_(audioEngine), analyzer_(audioEngine) {
    viewport_.setViewedComponent(&stripsContainer_, false);
    viewport_.setScrollBarsShown(false, true);
    addAndMakeVisible(viewport_);
    addAndMakeVisible(analyzer_);

    sendsToggleBtn_.setClickingTogglesState(true);
    sendsToggleBtn_.setToggleState(sendsVisible_, juce::dontSendNotification);
    sendsToggleBtn_.setColour(juce::TextButton::buttonOnColourId, Palette::accentTeal);
    sendsToggleBtn_.setTooltip("Show/Hide Send Controls");
    sendsToggleBtn_.onClick = [this]() {
        sendsVisible_ = sendsToggleBtn_.getToggleState();
        for (auto& s : strips_) {
            if (s) s->setShowSends(sendsVisible_);
        }
    };
    addAndMakeVisible(sendsToggleBtn_);

    addReturnBtn_.setTooltip("Add Return Track");
    addReturnBtn_.onClick = [this]() {
        if (onAddReturnTrackRequested) onAddReturnTrackRequested();
    };
    addAndMakeVisible(addReturnBtn_);

    popOutBtn_.setTooltip("Toggle Full-Screen Mixer (F3)");
    popOutBtn_.onClick = [this]() {
        if (onPopOutRequested) onPopOutRequested();
    };
    addAndMakeVisible(popOutBtn_);

    rebuildStrips();
    startTimerHz(25);
}

MixerPanel::~MixerPanel() {
    stopTimer();
}

void MixerPanel::setFullScreenMode(bool fullScreen) {
    if (fullScreenMode_ != fullScreen) {
        fullScreenMode_ = fullScreen;
        rebuildStrips();
    }
}

void MixerPanel::setSelectedTrack(const std::string& trackId) {
    selectedTrackId_ = trackId;
    for (size_t i = 0; i < strips_.size() && i < stripTrackIds_.size(); ++i) {
        strips_[i]->setSelected(stripTrackIds_[i] == trackId);
    }
    if (const auto* trk = project_.findTrackById(trackId)) {
        analyzer_.setSelectedTrackInfo(trk->id, trk->name);
    }
}

void MixerPanel::rebuildStrips() {
    strips_.clear();
    stripTrackIds_.clear();

    auto addStrip = [&](const TrackModel& t) {
        auto strip = std::make_unique<ChannelStripComponent>(t, project_.returns, fullScreenMode_, sendsVisible_, t.id == selectedTrackId_);
        strip->onBeforeEdit = [this](const std::string& action) {
            if (onBeforeEdit) onBeforeEdit(action);
        };
        strip->onAfterEdit = [this](const std::string& action) {
            if (onAfterEdit) onAfterEdit(action);
        };
        strip->onInputGainChanged = [this](const std::string& tid, float db) {
            if (auto* trk = project_.findTrackById(tid)) {
                trk->inputGainDb = std::clamp(db, -24.0f, 24.0f);
                if (onMixerMutated) onMixerMutated();
            }
        };
        strip->onVolumeChanged = [this](const std::string& tid, float db) {
            if (auto* trk = project_.findTrackById(tid)) {
                trk->volumeDb = db;
                if (onMixerMutated) onMixerMutated();
            }
        };
        strip->onPanChanged = [this](const std::string& tid, float p) {
            if (auto* trk = project_.findTrackById(tid)) {
                trk->pan = p;
                if (onMixerMutated) onMixerMutated();
            }
        };
        strip->onMuteChanged = [this](const std::string& tid, bool m) {
            if (auto* trk = project_.findTrackById(tid)) {
                if (onBeforeEdit) onBeforeEdit("Toggle Mute");
                trk->mute = m;
                if (onAfterEdit) onAfterEdit("Toggle Mute");
                if (onMixerMutated) onMixerMutated();
            }
        };
        strip->onSoloChanged = [this](const std::string& tid, bool s) {
            if (auto* trk = project_.findTrackById(tid)) {
                if (onBeforeEdit) onBeforeEdit("Toggle Solo");
                trk->solo = s;
                if (onAfterEdit) onAfterEdit("Toggle Solo");
                if (onMixerMutated) onMixerMutated();
            }
        };
        strip->onArmChanged = [this](const std::string& tid, bool armed) {
            if (auto* trk = project_.findTrackById(tid)) {
                if (onBeforeEdit) onBeforeEdit("Toggle Record Arm");
                trk->recordArm = armed;
                if (onAfterEdit) onAfterEdit("Toggle Record Arm");
                if (onMixerMutated) onMixerMutated();
                if (onArmChanged) onArmChanged(tid, armed);
            }
        };
        strip->onResetClipLatch = [this](const std::string& tid) {
            if (const auto* trk = project_.findTrackById(tid)) {
                if (trk->type == TrackType::Master) {
                    audioEngine_.resetAllClipLatches();
                    return;
                }
            }
            audioEngine_.resetTrackClipLatch(tid);
        };
        strip->onSendChanged = [this](const std::string& tid, const std::string& rid, float db) {
            if (auto* trk = project_.findTrackById(tid)) {
                bool found = false;
                for (auto& s : trk->sends) {
                    if (s.returnTrackId == rid) {
                        s.levelDb = db;
                        found = true;
                        break;
                    }
                }
                if (!found) {
                    trk->sends.push_back({ rid, db, false });
                }
                if (onMixerMutated) onMixerMutated();
            }
        };
        strip->onSelectTrack = [this](const std::string& tid) {
            setSelectedTrack(tid);
            if (onTrackSelected) onTrackSelected(tid);
        };
        strip->onCopyFxChain = [this](const std::string& tid) {
            if (onCopyTrackFxChain) onCopyTrackFxChain(tid);
        };
        strip->onPasteFxChain = [this](const std::string& tid) {
            if (onPasteTrackFxChain) onPasteTrackFxChain(tid);
        };
        strip->onPluginSlotDropped = [this](const std::string& slotId, const std::string& targetTid, bool copy) {
            if (onPluginDroppedOnTrack) onPluginDroppedOnTrack(slotId, targetTid, copy);
        };
        strip->onFxRackDropped = [this](const std::string& rackName, const std::string& targetTid) {
            if (onFxRackDroppedOnTrack) onFxRackDroppedOnTrack(rackName, targetTid);
        };
        strip->onBrowserPluginDropped = [this](const std::string& pluginId, const std::string& targetTid) {
            if (onBrowserPluginDroppedOnTrack) onBrowserPluginDroppedOnTrack(pluginId, targetTid);
        };
        strip->onToggleGroupFold = [this](const std::string& groupTid) {
            if (auto* trk = project_.findTrackById(groupTid)) {
                trk->folded = !trk->folded;
                rebuildStrips();
                if (onMixerMutated) onMixerMutated();
            }
        };
        stripsContainer_.addAndMakeVisible(*strip);
        strips_.push_back(std::move(strip));
        stripTrackIds_.push_back(t.id);
    };

    for (const auto& t : project_.tracks) {
        if (project_.isTrackOrAncestorFolded(t.id)) continue;
        addStrip(t);
    }
    for (const auto& r : project_.returns) addStrip(r);
    addStrip(project_.master);

    resized();
}

void MixerPanel::timerCallback() {
    analyzer_.refreshFromMeter();
    for (size_t i = 0; i < strips_.size() && i < stripTrackIds_.size(); ++i) {
        strips_[i]->setMeterReading(audioEngine_.getTrackMeterReading(stripTrackIds_[i]));
    }
}

void MixerPanel::paint(juce::Graphics& g) {
    g.fillAll(Palette::panelBg);
    g.setColour(Palette::border);
    g.drawLine(0.0f, 0.0f, static_cast<float>(getWidth()), 0.0f);
    g.drawLine(0.0f, 24.0f, static_cast<float>(getWidth()), 24.0f);

    g.setColour(Palette::textMuted);
    g.setFont(Typography::fontSmall(true));
    g.drawText("MIXER", 8, 2, 54, 20, juce::Justification::centredLeft, false);
}

void MixerPanel::resized() {
    auto full = getLocalBounds();
    auto header = full.removeFromTop(24).reduced(4, 2);
    header.removeFromLeft(54); // "MIXER" label
    sendsToggleBtn_.setBounds(header.removeFromLeft(50));
    header.removeFromLeft(4);
    addReturnBtn_.setBounds(header.removeFromLeft(22));
    popOutBtn_.setBounds(header.removeFromRight(22));

    auto area = full.reduced(4);
    if (area.getWidth() >= 540) {
        const int analyzerW = fullScreenMode_ ? 320 : 270;
        analyzer_.setVisible(true);
        analyzer_.setBounds(area.removeFromRight(analyzerW).reduced(4, 0));
    } else {
        analyzer_.setVisible(false);
    }
    viewport_.setBounds(area);

    const int stripW = fullScreenMode_ ? 92 : 88;
    const int gap = 4;
    const int divGap = 10;
    const int h = std::max(120, area.getHeight() - 4);
    size_t numVisibleTracks = 0;
    for (const auto& t : project_.tracks) {
        if (!project_.isTrackOrAncestorFolded(t.id)) ++numVisibleTracks;
    }
    const size_t numReturns = project_.returns.size();

    stripsContainer_.dividerXs.clear();
    stripsContainer_.groupBrackets.clear();
    int x = 0;
    for (size_t i = 0; i < strips_.size(); ++i) {
        const bool beforeReturns = (numVisibleTracks > 0 && numReturns > 0 && i == numVisibleTracks);
        const bool beforeMaster = (i == numVisibleTracks + numReturns && i > 0);
        if (beforeReturns || beforeMaster) {
            stripsContainer_.dividerXs.push_back(x + divGap / 2 - 2);
            x += divGap;
        }
        strips_[i]->setBounds(x, 0, stripW, h);
        x += stripW + gap;
    }

    // Build visual group brackets linking each Group strip to its visible child strips
    for (size_t gi = 0; gi < numVisibleTracks && gi < stripTrackIds_.size(); ++gi) {
        const auto* gTrack = project_.findTrackById(stripTrackIds_[gi]);
        if (!gTrack || gTrack->type != TrackType::Group) continue;
        int xStart = strips_[gi]->getX();
        int xEnd = strips_[gi]->getRight();
        for (size_t ci = 0; ci < numVisibleTracks && ci < stripTrackIds_.size(); ++ci) {
            const auto* cTrack = project_.findTrackById(stripTrackIds_[ci]);
            if (cTrack && cTrack->parentGroupId == gTrack->id) {
                xStart = std::min(xStart, strips_[ci]->getX());
                xEnd = std::max(xEnd, strips_[ci]->getRight());
            }
        }
        if (xEnd > xStart) {
            auto col = juce::Colour::fromString("ff" + juce::String(gTrack->colorHex).trimCharactersAtStart("#"));
            if (col.isTransparent()) col = Palette::accentTeal;
            stripsContainer_.groupBrackets.push_back({ xStart, xEnd, col });
        }
    }
    stripsContainer_.setSize(std::max(area.getWidth(), x), h);
    stripsContainer_.repaint();
}

} // namespace angeldaw
