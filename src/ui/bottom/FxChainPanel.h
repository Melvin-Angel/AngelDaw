#pragma once

#include "../../audio/AudioEngine.h"
#include "../../model/FxRackModel.h"
#include "../../model/ProjectModel.h"
#include "../theme/AngelIcons.h"
#include "DrumPadSourceCard.h"
#include "FxGroupSlot.h"
#include "InlinePluginSlot.h"
#include "InstrumentDeviceView.h"
#include "UtilityDeviceView.h"

#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <unordered_map>
#include <vector>
#include <juce_gui_basics/juce_gui_basics.h>

namespace angeldaw {

enum class FxChainTarget {
    Track = 0,
    DrumRackBus,
    DrumRackRow
};

class MacroRackStrip : public juce::Component {
public:
    MacroRackStrip();

    void syncFromMacros(const std::vector<FxRackMacro>& macros);
    void paint(juce::Graphics& g) override;
    void resized() override;

    std::function<void(int macroIndex, float value)> onMacroValueChanged;
    std::function<void(int macroIndex, const std::string& newName)> onMacroRenamed;
    std::function<void(int macroIndex)> onMacroCleared;

private:
    struct MacroKnobCell {
        juce::Slider slider;
        juce::Label label;
    };

    std::array<MacroKnobCell, 8> cells_;
    bool updating_ = false;
};

class FxChainPanel : public juce::Component,
                     public juce::DragAndDropTarget,
                     private juce::Timer {
public:
    FxChainPanel(ProjectModel& project, AudioEngine& audioEngine);
    ~FxChainPanel() override;

    void setSelectedTrack(const std::string& trackId);
    void setSelectedDrumRackBus(const std::string& trackId);
    void setSelectedDrumRow(const std::string& trackId, int rowIndex);
    void rebuildChain();
    void toggleNativePluginWindow(const std::string& slotId);
    void closeNativePluginWindow(const std::string& slotId);
    void closeAllNativePluginWindows();
    bool isNativePluginWindowOpen(const std::string& slotId) const;
    void foldAllDevices();
    void unfoldAllDevices();
    void addPluginToSelectedTrack(const DiscoveredPluginInfo& info, int insertIndex = -1);
    void addPluginToTrack(const std::string& trackId, const DiscoveredPluginInfo& info);
    void replaceTrackInstrumentWithDrumRack(const std::string& trackId);
    void loadSampleIntoQuickSampler(const std::string& trackId, const juce::File& file);
    void sliceQuickSamplerToDrumRack(const std::string& trackId,
                                     const std::string& sampleFilePath,
                                     const std::vector<int>& sliceStartSamples);

    // Copy / Paste / Duplicate / Transfer plugins & full FX chains
    void copyDevice(const std::string& slotId);
    void duplicateDevice(const std::string& slotId);
    void pasteDeviceToTrack(const std::string& trackId);
    void copyTrackFxChain(const std::string& trackId);
    void pasteTrackFxChain(const std::string& targetTrackId);
    void transferPluginSlotToTrack(const std::string& sourceSlotId, const std::string& targetTrackId, bool copy);
    void saveCurrentChainAsRackPrompt();
    void saveGroupAsRackPrompt(const std::string& groupId);
    void groupSelectedDevices();
    void ungroupDeviceGroup(const std::string& groupId);
    void loadFxRackOnTrack(const FxRackPreset& rack, const std::string& targetTrackId, bool append = false);
    void loadFxRackByName(const std::string& rackName, const std::string& targetTrackId, bool append = false);

    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent& e) override;
    bool keyPressed(const juce::KeyPress& key) override;

    // DragAndDropTarget for "plugin:<pluginId>" and "fxslot:<slotId>|<copy>"
    bool isInterestedInDragSource(const SourceDetails& dragSourceDetails) override;
    void itemDropped(const SourceDetails& dragSourceDetails) override;
    void itemDragMove(const SourceDetails& dragSourceDetails) override;
    void itemDragExit(const SourceDetails& dragSourceDetails) override;
    void paintOverChildren(juce::Graphics& g) override;

