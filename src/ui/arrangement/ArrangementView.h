#pragma once

#include "../../app/CommandManager.h"
#include "../../audio/AudioEngine.h"
#include "../../model/ProjectModel.h"
#include "ClipComponent.h"
#include "TrackHeaderComponent.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_gui_basics/juce_gui_basics.h>

namespace angeldaw {

class ArrangementView : public juce::Component,
                        public juce::FileDragAndDropTarget,
                        public juce::DragAndDropTarget,
                        private juce::ScrollBar::Listener,
                        private juce::Timer {
public:
    ArrangementView(ProjectModel& project, AudioEngine& audioEngine);
    ~ArrangementView() override;

    void setSnapBeats(double beats) noexcept { snapBeats_ = std::max(0.0625, beats); }
    double getSnapBeats() const noexcept { return snapBeats_; }
    void setCommandManager(const AngelDawCommandManager* cm) noexcept { commandManager_ = cm; }
    void setRecorderInfo(const RecorderEngine* rec, std::function<double()> getRecordStartBeat) {
        recorder_ = rec;
        getRecordStartBeat_ = std::move(getRecordStartBeat);
    }
    void promoteTakeLane(const std::string& trackId, size_t takeIndex);

    void rebuildFromProject();
    void insertFileAtBeat(const juce::File& file, const std::string& targetTrackId, double dropBeat);
    void insertEmptyMidiClipAt(const std::string& trackId, double startBeat);

    // Track creation, duplication, grouping & Drum Rack
    void addTrackOfType(TrackType type, bool withDrumRack = false);
    void duplicateSelectedTrack();
    void toggleGroupOrUngroupSelection();
    void deleteTrackById(const std::string& trackId);
    void toggleDrumRackOnTrack(const std::string& trackId);

    // Editing, Clipboard, Looping
    void selectAllClips();
    void copySelectedClips();
    void cutSelectedClips();
    void pasteClipsAtBeat(double beat, const std::string& preferredTrackId = "");
    void duplicateSelectedClips();
    void splitSelectedClipsAtBeat(double beat);
    void deleteSelectedElements();
    // Keyboard Delete/Backspace: deletes clips; deletes tracks only when a track was directly clicked and the arrangement has focus.
    void deleteSelectedElementsFromKey();
    void deleteClipById(const std::string& clipId);
    void moveClipToTrackAndBeat(const std::string& clipId, double deltaBeats, int parentY, bool commit);
    void resizeOrStretchClip(const std::string& clipId, double deltaBeats, bool stretchMode, bool commit);
    void trimClipLeftEdge(const std::string& clipId, double deltaBeats, bool commit);
    void slipClipContent(const std::string& clipId, double deltaBeats, bool commit);
    void stretchClipByFactor(const std::string& clipId, double factor);
    void nudgeSelectedClips(double deltaBeats, int deltaTrackSteps);
    void toggleLoopForSelection();
    void consolidateSelectedClips();
    void toggleMuteSelectedClips();
    void reverseSelectedAudioClips();
    void toggleAutomationMode();
    void toggleAutomationLane();
    bool isAutomationMode() const noexcept { return automationMode_; }
    void selectOrAddAutomationLane(const std::string& trackId,
                                   AutomationTargetType targetType,
                                   const std::string& targetSlotId,
                                   int paramIndex,
                                   const std::string& displayName,
                                   float minVal,
                                   float maxVal);
    void toggleFadeHandles();
    bool getShowFadeHandles() const noexcept { return showFadeHandles_; }

    // Ableton Time Commands, Grid, Zoom & Follow
    void insertSilenceAtSelection();
    void cutTimeSelection();
    void deleteTimeSelection();
    void duplicateTimeSelection();
    void cropSelectedClips();
    void narrowGrid();
    void widenGrid();
    void toggleTripletGrid();
    void toggleSnapEnabled();
    void zoomToSelection();
    void zoomBack();
    void setFollowPlayhead(bool follow) noexcept { followPlayhead_ = follow; }
    bool isFollowPlayhead() const noexcept { return followPlayhead_; }

    void paint(juce::Graphics& g) override;
    void paintOverChildren(juce::Graphics& g) override;
    void resized() override;
    void mouseMove(const juce::MouseEvent& e) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDoubleClick(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;
    bool keyPressed(const juce::KeyPress& key) override;

    // OS FileDragAndDropTarget
    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int x, int y) override;

    // Internal JUCE DragAndDropTarget (from RightBrowserPanel)
    bool isInterestedInDragSource(const SourceDetails& dragSourceDetails) override;
    void itemDropped(const SourceDetails& dragSourceDetails) override;

    const std::string& getSelectedTrackId() const noexcept { return selectedTrackId_; }
    const std::vector<std::string>& getSelectedTrackIds() const noexcept { return selectedTrackIds_; }
    const std::vector<std::string>& getSelectedClipIds() const noexcept { return selectedClipIds_; }
    void selectTrackExternal(const std::string& trackId);

    std::function<void(const std::string& trackId)> onTrackSelectionChanged;
    std::function<void(const std::vector<std::string>& clipIds)> onClipSelectionChanged;
    std::function<void(const std::string& clipId, const std::string& trackId, bool isMidi)> onClipDoubleClicked;
    std::function<void()> onProjectMutated;
    std::function<void()> onLoopStateChanged;
    std::function<void(const std::string& actionName)> onBeforeProjectEdit;
    std::function<void(const std::string& actionName)> onAfterProjectEdit;
    std::function<void(const std::string& trackId)> onCopyTrackFxChain;
    std::function<void(const std::string& trackId)> onPasteTrackFxChain;
    std::function<void(const std::string& sourceSlotId, const std::string& targetTrackId, bool copy)> onPluginDroppedOnTrack;
    std::function<void(const std::string& rackName, const std::string& targetTrackId)> onFxRackDroppedOnTrack;
    std::function<void(const std::string& pluginId, const std::string& targetTrackId)> onBrowserPluginDroppedOnTrack;
    std::function<void(const std::string& trackId)> onOpenDrumSequencerForTrack;
    std::function<void(const std::string& trackId)> onFreezeAndFlattenTrack;
    std::function<void(const std::string& clipId, const std::string& trackId)> onBounceMidiClipToAudio;
    std::function<void(const std::string& trackId, double startBeat, double lengthBeats)> onBounceTrackOrGroupToAudio;
    std::function<void(const std::string& clipId)> onCleanAudioClip;
    std::function<void(const std::string& trackId)> onCleanTrackAudio;

private:
    struct ClipClipboard {
        std::vector<AudioClip> audioClips;
        std::vector<MidiClip> midiClips;
        double originBeat = 0.0;
    };

    enum class LoopDragMode { None, MoveBody, ResizeLeft, ResizeRight };
    enum class AutomationLane { Volume = 0, Pan, CustomParam, MasterTempo };
    std::vector<AutomationPoint>* getActiveAutomationPoints(TrackModel* t, float& outMin, float& outMax, float& outDefault, std::string& outLabel);

    void timerCallback() override;
    void scrollBarMoved(juce::ScrollBar* bar, double newRangeStart) override;
    void updateScrollBars();
    void scheduleRebuild();
    void selectClip(const std::string& clipId, const std::string& trackId, bool shiftHeld, bool ctrlHeld);
    void selectTrackInPlace(const std::string& trackId, bool shiftHeld, bool ctrlHeld, bool clearClips, bool armTrackDelete = false);
    double computeContentExtentBeats() const;
    void syncClipSelectionVisuals();
    int getBaseTrackHeightPx(size_t row) const;
    int getTrackHeightPx(size_t row) const;
    int getTrackTopY(size_t row) const;
    int getTotalTracksHeightPx() const;
    int yToVisibleRow(int y) const;
    bool hitTestTakeLane(int x, int y, std::string& outTrackId, size_t& outTakeIdx, bool& outInHeader, bool& outOnSoloBtn) const;
    void showTakeLaneContextMenu(const std::string& trackId, size_t takeIdx, juce::Point<int> screenPos);
    void flattenCompToNewClip(const std::string& trackId);
    double xToBeat(int x) const;
    int beatToX(double b) const;
    void jumpPlayheadToArrangementX(int x, bool bypassSnap);
    double snapBeatValue(double beat) const;
    void getActiveTimeRange(double& outStart, double& outLen) const;
    void insertAutomationShape(const std::string& trackId, int shapeType);

    ProjectModel& project_;
    AudioEngine& audioEngine_;
    const AngelDawCommandManager* commandManager_ = nullptr;

    static constexpr int kHeaderWidth = 264;
    static constexpr int kMinimapHeight = 20;
    static constexpr int kRulerHeight = 30;
    static constexpr int kTrackHeight = 76;
    static constexpr int kTakeLaneHeight = 44;
    static constexpr int kScrollBarSize = 12;

    double pixelsPerBeat_ = 24.0;
    double snapBeats_ = 0.25;
    bool snapEnabled_ = true;
    bool tripletGrid_ = false;
    double scrollXBeats_ = 0.0;
    double scrollYRows_ = 0.0;
    bool followPlayhead_ = false;
    bool showFadeHandles_ = false;

    bool draggingMinimap_ = false;
    bool scrubbingPlayhead_ = false;
    bool dragUndoCaptured_ = false;
    bool draggingMarquee_ = false;
    bool draggingTimeSel_ = false;
    bool swipingComp_ = false;
    std::string swipeTrackId_;
    std::string swipeTakeLaneId_;
    double swipeAnchorBeat_ = 0.0;
    double swipeStartBeat_ = 0.0;
    double swipeEndBeat_ = 0.0;
    bool hasTimeSelection_ = false;
    double timeSelAnchorBeat_ = 0.0;
    double timeSelStartBeat_ = 0.0;
    double timeSelEndBeat_ = 0.0;

    bool automationMode_ = false;
    AutomationLane automationLane_ = AutomationLane::Volume;
    std::string activeCustomLaneId_;
    std::string draggingAutoTrackId_;
    int draggingAutoPointIdx_ = -1;
    int draggingCurveSegmentIdx_ = -1;
    float dragCurveStartTension_ = 0.0f;
    int dragCurveStartY_ = 0;
    std::string hoveredCurveTrackId_;
    int hoveredCurveSegmentIdx_ = -1;
    std::string draggingLocatorId_;
    std::vector<std::pair<double, double>> zoomHistory_;
    juce::Point<int> marqueeStart_;
    juce::Rectangle<int> marqueeRect_;
    std::vector<std::string> marqueeBaseClipIds_;

    LoopDragMode loopDragMode_ = LoopDragMode::None;
    double loopDragAnchorBeat_ = 0.0;
    double loopDragOrigStart_ = 0.0;
    double loopDragOrigLen_ = 16.0;

    struct ClipDragOrigin {
        std::string clipId;
        double startBeat = 0.0;
        double lengthBeats = 0.0;
        double offsetBeats = 0.0;
        double loopLengthBeats = 0.0;
        double sourceBpm = 120.0;
        std::vector<WarpMarker> warpMarkers;
        std::vector<MidiNote> notes;
    };
    std::vector<ClipDragOrigin> clipDragOrigins_;

    ClipClipboard clipboard_;

    std::string selectedTrackId_;
    bool trackDeleteArmed_ = false;
    std::vector<std::string> selectedTrackIds_;
    std::vector<std::string> selectedClipIds_;

    std::vector<std::unique_ptr<TrackHeaderComponent>> headers_;
    std::vector<std::unique_ptr<ClipComponent>> clips_;
    std::vector<std::unique_ptr<juce::TextButton>> takeToggleButtons_;
    std::vector<std::string> visibleTrackOrder_;

    // Clipped child layers so headers/clips never paint or intercept over ruler/headers
    juce::Component headerClipLayer_;
    juce::Component clipClipLayer_;

    // Track drag-reorder / group-drop visual feedback
    bool trackDropActive_ = false;
    std::string trackDropTargetId_;
    bool trackDropIntoGroup_ = false;
    bool trackDropInsertAfter_ = false;

    const RecorderEngine* recorder_ = nullptr;
    std::function<double()> getRecordStartBeat_;
    std::vector<RecorderEngine::PeakBucket> livePeaksBuf_;

    juce::ScrollBar vScrollBar_{true};
    juce::ScrollBar hScrollBar_{false};
};

} // namespace angeldaw
