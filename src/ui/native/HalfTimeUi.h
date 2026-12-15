#pragma once

#include "../../audio/native/devices/HalfTimeDevice.h"
#include "NativeVizWidgets.h"

#include <array>
#include <memory>
#include <juce_gui_basics/juce_gui_basics.h>

namespace angeldaw {

/**
 * Rolling dual-waveform buffer display for HalfTimeDevice:
 * - Dry input trace (muted teal)
 * - Half-time wet trace (amber)
 * - Current loop phase playhead bar
 */
class HalfTimeDualWaveCanvas : public juce::Component {
public:
    void updateFromDevice(const HalfTimeDevice& device);
    void paint(juce::Graphics& g) override;

private:
    std::array<float, HalfTimeDevice::kWaveHistorySize> drySamples_{};
    std::array<float, HalfTimeDevice::kWaveHistorySize> wetSamples_{};
    int validCount_ = 0;
    float loopPhase_ = 0.0f;
};

/**
 * Pop-out UI for HalfTimeDevice ("angeldaw.half_time").
 */
class HalfTimePopOutView : public juce::Component,
                           private juce::Timer {
public:
    explicit HalfTimePopOutView(std::shared_ptr<HalfTimeDevice> device);
    ~HalfTimePopOutView() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    void timerCallback() override;

    std::shared_ptr<HalfTimeDevice> device_;
    HalfTimeDualWaveCanvas waveCanvas_;

    NativeParamCombo loopCombo_;
    NativeParamCombo modeCombo_;
    NativeRotaryKnob smoothKnob_;
    NativeRotaryKnob fadeInKnob_;
    NativeRotaryKnob fadeOutKnob_;
    NativeRotaryKnob lowSplitKnob_;
    NativeRotaryKnob highSplitKnob_;
    NativeRotaryKnob mixKnob_;
    NativeRotaryKnob outputKnob_;
};

/**
 * Compact strip visualizer for HalfTimeDevice inside NativeDeviceStripView.
 */
class HalfTimeStripViz : public juce::Component,
                         private juce::Timer {
public:
    explicit HalfTimeStripViz(HalfTimeDevice& device);
    ~HalfTimeStripViz() override;

    void resized() override;

private:
    void timerCallback() override;

    HalfTimeDevice& device_;
    HalfTimeDualWaveCanvas waveCanvas_;
};

} // namespace angeldaw
