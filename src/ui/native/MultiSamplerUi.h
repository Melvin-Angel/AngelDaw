#pragma once

#include "../../audio/native/devices/MultiSamplerDevice.h"
#include "NativeVizWidgets.h"
#include "WaveformEditorWidget.h"

#include <memory>
#include <vector>
#include <juce_gui_basics/juce_gui_basics.h>

namespace angeldaw {

/**
 * Compact mini keyzone overview map for NativeDeviceStripView (42 px tall).
 */
class MultiSamplerStripViz : public juce::Component,
                             private juce::Timer {
public:
    explicit MultiSamplerStripViz(MultiSamplerDevice& device);
    ~MultiSamplerStripViz() override;

    void paint(juce::Graphics& g) override;

private:
    void timerCallback() override;

    MultiSamplerDevice& device_;
    int lastZoneCount_ = -1;
    int lastTriggeredId_ = -1;
};

/**
 * Full 920x560 pop-out editor for MultiSamplerDevice:
 * - Top bar: Add Samples, Auto-Map menu, Round-Robin combo, Mono/Poly toggle
 * - Interactive 2D Keyzone & Velocity Mapping Editor (X = piano keyboard, Y = velocity 1..127)
 * - Selected zone WaveformEditorWidget + Zone Inspector
 * - Global bottom rack: AMP / FILTER | LFO / MOD | VOICE / GLIDE
 */
class MultiSamplerPopOutView : public juce::Component,
                               private juce::Timer {
public:
    explicit MultiSamplerPopOutView(std::shared_ptr<MultiSamplerDevice> device);
    ~MultiSamplerPopOutView() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    class KeyzoneVelocityEditor : public juce::Component,
                                  public juce::FileDragAndDropTarget {
    public:
        explicit KeyzoneVelocityEditor(MultiSamplerDevice& device);

        void setZones(const std::vector<MultiSamplerDevice::SampleZone>& zones);
        void setSelectedZoneId(int zoneId);
        void setTriggeredZoneId(int zoneId);

        void paint(juce::Graphics& g) override;
        void mouseDown(const juce::MouseEvent& e) override;
        void mouseDrag(const juce::MouseEvent& e) override;
        void mouseUp(const juce::MouseEvent& e) override;
        void mouseDoubleClick(const juce::MouseEvent& e) override;

        bool isInterestedInFileDrag(const juce::StringArray& files) override;
        void filesDropped(const juce::StringArray& files, int x, int y) override;

        std::function<void(int zoneId)> onZoneSelected;

    private:
        enum class DragMode { None = 0, Move, Left, Right, Top, Bottom };

        juce::Rectangle<float> getGridBounds() const noexcept;
        juce::Rectangle<float> getKeyboardBounds() const noexcept;
        juce::Rectangle<float> zoneToRect(const MultiSamplerDevice::SampleZone& z) const noexcept;
        int xToMidiNote(float x) const noexcept;
        int yToVelocity(float y) const noexcept;

        MultiSamplerDevice& device_;
        std::vector<MultiSamplerDevice::SampleZone> zones_;
        int selectedZoneId_ = -1;
        int triggeredZoneId_ = -1;

        DragMode dragMode_ = DragMode::None;
        int dragZoneId_ = -1;
        MultiSamplerDevice::SampleZone dragStartZone_{};
        juce::Point<float> dragStartPos_;
        int auditioningNote_ = -1;
    };

    void timerCallback() override;
    void refreshZonesFromDevice();
    void syncInspectorFromSelectedZone();
    void applyInspectorToSelectedZone();
    void openAddSamplesDialog();
    void showAutoMapMenu();

    std::shared_ptr<MultiSamplerDevice> device_;
    std::vector<MultiSamplerDevice::SampleZone> cachedZones_;
    int selectedZoneId_ = -1;
    bool updatingInspector_ = false;
    std::unique_ptr<juce::FileChooser> fileChooser_;

    // Top Bar
    juce::TextButton addSamplesBtn_{ "Add Samples..." };
    juce::TextButton autoMapBtn_{ "Auto-Map" };
    NativeParamCombo rrModeCombo_;
    NativeParamToggle monoToggle_;

    // 2D Keyzone & Velocity Editor
    KeyzoneVelocityEditor keyzoneEditor_;

    // Middle: Waveform + Zone Inspector
    WaveformEditorWidget waveformEditor_;
    juce::Label inspectorTitleLabel_;
    juce::TextButton deleteZoneBtn_{ "Del" };

    juce::Label rootLbl_, lowKeyLbl_, highKeyLbl_, lowVelLbl_, highVelLbl_;
    juce::Label rrLbl_, gainLbl_, panLbl_, tuneLbl_, detuneLbl_;
    juce::Slider rootSlider_, lowKeySlider_, highKeySlider_, lowVelSlider_, highVelSlider_;
    juce::Slider rrSlider_, gainSlider_, panSlider_, tuneSlider_, detuneSlider_;
    juce::ToggleButton loopToggle_{ "Loop" };
    juce::ToggleButton oneShotToggle_{ "One-Shot" };
    juce::ToggleButton reverseToggle_{ "Reverse" };

    // Bottom Rack: AMP / FILTER
    NativeRotaryKnob ampAttackKnob_, ampDecayKnob_, ampSustainKnob_, ampReleaseKnob_;
    NativeParamToggle filterEnableToggle_;
    NativeParamCombo filterTypeCombo_;
    NativeRotaryKnob filterCutoffKnob_, filterResKnob_, filterDriveKnob_, filtEnvAmtKnob_;

    // Bottom Rack: LFO / MOD
    NativeParamCombo lfoShapeCombo_, lfoTargetCombo_;
    NativeParamToggle lfoSyncToggle_;
    NativeParamCombo lfoSyncRateCombo_;
    NativeRotaryKnob lfoRateHzKnob_, lfoDepthKnob_, velToVolKnob_, velToFiltKnob_;

    // Bottom Rack: VOICE / GLIDE
    NativeRotaryKnob maxPolyKnob_, glideMsKnob_, transposeKnob_, detuneKnob_, gainKnob_, panKnob_;
};

} // namespace angeldaw
