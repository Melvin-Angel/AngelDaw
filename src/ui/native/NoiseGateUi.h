#pragma once

#include "../../audio/native/devices/NoiseGateDevice.h"
#include "NativeVizWidgets.h"

#include <memory>

namespace angeldaw {

/**
 * Full Pop-Out UI for NoiseGateDevice (680 x 400):
 * - Large live scrolling level & gate envelope visualizer with Threshold / Return lines
 * - OPEN/CLOSED status badge + GR readout
 * - 2-section controls: GATE & ENVELOPE | SIDECHAIN & OUTPUT
 */
class NoiseGatePopOutView : public juce::Component,
                            private juce::Timer {
public:
    explicit NoiseGatePopOutView(std::shared_ptr<NoiseGateDevice> device);
    ~NoiseGatePopOutView() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    class GateGraphCanvas : public juce::Component {
    public:
        explicit GateGraphCanvas(NoiseGateDevice& dev) : device_(dev) {}
        void paint(juce::Graphics& g) override;
    private:
        NoiseGateDevice& device_;
    };

    void timerCallback() override;

    std::shared_ptr<NoiseGateDevice> device_;
    GateGraphCanvas graphCanvas_;
    juce::Label statusBadge_;
    juce::Label grLabel_;

    // Gate & Envelope section
    std::unique_ptr<NativeRotaryKnob> threshKnob_;
    std::unique_ptr<NativeRotaryKnob> returnKnob_;
    std::unique_ptr<NativeRotaryKnob> floorKnob_;
    std::unique_ptr<NativeRotaryKnob> attackKnob_;
    std::unique_ptr<NativeRotaryKnob> holdKnob_;
    std::unique_ptr<NativeRotaryKnob> releaseKnob_;
    std::unique_ptr<NativeRotaryKnob> lookaheadKnob_;
    std::unique_ptr<NativeParamToggle> flipBtn_;

    // Sidechain & Output section
    std::unique_ptr<NativeRotaryKnob> scHpfKnob_;
    std::unique_ptr<NativeRotaryKnob> scLpfKnob_;
    std::unique_ptr<NativeParamToggle> scListenBtn_;
    std::unique_ptr<NativeParamToggle> extScBtn_;
    std::unique_ptr<NativeRotaryKnob> mixKnob_;
    std::unique_ptr<NativeRotaryKnob> outputKnob_;
};

/**
 * Compact Strip Visualizer for NoiseGateDevice inside NativeDeviceStripView.
 * Shows live scrolling level/gate graph, Threshold & Return dashed lines, and Open/Closed LED.
 */
class NoiseGateStripViz : public juce::Component {
public:
    explicit NoiseGateStripViz(NoiseGateDevice& device) : device_(device) {}
    void paint(juce::Graphics& g) override;

private:
    NoiseGateDevice& device_;
};

} // namespace angeldaw
