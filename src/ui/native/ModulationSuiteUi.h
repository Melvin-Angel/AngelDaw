#pragma once

#include "../../audio/native/devices/ModulationSuiteDevice.h"
#include "NativeVizWidgets.h"

#include <memory>
#include <juce_gui_basics/juce_gui_basics.h>

namespace angeldaw {

/**
 * Compact live comb / voice / notch visualizer for the docked FX strip.
 */
class ModulationSuiteStripViz final : public juce::Component {
public:
    explicit ModulationSuiteStripViz(ModulationSuiteDevice& device);
    void paint(juce::Graphics& g) override;

private:
    ModulationSuiteDevice& device_;
};

/**
 * Pop-out UI for Modulation Suite:
 * - Mode tabs: CHORUS | FLANGER | PHASER
 * - Live comb / voice / all-pass notch visualizer
 * - Shared LFO, Feedback, HP Wet, Mix, Output + dynamic mode-specific controls
 */
class ModulationSuitePopOutView final : public juce::Component,
                                       private juce::Timer {
public:
    explicit ModulationSuitePopOutView(std::shared_ptr<ModulationSuiteDevice> device);
    ~ModulationSuitePopOutView() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    void timerCallback() override;
    void selectMode(int modeIdx);

    std::shared_ptr<ModulationSuiteDevice> device_;

    // Mode tabs
    juce::TextButton chorusTab_{"CHORUS"};
    juce::TextButton flangerTab_{"FLANGER"};
    juce::TextButton phaserTab_{"PHASER"};

    // Shared controls
    NativeParamToggle syncToggle_;
    NativeRotaryKnob rateKnob_;
    NativeParamCombo divisionCombo_;
    NativeRotaryKnob depthKnob_;
    NativeRotaryKnob feedbackKnob_;
    NativeRotaryKnob hpWetKnob_;
    NativeRotaryKnob mixKnob_;
    NativeRotaryKnob outputKnob_;

    // Chorus controls
    NativeParamCombo chorusVoicesCombo_;
    NativeRotaryKnob chorusDelayKnob_;
    NativeRotaryKnob widthKnob_;
    NativeRotaryKnob warmthKnob_;

    // Flanger controls
    NativeRotaryKnob flangerDelayKnob_;
    NativeParamToggle throughZeroToggle_;
    NativeRotaryKnob dampKnob_;

    // Phaser controls
    NativeParamCombo phaserStagesCombo_;
    NativeRotaryKnob centerFreqKnob_;
    NativeRotaryKnob rangeKnob_;

    // Shared by Flanger & Phaser
    NativeRotaryKnob stereoPhaseKnob_;

    ModulationSuiteDevice::UiTelemetry telemetry_{};
};

} // namespace angeldaw
