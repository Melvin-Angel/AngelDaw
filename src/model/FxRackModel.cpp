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
                {"modSource", static_cast<int>(mk.modSource)},
                {"modTempoSync", mk.modTempoSync},
                {"modRateHz", mk.modRateHz},
                {"modSyncBeats", mk.modSyncBeats},
                {"modDepth", mk.modDepth},
                {"mappings", mappingsArr}
            });
        }
        json snapsArr = json::array();
        for (const auto& sn : g.macroSnapshots) {
            snapsArr.push_back({ {"name", sn.name}, {"macroValues", sn.macroValues} });
        }
        json parArr = json::array();
        for (const auto& ch : g.parallelChains) {
            json chDevs = json::array();
            for (const auto& cd : ch.childDevices) chDevs.push_back(serializeSlot(cd));
            parArr.push_back({
                {"id", ch.id}, {"name", ch.name}, {"gainDb", ch.gainDb}, {"pan", ch.pan},
                {"mute", ch.mute}, {"solo", ch.solo},
                {"chainSelectLow", ch.chainSelectLow}, {"chainSelectHigh", ch.chainSelectHigh},
                {"keyLow", ch.keyLow}, {"keyHigh", ch.keyHigh},
                {"velLow", ch.velLow}, {"velHigh", ch.velHigh},
                {"childDevices", chDevs}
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
            {"routingMode", static_cast<int>(g.routingMode)},
            {"isInstrumentRack", g.isInstrumentRack},
            {"chainSelector", g.chainSelector},
            {"lowMidSplitHz", g.lowMidSplitHz},
            {"midHighSplitHz", g.midHighSplitHz},
            {"parallelChains", parArr},
            {"macroSnapshots", snapsArr},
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
        g.routingMode = static_cast<DeviceGroupRoutingMode>(std::clamp(gj.value("routingMode", 0), 0, 2));
        g.isInstrumentRack = gj.value("isInstrumentRack", false);
        g.chainSelector = std::clamp(gj.value("chainSelector", 0.0f), 0.0f, 127.0f);
        g.lowMidSplitHz = std::clamp(gj.value("lowMidSplitHz", 180.0f), 40.0f, 2000.0f);
        g.midHighSplitHz = std::clamp(gj.value("midHighSplitHz", 3200.0f), 400.0f, 14000.0f);
        if (gj.contains("parallelChains") && gj.at("parallelChains").is_array()) {
            for (const auto& pj : gj.at("parallelChains")) {
                ParallelChainModel ch;
                ch.id = pj.value("id", "");
                ch.name = pj.value("name", "Chain");
                ch.gainDb = pj.value("gainDb", 0.0f);
                ch.pan = pj.value("pan", 0.0f);
                ch.mute = pj.value("mute", false);
                ch.solo = pj.value("solo", false);
                ch.chainSelectLow = std::clamp(pj.value("chainSelectLow", 0), 0, 127);
                ch.chainSelectHigh = std::clamp(pj.value("chainSelectHigh", 127), 0, 127);
                ch.keyLow = std::clamp(pj.value("keyLow", 0), 0, 127);
                ch.keyHigh = std::clamp(pj.value("keyHigh", 127), 0, 127);
                ch.velLow = std::clamp(pj.value("velLow", 1), 1, 127);
                ch.velHigh = std::clamp(pj.value("velHigh", 127), 1, 127);
                if (pj.contains("childDevices") && pj.at("childDevices").is_array()) {
                    for (const auto& cdj : pj.at("childDevices")) ch.childDevices.push_back(deserializeSlot(cdj));
                }
                g.parallelChains.push_back(std::move(ch));
            }
        }
        if (gj.contains("macroSnapshots") && gj.at("macroSnapshots").is_array()) {
            for (const auto& snj : gj.at("macroSnapshots")) {
                MacroSnapshotModel sn;
                sn.name = snj.value("name", "A");
                if (snj.contains("macroValues") && snj.at("macroValues").is_array()) {
                    sn.macroValues = snj.at("macroValues").get<std::vector<float>>();
                }
                g.macroSnapshots.push_back(std::move(sn));
            }
        }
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
                mk.modSource = static_cast<ModulatorSource>(
                    std::clamp(mj.value("modSource", 0), 0, static_cast<int>(ModulatorSource::EnvFollower)));
                mk.modTempoSync = mj.value("modTempoSync", true);
                mk.modRateHz = std::clamp(mj.value("modRateHz", 1.0f), 0.01f, 50.0f);
                mk.modSyncBeats = std::clamp(mj.value("modSyncBeats", 1.0f), 0.0625f, 32.0f);
                mk.modDepth = std::clamp(mj.value("modDepth", 0.0f), -1.0f, 1.0f);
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

    auto makeNativeSlot = [](const std::string& id, const std::string& name) {
        PluginSlotModel s;
        s.pluginId = id;
        s.pluginName = name;
        s.formatName = "Native";
        return s;
    };

    auto saveIfMissing = [&](FxRackPreset& r) {
        if (r.macros.empty() && !r.slots.empty()) {
            r.macros.push_back({ "Intensity", 0.5f, { { 0, 0, 0.0f, 1.0f } } });
            r.macros.push_back({ "Tone", 0.5f, { { static_cast<int>(r.slots.size() - 1), 0, 0.0f, 1.0f } } });
            r.macros.push_back({ "Space", 0.5f, { { static_cast<int>(r.slots.size() - 1), 1, 0.0f, 1.0f } } });
            r.macros.push_back({ "Mix", 1.0f, { { 0, 0, 0.0f, 1.0f } } });
        }
        const auto path = dir / (sanitizeFileName(r.name) + ".angeldawrack.json");
        if (!std::filesystem::exists(path, ec)) {
            saveRack(r, path);
        }
    };

    // --- VOCALS ---
    {
        FxRackPreset r;
        r.name = "Astroworld Space Vocal";
        r.category = "Vocal";
        r.slots = {
            makeNativeSlot("angeldaw.angel_tune", "AngelTune"),
            makeNativeSlot("angeldaw.dynamic_eq", "Dynamic EQ"),
            makeNativeSlot("angeldaw.multi_comp", "MultiComp"),
            makeNativeSlot("angeldaw.multi_delay", "MultiDelay"),
            makeNativeSlot("angeldaw.multi_reverb", "MultiReverb")
        };
        r.utility.widthPercent = 112.0f;
        saveIfMissing(r);
    }
    {
        FxRackPreset r;
        r.name = "Crisp R&B Vocal Chain";
        r.category = "Vocal";
        r.slots = {
            makeNativeSlot("angeldaw.noise_gate", "Noise Gate"),
            makeNativeSlot("angeldaw.dynamic_eq", "Dynamic EQ"),
            makeNativeSlot("angeldaw.multi_comp", "MultiComp"),
            makeNativeSlot("angeldaw.tape_color", "Tape Color"),
            makeNativeSlot("angeldaw.multi_reverb", "MultiReverb")
        };
        r.utility.widthPercent = 108.0f;
        saveIfMissing(r);
    }
    {
        FxRackPreset r;
        r.name = "Dark Formant Ad-Lib";
        r.category = "Vocal";
        r.slots = {
            makeNativeSlot("angeldaw.formant_morph", "Formant Morph"),
            makeNativeSlot("angeldaw.roar_distortion", "Roar Distortion"),
            makeNativeSlot("angeldaw.multi_delay", "MultiDelay"),
            makeNativeSlot("angeldaw.multi_reverb", "MultiReverb")
        };
        r.utility.widthPercent = 128.0f;
        saveIfMissing(r);
    }

    // --- DRUMS & 808 ---
    {
        FxRackPreset r;
        r.name = "Hard Trap Drum Bus";
        r.category = "Drums";
        r.slots = {
            makeNativeSlot("angeldaw.transient_shaper", "Transient Shaper"),
            makeNativeSlot("angeldaw.drum_buss", "Drum Buss"),
            makeNativeSlot("angeldaw.ott_multiband", "OTT Multiband"),
            makeNativeSlot("angeldaw.true_peak_limiter", "True Peak Limiter")
        };
        saveIfMissing(r);
    }
    {
        FxRackPreset r;
        r.name = "808 Knock & Mono Sub";
        r.category = "Drums";
        r.slots = {
            makeNativeSlot("angeldaw.transient_shaper", "Transient Shaper"),
            makeNativeSlot("angeldaw.roar_distortion", "Roar Distortion"),
            makeNativeSlot("angeldaw.stereo_imager", "Stereo Imager")
        };
        r.utility.bassMonoEnabled = true;
        r.utility.bassMonoFreqHz = 125.0f;
        saveIfMissing(r);
    }
    {
        FxRackPreset r;
        r.name = "Crunchy SP-1200 Drums";
        r.category = "Drums";
        r.slots = {
            makeNativeSlot("angeldaw.downsampler", "Downsampler"),
            makeNativeSlot("angeldaw.tape_color", "Tape Color"),
            makeNativeSlot("angeldaw.drum_buss", "Drum Buss")
        };
        saveIfMissing(r);
    }

    // --- INSTRUMENTS / SYNTHS ---
    {
        FxRackPreset r;
        r.name = "2077 Dystopia Synth Wash";
        r.category = "Instruments";
        r.slots = {
            makeNativeSlot("angeldaw.tape_color", "Tape Color"),
            makeNativeSlot("angeldaw.modulation_suite", "Modulation Suite"),
            makeNativeSlot("angeldaw.multi_reverb", "MultiReverb"),
            makeNativeSlot("angeldaw.stereo_imager", "Stereo Imager")
        };
        r.utility.widthPercent = 135.0f;
        r.utility.bassMonoEnabled = true;
        r.utility.bassMonoFreqHz = 130.0f;
        saveIfMissing(r);
    }
    {
        FxRackPreset r;
        r.name = "Half-Time Dark Cloud";
        r.category = "Instruments";
        r.slots = {
            makeNativeSlot("angeldaw.half_time", "HalfTime"),
            makeNativeSlot("angeldaw.auto_filter", "AutoFilter"),
            makeNativeSlot("angeldaw.multi_reverb", "MultiReverb")
        };
        r.utility.widthPercent = 125.0f;
        saveIfMissing(r);
    }
    {
        FxRackPreset r;
        r.name = "OTT Synth Hyper-Polish";
        r.category = "Instruments";
        r.slots = {
            makeNativeSlot("angeldaw.dynamic_eq", "Dynamic EQ"),
            makeNativeSlot("angeldaw.ott_multiband", "OTT Multiband"),
            makeNativeSlot("angeldaw.stereo_imager", "Stereo Imager")
        };
        saveIfMissing(r);
    }

    // --- PLUCKS & GUITARS ---
    {
        FxRackPreset r;
        r.name = "Dreamy Pluck & Guitar";
        r.category = "Plucks";
        r.slots = {
            makeNativeSlot("angeldaw.transient_shaper", "Transient Shaper"),
            makeNativeSlot("angeldaw.tape_color", "Tape Color"),
            makeNativeSlot("angeldaw.multi_delay", "MultiDelay"),
            makeNativeSlot("angeldaw.multi_reverb", "MultiReverb")
        };
        r.utility.widthPercent = 122.0f;
        saveIfMissing(r);
    }
    {
        FxRackPreset r;
        r.name = "Hyper-Pop Pluck Shimmer";
        r.category = "Plucks";
        r.slots = {
            makeNativeSlot("angeldaw.phase_disperser", "Phase Disperser"),
            makeNativeSlot("angeldaw.ott_multiband", "OTT Multiband"),
            makeNativeSlot("angeldaw.multi_reverb", "MultiReverb")
        };
        saveIfMissing(r);
    }
    {
        FxRackPreset r;
        r.name = "Vintage Lo-Fi Sample";
        r.category = "Creative";
        r.slots = {
            makeNativeSlot("angeldaw.tape_color", "Tape Color"),
            makeNativeSlot("angeldaw.downsampler", "Downsampler"),
            makeNativeSlot("angeldaw.auto_filter", "AutoFilter"),
            makeNativeSlot("angeldaw.stereo_imager", "Stereo Imager")
        };
        saveIfMissing(r);
    }

    // --- PARALLEL & MULTIBAND RACK TEMPLATES ---
    {
        FxRackPreset r;
        r.name = "Parallel NYC Drum Crush";
        r.category = "Drums";
        DeviceGroupModel grp;
        grp.id = "starter_nyc_crush";
        grp.name = "NYC Drum Crush";
        grp.routingMode = DeviceGroupRoutingMode::Parallel;
        grp.visibleMacroCount = 4;
        grp.ensureDefaultMacros();
        grp.macros[0].name = "Crush Amt";
        grp.macros[1].name = "Punch";
        grp.macros[2].name = "Drive";
        grp.macros[3].name = "Width";
        ParallelChainModel dry;
        dry.id = "ch_dry"; dry.name = "Dry"; dry.gainDb = 0.0f;
        ParallelChainModel wet;
        wet.id = "ch_wet"; wet.name = "Crushed"; wet.gainDb = -6.0f;
        wet.childDevices = {
            makeNativeSlot("angeldaw.ott_multiband", "OTT Multiband"),
            makeNativeSlot("angeldaw.drum_buss", "Drum Buss")
        };
        grp.parallelChains = { dry, wet };
        r.deviceGroups.push_back(grp);
        saveIfMissing(r);
    }
    {
        FxRackPreset r;
        r.name = "Stereo Send Verb & Delay";
        r.category = "Creative";
        DeviceGroupModel grp;
        grp.id = "starter_send_space";
        grp.name = "Send Space";
        grp.routingMode = DeviceGroupRoutingMode::Parallel;
        grp.visibleMacroCount = 4;
        grp.ensureDefaultMacros();
        grp.macros[0].name = "Verb Mix";
        grp.macros[1].name = "Delay Mix";
        grp.macros[2].name = "Decay";
        grp.macros[3].name = "Width";
        ParallelChainModel dry;
        dry.id = "ch_dry"; dry.name = "Dry";
        ParallelChainModel verb;
        verb.id = "ch_verb"; verb.name = "Verb"; verb.gainDb = -9.0f;
        verb.childDevices = { makeNativeSlot("angeldaw.multi_reverb", "MultiReverb") };
        ParallelChainModel dly;
        dly.id = "ch_dly"; dly.name = "Delay"; dly.gainDb = -10.0f;
        dly.childDevices = { makeNativeSlot("angeldaw.multi_delay", "MultiDelay") };
        grp.parallelChains = { dry, verb, dly };
        r.deviceGroups.push_back(grp);
        saveIfMissing(r);
    }
    {
        FxRackPreset r;
        r.name = "3-Band Split Bass Drive";
        r.category = "Instruments";
        DeviceGroupModel grp;
        grp.id = "starter_3band_bass";
        grp.name = "3-Band Bass Drive";
        grp.routingMode = DeviceGroupRoutingMode::MultibandSplit;
        grp.lowMidSplitHz = 140.0f;
        grp.midHighSplitHz = 2800.0f;
        grp.visibleMacroCount = 4;
        grp.ensureDefaultMacros();
        grp.macros[0].name = "Sub Level";
        grp.macros[1].name = "Mid Grit";
        grp.macros[2].name = "Air Width";
        grp.macros[3].name = "Drive";
        ParallelChainModel lo; lo.id = "ch_lo"; lo.name = "Low (Clean)";
        ParallelChainModel mid; mid.id = "ch_mid"; mid.name = "Mid (Drive)";
        mid.childDevices = { makeNativeSlot("angeldaw.roar_distortion", "Roar Distortion") };
        ParallelChainModel hi; hi.id = "ch_hi"; hi.name = "High (Wide)";
        hi.childDevices = { makeNativeSlot("angeldaw.stereo_imager", "Stereo Imager") };
        grp.parallelChains = { lo, mid, hi };
        r.deviceGroups.push_back(grp);
        saveIfMissing(r);
    }
    {
        FxRackPreset r;
        r.name = "Layered Synth + Pad Rack";
        r.category = "Instruments";
        DeviceGroupModel grp;
        grp.id = "starter_inst_layer";
        grp.name = "Layered Synth + Pad";
        grp.routingMode = DeviceGroupRoutingMode::Parallel;
        grp.isInstrumentRack = true;
        grp.visibleMacroCount = 4;
        grp.ensureDefaultMacros();
        grp.macros[0].name = "Brightness";
        grp.macros[1].name = "Pad Blend";
        grp.macros[2].name = "Space";
        grp.macros[3].name = "Warmth";
        auto synthSlot = makeNativeSlot("angeldaw.angel_synth", "AngelSynth");
        synthSlot.isInstrument = true;
        auto sampSlot = makeNativeSlot("angeldaw.quick_sampler", "QuickSampler");
        sampSlot.isInstrument = true;
        ParallelChainModel a; a.id = "ch_a"; a.name = "Synth"; a.childDevices = { synthSlot };
        ParallelChainModel b; b.id = "ch_b"; b.name = "Pad"; b.gainDb = -4.0f; b.childDevices = { sampSlot };
        grp.parallelChains = { a, b };
        r.deviceGroups.push_back(grp);
        saveIfMissing(r);
    }
}

} // namespace angeldaw
