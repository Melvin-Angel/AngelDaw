#pragma once

#include "../model/ProjectModel.h"
#include "AudioCache.h"
#include "MidiScaleChordProcessor.h"
#include "TrackMeterState.h"
#include "TransportEngine.h"
#include "dsp/DrumRackProcessor.h"
#include "dsp/FallbackSynth.h"
#include "dsp/ParallelRackProcessor.h"
#include "dsp/UtilityProcessor.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>

namespace angeldaw {

class PdcDelayLine {
public:
    void prepare(int delaySamples, int maxBlockSize) {
        delay_ = std::max(0, delaySamples);
        writePos_ = 0;
        if (delay_ == 0) {
            bufL_.clear();
            bufR_.clear();
            mask_ = 0;
            return;
        }
        const int needed = delay_ + std::max(64, maxBlockSize) + 16;
        int cap = 1;
        while (cap < needed) cap <<= 1;
        bufL_.assign(static_cast<size_t>(cap), 0.0f);
        bufR_.assign(static_cast<size_t>(cap), 0.0f);
        mask_ = cap - 1;
        writePos_ = 0;
    }

    int getDelaySamples() const noexcept { return delay_; }

    void processInPlace(juce::AudioBuffer<float>& buffer, int numSamples) noexcept {
        if (delay_ <= 0 || mask_ == 0 || buffer.getNumChannels() < 2) return;
        float* L = buffer.getWritePointer(0);
        float* R = buffer.getWritePointer(1);
        for (int i = 0; i < numSamples; ++i) {
            bufL_[static_cast<size_t>(writePos_)] = L[i];
            bufR_[static_cast<size_t>(writePos_)] = R[i];
            const int readPos = (writePos_ - delay_) & mask_;
            L[i] = bufL_[static_cast<size_t>(readPos)];
            R[i] = bufR_[static_cast<size_t>(readPos)];
            writePos_ = (writePos_ + 1) & mask_;
        }
    }

    void writeAndReadDelayed(const juce::AudioBuffer<float>& src,
                             juce::AudioBuffer<float>& dst,
                             int numSamples,
                             float gain) noexcept {
        if (src.getNumChannels() < 2 || dst.getNumChannels() < 2) return;
        if (delay_ <= 0 || mask_ == 0) {
            dst.addFrom(0, 0, src, 0, 0, numSamples, gain);
            dst.addFrom(1, 0, src, 1, 0, numSamples, gain);
            return;
        }
        const float* sL = src.getReadPointer(0);
        const float* sR = src.getReadPointer(1);
        float* dL = dst.getWritePointer(0);
        float* dR = dst.getWritePointer(1);
        for (int i = 0; i < numSamples; ++i) {
            bufL_[static_cast<size_t>(writePos_)] = sL[i];
            bufR_[static_cast<size_t>(writePos_)] = sR[i];
            const int readPos = (writePos_ - delay_) & mask_;
            dL[i] += bufL_[static_cast<size_t>(readPos)] * gain;
            dR[i] += bufR_[static_cast<size_t>(readPos)] * gain;
            writePos_ = (writePos_ + 1) & mask_;
        }
    }

