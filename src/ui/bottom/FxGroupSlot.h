#pragma once

#include "../../audio/AudioEngine.h"
#include "../../model/DeviceModel.h"
#include "../theme/AngelIcons.h"
#include "InlinePluginSlot.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>
#include <juce_gui_basics/juce_gui_basics.h>

namespace angeldaw {

class FxGroupSlot : public juce::Component,
                    public juce::SettableTooltipClient {
public:
    FxGroupSlot(DeviceGroupModel model, AudioEngine& audioEngine);
    ~FxGroupSlot() override;

    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDoubleClick(const juce::MouseEvent& e) override;
    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;

    int getPreferredWidth() const;
    const std::string& getGroupId() const noexcept { return model_.id; }
    const DeviceGroupModel& getModel() const noexcept { return model_; }
    void setNativeUiOpenForSlot(const std::string& slotId, bool open);

    // Group-level callbacks
    std::function<void(const DeviceGroupModel& updated)> onGroupModelChanged;
    std::function<void(const std::string& groupId, bool bypassed)> onBypassChanged;
    std::function<void(const std::string& groupId)> onUngroupRequested;
    std::function<void(const std::string& groupId)> onSaveRackRequested;
    std::function<void()> onLayoutChanged;
    std::function<void()> onChainMutated;
    std::function<void(const std::string& actionName)> onBeforeEdit;
    std::function<void(const std::string& actionName)> onAfterEdit;

    // Child slot pass-through callbacks
    std::function<void(const std::string& slotId)> onOpenNativeUiRequested;
    std::function<void(const std::string& slotId, const juce::File& sampleFile)> onSampleDroppedOnPlugin;
    std::function<void(const std::string& slotId)> onCopyDeviceClicked;
    std::function<void(const std::string& slotId)> onDuplicateDeviceClicked;
    std::function<void(const std::string& slotId, juce::Point<int> screenPos)> onSidechainMenuRequested;
    std::function<void(const std::string& slotId, int paramIndex, const std::string& paramName)> onAutomateParamRequested;
    std::function<void(const std::string& groupId, int macroIdx, const std::string& macroName)> onAutomateMacroRequested;
    std::function<void(const std::string& slotId)> onRemoveChildSlotRequested;
    std::function<void(const std::string& slotId)> onReloadChildSlotRequested;

private:
    class MacroKnobCell;
    class ParallelChainRow;

    void rebuildMacroGrid();
    void rebuildChildSlots();
    void rebuildChainList();
    int getChainListWidth() const;
    void cycleRoutingMode();
    void addParallelChain();
    void updateMacroSlotNamesOnChildren();
    void updateChildMapModeHighlight();
    void dispatchMacroValue(int macroIndex, float normalizedValue, bool notifyMutation);
    void bindParameterToMacro(int macroIndex, const std::string& slotId, int paramIndex, const std::string& paramName);
    void openMappingPopover(int macroIndex, juce::Component* anchor);
    void randomizeMacros();
    void toggleMapMode(bool enabled);
    void showGroupContextMenu(juce::Point<int> screenPos);
    int getMacroPanelWidth() const;

    DeviceGroupModel model_;
    AudioEngine& audioEngine_;
    bool mapMode_ = false;

    std::string pendingMapSlotId_;
    int pendingMapParamIndex_ = -1;
    std::string pendingMapParamName_;

    // Header controls
    AngelIcons::IconButton bypassBtn_{"Bypass", AngelIcons::IconId::Bypass};
    AngelIcons::IconButton foldStripBtn_{"Fold", AngelIcons::IconId::Fold};
    juce::Label nameLabel_;
    juce::TextButton routingModeBtn_{"Serial"};
    juce::TextButton addChainBtn_{"+Ch"};
    juce::TextButton devicesToggleBtn_{"FX"};
    juce::TextButton macrosToggleBtn_{"M"};
    juce::TextButton mapModeBtn_{"Map"};
    AngelIcons::IconButton saveRackBtn_{"Save Rack", AngelIcons::IconId::SaveRack};

    // Macro panel sub-header & cells
    juce::TextButton macroMinusBtn_{"-"};
    juce::TextButton macroPlusBtn_{"+"};
    juce::TextButton macroRandBtn_{"Rand"};
    std::vector<std::unique_ptr<MacroKnobCell>> macroCells_;

    // Live interactive Parallel Chain list
    int selectedChainIndex_ = 0;
    std::vector<std::unique_ptr<ParallelChainRow>> chainRows_;

    // Child device strips
    std::vector<std::unique_ptr<InlinePluginSlot>> childSlots_;
};

} // namespace angeldaw
