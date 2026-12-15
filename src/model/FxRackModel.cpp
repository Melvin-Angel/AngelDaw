#include "FxRackModel.h"

#include <nlohmann/json.hpp>
#include <algorithm>
#include <fstream>
#include <juce_core/juce_core.h>

namespace angeldaw {

using json = nlohmann::json;

namespace {

std::string sanitizeFileName(const std::string& name) {
    std::string out;
    out.reserve(name.size());
    for (unsigned char c : name) {
        if (std::isalnum(c) || c == '_' || c == '-' || c == ' ') {
            out.push_back(static_cast<char>(c));
        }
    }
    if (out.empty()) out = "Rack";
    return out;
}

json serializeSlot(const PluginSlotModel& s) {
    return {
        {"slotId", s.slotId},
        {"pluginId", s.pluginId},
        {"pluginName", s.pluginName},
        {"formatName", s.formatName},
        {"isInstrument", s.isInstrument},
        {"bypassed", s.bypassed},
        {"collapsed", s.collapsed},
        {"poppedOut", s.poppedOut},
        {"stateBase64", s.stateBase64},
        {"pinnedParamIndices", s.pinnedParamIndices},
        {"sidechainSourceTrackId", s.sidechainSourceTrackId},
        {"sidechainGainDb", s.sidechainGainDb}
    };
}

PluginSlotModel deserializeSlot(const json& sj) {
    PluginSlotModel slot;
    slot.slotId = sj.value("slotId", "");
    slot.pluginId = sj.value("pluginId", "");
    slot.pluginName = sj.value("pluginName", "");
    slot.formatName = sj.value("formatName", "Stock");
    slot.isInstrument = sj.value("isInstrument", false);
    slot.bypassed = sj.value("bypassed", false);
    slot.collapsed = sj.value("collapsed", false);
    slot.poppedOut = sj.value("poppedOut", false);
    slot.stateBase64 = sj.value("stateBase64", "");
    if (sj.contains("pinnedParamIndices") && sj.at("pinnedParamIndices").is_array()) {
        slot.pinnedParamIndices = sj.at("pinnedParamIndices").get<std::vector<int>>();
    }
    slot.sidechainSourceTrackId = sj.value("sidechainSourceTrackId", "");
    slot.sidechainGainDb = sj.value("sidechainGainDb", 0.0f);
    return slot;
}

json serializeDeviceGroups(const std::vector<DeviceGroupModel>& groups) {
    json groupsArr = json::array();
    for (const auto& g : groups) {
        json childArr = json::array();
        for (const auto& c : g.childDevices) {
            childArr.push_back(serializeSlot(c));
        }
        json macrosArr = json::array();
        for (const auto& mk : g.macros) {
            json mappingsArr = json::array();
            for (const auto& mp : mk.mappings) {
                mappingsArr.push_back({
                    {"targetDeviceId", mp.targetDeviceId},
                    {"paramIndex", mp.paramIndex},
                    {"paramName", mp.paramName},
                    {"minNormalized", mp.minNormalized},
                    {"maxNormalized", mp.maxNormalized}
                });
            }
            macrosArr.push_back({
                {"id", mk.id},
                {"name", mk.name},
                {"colorHex", mk.colorHex},
                {"normalizedValue", mk.normalizedValue},
                {"mappings", mappingsArr}
            });
        }
        groupsArr.push_back({
            {"id", g.id},
            {"name", g.name},
            {"bypassed", g.bypassed},
            {"devicesCollapsed", g.devicesCollapsed},
            {"stripFolded", g.stripFolded},
            {"macrosVisible", g.macrosVisible},
            {"visibleMacroCount", g.visibleMacroCount},
            {"insertIndex", g.insertIndex},
            {"childDevices", childArr},
            {"macros", macrosArr}
        });
    }
    return groupsArr;
}

std::vector<DeviceGroupModel> deserializeDeviceGroups(const json& arr) {
    std::vector<DeviceGroupModel> out;
    if (!arr.is_array()) return out;
    for (const auto& gj : arr) {
        DeviceGroupModel g;
        g.id = gj.value("id", "");
        g.name = gj.value("name", "FX Group");
        g.bypassed = gj.value("bypassed", false);
        g.devicesCollapsed = gj.value("devicesCollapsed", false);
        g.stripFolded = gj.value("stripFolded", false);
        g.macrosVisible = gj.value("macrosVisible", true);
        g.visibleMacroCount = std::clamp(gj.value("visibleMacroCount", 8), 4, 16);
        g.insertIndex = gj.value("insertIndex", -1);
        if (gj.contains("childDevices") && gj.at("childDevices").is_array()) {
            for (const auto& cj : gj.at("childDevices")) {
                g.childDevices.push_back(deserializeSlot(cj));
            }
        }
        if (gj.contains("macros") && gj.at("macros").is_array()) {
            for (const auto& mj : gj.at("macros")) {
                MacroKnobModel mk;
                mk.id = mj.value("id", "");
                mk.name = mj.value("name", "");
                mk.colorHex = mj.value("colorHex", "#4EA8A1");
                mk.normalizedValue = std::clamp(mj.value("normalizedValue", 0.5f), 0.0f, 1.0f);
                if (mj.contains("mappings") && mj.at("mappings").is_array()) {
                    for (const auto& mpj : mj.at("mappings")) {
                        MacroMapping mp;
                        mp.targetDeviceId = mpj.value("targetDeviceId", "");
                        mp.paramIndex = mpj.value("paramIndex", 0);
                        mp.paramName = mpj.value("paramName", "");
                        mp.minNormalized = std::clamp(mpj.value("minNormalized", 0.0f), 0.0f, 1.0f);
                        mp.maxNormalized = std::clamp(mpj.value("maxNormalized", 1.0f), 0.0f, 1.0f);
                        mk.mappings.push_back(std::move(mp));
                    }
                }
                g.macros.push_back(std::move(mk));
            }
        }
        out.push_back(std::move(g));
    }
    return out;
}

} // namespace

std::filesystem::path FxRackLibrary::getRacksDirectory() {
    auto dir = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                   .getChildFile("AngelDaw")
                   .getChildFile("Racks");
    dir.createDirectory();
    return std::filesystem::path(dir.getFullPathName().toStdString());
}

bool FxRackLibrary::saveRack(const FxRackPreset& rack, const std::filesystem::path& filePath) {
    std::error_code ec;
    if (filePath.has_parent_path()) {
        std::filesystem::create_directories(filePath.parent_path(), ec);
    }

    json slotsArr = json::array();
    for (const auto& s : rack.slots) {
        slotsArr.push_back(serializeSlot(s));
    }

    json macrosArr = json::array();
    for (const auto& m : rack.macros) {
        json mapArr = json::array();
        for (const auto& mp : m.mappings) {
            mapArr.push_back({
                {"slotIndex", mp.slotIndex},
                {"paramIndex", mp.paramIndex},
                {"minVal", mp.minVal},
                {"maxVal", mp.maxVal}
            });
        }
        macrosArr.push_back({
            {"name", m.name},
            {"value", m.value},
            {"mappings", mapArr}
        });
    }

    json root = {
        {"formatVersion", "1.0"},
        {"name", rack.name},
        {"category", rack.category},
        {"slots", slotsArr},
        {"deviceGroups", serializeDeviceGroups(rack.deviceGroups)},
        {"utility", {
            {"gainDb", rack.utility.gainDb},
            {"widthPercent", rack.utility.widthPercent},
            {"mono", rack.utility.mono},
            {"bassMonoEnabled", rack.utility.bassMonoEnabled},
            {"bassMonoFreqHz", rack.utility.bassMonoFreqHz},
            {"invertPhaseL", rack.utility.invertPhaseL},
            {"invertPhaseR", rack.utility.invertPhaseR},
            {"pan", rack.utility.pan}
        }},
        {"macros", macrosArr}
    };

    std::ofstream out(filePath, std::ios::trunc);
    if (!out.is_open()) return false;
    out << root.dump(2);
    return out.good();
}

bool FxRackLibrary::loadRack(const std::filesystem::path& filePath, FxRackPreset& outRack) {
    std::ifstream in(filePath);
    if (!in.is_open()) return false;
    try {
        json root;
        in >> root;
        FxRackPreset rack;
        rack.name = root.value("name", filePath.stem().string());
        rack.category = root.value("category", "User");

        if (root.contains("slots")) {
            for (const auto& sj : root.at("slots")) {
                rack.slots.push_back(deserializeSlot(sj));
            }
        }

        if (root.contains("deviceGroups")) {
            rack.deviceGroups = deserializeDeviceGroups(root.at("deviceGroups"));
        }

        if (root.contains("utility")) {
            const auto& u = root.at("utility");
            rack.utility.gainDb = u.value("gainDb", 0.0f);
            rack.utility.widthPercent = u.value("widthPercent", 100.0f);
            rack.utility.mono = u.value("mono", false);
            rack.utility.bassMonoEnabled = u.value("bassMonoEnabled", false);
            rack.utility.bassMonoFreqHz = u.value("bassMonoFreqHz", 120.0f);
            rack.utility.invertPhaseL = u.value("invertPhaseL", false);
            rack.utility.invertPhaseR = u.value("invertPhaseR", false);
            rack.utility.pan = u.value("pan", 0.0f);
        }

        if (root.contains("macros")) {
            for (const auto& mj : root.at("macros")) {
                FxRackMacro mac;
                mac.name = mj.value("name", "Macro");
                mac.value = mj.value("value", 0.5f);
                if (mj.contains("mappings")) {
                    for (const auto& mpj : mj.at("mappings")) {
                        mac.mappings.push_back({
                            mpj.value("slotIndex", 0),
                            mpj.value("paramIndex", 0),
                            mpj.value("minVal", 0.0f),
                            mpj.value("maxVal", 1.0f)
                        });
                    }
                }
                rack.macros.push_back(std::move(mac));
            }
        }

        outRack = std::move(rack);
        return true;
    } catch (...) {
        return false;
    }
}

std::vector<FxRackPreset> FxRackLibrary::loadAllRacks(const std::filesystem::path& dir) {
    std::vector<FxRackPreset> racks;
    std::error_code ec;
    if (!std::filesystem::exists(dir, ec)) return racks;

    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        if (!entry.is_regular_file()) continue;
        const auto name = entry.path().filename().string();
        if (name.ends_with(".angeldawrack.json")) {
            FxRackPreset r;
            if (loadRack(entry.path(), r)) {
                racks.push_back(std::move(r));
            }
        }
    }
    std::sort(racks.begin(), racks.end(), [](const FxRackPreset& a, const FxRackPreset& b) {
        if (a.category != b.category) return a.category < b.category;
        return a.name < b.name;
    });
    return racks;
}

