#pragma once

#include "../../model/ClipModel.h"
#include "../../model/ProjectModel.h"

#include <functional>
#include <set>
#include <string>
#include <vector>
#include <juce_gui_basics/juce_gui_basics.h>

namespace angeldaw {

/**
 * Melodyne-style interactive vocal note-blob editor for AudioClipEditorPanel's TUNING tab.
 */
class ClipTuningCanvas : public juce::Component {
public:
    enum class Tool : int {
        Pitch = 0,
        Vibrato,
        Drift,
        Formant,
        Gain,
        Split
    };

    explicit ClipTuningCanvas(ProjectModel& project);

    void setClipData(const AudioClip* clip,
                     std::shared_ptr<const juce::AudioBuffer<float>> rawBuffer,
                     double sampleRate);
    void setTool(Tool t) noexcept { tool_ = t; repaint(); }
    Tool getTool() const noexcept { return tool_; }
    void setScaleSnap(bool snap) noexcept { scaleSnap_ = snap; repaint(); }
    bool isScaleSnap() const noexcept { return scaleSnap_; }
    void setPlayheadBeat(double beat);
    void setAnalyzing(bool analyzing, double progress = 0.0);

    void resetSelectedBlobs();

    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    void mouseDoubleClick(const juce::MouseEvent& e) override;

    std::function<void(const std::string& actionName)> onBeforeEdit;
    std::function<void(const std::vector<VocalNoteBlob>& updatedBlobs, const std::string& actionName)> onBlobsCommitted;

private:
    enum class DragMode { None = 0, Marquee, PitchOrTool, LeftEdge, RightEdge };

    static constexpr int kPianoWidth = 42;
    static constexpr int kMinMidi = 36; // C2
    static constexpr int kMaxMidi = 84; // C6

    juce::Rectangle<float> getBlobRect(const VocalNoteBlob& b) const noexcept;
    float midiToY(float midi) const noexcept;
    float yToMidi(float y) const noexcept;
    double sampleToX(int64_t sample) const noexcept;
    int64_t xToSample(float x) const noexcept;
    static juce::String midiNoteLabel(float midi);

    ProjectModel& project_;
    std::vector<VocalNoteBlob> blobs_;
    std::shared_ptr<const juce::AudioBuffer<float>> rawBuffer_;
    double sampleRate_ = 44100.0;
    int64_t totalSamples_ = 1;
    double clipLengthBeats_ = 4.0;
    double playheadBeat_ = -1.0;

    Tool tool_ = Tool::Pitch;
    bool scaleSnap_ = true;
    bool analyzing_ = false;
    double analyzeProgress_ = 0.0;

    std::set<std::string> selectedIds_;
    DragMode dragMode_ = DragMode::None;
    juce::Point<int> dragStart_;
    juce::Point<int> dragCurrent_;
    std::vector<VocalNoteBlob> dragStartBlobs_;
    std::string activeBlobId_;
    bool undoCaptured_ = false;
};

} // namespace angeldaw
