#pragma once

#include "../../audio/TrackMeterState.h"
#include "../../model/ProjectModel.h"
#include "../theme/AngelIcons.h"

#include <functional>
#include <memory>
#include <vector>
#include <juce_gui_basics/juce_gui_basics.h>

namespace angeldaw {

class TrackParamPill;

class TrackHeaderComponent : public juce::Component,
                             public juce::DragAndDropTarget {
public:
    TrackHeaderComponent(const TrackModel& track,
                         int nestingDepth,
                         bool isSelected,
                         const std::vector<std::string>& inputOptions = {},
                         const std::string& outputBusLabel = "Master",
                         const std::string& audioDeviceTooltip = "");
    ~TrackHeaderComponent() override;

    void setSelected(bool selected);
    void setMeterReading(const TrackMeterReading& reading);
    const std::string& getTrackId() const noexcept { return track_.id; }

    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseMove(const juce::MouseEvent& e) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;

    // DragAndDropTarget for moving/copying FX plugin cards, FX racks, or reordering tracks
    bool isInterestedInDragSource(const SourceDetails& dragSourceDetails) override;
    void itemDragEnter(const SourceDetails& dragSourceDetails) override;
    void itemDragMove(const SourceDetails& dragSourceDetails) override;
    void itemDragExit(const SourceDetails& dragSourceDetails) override;
    void itemDropped(const SourceDetails& dragSourceDetails) override;

    std::function<void(const std::string& trackId, bool shiftHeld, bool ctrlHeld)> onSelectTrack;
    std::function<void(const std::string& trackId)> onToggleFold;
    std::function<void(const std::string& trackId, bool mute)> onMuteChanged;
    std::function<void(const std::string& trackId, bool solo)> onSoloChanged;
    std::function<void(const std::string& trackId, bool arm)> onArmChanged;
    std::function<void(const std::string& trackId, float volumeDb)> onVolumeChanged;
    std::function<void(const std::string& trackId, float pan)> onPanChanged;
    std::function<void(const std::string& trackId, const std::string& returnId, float db)> onSendChanged;
    std::function<void(const std::string& trackId)> onResetClipLatch;
    std::function<void(const std::string& trackId, const std::string& inputChannel)> onAudioInputChanged;
    std::function<void(const std::string& trackId, const std::string& midiDevice)> onMidiInputChanged;
    std::function<void(const std::string& trackId, MonitorMode mode)> onMonitorModeChanged;
    std::function<void(const std::string& trackId, int newHeightPx, bool allTracks, bool commit)> onTrackHeightChanged;
    std::function<void(const std::string& trackId)> onRequestFreezeAndFlatten;
    std::function<void(const std::string& trackId)> onRequestBounceToNewTrack;
    std::function<void(const std::string& trackId)> onRequestCleanTrackAudio;
    std::function<void(const std::string& trackId, bool scaleAware)> onScaleAwarenessToggled;
    std::function<void(const std::string& trackId)> onRequestGroupSelected;
    std::function<void(const std::string& trackId)> onRequestUngroup;
    std::function<void(TrackType type)> onRequestAddTrack;
    std::function<void()> onRequestAddDrumRackTrack;
    std::function<void(const std::string& trackId)> onRequestToggleDrumRack;
    std::function<void(const std::string& trackId)> onRequestDeleteTrack;
    std::function<void(const std::string& trackId)> onRequestDuplicateTrack;
    std::function<void(const std::string& trackId, const std::string& hex)> onRequestChangeColor;
    std::function<void(const std::string& trackId, const std::string& newName)> onRequestRenameTrack;
    std::function<void(const std::string& trackId)> onRequestCopyFxChain;
    std::function<void(const std::string& trackId)> onRequestPasteFxChain;
    std::function<void(const std::string& slotId, const std::string& targetTrackId, bool copy)> onPluginSlotDropped;
    std::function<void(const std::string& rackName, const std::string& targetTrackId)> onFxRackDropped;
    std::function<void(const std::string& pluginId, const std::string& targetTrackId)> onBrowserPluginDropped;
    std::function<void(const std::string& draggedTrackId, const std::string& targetTrackId, bool dropIntoGroup, bool insertAfter)> onTrackDragHover;
    std::function<void()> onTrackDragExit;
    std::function<void(const std::string& draggedTrackId, const std::string& targetTrackId, bool dropIntoGroup, bool insertAfter)> onTrackDropped;

private:
    TrackModel track_;
    int nestingDepth_ = 0;
    std::string outputBusLabel_ = "Master";
    bool isSelected_ = false;
    bool dragHover_ = false;
    bool resizingHeight_ = false;
    bool draggingReorder_ = false;
    juce::Point<int> dragStartLocalPos_;
    int resizeStartScreenY_ = 0;
    int resizeStartHeight_ = 76;

    AngelIcons::IconButton foldBtn_{"Fold", AngelIcons::IconId::Fold};
    juce::Label nameLabel_;
    AngelIcons::IconButton muteBtn_{"Mute", AngelIcons::IconId::Mute};
    AngelIcons::IconButton soloBtn_{"Solo", AngelIcons::IconId::Solo};
    AngelIcons::IconButton armBtn_{"Arm", AngelIcons::IconId::RecordArm};

    // I/O + Monitor + Mix controls
    juce::ComboBox inputCombo_;
    AngelIcons::IconButton monInBtn_{"Monitor In", AngelIcons::IconId::MonitorIn};
    AngelIcons::IconButton monAutoBtn_{"Monitor Auto", AngelIcons::IconId::MonitorAuto};
    AngelIcons::IconButton monOffBtn_{"Monitor Off", AngelIcons::IconId::MonitorOff};
    juce::Label outputLabel_;
    std::unique_ptr<TrackParamPill> volPill_;
    std::unique_ptr<TrackParamPill> panPill_;
    std::vector<std::unique_ptr<TrackParamPill>> sendPills_;

    float displayPeakL_ = 0.0f;
    float displayPeakR_ = 0.0f;
    float peakHoldL_ = 0.0f;
    float peakHoldR_ = 0.0f;
    bool clipped_ = false;
    juce::Rectangle<int> meterBounds_;
    juce::Rectangle<int> clipLedBounds_;
};

} // namespace angeldaw
