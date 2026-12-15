#pragma once

#include "../../audio/native/devices/DownsamplerDevice.h"
#include "NativeVizWidgets.h"

#include <array>
#include <memory>
#include <juce_gui_basics/juce_gui_basics.h>

namespace angeldaw {

/**
 * Pop-out UI for DownsamplerDevice ("angeldaw.downsampler").
 */
class DownsamplerPopOutView : public juce::Component,
                              private juce::Timer {
public:
    explicit DownsamplerPopOutView(std::shared_ptr<DownsamplerDevice> device);
    ~DownsamplerPopOutView() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    void timerCallback() override;

    std::shared_ptr<DownsamplerDevice> device_;
    NativeOscilloscope scope_{Palette::accentTeal};
    std::array<float, 512> scopeScratch_{};

    NativeRotaryKnob sampleRateKnob_;
    NativeRotaryKnob bitDepthKnob_;
    NativeRotaryKnob jitterKnob_;
    NativeRotaryKnob driveKnob_;
    NativeRotaryKnob postHpKnob_;
    NativeRotaryKnob postLpKnob_;
    NativeRotaryKnob mixKnob_;
    NativeRotaryKnob outputKnob_;

    NativeParamToggle preFilterToggle_;
    NativeParamToggle ditherToggle_;
};

/**
 * Compact strip visualizer (mini oscilloscope) for DownsamplerDevice.
 */
class DownsamplerStripViz : public juce::Component,
                            private juce::Timer {
public:
    explicit DownsamplerStripViz(DownsamplerDevice& device);
    ~DownsamplerStripViz() override;

    void resized() override;

private:
    void timerCallback() override;

    DownsamplerDevice& device_;
    NativeOscilloscope scope_{Palette::accentTeal};
    std::array<float, 256> scopeScratch_{};
};

} // namespace angeldaw
