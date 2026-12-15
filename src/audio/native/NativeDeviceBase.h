#pragma once

#include "MusicalContext.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <juce_gui_basics/juce_gui_basics.h>

namespace angeldaw {

/**
 * Base class for all AngelDaw Native FX (and future native instruments).
 * Inherits juce::AudioPluginInstance so it plugs seamlessly into PluginHostManager,
 * AudioGraphBuilder (PDC, sidechain, automation, macro mappings), FxChainPanel,
 * FxGroupSlot, and ProjectSerializer.
 */
class NativeDeviceBase : public juce::AudioPluginInstance {
public:
    enum class OversamplingMode : int {
        Off = 0,
        x2  = 1,
        x4  = 2
    };

    struct FactoryPreset {
        std::string name;
        std::vector<std::pair<std::string, float>> paramValues; // paramId -> actual (denormalized) value
    };

    struct TelemetrySnapshot {
        float inPeakL = 0.0f;
        float inPeakR = 0.0f;
        float outPeakL = 0.0f;
        float outPeakR = 0.0f;
        float grDb = 0.0f;
    };

    NativeDeviceBase(juce::AudioProcessorValueTreeState::ParameterLayout layout,
                     bool hasSidechainBus = false,
                     bool useBaseMixAndOutput = true);
    ~NativeDeviceBase() override = default;

    // -------------------------------------------------------------------------
    // Device Metadata (pure virtual)
    // -------------------------------------------------------------------------
    virtual std::string getDeviceId() const = 0;
    virtual std::string getDeviceDisplayName() const = 0;
    virtual std::string getDeviceCategory() const = 0; // "Dynamics", "EQ & Filter", "Distortion", "Space & Delay", "Modulation", "Creative & Lo-Fi", "Instruments"
    virtual juce::Colour getAccentColour() const = 0;
    virtual bool isNativeInstrument() const { return false; }

    // -------------------------------------------------------------------------
    // juce::AudioPluginInstance overrides
    // -------------------------------------------------------------------------
    void fillInPluginDescription(juce::PluginDescription& desc) const override;
    const juce::String getName() const override { return juce::String(getDeviceDisplayName()); }
    bool acceptsMidi() const override { return isNativeInstrument(); }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void prepareToPlay(double sampleRate, int maximumExpectedSamplesPerBlock) override;
    void releaseResources() override {}
    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) override;

    // Native devices use AngelDaw's own NativeDevicePopOutWindow / StripView
    bool hasEditor() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentPresetIndex_.load(std::memory_order_relaxed); }
    void setCurrentProgram(int index) override { loadPreset(index); }
    const juce::String getProgramName(int index) override;
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    // -------------------------------------------------------------------------
    // Factory Presets
    // -------------------------------------------------------------------------
    virtual std::vector<FactoryPreset> getFactoryPresets() const { return {}; }
    bool loadPreset(int index);
    int getCurrentPresetIndex() const noexcept { return currentPresetIndex_.load(std::memory_order_relaxed); }

    // -------------------------------------------------------------------------
    // Audio-Thread Context & External Sidechain (set by AudioGraphBuilder)
    // -------------------------------------------------------------------------
    void setMusicalContext(const MusicalContext& ctx) noexcept { musicalContext_ = ctx; }
    const MusicalContext& getMusicalContext() const noexcept { return musicalContext_; }

    void setExternalSidechainBuffer(const juce::AudioBuffer<float>* scBuffer) noexcept {
        externalSidechainBuffer_ = scBuffer;
    }
    const juce::AudioBuffer<float>* getExternalSidechainBuffer() const noexcept {
        return externalSidechainBuffer_;
    }

    // -------------------------------------------------------------------------
    // APVTS & Parameter Helpers
    // -------------------------------------------------------------------------
    juce::AudioProcessorValueTreeState& getApvts() noexcept { return apvts_; }
    const juce::AudioProcessorValueTreeState& getApvts() const noexcept { return apvts_; }
    juce::UndoManager& getUndoManager() noexcept { return undoManager_; }

    // -------------------------------------------------------------------------
    // Lock-Free Telemetry (read at 30 Hz by UI)
    // -------------------------------------------------------------------------
    TelemetrySnapshot getTelemetry() const noexcept {
        return {
            inPeakL_.load(std::memory_order_relaxed),
            inPeakR_.load(std::memory_order_relaxed),
            outPeakL_.load(std::memory_order_relaxed),
            outPeakR_.load(std::memory_order_relaxed),
            grDb_.load(std::memory_order_relaxed)
        };
    }

    // Copy latest scope samples (up to 512) into dst; returns number copied
    int copyScopeSamples(float* dst, int maxCount) const noexcept;
    // Copy latest FFT samples (up to 4096) into dst; returns number copied
    int copyFftSamples(float* dst, int maxCount) const noexcept;
    int copyPreFftSamples(float* dst, int maxCount) const noexcept;

    double getPreparedSampleRate() const noexcept { return preparedSampleRate_; }
    int getPreparedBlockSize() const noexcept { return preparedBlockSize_; }