bool FxRackLibrary::deleteRack(const std::string& rackName, const std::filesystem::path& dir) {
    std::error_code ec;
    if (!std::filesystem::exists(dir, ec)) return false;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        if (!entry.is_regular_file()) continue;
        FxRackPreset r;
        if (loadRack(entry.path(), r) && r.name == rackName) {
            return std::filesystem::remove(entry.path(), ec);
        }
    }
    return false;
}

void FxRackLibrary::ensureStarterRacks(const std::filesystem::path& dir) {
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    if (!loadAllRacks(dir).empty()) return;

    auto makeSlot = [](const std::string& id, const std::string& name, std::vector<int> pinned = {}) {
        PluginSlotModel s;
        s.pluginId = id;
        s.pluginName = name;
        s.formatName = "Stock";
        s.pinnedParamIndices = std::move(pinned);
        return s;
    };

    {
        FxRackPreset r;
        r.name = "Trap Vocal Chain";
        r.category = "Vocal";
        r.slots = {
            makeSlot("stock:eq", "EQ-6", { 1, 3, 5, 7 }),
            makeSlot("stock:compressor", "Compressor", { 0, 1, 2, 4, 5 }),
            makeSlot("stock:saturator", "Saturator", { 0, 1, 2, 3 })
        };
        r.utility.widthPercent = 108.0f;
        saveRack(r, dir / (sanitizeFileName(r.name) + ".angeldawrack.json"));
    }
    {
        FxRackPreset r;
        r.name = "808 Punch & Sub";
        r.category = "Drums";
        r.slots = {
            makeSlot("stock:saturator", "Saturator", { 0, 1, 2, 3 }),
            makeSlot("stock:compressor", "Compressor", { 0, 1, 2, 4 })
        };
        r.utility.bassMonoEnabled = true;
        r.utility.bassMonoFreqHz = 110.0f;
        saveRack(r, dir / (sanitizeFileName(r.name) + ".angeldawrack.json"));
    }
    {
        FxRackPreset r;
        r.name = "Wide Melodic Bus";
        r.category = "Melodic";
        r.slots = {
            makeSlot("stock:eq", "EQ-6", { 1, 3, 5, 7 }),
            makeSlot("stock:compressor", "Compressor", { 0, 1, 5 })
        };
        r.utility.widthPercent = 135.0f;
        r.utility.bassMonoEnabled = true;
        r.utility.bassMonoFreqHz = 140.0f;
        saveRack(r, dir / (sanitizeFileName(r.name) + ".angeldawrack.json"));
    }
}

} // namespace angeldaw
