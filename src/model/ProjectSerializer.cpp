#include "ProjectSerializer.h"

#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <fstream>

namespace angeldaw {

using json = nlohmann::json;

namespace {

json serializeKey(const KeySignature& k) {
    return json{
        {"root", ScaleEngine::pitchClassToString(k.root)},
        {"scale", ScaleEngine::scaleTypeToString(k.scale)}
    };
}

KeySignature deserializeKey(const json& j) {
    KeySignature k;
    if (j.contains("root"))  k.root = ScaleEngine::stringToPitchClass(j.at("root").get<std::string>());
    if (j.contains("scale")) k.scale = ScaleEngine::stringToScaleType(j.at("scale").get<std::string>());
    return k;
}

json serializeMidiPerformance(const TrackMidiPerformanceConfig& c) {
    json pads = json::array();
    for (const auto& pad : c.pads) {
        pads.push_back({
            {"degreeOffset", pad.degreeOffset ? json(*pad.degreeOffset) : json(nullptr)},
            {"rootOffsetSemitones", pad.rootOffsetSemitones ? json(*pad.rootOffsetSemitones) : json(nullptr)},
            {"chordShape", pad.chordShape ? json(static_cast<int>(*pad.chordShape)) : json(nullptr)},
            {"chordVoicing", pad.chordVoicing ? json(static_cast<int>(*pad.chordVoicing)) : json(nullptr)}
        });
    }
    return json{
        {"scaleMapEnabled", c.scaleMapEnabled},
        {"followProjectScale", c.followProjectScale},
        {"customRootNote", c.customRootNote},
        {"customScaleId", c.customScaleId},
        {"whiteKeysMapToScale", c.whiteKeysMapToScale},
        {"blackKeyMode", static_cast<int>(c.blackKeyMode)},
        {"chordModeEnabled", c.chordModeEnabled},
        {"chordShape", static_cast<int>(c.chordShape)},
        {"chordVoicing", static_cast<int>(c.chordVoicing)},
        {"padChordsEnabled", c.padChordsEnabled},
        {"padBankMode", static_cast<int>(c.padBankMode)},
        {"progressionPresetIndex", c.progressionPresetIndex},
        {"strumMs", c.strumMs},
        {"humanizePct", c.humanizePct},
        {"recordExpandedChords", c.recordExpandedChords},
        {"pads", pads}
    };
}

TrackMidiPerformanceConfig deserializeMidiPerformance(const json& j) {
    TrackMidiPerformanceConfig c;
    c.scaleMapEnabled = j.value("scaleMapEnabled", c.scaleMapEnabled);
    c.followProjectScale = j.value("followProjectScale", c.followProjectScale);
    c.customRootNote = std::clamp(j.value("customRootNote", c.customRootNote), 0, 11);
    c.customScaleId = std::clamp(j.value("customScaleId", c.customScaleId), 0, 10);
    c.whiteKeysMapToScale = j.value("whiteKeysMapToScale", c.whiteKeysMapToScale);
    c.blackKeyMode = static_cast<BlackKeyMode>(std::clamp(j.value("blackKeyMode", static_cast<int>(c.blackKeyMode)), 0, 2));
    c.chordModeEnabled = j.value("chordModeEnabled", c.chordModeEnabled);
    c.chordShape = static_cast<ChordShape>(std::clamp(j.value("chordShape", static_cast<int>(c.chordShape)), 0, 5));
    c.chordVoicing = static_cast<ChordVoicing>(std::clamp(j.value("chordVoicing", static_cast<int>(c.chordVoicing)), 0, 4));
    c.padChordsEnabled = j.value("padChordsEnabled", c.padChordsEnabled);
    c.padBankMode = static_cast<PadBankMode>(std::clamp(j.value("padBankMode", static_cast<int>(c.padBankMode)), 0, 1));
    c.progressionPresetIndex = std::clamp(j.value("progressionPresetIndex", c.progressionPresetIndex), 0, 3);
    c.strumMs = j.value("strumMs", c.strumMs);
    if (!std::isfinite(c.strumMs)) c.strumMs = 0.0f;
    c.strumMs = std::clamp(c.strumMs, 0.0f, 40.0f);
    c.humanizePct = j.value("humanizePct", c.humanizePct);
    if (!std::isfinite(c.humanizePct)) c.humanizePct = 0.0f;
    c.humanizePct = std::clamp(c.humanizePct, 0.0f, 20.0f);
    c.recordExpandedChords = j.value("recordExpandedChords", c.recordExpandedChords);
    if (j.contains("pads") && j.at("pads").is_array()) {
        const auto& pads = j.at("pads");
        for (size_t i = 0; i < std::min(pads.size(), c.pads.size()); ++i) {
            const auto& p = pads[i];
            if (!p.is_object()) continue;
            auto& dst = c.pads[i];
            if (p.contains("degreeOffset") && !p.at("degreeOffset").is_null())
                dst.degreeOffset = std::clamp(p.at("degreeOffset").get<int>(), -128, 128);
            if (p.contains("rootOffsetSemitones") && !p.at("rootOffsetSemitones").is_null())
                dst.rootOffsetSemitones = std::clamp(p.at("rootOffsetSemitones").get<int>(), -127, 127);
            if (p.contains("chordShape") && !p.at("chordShape").is_null())
                dst.chordShape = static_cast<ChordShape>(std::clamp(p.at("chordShape").get<int>(), 0, 5));
            if (p.contains("chordVoicing") && !p.at("chordVoicing").is_null())
                dst.chordVoicing = static_cast<ChordVoicing>(std::clamp(p.at("chordVoicing").get<int>(), 0, 4));
        }
    }
    return c;
}

json serializeUtility(const UtilityParameters& u) {
    return json{
        {"gainDb", u.gainDb},
        {"widthPercent", u.widthPercent},
        {"mono", u.mono},
        {"bassMonoEnabled", u.bassMonoEnabled},
        {"bassMonoFreqHz", u.bassMonoFreqHz},
        {"bassMonoListening", u.bassMonoListening},
        {"invertPhaseL", u.invertPhaseL},
        {"invertPhaseR", u.invertPhaseR},
        {"pan", u.pan},
        {"channelMode", static_cast<int>(u.channelMode)},
        {"stereoMode", static_cast<int>(u.stereoMode)},
        {"midSidePercent", u.midSidePercent},
        {"dcFilterEnabled", u.dcFilterEnabled},
        {"mute", u.mute},
        {"collapsed", u.collapsed}
    };
}

UtilityParameters deserializeUtility(const json& j) {
    UtilityParameters u;
    if (j.contains("gainDb"))            u.gainDb = j.at("gainDb").get<float>();
    if (j.contains("widthPercent"))      u.widthPercent = j.at("widthPercent").get<float>();
    if (j.contains("mono"))              u.mono = j.at("mono").get<bool>();
    if (j.contains("bassMonoEnabled"))   u.bassMonoEnabled = j.at("bassMonoEnabled").get<bool>();
    if (j.contains("bassMonoFreqHz"))    u.bassMonoFreqHz = j.at("bassMonoFreqHz").get<float>();
    if (j.contains("bassMonoListening")) u.bassMonoListening = j.at("bassMonoListening").get<bool>();
    if (j.contains("invertPhaseL"))      u.invertPhaseL = j.at("invertPhaseL").get<bool>();
    if (j.contains("invertPhaseR"))      u.invertPhaseR = j.at("invertPhaseR").get<bool>();
    if (j.contains("pan"))               u.pan = j.at("pan").get<float>();
    if (j.contains("channelMode"))       u.channelMode = static_cast<UtilityChannelMode>(std::clamp(j.at("channelMode").get<int>(), 0, 3));
    if (j.contains("stereoMode"))        u.stereoMode = static_cast<UtilityStereoMode>(std::clamp(j.at("stereoMode").get<int>(), 0, 1));
    if (j.contains("midSidePercent"))    u.midSidePercent = j.at("midSidePercent").get<float>();
    if (j.contains("dcFilterEnabled"))   u.dcFilterEnabled = j.at("dcFilterEnabled").get<bool>();
    if (j.contains("mute"))              u.mute = j.at("mute").get<bool>();
    if (j.contains("collapsed"))         u.collapsed = j.at("collapsed").get<bool>();
    return u;
}

json serializePluginSlots(const std::vector<PluginSlotModel>& slots) {
    json pluginsArr = json::array();
    for (const auto& p : slots) {
        pluginsArr.push_back({
            {"slotId", p.slotId},
            {"pluginId", p.pluginId},
            {"pluginName", p.pluginName},
            {"formatName", p.formatName},
            {"isInstrument", p.isInstrument},
            {"bypassed", p.bypassed},
            {"collapsed", p.collapsed},
            {"poppedOut", p.poppedOut},
            {"stateBase64", p.stateBase64},
            {"pinnedParamIndices", p.pinnedParamIndices},
            {"sidechainSourceTrackId", p.sidechainSourceTrackId},
            {"sidechainGainDb", p.sidechainGainDb}
        });
    }
    return pluginsArr;
}

std::vector<PluginSlotModel> deserializePluginSlots(const json& arr) {
    std::vector<PluginSlotModel> out;
    if (!arr.is_array()) return out;
    for (const auto& pj : arr) {
        PluginSlotModel p;
        p.slotId = pj.value("slotId", "");
        p.pluginId = pj.value("pluginId", "");
        p.pluginName = pj.value("pluginName", "");
        p.formatName = pj.value("formatName", "VST3");
        p.isInstrument = pj.value("isInstrument", false);
        p.bypassed = pj.value("bypassed", false);
        p.collapsed = pj.value("collapsed", false);
        p.poppedOut = pj.value("poppedOut", false);
        p.stateBase64 = pj.value("stateBase64", "");
        if (pj.contains("pinnedParamIndices") && pj.at("pinnedParamIndices").is_array()) {
            p.pinnedParamIndices = pj.at("pinnedParamIndices").get<std::vector<int>>();
        }
        p.sidechainSourceTrackId = pj.value("sidechainSourceTrackId", "");
        p.sidechainGainDb = pj.value("sidechainGainDb", 0.0f);
        out.push_back(std::move(p));
    }
    return out;
}

json serializeDeviceGroups(const std::vector<DeviceGroupModel>& groups) {
    json groupsArr = json::array();
    for (const auto& g : groups) {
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
            parArr.push_back({
                {"id", ch.id}, {"name", ch.name}, {"gainDb", ch.gainDb}, {"pan", ch.pan},
                {"mute", ch.mute}, {"solo", ch.solo},
                {"chainSelectLow", ch.chainSelectLow}, {"chainSelectHigh", ch.chainSelectHigh},
                {"keyLow", ch.keyLow}, {"keyHigh", ch.keyHigh},
                {"velLow", ch.velLow}, {"velHigh", ch.velHigh},
                {"childDevices", serializePluginSlots(ch.childDevices)}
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
            {"childDevices", serializePluginSlots(g.childDevices)},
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
                if (pj.contains("childDevices")) ch.childDevices = deserializePluginSlots(pj.at("childDevices"));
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
        if (gj.contains("childDevices")) {
            g.childDevices = deserializePluginSlots(gj.at("childDevices"));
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

json serializeMidiClip(const MidiClip& mc) {
    json notesArr = json::array();
    for (const auto& n : mc.notes) {
        notesArr.push_back({
            {"id", n.id},
            {"pitch", n.pitch},
            {"startBeat", n.startBeat},
            {"lengthBeats", n.lengthBeats},
            {"velocity", n.velocity},
            {"pan", n.pan},
            {"finePitchSemitones", n.finePitchSemitones},
            {"muted", n.muted},
            {"slide", n.slide},
            {"portamento", n.portamento}
        });
    }
    json ccArr = json::array();
    for (const auto& cc : mc.ccEvents) {
        ccArr.push_back({
            {"id", cc.id},
            {"controller", cc.controller},
            {"beat", cc.beat},
            {"value", cc.value}
        });
    }
    return json{
        {"id", mc.id},
        {"sourceId", mc.sourceId},
        {"name", mc.name},
        {"startBeat", mc.startBeat},
        {"lengthBeats", mc.lengthBeats},
        {"offsetBeats", mc.offsetBeats},
        {"loopLengthBeats", mc.loopLengthBeats},
        {"muted", mc.muted},
        {"scaleAdherenceEnabled", mc.scaleAdherenceEnabled},
        {"sourceKey", serializeKey(mc.sourceKey)},
        {"notes", notesArr},
        {"ccEvents", ccArr},
        {"swingPercent", mc.swingPercent},
        {"grooveId", mc.grooveId},
        {"colorHex", mc.colorHex}
    };
}

MidiClip deserializeMidiClip(const json& mj) {
    MidiClip mc;
    mc.id = mj.value("id", "");
    mc.sourceId = mj.value("sourceId", "");
    mc.name = mj.value("name", "MIDI");
    mc.startBeat = mj.value("startBeat", 0.0);
    mc.lengthBeats = mj.value("lengthBeats", 4.0);
    mc.offsetBeats = mj.value("offsetBeats", 0.0);
    mc.loopLengthBeats = mj.value("loopLengthBeats", 0.0);
    mc.muted = mj.value("muted", false);
    mc.scaleAdherenceEnabled = mj.value("scaleAdherenceEnabled", true);
    if (mj.contains("sourceKey")) mc.sourceKey = deserializeKey(mj.at("sourceKey"));
    if (mj.contains("notes")) {
        for (const auto& nj : mj.at("notes")) {
            MidiNote note;
            note.id = nj.value("id", "");
            note.pitch = nj.value("pitch", 60);
            note.startBeat = nj.value("startBeat", 0.0);
            note.lengthBeats = nj.value("lengthBeats", 1.0);
            note.velocity = nj.value("velocity", 0.8f);
            note.pan = nj.value("pan", 0.0f);
            note.finePitchSemitones = nj.value("finePitchSemitones", 0.0f);
            note.muted = nj.value("muted", false);
            note.slide = nj.value("slide", nj.value("isSlideNote", false));
            note.portamento = nj.value("portamento", false);
            mc.notes.push_back(std::move(note));
        }
    }
    if (mj.contains("ccEvents")) {
        for (const auto& cj : mj.at("ccEvents")) {
            MidiCCPoint pt;
            pt.id = cj.value("id", "");
            pt.controller = cj.value("controller", 64);
            pt.beat = cj.value("beat", 0.0);
            pt.value = cj.value("value", 0.0f);
            mc.ccEvents.push_back(std::move(pt));
        }
    }
    mc.swingPercent = mj.value("swingPercent", -1.0f);
    mc.grooveId = mj.value("grooveId", "");
    mc.colorHex = mj.value("colorHex", "");
    return mc;
}

json serializeDrumRack(const DrumRackModel& dr) {
    json slotsArr = json::array();
    for (const auto& s : dr.slots) {
        slotsArr.push_back({
            {"slotId", s.slotId},
            {"name", s.name},
            {"colorHex", s.colorHex},
            {"midiNote", s.midiNote},
            {"sourceType", static_cast<int>(s.sourceType)},
            {"drumSynth", {
                {"model", static_cast<int>(s.drumSynth.model)},
                {"presetName", s.drumSynth.presetName},
                {"tuneSemis", s.drumSynth.tuneSemis},
                {"decayMs", s.drumSynth.decayMs},
                {"punch", s.drumSynth.punch},
                {"tone", s.drumSynth.tone},
                {"grit", s.drumSynth.grit},
                {"gainDb", s.drumSynth.gainDb},
                {"character", s.drumSynth.character},
                {"gritMode", s.drumSynth.gritMode},
                {"stereoWidth", s.drumSynth.stereoWidth}
            }},
            {"sampleFilePath", s.sampleFilePath},
            {"sampleStartNorm", s.sampleStartNorm},
            {"sampleEndNorm", s.sampleEndNorm},
            {"sampleAttackMs", s.sampleAttackMs},
            {"sampleDecayMs", s.sampleDecayMs},
            {"sampleReverse", s.sampleReverse},
            {"sampleOneShot", s.sampleOneShot},
            {"instrumentPluginId", s.instrumentPluginId},
            {"instrumentSlotId", s.instrumentSlotId},
            {"mute", s.mute},
            {"solo", s.solo},
            {"gainDb", s.gainDb},
            {"pan", s.pan},
            {"pitchSemitones", s.pitchSemitones},
            {"chokeGroup", s.chokeGroup},
            {"rollSubdivision", s.rollSubdivision},
            {"fxSlots", serializePluginSlots(s.fxSlots)}
        });
    }
    return json{
        {"enabled", dr.enabled},
        {"baseMidiNote", dr.baseMidiNote},
        {"patternLengthBars", dr.patternLengthBars},
        {"swingPercent", dr.swingPercent},
        {"globalVelocity", dr.globalVelocity},
        {"autoMapControllerPads", dr.autoMapControllerPads},
        {"collapsed", dr.collapsed},
        {"slots", slotsArr},
        {"rackFxSlots", serializePluginSlots(dr.rackFxSlots)},
        {"rackUtility", serializeUtility(dr.rackUtility)}
    };
}

DrumRackModel deserializeDrumRack(const json& dj) {
    DrumRackModel dr;
    dr.enabled = dj.value("enabled", false);
    dr.baseMidiNote = dj.value("baseMidiNote", 36);
    dr.patternLengthBars = std::clamp(dj.value("patternLengthBars", 1), 1, 4);
    dr.swingPercent = dj.value("swingPercent", 0.0f);
    dr.globalVelocity = dj.value("globalVelocity", 0.85f);
    dr.autoMapControllerPads = dj.value("autoMapControllerPads", true);
    dr.collapsed = dj.value("collapsed", false);
    if (dj.contains("slots") && dj.at("slots").is_array()) {
        for (const auto& sj : dj.at("slots")) {
            DrumSlotModel s;
            s.slotId = sj.value("slotId", "");
            s.name = sj.value("name", "Drum");
            s.colorHex = sj.value("colorHex", "#E09F3E");
            s.midiNote = sj.value("midiNote", 36);
            s.sampleFilePath = sj.value("sampleFilePath", "");
            if (sj.contains("sourceType")) {
                s.sourceType = static_cast<PadSourceType>(std::clamp(sj.value("sourceType", 1), 0, 1));
            } else {
                s.sourceType = s.sampleFilePath.empty() ? PadSourceType::DrumSynth : PadSourceType::Sample;
            }
            if (sj.contains("drumSynth") && sj.at("drumSynth").is_object()) {
                const auto& ds = sj.at("drumSynth");
                s.drumSynth.model = static_cast<DrumSynthModel>(std::clamp(ds.value("model", 0), 0, static_cast<int>(DrumSynthModel::Count) - 1));
                s.drumSynth.presetName = ds.value("presetName", "");
                s.drumSynth.tuneSemis = ds.value("tuneSemis", 0.0f);
                s.drumSynth.decayMs = ds.value("decayMs", 350.0f);
                s.drumSynth.punch = ds.value("punch", 65.0f);
                s.drumSynth.tone = ds.value("tone", 50.0f);
                s.drumSynth.grit = ds.value("grit", 20.0f);
                s.drumSynth.gainDb = ds.value("gainDb", 0.0f);
                s.drumSynth.character = std::clamp(ds.value("character", 0), 0, 2);
                s.drumSynth.gritMode = std::clamp(ds.value("gritMode", 0), 0, 2);
                s.drumSynth.stereoWidth = std::clamp(ds.value("stereoWidth", 0.0f), 0.0f, 100.0f);
            }
            s.sampleStartNorm = sj.value("sampleStartNorm", 0.0f);
            s.sampleEndNorm = sj.value("sampleEndNorm", 1.0f);
            s.sampleAttackMs = sj.value("sampleAttackMs", 0.5f);
            s.sampleDecayMs = sj.value("sampleDecayMs", 800.0f);
            s.sampleReverse = sj.value("sampleReverse", false);
            s.sampleOneShot = sj.value("sampleOneShot", true);
            s.instrumentPluginId = sj.value("instrumentPluginId", "");
            s.instrumentSlotId = sj.value("instrumentSlotId", "");
            s.mute = sj.value("mute", false);
            s.solo = sj.value("solo", false);
            s.gainDb = sj.value("gainDb", 0.0f);
            s.pan = sj.value("pan", 0.0f);
            s.pitchSemitones = sj.value("pitchSemitones", 0.0f);
            s.chokeGroup = sj.value("chokeGroup", 0);
            s.rollSubdivision = sj.value("rollSubdivision", 16);
            if (sj.contains("fxSlots")) s.fxSlots = deserializePluginSlots(sj.at("fxSlots"));
            dr.slots.push_back(std::move(s));
        }
    }
    if (dj.contains("rackFxSlots")) dr.rackFxSlots = deserializePluginSlots(dj.at("rackFxSlots"));
    if (dj.contains("rackUtility")) dr.rackUtility = deserializeUtility(dj.at("rackUtility"));
    return dr;
}

json serializeTrack(const TrackModel& t) {
    json sendsArr = json::array();
    for (const auto& s : t.sends) {
        sendsArr.push_back({
            {"returnTrackId", s.returnTrackId},
            {"levelDb", s.levelDb},
            {"preFader", s.preFader}
        });
    }

    json pluginsArr = serializePluginSlots(t.pluginSlots);

    json audioClipsArr = json::array();
    for (const auto& ac : t.audioClips) {
        json markersArr = json::array();
        for (const auto& m : ac.warpMarkers) {
            markersArr.push_back({
                {"sourceSample", m.sourceSample},
                {"beatPosition", m.beatPosition},
                {"isAutoDetected", m.isAutoDetected}
            });
        }
        json segmentsArr = json::array();
        for (const auto& seg : ac.segments) {
            segmentsArr.push_back({
                {"id", seg.id},
                {"startBeat", seg.startBeat},
                {"lengthBeats", seg.lengthBeats},
                {"sourceOffsetBeats", seg.sourceOffsetBeats},
                {"reversed", seg.reversed},
                {"muted", seg.muted},
                {"gainDb", seg.gainDb},
                {"pitchSemitones", seg.pitchSemitones}
            });
        }
        audioClipsArr.push_back({
            {"id", ac.id},
            {"sourceId", ac.sourceId},
            {"name", ac.name},
            {"relativeFilePath", ac.relativeFilePath},
            {"startBeat", ac.startBeat},
            {"lengthBeats", ac.lengthBeats},
            {"offsetBeats", ac.offsetBeats},
            {"loopLengthBeats", ac.loopLengthBeats},
            {"warped", ac.warped},
            {"looped", ac.looped},
            {"reversed", ac.reversed},
            {"muted", ac.muted},
            {"fadeInBeats", ac.fadeInBeats},
            {"fadeOutBeats", ac.fadeOutBeats},
            {"warpMode", warpModeToString(ac.warpMode)},
            {"sourceBpm", ac.sourceBpm},
            {"detectedBpm", ac.detectedBpm},
            {"warpMarkers", markersArr},
            {"segments", segmentsArr},
            {"scaleAdherenceEnabled", ac.scaleAdherenceEnabled},
            {"detectedKey", serializeKey(ac.detectedKey)},
            {"hasSourceKeyOverride", ac.hasSourceKeyOverride},
            {"sourceKeyOverride", serializeKey(ac.sourceKeyOverride)},
            {"pitchSemitones", ac.pitchSemitones},
            {"gainDb", ac.gainDb},
            {"colorHex", ac.colorHex},
            {"tuning", [&]() {
                json tj;
                tj["enabled"] = ac.tuning.enabled;
                tj["globalPitchCenter"] = ac.tuning.globalPitchCenter;
                tj["globalPitchDrift"] = ac.tuning.globalPitchDrift;
                tj["analyzedKeyRootMidi"] = ac.tuning.analyzedKeyRootMidi;
                tj["analyzedScaleType"] = ac.tuning.analyzedScaleType;
                json ba = json::array();
                for (const auto& b : ac.tuning.blobs) {
                    ba.push_back({
                        {"id", b.id},
                        {"startSample", b.startSample},
                        {"endSample", b.endSample},
                        {"detectedMidiPitch", b.detectedMidiPitch},
                        {"editedMidiPitch", b.editedMidiPitch},
                        {"pitchDriftAmount", b.pitchDriftAmount},
                        {"vibratoDepth", b.vibratoDepth},
                        {"transitionSpeedMs", b.transitionSpeedMs},
                        {"formantShiftSt", b.formantShiftSt},
                        {"gainDb", b.gainDb},
                        {"meanRms", b.meanRms},
                        {"isVoiced", b.isVoiced},
                        {"pitchCurveCents", b.pitchCurveCents}
                    });
                }
                tj["blobs"] = ba;
                return tj;
            }()}
        });
    }

    json midiClipsArr = json::array();
    for (const auto& mc : t.midiClips) {
        midiClipsArr.push_back(serializeMidiClip(mc));
    }

    json autoArr = json::array();
    for (const auto& pt : t.volumeAutomation) {
        autoArr.push_back({
            {"beat", pt.beat},
            {"value", pt.value},
            {"curveTension", pt.curveTension},
            {"curveShape", static_cast<int>(pt.curveShape)}
        });
    }

    json panAutoArr = json::array();
    for (const auto& pt : t.panAutomation) {
        panAutoArr.push_back({
            {"beat", pt.beat},
            {"value", pt.value},
            {"curveTension", pt.curveTension},
            {"curveShape", static_cast<int>(pt.curveShape)}
        });
    }

    json autoLanesArr = json::array();
    for (const auto& lane : t.automationLanes) {
        json pts = json::array();
        for (const auto& pt : lane.points) pts.push_back({ {"beat", pt.beat}, {"value", pt.value} });
        autoLanesArr.push_back({
            {"id", lane.id},
            {"targetType", static_cast<int>(lane.targetType)},
            {"targetSlotId", lane.targetSlotId},
            {"paramIndex", lane.paramIndex},
            {"displayName", lane.displayName},
            {"minValue", lane.minValue},
            {"maxValue", lane.maxValue},
            {"points", pts}
        });
    }

    json macrosArr = json::array();
    for (const auto& m : t.macros) {
        json mps = json::array();
        for (const auto& mp : m.mappings) {
            mps.push_back({ {"slotIndex", mp.slotIndex}, {"paramIndex", mp.paramIndex}, {"minVal", mp.minVal}, {"maxVal", mp.maxVal} });
        }
        macrosArr.push_back({ {"name", m.name}, {"value", m.value}, {"mappings", mps} });
    }

    json takeLanesArr = json::array();
    for (const auto& tl : t.takeLanes) {
        json tlAudioArr = json::array();
        for (const auto& ac : tl.audioClips) {
            json markersArr = json::array();
            for (const auto& m : ac.warpMarkers) {
                markersArr.push_back({
                    {"sourceSample", m.sourceSample},
                    {"beatPosition", m.beatPosition},
                    {"isAutoDetected", m.isAutoDetected}
                });
            }
            tlAudioArr.push_back({
                {"id", ac.id},
                {"sourceId", ac.sourceId},
                {"name", ac.name},
                {"relativeFilePath", ac.relativeFilePath},
                {"startBeat", ac.startBeat},
                {"lengthBeats", ac.lengthBeats},
                {"offsetBeats", ac.offsetBeats},
                {"loopLengthBeats", ac.loopLengthBeats},
                {"warped", ac.warped},
                {"looped", ac.looped},
                {"reversed", ac.reversed},
                {"muted", ac.muted},
                {"fadeInBeats", ac.fadeInBeats},
                {"fadeOutBeats", ac.fadeOutBeats},
                {"warpMode", warpModeToString(ac.warpMode)},
                {"sourceBpm", ac.sourceBpm},
                {"detectedBpm", ac.detectedBpm},
                {"warpMarkers", markersArr},
                {"scaleAdherenceEnabled", ac.scaleAdherenceEnabled},
                {"detectedKey", serializeKey(ac.detectedKey)},
                {"hasSourceKeyOverride", ac.hasSourceKeyOverride},
                {"sourceKeyOverride", serializeKey(ac.sourceKeyOverride)},
                {"pitchSemitones", ac.pitchSemitones},
                {"gainDb", ac.gainDb},
                {"colorHex", ac.colorHex}
            });
        }
        json tlMidiArr = json::array();
        for (const auto& mc : tl.midiClips) {
            tlMidiArr.push_back(serializeMidiClip(mc));
        }
        takeLanesArr.push_back({
            {"id", tl.id},
            {"name", tl.name},
            {"colorHex", tl.colorHex},
            {"auditionSolo", tl.auditionSolo},
            {"audioClips", tlAudioArr},
            {"midiClips", tlMidiArr}
        });
    }

    json compRegionsArr = json::array();
    for (const auto& cr : t.compRegions) {
        compRegionsArr.push_back({
            {"id", cr.id},
            {"takeLaneId", cr.takeLaneId},
            {"startBeat", cr.startBeat},
            {"endBeat", cr.endBeat},
            {"crossfadeMs", cr.crossfadeMs}
        });
    }

    return json{
        {"id", t.id},
        {"name", t.name},
        {"type", trackTypeToString(t.type)},
        {"colorHex", t.colorHex},
        {"parentGroupId", t.parentGroupId},
        {"folded", t.folded},
        {"mute", t.mute},
        {"solo", t.solo},
        {"recordArm", t.recordArm},
        {"monitorMode", static_cast<int>(t.monitorMode)},
        {"audioInputChannel", t.audioInputChannel},
        {"midiInputDevice", t.midiInputDevice},
        {"scaleAwarenessEnabled", t.scaleAwarenessEnabled},
        {"midiPerformance", serializeMidiPerformance(t.midiPerformance)},
        {"inputGainDb", t.inputGainDb},
        {"volumeDb", t.volumeDb},
        {"pan", t.pan},
        {"heightPx", t.heightPx},
        {"sends", sendsArr},
        {"pluginSlots", pluginsArr},
        {"deviceGroups", serializeDeviceGroups(t.deviceGroups)},
        {"utility", serializeUtility(t.utility)},
        {"macros", macrosArr},
        {"drumRack", serializeDrumRack(t.drumRack)},
        {"instrumentCollapsed", t.instrumentCollapsed},
        {"takeLanesExpanded", t.takeLanesExpanded},
        {"takeLanes", takeLanesArr},
        {"compRegions", compRegionsArr},
        {"audioClips", audioClipsArr},
        {"midiClips", midiClipsArr},
        {"volumeAutomation", autoArr},
        {"panAutomation", panAutoArr},
        {"automationLanes", autoLanesArr}
    };
}

TrackModel deserializeTrack(const json& j) {
    TrackModel t;
    t.id = j.value("id", "");
    t.name = j.value("name", "Track");
    t.type = stringToTrackType(j.value("type", "Audio"));
    t.colorHex = j.value("colorHex", "#5A7D7C");
    t.parentGroupId = j.value("parentGroupId", "");
    t.folded = j.value("folded", false);
    t.mute = j.value("mute", false);
    t.solo = j.value("solo", false);
    t.recordArm = j.value("recordArm", false);
    t.monitorMode = static_cast<MonitorMode>(j.value("monitorMode", 1));
    t.audioInputChannel = j.value("audioInputChannel", "Stereo In 1/2");
    t.midiInputDevice = j.value("midiInputDevice", "All Ins");
    t.scaleAwarenessEnabled = j.value("scaleAwarenessEnabled", true);
    if (j.contains("midiPerformance") && j.at("midiPerformance").is_object())
        t.midiPerformance = deserializeMidiPerformance(j.at("midiPerformance"));
    t.inputGainDb = std::clamp(j.value("inputGainDb", 0.0f), -24.0f, 24.0f);
    t.volumeDb = j.value("volumeDb", 0.0f);
    t.pan = j.value("pan", 0.0f);
    const int defaultH = (t.type == TrackType::Audio || t.type == TrackType::Midi) ? 76 : 52;
    t.heightPx = std::clamp(j.value("heightPx", defaultH), 36, 160);

    if (j.contains("sends")) {
        for (const auto& sj : j.at("sends")) {
            SendState s;
            s.returnTrackId = sj.value("returnTrackId", "");
            s.levelDb = sj.value("levelDb", -60.0f);
            s.preFader = sj.value("preFader", false);
            t.sends.push_back(std::move(s));
        }
    }

    if (j.contains("pluginSlots")) {
        t.pluginSlots = deserializePluginSlots(j.at("pluginSlots"));
    }

    if (j.contains("deviceGroups")) {
        t.deviceGroups = deserializeDeviceGroups(j.at("deviceGroups"));
    }

    if (j.contains("utility")) {
        t.utility = deserializeUtility(j.at("utility"));
    }

    if (j.contains("audioClips")) {
        for (const auto& aj : j.at("audioClips")) {
            AudioClip ac;
            ac.id = aj.value("id", "");
            ac.sourceId = aj.value("sourceId", "");
            ac.name = aj.value("name", "Audio");
            ac.relativeFilePath = aj.value("relativeFilePath", "");
            std::replace(ac.relativeFilePath.begin(), ac.relativeFilePath.end(), '\\', '/');
            ac.startBeat = aj.value("startBeat", 0.0);
            ac.lengthBeats = aj.value("lengthBeats", 4.0);
            ac.offsetBeats = aj.value("offsetBeats", 0.0);
            ac.loopLengthBeats = aj.value("loopLengthBeats", 0.0);
            ac.warped = aj.value("warped", true);
            ac.looped = aj.value("looped", true);
            ac.reversed = aj.value("reversed", false);
            ac.muted = aj.value("muted", false);
            ac.fadeInBeats = aj.value("fadeInBeats", 0.0);
            ac.fadeOutBeats = aj.value("fadeOutBeats", 0.0);
            ac.warpMode = stringToWarpMode(aj.value("warpMode", "Complex"));
            ac.sourceBpm = aj.value("sourceBpm", 120.0);
            ac.detectedBpm = aj.value("detectedBpm", ac.sourceBpm);
            if (aj.contains("warpMarkers")) {
                for (const auto& mj : aj.at("warpMarkers")) {
                    ac.warpMarkers.push_back({
                        mj.value("sourceSample", int64_t{0}),
                        mj.value("beatPosition", 0.0),
                        mj.value("isAutoDetected", true)
                    });
                }
            }
            if (aj.contains("segments")) {
                for (const auto& sj : aj.at("segments")) {
                    AudioSegment seg;
                    seg.id = sj.value("id", "");
                    seg.startBeat = sj.value("startBeat", 0.0);
                    seg.lengthBeats = sj.value("lengthBeats", 0.0);
                    seg.sourceOffsetBeats = sj.value("sourceOffsetBeats", 0.0);
                    seg.reversed = sj.value("reversed", false);
                    seg.muted = sj.value("muted", false);
                    seg.gainDb = sj.value("gainDb", 0.0f);
                    seg.pitchSemitones = sj.value("pitchSemitones", 0);
                    ac.segments.push_back(std::move(seg));
                }
            }
            ac.scaleAdherenceEnabled = aj.value("scaleAdherenceEnabled", true);
            if (aj.contains("detectedKey")) ac.detectedKey = deserializeKey(aj.at("detectedKey"));
            ac.hasSourceKeyOverride = aj.value("hasSourceKeyOverride", false);
            if (aj.contains("sourceKeyOverride")) ac.sourceKeyOverride = deserializeKey(aj.at("sourceKeyOverride"));
            ac.pitchSemitones = aj.value("pitchSemitones", 0);
            ac.gainDb = aj.value("gainDb", 0.0f);
            ac.colorHex = aj.value("colorHex", "");
            if (aj.contains("tuning") && aj.at("tuning").is_object()) {
                const auto& tj = aj.at("tuning");
                ac.tuning.enabled = tj.value("enabled", false);
                ac.tuning.globalPitchCenter = tj.value("globalPitchCenter", 0.0f);
                ac.tuning.globalPitchDrift = tj.value("globalPitchDrift", 0.0f);
                ac.tuning.analyzedKeyRootMidi = tj.value("analyzedKeyRootMidi", 0);
                ac.tuning.analyzedScaleType = tj.value("analyzedScaleType", 0);
                if (tj.contains("blobs") && tj.at("blobs").is_array()) {
                    for (const auto& bj : tj.at("blobs")) {
                        VocalNoteBlob b;
                        b.id = bj.value("id", "");
                        b.startSample = bj.value("startSample", int64_t{0});
                        b.endSample = bj.value("endSample", int64_t{0});
                        b.detectedMidiPitch = bj.value("detectedMidiPitch", 60.0f);
                        b.editedMidiPitch = bj.value("editedMidiPitch", 60.0f);
                        b.pitchDriftAmount = bj.value("pitchDriftAmount", 1.0f);
                        b.vibratoDepth = bj.value("vibratoDepth", 1.0f);
                        b.transitionSpeedMs = bj.value("transitionSpeedMs", 25.0f);
                        b.formantShiftSt = bj.value("formantShiftSt", 0.0f);
                        b.gainDb = bj.value("gainDb", 0.0f);
                        b.meanRms = bj.value("meanRms", 0.1f);
                        b.isVoiced = bj.value("isVoiced", true);
                        if (bj.contains("pitchCurveCents") && bj.at("pitchCurveCents").is_array()) {
                            for (const auto& cv : bj.at("pitchCurveCents")) {
                                b.pitchCurveCents.push_back(cv.get<float>());
                            }
                        }
                        ac.tuning.blobs.push_back(std::move(b));
                    }
                }
            }
            t.audioClips.push_back(std::move(ac));
        }
    }

    if (j.contains("midiClips")) {
        for (const auto& mj : j.at("midiClips")) {
            t.midiClips.push_back(deserializeMidiClip(mj));
        }
    }

    if (j.contains("macros") && j.at("macros").is_array()) {
        for (const auto& mj : j.at("macros")) {
            FxRackMacro m;
            m.name = mj.value("name", "Macro");
            m.value = mj.value("value", 0.5f);
            if (mj.contains("mappings")) {
                for (const auto& mpj : mj.at("mappings")) {
                    m.mappings.push_back({ mpj.value("slotIndex", 0), mpj.value("paramIndex", 0), mpj.value("minVal", 0.0f), mpj.value("maxVal", 1.0f) });
                }
            }
            t.macros.push_back(std::move(m));
        }
    }
    if (j.contains("drumRack")) {
        t.drumRack = deserializeDrumRack(j.at("drumRack"));
    }
    t.instrumentCollapsed = j.value("instrumentCollapsed", false);
    t.takeLanesExpanded = j.value("takeLanesExpanded", false);

    if (j.contains("takeLanes") && j.at("takeLanes").is_array()) {
        for (const auto& tlj : j.at("takeLanes")) {
            TakeLane tl;
            tl.id = tlj.value("id", "");
            tl.name = tlj.value("name", "Take");
            tl.colorHex = tlj.value("colorHex", "");
            tl.auditionSolo = tlj.value("auditionSolo", false);
            if (tlj.contains("audioClips") && tlj.at("audioClips").is_array()) {
                for (const auto& aj : tlj.at("audioClips")) {
                    AudioClip ac;
                    ac.id = aj.value("id", "");
                    ac.sourceId = aj.value("sourceId", "");
                    ac.name = aj.value("name", "Audio");
                    ac.relativeFilePath = aj.value("relativeFilePath", "");
                    std::replace(ac.relativeFilePath.begin(), ac.relativeFilePath.end(), '\\', '/');
                    ac.startBeat = aj.value("startBeat", 0.0);
                    ac.lengthBeats = aj.value("lengthBeats", 4.0);
                    ac.offsetBeats = aj.value("offsetBeats", 0.0);
                    ac.loopLengthBeats = aj.value("loopLengthBeats", 0.0);
                    ac.warped = aj.value("warped", true);
                    ac.looped = aj.value("looped", true);
                    ac.reversed = aj.value("reversed", false);
                    ac.muted = aj.value("muted", false);
                    ac.fadeInBeats = aj.value("fadeInBeats", 0.0);
                    ac.fadeOutBeats = aj.value("fadeOutBeats", 0.0);
                    ac.warpMode = stringToWarpMode(aj.value("warpMode", "Complex"));
                    ac.sourceBpm = aj.value("sourceBpm", 120.0);
                    ac.detectedBpm = aj.value("detectedBpm", ac.sourceBpm);
                    if (aj.contains("warpMarkers")) {
                        for (const auto& mj : aj.at("warpMarkers")) {
                            ac.warpMarkers.push_back({
                                mj.value("sourceSample", int64_t{0}),
                                mj.value("beatPosition", 0.0),
                                mj.value("isAutoDetected", true)
                            });
                        }
                    }
                    ac.scaleAdherenceEnabled = aj.value("scaleAdherenceEnabled", true);
                    if (aj.contains("detectedKey")) ac.detectedKey = deserializeKey(aj.at("detectedKey"));
                    ac.hasSourceKeyOverride = aj.value("hasSourceKeyOverride", false);
                    if (aj.contains("sourceKeyOverride")) ac.sourceKeyOverride = deserializeKey(aj.at("sourceKeyOverride"));
                    ac.pitchSemitones = aj.value("pitchSemitones", 0);
                    ac.gainDb = aj.value("gainDb", 0.0f);
                    ac.colorHex = aj.value("colorHex", "");
                    tl.audioClips.push_back(std::move(ac));
                }
            }
            if (tlj.contains("midiClips") && tlj.at("midiClips").is_array()) {
                for (const auto& mj : tlj.at("midiClips")) {
                    tl.midiClips.push_back(deserializeMidiClip(mj));
                }
            }
            t.takeLanes.push_back(std::move(tl));
        }
    }

    if (j.contains("compRegions") && j.at("compRegions").is_array()) {
        for (const auto& crj : j.at("compRegions")) {
            CompRegion cr;
            cr.id = crj.value("id", "");
            cr.takeLaneId = crj.value("takeLaneId", "");
            cr.startBeat = crj.value("startBeat", 0.0);
            cr.endBeat = crj.value("endBeat", 0.0);
            cr.crossfadeMs = crj.value("crossfadeMs", 7.5);
            t.compRegions.push_back(std::move(cr));
        }
    }

    if (j.contains("volumeAutomation")) {
        for (const auto& pt : j.at("volumeAutomation")) {
            AutomationPoint ap;
            ap.beat = pt.value("beat", 0.0);
            ap.value = pt.value("value", 0.0f);
            ap.curveTension = std::clamp(pt.value("curveTension", 0.0f), -1.0f, 1.0f);
            ap.curveShape = static_cast<CurveShape>(std::clamp(pt.value("curveShape", 0), 0, 2));
            t.volumeAutomation.push_back(ap);
        }
    }
    if (j.contains("panAutomation")) {
        for (const auto& pt : j.at("panAutomation")) {
            AutomationPoint ap;
            ap.beat = pt.value("beat", 0.0);
            ap.value = pt.value("value", 0.0f);
            ap.curveTension = std::clamp(pt.value("curveTension", 0.0f), -1.0f, 1.0f);
            ap.curveShape = static_cast<CurveShape>(std::clamp(pt.value("curveShape", 0), 0, 2));
            t.panAutomation.push_back(ap);
        }
    }
    if (j.contains("automationLanes") && j.at("automationLanes").is_array()) {
        for (const auto& lj : j.at("automationLanes")) {
            AutomationLaneModel lane;
            lane.id = lj.value("id", "");
            lane.targetType = static_cast<AutomationTargetType>(lj.value("targetType", 4));
            lane.targetSlotId = lj.value("targetSlotId", "");
            lane.paramIndex = lj.value("paramIndex", 0);
            lane.displayName = lj.value("displayName", "Param");
            lane.minValue = lj.value("minValue", 0.0f);
            lane.maxValue = lj.value("maxValue", 1.0f);
            if (lj.contains("points")) {
                for (const auto& pt : lj.at("points")) {
                    lane.points.push_back({ pt.value("beat", 0.0), pt.value("value", 0.0f) });
                }
            }
            t.automationLanes.push_back(std::move(lane));
        }
    }

    return t;
}

} // namespace

bool ProjectSerializer::saveProject(const ProjectModel& project, const std::filesystem::path& projectFolder) {
    std::error_code ec;
    std::filesystem::create_directories(projectFolder, ec);
    std::filesystem::create_directories(projectFolder / "samples", ec);
    std::filesystem::create_directories(projectFolder / "recordings", ec);
    if (ec) return false;

    json root;
    root["formatVersion"] = "0.9";
    root["projectName"] = project.projectName;
    root["bpm"] = project.bpm;
    root["timeSigNumerator"] = project.timeSigNumerator;
    root["timeSigDenominator"] = project.timeSigDenominator;
    root["projectKey"] = serializeKey(project.projectKey);
    root["loopStartBeat"] = project.loopStartBeat;
    root["loopLengthBeats"] = project.loopLengthBeats;
    root["loopEnabled"] = project.loopEnabled;
    root["globalSwingPercent"] = project.globalSwingPercent;
    root["globalGrooveId"] = project.globalGrooveId;

    json tempoArr = json::array();
    for (const auto& pt : project.tempoAutomation) {
        tempoArr.push_back({ {"beat", pt.beat}, {"value", pt.value} });
    }
    root["tempoAutomation"] = tempoArr;

    json midiMapArr = json::array();
    for (const auto& mm : project.midiMappings) {
        midiMapArr.push_back({
            {"id", mm.id},
            {"midiChannel", mm.midiChannel},
            {"ccNumber", mm.ccNumber},
            {"targetType", static_cast<int>(mm.targetType)},
            {"trackId", mm.trackId},
            {"deviceId", mm.deviceId},
            {"paramId", mm.paramId},
            {"minNormalized", mm.minNormalized},
            {"maxNormalized", mm.maxNormalized},
            {"pickupMode", static_cast<int>(mm.pickupMode)}
        });
    }
    root["midiMappings"] = midiMapArr;

    json tsArr = json::array();
    for (const auto& ts : project.timeSignatureChanges) {
        tsArr.push_back({ {"beat", ts.beat}, {"numerator", ts.numerator}, {"denominator", ts.denominator} });
    }
    root["timeSignatureChanges"] = tsArr;

    json tracksArr = json::array();
    for (const auto& t : project.tracks) {
        tracksArr.push_back(serializeTrack(t));
    }
    root["tracks"] = tracksArr;

    json returnsArr = json::array();
    for (const auto& r : project.returns) {
        returnsArr.push_back(serializeTrack(r));
    }
    root["returns"] = returnsArr;

    root["master"] = serializeTrack(project.master);

    json locArr = json::array();
    for (const auto& loc : project.locators) {
        locArr.push_back({ {"id", loc.id}, {"beat", loc.beat}, {"name", loc.name} });
    }
    root["locators"] = locArr;

    const auto manifestPath = projectFolder / "project.angeldaw.json";
    std::ofstream out(manifestPath, std::ios::trunc);
    if (!out.is_open()) return false;
    out << root.dump(2);
    return out.good();
}

bool ProjectSerializer::loadProject(const std::filesystem::path& projectFolder, ProjectModel& outProject) {
    const auto manifestPath = projectFolder / "project.angeldaw.json";
    std::ifstream in(manifestPath);
    if (!in.is_open()) return false;

    json root;
    try {
        in >> root;
    } catch (...) {
        return false;
    }

    ProjectModel loaded;
    loaded.projectName = root.value("projectName", "Untitled");
    loaded.bpm = root.value("bpm", 140.0);
    loaded.timeSigNumerator = root.value("timeSigNumerator", 4);
    loaded.timeSigDenominator = root.value("timeSigDenominator", 4);
    if (root.contains("projectKey")) loaded.projectKey = deserializeKey(root.at("projectKey"));
    loaded.loopStartBeat = root.value("loopStartBeat", 0.0);
    loaded.loopLengthBeats = root.value("loopLengthBeats", 16.0);
    loaded.loopEnabled = root.value("loopEnabled", true);
    loaded.globalSwingPercent = root.value("globalSwingPercent", 0.0f);
    loaded.globalGrooveId = root.value("globalGrooveId", "");

    if (root.contains("tempoAutomation") && root.at("tempoAutomation").is_array()) {
        for (const auto& pt : root.at("tempoAutomation")) {
            loaded.tempoAutomation.push_back({ pt.value("beat", 0.0), pt.value("value", 140.0f) });
        }
    }

    if (root.contains("midiMappings") && root.at("midiMappings").is_array()) {
        for (const auto& mj : root.at("midiMappings")) {
            MidiCcMapping mm;
            mm.id = mj.value("id", ProjectModel::generateId("mcc"));
            mm.midiChannel = std::clamp(mj.value("midiChannel", 0), 0, 16);
            mm.ccNumber = std::clamp(mj.value("ccNumber", 0), 0, 127);
            mm.targetType = static_cast<MidiTargetType>(std::clamp(mj.value("targetType", 0), 0, 5));
            mm.trackId = mj.value("trackId", "");
            mm.deviceId = mj.value("deviceId", "");
            mm.paramId = mj.value("paramId", "");
            mm.minNormalized = std::clamp(mj.value("minNormalized", 0.0f), 0.0f, 1.0f);
            mm.maxNormalized = std::clamp(mj.value("maxNormalized", 1.0f), 0.0f, 1.0f);
            mm.pickupMode = static_cast<MidiPickupMode>(std::clamp(mj.value("pickupMode", 0), 0, 1));
            loaded.midiMappings.push_back(std::move(mm));
        }
    }
    if (root.contains("timeSignatureChanges") && root.at("timeSignatureChanges").is_array()) {
        for (const auto& ts : root.at("timeSignatureChanges")) {
            loaded.timeSignatureChanges.push_back({ ts.value("beat", 0.0), ts.value("numerator", 4), ts.value("denominator", 4) });
        }
    }

    if (root.contains("tracks")) {
        for (const auto& tj : root.at("tracks")) {
            loaded.tracks.push_back(deserializeTrack(tj));
        }
    }
    if (root.contains("returns")) {
        for (const auto& rj : root.at("returns")) {
            loaded.returns.push_back(deserializeTrack(rj));
        }
    }
    if (root.contains("master")) {
        loaded.master = deserializeTrack(root.at("master"));
    }
    if (root.contains("locators")) {
        for (const auto& lj : root.at("locators")) {
            loaded.locators.push_back({
                lj.value("id", ""),
                lj.value("beat", 0.0),
                lj.value("name", "Locator")
            });
        }
    }

    outProject = std::move(loaded);
    return true;
}

std::string ProjectSerializer::toPortableRelativePath(const std::filesystem::path& projectFolder,
                                                      const std::filesystem::path& targetPath) {
    std::error_code ec;
    auto rel = std::filesystem::relative(targetPath, projectFolder, ec);
    if (ec || rel.empty()) {
        std::string s = targetPath.generic_string();
        return s;
    }
    std::string s = rel.generic_string();
    if (s.rfind("./", 0) != 0 && s.rfind("../", 0) != 0) {
        s = "./" + s;
    }
    return s;
}

std::filesystem::path ProjectSerializer::resolveRelativePath(const std::filesystem::path& projectFolder,
                                                             const std::string& relativePath) {
    std::string normalized = relativePath;
    std::replace(normalized.begin(), normalized.end(), '\\', '/');
    return (projectFolder / std::filesystem::path(normalized)).lexically_normal();
}

bool ProjectSerializer::saveKeymap(const std::unordered_map<std::string, std::string>& bindings,
                                   const std::filesystem::path& keymapFile) {
    std::error_code ec;
    if (keymapFile.has_parent_path()) {
        std::filesystem::create_directories(keymapFile.parent_path(), ec);
    }
    json j(bindings);
    std::ofstream out(keymapFile, std::ios::trunc);
    if (!out.is_open()) return false;
    out << j.dump(2);
    return out.good();
}

bool ProjectSerializer::loadKeymap(const std::filesystem::path& keymapFile,
                                   std::unordered_map<std::string, std::string>& outBindings) {
    std::ifstream in(keymapFile);
    if (!in.is_open()) return false;
    try {
        json j;
        in >> j;
        outBindings = j.get<std::unordered_map<std::string, std::string>>();
        return true;
    } catch (...) {
        return false;
    }
}

std::vector<RecentProjectEntry> ProjectSerializer::loadRecentProjects(const std::filesystem::path& recentFile) {
    std::vector<RecentProjectEntry> out;
    std::ifstream in(recentFile);
    if (!in.is_open()) return out;
    try {
        json j;
        in >> j;
        if (!j.is_array()) return out;
        for (const auto& item : j) {
            RecentProjectEntry e;
            e.name = item.value("name", "Untitled");
            e.folderPath = item.value("folderPath", "");
            e.lastOpenedEpoch = item.value("lastOpenedEpoch", static_cast<int64_t>(0));
            if (!e.folderPath.empty() && std::filesystem::exists(std::filesystem::path(e.folderPath))) {
                out.push_back(std::move(e));
            }
        }
    } catch (...) {}
    return out;
}

void ProjectSerializer::recordRecentProject(const std::filesystem::path& recentFile,
                                            const std::string& name,
                                            const std::filesystem::path& projectFolder,
                                            int maxEntries) {
    if (projectFolder.empty()) return;
    std::error_code ec;
    if (recentFile.has_parent_path()) {
        std::filesystem::create_directories(recentFile.parent_path(), ec);
    }
    const auto normPath = std::filesystem::weakly_canonical(projectFolder, ec).string();
    const std::string pathStr = normPath.empty() ? projectFolder.string() : normPath;

    auto list = loadRecentProjects(recentFile);
    list.erase(std::remove_if(list.begin(), list.end(),
                              [&](const RecentProjectEntry& e) { return e.folderPath == pathStr; }),
               list.end());

    const auto nowSec = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    list.insert(list.begin(), RecentProjectEntry{ name.empty() ? projectFolder.filename().string() : name, pathStr, nowSec });
    if (static_cast<int>(list.size()) > std::max(1, maxEntries)) {
        list.resize(static_cast<size_t>(maxEntries));
    }

    json arr = json::array();
    for (const auto& e : list) {
        arr.push_back({
            {"name", e.name},
            {"folderPath", e.folderPath},
            {"lastOpenedEpoch", e.lastOpenedEpoch}
        });
    }
    std::ofstream out(recentFile, std::ios::trunc);
    if (out.is_open()) out << arr.dump(2);
}

bool ProjectSerializer::saveAutosave(const ProjectModel& project,
                                     const std::filesystem::path& autosaveDir,
                                     const std::filesystem::path& sourceFolder) {
    if (!saveProject(project, autosaveDir)) return false;
    std::ofstream meta(autosaveDir / "autosave_meta.json", std::ios::trunc);
    if (meta.is_open()) {
        json j{{"sourceFolder", sourceFolder.string()}};
        meta << j.dump(2);
    }
    return true;
}

bool ProjectSerializer::loadAutosave(const std::filesystem::path& autosaveDir,
                                     ProjectModel& outProject,
                                     std::filesystem::path& outSourceFolder) {
    if (!loadProject(autosaveDir, outProject)) return false;
    outSourceFolder.clear();
    std::ifstream meta(autosaveDir / "autosave_meta.json");
    if (meta.is_open()) {
        try {
            json j;
            meta >> j;
            const std::string sf = j.value("sourceFolder", "");
            if (!sf.empty()) outSourceFolder = sf;
        } catch (...) {}
    }
    return true;
}

bool ProjectSerializer::collectAllAndSave(ProjectModel& project, const std::filesystem::path& projectFolder) {
    std::error_code ec;
    const auto samplesDir = projectFolder / "samples";
    std::filesystem::create_directories(samplesDir, ec);

    auto consolidatePath = [&](std::string& pathStr) {
        if (pathStr.empty()) return;
        std::filesystem::path src(pathStr);
        if (!std::filesystem::exists(src, ec)) {
            const auto resolved = resolveRelativePath(projectFolder, pathStr);
            if (std::filesystem::exists(resolved, ec)) src = resolved;
            else return;
        }
        const auto dst = samplesDir / src.filename();
        if (src != dst && !std::filesystem::exists(dst, ec)) {
            std::filesystem::copy_file(src, dst, std::filesystem::copy_options::overwrite_existing, ec);
        }
        pathStr = toPortableRelativePath(projectFolder, dst);
    };

    for (auto& t : project.tracks) {
        for (auto& ac : t.audioClips) {
            consolidatePath(ac.relativeFilePath);
        }
        for (auto& tl : t.takeLanes) {
            for (auto& ac : tl.audioClips) {
                consolidatePath(ac.relativeFilePath);
            }
        }
        for (auto& slot : t.drumRack.slots) {
            consolidatePath(slot.sampleFilePath);
        }
    }

    return saveProject(project, projectFolder);
}

bool ProjectSerializer::hasRecoverableAutosave(const std::filesystem::path& appDataDir) {
    const bool hasLock = std::filesystem::exists(appDataDir / "session_lock.json");
    const bool hasAuto = std::filesystem::exists(appDataDir / "autosave" / "project.angeldaw.json") ||
                         std::filesystem::exists(appDataDir / "Autosave" / "project.angeldaw.json");
    return hasLock && hasAuto;
}

void ProjectSerializer::writeSessionLock(const std::filesystem::path& appDataDir) {
    std::error_code ec;
    std::filesystem::create_directories(appDataDir, ec);
    std::ofstream out(appDataDir / "session_lock.json", std::ios::trunc);
    if (out.is_open()) {
        out << "{\"active\":true}";
    }
}

void ProjectSerializer::clearSessionLockAndAutosave(const std::filesystem::path& appDataDir) {
    std::error_code ec;
    std::filesystem::remove(appDataDir / "session_lock.json", ec);
    std::filesystem::remove_all(appDataDir / "autosave", ec);
    std::filesystem::remove_all(appDataDir / "Autosave", ec);
}

} // namespace angeldaw
