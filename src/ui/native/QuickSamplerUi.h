#pragma once

#include "../../audio/native/devices/QuickSamplerDevice.h"
#include "NativeVizWidgets.h"
#include "WaveformEditorWidget.h"

#include <array>
#include <memory>
#include <vector>
#include <juce_gui_basics/juce_gui_basics.h>

namespace angeldaw {

/**
 * Compact mini waveform + live playhead + mode badge for docked FX chain strip.
 */
class QuickSamplerStripViz : public juce::Component {
public:
    explicit QuickSamplerStripViz(QuickSamplerDevice& device);
    void paint(juce::Graphics& g) override;

private:
    QuickSamplerDevice& device_;
};

/**
 * Full ~820x500 pop-out editor for QuickSampler:
 * - Top bar: CLASSIC | 1-SHOT | SLICE mode tabs, Load..., Auto Root, Reverse, Normalize, Slice to Drum Rack
 * - WaveformEditorWidget with draggable markers & live playheads
 * - 16-pad clickable audition strip in SLICE mode (C1..D#2, MIDI 36..51)
 * - Lower tabbed rack: SAMPLE / AMP | FILTER / ENV | LFO / MOD | SLICE
 */
class QuickSamplerPopOutView : public juce::Component,
                               private juce::Timer {
public:
    explicit QuickSamplerPopOutView(std::shared_ptr<QuickSamplerDevice> device);
    ~QuickSamplerPopOutView() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    enum class RackTab : int {
        SampleAmp = 0,
        FilterEnv = 1,
        LfoMod    = 2,
        Slice     = 3
    };

    class SlicePadStrip : public juce::Component {
    public:
        explicit SlicePadStrip(QuickSamplerDevice& device);
        void setActiveSliceCount(int count);
        void paint(juce::Graphics& g) override;
        void mouseDown(const juce::MouseEvent& e) override;
        void mouseUp(const juce::MouseEvent& e) override;

    private:
        int padIndexAt(juce::Point<int> pos) const noexcept;

        QuickSamplerDevice& device_;
        int sliceCount_ = 16;
        int pressedPad_ = -1;
    };

    void timerCallback() override;
    void setActiveRackTab(RackTab tab);
    void updateModeVisibility();
    void updateWaveformFromDevice();
    void openLoadFileChooser();

    std::shared_ptr<QuickSamplerDevice> device_;
    uint64_t lastAssetVersion_ = 0;
    int lastMode_ = -1;
    RackTab activeTab_ = RackTab::SampleAmp;

    // Top bar
    std::array<juce::TextButton, 3> modeButtons_;
    juce::Label sampleInfoLabel_;
    juce::TextButton loadBtn_{ "Load..." };
    juce::TextButton autoRootBtn_{ "Auto Root" };
    NativeParamToggle reverseToggle_;
    juce::TextButton normalizeBtn_{ "Normalize" };
    juce::TextButton sliceToRackBtn_{ "Slice to Drum Rack" };

    // Waveform & 16-pad audition strip
    WaveformEditorWidget waveform_;
    SlicePadStrip slicePadStrip_;

    // Lower rack tabs
    std::array<juce::TextButton, 4> rackTabButtons_;

    // Tab 0: SAMPLE / AMP
    NativeRotaryKnob gainKnob_;
    NativeRotaryKnob panKnob_;
    NativeRotaryKnob rootKeyKnob_;
    NativeRotaryKnob transposeKnob_;
    NativeRotaryKnob detuneKnob_;
    NativeRotaryKnob glideKnob_;
    NativeRotaryKnob polyphonyKnob_;
    NativeParamToggle monoLegatoToggle_;
    NativeParamCombo loopModeCombo_;
    NativeRotaryKnob loopXfadeKnob_;
    NativeRotaryKnob ampAttackKnob_;
    NativeRotaryKnob ampDecayKnob_;
    NativeRotaryKnob ampSustainKnob_;
    NativeRotaryKnob ampReleaseKnob_;

    // 1-Shot specific controls on Tab 0
    NativeParamToggle oneshotGateToggle_;
    NativeParamToggle oneshotChokeToggle_;
    NativeRotaryKnob fadeInKnob_;
    NativeRotaryKnob fadeOutKnob_;
    NativeRotaryKnob pitchEnvAmtKnob_;
    NativeRotaryKnob pitchEnvDecayKnob_;

    // Tab 1: FILTER / ENV
    NativeParamToggle filterEnabledToggle_;
    NativeParamCombo filterTypeCombo_;
    NativeRotaryKnob cutoffKnob_;
    NativeRotaryKnob resKnob_;
    NativeRotaryKnob driveKnob_;
    NativeRotaryKnob keyTrackKnob_;
    NativeRotaryKnob filtAttackKnob_;
    NativeRotaryKnob filtDecayKnob_;
    NativeRotaryKnob filtSustainKnob_;
    NativeRotaryKnob filtReleaseKnob_;
    NativeRotaryKnob filtEnvAmtKnob_;

    // Tab 2: LFO / MOD
    NativeParamCombo lfoTargetCombo_;
    NativeParamCombo lfoShapeCombo_;
    NativeParamToggle lfoSyncToggle_;
    NativeRotaryKnob lfoRateKnob_;
    NativeParamCombo lfoSyncRateCombo_;
    NativeRotaryKnob lfoDepthKnob_;
    NativeRotaryKnob velToVolKnob_;
    NativeRotaryKnob velToFilterKnob_;

    // Tab 3: SLICE
    NativeParamCombo sliceMethodCombo_;
    NativeRotaryKnob sliceSensitivityKnob_;
    NativeRotaryKnob sliceCountKnob_;
    NativeParamCombo slicePlayModeCombo_;
    juce::TextButton resliceBtn_{ "Re-Slice" };
    juce::TextButton sliceTabToRackBtn_{ "Slice to Drum Rack" };

    std::unique_ptr<juce::FileChooser> fileChooser_;
};

} // namespace angeldaw
