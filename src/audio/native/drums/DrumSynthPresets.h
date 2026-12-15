#pragma once

#include "DrumSynthCore.h"

#include <string>
#include <vector>

namespace angeldaw {

struct DrumPreset {
    std::string name;
    std::string style; // "Afrobeats", "Amapiano", "R&B", "Trap", "Lo-Fi", "808/909"
    DrumSynthParams params;
};

struct DrumKitPadSpec {
    std::string name;
    int midiNote = 36;
    int chokeGroup = 0;
    std::string colorHex = "#E09F3E";
    DrumSynthParams params;
};

struct DrumKitPreset {
    std::string name;
    std::string style;
    std::vector<DrumKitPadSpec> pads;
};

/**
 * 64 curated individual drum presets (8 per model across all 8 models).
 */
const std::vector<DrumPreset>& getDrumSynthPresets();

/**
 * 8 full synthesized Drum Rack kit presets (each 8-12 pads starting at C1 / MIDI 36).
 */
const std::vector<DrumKitPreset>& getDrumRackKitPresets();

} // namespace angeldaw
