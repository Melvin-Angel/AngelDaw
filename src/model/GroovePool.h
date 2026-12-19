#pragma once

#include <string>
#include <vector>

namespace angeldaw {

struct GrooveTemplate {
    std::string id;
    std::string name;
    float defaultSwingPercent = 0.0f; // 0..100
    double gridStepBeats = 0.25;      // 1/16th = 0.25, 1/8th = 0.5
    float accentOdd = 1.0f;
    float accentEven = 1.0f;
};

class GroovePool {
public:
    static const std::vector<GrooveTemplate>& getBuiltInTemplates();
    static const GrooveTemplate* findTemplate(const std::string& id);

    // Applies swing/groove timing offset to a beat position (relative to clip or bar).
    // swingPercent: 0..100 (50% = MPC-style 66% / 2:1 triplet feel at max, or standard 16th offbeat push).
    static double applyGrooveToBeat(double beat, float swingPercent, const std::string& grooveId = "");
    static float getGrooveVelocityScale(double beat, const std::string& grooveId = "");

    // Phase 4: Extract reusable groove template from transient timestamps (in beats)
    static GrooveTemplate extractGrooveFromTransients(const std::string& name,
                                                      const std::vector<double>& transientBeats,
                                                      const std::vector<float>& transientAccents,
                                                      double gridStepBeats = 0.25);
};

} // namespace angeldaw
