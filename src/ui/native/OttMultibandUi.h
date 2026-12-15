#pragma once

#include "../../audio/native/devices/OttMultibandDevice.h"
#include "NativeVizWidgets.h"

#include <array>
#include <memory>

namespace angeldaw {

/**
 * Full Pop-Out UI for OttMultibandDevice:
 * - 3 vertical band columns (HIGH | MID | LOW) with live teal upward-boost
 *   and amber downward-cut bars, per-band thresholds, gain, and Solo/Mute
 * - Crossover frequencies + Global macros (Depth, Time, Up Amt, Down Amt, In/Out Gain)
 */
class OttMultibandPopOutView : public juce::Component,
                               private juce::Timer {
public:
    explicit OttMultibandPopOutView(std::shared_ptr<OttMultibandDevice> device);
    ~OttMultibandPopOutView() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    class BandMeterBar : public juce::Component {
    public:
        BandMeterBar(OttMultibandDevice& dev, int bandIdx) : device_(dev), bandIdx_(bandIdx) {}
        void paint(juce::Graphics& g) override;
    private:
        OttMultibandDevice& device_;
        int bandIdx_;
        float smoothUp_ = 0.0f;
        float smoothDown_ = 0.0f;
    };

    struct BandColumn {
        juce::Label title;
        std::unique_ptr<BandMeterBar> meter;
        std::unique_ptr<NativeRotaryKnob> upThresh;
        std::unique_ptr<NativeRotaryKnob> downThresh;
        std::unique_ptr<NativeRotaryKnob> gain;
        std::unique_ptr<NativeParamToggle> solo;
        std::unique_ptr<NativeParamToggle> mute;
    };

    void timerCallback() override;

    std::shared_ptr<OttMultibandDevice> device_;
    // Display order: 0 = HIGH (band 2), 1 = MID (band 1), 2 = LOW (band 0)
    std::array<BandColumn, 3> columns_;

    std::unique_ptr<NativeRotaryKnob> depthKnob_;
    std::unique_ptr<NativeRotaryKnob> timeKnob_;
    std::unique_ptr<NativeRotaryKnob> upAmtKnob_;
    std::unique_ptr<NativeRotaryKnob> downAmtKnob_;
    std::unique_ptr<NativeRotaryKnob> xoverLowMidKnob_;
    std::unique_ptr<NativeRotaryKnob> xoverMidHighKnob_;
    std::unique_ptr<NativeRotaryKnob> inGainKnob_;
    std::unique_ptr<NativeRotaryKnob> outGainKnob_;
};

/**
 * Compact Strip Visualizer for OttMultibandDevice inside NativeDeviceStripView.
 */
class OttMultibandStripViz : public juce::Component {
public:
    explicit OttMultibandStripViz(OttMultibandDevice& device) : device_(device) {}
    void paint(juce::Graphics& g) override;

private:
    OttMultibandDevice& device_;
};

} // namespace angeldaw
