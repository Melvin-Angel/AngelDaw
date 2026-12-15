#include "GroovePool.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

const std::vector<GrooveTemplate>& GroovePool::getBuiltInTemplates() {
    static const std::vector<GrooveTemplate> kTemplates = {
        { "straight",     "Straight",        0.0f,  0.25, 1.00f, 1.00f },
        { "mpc_16_54",    "MPC 16th 54%",   24.0f,  0.25, 1.00f, 0.94f },
        { "mpc_16_58",    "MPC 16th 58%",   48.0f,  0.25, 1.00f, 0.90f },
        { "mpc_16_62",    "MPC 16th 62%",   72.0f,  0.25, 1.00f, 0.86f },
        { "mpc_16_66",    "MPC 16th 66%",  100.0f,  0.25, 1.02f, 0.82f },
        { "mpc_8_60",     "MPC 8th 60%",    60.0f,  0.50, 1.00f, 0.88f },
        { "triplet_feel", "Triplet Feel",   85.0f,  0.25, 1.02f, 0.85f },
        { "laid_back",    "Laid Back",      35.0f,  0.25, 0.98f, 0.92f }
    };
    return kTemplates;
}

const GrooveTemplate* GroovePool::findTemplate(const std::string& id) {
    if (id.empty()) return nullptr;
    for (const auto& t : getBuiltInTemplates()) {
        if (t.id == id) return &t;
    }
    return nullptr;
}

double GroovePool::applyGrooveToBeat(double beat, float swingPercent, const std::string& grooveId) {
    const auto* tmpl = findTemplate(grooveId);
    const float effSwing = (swingPercent >= 0.0f) ? swingPercent : (tmpl ? tmpl->defaultSwingPercent : 0.0f);
    if (effSwing <= 0.01f && (!tmpl || tmpl->id == "straight")) {
        return beat;
    }

    const double step = tmpl ? tmpl->gridStepBeats : 0.25;
    const double pairLen = step * 2.0;
    const double pairIdx = std::floor(beat / pairLen);
    const double inPair = beat - pairIdx * pairLen;

    // Offbeat window centered around `step` (e.g. 0.25 in a 0.5-beat 8th pair)
    const double distFromOffbeat = std::abs(inPair - step);
    const double halfWidth = step * 0.48;
    if (distFromOffbeat >= halfWidth) {
        if (tmpl && tmpl->id == "laid_back") {
            return beat + 0.012; // subtle pocket push
        }
        return beat;
    }

    // Smooth triangular weight peaking at 1.0 on the exact offbeat
    const double weight = 1.0 - (distFromOffbeat / halfWidth);
    // 100% swing shifts the 16th offbeat by +1/3 of a step (creating 2:1 triplet swing)
    const double maxOffset = step * 0.3333333;
    const double offset = (std::clamp(effSwing, 0.0f, 100.0f) / 100.0) * maxOffset * weight;
    const double pocket = (tmpl && tmpl->id == "laid_back") ? 0.012 : 0.0;
    return beat + offset + pocket;
}

float GroovePool::getGrooveVelocityScale(double beat, const std::string& grooveId) {
    const auto* tmpl = findTemplate(grooveId);
    if (!tmpl) return 1.0f;

    const double step = tmpl->gridStepBeats;
    const int stepIdx = static_cast<int>(std::llround(beat / step));
    return (stepIdx % 2 == 0) ? tmpl->accentOdd : tmpl->accentEven;
}

} // namespace angeldaw
