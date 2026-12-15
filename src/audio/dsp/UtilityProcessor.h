#pragma once

#include "../../model/TrackModel.h"

#include <atomic>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>

namespace angeldaw {

class UtilityProcessor {
public:
    enum ParamIndex {
        kGainDb = 0,
        kWidthPercent,
        kMidSidePercent,
        kPan,
        kBassMonoFreqHz,
        kMono,
        kBassMonoEnabled,
        kBassMonoListening,
        kInvertPhaseL,
        kInvertPhaseR,
        kDcFilterEnabled,
        kMute,
        kChannelMode,
        kStereoMode,
        kNumParams
    };

    UtilityProcessor() = default;

    void prepare(double sampleRate, int maxBlockSize) noexcept;
    void reset() noexcept;

    void setParameters(const UtilityParameters& params) noexcept;
    UtilityParameters getParameters() const noexcept;

    void setParameterNormalized(int paramIndex, float normalizedValue) noexcept;
    static const char* getParameterName(int paramIndex) noexcept;
    static std::pair<float, float> getParameterRange(int paramIndex) noexcept;

    // Zero-allocation, lock-free real-time audio processing
    void processBlock(juce::AudioBuffer<float>& buffer, int numSamples) noexcept;

private:
    std::atomic<float> gainDb_{0.0f};
    std::atomic<float> widthPercent_{100.0f};
    std::atomic<bool> mono_{false};
    std::atomic<bool> bassMonoEnabled_{false};
    std::atomic<float> bassMonoFreqHz_{120.0f};
    std::atomic<bool> bassMonoListening_{false};
    std::atomic<bool> invertPhaseL_{false};
    std::atomic<bool> invertPhaseR_{false};
    std::atomic<float> pan_{0.0f};
    std::atomic<int> channelMode_{static_cast<int>(UtilityChannelMode::Stereo)};
    std::atomic<int> stereoMode_{static_cast<int>(UtilityStereoMode::Width)};
    std::atomic<float> midSidePercent_{0.0f};
    std::atomic<bool> dcFilterEnabled_{false};
    std::atomic<bool> mute_{false};

    double sampleRate_ = 44100.0;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smoothedGain_{1.0f};
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smoothedWidth_{1.0f};
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smoothedMidSide_{0.0f};
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smoothedPan_{0.0f};

    // 4th-order Linkwitz-Riley crossover for phase-coherent Bass Mono
    juce::dsp::LinkwitzRileyFilter<float> lrLowpass_;
    juce::dsp::LinkwitzRileyFilter<float> lrHighpass_;
    float lastCrossoverHz_ = -1.0f;

    // 10 Hz DC offset high-pass filter
    juce::dsp::IIR::Filter<float> dcL_, dcR_;

    void updateCrossover(float freqHz) noexcept;
};

} // namespace angeldaw