protected:
    // Subclasses implement their DSP here.
    // Buffer is already at the active oversampled rate if setOversamplingMode != Off,
    // or at base sampleRate if Off.
    virtual void prepareNative(double sampleRate, int maxBlockSize) = 0;
    virtual void processNativeBlock(juce::AudioBuffer<float>& buffer,
                                    juce::MidiBuffer& midiMessages,
                                    const MusicalContext& ctx) = 0;
    virtual void resetNative() {}

    // Helper for subclasses to register smoothed parameters
    struct SmoothedParamHandle {
        std::atomic<float>* rawValue = nullptr;
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smoother;
        float defaultVal = 0.0f;
        bool isLogarithmic = false;

        float getTarget() const noexcept {
            return rawValue ? rawValue->load(std::memory_order_relaxed) : defaultVal;
        }
        float getNext() noexcept {
            smoother.setTargetValue(getTarget());
            return smoother.getNextValue();
        }
        float getCurrent() noexcept {
            smoother.setTargetValue(getTarget());
            return smoother.getCurrentValue();
        }
        void skip(int numSamples) noexcept {
            smoother.setTargetValue(getTarget());
            smoother.skip(numSamples);
        }
        void reset(double sampleRate, double rampSeconds = 0.015) noexcept {
            smoother.reset(sampleRate, rampSeconds);
            smoother.setCurrentAndTargetValue(getTarget());
        }
    };

    SmoothedParamHandle* registerSmoothedParam(const juce::String& paramId, double rampSeconds = 0.015);
    float getParamValue(const juce::String& paramId, float fallback = 0.0f) const noexcept;

    // Oversampling control (pre-allocates x2 and x4 stages in prepareToPlay)
    void setOversamplingMode(OversamplingMode mode) noexcept;
    OversamplingMode getOversamplingMode() const noexcept { return oversamplingMode_; }
    double getEffectiveProcessingSampleRate() const noexcept;

    // Optional base Mix (0..100%) and Output Gain (-24..+12 dB) parameter IDs if subclass includes them
    void setMixParamId(const juce::String& id) { mixParamId_ = id; }
    void setOutputGainParamId(const juce::String& id) { outputGainParamId_ = id; }
    void setAutoGainEnabled(bool enabled) noexcept { autoGainEnabled_ = enabled; }
    void setExtraLatencySamples(int samples) noexcept {
        extraLatencySamples_ = std::max(0, samples);
        updateTotalLatency();
    }

    // Telemetry writers for subclasses (lock-free, audio-thread safe)
    void setGainReductionDb(float grDb) noexcept { grDb_.store(grDb, std::memory_order_relaxed); }
    void pushScopeSample(float monoSample) noexcept;
    void pushFftSample(float preMono, float postMono) noexcept;

    // Utility to add standard mix & output gain params to a layout
    static void addStandardMixOutputParams(juce::AudioProcessorValueTreeState::ParameterLayout& layout,
                                           float defaultMixPct = 100.0f,
                                           float defaultOutDb = 0.0f);

private:
    static BusesProperties makeNativeBusesLayout(bool hasSidechainBus);
    void updateTotalLatency() noexcept;
    static void sanitizeBuffer(juce::AudioBuffer<float>& buffer, int numSamples) noexcept;

    juce::UndoManager undoManager_;
    juce::AudioProcessorValueTreeState apvts_;
    bool hasSidechainBus_ = false;
    bool useBaseMixAndOutput_ = true;

    double preparedSampleRate_ = 44100.0;
    int preparedBlockSize_ = 512;

    MusicalContext musicalContext_{};
    const juce::AudioBuffer<float>* externalSidechainBuffer_ = nullptr;

    // Pre-allocated oversamplers (2x and 4x) — zero audio-thread allocation
    std::unique_ptr<juce::dsp::Oversampling<float>> oversampler2x_;
    std::unique_ptr<juce::dsp::Oversampling<float>> oversampler4x_;
    OversamplingMode oversamplingMode_ = OversamplingMode::Off;
    int extraLatencySamples_ = 0;

    // Pre-allocated dry buffer + latency-compensated dry delay line
    juce::AudioBuffer<float> dryBuffer_;
    std::vector<float> dryDelayL_;
    std::vector<float> dryDelayR_;
    int dryDelayMask_ = 0;
    int dryDelayWritePos_ = 0;

    // Auto-gain RMS trackers & per-sample smoothed mix/output state
    bool autoGainEnabled_ = false;
    float autoGainInRms_ = 0.0f;
    float autoGainOutRms_ = 0.0f;
    float smoothedMakeup_ = 1.0f;
    float smoothedMix_ = 1.0f;
    float smoothedOutGain_ = 1.0f;

    juce::String mixParamId_ = "mix";
    juce::String outputGainParamId_ = "output_gain";
    std::vector<std::unique_ptr<SmoothedParamHandle>> smoothedParams_;
    std::vector<double> smoothedParamRampSecs_;

    std::atomic<int> currentPresetIndex_{0};

    // Telemetry
    std::atomic<float> inPeakL_{0.0f};
    std::atomic<float> inPeakR_{0.0f};
    std::atomic<float> outPeakL_{0.0f};
    std::atomic<float> outPeakR_{0.0f};
    std::atomic<float> grDb_{0.0f};

    static constexpr int kScopeSize = 512;
    std::array<float, kScopeSize> scopeRing_{};
    std::atomic<int> scopeWritePos_{0};

    static constexpr int kFftRingSize = 4096;
    std::array<float, kFftRingSize> fftPreRing_{};
    std::array<float, kFftRingSize> fftPostRing_{};
    std::atomic<int> fftWritePos_{0};
};

} // namespace angeldaw
