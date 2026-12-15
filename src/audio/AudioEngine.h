#pragma once

#include "AudioCache.h"
#include "AudioGraphBuilder.h"
#include "MasteringMeter.h"
#include "MidiLearnManager.h"
#include "PluginHostManager.h"
#include "RecorderEngine.h"
#include "TrackMeterState.h"
#include "TransportEngine.h"

#include <array>
#include <atomic>
#include <deque>
#include <filesystem>
#include <memory>
#include <vector>
#include <juce_audio_devices/juce_audio_devices.h>

namespace angeldaw {

class AudioEngine : public juce::AudioIODeviceCallback,
                    public juce::MidiInputCallback,
                    private juce::ChangeListener {
public:
    AudioEngine();
    ~AudioEngine() override;

    bool initializeDefaultDevice();
    void shutdown();

    void rebuildGraph(const ProjectModel& project);
    void syncAtomicParameters(const ProjectModel& project);

    juce::AudioDeviceManager& getDeviceManager() noexcept { return deviceManager_; }
    TransportEngine& getTransport() noexcept { return transport_; }
    const TransportEngine& getTransport() const noexcept { return transport_; }
    RecorderEngine& getRecorder() noexcept { return recorder_; }
    PluginHostManager& getPluginHost() noexcept { return pluginHost_; }
    AudioClipCache& getAudioCache() noexcept { return audioCache_; }
    MasteringMeter& getMasteringMeter() noexcept { return masteringMeter_; }
    MidiLearnManager& getMidiLearn() noexcept { return midiLearn_; }
    const MidiLearnManager& getMidiLearn() const noexcept { return midiLearn_; }
    void setAnalyzerSourceTrackId(const std::string& trackId) noexcept {
        analyzerTrackHash_.store(trackId.empty() ? 0ULL : AudioGraphBuilder::hashDeviceName(trackId),
                                 std::memory_order_relaxed);
    }

    double getSampleRate() const noexcept { return currentSampleRate_; }
    int getBlockSize() const noexcept { return currentBlockSize_; }
    double getCpuLoadPercent() const noexcept { return cpuLoadPercent_.load(std::memory_order_relaxed); }
    int getXrunCount() const noexcept { return xrunCount_.load(std::memory_order_relaxed); }
    void resetXrunCount() noexcept { xrunCount_.store(0, std::memory_order_relaxed); }
    bool hasRecentXrun() const noexcept;
    bool checkPluginLatencyOrBypassChanged() const noexcept;
    bool consumeGraphRebuildNeeded() noexcept { return graphRebuildNeeded_.exchange(false, std::memory_order_acq_rel); }
    void requestGraphRebuild() noexcept { graphRebuildNeeded_.store(true, std::memory_order_release); }
    float getInputPeakL() const noexcept { return inputPeakL_.load(std::memory_order_relaxed); }
    float getInputPeakR() const noexcept { return inputPeakR_.load(std::memory_order_relaxed); }
    float getInputChannelPeak(int ch) const noexcept {
        return (ch >= 0 && ch < 4) ? inputChannelPeaks_[static_cast<size_t>(ch)].load(std::memory_order_relaxed) : 0.0f;
    }
    int getActiveCallbackInputChannels() const noexcept { return activeCallbackInputChannels_.load(std::memory_order_relaxed); }
    std::string getAudioInputDiagnostics() const;
    AudioGraphSnapshot* getActiveSnapshot() const noexcept { return activeSnapshot_.load(std::memory_order_acquire); }
    TrackMeterReading getTrackMeterReading(const std::string& trackId) const noexcept;
    void resetTrackClipLatch(const std::string& trackId) noexcept;
    void resetAllClipLatches() noexcept;

    // Input-Latency Compensation & Loopback Calibration
    int getReportedInputLatencySamples() const noexcept;
    double getManualLatencyOffsetMs() const noexcept { return manualLatencyOffsetMs_.load(std::memory_order_relaxed); }
    void setManualLatencyOffsetMs(double ms);
    void loadLatencySettings();
    void saveLatencySettings() const;
    static double computeCompensatedClipStartBeat(double recordStartBeat,
                                                  int reportedInputLatencySamples,
                                                  double manualOffsetMs,
                                                  double sampleRate,
                                                  double bpm,
                                                  double& outOffsetBeats) noexcept;

    void startLoopbackCalibration() noexcept;
    void cancelLoopbackCalibration() noexcept;
    bool isLoopbackCalibrating() const noexcept;
    bool hasLoopbackResult() const noexcept { return loopbackResultMs_.load(std::memory_order_acquire) >= 0.0; }
    double getLoopbackMeasuredMs() const noexcept { return loopbackResultMs_.load(std::memory_order_acquire); }
    std::string getLoopbackStatusText() const;

    std::function<void()> onAudioDeviceChanged;

    std::vector<std::string> getAvailableAudioInputOptions() const;
    std::string getActiveAudioInputDeviceName() const;
    std::vector<std::string> getAvailableMidiInputOptions() const;

    void setMetronomeEnabled(bool enabled) noexcept { metronomeEnabled_.store(enabled, std::memory_order_relaxed); }
    bool isMetronomeEnabled() const noexcept { return metronomeEnabled_.load(std::memory_order_relaxed); }
    void setTimeSigNumerator(int num) noexcept { timeSigNum_.store(std::max(1, num), std::memory_order_relaxed); }

    // Drain incoming hardware/QWERTY/pad MIDI for recording & MIDI Overdub UI merging
    void drainRecordedMidi(juce::MidiBuffer& outRawBuffer, juce::MidiBuffer* outPadBuffer = nullptr);
    void clearRecordedMidi();
    void triggerPreviewNote(int midiPitch, float velocity);
    void triggerPadNotes(const std::string& trackId, const int* notes, int noteCount, float velocity);
    void releasePadNotes(const std::string& trackId, const int* notes, int noteCount);
    void injectLiveMidiMessage(const juce::MidiMessage& message);

    // Browser sample audition transport & scrub
    void auditionSampleFile(const std::filesystem::path& filePath, bool autoPlay = true);
    void stopAudition() noexcept;
    void toggleAuditionPlayPause() noexcept;
    void setAuditionPlaying(bool playing) noexcept;
    void setAuditionPositionNormalized(double norm01) noexcept;
    bool isAuditionPlaying() const noexcept { return auditionPlaying_.load(std::memory_order_acquire); }
    bool hasAuditionSample() const noexcept { return auditionTotalSamples_.load(std::memory_order_acquire) > 0; }
    double getAuditionPositionNormalized() const noexcept;
    double getAuditionDurationSeconds() const noexcept;
    double getAuditionPositionSeconds() const noexcept;
    std::string getAuditionFileName() const;
    std::shared_ptr<const juce::AudioBuffer<float>> getAuditionBuffer() const;

    // Lock-free Dry / Cleaned A/B preview for Audio Cleanup window
    void startCleanupPreview(std::shared_ptr<const juce::AudioBuffer<float>> dryBuf,
                             std::shared_ptr<const juce::AudioBuffer<float>> cleanedBuf,
                             double sampleRate,
                             bool startWithCleaned = true);
    void updateCleanupPreviewBuffers(std::shared_ptr<const juce::AudioBuffer<float>> dryBuf,
                                     std::shared_ptr<const juce::AudioBuffer<float>> cleanedBuf,
                                     double sampleRate);
    void setCleanupPreviewCleaned(bool useCleaned) noexcept {
        cleanupPreviewUseCleaned_.store(useCleaned, std::memory_order_release);
    }
    void setCleanupPreviewPlaying(bool playing) noexcept;
    void stopCleanupPreview() noexcept;
    bool isCleanupPreviewPlaying() const noexcept { return cleanupPreviewPlaying_.load(std::memory_order_acquire); }
    bool isCleanupPreviewCleaned() const noexcept { return cleanupPreviewUseCleaned_.load(std::memory_order_acquire); }
    double getCleanupPreviewPositionNormalized() const noexcept;
    void setCleanupPreviewPositionNormalized(double norm01) noexcept;

    // Offline multi-format, stem, & MIDI export + Track Freeze
    enum class ExportTailMode { None = 0, FixedSeconds, AutoDetectSilence };
    enum class DitherMode { Off = 0, TPDF, Shaped };

    struct ExportOptions {
        enum class Format { WAV = 0, FLAC, OGG, MP3 };
        enum class Scope { MasterMix = 0, AllTrackStems, SelectedTrack, MidiFile };
        Format format = Format::WAV;
        Scope scope = Scope::MasterMix;
        double sampleRate = 44100.0;
        int bitDepth = 24; // 16, 24, 32
        double startBeat = 0.0;
        double lengthBeats = 32.0;
        std::string selectedTrackId;
        bool normalize = false;
        float normalizeTargetDb = -0.3f;
        ExportTailMode tailMode = ExportTailMode::None;
        double fixedTailSeconds = 2.0;
        DitherMode ditherMode = DitherMode::Off;
    };

    static void applyDitherToBuffer(juce::AudioBuffer<float>& buffer,
                                    int numSamples,
                                    int bitDepth,
                                    DitherMode mode,
                                    std::array<float, 2>& errState,
                                    uint32_t& rngState) noexcept;

    bool exportToWav(const ProjectModel& project, const std::filesystem::path& outWavPath, double lengthBeats);
    bool exportAudio(const ProjectModel& project, const std::filesystem::path& outPath, const ExportOptions& opts, std::string* outError = nullptr);
    bool exportMidiFile(const ProjectModel& project, const std::filesystem::path& outMidPath);
    bool freezeTrackToWav(const ProjectModel& project, const std::string& trackId,
                           const std::filesystem::path& outWavPath, double lengthBeats,
                           double startBeat = 0.0);

    // AudioIODeviceCallback
    void audioDeviceIOCallbackWithContext(const float* const* inputChannelData,
                                          int numInputChannels,
                                          float* const* outputChannelData,
                                          int numOutputChannels,
                                          int numSamples,
                                          const juce::AudioIODeviceCallbackContext& context) override;
    void audioDeviceAboutToStart(juce::AudioIODevice* device) override;
    void audioDeviceStopped() override;

    // MidiInputCallback
    void handleIncomingMidiMessage(juce::MidiInput* source, const juce::MidiMessage& message) override;

private:
    void changeListenerCallback(juce::ChangeBroadcaster* source) override;
    void ensureActiveInputChannels();

    struct RetiredSnapshot {
        std::shared_ptr<AudioGraphSnapshot> snapshot;
        uint64_t retiredAtEpoch = 0;
    };

    juce::AudioDeviceManager deviceManager_;
    TransportEngine transport_;
    RecorderEngine recorder_;
    PluginHostManager pluginHost_;
    AudioClipCache audioCache_;

    std::atomic<AudioGraphSnapshot*> activeSnapshot_{nullptr};
    std::shared_ptr<AudioGraphSnapshot> currentSnapshot_;
    std::deque<RetiredSnapshot> retiredSnapshots_;
    std::atomic<uint64_t> audioCallbackEpoch_{0};

    double currentSampleRate_ = 44100.0;
    int currentBlockSize_ = 512;
    juce::AudioBuffer<float> scratchOutBuffer_{2, 4096};
    juce::AudioBuffer<float> scratchInBuffer_{2, 4096};

    juce::MidiBuffer incomingMidi_;
    juce::MidiBuffer incomingQwertyMidi_;
    juce::MidiBuffer incomingPadMidi_;
    uint64_t incomingPadTrackHash_ = 0;
    struct DeviceMidiSlot {
        uint64_t deviceHash = 0;
        juce::MidiBuffer buffer;
    };
    std::array<DeviceMidiSlot, 8> incomingDeviceMidi_{};
    int numDeviceMidiSlots_ = 0;
    juce::MidiBuffer overdubMidi_;
    juce::MidiBuffer overdubPadMidi_;
    juce::SpinLock midiLock_;

    // Preallocated audio-thread swap buffers for per-source MIDI routing
    juce::MidiBuffer blockMidi_;
    juce::MidiBuffer blockQwertyMidi_;
    juce::MidiBuffer blockPadMidi_;
    uint64_t blockPadTrackHash_ = 0;
    std::array<DeviceMidiSlot, 8> blockDeviceMidi_{};

    // Preview / browser audition buffer
    std::shared_ptr<const juce::AudioBuffer<float>> auditionBuffer_;
    std::string auditionFileName_;
    std::atomic<int64_t> auditionReadPos_{-1};
    std::atomic<int64_t> auditionTotalSamples_{0};
    std::atomic<double> auditionSampleRate_{44100.0};
    std::atomic<bool> auditionPlaying_{false};

    // Lock-free Dry/Cleaned A/B cleanup preview
    struct CleanupPreviewData {
        std::shared_ptr<const juce::AudioBuffer<float>> dry;
        std::shared_ptr<const juce::AudioBuffer<float>> cleaned;
        double sampleRate = 48000.0;
        int64_t numSamples = 0;
    };
    struct RetiredCleanupPreview {
        std::shared_ptr<CleanupPreviewData> data;
        uint64_t retiredAtEpoch = 0;
    };
    std::atomic<CleanupPreviewData*> activeCleanupPreview_{nullptr};
    std::shared_ptr<CleanupPreviewData> currentCleanupPreview_;
    std::deque<RetiredCleanupPreview> retiredCleanupPreviews_;
    std::atomic<int64_t> cleanupPreviewReadPos_{0};
    std::atomic<int64_t> cleanupPreviewTotalSamples_{0};
    std::atomic<bool> cleanupPreviewPlaying_{false};
    std::atomic<bool> cleanupPreviewUseCleaned_{true};

    std::atomic<double> manualLatencyOffsetMs_{0.0};
    enum class LoopbackState : int { Idle = 0, Settling = 1, Listening = 2, Done = 3, TimedOut = 4 };
    std::atomic<int> loopbackState_{0};
    std::atomic<int64_t> loopbackSamplesElapsed_{0};
    std::atomic<double> loopbackResultMs_{-1.0};
    mutable std::mutex auditionMutex_;

    std::atomic<double> cpuLoadPercent_{0.0};
    std::atomic<int> xrunCount_{0};
    std::atomic<int64_t> lastXrunMs_{0};
    std::atomic<bool> graphRebuildNeeded_{false};
    std::atomic<bool> offlineExportActive_{false};
    std::atomic<float> inputPeakL_{0.0f};
    std::atomic<float> inputPeakR_{0.0f};
    std::array<std::atomic<float>, 4> inputChannelPeaks_{};
    std::atomic<int> activeCallbackInputChannels_{0};
    std::string lastInitError_;
    bool adjustingInputChannels_ = false;
    std::atomic<bool> metronomeEnabled_{false};
    std::atomic<int> timeSigNum_{4};
    MasteringMeter masteringMeter_;
    MidiLearnManager midiLearn_;
    std::atomic<uint64_t> analyzerTrackHash_{0};
};

} // namespace angeldaw
