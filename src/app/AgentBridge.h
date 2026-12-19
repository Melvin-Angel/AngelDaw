#pragma once

#include "../audio/AudioEngine.h"
#include "../model/ProjectModel.h"

#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <juce_core/juce_core.h>

namespace angeldaw {

/**
 * AgentBridge: Localhost-only HTTP+JSON bridge (default 127.0.0.1:47891) that lets
 * Antigravity agents and external AI tools inspect the live project, control transport,
 * create tracks, load native synths/FX/presets, trigger Inspire/Mutate, and write MIDI clips.
 * All project mutations are safely marshaled onto the JUCE message thread.
 */
class AgentBridge {
public:
    AgentBridge(ProjectModel& project,
                AudioEngine& audioEngine,
                std::function<void()> onProjectMutated);
    ~AgentBridge();

    bool start(int port = 47891);
    void stop();

    int getPort() const noexcept { return port_; }
    bool isRunning() const noexcept { return running_.load(std::memory_order_acquire); }

private:
    void serverLoop();
    std::string handleRequest(const std::string& method,
                              const std::string& path,
                              const std::string& body,
                              int& outStatusCode);

    ProjectModel& project_;
    AudioEngine& audioEngine_;
    std::function<void()> onProjectMutated_;

    int port_ = 47891;
    std::atomic<bool> running_{false};
    std::unique_ptr<juce::StreamingSocket> serverSocket_;
    std::thread serverThread_;
};

} // namespace angeldaw
