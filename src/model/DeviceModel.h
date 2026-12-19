#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace angeldaw {

enum class UtilityChannelMode {
    Left = 0,
    Stereo,
    Right,
    Swap
};

enum class UtilityStereoMode {
    Width = 0,
    MidSide
};

struct UtilityParameters {
    float gainDb = 0.0f;           // -inf (<= -100.0f) to +35.0f dB
    float widthPercent = 100.0f;   // 0.0f to 400.0f
    bool mono = false;
    bool bassMonoEnabled = false;
    float bassMonoFreqHz = 120.0f; // 50.0f to 500.0f Hz
    bool bassMonoListening = false;
    bool invertPhaseL = false;
    bool invertPhaseR = false;
    float pan = 0.0f;              // -1.0f (L) to +1.0f (R)
    UtilityChannelMode channelMode = UtilityChannelMode::Stereo;
    UtilityStereoMode stereoMode = UtilityStereoMode::Width;
    float midSidePercent = 0.0f;   // -100.0f (Mid) to +100.0f (Side)
    bool dcFilterEnabled = false;
    bool mute = false;
    bool collapsed = false;
};

struct PluginSlotModel {
    std::string slotId;
    std::string pluginId;          // JUCE PluginDescription identifier, CLAP id, or stock id
    std::string pluginName;
    std::string formatName;        // "VST3", "CLAP", or "Stock"
    bool isInstrument = false;
    bool bypassed = false;
    bool collapsed = false;
    bool poppedOut = false;
    bool sandboxed = false;
    bool crashed = false;
    std::string stateBase64;
    std::vector<int> pinnedParamIndices;
    std::vector<int> touchedParamIndices;
    std::string sidechainSourceTrackId;
    float sidechainGainDb = 0.0f;
};

struct FxRackMacroMapping {
    int slotIndex = 0;
    int paramIndex = 0;
    float minVal = 0.0f;
    float maxVal = 1.0f;
};

struct FxRackMacro {
    std::string name = "Macro";
    float value = 0.5f;
    std::vector<FxRackMacroMapping> mappings;
};

struct MacroMapping {
    std::string targetDeviceId;
    int paramIndex = 0;
    std::string paramName;
    float minNormalized = 0.0f; // Supports min > max for inverted mappings
    float maxNormalized = 1.0f;
};

inline float evaluateMacroMapping(float macroVal, const MacroMapping& m) noexcept {
    const float clamped = std::clamp(macroVal, 0.0f, 1.0f);
    return std::clamp(m.minNormalized + clamped * (m.maxNormalized - m.minNormalized), 0.0f, 1.0f);
}

enum class ModulatorSource {
    Manual = 0,
    LfoSine,
    LfoTriangle,
    LfoSaw,
    LfoSquare,
    LfoRandomHold,
    EnvFollower
};

inline float evaluateModulatorSignal(ModulatorSource src, float phase01, float envLevel) noexcept {
    const float p = phase01 - std::floor(phase01);
    switch (src) {
        case ModulatorSource::LfoSine:
            return std::sin(p * 6.28318530717958647692f);
        case ModulatorSource::LfoTriangle:
            return (p < 0.25f) ? (4.0f * p) : ((p < 0.75f) ? (2.0f - 4.0f * p) : (4.0f * p - 4.0f));
        case ModulatorSource::LfoSaw:
            return 2.0f * p - 1.0f;
        case ModulatorSource::LfoSquare:
            return (p < 0.5f) ? 1.0f : -1.0f;
        case ModulatorSource::LfoRandomHold: {
            // Deterministic per-step pseudo-random hold
            const uint32_t step = static_cast<uint32_t>(std::floor(phase01));
            uint32_t h = (step * 747796405u + 2891336453u);
            h ^= h >> 16;
            h *= 2246822519u;
            return (static_cast<float>(h & 0xFFFFu) / 32768.0f) - 1.0f;
        }
        case ModulatorSource::EnvFollower:
            return std::clamp(envLevel * 2.0f - 1.0f, -1.0f, 1.0f);
        default:
            return 0.0f;
    }
}

