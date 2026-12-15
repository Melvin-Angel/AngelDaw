#pragma once

#include "../../audio/native/NativeDeviceBase.h"
#include "NativeVizWidgets.h"

#include <array>
#include <memory>
#include <juce_gui_basics/juce_gui_basics.h>

namespace angeldaw {

/**
 * Compact live tap/decay & ducking visualizer for MultiDelayDevice in FX Chain strip view.
 */
class MultiDelayStripViz : public juce::Component {
public:
    explicit MultiDelayStripViz(NativeDeviceBase& device);
    void paint(juce::Graphics& g) override;

private:
    NativeDeviceBase& device_;
};

/**
 * Full dark-slate Pop-Out UI for MultiDelayDevice:
 * - Mode tabs (DIGITAL | TAPE | PING-PONG)
 * - Live tap/decay display
 * - Timing, Filter, Auto-Ducking (with live GR meter), and Output cards
 */
class MultiDelayPopOutView : public juce::Component,
                             private juce::Timer {
public:
    explicit MultiDelayPopOutView(std::shared_ptr<NativeDeviceBase> device);
    ~MultiDelayPopOutView() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    void timerCallback() override;
    void setModeIndex(int idx);
    void updateModeTabStates();

    std::shared_ptr<NativeDeviceBase> device_;

    // Mode tabs
    std::array<juce::TextButton, 3> modeTabs_;

    // Live tap/decay display bounds
    juce::Rectangle<int> displayBounds_;
    std::array<float, 128> scopeBuf_{};
    int scopeCount_ = 0;

    // Timing & Mode controls
    std::unique_ptr<NativeParamToggle> syncToggle_;
    std::unique_ptr<NativeParamCombo>  divisionCombo_;
    std::unique_ptr<NativeParamToggle> linkToggle_;
    std::unique_ptr<NativeRotaryKnob>  timeLKnob_;
    std::unique_ptr<NativeRotaryKnob>  timeRKnob_;
    std::unique_ptr<NativeRotaryKnob>  offsetKnob_;
    std::unique_ptr<NativeRotaryKnob>  feedbackKnob_;
    std::unique_ptr<NativeRotaryKnob>  widthKnob_;
    std::unique_ptr<NativeRotaryKnob>  wowKnob_;

    // Filter controls
    std::unique_ptr<NativeRotaryKnob>  hpKnob_;
    std::unique_ptr<NativeRotaryKnob>  lpKnob_;

    // Auto-Ducking card
    std::unique_ptr<NativeRotaryKnob>  duckAmtKnob_;
    std::unique_ptr<NativeRotaryKnob>  duckThreshKnob_;
    std::unique_ptr<NativeRotaryKnob>  duckRelKnob_;
    NativeGrMeter duckGrMeter_{Palette::accentAmber};
    juce::Label duckGrLabel_;

    // Output card
    std::unique_ptr<NativeRotaryKnob>  mixKnob_;
    std::unique_ptr<NativeRotaryKnob>  outGainKnob_;

    // Card layout regions
    juce::Rectangle<int> timingCard_;
    juce::Rectangle<int> filterCard_;
    juce::Rectangle<int> duckCard_;
    juce::Rectangle<int> outputCard_;
};

} // namespace angeldaw
