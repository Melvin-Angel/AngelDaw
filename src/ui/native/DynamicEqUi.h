#pragma once

#include "../../audio/native/devices/DynamicEqDevice.h"
#include "NativeVizWidgets.h"

#include <array>
#include <memory>
#include <vector>
#include <juce_dsp/juce_dsp.h>
#include <juce_gui_basics/juce_gui_basics.h>

namespace angeldaw {

/**
 * Interactive 4096-pt Pre/Post FFT + 8-band Dynamic EQ pop-out view:
 * - Draggable numbered band nodes (freq/gain), mouse-wheel Q, double-click enable
 * - Live static + dynamic modulated magnitude curves
 * - Bottom selected-band inspector with full per-band & dynamic controls
 */
class DynamicEqPopOutView : public juce::Component,
                            private juce::Timer {
public:
    explicit DynamicEqPopOutView(std::shared_ptr<NativeDeviceBase> device);
    ~DynamicEqPopOutView() override;

    void selectBand(int bandIndex);
    int getSelectedBand() const noexcept { return selectedBand_; }

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    class EqCanvas;
    void timerCallback() override;
    void rebuildInspector();

    std::shared_ptr<NativeDeviceBase> device_;
    DynamicEqDevice* eqDevice_ = nullptr;
    int selectedBand_ = 0;

    std::unique_ptr<EqCanvas> canvas_;

    // Band selector pills 1..8
    std::array<std::unique_ptr<juce::TextButton>, DynamicEqDevice::kNumBands> bandButtons_;

    // Selected-band inspector controls (rebuilt on band selection)
    std::unique_ptr<NativeParamToggle> enabledToggle_;
    std::unique_ptr<NativeParamCombo> typeCombo_;
    std::unique_ptr<NativeParamCombo> chModeCombo_;
    std::unique_ptr<NativeParamToggle> soloToggle_;
    std::unique_ptr<NativeParamToggle> extScToggle_;
    std::unique_ptr<NativeParamToggle> dynEnableToggle_;

    std::unique_ptr<NativeRotaryKnob> freqKnob_;
    std::unique_ptr<NativeRotaryKnob> gainKnob_;
    std::unique_ptr<NativeRotaryKnob> qKnob_;
    std::unique_ptr<NativeRotaryKnob> threshKnob_;
    std::unique_ptr<NativeRotaryKnob> rangeKnob_;
    std::unique_ptr<NativeRotaryKnob> attackKnob_;
    std::unique_ptr<NativeRotaryKnob> releaseKnob_;

    // Global Mix & Output
    std::unique_ptr<NativeRotaryKnob> mixKnob_;
    std::unique_ptr<NativeRotaryKnob> outputKnob_;
};

/**
 * Compact 175px-card strip visualizer for DynamicEqDevice:
 * Live post-FFT + combined EQ magnitude curve.
 */
class DynamicEqStripViz : public juce::Component {
public:
    explicit DynamicEqStripViz(NativeDeviceBase& device);
    ~DynamicEqStripViz() override = default;

    void paint(juce::Graphics& g) override;

private:
    NativeDeviceBase& device_;
    DynamicEqDevice* eqDevice_ = nullptr;
    NativeFftCanvas fftHelper_;
};

} // namespace angeldaw
