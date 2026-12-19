#pragma once

#include <clap/clap.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace angeldaw {

struct DiscoveredPluginInfo {
    std::string id;
    std::string name;
    std::string manufacturer;
    std::string format; // "VST3", "CLAP", or "Stock"
    std::string fileOrIdentifier;
    bool isInstrument = false;
    bool isBundledDefault = false;
    std::string defaultRole; // "sampler", "eq", "compressor", "limiter", "reverb", "delay", "saturation", "modulation"
    juce::PluginDescription juceDesc;
};

class PluginHostManager {
public:
    PluginHostManager();
    ~PluginHostManager();

    void setSearchPaths(const std::vector<std::string>& paths);
    std::vector<std::string> getSearchPaths() const;
    static std::vector<std::string> getDefaultSearchPaths();
    static juce::File getAppDataDir();
    static juce::File getBundledPluginsDir();

    // Persistence & Bundled Default Plugins
    void loadBundledDefaultPlugins();
    void loadCachedPlugins();
    void saveCachedPlugins() const;

    // Out-of-process crash-isolated scanning
    void scanPlugins(); // Synchronous out-of-process scan
    void startAsyncScan(std::function<void(int done, int total, const std::string& currentName)> onProgress,
                        std::function<void()> onFinished);
    void cancelScan();
    bool isScanning() const noexcept { return scanning_.load(std::memory_order_acquire); }

    // Called by `--scan-plugin <format> <filePath>` child worker process
    static std::string scanSinglePluginFileToJson(const std::string& format, const std::string& filePath);

    std::vector<DiscoveredPluginInfo> getDiscoveredPlugins() const;
    std::vector<DiscoveredPluginInfo> getBundledDefaultPlugins() const;
    const DiscoveredPluginInfo* findDefaultPluginForRole(const std::string& role) const;
    const DiscoveredPluginInfo* findPluginById(const std::string& pluginId) const;

    static bool configureStereoPluginBusLayout(juce::AudioPluginInstance& instance, bool enableSidechain = false);

    std::shared_ptr<juce::AudioPluginInstance> createPluginInstance(const std::string& slotId,
                                                                    const DiscoveredPluginInfo& info,
                                                                    double sampleRate,
                                                                    int blockSize);

    void prepareAllInstances(double sampleRate, int blockSize);
    void prepareAllInstancesForOffline(double sampleRate, int blockSize, bool nonRealtime);
    std::shared_ptr<juce::AudioPluginInstance> getSlotInstance(const std::string& slotId) const;
    void removeSlotInstance(const std::string& slotId);
    void clearAllSlotInstances();

    void setSandboxingEnabled(bool enabled) noexcept { sandboxingEnabled_.store(enabled, std::memory_order_relaxed); }
    bool isSandboxingEnabled() const noexcept { return sandboxingEnabled_.load(std::memory_order_relaxed); }
    static void setRunningInSandboxWorker(bool inWorker) noexcept;
    static bool isRunningInSandboxWorker() noexcept;

    static std::string savePluginStateBase64(juce::AudioPluginInstance& instance);
    static bool restorePluginStateBase64(juce::AudioPluginInstance& instance, const std::string& base64);

private:
    struct ScanCandidate {
        std::string format;
        std::string path;
        std::string displayName;
    };
    std::vector<ScanCandidate> collectScanCandidates(const std::vector<std::string>& paths,
                                                     const std::vector<std::string>& blacklist) const;
    std::vector<DiscoveredPluginInfo> runOutOfProcessScan(
        const std::vector<ScanCandidate>& candidates,
        std::vector<std::string>& inOutBlacklist,
        const std::function<void(int done, int total, const std::string& currentName)>& onProgress);

    class ScanThread;
    std::unique_ptr<ScanThread> scanThread_;

    juce::AudioPluginFormatManager formatManager_;
    mutable std::mutex dataMutex_;
    mutable std::mutex activeInstancesMutex_;
    std::vector<std::string> searchPaths_;
    std::vector<DiscoveredPluginInfo> stockPlugins_;
    std::vector<DiscoveredPluginInfo> discovered_;
    std::vector<std::string> blacklist_;
    std::unordered_map<std::string, std::shared_ptr<juce::AudioPluginInstance>> activeInstances_;
    std::atomic<bool> sandboxingEnabled_{false};
    std::atomic<bool> scanning_{false};
    std::atomic<bool> cancelRequested_{false};
};

} // namespace angeldaw
