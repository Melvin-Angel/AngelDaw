#include "UtilityDeviceView.h"

#include "../theme/AngelDawLookAndFeel.h"

namespace angeldaw {

UtilityDeviceView::UtilityDeviceView() {
    collapseBtn_.setButtonText(juce::String::fromUTF8("\xe2\x96\xbe"));
    collapseBtn_.setTooltip("Fold / Unfold Utility");
    collapseBtn_.onClick = [this]() {
        current_.collapsed = !current_.collapsed;
        collapseBtn_.setButtonText(current_.collapsed ? juce::String::fromUTF8("\xe2\x96\xb8") : juce::String::fromUTF8("\xe2\x96\xbe"));
        setTooltip(current_.collapsed ? "Utility" : "");
        if (onCollapseToggled) onCollapseToggled(current_.collapsed);
        resized();
    };
    addAndMakeVisible(collapseBtn_);

    titleLabel_.setText("Utility", juce::dontSendNotification);
    titleLabel_.setFont(Typography::fontHeader());
    titleLabel_.setInterceptsMouseClicks(false, false);
    addAndMakeVisible(titleLabel_);

    channelModeCombo_.addItem("L", 1);
    channelModeCombo_.addItem("ST", 2);
    channelModeCombo_.addItem("R", 3);
    channelModeCombo_.addItem("SWAP", 4);
    channelModeCombo_.setSelectedId(2, juce::dontSendNotification);
    channelModeCombo_.onChange = [this]() { if (!updating_) notifyChanged(); };
    addAndMakeVisible(channelModeCombo_);

    dcBtn_.setClickingTogglesState(true);
    dcBtn_.setTooltip("10 Hz DC Offset Filter");
    dcBtn_.onClick = [this]() { if (!updating_) notifyChanged(); };
    addAndMakeVisible(dcBtn_);

    muteBtn_.setClickingTogglesState(true);
    muteBtn_.setColour(juce::TextButton::buttonOnColourId, Palette::accentRed);
    muteBtn_.onClick = [this]() { if (!updating_) notifyChanged(); };
    addAndMakeVisible(muteBtn_);

    auto setupRotary = [this](juce::Slider& s, double min, double max, double def) {
        s.setSliderStyle(juce::Slider::RotaryVerticalDrag);
        s.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 48, 12);
        s.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        s.setColour(juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        s.setRange(min, max, 0.1);
        s.setDoubleClickReturnValue(true, def);
        s.setValue(def, juce::dontSendNotification);
        s.onValueChange = [this]() { if (!updating_) notifyChanged(); };
        addAndMakeVisible(s);
    };

    setupRotary(gainSlider_, -100.0, 35.0, 0.0);
    gainSlider_.setTextValueSuffix(" dB");
    gainLabel_.setText("Gain", juce::dontSendNotification);
    gainLabel_.setFont(Typography::fontMicro(true));
    gainLabel_.setColour(juce::Label::textColourId, Palette::textMuted);
    gainLabel_.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(gainLabel_);

    stereoModeBtn_.setClickingTogglesState(true);
    stereoModeBtn_.setTooltip("Toggle Width (0..400%) / Mid-Side (-100M..+100S)");
    stereoModeBtn_.onClick = [this]() {
        if (updating_) return;
        current_.stereoMode = stereoModeBtn_.getToggleState() ? UtilityStereoMode::MidSide : UtilityStereoMode::Width;
        updateStereoKnobMode();
        notifyChanged();
    };
    addAndMakeVisible(stereoModeBtn_);

    setupRotary(widthSlider_, 0.0, 400.0, 100.0);
    widthSlider_.setTextValueSuffix("%");

    monoBtn_.setClickingTogglesState(true);
    monoBtn_.setColour(juce::TextButton::buttonOnColourId, Palette::accentTeal);
    monoBtn_.onClick = [this]() { if (!updating_) notifyChanged(); };
    addAndMakeVisible(monoBtn_);

    setupRotary(bassFreqSlider_, 50.0, 500.0, 120.0);
    bassFreqSlider_.setSkewFactorFromMidPoint(158.0);
    bassFreqSlider_.setTextValueSuffix(" Hz");
    bassMonoBtn_.setClickingTogglesState(true);
    bassMonoBtn_.setColour(juce::TextButton::buttonOnColourId, Palette::accentTeal);
    bassMonoBtn_.onClick = [this]() { if (!updating_) notifyChanged(); };
    addAndMakeVisible(bassMonoBtn_);

    bassListenBtn_.setClickingTogglesState(true);
    bassListenBtn_.setTooltip("Audition Bass Mono Low Band");
    bassListenBtn_.setColour(juce::TextButton::buttonOnColourId, Palette::accentAmber);
    bassListenBtn_.onClick = [this]() { if (!updating_) notifyChanged(); };
    addAndMakeVisible(bassListenBtn_);

    invLBtn_.setClickingTogglesState(true);
    invLBtn_.onClick = [this]() { if (!updating_) notifyChanged(); };
    addAndMakeVisible(invLBtn_);

    invRBtn_.setClickingTogglesState(true);
    invRBtn_.onClick = [this]() { if (!updating_) notifyChanged(); };
    addAndMakeVisible(invRBtn_);

    setupRotary(panSlider_, -1.0, 1.0, 0.0);
    panSlider_.setRange(-1.0, 1.0, 0.01);
    panLabel_.setText("Pan", juce::dontSendNotification);
    panLabel_.setFont(Typography::fontMicro(true));
    panLabel_.setColour(juce::Label::textColourId, Palette::textMuted);
    panLabel_.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(panLabel_);
}

void UtilityDeviceView::updateStereoKnobMode() {
    updating_ = true;
    const bool isMs = (current_.stereoMode == UtilityStereoMode::MidSide);
    stereoModeBtn_.setButtonText(isMs ? "Mid/Side" : "Width");
    stereoModeBtn_.setToggleState(isMs, juce::dontSendNotification);
    if (isMs) {
        widthSlider_.setRange(-100.0, 100.0, 1.0);
        widthSlider_.setDoubleClickReturnValue(true, 0.0);
        widthSlider_.setTextValueSuffix(" M/S");
        widthSlider_.setValue(current_.midSidePercent, juce::dontSendNotification);
    } else {
        widthSlider_.setRange(0.0, 400.0, 1.0);
        widthSlider_.setDoubleClickReturnValue(true, 100.0);
        widthSlider_.setTextValueSuffix("%");
        widthSlider_.setValue(current_.widthPercent, juce::dontSendNotification);
    }
    updating_ = false;
}

void UtilityDeviceView::setParameters(const UtilityParameters& params) {
    updating_ = true;
    current_ = params;
    gainSlider_.setValue(params.gainDb, juce::dontSendNotification);
    channelModeCombo_.setSelectedId(static_cast<int>(params.channelMode) + 1, juce::dontSendNotification);
    dcBtn_.setToggleState(params.dcFilterEnabled, juce::dontSendNotification);
    muteBtn_.setToggleState(params.mute, juce::dontSendNotification);
    monoBtn_.setToggleState(params.mono, juce::dontSendNotification);
    bassFreqSlider_.setValue(params.bassMonoFreqHz, juce::dontSendNotification);
    bassMonoBtn_.setToggleState(params.bassMonoEnabled, juce::dontSendNotification);
    bassListenBtn_.setToggleState(params.bassMonoListening, juce::dontSendNotification);
    invLBtn_.setToggleState(params.invertPhaseL, juce::dontSendNotification);
    invRBtn_.setToggleState(params.invertPhaseR, juce::dontSendNotification);
    panSlider_.setValue(params.pan, juce::dontSendNotification);
    collapseBtn_.setButtonText(params.collapsed ? juce::String::fromUTF8("\xe2\x96\xb8") : juce::String::fromUTF8("\xe2\x96\xbe"));
    setTooltip(params.collapsed ? "Utility" : "");
    updating_ = false;
    updateStereoKnobMode();
    resized();
    repaint();
}

void UtilityDeviceView::setPeakLevels(float left, float right) {
    if (std::abs(left - peakL_) > 0.01f || std::abs(right - peakR_) > 0.01f) {
        peakL_ = left;
        peakR_ = right;
        repaint();
    }
}

void UtilityDeviceView::notifyChanged() {
    current_.gainDb = static_cast<float>(gainSlider_.getValue());
    current_.channelMode = static_cast<UtilityChannelMode>(std::max(0, channelModeCombo_.getSelectedId() - 1));
    current_.dcFilterEnabled = dcBtn_.getToggleState();
    current_.mute = muteBtn_.getToggleState();
    current_.stereoMode = stereoModeBtn_.getToggleState() ? UtilityStereoMode::MidSide : UtilityStereoMode::Width;
    if (current_.stereoMode == UtilityStereoMode::MidSide) {
        current_.midSidePercent = static_cast<float>(widthSlider_.getValue());
    } else {
        current_.widthPercent = static_cast<float>(widthSlider_.getValue());
    }
    current_.mono = monoBtn_.getToggleState();
    current_.bassMonoFreqHz = static_cast<float>(bassFreqSlider_.getValue());
    current_.bassMonoEnabled = bassMonoBtn_.getToggleState();
    current_.bassMonoListening = bassListenBtn_.getToggleState();
    current_.invertPhaseL = invLBtn_.getToggleState();
    current_.invertPhaseR = invRBtn_.getToggleState();
    current_.pan = static_cast<float>(panSlider_.getValue());
    if (onParametersChanged) onParametersChanged(current_);
}

void UtilityDeviceView::paint(juce::Graphics& g) {
    auto b = getLocalBounds().toFloat().reduced(1.0f);
    g.setColour(Palette::cardBg);
    g.fillRoundedRectangle(b, 4.0f);
    g.setColour(Palette::border);
    g.drawRoundedRectangle(b, 4.0f, 1.0f);

    auto hdr = b.removeFromTop(current_.collapsed ? 46.0f : 24.0f);
    g.setColour(Palette::panelBg);
    g.fillRoundedRectangle(hdr, 3.0f);
    g.setColour(current_.mute ? Palette::accentRed : Palette::accentTeal);
    if (current_.collapsed) {
        g.fillEllipse(static_cast<float>(getWidth() - 10) * 0.5f, 8.0f, 10.0f, 10.0f);
        const int textTop = 50;
        const int textBottom = getHeight() - 10;
        const int availLen = textBottom - textTop;
        if (availLen > 12) {
            g.saveState();
            const float cx = static_cast<float>(getWidth()) * 0.5f;
            const float cy = static_cast<float>(textTop + textBottom) * 0.5f;
            g.addTransform(juce::AffineTransform::rotation(-juce::MathConstants<float>::halfPi, cx, cy));
            g.setColour(current_.mute ? Palette::textMuted : Palette::textPrimary);
            g.setFont(juce::FontOptions(11.0f, juce::Font::bold));
            const juce::Rectangle<float> rotRect(cx - static_cast<float>(availLen) * 0.5f, cy - 10.0f,
                                                 static_cast<float>(availLen), 20.0f);
            g.drawText("Utility", rotRect, juce::Justification::centred, true);
            g.restoreState();
        }
        return;
    }
    g.fillEllipse(8.0f, 8.0f, 8.0f, 8.0f);

    // Live stereo L/R mini meter on right edge
    const int mx = getWidth() - 10;
    const int my = 26;
    const int mh = std::max(24, getHeight() - 32);
    g.setColour(Palette::recessedBg);
    g.fillRect(mx, my, 3, mh);
    g.fillRect(mx + 4, my, 3, mh);
    const int hL = static_cast<int>(juce::jlimit(0.0f, 1.0f, peakL_) * static_cast<float>(mh));
    const int hR = static_cast<int>(juce::jlimit(0.0f, 1.0f, peakR_) * static_cast<float>(mh));
    g.setColour(peakL_ > 0.95f ? Palette::accentRed : Palette::accentTeal);
    g.fillRect(mx, my + mh - hL, 3, hL);
    g.setColour(peakR_ > 0.95f ? Palette::accentRed : Palette::accentTeal);
    g.fillRect(mx + 4, my + mh - hR, 3, hR);
}

void UtilityDeviceView::resized() {
    auto setExpandedVisible = [this](bool vis) {
        titleLabel_.setVisible(vis);
        channelModeCombo_.setVisible(vis);
        dcBtn_.setVisible(vis);
        muteBtn_.setVisible(vis);
        gainSlider_.setVisible(vis);
        gainLabel_.setVisible(vis);
        stereoModeBtn_.setVisible(vis);
        widthSlider_.setVisible(vis);
        monoBtn_.setVisible(vis);
        bassFreqSlider_.setVisible(vis);
        bassMonoBtn_.setVisible(vis);
        bassListenBtn_.setVisible(vis);
        invLBtn_.setVisible(vis);
        invRBtn_.setVisible(vis);
        panSlider_.setVisible(vis);
        panLabel_.setVisible(vis);
    };

    if (current_.collapsed) {
        setExpandedVisible(false);
        collapseBtn_.setBounds((getWidth() - 22) / 2, 24, 22, 18);
        return;
    }

    setExpandedVisible(true);
    auto area = getLocalBounds().reduced(4);
    area.removeFromRight(10); // space for L/R meter
    auto hdr = area.removeFromTop(18);
    hdr.removeFromLeft(12);
    collapseBtn_.setBounds(hdr.removeFromLeft(16));
    hdr.removeFromLeft(2);
    titleLabel_.setBounds(hdr);
    area.removeFromTop(2);

    // Top micro-pill row: ST/L/R/SWAP | DC | Mute
    auto topPills = area.removeFromTop(16);
    const int tpW = topPills.getWidth();
    channelModeCombo_.setBounds(topPills.removeFromLeft(tpW * 42 / 100).reduced(1, 0));
    dcBtn_.setBounds(topPills.removeFromLeft(tpW * 26 / 100).reduced(1, 0));
    muteBtn_.setBounds(topPills.reduced(1, 0));
    area.removeFromTop(2);

    // Bottom micro-pill row: Mono | Bass | Lsn | ØL | ØR
    auto botPills = area.removeFromBottom(16);
    const int bpW = botPills.getWidth() / 5;
    monoBtn_.setBounds(botPills.removeFromLeft(bpW).reduced(1, 0));
    bassMonoBtn_.setBounds(botPills.removeFromLeft(bpW).reduced(1, 0));
    bassListenBtn_.setBounds(botPills.removeFromLeft(bpW).reduced(1, 0));
    invLBtn_.setBounds(botPills.removeFromLeft(bpW).reduced(1, 0));
    invRBtn_.setBounds(botPills.reduced(1, 0));
    area.removeFromBottom(2);

    // 2x2 compact rotary knob grid
    const int rowH = area.getHeight() / 2;
    auto topRow = area.removeFromTop(rowH);
    auto botRow = area;

    auto tl = topRow.removeFromLeft(topRow.getWidth() / 2);
    gainLabel_.setBounds(tl.removeFromTop(11));
    gainSlider_.setBounds(tl);

    auto tr = topRow;
    stereoModeBtn_.setBounds(tr.removeFromTop(12).reduced(2, 0));
    widthSlider_.setBounds(tr);

    auto bl = botRow.removeFromLeft(botRow.getWidth() / 2);
    bassFreqSlider_.setBounds(bl);

    auto br = botRow;
    panLabel_.setBounds(br.removeFromTop(11));
    panSlider_.setBounds(br);
}

void UtilityDeviceView::mouseDown(const juce::MouseEvent& e) {
    if (e.mods.isPopupMenu()) {
        juce::PopupMenu menu;
        menu.addItem(1, current_.collapsed ? "Unfold Utility" : "Fold Utility");
        menu.addItem(2, "Fold All Devices");
        menu.addItem(3, "Unfold All Devices");
        juce::Component::SafePointer<UtilityDeviceView> safeThis(this);
        const juce::Rectangle<int> anchor(e.getScreenX(), e.getScreenY(), 1, 1);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea(anchor), [safeThis](int res) {
            if (!safeThis) return;
            if (res == 1) safeThis->collapseBtn_.triggerClick();
            else if (res == 2 && safeThis->onFoldAllRequested) safeThis->onFoldAllRequested();
            else if (res == 3 && safeThis->onUnfoldAllRequested) safeThis->onUnfoldAllRequested();
        });
    }
}

void UtilityDeviceView::mouseDoubleClick(const juce::MouseEvent& e) {
    if ((current_.collapsed || e.y <= 26) && e.mods.isLeftButtonDown()) {
        collapseBtn_.triggerClick();
    }
}

} // namespace angeldaw
