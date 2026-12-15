#pragma once

#include "../../audio/native/devices/DrumBussDevice.h"
#include "NativeVizWidgets.h"

#include <memory>
#include <juce_gui_basics/juce_gui_basics.h>

namespace angeldaw {

/**
 * 4-card Drum Buss Pop-Out UI:
 * - DRIVE (Drive, Type, Crunch, Damp)
 * - TRANSIENTS (Transients, Attack, Sustain)
 * - BOOM (Boom Level, Decay, Freq, Lock to Key, Octave + live Key/Hz badge)
 * - OUTPUT (Mix, Output + live stereo level & transient GR meter)
 */
class DrumBussPopOutView : public juce::Component,
                           private juce::Timer {
public:
    explicit DrumBussPopOutView(std::shared_ptr<DrumBussDevice> device);
    ~DrumBussPopOutView() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    void timerCallback() override;

    std::shared_ptr<DrumBussDevice> device_;

    // DRIVE card
    NativeRotaryKnob driveKnob_;
    NativeParamCombo driveTypeCombo_;
    NativeRotaryKnob crunchKnob_;
    NativeRotaryKnob dampKnob_;

    // TRANSIENTS card
    NativeRotaryKnob transientsKnob_;
    NativeRotaryKnob attackKnob_;
    NativeRotaryKnob sustainKnob_;

    // BOOM card
    NativeRotaryKnob boomLevelKnob_;
    NativeRotaryKnob boomDecayKnob_;
    NativeRotaryKnob boomFreqKnob_;
    NativeParamToggle keyLockToggle_;
    NativeParamCombo boomOctaveCombo_;
    juce::Label boomBadgeLabel_;

    // OUTPUT card
    NativeRotaryKnob mixKnob_;
    NativeRotaryKnob outputKnob_;
    NativeGrMeter grMeter_{Palette::accentAmber};

    float dispOutL_ = 0.0f;
    float dispOutR_ = 0.0f;
    juce::Rectangle<float> outMeterBounds_;
};

/**
 * Compact mini level + GR meter for NativeDeviceStripView (42 px tall).
 */
class DrumBussStripViz : public juce::Component {
public:
    explicit DrumBussStripViz(DrumBussDevice& device);
    void paint(juce::Graphics& g) override;

private:
    DrumBussDevice& device_;
    float dispL_ = 0.0f;
    float dispR_ = 0.0f;
    float dispGr_ = 0.0f;
};

} // namespace angeldaw
