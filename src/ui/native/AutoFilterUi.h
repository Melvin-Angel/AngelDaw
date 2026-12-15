#pragma once

#include "../../audio/native/devices/AutoFilterDevice.h"
#include "NativeVizWidgets.h"

#include <memory>
#include <juce_gui_basics/juce_gui_basics.h>

namespace angeldaw {

/**
 * Interactive 20 Hz .. 20 kHz filter curve + modulated ghost halo + recessed control cards.
 */
class AutoFilterPopOutView : public juce::Component,
                             private juce::Timer {
public:
    explicit AutoFilterPopOutView(std::shared_ptr<AutoFilterDevice> device);
    ~AutoFilterPopOutView() override;

    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;

private:
    void timerCallback() override;
    void updateParamsFromMouse(juce::Point<float> pos);
    juce::Rectangle<float> getCurveBounds() const noexcept;

    std::shared_ptr<AutoFilterDevice> device_;
    NativeFftCanvas fftCanvas_;

    // Filter & Drive
    NativeParamCombo filterTypeCombo_;
    NativeRotaryKnob cutoffKnob_;
    NativeRotaryKnob resonanceKnob_;
    NativeRotaryKnob driveKnob_;
    NativeParamToggle oversamplingToggle_;

    // LFO
    NativeParamCombo lfoShapeCombo_;
    NativeParamToggle lfoSyncToggle_;
    NativeParamCombo lfoSyncRateCombo_;
    NativeRotaryKnob lfoRateHzKnob_;
    NativeRotaryKnob lfoDepthKnob_;
    NativeRotaryKnob lfoStereoPhaseKnob_;

    // Envelope
    NativeRotaryKnob envAttackKnob_;
    NativeRotaryKnob envReleaseKnob_;
    NativeRotaryKnob envAmountKnob_;
    NativeParamToggle envSidechainToggle_;

    // Output
    NativeRotaryKnob mixKnob_;
    NativeRotaryKnob outputKnob_;

    bool draggingNode_ = false;
};

/**
 * Compact mini filter curve for NativeDeviceStripView (42 px tall).
 */
class AutoFilterStripViz : public juce::Component {
public:
    explicit AutoFilterStripViz(AutoFilterDevice& device);
    void paint(juce::Graphics& g) override;

private:
    AutoFilterDevice& device_;
};

} // namespace angeldaw
