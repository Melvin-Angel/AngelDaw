#pragma once

#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>

namespace angeldaw {

/**
 * Immutable audio buffer + pre-computed analysis (waveform peak cache,
 * root-key estimation, and transient positions).
 * Decoded on a background thread and swapped lock-free onto the audio thread.
 */
struct SampleAsset {
    static constexpr int kPeakCacheBins = 512;

    juce::AudioBuffer<float> buffer; // Always stereo (2 channels)
    double sampleRate = 44100.0;
    std::string filePath;            // Relative path (e.g. "./samples/foo.wav") when in project
    std::string displayName;
    int rootKeyMidi = 60;            // Default C3 (60)
    std::vector<float> peakMin;      // kPeakCacheBins
    std::vector<float> peakMax;      // kPeakCacheBins
    std::vector<int> transientSamples;

    int getNumSamples() const noexcept { return buffer.getNumSamples(); }
    bool isValid() const noexcept { return buffer.getNumSamples() > 0 && buffer.getNumChannels() > 0; }

    int findNearestZeroCrossing(int sampleIndex, int searchRadius = 512) const noexcept;
    float computePeakNormalizeGain() const noexcept;

    static int parseMidiNoteFromFilename(const std::string& filename) noexcept;
    static std::shared_ptr<const SampleAsset> loadFromFile(const juce::File& file,
                                                           const std::string& relativePath = {});
    static std::shared_ptr<const SampleAsset> createFromBuffer(const juce::AudioBuffer<float>& buf,
                                                               double sr,
                                                               const std::string& name,
                                                               int rootKey = -1);
};

/**
 * Background ThreadPool loader for SampleAsset so the audio & UI threads never block on disk I/O.
 */
class SampleAssetLoader {
public:
    static SampleAssetLoader& getInstance();

    void loadAsync(const juce::File& file,
                   const std::string& relativePath,
                   std::function<void(std::shared_ptr<const SampleAsset>)> onLoaded);

private:
    SampleAssetLoader() : pool_(2) {}
    juce::ThreadPool pool_;
};

} // namespace angeldaw