    std::function<void()> onPopOutRequested;
    std::function<void()> onChainMutated;
    std::function<void()> onRackLibraryChanged;
    std::function<void(const std::string& actionName)> onBeforeEdit;
    std::function<void(const std::string& actionName)> onAfterEdit;
    std::function<void(const std::string& trackId)> onOpenDrumSequencerRequested;
    std::function<void(const std::string& trackId)> onDrumRackMutated;
    std::function<void(const std::string& trackId, const std::string& slotId, int paramIndex, const std::string& paramName)> onAutomatePluginParam;
    std::function<void(const std::string& trackId, const std::string& groupId, int macroIdx, const std::string& macroName)> onAutomateGroupMacro;

private:
    struct FxChainClipboard {
        std::vector<PluginSlotModel> slots;
        UtilityParameters utility;
        bool valid = false;
    };

    void timerCallback() override;
    void openNativePluginWindow(const std::string& slotId);
    void syncPoppedWindowsForCurrentChain();
    void setSlotPoppedOutState(const std::string& slotId, bool popped);
    void setAllDevicesFolded(bool folded);
    void handleSampleDroppedOnPlugin(const std::string& slotId, const juce::File& file);
    int computeDropIndex(juce::Point<int> panelPos) const;
    void showAddPluginMenu(juce::Point<int> screenPos);
    void showSidechainMenu(const std::string& slotId, juce::Point<int> screenPos);
    void showMapToMacroMenu(const std::string& slotId, int paramIndex);
    void applyMacroValue(int macroIndex, float value);
    void handleSlotSelectionClick(const std::string& slotId, const juce::ModifierKeys& mods);
    void updateSlotSelectionVisuals();
    std::vector<PluginSlotModel>* getActiveSlots();
    UtilityParameters* getActiveUtility();
    PluginSlotModel instantiateClonedSlot(const PluginSlotModel& src);
    std::unique_ptr<InlinePluginSlot> createUiSlot(const PluginSlotModel& slot);

    ProjectModel& project_;
    AudioEngine& audioEngine_;
    std::string selectedTrackId_;
    FxChainTarget targetMode_ = FxChainTarget::Track;
    int drumRowIndex_ = -1;
    bool macrosVisible_ = false;
    int dropIndicatorX_ = -1;

    std::optional<PluginSlotModel> copiedDevice_;
    FxChainClipboard copiedChain_;

    class HorizontalWheelViewport : public juce::Viewport {
    public:
        void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override {
            if (std::abs(wheel.deltaX) > 0.0001f) {
                const int step = juce::roundToInt(wheel.deltaX * 160.0f);
                setViewPosition(getViewPositionX() - step, getViewPositionY());
                return;
            }
            if (e.mods.isShiftDown() && std::abs(wheel.deltaY) > 0.0001f) {
                const int step = juce::roundToInt(wheel.deltaY * 160.0f);
                setViewPosition(getViewPositionX() - step, getViewPositionY());
                return;
            }
            juce::Viewport::mouseWheelMove(e, wheel);
        }
    };

    HorizontalWheelViewport viewport_;
    juce::Component chainContainer_;
    MacroRackStrip macroStrip_;
    std::unique_ptr<DrumRackDeviceView> drumRackView_;
    std::unique_ptr<DrumPadSourceCard> drumPadSourceCard_;
    std::unique_ptr<FallbackSynthDeviceView> fallbackSynthView_;
    std::vector<std::unique_ptr<InlinePluginSlot>> pluginSlots_;
    std::vector<std::unique_ptr<FxGroupSlot>> groupSlots_;
    struct ChainDisplayItem {
        bool isGroup = false;
        size_t index = 0;
    };
    std::vector<ChainDisplayItem> chainOrder_;
    std::vector<std::string> selectedSlotIds_;
    std::string lastSelectedSlotId_;
    std::unordered_map<std::string, std::unique_ptr<juce::DocumentWindow>> poppedPluginWindows_;
    AngelIcons::IconButton addPluginBtn_{"Add Plugin", AngelIcons::IconId::Add};
    AngelIcons::IconButton saveRackBtn_{"Save Rack", AngelIcons::IconId::SaveRack};
    juce::TextButton macrosBtn_{"Macros"};
    juce::TextButton backToRackBtn_{"<- Rack FX"};
    juce::Label breadcrumbLabel_;
    UtilityDeviceView utilityView_;
    AngelIcons::IconButton popOutBtn_{"Pop Out", AngelIcons::IconId::PopOut};
};

} // namespace angeldaw
