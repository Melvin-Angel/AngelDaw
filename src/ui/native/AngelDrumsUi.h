#pragma once

#include "../../audio/native/devices/AngelDrumsDevice.h"
#include "NativeVizWidgets.h"

#include <array>
#include <memory>
#include <vector>
#include <juce_gui_basics/juce_gui_basics.h>

namespace angeldaw {

class AngelDrumsStripViz : public juce::Component {
public:
    explicit AngelDrumsStripViz(AngelDrumsDevice& device);
    void paint(juce::Graphics& g) override;

private:
    AngelDrumsDevice& device_;
};

class AngelDrumsPopOutView : public juce::Component,
                              private juce::Timer,
                              private juce::ListBoxModel {
public:
    explicit AngelDrumsPopOutView(std::shared_ptr<AngelDrumsDevice> device);
    ~AngelDrumsPopOutView() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    void timerCallback() override;
    void rebuildFilteredPresets();
    void selectPresetByGlobalIndex(int idx);
    void stepPreset(int delta);

    int getNumRows() override;
    void paintListBoxItem(int rowNumber, juce::Graphics& g, int width, int height, bool rowIsSelected) override;
    void listBoxItemClicked(int row, const juce::MouseEvent&) override;

    std::shared_ptr<AngelDrumsDevice> device_;
    int modelFilter_ = -1; // -1 = All
    std::vector<int> filteredIndices_;

    std::array<juce::TextButton, 8> modelTabs_;
    juce::TextButton prevPresetBtn_{ "<" };
    juce::TextButton nextPresetBtn_{ ">" };
    juce::Label activePresetLabel_;
    juce::TextButton auditionBtn_{ "Audition" };
    juce::TextButton mutateBtn_{ "Mutate" };

    juce::ListBox presetList_;

    std::unique_ptr<NativeRotaryKnob> tuneKnob_, decayKnob_, punchKnob_, toneKnob_, gritKnob_, gainKnob_;
    std::array<juce::TextButton, 3> charPills_;
    std::array<juce::TextButton, 3> gritModePills_;

    juce::Rectangle<int> scopeBounds_;
    std::array<float, 256> scopeCache_{};
};

} // namespace angeldaw
