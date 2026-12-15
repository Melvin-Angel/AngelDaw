#pragma once

#include "../NativeDeviceBase.h"

#include <string>
#include <unordered_map>
#include <vector>

namespace angeldaw {

enum class SynthGenre : int {
    All = 0,
    Afrobeats = 1,
    RnB = 2,
    Trap = 3
};

enum class SynthCategory : int {
    All = 0,
    Keys = 1,
    Pads = 2,
    Plucks = 3,
    Leads = 4,
    Strings = 5,
    Bass808 = 6,
    LogDrum = 7,
    SubMoog = 8,
    Reese = 9
};

struct SynthPreset {
    std::string name;
    SynthGenre genre = SynthGenre::All;
    SynthCategory category = SynthCategory::All;
    std::string description;
    std::unordered_map<std::string, float> params;
};

inline std::vector<NativeDeviceBase::FactoryPreset> toNativeFactoryPresets(const std::vector<SynthPreset>& src) {
    std::vector<NativeDeviceBase::FactoryPreset> out;
    out.reserve(src.size());
    for (const auto& p : src) {
        NativeDeviceBase::FactoryPreset fp;
        fp.name = p.name;
        fp.paramValues.reserve(p.params.size());
        for (const auto& kv : p.params) {
            fp.paramValues.emplace_back(kv.first, kv.second);
        }
        out.push_back(std::move(fp));
    }
    return out;
}

inline const char* synthGenreToString(SynthGenre g) noexcept {
    switch (g) {
        case SynthGenre::Afrobeats: return "Afrobeats";
        case SynthGenre::RnB:       return "R&B";
        case SynthGenre::Trap:      return "Trap";
        case SynthGenre::All:
        default:                    return "All";
    }
}

inline const char* synthCategoryToString(SynthCategory c) noexcept {
    switch (c) {
        case SynthCategory::Keys:    return "Keys";
        case SynthCategory::Pads:    return "Pads";
        case SynthCategory::Plucks:  return "Plucks";
        case SynthCategory::Leads:   return "Leads";
        case SynthCategory::Strings: return "Strings";
        case SynthCategory::Bass808: return "808";
        case SynthCategory::LogDrum: return "Log Drum";
        case SynthCategory::SubMoog: return "Sub / Moog";
        case SynthCategory::Reese:   return "Reese";
        case SynthCategory::All:
        default:                     return "All";
    }
}

} // namespace angeldaw
