#include "KeyChangeModal.h"

#include "../theme/AngelDawLookAndFeel.h"

namespace angeldaw {

KeyChangeModal::KeyChangeModal(const KeySignature& newKey,
                               std::function<void(bool transposeScaleAware)> onDecision,
                               std::function<void()> onCancel,
                               std::function<void(bool)> onDontAskAgainChanged,
                               const KeyChangeScopeSummary& scopeSummary)
    : onDecision_(std::move(onDecision)),
      onCancel_(std::move(onCancel)),
      onDontAskAgainChanged_(std::move(onDontAskAgainChanged)) {
    titleLabel_.setText("Project Key Changed", juce::dontSendNotification);
    titleLabel_.setFont(juce::FontOptions(16.0f, juce::Font::bold));
    titleLabel_.setColour(juce::Label::textColourId, Palette::textPrimary);
    addAndMakeVisible(titleLabel_);

    messageLabel_.setText("Shift all scale-aware audio and MIDI clips to match " + ScaleEngine::keyToString(newKey) + "?",
                          juce::dontSendNotification);
    messageLabel_.setJustificationType(juce::Justification::centredLeft);
    messageLabel_.setColour(juce::Label::textColourId, Palette::textPrimary);
    addAndMakeVisible(messageLabel_);

    scopeLabel_.setText(scopeSummary.formatDisplayText(), juce::dontSendNotification);
    scopeLabel_.setFont(juce::FontOptions(12.0f));
    scopeLabel_.setJustificationType(juce::Justification::topLeft);
    scopeLabel_.setColour(juce::Label::textColourId, Palette::textMuted);
    addAndMakeVisible(scopeLabel_);

    dontAskAgainToggle_.setColour(juce::ToggleButton::textColourId, Palette::textMuted);
    addAndMakeVisible(dontAskAgainToggle_);

    transposeBtn_.setColour(juce::TextButton::buttonColourId, Palette::accentTeal);
    transposeBtn_.setColour(juce::TextButton::textColourOffId, Palette::recessedBg);
    transposeBtn_.onClick = [this]() {
        if (onDontAskAgainChanged_) onDontAskAgainChanged_(dontAskAgainToggle_.getToggleState());
        if (auto* dw = findParentComponentOfClass<juce::DialogWindow>()) {
            dw->exitModalState(1);
        }
        if (onDecision_) onDecision_(true);
    };
    addAndMakeVisible(transposeBtn_);

    keepBtn_.setColour(juce::TextButton::buttonColourId, Palette::cardBg);
    keepBtn_.setColour(juce::TextButton::textColourOffId, Palette::textPrimary);
    keepBtn_.onClick = [this]() {
        if (onDontAskAgainChanged_) onDontAskAgainChanged_(dontAskAgainToggle_.getToggleState());
        if (auto* dw = findParentComponentOfClass<juce::DialogWindow>()) {
            dw->exitModalState(0);
        }
        if (onDecision_) onDecision_(false);
    };
    addAndMakeVisible(keepBtn_);

    cancelBtn_.setColour(juce::TextButton::buttonColourId, Palette::recessedBg);
    cancelBtn_.setColour(juce::TextButton::textColourOffId, Palette::textPrimary);
    cancelBtn_.onClick = [this]() {
        if (auto* dw = findParentComponentOfClass<juce::DialogWindow>()) {
            dw->exitModalState(-1);
        }
        if (onCancel_) onCancel_();
    };
    addAndMakeVisible(cancelBtn_);

    setSize(520, 218);
}

void KeyChangeModal::paint(juce::Graphics& g) {
    g.fillAll(Palette::panelBg);
}

void KeyChangeModal::resized() {
    auto area = getLocalBounds().reduced(16);
    titleLabel_.setBounds(area.removeFromTop(26));
    area.removeFromTop(4);
    messageLabel_.setBounds(area.removeFromTop(32));
    area.removeFromTop(4);
    scopeLabel_.setBounds(area.removeFromTop(42));
    area.removeFromTop(6);
    dontAskAgainToggle_.setBounds(area.removeFromTop(24));
    area.removeFromTop(10);
    auto btnRow = area.removeFromTop(30);
    transposeBtn_.setBounds(btnRow.removeFromLeft(216));
    btnRow.removeFromLeft(8);
    keepBtn_.setBounds(btnRow.removeFromLeft(140));
    btnRow.removeFromLeft(8);
    cancelBtn_.setBounds(btnRow);
}

void KeyChangeModal::show(juce::Component* parent,
                          const KeySignature& newKey,
                          std::function<void(bool transposeScaleAware)> onDecision,
                          std::function<void()> onCancel,
                          std::function<void(bool)> onDontAskAgainChanged,
                          const KeyChangeScopeSummary& scopeSummary) {
    auto* modal = new KeyChangeModal(newKey, std::move(onDecision), std::move(onCancel), std::move(onDontAskAgainChanged), scopeSummary);
    juce::DialogWindow::LaunchOptions opts;
    opts.content.setOwned(modal);
    opts.dialogTitle = "Project Key Change";
    opts.dialogBackgroundColour = Palette::panelBg;
    opts.escapeKeyTriggersCloseButton = true;
    opts.useNativeTitleBar = false;
    opts.resizable = false;
    opts.componentToCentreAround = parent;
    opts.launchAsync();
}

} // namespace angeldaw
