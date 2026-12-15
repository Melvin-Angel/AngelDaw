#pragma once

#include "../../audio/SmartParameterRanker.h"
#include "../../model/TrackModel.h"
#include "../theme/AngelIcons.h"
#include "InlineDeviceVisualizers.h"

#include <functional>
#include <memory>
#include <vector>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

namespace angeldaw {

class ParameterMicroWidget;

class InlinePluginSlot : public juce::Component,
                         public juce::SettableTooltipClient,
                         public juce::FileDragAndDropTarget,
                         public juce::DragAndDropTarget,
                         private juce::Timer {
public:
    InlinePluginSlot(PluginSlotModel model, std::shared_ptr<juce::AudioPluginInstance> instance);
    ~InlinePluginSlot() override;

    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDoubleClick(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;

    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int x, int y) override;
    bool isInterestedInDragSource(const SourceDetails& details) override;
    void itemDropped(const SourceDetails& details) override;

    int getPreferredWidth() const;
    const std::string& getSlotId() const noexcept { return model_.slotId; }
    const PluginSlotModel& getModel() const noexcept { return model_; }
    void setSelected(bool selected);
    bool isSelected() const noexcept { return selected_; }
    void setMacroMapMode(bool active, const std::string& selectedSlotId = {}, int selectedParamIndex = -1);
    void setGroupMacroNames(std::vector<std::string> macroNames);
    void setNativeUiOpen(bool open) {
        openUiBtn_.setToggleState(open, juce::dontSendNotification);
        openUiBtn_.setIconId(open ? AngelIcons::IconId::PopIn : AngelIcons::IconId::PopOut);
        openUiBtn_.setTooltip(open ? "Dock Native Plugin Window" : "Open Native Plugin Window");
    }

    std::function<void(const std::string& slotId, const juce::ModifierKeys& mods)> onSelectionClicked;
    std::function<void(const std::string& slotId)> onGroupSelectedRequested;
    std::function<void(const std::string& slotId, bool bypassed)> onBypassChanged;
    std::function<void(const std::string& slotId)> onRemoveClicked;
    std::function<void(const std::string& slotId)> onReloadRequested;
    std::function<void(const std::string& slotId)> onCopyDeviceClicked;
    std::function<void(const std::string& slotId)> onDuplicateDeviceClicked;
    std::function<void(const PluginSlotModel& updated)> onSlotModelChanged;
    std::function<void(const std::string& slotId, bool collapsed)> onCollapseToggled;
    std::function<void()> onFoldAllRequested;
    std::function<void()> onUnfoldAllRequested;
    std::function<void()> onLayoutChanged;
    std::function<void(const std::string& slotId)> onOpenNativeUiRequested;
    std::function<void(const std::string& slotId, const juce::File& sampleFile)> onSampleDroppedOnPlugin;
    std::function<void(const std::string& slotId, int paramIndex)> onMapParamToMacroRequested;
    std::function<void(const std::string& slotId, int paramIndex, const std::string& paramName)> onParamSelectedForMapping;
    std::function<void(const std::string& slotId, int paramIndex, const std::string& paramName, int macroIndex)> onQuickMapParamToMacro;
    std::function<void(const std::string& slotId, int paramIndex, const std::string& paramName)> onAutomateParamRequested;
    std::function<void(const std::string& slotId, juce::Point<int> screenPos)> onSidechainMenuRequested;

private:
    void timerCallback() override;
    void rebuildParameterGrid();
    void showParamPickerCallout();
    void toggleNativePluginWindow();
    void togglePinParameter(int paramIndex);
    void markParameterTouched(int paramIndex);
    bool isParameterPinned(int paramIndex) const;

    PluginSlotModel model_;
    std::shared_ptr<juce::AudioPluginInstance> instance_;
    bool selected_ = false;
    bool macroMapMode_ = false;
    int selectedMapParamIndex_ = -1;
    std::vector<std::string> groupMacroNames_;

    AngelIcons::IconButton bypassBtn_{"Bypass", AngelIcons::IconId::Bypass};
    AngelIcons::IconButton collapseBtn_{"Fold", AngelIcons::IconId::Fold};
    juce::Label nameLabel_;
    AngelIcons::IconButton scBtn_{"Sidechain", AngelIcons::IconId::Sidechain};
    juce::TextButton addParamBtn_{"+ Param"};
    AngelIcons::IconButton openUiBtn_{"UI", AngelIcons::IconId::PopOut};
    AngelIcons::IconButton removeBtn_{"Remove", AngelIcons::IconId::Delete};
    juce::TextButton reloadBtn_{juce::String::fromUTF8("Plugin Crashed \xe2\x80\x94 Reload")};

    std::unique_ptr<InlineDeviceVisualizer> visualizer_;
    std::unique_ptr<juce::Component> nativeVisualizer_;
    std::vector<std::unique_ptr<ParameterMicroWidget>> microWidgets_;
};

} // namespace angeldaw