    void writeSilenceAndAdvance(int numSamples) noexcept {
        if (delay_ <= 0 || mask_ == 0 || numSamples <= 0) return;
        for (int i = 0; i < numSamples; ++i) {
            bufL_[static_cast<size_t>(writePos_)] = 0.0f;
            bufR_[static_cast<size_t>(writePos_)] = 0.0f;
            writePos_ = (writePos_ + 1) & mask_;
        }
    }

private:
    int delay_ = 0;
    int writePos_ = 0;
    int mask_ = 0;
    std::vector<float> bufL_;
    std::vector<float> bufR_;
};

struct AudioBusSend {
    int targetReturnBusIndex = -1;
    std::atomic<float> linearGain{0.0f};
    bool preFader = false;
    PdcDelayLine pdcDelay;
};

struct AudioPluginSlotRuntime {
    std::string slotId;
    std::shared_ptr<juce::AudioPluginInstance> instance;
    std::atomic<bool> bypassed{false};
    int sidechainSourceBusIndex = -1;
    float sidechainGainLinear = 1.0f;
    int lastKnownLatencySamples = 0;
    bool lastKnownBypassed = false;
    bool isInstrument = false;
    int preparedMaxBlockSize = 512;
    juce::MidiBuffer fxScratchMidi;
    juce::MidiBuffer instScratchMidi;
};

struct RuntimeAudioClip {
    std::shared_ptr<const juce::AudioBuffer<float>> buffer;
    int64_t startSample = 0;
    int64_t lengthSamples = 0;
    int64_t offsetSamples = 0;
    int64_t fadeInSamples = 0;
    int64_t fadeOutSamples = 0;
    float linearGain = 1.0f;
    bool looped = true;
};

struct RuntimeAutomationPoint {
    int64_t sample = 0;
    float linearGain = 1.0f;
    float curveTension = 0.0f;
    CurveShape curveShape = CurveShape::Standard;
};

struct RuntimeParamAutomation {
    AutomationTargetType targetType = AutomationTargetType::PluginParam;
    int targetIndex = -1; // send index, utility param index, or plugin slot index
    int paramIndex = 0;
    float minValue = 0.0f;
    float maxValue = 1.0f;
    std::vector<RuntimeAutomationPoint> points;
};

struct RuntimeMidiNote {
    int pitch = 60;
    int64_t startSample = 0;
    int64_t endSample = 0;
    float velocity = 0.8f;
    float pan = 0.0f;
    float finePitchSemitones = 0.0f;
    bool slide = false;
};

struct RuntimeMidiCC {
    int controller = 64; // 0..127 CC, 128 = Pitch Bend (-1..+1)
    int64_t sample = 0;
    float value = 0.0f;
};

struct RuntimeModulator {
    ModulatorSource source = ModulatorSource::Manual;
    bool tempoSync = true;
    float rateHz = 1.0f;
    float syncBeats = 1.0f;
    float depth = 0.0f;
    float baseValue = 0.5f;
    double phase = 0.0;
    float envState = 0.0f;
    int targetSlotIndex = -1;
    int paramIndex = 0;
    float minNormalized = 0.0f;
    float maxNormalized = 1.0f;
};

struct AudioBusNode {
    std::string trackId;
    uint64_t trackIdHash = 0;
    TrackType type = TrackType::Audio;
    int busIndex = -1;
    int parentGroupBusIndex = -1; // -1 means routes to Master (for non-Return/non-Master)
    int nestingDepth = 0;

    int ownLatencySamples = 0;
    int arrivalLatencySamples = 0;
    PdcDelayLine mainPdcDelay;

    std::atomic<bool> mute{false};
    std::atomic<bool> solo{false};
    std::atomic<bool> recordArm{false};
    MonitorMode monitorMode = MonitorMode::Auto;
    std::atomic<int> monitorModeAtomic{1};
    std::atomic<int> audioInputChL{0};
    std::atomic<int> audioInputChR{1};
    std::atomic<int> midiFilterMode{0}; // 0=AllIns, 1=QwertyOnly, 2=None, 3=SpecificDevice
    std::atomic<uint64_t> midiDeviceHash{0};
    std::atomic<float> inputGainLinear{1.0f};
    float currentInputGainLinear = 1.0f;
    std::atomic<float> linearVolume{1.0f};
    std::atomic<float> pan{0.0f};

    std::vector<std::unique_ptr<AudioBusSend>> sends;
    std::vector<std::unique_ptr<AudioPluginSlotRuntime>> plugins;
    UtilityProcessor utility;
    bool multibandSplitEnabled = false;
    float mbLowMidHz = 180.0f;
    float mbMidHighHz = 3200.0f;
    float mbLowGain = 1.0f;
    float mbMidGain = 1.0f;
    float mbHighGain = 1.0f;
    ParallelRackProcessor parallelRackDsp;
    juce::AudioBuffer<float> mbLowBuf;
    juce::AudioBuffer<float> mbMidBuf;
    juce::AudioBuffer<float> mbHighBuf;
    FallbackSynth fallbackSynth;
    bool hasHostedInstrument = false;

    std::unique_ptr<DrumRackProcessor> drumRack;
    std::vector<DrumNoteEvent> drumNotes;
    TrackMidiPerformanceConfig midiPerformance;
    KeySignature midiProjectKey;
    MidiScaleChordProcessor midiPerformanceProcessor;
    juce::MidiBuffer liveMidiScratch;
    juce::MidiBuffer emptyLiveMidi;

    std::vector<RuntimeAudioClip> audioClips;
    std::vector<RuntimeMidiNote> midiNotes;
    std::vector<RuntimeMidiCC> midiCCs;
    std::vector<RuntimeAutomationPoint> volumeAutomation;
    std::vector<RuntimeAutomationPoint> panAutomation;
    std::vector<RuntimeParamAutomation> paramAutomations;
    std::vector<RuntimeModulator> modulators;
    juce::MidiBuffer trackMidi;
    std::array<bool, 128> activeScheduledNotes{};

    juce::AudioBuffer<float> buffer;
    juce::AudioBuffer<float> pluginIoBuffer; // 4-ch buffer when sidechain is active
    juce::AudioBuffer<float> inputSource;    // Optional pre-filled source for deterministic tests
    bool hasInputSource = false;

