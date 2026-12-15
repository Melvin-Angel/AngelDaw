#pragma once

#include "../../audio/native/NativeDeviceBase.h"
#include "NativeVizWidgets.h"

#include <array>
#include <memory>
#include <juce_gui_basics/juce_gui_basics.h>

namespace angeldaw {

/**
 * Compact live decay/IR/filter & ducking visualizer for MultiReverbDevice in FX Chain strip view.
 */
class MultiReverbStripViz : public juce::Component {
public:
    explicit MultiReverbStripViz(NativeDeviceBase& device);
    void paint(juce::Graphics& g) override;

private:
    NativeDeviceBase& device_;
};

/**
 * Full dark-slate Pop-Out UI for MultiReverbDevice:
 * - Mode tabs (ROOM | HALL | PLATE | SHIMMER | CONVOLUTION)
 * - Live decay/IR & filter visualization + drag-and-drop custom IR (.wav/.aiff/.flac)
 * - Space / Convolution IR, Tone/Stereo, Auto-Ducking (with live GR meter), and Output cards
 */
class MultiReverbPopOutView : public juce::Component,
                              public juce::FileDragAndDropTarget,
                              private juce::Timer {
public:
    explicit MultiReverbPopOutView(std::shared_ptr<NativeDeviceBase> device);
    ~MultiReverbPopOutView() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int x, int y) override;

private:
    void timerCallback() override;
    void setModeIndex(int idx);
    void updateModeTabStates();
    void browseAndLoadIr();

    std::shared_ptr<NativeDeviceBase> device_;

    // Mode tabs
    std::array<juce::TextButton, 5> modeTabs_;

    // Live decay/IR/filter display bounds
    juce::Rectangle<int> displayBounds_;
    std::array<float, 128> scopeBuf_{};
    int scopeCount_ = 0;

    // Algorithmic Space & Character controls
    std::unique_ptr<NativeRotaryKnob>  decayKnob_;
    std::unique_ptr<NativeRotaryKnob>  preDelayKnob_;
    std::unique_ptr<NativeRotaryKnob>  sizeKnob_;
    std::unique_ptr<NativeRotaryKnob>  diffusionKnob_;
    std::unique_ptr<NativeRotaryKnob>  modulationKnob_;
    std::unique_ptr<NativeRotaryKnob>  shimmerKnob_;
    std::unique_ptr<NativeParamToggle> freezeToggle_;

    // Convolution controls (shown when mode == Convolution)
    std::unique_ptr<NativeParamCombo>  irPresetCombo_;
    juce::TextButton loadIrBtn_{"Load IR..."};
    std::unique_ptr<NativeParamToggle> irReverseToggle_;
    std::unique_ptr<NativeRotaryKnob>  irTrimKnob_;
    std::unique_ptr<juce::FileChooser> fileChooser_;

    // Tone & Stereo controls
    std::unique_ptr<NativeRotaryKnob>  lowCutKnob_;
    std::unique_ptr<NativeRotaryKnob>  highCutKnob_;
    std::unique_ptr<NativeRotaryKnob>  widthKnob_;

    // Auto-Ducking card
    std::unique_ptr<NativeRotaryKnob>  duckAmtKnob_;
    std::unique_ptr<NativeRotaryKnob>  duckRelKnob_;
    NativeGrMeter duckGrMeter_{Palette::accentAmber};
    juce::Label duckGrLabel_;

    // Output card
    std::unique_ptr<NativeRotaryKnob>  mixKnob_;
    std::unique_ptr<NativeRotaryKnob>  outGainKnob_;

    // Card layout regions
    juce::Rectangle<int> spaceCard_;
    juce::Rectangle<int> toneCard_;
    juce::Rectangle<int> duckCard_;
    juce::Rectangle<int> outputCard_;
};

} // namespace angeldaw
