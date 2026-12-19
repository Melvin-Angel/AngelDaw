#pragma once

#include "../model/ClipModel.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_core/juce_core.h>

namespace angeldaw {

struct TrackRecordRequest {
    std::string trackId;
    std::filesystem::path recordingsDir;
    std::string fileStem;
    int startChannel = 0; // 0-based hardware input channel
    int numChannels = 2;  // 1 = Mono, 2 = Stereo
};

struct CompletedAudioTake {
    std::string trackId;
    std::filesystem::path filePath;
    int numChannels = 2;
};

class RecorderEngine {
public:
    struct PeakBucket {
        float minVal = 0.0f;
        float maxVal = 0.0f;
    };

    struct DiskSpaceCheck {
        bool ok = true;
        uint64_t availableBytes = 0;
    };

    RecorderEngine();
    ~RecorderEngine();

    // Recording safety: check free disk space before starting a recording session
    static DiskSpaceCheck checkFreeDiskSpaceBytes(const std::filesystem::path& dir,
                                                  uint64_t minSafeBytes = 500ULL * 1024 * 1024);

    // Parse TrackModel::inputDeviceName (e.g. "Mono In 1 (Mic)", "Stereo In 3/4") into (startChannel, numChannels)
    static void parseInputSpec(const std::string& inputDeviceName, int& outStartChannel, int& outNumChannels) noexcept;

    // Multi-track simultaneous audio recording (lock-free FIFO per armed track -> 24-bit WAV)
    bool startMultiAudioRecording(const std::vector<TrackRecordRequest>& requests, double sampleRate);
    std::vector<CompletedAudioTake> stopAllAudioRecording();

    // Single-track convenience wrappers
    bool startAudioRecording(const std::filesystem::path& recordingsDir,
                             const std::string& fileStem,
                             double sampleRate,
                             int numChannels,
                             int startChannel = 0);
    std::filesystem::path stopAudioRecording();

    bool isAudioRecording() const noexcept { return audioRecording_.load(std::memory_order_acquire); }
    bool isRecording() const noexcept { return isAudioRecording(); }
    bool isTrackRecording(const std::string& trackId) const;
    bool copyLivePeaks(const std::string& trackId, std::vector<PeakBucket>& out, int64_t& outRecordedSamples) const;

    // Called from audio thread (zero-allocation, lock-free)
    void pushAudioSamples(const float* const* inputChannelData, int numChannels, int numSamples) noexcept;

    // MIDI Overdub: merges incoming MIDI notes into an existing MidiClip without erasing existing notes
    void setMidiOverdubEnabled(bool enabled) noexcept { midiOverdubEnabled_.store(enabled, std::memory_order_relaxed); }
    bool isMidiOverdubEnabled() const noexcept { return midiOverdubEnabled_.load(std::memory_order_relaxed); }

    static void mergeMidiOverdub(MidiClip& targetClip,
                                 const juce::MidiBuffer& incomingMidi,
                                 double playheadBeat,
                                 double sampleRate,
                                 double bpm,
                                 double quantizeGridBeats = 0.0);

private:
    class TrackCapture : public juce::Thread {
    public:
        TrackCapture();
        ~TrackCapture() override;

        bool start(const TrackRecordRequest& req, double sampleRate);
        CompletedAudioTake stopAndClose();
        void pushFromAudioThread(const float* const* inputChannelData, int totalInputChannels, int numSamples) noexcept;
        const std::string& getTrackId() const noexcept { return trackId_; }
        bool isActive() const noexcept { return active_.load(std::memory_order_acquire); }
        void copyPeaks(std::vector<PeakBucket>& out, int64_t& outRecordedSamples) const;

    private:
        void run() override;

        static constexpr int kFifoCapacity = 65536;
        static constexpr uint32_t kMaxPeakBuckets = 16384;
        static constexpr int kSamplesPerPeakBucket = 256;

        juce::AbstractFifo fifo_{kFifoCapacity};
        juce::AudioBuffer<float> ringBuffer_{2, kFifoCapacity};
        std::atomic<bool> active_{false};

        std::array<PeakBucket, kMaxPeakBuckets> peakRing_{};
        std::atomic<uint32_t> peakCount_{0};
        std::atomic<int64_t> recordedSamples_{0};
        float curBucketMin_ = 0.0f;
        float curBucketMax_ = 0.0f;
        int curBucketSamples_ = 0;

        std::string trackId_;
        int startChannel_ = 0;
        int numChannels_ = 2;
        std::filesystem::path filePath_;
        std::unique_ptr<juce::AudioFormatWriter> writer_;
        juce::CriticalSection writerLock_;
    };

    static constexpr int kMaxSimultaneousTracks = 16;
    mutable std::mutex capturesMutex_;
    std::vector<std::unique_ptr<TrackCapture>> captures_;
    std::array<TrackCapture*, kMaxSimultaneousTracks> rtCaptures_{};
    std::atomic<int> rtCaptureCount_{0};
    std::atomic<int> rtActiveCallbacks_{0};

    std::atomic<bool> audioRecording_{false};
    std::atomic<bool> midiOverdubEnabled_{false};
};

} // namespace angeldaw
