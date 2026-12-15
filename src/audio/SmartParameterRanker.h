#pragma once

#include <string>
#include <vector>
#include <juce_audio_processors/juce_audio_processors.h>

namespace angeldaw {

struct ParamInfo {
    int index = -1;
    std::string name;
    std::string label;
    float value = 0.0f;
    float defaultValue = 0.0f;
    bool isBoolean = false;
    bool isDiscrete = false;
    int numSteps = 0;
    bool isAutomatable = true;
};

class SmartParameterRanker {
public:
    static std::vector<ParamInfo> extractFromProcessor(const juce::AudioProcessor& proc);

    static std::vector<int> selectTopParameters(const std::vector<ParamInfo>& allParams,
                                                const std::vector<int>& pinnedIndices,
                                                const std::vector<int>& touchedIndices,
                                                int maxControls = 8);

    static int scoreParameter(const ParamInfo& p, bool isTouched) noexcept;
};

} // namespace angeldaw
