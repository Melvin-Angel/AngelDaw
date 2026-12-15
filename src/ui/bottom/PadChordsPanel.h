#pragma once

#include "../../model/TrackModel.h"
#include <array>
#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>

namespace angeldaw {

class PadChordsPanel final : public juce::Component, private juce::Timer {
public:
    PadChordsPanel();
    void setConfiguration(const TrackMidiPerformanceConfig& config);
    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent& event) override;
    void mouseUp(const juce::MouseEvent& event) override;

    std::function<void(const TrackMidiPerformanceConfig&)> onConfigurationChanged;
    std::function<void(int)> onPadTriggered;
    std::function<void(int)> onPadReleased;

private:
    void timerCallback() override;
    void commitConfiguration(const char* undoLabel);

    TrackMidiPerformanceConfig config_;
    juce::ComboBox modeCombo_;
    juce::ComboBox progressionCombo_;
    juce::ComboBox shapeCombo_;
    juce::ComboBox voicingCombo_;
    juce::ToggleButton editToggle_{"Pad Edit"};
    juce::Rectangle<int> gridBounds_;
    int activePad_ = -1;
    int pressedPad_ = -1;
};

} // namespace angeldaw
