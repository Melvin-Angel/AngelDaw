#pragma once

#include "../../audio/native/devices/AngelSynthDevice.h"
#include "NativeVizWidgets.h"

#include <array>
#include <memory>
#include <vector>
#include <juce_gui_basics/juce_gui_basics.h>

namespace angeldaw {

/**
 * Compact live waveform/scope visualizer for AngelSynth docked FX chain strip.
 */
class AngelSynthStripViz : public juce::Component {
public:
    explicit AngelSynthStripViz(AngelSynthDevice& device);
    void paint(juce::Graphics& g) override;

private:
    AngelSynthDevice& device_;
};

/**
 * Preset-first ~840x520 pop-out editor for AngelSynth:
 * - Top bar: PERFORM | EDIT toggle, < Prev / Next > preset stepper, Mutate, Mono toggle, Gain
 * - PERFORM View (default): Tag-filtered preset browser (Genre & Category pills, Search, List)
 *   + Live Waveform Visualizer + 6 large Perform Macro Dials
 * - EDIT View: 4-card layout (OSC A & B / FM, FILTER & ENVELOPES, LFO & UNISON, INTERNAL FX)
 */
class AngelSynthPopOutView : public juce::Component,
                              private juce::Timer,
                              private juce::ListBoxModel {
public:
    explicit AngelSynthPopOutView(std::shared_ptr<AngelSynthDevice> device);
    ~AngelSynthPopOutView() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    enum class ViewMode { Perform = 0, Edit = 1 };

    void timerCallback() override;
    void setViewMode(ViewMode mode);
    void rebuildFilteredPresets();
    void selectPresetByGlobalIndex(int idx);
    void stepPreset(int delta);

    // ListBoxModel overrides
    int getNumRows() override;
    void paintListBoxItem(int rowNumber, juce::Graphics& g, int width, int height, bool rowIsSelected) override;
    void listBoxItemClicked(int row, const juce::MouseEvent&) override;

    std::shared_ptr<AngelSynthDevice> device_;
    ViewMode viewMode_ = ViewMode::Perform;

    // Top bar
    juce::TextButton performTabBtn_{ "PERFORM" };
    juce::TextButton editTabBtn_{ "EDIT" };
    juce::TextButton prevPresetBtn_{ "<" };
    juce::TextButton nextPresetBtn_{ ">" };
    juce::Label activePresetLabel_;
    juce::TextButton mutateBtn_{ "Mutate" };
    juce::TextButton inspireBtn_{ "Inspire" };
    NativeParamToggle monoToggle_;
    NativeRotaryKnob masterGainKnob_;

    // PERFORM View: Left browser
    std::array<juce::TextButton, 4> genrePills_; // All, Afrobeats, R&B, Trap
    std::array<juce::TextButton, 6> catPills_;   // All, Keys, Pads, Plucks, Leads, Strings
    juce::TextEditor searchBox_;
    juce::ListBox presetList_;
    juce::Label presetDescLabel_;

    SynthGenre activeGenre_ = SynthGenre::All;
    SynthCategory activeCategory_ = SynthCategory::All;
    std::vector<int> filteredIndices_;

    // PERFORM View: Right macros
    std::array<std::unique_ptr<NativeRotaryKnob>, 6> macroKnobs_;

    // EDIT View: 4-card controls
    std::unique_ptr<NativeParamCombo> oscACombo_, oscBCombo_, fmRatioCombo_, texModeCombo_, fltTypeCombo_, lfoTargetCombo_, lfoShapeCombo_;
    std::unique_ptr<NativeParamCombo> osc1WarpModeCombo_, osc2ModeCombo_;
    std::unique_ptr<NativeParamToggle> osc4BypassToggle_;
    std::unique_ptr<NativeRotaryKnob> morphKnob_, oscBSemiKnob_, oscBDetuneKnob_, unisonKnob_, detuneKnob_, spreadKnob_, fmDepthKnob_, fmDecayKnob_, pitchEnvStKnob_, pitchEnvMsKnob_, subKnob_, texLvlKnob_;
    std::unique_ptr<NativeRotaryKnob> osc1WarpAmtKnob_, osc2LevelKnob_, osc3LevelKnob_, osc3DecayKnob_, osc4LevelKnob_;
    std::unique_ptr<NativeRotaryKnob> cutoffKnob_, resKnob_, fltEnvKnob_, fltKeyTrackKnob_;
    std::unique_ptr<NativeRotaryKnob> ampAtkKnob_, ampDecKnob_, ampSusKnob_, ampRelKnob_;
    std::unique_ptr<NativeRotaryKnob> fltAtkKnob_, fltDecKnob_, fltSusKnob_, fltRelKnob_;
    std::unique_ptr<NativeRotaryKnob> lfoRateKnob_, lfoDepthKnob_, glideKnob_;
    std::unique_ptr<NativeRotaryKnob> chorusKnob_, delayKnob_, reverbKnob_, warmthKnob_, phaserKnob_, lofiKnob_;

    std::vector<juce::Component*> performComponents_;
    std::vector<juce::Component*> editComponents_;

    juce::Rectangle<int> scopeBounds_;
    std::array<float, 256> scopeCache_{};
};

} // namespace angeldaw
