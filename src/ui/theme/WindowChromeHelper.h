#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace angeldaw {

/**
 * Applies a dark native title bar (#191C20) on Windows 10/11 via DWMWA_USE_IMMERSIVE_DARK_MODE
 * and DWMWA_CAPTION_COLOR. Safe no-op on Linux/macOS or when window peer is not yet created.
 */
void applyDarkTitleBar(juce::TopLevelWindow* window);

} // namespace angeldaw
