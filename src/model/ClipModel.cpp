#include "ClipModel.h"

namespace angeldaw {

std::string warpModeToString(WarpMode mode) {
    switch (mode) {
        case WarpMode::Beats:   return "Beats";
        case WarpMode::Repitch: return "Repitch";
        case WarpMode::Complex: return "Complex";
    }
    return "Complex";
}

WarpMode stringToWarpMode(const std::string& s) {
    if (s == "Beats")   return WarpMode::Beats;
    if (s == "Repitch") return WarpMode::Repitch;
    if (s == "Complex") return WarpMode::Complex;
    return WarpMode::Complex;
}

} // namespace angeldaw