    std::atomic<float> prePeakL{0.0f};
    std::atomic<float> prePeakR{0.0f};
    std::atomic<float> peakL{0.0f};
    std::atomic<float> peakR{0.0f};
    std::atomic<bool> clippedL{false};
    std::atomic<bool> clippedR{false};
};

struct LiveMidiSourceSlot {
    uint64_t deviceHash = 0;
    const juce::MidiBuffer* buffer = nullptr;
};

struct LiveMidiRouting {
    const juce::MidiBuffer* allMidi = nullptr;
    const juce::MidiBuffer* qwertyMidi = nullptr;
    const juce::MidiBuffer* padMidi = nullptr;
    uint64_t padTrackHash = 0;
    std::array<LiveMidiSourceSlot, 8> deviceSlots{};
    int numDeviceSlots = 0;
};

struct AudioGraphSnapshot {
    std::vector<std::unique_ptr<AudioBusNode>> nodes;
    std::vector<int> evalOrder; // Topological evaluation indices
    int masterBusIndex = -1;
    int totalLatencySamples = 0;
    std::atomic<bool> anyLeafSoloed{false};
    double sampleRate = 44100.0;
    double bpm = 140.0;
    int timeSigNumerator = 4;
    int timeSigDenominator = 4;
    int projectKeyRootMidi = 0;
    int projectScaleType = 0;
    int maxBlockSize = 512;
    uint64_t lastAllNotesOffEpoch = 0;
    bool wasPlaying = false;
    bool pendingLoopFlush = false;

    // Preallocated scratch buffers for zero-allocation loop-split chunk rendering
    juce::AudioBuffer<float> chunkOutBuffer;
    juce::AudioBuffer<float> chunkInBuffer;
    juce::MidiBuffer chunkAllMidi;
    juce::MidiBuffer chunkQwertyMidi;
    juce::MidiBuffer chunkPadMidi;
    std::array<juce::MidiBuffer, 8> chunkDeviceMidis;

    AudioBusNode* findNodeByTrackId(const std::string& id) noexcept {
        for (auto& n : nodes) {
            if (n && n->trackId == id) return n.get();
        }
        return nullptr;
    }
};

class AudioGraphBuilder {
public:
    using PluginLookupFn = std::function<std::shared_ptr<juce::AudioPluginInstance>(const std::string& slotId)>;

    static uint64_t hashDeviceName(const std::string& name) noexcept;
    static void parseAudioInputChannels(const std::string& channelName, int& outChL, int& outChR) noexcept;
    static void parseMidiInputRouting(const std::string& devName, int& outMode, uint64_t& outHash) noexcept;

    static std::shared_ptr<AudioGraphSnapshot> buildSnapshot(
        const ProjectModel& project,
        double sampleRate,
        int maxBlockSize,
        const PluginLookupFn& pluginLookup = nullptr,
        AudioClipCache* audioCache = nullptr);

    // Zero-allocation, lock-free audio graph evaluation
    static void renderBlock(AudioGraphSnapshot& snapshot,
                            juce::AudioBuffer<float>& output,
                            int numSamples,
                            int64_t playheadSample,
                            bool isPlaying,
                            const juce::MidiBuffer* liveMidi = nullptr,
                            const juce::AudioBuffer<float>* liveInput = nullptr,
                            bool isRecording = false,
                            const LiveMidiRouting* liveMidiRouting = nullptr,
                            bool flushActiveNotes = false) noexcept;

    // Loop-boundary-aware transport rendering (never skips beat-0 / loopStart events)
    static void renderTransportBlock(AudioGraphSnapshot& snapshot,
                                     TransportEngine& transport,
                                     juce::AudioBuffer<float>& output,
                                     int numSamples,
                                     const juce::MidiBuffer* liveMidi = nullptr,
                                     const juce::AudioBuffer<float>* liveInput = nullptr,
                                     bool metronomeEnabled = false,
                                     int timeSigNum = 4,
                                     const LiveMidiRouting* liveMidiRouting = nullptr) noexcept;

    static void releaseAllActiveNotes(AudioGraphSnapshot& snapshot) noexcept;

    // Convenience 4-arg overload for deterministic offline unit tests (starts at sample 0, playing=true)
    static void renderBlock(AudioGraphSnapshot& snapshot,
                            juce::AudioBuffer<float>& output,
                            int numSamples,
                            juce::MidiBuffer* liveMidi = nullptr) noexcept {
        renderBlock(snapshot, output, numSamples, 0, true, liveMidi, nullptr, false, nullptr);
    }

    static float dbToLinear(float db) noexcept {
        return (db <= -60.0f) ? 0.0f : std::pow(10.0f, db / 20.0f);
    }
};

} // namespace angeldaw
