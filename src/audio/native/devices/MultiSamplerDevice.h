#pragma once

#include "../NativeDeviceBase.h"
#include "../samplers/SampleAsset.h"
#include "../samplers/SamplerVoiceCore.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace angeldaw {

/**
 * Multi-sample instrument with up to 128 key/velocity/round-robin zones,
 * lock-free double-buffered zone table for the audio thread, and global
 * SamplerVoiceCore synth/modulation engine (Amp ADSR, Filter ADSR, ZDF
 * Multimode Filter, LFO, Mono/Legato + Glide, Gain, Pan).
 */
class MultiSamplerDevice : public NativeDeviceBase {
public:
    static constexpr int kMaxZones = 128;

    enum class RoundRobinMode : int {
        Off = 0,
        Sequential = 1,
        Random = 2
    };

    struct SampleZone {
        int id = 0;
        std::shared_ptr<const SampleAsset> asset;
        std::string filePath;
        std::string displayName;

        int lowKey = 0;        // 0..127
        int highKey = 127;     // 0..127
        int rootKey = 60;      // 0..127
        int lowVel = 1;        // 1..127
        int highVel = 127;     // 1..127
        int rrGroup = 1;       // 1..8

        float gainDb = 0.0f;   // -24..+12
        float pan = 0.0f;      // -1..+1
        int transposeSt = 0;   // -48..+48
        float detuneCt = 0.0f; // -100..+100

        float startNorm = 0.0f;
        float endNorm = 1.0f;
        bool loopEnabled = false;
        float loopStartNorm = 0.0f;
        float loopEndNorm = 1.0f;
        bool reverse = false;
        bool oneShot = false;
    };

    MultiSamplerDevice();
    ~MultiSamplerDevice() override;

    std::string getDeviceId() const override { return "angeldaw.multi_sampler"; }
    std::string getDeviceDisplayName() const override { return "MultiSampler"; }
    std::string getDeviceCategory() const override { return "Instruments"; }
    juce::Colour getAccentColour() const override;
    bool isNativeInstrument() const override { return true; }

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    // -------------------------------------------------------------------------
    // Message-Thread Zone Management & Auto-Mapping
    // -------------------------------------------------------------------------
    void addSampleFiles(const std::vector<juce::File>& files, int dropKey = -1, int dropVel = -1);
    void autoMapByPitch();
    void autoMapChromatically(int startMidi = 36);
    void autoMapVelocityLayers();

    std::vector<SampleZone> getZonesSnapshot() const;
    int getZoneCount() const noexcept { return zoneCount_.load(std::memory_order_relaxed); }
    void updateZone(int zoneId, const SampleZone& updated);
    int addZone(SampleZone zone);
    void removeZone(int zoneId);
    void clearZones();

    // -------------------------------------------------------------------------
    // UI Audition & Lock-Free Telemetry
    // -------------------------------------------------------------------------
    void triggerPreviewNote(int midiNote, int vel127 = 100) noexcept;
    void stopPreviewNote(int midiNote) noexcept;

    int getActiveVoiceCount() const noexcept { return voiceCore_.getActiveVoiceCount(); }
    int getLastTriggeredZoneId() const noexcept { return lastTriggeredZoneId_.load(std::memory_order_relaxed); }
    void copyPlayheads(std::array<float, SamplerVoiceCore::kMaxPlayheadTelemetry>& dst) const noexcept {
        voiceCore_.copyPlayheads(dst);
    }

    std::function<void()> onZonesChanged;

protected:
    void prepareNative(double sampleRate, int maxBlockSize) override;
    void processNativeBlock(juce::AudioBuffer<float>& buffer,
                            juce::MidiBuffer& midiMessages,
                            const MusicalContext& ctx) override;
    void resetNative() override;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    void publishZonesLocked();
    void triggerZoneNoteOn(const SampleZone& zone,
                           int midiNote,
                           float velNorm,
                           const SamplerVoiceParams& baseParams) noexcept;
    SamplerVoiceParams buildBaseVoiceParams() const noexcept;

    SamplerVoiceCore voiceCore_;
    double lastSampleRate_ = 44100.0;

    // Authoritative message-thread zone list + double-buffered lock-free snapshots for audio thread
    mutable std::mutex zoneEditMutex_;
    std::vector<SampleZone> zones_;
    int nextZoneId_ = 1;
    std::array<std::vector<SampleZone>, 2> zoneSnapshots_;
    std::atomic<int> activeZoneSnap_{0};
    std::atomic<int> zoneCount_{0};
    std::shared_ptr<std::atomic<bool>> aliveFlag_;

    // Audio-thread Round-Robin state (zero allocation)
    std::array<uint32_t, 128> rrCounters_{};
    uint32_t rngState_ = 0x9E3779B9u;
    std::atomic<int> lastTriggeredZoneId_{-1};

    // Lock-free single-slot UI audition trigger
    std::atomic<int> pendingPreviewNoteOn_{-1};
    std::atomic<int> pendingPreviewVel_{100};
    std::atomic<int> pendingPreviewNoteOff_{-1};
};

} // namespace angeldaw
