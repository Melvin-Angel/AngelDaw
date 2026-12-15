#pragma once

#include "../../model/TrackModel.h"

#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>

namespace angeldaw {

class UtilityDeviceView : public juce::Component,
                          public juce::SettableTooltipClient {
public:
    UtilityDeviceView();

    int getPreferredWidth() const noexcept { return current_.collapsed ? 36 : 132; }
    void setParameters(const UtilityParameters& params);
    void setPeakLevels(float left, float right);
    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDoubleClick(const juce::MouseEvent& e) override;

    std::function<void(const UtilityParameters& params)> onParametersChanged;
    std::function<void(bool collapsed)> onCollapseToggled;
    std::function<void()> onFoldAllRequested;
    std::function<void()> onUnfoldAllRequested;

private:
    void notifyChanged();
    void updateStereoKnobMode();

    UtilityParameters current_;
    float peakL_ = 0.0f;
    float peakR_ = 0.0f;
    bool updating_ = false;

    juce::TextButton collapseBtn_{juce::String::fromUTF8("\xe2\x96\xbe")};
    juce::Label titleLabel_;
    juce::ComboBox channelModeCombo_;
    juce::TextButton dcBtn_{"DC"};
    juce::TextButton muteBtn_{"Mute"};

    juce::Slider gainSlider_;
    juce::Label gainLabel_;

    juce::TextButton stereoModeBtn_{"Width"};
    juce::Slider widthSlider_;
    juce::TextButton monoBtn_{"Mono"};

    juce::Slider bassFreqSlider_;
    juce::TextButton bassMonoBtn_{"Bass"};
    juce::TextButton bassListenBtn_{"Lsn"};

    juce::TextButton invLBtn_{juce::String::fromUTF8("\xc3\x98L")};
    juce::TextButton invRBtn_{juce::String::fromUTF8("\xc3\x98R")};
    juce::Slider panSlider_;
    juce::Label panLabel_;
};

} // namespace angeldaw
