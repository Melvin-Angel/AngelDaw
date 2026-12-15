#pragma once

#include "../../audio/native/devices/TremoloAutoPanDevice.h"
#include "NativeVizWidgets.h"

#include <array>
#include <memory>
#include <juce_gui_basics/juce_gui_basics.h>

namespace angeldaw {

/**
 * Compact dual-channel L (teal) / R (amber) LFO modulation curve for the docked FX strip.
 */
class TremoloAutoPanStripViz final : public juce::Component {
public:
    explicit TremoloAutoPanStripViz(TremoloAutoPanDevice& device);
    void paint(juce::Graphics& g) override;

private:
    TremoloAutoPanDevice& device_;
};

/**
 * Pop-out UI for Tremolo / Auto-Pan:
 * - Live dual-channel L (teal) / R (amber) LFO modulation curve
 * - Quick Tremolo (0°) / Auto-Pan (180°) mode pills
 * - Full LFO, Shape, Smooth, Phase, Amount, Offset, Invert, Bass Mono Safe, Mix & Output controls
 */
class TremoloAutoPanPopOutView final : public juce::Component,
                                      private juce::Timer {
public:
    explicit TremoloAutoPanPopOutView(std::shared_ptr<TremoloAutoPanDevice> device);
    ~TremoloAutoPanPopOutView() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    void timerCallback() override;
    void setPhaseDegrees(float deg);

    std::shared_ptr<TremoloAutoPanDevice> device_;

    // Quick mode pills
    juce::TextButton tremoloPill_{"Tremolo (0\xC2\xB0)"};
    juce::TextButton autoPanPill_{"Auto-Pan (180\xC2\xB0)"};

    // Timing & Wave
    NativeParamToggle syncToggle_;
    NativeRotaryKnob rateKnob_;
    NativeParamCombo divisionCombo_;
    NativeParamCombo waveformCombo_;
    NativeRotaryKnob shapeKnob_;
    NativeRotaryKnob smoothKnob_;

    // Modulation & Output
    NativeRotaryKnob phaseKnob_;
    NativeRotaryKnob amountKnob_;
    NativeRotaryKnob offsetKnob_;
    NativeParamToggle invertToggle_;
    NativeParamToggle bassMonoToggle_;
    NativeRotaryKnob mixKnob_;
    NativeRotaryKnob outputKnob_;

    std::array<float, TremoloAutoPanDevice::kModHistorySize> histL_{};
    std::array<float, TremoloAutoPanDevice::kModHistorySize> histR_{};
};

} // namespace angeldaw
