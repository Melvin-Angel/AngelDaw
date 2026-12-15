#pragma once

#include "../synths/SynthPresetTypes.h"

#include <vector>

namespace angeldaw {

/**
 * Returns 48 curated built-in factory presets for AngelBass:
 * - 14 x 808
 * - 12 x Log Drum
 * - 11 x Sub / Moog
 * - 11 x Reese
 */
const std::vector<SynthPreset>& getAngelBassPresets();

} // namespace angeldaw
