#include "NativeDeviceStripView.h"
#include "NativeDevicePopOutWindow.h"
#include "../theme/AngelDawLookAndFeel.h"

namespace angeldaw {

NativeDeviceStripView::NativeDeviceStripView(std::shared_ptr<NativeDeviceBase> device)
    : device_(std::move(device)) {
    bypassBtn_.setTooltip("Bypass Device");
    bypassBtn_.setToggleState(true, juce::dontSendNotification);
    bypassBtn_.onClick = [this]() {
        bypassed_ = !bypassed_;
        bypassBtn_.setToggleState(!bypassed_, juce::dontSendNotification);
        if (onBypassChanged) onBypassChanged(bypassed_);
        repaint();
    };
    addAndMakeVisible(bypassBtn_);

    titleLabel_.setText(device_ ? device_->getDeviceDisplayName() : "Native FX", juce::dontSendNotification);
    titleLabel_.setFont(juce::FontOptions(12.0f, juce::Font::bold));
    titleLabel_.setColour(juce::Label::textColourId, Palette::textPrimary);
    addAndMakeVisible(titleLabel_);

    if (device_) {
        const auto presets = device_->getFactoryPresets();
        int idx = 1;
        for (const auto& p : presets) {
            presetCombo_.addItem(p.name, idx++);
        }
        if (!presets.empty()) {
            presetCombo_.setSelectedId(device_->getCurrentPresetIndex() + 1, juce::dontSendNotification);
        }
        presetCombo_.setTooltip("Select Factory Preset");
        presetCombo_.onChange = [this]() {
            if (device_ && presetCombo_.getSelectedId() > 0) {
                device_->loadPreset(presetCombo_.getSelectedId() - 1);
            }
        };
        addAndMakeVisible(presetCombo_);

        miniVisualizer_ = createNativeDeviceStripVisualizer(*device_);
        if (miniVisualizer_) {
            addAndMakeVisible(*miniVisualizer_);
        }

        // Populate up to 4 core knobs from the first 4 float parameters
        auto& apvts = device_->getApvts();
        int added = 0;
        for (auto* p : device_->getParameters()) {
            if (added >= 4) break;
            if (auto* rp = dynamic_cast<juce::RangedAudioParameter*>(p)) {
                auto knob = std::make_unique<NativeRotaryKnob>(
                    apvts, rp->getParameterID(), rp->getName(12), device_->getAccentColour());
                addAndMakeVisible(*knob);
                coreKnobs_.push_back(std::move(knob));
                ++added;
            }
        }
    }

    popOutBtn_.setTooltip("Open Full Native Window");
    popOutBtn_.onClick = [this]() {
        if (onPopOutRequested) onPopOutRequested();
    };
    addAndMakeVisible(popOutBtn_);

    removeBtn_.setTooltip("Remove Device");
    removeBtn_.onClick = [this]() {
        if (onRemoveRequested) onRemoveRequested();
    };
    addAndMakeVisible(removeBtn_);

    startTimerHz(30);
}

NativeDeviceStripView::~NativeDeviceStripView() {
    stopTimer();
}

void NativeDeviceStripView::setFolded(bool folded) {
    folded_ = folded;
    titleLabel_.setVisible(!folded_);
    presetCombo_.setVisible(!folded_);
    popOutBtn_.setVisible(!folded_);
    if (miniVisualizer_) miniVisualizer_->setVisible(!folded_);
    for (auto& k : coreKnobs_) {
        if (k) k->setVisible(!folded_);
    }
    resized();
    repaint();
}

void NativeDeviceStripView::setBypassed(bool bypassed) {
    bypassed_ = bypassed;
    bypassBtn_.setToggleState(!bypassed_, juce::dontSendNotification);
    repaint();
}

void NativeDeviceStripView::setPopOutOpen(bool open) {
    popOutBtn_.setIconId(open ? AngelIcons::IconId::PopIn : AngelIcons::IconId::PopOut);
    popOutBtn_.setToggleState(open, juce::dontSendNotification);
}

void NativeDeviceStripView::mouseDoubleClick(const juce::MouseEvent& e) {
    if (e.y <= 26 || folded_) {
        folded_ = !folded_;
        setFolded(folded_);
        if (onFoldToggled) onFoldToggled(folded_);
    }
}

void NativeDeviceStripView::timerCallback() {
    if (miniVisualizer_ && miniVisualizer_->isVisible()) {
        miniVisualizer_->repaint();
    }
}

void NativeDeviceStripView::paint(juce::Graphics& g) {
    auto b = getLocalBounds().toFloat();
    g.setColour(Palette::panelBg);
    g.fillRoundedRectangle(b, 5.0f);
    g.setColour(Palette::border);
    g.drawRoundedRectangle(b.reduced(0.5f), 5.0f, 1.0f);

    const juce::Colour accent = device_ ? device_->getAccentColour() : Palette::accentTeal;
    g.setColour(bypassed_ ? Palette::border : accent);
    g.fillRoundedRectangle(b.getX() + 1.0f, b.getY() + 1.0f, b.getWidth() - 2.0f, 2.5f, 1.0f);

    if (folded_) {
        g.setColour(Palette::textPrimary);
        g.setFont(juce::FontOptions(11.0f, juce::Font::bold));
        const juce::String name = device_ ? device_->getDeviceDisplayName() : "Native";
        g.saveState();
        g.addTransform(juce::AffineTransform::rotation(-juce::MathConstants<float>::halfPi,
                                                       b.getCentreX(), b.getCentreY() + 10.0f));
        g.drawText(name, -60, static_cast<int>(b.getCentreY()), 120, 20, juce::Justification::centred, true);
        g.restoreState();
    }
}

void NativeDeviceStripView::resized() {
    auto b = getLocalBounds().reduced(5);
    if (folded_) {
        bypassBtn_.setBounds(b.removeFromTop(20).withSizeKeepingCentre(20, 20));
        removeBtn_.setBounds(b.removeFromBottom(20).withSizeKeepingCentre(20, 20));
        return;
    }

    auto header = b.removeFromTop(22);
    bypassBtn_.setBounds(header.removeFromLeft(20));
    removeBtn_.setBounds(header.removeFromRight(20));
    popOutBtn_.setBounds(header.removeFromRight(20));
    titleLabel_.setBounds(header);

    b.removeFromTop(3);
    presetCombo_.setBounds(b.removeFromTop(20));
    b.removeFromTop(4);

    if (miniVisualizer_) {
        const int vizH = (getHeight() < 168) ? 30 : 40;
        miniVisualizer_->setBounds(b.removeFromTop(vizH));
        b.removeFromTop(3);
    }

    if (!coreKnobs_.empty()) {
        const int kw = b.getWidth() / static_cast<int>(coreKnobs_.size());
        for (auto& k : coreKnobs_) {
            k->setBounds(b.removeFromLeft(kw).reduced(1, 0));
        }
    }
}

} // namespace angeldaw
