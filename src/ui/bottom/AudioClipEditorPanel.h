#pragma once

#include "../../audio/AudioCache.h"
#include "../../model/ProjectModel.h"
#include "../theme/AngelIcons.h"
#include "ClipTuningCanvas.h"

#include <functional>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>
#include <juce_gui_basics/juce_gui_basics.h>

namespace angeldaw {

class AudioClipEditorPanel : public juce::Component {
public:
    explicit AudioClipEditorPanel(ProjectModel& project, AudioClipCache* audioCache = nullptr);

    void setTargetClips(const std::vector<std::string>& clipIds);
    void setPlayheadBeat(double projectBeat);
    void setCursorBeat(double clipRelativeBeat);

    void paint(juce::Graphics& g) override;
    void resized() override;

    // Waveform, beat ruler, segment, and warp marker interactions
    void mouseDoubleClick(const juce::MouseEvent& e) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    void mouseMove(const juce::MouseEvent& e) override;
    void mouseExit(const juce::MouseEvent& e) override;
    bool keyPressed(const juce::KeyPress& key) override;

    std::function<void()> onPopOutRequested;
    std::function<void()> onClipMutated;
    std::function<void(const std::string& actionName)> onBeforeClipEdit;
    std::function<void(const std::string& actionName)> onAfterClipEdit;
    std::function<void(const AudioClip& clip,
                       const std::vector<std::pair<std::string, std::shared_ptr<juce::AudioBuffer<float>>>>& slices,
                       double sampleRate,
                       const std::vector<double>& sliceBeats,
                       const std::vector<double>& sliceLengths)> onSliceToDrumRack;

private:
    juce::Rectangle<int> getWaveformBounds() const;
    juce::Rectangle<int> getRulerBounds() const;
    juce::Rectangle<int> getWaveformBodyBounds() const;

    AudioClip* getPrimaryClip();
    const AudioClip* getPrimaryClip() const;
    double xToBeat(int x, const juce::Rectangle<int>& area, double totalBeats) const;
    int beatToX(double beat, const juce::Rectangle<int>& area, double totalBeats) const;
    double snapBeat(double beat, bool bypassSnap) const;
    int findSegmentIndexAtBeat(const AudioClip& clip, double beat) const;

    void updateDetectedBpmLabel(const AudioClip* c);
    void updateSegmentControls();
    void applyBpmOverride(double newBpm, bool recordUndo = true);
    void redetectBpm();
    void redetectKey();
    void applySegmentPatch(const AudioClip& clip, const std::string& actionName);
    void applyWarpMarkersPatch(const AudioClip& clip, const std::string& actionName);
public:
    void setActiveTab(bool tuningTab);
    void syncTuningCanvasFromClip();
private:
    void runBackgroundVocalAnalysis();

    // Segment actions
    void splitAtBeat(double clipRelativeBeat);
    void splitAtPlayheadOrCursor();
    void splitAtTransientsOrMarkers();
    void reverseSelectedSegments();
    void toggleMuteSelectedSegments();
    void deleteSelectedSegments();
    void duplicateSelectedSegments();
    void sliceToDrumRack();
    void showWaveformContextMenu(juce::Point<int> screenPos);

    ProjectModel& project_;
    AudioClipCache* audioCache_ = nullptr;
    std::vector<std::string> targetClipIds_;
    EditScope editScope_ = EditScope::InstanceOnly;

    int draggingMarkerIdx_ = -1;
    bool isDraggingRange_ = false;
    double dragRangeAnchorBeat_ = 0.0;
    double selRangeStartBeat_ = -1.0;
    double selRangeEndBeat_ = -1.0;

    double cursorBeat_ = 0.0;
    double playheadBeat_ = -1.0;
    bool knifeMode_ = false;
    bool rippleDelete_ = false;
    double hoverKnifeBeat_ = -1.0;
    std::set<size_t> selectedSegments_;

    // Top bar
    juce::TextButton warpTabBtn_{"WARP / CHOP"};
    juce::TextButton tuningTabBtn_{"TUNING"};
    bool tuningTabActive_ = false;
    juce::Label titleLabel_;

    // Tuning toolbar & canvas
    juce::TextButton tuneEnableBtn_{"Enable Tuning"};
    juce::TextButton tuneAnalyzeBtn_{"Re-Analyze"};
    juce::TextButton tuneScaleSnapBtn_{"Scale Snap"};
    juce::Slider tuneCenterSlider_;
    juce::Slider tuneDriftSlider_;
    std::array<juce::TextButton, 6> tuneToolBtns_; // Pitch, Vibrato, Drift, Formant, Gain, Split
    juce::TextButton tuneResetBtn_{"Reset Sel"};
    std::unique_ptr<ClipTuningCanvas> tuningCanvas_;
    IconButton knifeBtn_{"Knife", AngelIcons::IconId::Chop};
    juce::TextButton splitCursorBtn_{"Split"};
    juce::TextButton splitTransientsBtn_{"Transients"};
    IconButton reverseSegBtn_{"Reverse", AngelIcons::IconId::Reverse};
    IconButton muteSegBtn_{"Mute", AngelIcons::IconId::Mute};
    juce::TextButton dupSegBtn_{"Dup"};
    IconButton delSegBtn_{"Delete", AngelIcons::IconId::Trash};
    juce::TextButton rippleBtn_{"Ripple"};
    IconButton sliceToDrumRackBtn_{"SliceDrum", AngelIcons::IconId::Slice};
    juce::TextButton scopeBtn_{"Instance"};
    juce::TextButton popOutBtn_{juce::String::fromUTF8("\xe2\x86\x97")};

    // Left sidebar: clip controls
    juce::Label pitchLabel_;
    juce::Slider pitchSlider_;
    juce::Label detectedBpmLabel_;
    juce::TextButton detectBpmBtn_{"Detect BPM"};
    juce::Label bpmLabel_;
    juce::Slider bpmSlider_;
    juce::TextButton halfBpmBtn_{"/2"};
    juce::TextButton doubleBpmBtn_{"2x"};
    juce::TextButton warpToggleBtn_{"Warp"};
    juce::ComboBox warpModeCombo_;
    juce::ComboBox clipKeyCombo_;
    juce::TextButton detectKeyBtn_{"Detect Key"};
    juce::TextButton scaleAdherenceBtn_{"Scale Adherence"};
    juce::Slider gainSlider_;

    // Left sidebar: per-segment controls
    juce::Label segHeaderLabel_;
    juce::Label segPitchLabel_;
    juce::Slider segPitchSlider_;
    juce::Label segGainLabel_;
    juce::Slider segGainSlider_;

    std::vector<KeySignature> keyOptions_;
};

} // namespace angeldaw
