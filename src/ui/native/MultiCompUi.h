#pragma once

#include "../../audio/native/devices/MultiCompDevice.h"
#include "NativeVizWidgets.h"

#include <array>
#include <memory>

namespace angeldaw {

/**
 * Full Pop-Out UI for MultiCompDevice:
 * - Mode tabs (VCA | FET | OPTO)
 * - Live transfer curve + detector dot + GR meter
 * - Dynamics, sidechain, lookahead, and parallel mix controls
 */
class MultiCompPopOutView : public juce::Component,
                            private juce::Timer {
public:
    explicit MultiCompPopOutView(std::shared_ptr<MultiCompDevice> device);
    ~MultiCompPopOutView() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    class TransferCurveCanvas : public juce::Component {
    public:
        explicit TransferCurveCanvas(MultiCompDevice& dev) : device_(dev) {}
        void paint(juce::Graphics& g) override;
    private:
        MultiCompDevice& device_;
    };

    void timerCallback() override;
    void selectMode(int modeIdx);
    void syncModeButtons();

    std::shared_ptr<MultiCompDevice> device_;

    juce::TextButton vcaTab_{"VCA"};
    juce::TextButton fetTab_{"FET"};
    juce::TextButton optoTab_{"OPTO"};
    juce::TextButton electroTab_{"ELECTRO"};

    TransferCurveCanvas curveCanvas_;
    NativeGrMeter grMeter_{Palette::accentAmber};
    juce::Label grLabel_;

    std::unique_ptr<NativeRotaryKnob> threshKnob_;
    std::unique_ptr<NativeRotaryKnob> ratioKnob_;
    std::unique_ptr<NativeRotaryKnob> attackKnob_;
    std::unique_ptr<NativeRotaryKnob> releaseKnob_;
    std::unique_ptr<NativeRotaryKnob> kneeKnob_;
    std::unique_ptr<NativeRotaryKnob> gateKnob_;
    std::unique_ptr<NativeRotaryKnob> makeupKnob_;
    std::unique_ptr<NativeRotaryKnob> scHpfKnob_;
    std::unique_ptr<NativeRotaryKnob> lookaheadKnob_;
    std::unique_ptr<NativeRotaryKnob> mixKnob_;
    std::unique_ptr<NativeRotaryKnob> outputKnob_;

    std::unique_ptr<NativeParamToggle> autoGainBtn_;
    std::unique_ptr<NativeParamToggle> extScBtn_;
    std::unique_ptr<NativeParamToggle> allButtonsBtn_;
    std::unique_ptr<NativeParamToggle> arcBtn_;
    std::unique_ptr<NativeParamToggle> ceilingBtn_;
};

/**
 * Compact Strip Visualizer for MultiCompDevice inside NativeDeviceStripView.
 */
class MultiCompStripViz : public juce::Component {
public:
    explicit MultiCompStripViz(MultiCompDevice& device) : device_(device) {}
    void paint(juce::Graphics& g) override;

private:
    MultiCompDevice& device_;
};

} // namespace angeldaw
