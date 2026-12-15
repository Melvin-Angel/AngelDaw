#pragma once

#include "../../audio/dsp/StockDevices.h"

#include <memory>
#include <string>
#include <vector>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

namespace angeldaw {

enum class DeviceVisualizerType {
    Generic = 0,
    EQ,
    Compressor,
    Limiter,
    Reverb,
    Delay,
    Saturator,
    ChorusFlanger,
    Sampler
};

class InlineDeviceVisualizer : public juce::Component {
public:
    InlineDeviceVisualizer(DeviceVisualizerType type,
                           std::shared_ptr<juce::AudioPluginInstance> instance);

    static DeviceVisualizerType detectType(const std::string& pluginId, const std::string& pluginName);
    DeviceVisualizerType getType() const noexcept { return type_; }

    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;

    std::function<void()> onOpenNativeUiRequested;

private:
    juce::AudioProcessorParameter* findParamLike(std::initializer_list<const char*> needles) const;
    float getParamNorm(std::initializer_list<const char*> needles, float fallback = 0.5f) const;
    void setParamNorm(std::initializer_list<const char*> needles, float norm);

    DeviceVisualizerType type_ = DeviceVisualizerType::Generic;
    std::shared_ptr<juce::AudioPluginInstance> instance_;
    int activeEqBand_ = 0;
};

} // namespace angeldaw
