#pragma once

#include <clap/clap.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace angeldaw {

/**
 * Full CLAP C ABI plugin instance bridging CLAP audio/MIDI/params/state/latency/GUI
 * into JUCE AudioPluginInstance for AngelDaw.
 */
class ClapPluginInstance : public juce::AudioPluginInstance {
public:
    static std::shared_ptr<ClapPluginInstance> createFromFile(const std::string& filePath,
                                                              const std::string& clapPluginId);

    ~ClapPluginInstance() override;

    // juce::AudioPluginInstance overrides
    void fillInPluginDescription(juce::PluginDescription& desc) const override;
    const juce::String getName() const override { return pluginName_; }
    bool acceptsMidi() const override { return acceptsMidi_; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return tailSeconds_; }

    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void prepareToPlay(double sampleRate, int maximumExpectedSamplesPerBlock) override;
    void releaseResources() override;
    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) override;

    bool hasEditor() const override { return hasGui_; }
    juce::AudioProcessorEditor* createEditor() override;

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return "Default"; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    // Testable helper: translate JUCE MidiBuffer into CLAP note/MIDI events without allocation
    static void translateMidiToClapEvents(const juce::MidiBuffer& midi,
                                          std::vector<clap_event_note_t>& outNotes,
                                          std::vector<clap_event_midi_t>& outMidi,
                                          std::vector<const clap_event_header_t*>& outSortedPtrs) noexcept;

    const clap_plugin_t* getClapPlugin() const noexcept { return plugin_; }
    const clap_plugin_gui_t* getClapGui() const noexcept { return extGui_; }

private:
    class ClapParameter;

    ClapPluginInstance();

    void queryExtensionsAndParams();
    void enqueueParamEditFromUi(clap_id paramId, double plainValue) noexcept;

    // clap_host_t callbacks
    static const void* CLAP_ABI hostGetExtension(const clap_host_t* host, const char* extensionId);
    static void CLAP_ABI hostRequestRestart(const clap_host_t* host);
    static void CLAP_ABI hostRequestProcess(const clap_host_t* host);
    static void CLAP_ABI hostRequestCallback(const clap_host_t* host);

    juce::DynamicLibrary library_;
    const clap_plugin_entry_t* entry_ = nullptr;
    const clap_plugin_t* plugin_ = nullptr;
    clap_host_t host_{};

    const clap_plugin_audio_ports_t* extAudioPorts_ = nullptr;
    const clap_plugin_note_ports_t* extNotePorts_ = nullptr;
    const clap_plugin_params_t* extParams_ = nullptr;
    const clap_plugin_state_t* extState_ = nullptr;
    const clap_plugin_latency_t* extLatency_ = nullptr;
    const clap_plugin_tail_t* extTail_ = nullptr;
    const clap_plugin_gui_t* extGui_ = nullptr;

    std::string filePath_;
    std::string clapId_;
    juce::String pluginName_{ "CLAP Plugin" };
    juce::String vendorName_{ "CLAP" };
    juce::String versionStr_{ "1.0.0" };
    bool isInstrument_ = false;
    bool acceptsMidi_ = false;
    bool hasGui_ = false;
    double tailSeconds_ = 0.0;
    bool isActivated_ = false;
    bool isProcessing_ = false;

    // Pre-allocated RT audio/event scratch buffers (zero alloc in processBlock)
    static constexpr int kMaxEvents = 512;
    std::vector<clap_event_note_t> noteEventPool_;
    std::vector<clap_event_midi_t> midiEventPool_;
    std::vector<clap_event_param_value_t> paramEventPool_;
    std::vector<const clap_event_header_t*> inEventPtrs_;
    std::vector<float*> audioInPtrs_;
    std::vector<float*> audioOutPtrs_;

    struct PendingParamEdit {
        clap_id paramId = 0;
        double value = 0.0;
    };
    static constexpr int kParamRingSize = 256;
    std::array<PendingParamEdit, kParamRingSize> paramRing_{};
    std::atomic<int> paramWriteIdx_{ 0 };
    std::atomic<int> paramReadIdx_{ 0 };

    std::atomic<bool> aliveFlag_{ true };
};

/**
 * JUCE AudioPluginFormat wrapper for CLAP plugins.
 */
class ClapPluginFormat : public juce::AudioPluginFormat {
public:
    ClapPluginFormat() = default;
    ~ClapPluginFormat() override = default;

    juce::String getName() const override { return "CLAP"; }
    void findAllTypesForFile(juce::OwnedArray<juce::PluginDescription>& results,
                             const juce::String& fileOrIdentifier) override;
    bool fileMightContainThisPluginType(const juce::String& fileOrIdentifier) override;
    juce::String getNameOfPluginFromIdentifier(const juce::String& fileOrIdentifier) override;
    bool pluginNeedsRescanning(const juce::PluginDescription&) override { return false; }
    bool doesPluginStillExist(const juce::PluginDescription& desc) override;
    bool canScanForPlugins() const override { return true; }
    bool isTrivialToScan() const override { return false; }
    juce::StringArray searchPathsForPlugins(const juce::FileSearchPath& directoriesToSearch,
                                            bool recursive,
                                            bool allowPluginsWhichRequireAsynchronousRescan = false) override;
    juce::FileSearchPath getDefaultLocationsToSearch() override;

protected:
    void createPluginInstance(const juce::PluginDescription& description,
                              double initialSampleRate,
                              int initialBufferSize,
                              PluginCreationCallback callback) override;
    bool requiresUnblockedMessageThreadDuringCreation(const juce::PluginDescription&) const override { return false; }
};

} // namespace angeldaw
