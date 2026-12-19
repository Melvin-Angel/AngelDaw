#pragma once

#include "../../model/DrumRackModel.h"
#include "../AudioCache.h"
#include "../PluginProcessing.h"
#include "../native/drums/DrumSynthCore.h"
#include "../native/samplers/SampleAsset.h"
#include "../native/samplers/SamplerVoiceCore.h"
#include "UtilityProcessor.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>

namespace angeldaw {

struct DrumNoteEvent {
    int pitch = 36;
    int64_t startSample = 0;
    float velocity = 0.85f;
    float finePitchSemitones = 0.0f;
};

class DrumRackProcessor {
public:
    using PluginLookupFn = std::function<std::shared_ptr<juce::AudioPluginInstance>(const std::string& slotId)>;

    struct FxSlotRuntime {
        std::shared_ptr<juce::AudioPluginInstance> instance;
        std::atomic<bool> bypassed{false};
    };

    struct OneShotVoice {
        bool active = false;
        double readPos = 0.0;
        double rateRatio = 1.0;
        float velocity = 0.85f;
        float finePitchSemitones = 0.0f;
        double ageSec = 0.0;
        double phase = 0.0;
        int chokeFadeRemaining = 0;
        uint32_t rng = 0x13572468u;
    };

    enum class SynthDrumKind {
        Kick808 = 0,
        Snare,
        ClosedHat,
        OpenHat,
        Perc,
        Sub808
    };

    struct RowRuntime {
        std::string slotId;
        int midiNote = 36;
        SynthDrumKind synthKind = SynthDrumKind::Kick808;
        std::atomic<int> sourceType{static_cast<int>(PadSourceType::DrumSynth)};
        DrumSynthCore drumSynth;
        std::atomic<int> synthModel{0};
        std::atomic<float> synthTune{0.0f};
        std::atomic<float> synthDecay{350.0f};
        std::atomic<float> synthPunch{65.0f};
        std::atomic<float> synthTone{50.0f};
        std::atomic<float> synthGrit{20.0f};
        std::atomic<float> synthGainDb{0.0f};
        std::atomic<int> synthCharacter{0};
        std::atomic<int> synthGritMode{0};
        std::atomic<float> synthStereoWidth{0.0f};

        std::atomic<float> sampleStartNorm{0.0f};
        std::atomic<float> sampleEndNorm{1.0f};
        std::atomic<float> sampleAttackMs{0.5f};
        std::atomic<float> sampleDecayMs{800.0f};
        std::atomic<bool> sampleReverse{false};
        std::atomic<bool> layerBothSources{false};
        std::atomic<float> sendAGainLinear{0.0f};
        std::atomic<float> sendBGainLinear{0.0f};

        std::atomic<bool> mute{false};
        std::atomic<bool> solo{false};
        std::atomic<float> linearGain{1.0f};
        std::atomic<float> pan{0.0f};
        std::atomic<float> pitchSemitones{0.0f};
        int chokeGroup = 0;

        std::shared_ptr<const juce::AudioBuffer<float>> sampleBuffer;
        std::shared_ptr<const SampleAsset> sampleAsset;
        SamplerVoiceCore voiceCore;
        double sampleRate = 44100.0;
        std::shared_ptr<juce::AudioPluginInstance> instrument;
        std::vector<std::unique_ptr<FxSlotRuntime>> rowFx;

        juce::AudioBuffer<float> rowBuffer;
        juce::MidiBuffer rowMidi;
        std::array<OneShotVoice, 8> voices{};
        int nextVoiceIdx = 0;
    };

    void prepare(const DrumRackModel& model,
                 double sampleRate,
                 int maxBlockSize,
                 const PluginLookupFn& pluginLookup,
                 AudioClipCache* audioCache);

    void syncParameters(const DrumRackModel& model) noexcept;
    void allNotesOff() noexcept;

    int getLatencySamples() const noexcept { return latencySamples_; }
    size_t getRowCount() const noexcept { return rows_.size(); }

    void processBlock(juce::AudioBuffer<float>& outBuffer,
                      const juce::MidiBuffer& liveOrTrackMidi,
                      const std::vector<DrumNoteEvent>* scheduledNotes,
                      int64_t playheadSample,
                      bool isPlaying,
                      int numSamples) noexcept;

private:
    static SynthDrumKind inferSynthKind(const std::string& name, int index) noexcept;
    int findRowIndexForLiveNote(int incomingMidiNote) const noexcept;
    void triggerRowVoice(RowRuntime& row, float velocity, float finePitchSemitones) noexcept;
    void renderRowVoices(RowRuntime& row, int numSamples) noexcept;

    bool autoMapControllerPads_ = true;
    int baseMidiNote_ = 36;

    double sampleRate_ = 44100.0;
    int maxBlockSize_ = 512;
    int latencySamples_ = 0;

    std::vector<std::unique_ptr<RowRuntime>> rows_;
    std::vector<std::unique_ptr<FxSlotRuntime>> rackFx_;
    UtilityProcessor rackUtility_;
    juce::AudioBuffer<float> rackBuffer_;
    juce::AudioBuffer<float> pluginScratch_; // padded channels for plugins with aux buses
};

} // namespace angeldaw
