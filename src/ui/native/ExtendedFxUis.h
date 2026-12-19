#pragma once

#include "../../audio/native/NativeDeviceBase.h"
#include "NativeVizWidgets.h"

#include <memory>
#include <vector>
#include <juce_gui_basics/juce_gui_basics.h>

namespace angeldaw {

enum class ExtendedFxVizKind : int {
    DuckShaper = 0,
    DeEsser,
    TransientShaper,
    StereoImager,
    FormantMorph,
    GranularCloud,
    PhaseDisperser,
    TapeColor,
    FreqShifter,
    VocalDoubler,
    SoftClipper,
    LinearPhaseEq,
    ResonanceSuppressor,
    PitchHarmonizer,
    Vocoder,
    SignalScope
};

/**
 * Custom Pop-Out UI with tailored real-time visualizer for the 10 extended FX
 * (plus the 6 new Phase-6 FX devices).
 */
class ExtendedFxPopOutView : public juce::Component, private juce::Timer {
public:
    ExtendedFxPopOutView(std::shared_ptr<NativeDeviceBase> device, ExtendedFxVizKind kind);
    ~ExtendedFxPopOutView() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    void timerCallback() override;
    void paintCustomViz(juce::Graphics& g, juce::Rectangle<float> area);

    std::shared_ptr<NativeDeviceBase> device_;
    ExtendedFxVizKind kind_;
    juce::Rectangle<int> vizRect_;
    float animPhase_ = 0.0f;

    std::vector<std::unique_ptr<NativeRotaryKnob>> knobs_;
    std::vector<std::unique_ptr<NativeParamToggle>> toggles_;
    std::vector<std::unique_ptr<NativeParamCombo>> combos_;
};

/**
 * Compact Strip Visualizer matching the 175 px inline FX slot.
 */
class ExtendedFxStripViz : public juce::Component, private juce::Timer {
public:
    ExtendedFxStripViz(NativeDeviceBase& device, ExtendedFxVizKind kind);
    ~ExtendedFxStripViz() override;

    void paint(juce::Graphics& g) override;

private:
    void timerCallback() override;

    NativeDeviceBase& device_;
    ExtendedFxVizKind kind_;
    float animPhase_ = 0.0f;
};

} // namespace angeldaw
