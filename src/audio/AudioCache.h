#pragma once

#include "../model/ClipModel.h"
#include "WarpEngine.h"

#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_formats/juce_audio_formats.h>

namespace angeldaw {

class AudioClipCache {
public:
    AudioClipCache();

    void setProjectFolder(const std::filesystem::path& folder);
    std::filesystem::path getProjectFolder() const;

    // Loads (or generates procedural demo buffer if file isn't on disk for demo paths)
    std::shared_ptr<const juce::AudioBuffer<float>> getRawBuffer(const std::string& relativeOrAbsPath,
                                                                 double& outSampleRate);

    // Returns time-stretched + pitch-shifted buffer matching projectBpm and clip settings
    std::shared_ptr<const juce::AudioBuffer<float>> getWarpedBufferForClip(const AudioClip& clip,
                                                                           double projectBpm,
                                                                           double targetSampleRate);

    // Pre-render tuned clip on a background thread and swap atomically into cache
    void invalidateTunedCache();

    // Explicitly register an in-memory buffer (e.g. after recording or procedural generation)
    void registerBuffer(const std::string& pathKey,
                        std::shared_ptr<const juce::AudioBuffer<float>> buffer,
                        double sampleRate);

    void invalidatePath(const std::string& relativeOrAbsPath);
    void clear();

private:
    struct RawEntry {
        std::shared_ptr<const juce::AudioBuffer<float>> buffer;
        double sampleRate = 44100.0;
    };

    std::shared_ptr<const juce::AudioBuffer<float>> generateDemoBufferIfKnown(const std::string& path,
                                                                              double sampleRate);

    mutable std::mutex mutex_;
    std::filesystem::path projectFolder_;
    juce::AudioFormatManager formatManager_;
    std::unordered_map<std::string, RawEntry> rawCache_;
    std::unordered_map<std::string, std::shared_ptr<const juce::AudioBuffer<float>>> warpedCache_;
};

} // namespace angeldaw
