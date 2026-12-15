#pragma once

#include "SandboxProtocol.h"
#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <juce_audio_processors/juce_audio_processors.h>

namespace angeldaw {

class SandboxedPluginInstance : public juce::AudioPluginInstance {
public:
    SandboxedPluginInstance(const juce::PluginDescription& desc,
                            double sampleRate,
                            int blockSize,
                            std::string format,
                            std::string pluginPath);
    ~SandboxedPluginInstance() override;

    bool launchWorker();
    void shutdownWorker();

    bool isCrashed() const noexcept { return crashed_.load(std::memory_order_acquire); }
    bool reloadFromCachedState();
    void simulateCrashForTesting();

    // juce::AudioPluginInstance
    void fillInPluginDescription(juce::PluginDescription& description) const override;

    // juce::AudioProcessor
    const juce::String getName() const override { return description_.name; }
    void prepareToPlay(double sampleRate, int maximumExpectedSamplesPerBlock) override;
    void releaseResources() override {}
    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;

    double getTailLengthSeconds() const override { return 0.0; }
    bool acceptsMidi() const override { return description_.isInstrument; }
    bool producesMidi() const override { return false; }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    bool sendControlCommand(SandboxControlCmd cmd,
                            int32_t intArg0 = 0,
                            double doubleArg0 = 0.0,
                            const void* payload = nullptr,
                            int32_t payloadSize = 0,
                            int timeoutMs = 2000);

private:
    static BusesProperties makeBusesProperties(const juce::PluginDescription& desc);
    static std::string makeUniqueShmName();

    juce::PluginDescription description_;
    std::string format_;
    std::string pluginPath_;
    double lastSampleRate_ = 44100.0;
    int lastBlockSize_ = 512;

    std::unique_ptr<juce::ChildProcess> childProcess_;
    SharedMemoryRegion shm_;
    SandboxSharedBlock* shmBlock_ = nullptr;

    std::atomic<bool> crashed_{false};
    std::atomic<bool> workerReady_{false};
    std::mutex controlMutex_;
    juce::MemoryBlock cachedState_;
};

} // namespace angeldaw
