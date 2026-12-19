#pragma once

#include "../../audio/native/devices/AngelBassDevice.h"
#include "NativeVizWidgets.h"

#include <array>
#include <memory>
#include <vector>
#include <juce_gui_basics/juce_gui_basics.h>

namespace angeldaw {

/**
 * Compact live low-end oscilloscope + flavor badge for AngelBass docked FX chain strip.
 */
class AngelBassStripViz : public juce::Component {
public:
    explicit AngelBassStripViz(AngelBassDevice& device);
    void paint(juce::Graphics& g) override;

private:
    AngelBassDevice& device_;
};

/**
 * 1-Page ~740x440 pop-out editor for AngelBass:
 * - Top bar: Flavor tabs (808 | LOG DRUM | SUB | REESE), < Prev / Next > preset stepper, Mutate
 * - Left: Compact preset list filtered by Flavor
 * - Right: Live Low-End Oscilloscope & Mono-Safe Sub Indicator + 8 large dials
 */
class AngelBassPopOutView : public juce::Component,
                             private juce::Timer,
                             private juce::ListBoxModel {
public:
    explicit AngelBassPopOutView(std::shared_ptr<AngelBassDevice> device);
    ~AngelBassPopOutView() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    void timerCallback() override;
    void rebuildFilteredPresets();
    void selectPresetByGlobalIndex(int idx);
    void stepPreset(int delta);
    void setFlavorFilter(int flavorIdx); // -1 = All, 0..3 = Flavor

    // ListBoxModel overrides
    int getNumRows() override;
    void paintListBoxItem(int rowNumber, juce::Graphics& g, int width, int height, bool rowIsSelected) override;
    void listBoxItemClicked(int row, const juce::MouseEvent&) override;

    std::shared_ptr<AngelBassDevice> device_;
    int flavorFilter_ = -1;
    std::vector<int> filteredIndices_;

    // Top bar
    std::array<juce::TextButton, 4> flavorTabs_; // 808, LOG DRUM, SUB, REESE
    juce::TextButton prevPresetBtn_{ "<" };
    juce::TextButton nextPresetBtn_{ ">" };
    juce::Label activePresetLabel_;
    juce::TextButton mutateBtn_{ "Mutate" };
    juce::TextButton inspireBtn_{ "Inspire" };

    // Left preset list
    juce::ListBox presetList_;
    juce::Label presetDescLabel_;

    // Right 8 main dials + Sub Octave toggle + Drive/Filter Mode + Compact 4-Osc & Filter strip
    std::unique_ptr<NativeRotaryKnob> punchKnob_, decayKnob_, driveKnob_, toneKnob_;
    std::unique_ptr<NativeRotaryKnob> widthKnob_, glideKnob_, subBoostKnob_, gainKnob_;
    std::unique_ptr<NativeParamToggle> subOctaveToggle_;
    std::unique_ptr<NativeParamCombo> driveModeCombo_, filterModeCombo_;
    std::unique_ptr<NativeRotaryKnob> fltEnvKnob_, filterResKnob_, reeseMotionKnob_, bassChorusKnob_;
    std::unique_ptr<NativeRotaryKnob> osc2LevelKnob_, osc3LevelKnob_, osc4LevelKnob_;

    juce::Rectangle<int> scopeBounds_;
    std::array<float, 256> scopeCache_{};
};

} // namespace angeldaw
