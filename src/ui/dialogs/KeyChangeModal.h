#pragma once

#include "../../model/ProjectModel.h"
#include "../../model/ScaleEngine.h"

#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>

namespace angeldaw {

class KeyChangeModal : public juce::Component {
public:
    KeyChangeModal(const KeySignature& newKey,
                   std::function<void(bool transposeScaleAware)> onDecision,
                   std::function<void()> onCancel = {},
                   std::function<void(bool)> onDontAskAgainChanged = {},
                   const KeyChangeScopeSummary& scopeSummary = {});

    void paint(juce::Graphics& g) override;
    void resized() override;

    static void show(juce::Component* parent,
                     const KeySignature& newKey,
                     std::function<void(bool transposeScaleAware)> onDecision,
                     std::function<void()> onCancel = {},
                     std::function<void(bool)> onDontAskAgainChanged = {},
                     const KeyChangeScopeSummary& scopeSummary = {});

private:
    juce::Label titleLabel_;
    juce::Label messageLabel_;
    juce::Label scopeLabel_;
    juce::ToggleButton dontAskAgainToggle_{"Don't ask again"};
    juce::TextButton transposeBtn_{"Yes, Transpose Scale-Aware"};
    juce::TextButton keepBtn_{"No, Key Only"};
    juce::TextButton cancelBtn_{"Cancel"};
    std::function<void(bool)> onDecision_;
    std::function<void()> onCancel_;
    std::function<void(bool)> onDontAskAgainChanged_;
};

} // namespace angeldaw
