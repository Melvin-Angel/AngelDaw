#pragma once

#include "../model/ClipModel.h"

#include <juce_audio_basics/juce_audio_basics.h>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace angeldaw {

class WarpEngine {
public:
    WarpEngine();
    ~WarpEngine();

    void prepare(double sampleRate, int channels, int maxBlockSize);

    // Extract BPM token from sample/loop filename (e.g. "140bpm", "140 BPM", "_128_", "92.5bpm", "140-bpm")
    static std::optional<double> parseBpmFromFilename(const std::string& filename);

    // Offline analysis: detects transient markers and estimates source BPM
    static std::vector<WarpMarker> detectTransients(const juce::AudioBuffer<float>& source,
                                                    double sampleRate,
                                                    double estimatedBpm);
    static double estimateBpm(const juce::AudioBuffer<float>& source,
                              double sampleRate,
                              std::optional<double> filenameBpmHint = std::nullopt);

    // Renders a warped/pitch-shifted slice from `source` into `dest`
    void processOffline(const juce::AudioBuffer<float>& source,
                        juce::AudioBuffer<float>& dest,
                        double sourceSampleRate,
                        double destSampleRate,
                        double sourceBpm,
                        double targetBpm,
                        int pitchSemitones,
                        WarpMode mode);

    // Marker-aware overload: respects manual warpMarkers when present
    void processOffline(const juce::AudioBuffer<float>& source,
                        juce::AudioBuffer<float>& dest,
                        double sourceSampleRate,
                        double destSampleRate,
                        double sourceBpm,
                        double targetBpm,
                        int pitchSemitones,
                        WarpMode mode,
                        const std::vector<WarpMarker>& warpMarkers);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace angeldaw
