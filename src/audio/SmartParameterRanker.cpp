#include "SmartParameterRanker.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <unordered_set>

namespace angeldaw {

namespace {
std::string toLowerCopy(const std::string& s) {
    std::string out = s;
    std::transform(out.begin(), out.end(), out.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}
} // namespace

std::vector<ParamInfo> SmartParameterRanker::extractFromProcessor(const juce::AudioProcessor& proc) {
    std::vector<ParamInfo> out;
    const auto& params = proc.getParameters();
    out.reserve(static_cast<size_t>(params.size()));
    for (int i = 0; i < params.size(); ++i) {
        if (const auto* p = params[i]) {
            ParamInfo info;
            info.index = i;
            info.name = p->getName(64).toStdString();
            info.label = p->getLabel().toStdString();
            info.value = p->getValue();
            info.defaultValue = p->getDefaultValue();
            info.isBoolean = p->isBoolean();
            info.isDiscrete = p->isDiscrete();
            info.numSteps = p->getNumSteps();
            info.isAutomatable = p->isAutomatable();
            out.push_back(std::move(info));
        }
    }
    return out;
}

int SmartParameterRanker::scoreParameter(const ParamInfo& p, bool isTouched) noexcept {
    if (!p.isAutomatable && !isTouched) return -1000;

    int score = 0;
    if (isTouched) score += 200;
    if (std::abs(p.value - p.defaultValue) > 0.005f) score += 120;

    const std::string lower = toLowerCopy(p.name);

    // Demote internal/MIDI-CC/obscure parameters
    static const char* kDemote[] = {
        "bypass", "midi", "cc ", "reserved", "unused", "program", "internal", "debug", "host"
    };
    for (const char* kw : kDemote) {
        if (lower.find(kw) != std::string::npos) {
            score -= 150;
            break;
        }
    }

    // Prioritize core audio-role keywords
    static const char* kCoreKeywords[] = {
        "gain", "output", "input", "threshold", "thresh", "ratio", "attack", "release",
        "mix", "wet", "dry", "drive", "sat", "cutoff", "freq", "resonance", "res",
        "decay", "size", "feedback", "time", "width", "pan", "tone", "depth", "rate",
        "level", "volume", "comp", "makeup", "knee", "q", "filter", "pitch", "detune"
    };
    for (const char* kw : kCoreKeywords) {
        if (lower.find(kw) != std::string::npos) {
            score += 60;
            break;
        }
    }

    if (p.isAutomatable) score += 10;
    return score;
}

std::vector<int> SmartParameterRanker::selectTopParameters(const std::vector<ParamInfo>& allParams,
                                                             const std::vector<int>& pinnedIndices,
                                                             const std::vector<int>& touchedIndices,
                                                             int maxControls) {
    std::vector<int> selected;
    std::unordered_set<int> used;

    const int n = static_cast<int>(allParams.size());
    std::unordered_set<int> touchedSet(touchedIndices.begin(), touchedIndices.end());

    // 1. Always include valid pinned parameters first
    for (int idx : pinnedIndices) {
        if (idx >= 0 && idx < n && used.insert(idx).second) {
            selected.push_back(idx);
        }
    }

    const size_t targetCount = std::max(static_cast<size_t>(std::max(0, maxControls)), selected.size());
    if (selected.size() >= targetCount) {
        return selected;
    }

    // 2. Score and rank remaining parameters
    std::vector<std::pair<int, int>> candidates; // (score, index)
    candidates.reserve(allParams.size());
    for (int i = 0; i < n; ++i) {
        if (used.count(i)) continue;
        const int sc = scoreParameter(allParams[static_cast<size_t>(i)], touchedSet.count(i) > 0);
        candidates.emplace_back(sc, i);
    }

    std::stable_sort(candidates.begin(), candidates.end(), [](const auto& a, const auto& b) {
        return a.first > b.first;
    });

    for (const auto& [sc, idx] : candidates) {
        if (selected.size() >= targetCount) break;
        if (used.insert(idx).second) {
            selected.push_back(idx);
        }
    }

    return selected;
}

} // namespace angeldaw
