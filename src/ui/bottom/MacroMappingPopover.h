#pragma once

#include "../../model/DeviceModel.h"

#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
#include <juce_gui_basics/juce_gui_basics.h>

namespace angeldaw {

class MacroMappingPopover : public juce::Component {
public:
    MacroMappingPopover(const MacroKnobModel& macro,
                        int macroIndex,
                        std::unordered_map<std::string, std::string> deviceNamesById);
    ~MacroMappingPopover() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

    std::function<void(int macroIndex, int mappingIndex, float minNorm, float maxNorm)> onMappingRangeChanged;
    std::function<void(int macroIndex, int mappingIndex)> onMappingDeleted;
    std::function<void(int macroIndex)> onClearAllRequested;

private:
    class MappingRowComponent;

    void rebuildRows();

    MacroKnobModel macro_;
    int macroIndex_ = 0;
    std::unordered_map<std::string, std::string> deviceNamesById_;

    juce::Label titleLabel_;
    juce::TextButton clearAllBtn_{"Clear All"};
    juce::Viewport listViewport_;
    juce::Component listContainer_;
    std::vector<std::unique_ptr<MappingRowComponent>> rows_;
};

} // namespace angeldaw
