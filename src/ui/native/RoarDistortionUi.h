#pragma once

#include "../../audio/native/devices/RoarDistortionDevice.h"
#include "NativeVizWidgets.h"

#include <array>
#include <memory>
#include <juce_gui_basics/juce_gui_basics.h>

namespace angeldaw {

/**
 * Full Pop-Out View for RoarDistortionDevice:
 * - Top bar: Routing topology selector, Oversampling selector, Auto-Gain toggle
 * - 3 Shaper Stage cards with live waveshaper transfer curves
 * - Feedback Loop card, Post Tone card, and Output/Scope card
 */
class RoarDistortionPopOutView : public juce::Component,
                                   private juce::Timer {
public:
    explicit RoarDistortionPopOutView(std::shared_ptr<NativeDeviceBase> device);
    ~RoarDistortionPopOutView() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    class TransferCurveCanvas;
    void timerCallback() override;

    struct StageCardUi {
        std::unique_ptr<TransferCurveCanvas> curve;
        std::unique_ptr<NativeParamCombo> shape;
        std::unique_ptr<NativeRotaryKnob> drive;
        std::unique_ptr<NativeRotaryKnob> bias;
        std::unique_ptr<NativeRotaryKnob> amount;
    };

    std::shared_ptr<NativeDeviceBase> device_;
    RoarDistortionDevice* roarDevice_ = nullptr;

    // Top bar
    std::unique_ptr<NativeParamCombo> routingCombo_;
    std::unique_ptr<NativeParamCombo> oversamplingCombo_;
    std::unique_ptr<NativeParamToggle> autoGainToggle_;

    // 3 Shaper Stages
    std::array<StageCardUi, RoarDistortionDevice::kNumStages> stageCards_{};

    // Feedback Loop Card
    std::unique_ptr<NativeRotaryKnob> fbTimeKnob_;
    std::unique_ptr<NativeRotaryKnob> fbAmountKnob_;
    std::unique_ptr<NativeRotaryKnob> fbLpKnob_;
    std::unique_ptr<NativeRotaryKnob> fbHpKnob_;
    std::unique_ptr<NativeParamToggle> fbInvertToggle_;

    // Post Tone Card
    std::unique_ptr<NativeRotaryKnob> postLcKnob_;
    std::unique_ptr<NativeRotaryKnob> postHcKnob_;
    std::unique_ptr<NativeRotaryKnob> postTiltKnob_;

    // Output Card
    std::unique_ptr<NativeRotaryKnob> mixKnob_;
    std::unique_ptr<NativeRotaryKnob> outputKnob_;
    NativeOscilloscope scope_{juce::Colour(0xffE09F3E)};
};

/**
 * Compact 175px-card strip visualizer for RoarDistortionDevice:
 * Live post-distortion oscilloscope waveform.
 */
class RoarDistortionStripViz : public juce::Component {
public:
    explicit RoarDistortionStripViz(NativeDeviceBase& device);
    ~RoarDistortionStripViz() override = default;

    void paint(juce::Graphics& g) override;

private:
    NativeDeviceBase& device_;
    NativeOscilloscope scope_{juce::Colour(0xffE09F3E)};
    std::array<float, 256> sampleBuf_{};
};

} // namespace angeldaw
