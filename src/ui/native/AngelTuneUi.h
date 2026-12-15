#pragma once

#include "../../audio/native/devices/AngelTuneDevice.h"
#include "NativeVizWidgets.h"

#include <array>
#include <memory>
#include <juce_gui_basics/juce_gui_basics.h>

namespace angeldaw {

/**
 * Compact Pitch Correction Meter for AngelTune docked FX chain strip.
 */
class AngelTuneStripViz : public juce::Component {
public:
    explicit AngelTuneStripViz(AngelTuneDevice& device);
    void paint(juce::Graphics& g) override;

private:
    AngelTuneDevice& device_;
};

/**
 * Full ~780x460 pop-out editor for AngelTune:
 * - Top bar: Follow Project Key, Key & Scale combos, LOW LATENCY | STANDARD switch + live ms readout
 * - Center: Live scrolling pitch trace (raw grey vs corrected teal) + 12-note interactive scale keyboard
 * - Bottom: TUNING, TIMBRE, and OUTPUT cards
 */
class AngelTunePopOutView : public juce::Component,
                            private juce::Timer {
public:
    explicit AngelTunePopOutView(std::shared_ptr<AngelTuneDevice> device);
    ~AngelTunePopOutView() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    void timerCallback() override;
    static juce::String midiToNoteStr(float midi);

    std::shared_ptr<AngelTuneDevice> device_;

    // Top bar
    NativeParamToggle followKeyToggle_;
    NativeParamCombo keyCombo_;
    NativeParamCombo scaleCombo_;
    juce::TextButton lowLatBtn_{ "LOW LATENCY" };
    juce::TextButton stdQualBtn_{ "STANDARD" };
    juce::Label latencyLabel_;

    // 12-note scale mask toggles
    std::array<std::unique_ptr<NativeParamToggle>, 12> noteButtons_;

    // Bottom cards
    NativeRotaryKnob retuneKnob_;
    NativeRotaryKnob flexKnob_;
    NativeRotaryKnob humanizeKnob_;
    NativeRotaryKnob smoothKnob_;

    NativeRotaryKnob formantKnob_;
    NativeParamToggle preserveFormantsToggle_;
    NativeParamCombo octaveCombo_;
    NativeRotaryKnob transposeKnob_;

    NativeRotaryKnob detuneKnob_;
    NativeRotaryKnob mixKnob_;
    NativeRotaryKnob gainKnob_;

    juce::Rectangle<int> traceBounds_;
    std::array<AngelTuneDevice::PitchTraceSample, AngelTuneDevice::kTraceSize> traceCache_{};
};

} // namespace angeldaw
