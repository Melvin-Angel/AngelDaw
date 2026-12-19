#pragma once

#include "DeviceModel.h"

#include <filesystem>
#include <string>
#include <vector>

namespace angeldaw {

struct FxRackPreset {
    std::string name;
    std::string category = "User";
    std::vector<PluginSlotModel> slots;
    std::vector<DeviceGroupModel> deviceGroups;
    UtilityParameters utility;
    std::vector<FxRackMacro> macros;

    bool hasInstrument() const noexcept {
        for (const auto& s : slots) {
            if (s.isInstrument) return true;
        }
        for (const auto& g : deviceGroups) {
            if (g.isInstrumentRack) return true;
            for (const auto& c : g.childDevices) {
                if (c.isInstrument) return true;
            }
            for (const auto& pc : g.parallelChains) {
                for (const auto& c : pc.childDevices) {
                    if (c.isInstrument) return true;
                }
            }
        }
        return false;
    }
};

class FxRackLibrary {
public:
    static std::filesystem::path getRacksDirectory();
    static bool saveRack(const FxRackPreset& rack, const std::filesystem::path& filePath);
    static bool loadRack(const std::filesystem::path& filePath, FxRackPreset& outRack);
    static std::vector<FxRackPreset> loadAllRacks(const std::filesystem::path& dir = getRacksDirectory());
    static bool deleteRack(const std::string& rackName, const std::filesystem::path& dir = getRacksDirectory());
    static void ensureStarterRacks(const std::filesystem::path& dir = getRacksDirectory());
};

} // namespace angeldaw
