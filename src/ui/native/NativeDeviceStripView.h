#pragma once

#include "../../audio/native/NativeDeviceBase.h"
#include "../theme/AngelIcons.h"
#include "NativeVizWidgets.h"

#include <functional>
#include <memory>
#include <vector>
#include <juce_gui_basics/juce_gui_basics.h>

namespace angeldaw {

/**
 * Docked 175 px-tall FX Chain card for any NativeDeviceBase, featuring:
 * - Power LED, device name, preset quick-menu, pop-out icon, delete button
 * - 34 px vertical fold on double-click
 * - 4-6 core controls + mini live visualizer
 */
class NativeDeviceStripView : public juce::Component,
                              private juce::Timer {
public:
    explicit NativeDeviceStripView(std::shared_ptr<NativeDeviceBase> device);
    ~NativeDeviceStripView() override;

    void setFolded(bool folded);
    bool isFolded() const noexcept { return folded_; }
    void setBypassed(bool bypassed);
    void setPopOutOpen(bool open);
    int getPreferredWidth() const noexcept { return folded_ ? 34 : 260; }

    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseDoubleClick(const juce::MouseEvent& e) override;

    std::function<void(bool bypassed)> onBypassChanged;
    std::function<void(bool folded)> onFoldToggled;
    std::function<void()> onPopOutRequested;
    std::function<void()> onRemoveRequested;

private:
    void timerCallback() override;

    std::shared_ptr<NativeDeviceBase> device_;
    bool folded_ = false;
    bool bypassed_ = false;

    AngelIcons::IconButton bypassBtn_{"Bypass", AngelIcons::IconId::Bypass};
    juce::Label titleLabel_;
    juce::ComboBox presetCombo_;
    AngelIcons::IconButton popOutBtn_{"Pop Out", AngelIcons::IconId::PopOut};
    AngelIcons::IconButton removeBtn_{"Remove", AngelIcons::IconId::Delete};

    std::unique_ptr<juce::Component> miniVisualizer_;
    std::vector<std::unique_ptr<NativeRotaryKnob>> coreKnobs_;
};

} // namespace angeldaw