struct MacroKnobModel {
    std::string id;
    std::string name;
    std::string colorHex = "#4EA8A1";
    float normalizedValue = 0.5f;
    std::vector<MacroMapping> mappings;

    // Bitwig-style built-in modulator per macro slot
    ModulatorSource modSource = ModulatorSource::Manual;
    bool modTempoSync = true;
    float modRateHz = 1.0f;
    float modSyncBeats = 1.0f; // 0.25, 0.5, 1, 2, 4, 8 beats per cycle
    float modDepth = 0.0f;     // -1.0..+1.0 bipolar modulation depth around normalizedValue
};

enum class DeviceGroupRoutingMode : int {
    Serial = 0,
    Parallel = 1,
    MultibandSplit = 2
};

struct ParallelChainModel {
    std::string id;
    std::string name = "Chain";
    float gainDb = 0.0f;
    float pan = 0.0f;
    bool mute = false;
    bool solo = false;
    int chainSelectLow = 0;
    int chainSelectHigh = 127;
    int keyLow = 0;
    int keyHigh = 127;
    int velLow = 1;
    int velHigh = 127;
    std::vector<PluginSlotModel> childDevices;
};

struct MacroSnapshotModel {
    std::string name = "A";
    std::vector<float> macroValues;
};

struct DeviceGroupModel {
    std::string id;
    std::string name = "FX Group";
    bool bypassed = false;
    bool devicesCollapsed = false;
    bool stripFolded = false;
    bool macrosVisible = true;
    int visibleMacroCount = 8; // 4, 8, or 16
    int insertIndex = -1;      // Optional slot position in track chain (-1 = append)

    // Phase 5: Parallel FX Chains, Multiband Split, Instrument Racks & Macro Snapshots
    DeviceGroupRoutingMode routingMode = DeviceGroupRoutingMode::Serial;
    bool isInstrumentRack = false;
    float chainSelector = 0.0f; // 0..127 automatable selector
    float lowMidSplitHz = 180.0f;
    float midHighSplitHz = 3200.0f;
    std::vector<ParallelChainModel> parallelChains;
    std::vector<MacroSnapshotModel> macroSnapshots;

    std::vector<PluginSlotModel> childDevices;
    std::vector<MacroKnobModel> macros;

    void captureMacroSnapshot(int index, const std::string& label = {}) {
        if (index < 0) return;
        while (static_cast<int>(macroSnapshots.size()) <= index) {
            macroSnapshots.push_back({ "Snap " + std::to_string(macroSnapshots.size() + 1), {} });
        }
        auto& snap = macroSnapshots[static_cast<size_t>(index)];
        if (!label.empty()) snap.name = label;
        snap.macroValues.clear();
        snap.macroValues.reserve(macros.size());
        for (const auto& mk : macros) snap.macroValues.push_back(mk.normalizedValue);
    }

    void recallMacroSnapshot(int index, float morph01 = 1.0f) {
        if (index < 0 || index >= static_cast<int>(macroSnapshots.size())) return;
        const auto& snap = macroSnapshots[static_cast<size_t>(index)];
        const float t = std::clamp(morph01, 0.0f, 1.0f);
        const size_t n = std::min(macros.size(), snap.macroValues.size());
        for (size_t i = 0; i < n; ++i) {
            macros[i].normalizedValue = macros[i].normalizedValue + t * (snap.macroValues[i] - macros[i].normalizedValue);
        }
    }

    void ensureDefaultMacros() {
        const size_t target = static_cast<size_t>(std::clamp(visibleMacroCount, 4, 16));
        while (macros.size() < target) {
            MacroKnobModel mk;
            const int idx = static_cast<int>(macros.size()) + 1;
            mk.id = "macro_" + std::to_string(idx);
            mk.name = "Macro " + std::to_string(idx);
            mk.normalizedValue = 0.5f;
            macros.push_back(std::move(mk));
        }
    }
};

} // namespace angeldaw
