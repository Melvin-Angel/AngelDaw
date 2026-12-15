#pragma once

#include <algorithm>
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

struct MacroKnobModel {
    std::string id;
    std::string name;
    std::string colorHex = "#4EA8A1";
    float normalizedValue = 0.5f;
    std::vector<MacroMapping> mappings;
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
    std::vector<PluginSlotModel> childDevices;
    std::vector<MacroKnobModel> macros;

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
