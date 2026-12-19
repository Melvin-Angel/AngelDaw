#pragma once

#include "../NativeDeviceBase.h"
#include "../samplers/SampleAsset.h"
#include "../samplers/SamplerVoiceCore.h"
#include "../synths/SynthDspModules.h"

#include <array>
#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace angeldaw {

/**
 * QuickSampler: Single-sample creative instrument with 3 modes:
 * - Classic: Polyphonic/Mono-Legato chromatic playback, Amp ADSR, Loop (Off/Forward/PingPong) + Crossfade
 * - 1-Shot: Trigger/Gate drum & FX playback, Fade In/Out, Cut-Itself, Pitch Envelope
 * - Slice: Transient/Beat/Region/Manual slicing mapped chromatically from C1 (MIDI 36)
 *
 * Includes per-voice ZDF multimode filter + Filter ADSR + tempo-synced LFO.
 * Lock-free sample & slice swapping for zero allocations/locks on the audio thread.
 */
class QuickSamplerDevice : public NativeDeviceBase {
public:
    enum class Mode : int {
        Classic = 0,
        OneShot = 1,
        Slice   = 2
    };

    enum class SliceMethod : int {
        Transient = 0,
        Beat      = 1,
        Region    = 2,
        Manual    = 3
    };

    enum class SlicePlayMode : int {
        Mono = 0,
        Poly = 1,
        Thru = 2
    };

    struct SliceDefinition {
        float startNorm = 0.0f;
        float endNorm = 1.0f;
        std::string name;
    };

    struct SliceOverride {
        float gainDb = 0.0f;
        float pan = 0.0f;
        float pitchSemis = 0.0f;
        bool reverse = false;
        int chokeGroup = 1;
        float filterCutoffOffsetOct = 0.0f;
    };

    static constexpr int kMaxSlices = 64;

    QuickSamplerDevice();
    ~QuickSamplerDevice() override = default;

    std::string getDeviceId() const override { return "angeldaw.quick_sampler"; }
    std::string getDeviceDisplayName() const override { return "QuickSampler"; }
    std::string getDeviceCategory() const override { return "Instruments"; }
    juce::Colour getAccentColour() const override;
    bool isNativeInstrument() const override { return true; }

    std::vector<FactoryPreset> getFactoryPresets() const override;

    // -------------------------------------------------------------------------
    // Sample Management (off-audio-thread load, lock-free swap)
    // -------------------------------------------------------------------------
    bool loadSampleFile(const juce::File& file, const std::string& relPath = {});
    void loadSampleAsync(const juce::File& file, const std::string& relPath = {});
    void setSampleAsset(std::shared_ptr<const SampleAsset> asset);
    std::shared_ptr<const SampleAsset> getSampleAsset() const;

    void autoDetectRootKey();
    void normalizeSample();

    // -------------------------------------------------------------------------
    // Slicing (lock-free double-buffered for audio thread)
    // -------------------------------------------------------------------------
    std::vector<float> getSliceMarkersNorm() const;
    void setSliceMarkersNorm(const std::vector<float>& markers);
    void reslice(int sliceMethod, float sensitivityOrCount, double bpm = 0.0);
    std::vector<SliceDefinition> getSliceDefinitions() const;
    SliceOverride getSliceOverride(int sliceIndex) const;
    void setSliceOverride(int sliceIndex, const SliceOverride& ov);

    std::function<void()> onSliceToDrumRackRequested;

    // -------------------------------------------------------------------------
    // UI Audition & Telemetry
    // -------------------------------------------------------------------------
    void triggerPreviewNote(int midiNote, float velocity = 0.85f) noexcept;
    void releasePreviewNote(int midiNote) noexcept;

    void copyPlayheads(std::array<float, SamplerVoiceCore::kMaxPlayheadTelemetry>& dst) const noexcept {
        voiceCore_.copyPlayheads(dst);
    }
    int getActiveVoiceCount() const noexcept {
        return voiceCore_.getActiveVoiceCount();
    }
    uint64_t getAssetVersion() const noexcept {
        return assetVersion_.load(std::memory_order_acquire);
    }

    // -------------------------------------------------------------------------
    // State Persistence
    // -------------------------------------------------------------------------
    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

protected:
    void prepareNative(double sampleRate, int maxBlockSize) override;
    void processNativeBlock(juce::AudioBuffer<float>& buffer,
                            juce::MidiBuffer& midiMessages,
                            const MusicalContext& ctx) override;
    void resetNative() override;

private:
    struct PreviewEvent {
        int midiNote = 60;
        float velocity = 0.85f;
        bool isNoteOn = true;
    };

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    SamplerVoiceParams buildVoiceParams(const SampleAsset* asset) const noexcept;
    void triggerNoteForMode(int midiNote,
                            float velocity,
                            const SampleAsset* asset,
                            const SamplerVoiceParams& baseParams,
                            const float* sliceMarkers,
                            int sliceCount) noexcept;
    void buildDefaultSlicesForAsset(const SampleAsset* asset);

    // 4-slot lock-free sample swap
    std::array<std::shared_ptr<const SampleAsset>, 4> assetSlots_{};
    std::atomic<int> activeAssetSlot_{0};
    std::atomic<uint64_t> assetVersion_{0};
    mutable std::mutex assetWriteMutex_;

    // Double-buffered slice markers for lock-free audio-thread reads
    std::array<std::array<float, kMaxSlices>, 2> sliceSlots_{};
    std::array<std::array<SliceOverride, kMaxSlices>, 2> sliceOverrideSlots_{};
    std::array<int, 2> sliceCounts_{ { 0, 0 } };
    std::atomic<int> activeSliceSlot_{0};
    mutable std::mutex sliceWriteMutex_;

    // Lock-free SPSC-style ring buffer for UI preview notes
    static constexpr int kPreviewQueueSize = 32;
    std::array<PreviewEvent, kPreviewQueueSize> previewQueue_{};
    std::atomic<int> previewWritePos_{0};
    std::atomic<int> previewReadPos_{0};

    SamplerVoiceCore voiceCore_;
    SynthMasterFx masterFx_;
    float pitchBendSemitones_ = 0.0f;
    std::atomic<double> lastBpm_{120.0};
};

} // namespace angeldaw
