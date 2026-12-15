#pragma once

#include "../../audio/native/samplers/SampleAsset.h"

#include <array>
#include <functional>
#include <memory>
#include <vector>
#include <juce_gui_basics/juce_gui_basics.h>

namespace angeldaw {

/**
 * Reusable dark-slate interactive waveform editor for QuickSampler, MultiSampler, and DrumRack:
 * - Renders pre-computed min/max peak cache (60 fps safe)
 * - Dimmed trim regions outside Start/End, shaded Loop bracket, draggable Start/End/Loop/Slice flags
 * - Live teal/amber voice playhead lines
 * - Audio file drag-and-drop (.wav, .aiff, .flac, .ogg, .mp3)
 */
class WaveformEditorWidget : public juce::Component,
                             public juce::FileDragAndDropTarget,
                             public juce::DragAndDropTarget {
public:
    WaveformEditorWidget();
    ~WaveformEditorWidget() override = default;

    void setSampleAsset(std::shared_ptr<const SampleAsset> asset);
    void setStartEndNorm(float startNorm, float endNorm);
    void setLoopRangeNorm(bool enabled, float loopStartNorm, float loopEndNorm);
    void setSliceMode(bool enabled);
    void setSliceMarkersNorm(const std::vector<float>& slices);
    void setPlayheads(const std::array<float, 8>& playheads);
    void setSnapToZeroCrossing(bool snap) noexcept { snapZero_ = snap; }

    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    void mouseDoubleClick(const juce::MouseEvent& e) override;

    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int x, int y) override;
    bool isInterestedInDragSource(const SourceDetails& details) override;
    void itemDropped(const SourceDetails& details) override;

    std::function<void(const juce::File& file)> onFileDropped;
    std::function<void(float startNorm, float endNorm)> onStartEndChanged;
    std::function<void(float loopStartNorm, float loopEndNorm)> onLoopRangeChanged;
    std::function<void(int sliceIndex, float newNorm)> onSliceMoved;
    std::function<void(float norm)> onSliceToggledAt;

private:
    enum class DragTarget { None = 0, Start, End, LoopStart, LoopEnd, Slice };

    float xToNorm(int x) const noexcept;
    int normToX(float norm) const noexcept;
    float snapNormIfNeeded(float norm) const noexcept;

    std::shared_ptr<const SampleAsset> asset_;
    float startNorm_ = 0.0f;
    float endNorm_ = 1.0f;
    bool loopEnabled_ = false;
    float loopStartNorm_ = 0.0f;
    float loopEndNorm_ = 1.0f;
    bool sliceMode_ = false;
    bool snapZero_ = true;
    std::vector<float> sliceMarkers_;
    std::array<float, 8> playheads_{ { -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f } };

    DragTarget dragTarget_ = DragTarget::None;
    int dragSliceIndex_ = -1;
};

} // namespace angeldaw
