#pragma once

#include "../../model/DrumRackModel.h"
#include "../../model/TrackModel.h"

#include <functional>
#include <string>
#include <juce_gui_basics/juce_gui_basics.h>

namespace angeldaw {

class DrumRackDeviceView : public juce::Component,
                           public juce::SettableTooltipClient,
                           public juce::FileDragAndDropTarget,
                           public juce::DragAndDropTarget {
public:
    DrumRackDeviceView(const std::string& trackId, const DrumRackModel& model);

    int getPreferredWidth() const noexcept { return collapsed_ ? 34 : 264; }
    void syncModel(const std::string& trackId, const DrumRackModel& model);

    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDoubleClick(const juce::MouseEvent& e) override;

    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int x, int y) override;

    bool isInterestedInDragSource(const SourceDetails& details) override;
    void itemDragMove(const SourceDetails& details) override;
    void itemDragExit(const SourceDetails&) override;
    void itemDropped(const SourceDetails& details) override;

    std::function<void()> onOpenSequencerRequested;
    std::function<void(int kitIndex)> onLoadKitRequested;
    std::function<void()> onRemoveDrumRackRequested;
    std::function<void(int midiNote)> onPadTriggered;
    std::function<void(int rowIndex)> onSelectRowFxRequested;
    std::function<void(int midiNote, const juce::File& sampleFile)> onSampleDroppedOnPad;
    std::function<void(bool autoMap)> onAutoMapToggled;
    std::function<void(bool collapsed)> onCollapseToggled;
    std::function<void()> onFoldAllRequested;
    std::function<void()> onUnfoldAllRequested;
    std::function<void()> onLayoutChanged;

private:
    juce::Rectangle<int> getPadBounds(int padIndex) const;
    int hitTestPadIndex(juce::Point<int> p) const;
    static juce::String midiNoteName(int note);

    std::string trackId_;
    DrumRackModel model_;
    bool collapsed_ = false;
    int selectedPadNote_ = 36;
    int dragHoverPadIdx_ = -1;

    juce::TextButton collapseBtn_{juce::String::fromUTF8("\xe2\x96\xbe")};
    juce::Label titleLabel_;
    juce::TextButton kitBtn_{"Kit"};
    juce::TextButton seqBtn_{"Seq"};
    juce::TextButton autoMapBtn_{"Auto-Map"};
    juce::TextButton removeBtn_{juce::String::fromUTF8("\xc3\x97")};
};

class FallbackSynthDeviceView : public juce::Component,
                                public juce::SettableTooltipClient,
                                public juce::FileDragAndDropTarget,
                                public juce::DragAndDropTarget {
public:
    FallbackSynthDeviceView(const std::string& trackId, const std::string& trackName, bool collapsed = false);

    int getPreferredWidth() const noexcept { return collapsed_ ? 34 : 188; }
    void syncTrack(const std::string& trackId, const std::string& trackName);

    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDoubleClick(const juce::MouseEvent& e) override;

    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int x, int y) override;
    bool isInterestedInDragSource(const SourceDetails& details) override;
    void itemDropped(const SourceDetails& details) override;

    std::function<void()> onLoadDrumRackRequested;
    std::function<void(const juce::File& sampleFile)> onSampleDropped;
    std::function<void(bool collapsed)> onCollapseToggled;
    std::function<void()> onFoldAllRequested;
    std::function<void()> onUnfoldAllRequested;
    std::function<void()> onLayoutChanged;

private:
    std::string trackId_;
    std::string trackName_;
    std::string voiceLabel_;
    bool collapsed_ = false;

    juce::TextButton collapseBtn_{juce::String::fromUTF8("\xe2\x96\xbe")};
    juce::Label titleLabel_;
    juce::TextButton drumRackBtn_{"Drum Rack"};
};

} // namespace angeldaw
