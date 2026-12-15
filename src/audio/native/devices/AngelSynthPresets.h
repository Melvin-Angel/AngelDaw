#pragma once

#include "../synths/SynthPresetTypes.h"

#include <vector>

namespace angeldaw {

/**
 * Returns 96 curated built-in factory presets for AngelSynth (4-oscillator hybrid engine):
 * - 32 Afrobeats / Amapiano (Keys, Pads, Plucks, Leads, Strings)
 * - 32 R&B (Keys, Pads, Plucks, Leads, Strings)
 * - 32 Trap (Keys, Pads, Plucks, Leads, Strings)
 */
const std::vector<SynthPreset>& getAngelSynthPresets();

} // namespace angeldaw
