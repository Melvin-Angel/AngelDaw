#pragma once

#include "../../audio/native/devices/TruePeakLimiterDevice.h"
#include "NativeVizWidgets.h"

#include <array>
#include <memory>

namespace angeldaw {

/**
 * Full Pop-Out UI for TruePeakLimiterDevice:
 * - Scrolling GR waveform history + True-Peak Ceiling reference line
 * - Big Gain & Ceiling dials, LUFS / dBTP / GR readouts
 * - Release, Lookahead, Stereo Link, Mode, Auto Release, True Peak 4x, Delta
 */
class TruePeakLimiterPopOutView : public juce::Component,
                                  private juce::Timer {
public:
    explicit TruePeakLimiterPopOutView(std::shared_ptr<TruePeakLimiterDevice> device);
    ~TruePeakLimiterPopOutView() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    class GrHistoryCanvas : public juce::Component {
    public:
        explicit GrHistoryCanvas(TruePeakLimiterDevice& dev) : device_(dev) {}
        void paint(juce::Graphics& g) override;
    private:
        TruePeakLimiterDevice& device_;
    };

    void timerCallback() override;

    std::shared_ptr<TruePeakLimiterDevice> device_;

    GrHistoryCanvas historyCanvas_;
    juce::Label lufsLabel_;
    juce::Label dbtpLabel_;
    juce::Label grLabel_;

    std::unique_ptr<NativeRotaryKnob> gainKnob_;
    std::unique_ptr<NativeRotaryKnob> ceilingKnob_;
    std::unique_ptr<NativeRotaryKnob> releaseKnob_;
    std::unique_ptr<NativeRotaryKnob> lookaheadKnob_;
    std::unique_ptr<NativeRotaryKnob> stereoLinkKnob_;

    std::unique_ptr<NativeParamCombo> modeCombo_;
    std::unique_ptr<NativeParamToggle> autoRelBtn_;
    std::unique_ptr<NativeParamToggle> tp4xBtn_;
    std::unique_ptr<NativeParamToggle> deltaBtn_;
};

/**
 * Compact Strip Visualizer for TruePeakLimiterDevice inside NativeDeviceStripView.
 */
class TruePeakLimiterStripViz : public juce::Component {
public:
    explicit TruePeakLimiterStripViz(TruePeakLimiterDevice& device) : device_(device) {}
    void paint(juce::Graphics& g) override;

private:
    TruePeakLimiterDevice& device_;
};

} // namespace angeldaw
