#pragma once

#include "../../audio/AudioEngine.h"
#include "../../model/ProjectModel.h"
#include "../theme/AngelIcons.h"

#include <functional>
#include <memory>
#include <vector>
#include <juce_gui_basics/juce_gui_basics.h>

namespace angeldaw {

class MixerSendBar;

class ChannelStripComponent : public juce::Component,
                              public juce::DragAndDropTarget {
public:
    ChannelStripComponent(const TrackModel& track,
                          const std::vector<TrackModel>& returns,
                          bool fullScreenMode,
                          bool showSends,
                          bool isSelected = false);
    ~ChannelStripComponent() override;

    void setSelected(bool selected);
    void setShowSends(bool show);
    const std::string& getTrackId() const noexcept { return track_.id; }
    void setPeakLevels(float postL, float postR, float preL = 0.0f, float preR = 0.0f);
    void setMeterReading(const TrackMeterReading& reading);
    void resetClipLatch() noexcept { clipped_ = false; }
    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent& e) override;

    bool isInterestedInDragSource(const SourceDetails& dragSourceDetails) override;
    void itemDragEnter(const SourceDetails&) override { dragHover_ = true; repaint(); }
    void itemDragExit(const SourceDetails&) override { dragHover_ = false; repaint(); }
    void itemDropped(const SourceDetails& dragSourceDetails) override;

    std::function<void(const std::string& actionName)> onBeforeEdit;
    std::function<void(const std::string& actionName)> onAfterEdit;
    std::function<void(const std::string& trackId, float inputGainDb)> onInputGainChanged;
    std::function<void(const std::string& trackId, float volDb)> onVolumeChanged;
    std::function<void(const std::string& trackId, float pan)> onPanChanged;
    std::function<void(const std::string& trackId, bool mute)> onMuteChanged;
    std::function<void(const std::string& trackId, bool solo)> onSoloChanged;
    std::function<void(const std::string& trackId, bool arm)> onArmChanged;
    std::function<void(const std::string& trackId)> onResetClipLatch;
    std::function<void(const std::string& trackId, const std::string& retId, float db)> onSendChanged;
    std::function<void(const std::string& trackId)> onSelectTrack;
    std::function<void(const std::string& trackId)> onCopyFxChain;
    std::function<void(const std::string& trackId)> onPasteFxChain;
    std::function<void(const std::string& slotId, const std::string& targetTrackId, bool copy)> onPluginSlotDropped;
    std::function<void(const std::string& rackName, const std::string& targetTrackId)> onFxRackDropped;
    std::function<void(const std::string& pluginId, const std::string& targetTrackId)> onBrowserPluginDropped;
    std::function<void(const std::string& groupTrackId)> onToggleGroupFold;

private:
    TrackModel track_;
    bool fullScreenMode_ = false;
    bool showSends_ = true;
    bool isSelected_ = false;
    bool dragHover_ = false;
    int meterTopY_ = 76;
    int meterHeightPx_ = 60;
    float peakL_ = 0.0f;
    float peakR_ = 0.0f;
    float peakHoldL_ = 0.0f;
    float peakHoldR_ = 0.0f;
    float prePeakL_ = 0.0f;
    float prePeakR_ = 0.0f;
    bool clipped_ = false;

    juce::Label nameLabel_;
    juce::TextButton foldGroupBtn_;
    juce::Slider trimSlider_;
    juce::Slider panSlider_;
    juce::Slider fader_;
    juce::TextButton muteBtn_{"M"};
    juce::TextButton soloBtn_{"S"};
    juce::TextButton armBtn_{"R"};
    std::vector<std::unique_ptr<MixerSendBar>> sendBars_;
};

class MasteringAnalyzerComponent : public juce::Component {
public:
    explicit MasteringAnalyzerComponent(AudioEngine& audioEngine);

    void setSelectedTrackInfo(const std::string& trackId, const std::string& trackName);
    void refreshFromMeter();

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    AudioEngine& audioEngine_;
    std::string selectedTrackId_;
    std::string selectedTrackName_ = "Track";
    bool followSelectedTrack_ = false;

    juce::TextButton sourceBtn_{"Src: Master"};
    juce::TextButton slopeBtn_{"+3 dB/oct"};
    juce::TextButton resetBtn_{"Reset"};
};

class MixerPanel : public juce::Component,
                   private juce::Timer {
public:
    MixerPanel(ProjectModel& project, AudioEngine& audioEngine);
    ~MixerPanel() override;

    void setFullScreenMode(bool fullScreen);
    void setSelectedTrack(const std::string& trackId);
    void rebuildStrips();

    void paint(juce::Graphics& g) override;
    void resized() override;

    std::function<void()> onPopOutRequested;
    std::function<void()> onAddReturnTrackRequested;
    std::function<void()> onMixerMutated;
    std::function<void(const std::string& trackId, bool arm)> onArmChanged;
    std::function<void(const std::string& actionName)> onBeforeEdit;
    std::function<void(const std::string& actionName)> onAfterEdit;
    std::function<void(const std::string& trackId)> onTrackSelected;
    std::function<void(const std::string& trackId)> onCopyTrackFxChain;
    std::function<void(const std::string& trackId)> onPasteTrackFxChain;
    std::function<void(const std::string& slotId, const std::string& targetTrackId, bool copy)> onPluginDroppedOnTrack;
    std::function<void(const std::string& rackName, const std::string& targetTrackId)> onFxRackDroppedOnTrack;
    std::function<void(const std::string& pluginId, const std::string& targetTrackId)> onBrowserPluginDroppedOnTrack;

private:
    void timerCallback() override;

    ProjectModel& project_;
    AudioEngine& audioEngine_;
    bool fullScreenMode_ = false;
    bool sendsVisible_ = true;
    std::string selectedTrackId_;

    struct GroupBracket {
        int xStart = 0;
        int xEnd = 0;
        juce::Colour colour;
    };
    struct StripsContainer : public juce::Component {
        std::vector<int> dividerXs;
        std::vector<GroupBracket> groupBrackets;
        void paint(juce::Graphics& g) override;
    };

    juce::Viewport viewport_;
    StripsContainer stripsContainer_;
    std::vector<std::unique_ptr<ChannelStripComponent>> strips_;
    std::vector<std::string> stripTrackIds_;
    MasteringAnalyzerComponent analyzer_;
    juce::TextButton sendsToggleBtn_{"Sends"};
    AngelIcons::IconButton addReturnBtn_{"Add Return", AngelIcons::IconId::Add};
    juce::TextButton popOutBtn_{juce::String::fromUTF8("\xe2\x86\x97")};
};

} // namespace angeldaw
