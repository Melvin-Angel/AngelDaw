#pragma once

#include "SandboxProtocol.h"
#include <atomic>
#include <memory>
#include <string>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

namespace angeldaw {

class PluginSandboxWorker : private juce::Timer {
public:
    PluginSandboxWorker();
    ~PluginSandboxWorker() override;

    bool start(const std::string& shmName,
               const std::string& format,
               const std::string& pluginPath);
    void stop();

private:
    class AudioWorkerThread;
    class EditorWindow;

    void timerCallback() override;
    void handleControlCommand(SandboxControlCmd cmd);
    void processAudioRequest();

    SharedMemoryRegion shm_;
    SandboxSharedBlock* shmBlock_ = nullptr;

    juce::AudioPluginFormatManager formatManager_;
    std::unique_ptr<juce::AudioPluginInstance> instance_;
    std::unique_ptr<EditorWindow> editorWindow_;
    std::unique_ptr<AudioWorkerThread> audioThread_;

    juce::AudioBuffer<float> stereoBuffer_{2, kSandboxMaxBlockSize};
    juce::AudioBuffer<float> scratchBuffer_{kSandboxMaxChannels, kSandboxMaxBlockSize};
    juce::MidiBuffer midiBuffer_;
    std::atomic<bool> audioPaused_{false};
};

} // namespace angeldaw
