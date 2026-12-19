#include "PluginHostManager.h"
#include "clap/ClapPluginInstance.h"
#include "dsp/StockDevices.h"
#include "native/NativeDeviceRegistry.h"
#include "sandbox/SandboxedPluginInstance.h"

#include <nlohmann/json.hpp>
#include <algorithm>
#include <fstream>

namespace angeldaw {

using json = nlohmann::json;

class PluginHostManager::ScanThread : public juce::Thread {
public:
    ScanThread(PluginHostManager& owner,
               std::vector<ScanCandidate> candidates,
               std::vector<std::string> blacklist,
               std::function<void(int, int, const std::string&)> onProgress,
               std::function<void()> onFinished)
        : juce::Thread("AngelDawPluginScanner"),
          owner_(owner),
          candidates_(std::move(candidates)),
          blacklist_(std::move(blacklist)),
          onProgress_(std::move(onProgress)),
          onFinished_(std::move(onFinished)) {}

    void run() override {
        auto results = owner_.runOutOfProcessScan(candidates_, blacklist_, [this](int done, int total, const std::string& name) {
            if (onProgress_) {
                auto cb = onProgress_;
                juce::MessageManager::callAsync([cb, done, total, name]() {
                    cb(done, total, name);
                });
            }
        });

        if (!threadShouldExit()) {
            {
                std::lock_guard<std::mutex> lock(owner_.dataMutex_);
                owner_.discovered_ = std::move(results);
                owner_.blacklist_ = std::move(blacklist_);
            }
            owner_.saveCachedPlugins();
        }
        owner_.scanning_.store(false, std::memory_order_release);

        if (onFinished_) {
            auto fin = onFinished_;
            juce::MessageManager::callAsync([fin]() { fin(); });
        }
    }

private:
    PluginHostManager& owner_;
    std::vector<ScanCandidate> candidates_;
    std::vector<std::string> blacklist_;
    std::function<void(int, int, const std::string&)> onProgress_;
    std::function<void()> onFinished_;
};

PluginHostManager::PluginHostManager() {
    formatManager_.addDefaultFormats();
    formatManager_.addFormat(new ClapPluginFormat());
    searchPaths_ = getDefaultSearchPaths();
    stockPlugins_ = getBuiltInStockPlugins();
    {
        auto nativePlugins = NativeDeviceRegistry::getDiscoveredNativePlugins();
        stockPlugins_.insert(stockPlugins_.end(), nativePlugins.begin(), nativePlugins.end());
    }
    loadCachedPlugins();
}

PluginHostManager::~PluginHostManager() {
    cancelScan();
}

juce::File PluginHostManager::getAppDataDir() {
    auto dir = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("AngelDaw");
    dir.createDirectory();
    return dir;
}

juce::File PluginHostManager::getBundledPluginsDir() {
    const auto exeDir = juce::File::getSpecialLocation(juce::File::currentExecutableFile).getParentDirectory();
    const juce::File candidates[] = {
        exeDir.getChildFile("plugins").getChildFile("bundled"),
        juce::File::getCurrentWorkingDirectory().getChildFile("plugins").getChildFile("bundled"),
        juce::File("C:/AngelDaw/plugins/bundled")
    };
    for (const auto& c : candidates) {
        if (c.isDirectory()) return c;
    }
    return {};
}

std::vector<std::string> PluginHostManager::getDefaultSearchPaths() {
#if JUCE_WINDOWS
    std::vector<std::string> paths = {
        "C:/Program Files/Common Files/VST3",
        "C:/Program Files/Common Files/CLAP"
    };
    auto localClap = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                         .getParentDirectory().getChildFile("Local/Programs/Common/CLAP");
    if (localClap.isDirectory()) {
        paths.push_back(localClap.getFullPathName().toStdString());
    }
    return paths;
#else
    return {
        "/usr/lib/vst3",
        "/usr/local/lib/vst3",
        "~/.vst3",
        "/usr/lib/clap",
        "/usr/local/lib/clap",
        "~/.clap"
    };
#endif
}

void PluginHostManager::setSearchPaths(const std::vector<std::string>& paths) {
    {
        std::lock_guard<std::mutex> lock(dataMutex_);
        searchPaths_ = paths;
    }
    saveCachedPlugins();
}

std::vector<std::string> PluginHostManager::getSearchPaths() const {
    std::lock_guard<std::mutex> lock(dataMutex_);
    return searchPaths_;
}

namespace {
std::string inferDefaultRoleFromName(const juce::String& name) {
    const auto lower = name.toLowerCase();
    if (lower.contains("just a sample") || lower.contains("sampler")) return "sampler";
    if (lower.contains("equalizer") || lower.contains("eq")) return "eq";
    if (lower.contains("limiter")) return "limiter";
    if (lower.contains("compressor") || lower.contains("multi-comp")) return "compressor";
    if (lower.contains("duskverb") || lower.contains("reverb")) return "reverb";
    if (lower.contains("tape echo") || lower.contains("delay")) return "delay";
    if (lower.contains("angry pig") || lower.contains("saturat")) return "saturation";
    if (lower.contains("chorus") || lower.contains("flanger")) return "modulation";
    return {};
}
} // namespace

void PluginHostManager::loadBundledDefaultPlugins() {
    // Bundled third-party VST3s removed; AngelDaw ships its own 18-device Native Suite.
    return;
    const auto bundledDir = getBundledPluginsDir();
    if (!bundledDir.isDirectory()) return;

    const auto cacheFile = getAppDataDir().getChildFile("bundled_plugins_cache.json");
    std::unordered_map<std::string, std::pair<int64_t, std::vector<DiscoveredPluginInfo>>> cachedByPath;
    if (cacheFile.existsAsFile()) {
        try {
            std::ifstream in(cacheFile.getFullPathName().toStdString());
            json j;
            in >> j;
            if (j.is_array()) {
                for (const auto& item : j) {
                    const auto path = item.value("path", "");
                    const auto mtime = item.value("mtime", int64_t{0});
                    std::vector<DiscoveredPluginInfo> infos;
                    if (item.contains("plugins")) {
                        for (const auto& pj : item.at("plugins")) {
                            DiscoveredPluginInfo info;
                            info.id = pj.value("id", "");
                            info.name = pj.value("name", "");
                            info.manufacturer = pj.value("manufacturer", "AngelDaw Default");
                            info.format = pj.value("format", "VST3");
                            info.fileOrIdentifier = pj.value("fileOrIdentifier", "");
                            info.isInstrument = pj.value("isInstrument", false);
                            info.isBundledDefault = true;
                            info.defaultRole = pj.value("defaultRole", "");
                            if (pj.contains("xml")) {
                                if (auto xml = juce::parseXML(pj.at("xml").get<std::string>())) {
                                    info.juceDesc.loadFromXml(*xml);
                                }
                            }
                            if (!info.id.empty() && !info.name.empty()) infos.push_back(std::move(info));
                        }
                    }
                    if (!path.empty()) cachedByPath[path] = { mtime, std::move(infos) };
                }
            }
        } catch (...) {}
    }

    juce::Array<juce::File> vst3Items;
    bundledDir.findChildFiles(vst3Items, juce::File::findFilesAndDirectories, true, "*.vst3");

    juce::VST3PluginFormat vst3;
    std::vector<DiscoveredPluginInfo> bundledInfos;
    json cacheOut = json::array();
    bool cacheUpdated = false;

    for (const auto& f : vst3Items) {
        if (f.getParentDirectory().getFileExtension().equalsIgnoreCase(".vst3")) continue;
        if (f.getParentDirectory().getParentDirectory().getParentDirectory().getFileExtension().equalsIgnoreCase(".vst3")) continue;

        const auto full = f.getFullPathName().toStdString();
        const int64_t mtime = f.getLastModificationTime().toMilliseconds();
        auto cIt = cachedByPath.find(full);
        std::vector<DiscoveredPluginInfo> filePlugins;

        if (cIt != cachedByPath.end() && cIt->second.first == mtime && !cIt->second.second.empty()) {
            filePlugins = cIt->second.second;
        } else {
            cacheUpdated = true;
            juce::OwnedArray<juce::PluginDescription> types;
            vst3.findAllTypesForFile(types, f.getFullPathName());
            for (const auto* desc : types) {
                if (!desc) continue;
                DiscoveredPluginInfo info;
                info.id = desc->createIdentifierString().toStdString();
                info.name = desc->name.toStdString();
                info.manufacturer = desc->manufacturerName.isNotEmpty() ? desc->manufacturerName.toStdString() : "AngelDaw Default";
                info.format = "VST3";
                info.fileOrIdentifier = desc->fileOrIdentifier.toStdString();
                info.isInstrument = desc->isInstrument;
                info.isBundledDefault = true;
                info.defaultRole = inferDefaultRoleFromName(desc->name);
                info.juceDesc = *desc;
                filePlugins.push_back(std::move(info));
            }
        }

        json plgArr = json::array();
        for (auto& info : filePlugins) {
            json pj = {
                {"id", info.id},
                {"name", info.name},
                {"manufacturer", info.manufacturer},
                {"format", info.format},
                {"fileOrIdentifier", info.fileOrIdentifier},
                {"isInstrument", info.isInstrument},
                {"defaultRole", info.defaultRole}
            };
            if (auto xml = info.juceDesc.createXml()) {
                pj["xml"] = xml->toString().toStdString();
            }
            plgArr.push_back(std::move(pj));
            bundledInfos.push_back(std::move(info));
        }
        cacheOut.push_back({ {"path", full}, {"mtime", mtime}, {"plugins", plgArr} });
    }

    if (cacheUpdated) {
        try {
            std::ofstream out(cacheFile.getFullPathName().toStdString(), std::ios::trunc);
            out << cacheOut.dump(2);
        } catch (...) {}
    }

    std::lock_guard<std::mutex> lock(dataMutex_);
    for (auto& b : bundledInfos) {
        stockPlugins_.push_back(std::move(b));
    }
}

std::vector<DiscoveredPluginInfo> PluginHostManager::getDiscoveredPlugins() const {
    std::lock_guard<std::mutex> lock(dataMutex_);
    std::vector<DiscoveredPluginInfo> all = stockPlugins_;
    all.insert(all.end(), discovered_.begin(), discovered_.end());
    return all;
}

std::vector<DiscoveredPluginInfo> PluginHostManager::getBundledDefaultPlugins() const {
    std::lock_guard<std::mutex> lock(dataMutex_);
    std::vector<DiscoveredPluginInfo> defaults;
    for (const auto& s : stockPlugins_) {
        if (s.isBundledDefault) defaults.push_back(s);
    }
    return defaults;
}

const DiscoveredPluginInfo* PluginHostManager::findDefaultPluginForRole(const std::string& role) const {
    std::lock_guard<std::mutex> lock(dataMutex_);
    for (const auto& s : stockPlugins_) {
        if (s.isBundledDefault && s.defaultRole == role) return &s;
    }
    return nullptr;
}

const DiscoveredPluginInfo* PluginHostManager::findPluginById(const std::string& pluginId) const {
    std::lock_guard<std::mutex> lock(dataMutex_);
    for (const auto& s : stockPlugins_) {
        if (s.id == pluginId) return &s;
    }
    for (const auto& d : discovered_) {
        if (d.id == pluginId) return &d;
    }
    // Backward-compatible fallback for legacy saved projects referencing superseded stock:* FX
    static const DiscoveredPluginInfo kLegacyStockEq{ "stock:eq", "EQ-6 (Legacy)", "AngelDaw Stock", "Stock", "stock:eq", false, false, "", {} };
    static const DiscoveredPluginInfo kLegacyStockComp{ "stock:compressor", "Compressor (Legacy)", "AngelDaw Stock", "Stock", "stock:compressor", false, false, "", {} };
    static const DiscoveredPluginInfo kLegacyStockSat{ "stock:saturator", "Saturator (Legacy)", "AngelDaw Stock", "Stock", "stock:saturator", false, false, "", {} };
    static const DiscoveredPluginInfo kLegacyStockMod{ "stock:chorus_flanger", "Chorus / Flanger (Legacy)", "AngelDaw Stock", "Stock", "stock:chorus_flanger", false, false, "", {} };
    if (pluginId == "stock:eq") return &kLegacyStockEq;
    if (pluginId == "stock:compressor") return &kLegacyStockComp;
    if (pluginId == "stock:saturator") return &kLegacyStockSat;
    if (pluginId == "stock:chorus_flanger") return &kLegacyStockMod;

    // Graceful fallback for older saved projects referencing removed bundled VST3s
    const juce::String lower = juce::String(pluginId).toLowerCase();
    std::string mappedNativeId;
    if (lower.contains("zl equalizer") || lower.contains("zl_equalizer")) mappedNativeId = "angeldaw.dynamic_eq";
    else if (lower.contains("zl compressor") || lower.contains("multi-comp")) mappedNativeId = "angeldaw.multi_comp";
    else if (lower.contains("zl limiter")) mappedNativeId = "angeldaw.true_peak_limiter";
    else if (lower.contains("duskverb")) mappedNativeId = "angeldaw.multi_reverb";
    else if (lower.contains("tape echo") || lower.contains("tape-echo") || lower.contains("qdelay")) mappedNativeId = "angeldaw.multi_delay";
    else if (lower.contains("angry pig") || lower.contains("angrypig")) mappedNativeId = "angeldaw.roar_distortion";
    else if (lower.contains("just a sample")) mappedNativeId = "angeldaw.quick_sampler";

    if (!mappedNativeId.empty()) {
        for (const auto& s : stockPlugins_) {
            if (s.id == mappedNativeId) return &s;
        }
    }
    return nullptr;
}

void PluginHostManager::loadCachedPlugins() {
    const auto dir = getAppDataDir();
    std::lock_guard<std::mutex> lock(dataMutex_);

    const auto pathsFile = dir.getChildFile("plugin_paths.json");
    if (pathsFile.existsAsFile()) {
        try {
            std::ifstream in(pathsFile.getFullPathName().toStdString());
            json j;
            in >> j;
            if (j.is_array() && !j.empty()) {
                searchPaths_ = j.get<std::vector<std::string>>();
            }
        } catch (...) {}
    }

    const auto blacklistFile = dir.getChildFile("plugin_blacklist.json");
    if (blacklistFile.existsAsFile()) {
        try {
            std::ifstream in(blacklistFile.getFullPathName().toStdString());
            json j;
            in >> j;
            if (j.is_array()) {
                blacklist_ = j.get<std::vector<std::string>>();
            }
        } catch (...) {}
    }

    const auto cacheFile = dir.getChildFile("known_plugins.json");
    if (cacheFile.existsAsFile()) {
        try {
            std::ifstream in(cacheFile.getFullPathName().toStdString());
            json j;
            in >> j;
            if (j.is_array()) {
                discovered_.clear();
                for (const auto& item : j) {
                    DiscoveredPluginInfo info;
                    info.id = item.value("id", "");
                    info.name = item.value("name", "");
                    info.manufacturer = item.value("manufacturer", "Unknown");
                    info.format = item.value("format", "VST3");
                    info.fileOrIdentifier = item.value("fileOrIdentifier", "");
                    info.isInstrument = item.value("isInstrument", false);
                    if (item.contains("xml")) {
                        if (auto xml = juce::parseXML(item.at("xml").get<std::string>())) {
                            info.juceDesc.loadFromXml(*xml);
                        }
                    }
                    if (!info.id.empty() && !info.name.empty()) {
                        discovered_.push_back(std::move(info));
                    }
                }
            }
        } catch (...) {}
    }
}

void PluginHostManager::saveCachedPlugins() const {
    const auto dir = getAppDataDir();
    std::vector<std::string> pathsCopy;
    std::vector<std::string> blacklistCopy;
    std::vector<DiscoveredPluginInfo> discCopy;
    {
        std::lock_guard<std::mutex> lock(dataMutex_);
        pathsCopy = searchPaths_;
        blacklistCopy = blacklist_;
        discCopy = discovered_;
    }

    try {
        std::ofstream out(dir.getChildFile("plugin_paths.json").getFullPathName().toStdString(), std::ios::trunc);
        out << json(pathsCopy).dump(2);
    } catch (...) {}

    try {
        std::ofstream out(dir.getChildFile("plugin_blacklist.json").getFullPathName().toStdString(), std::ios::trunc);
        out << json(blacklistCopy).dump(2);
    } catch (...) {}

    try {
        json arr = json::array();
        for (const auto& d : discCopy) {
            json item = {
                {"id", d.id},
                {"name", d.name},
                {"manufacturer", d.manufacturer},
                {"format", d.format},
                {"fileOrIdentifier", d.fileOrIdentifier},
                {"isInstrument", d.isInstrument}
            };
            if (auto xml = d.juceDesc.createXml()) {
                item["xml"] = xml->toString().toStdString();
            }
            arr.push_back(std::move(item));
        }
        std::ofstream out(dir.getChildFile("known_plugins.json").getFullPathName().toStdString(), std::ios::trunc);
        out << arr.dump(2);
    } catch (...) {}
}

std::vector<PluginHostManager::ScanCandidate> PluginHostManager::collectScanCandidates(
    const std::vector<std::string>& paths,
    const std::vector<std::string>& blacklist) const {

    std::vector<ScanCandidate> candidates;
    auto isBlacklisted = [&](const std::string& p) {
        return std::find(blacklist.begin(), blacklist.end(), p) != blacklist.end();
    };

    for (const auto& rootStr : paths) {
        juce::File root(rootStr);
        if (!root.exists()) continue;

        // VST3 bundles (.vst3 can be directories on Windows/macOS or .vst3 files)
        juce::Array<juce::File> vst3Items;
        root.findChildFiles(vst3Items, juce::File::findFilesAndDirectories, true, "*.vst3");
        for (const auto& f : vst3Items) {
            const auto full = f.getFullPathName().toStdString();
            // Skip nested .vst3 files inside a .vst3 bundle directory
            if (f.getParentDirectory().getFileExtension().equalsIgnoreCase(".vst3")) continue;
            if (f.getParentDirectory().getParentDirectory().getParentDirectory().getFileExtension().equalsIgnoreCase(".vst3")) continue;
            if (!isBlacklisted(full)) {
                candidates.push_back({ "VST3", full, f.getFileNameWithoutExtension().toStdString() });
            }
        }

        // CLAP plugins
        juce::Array<juce::File> clapFiles;
        root.findChildFiles(clapFiles, juce::File::findFiles, true, "*.clap");
        for (const auto& f : clapFiles) {
            const auto full = f.getFullPathName().toStdString();
            if (!isBlacklisted(full)) {
                candidates.push_back({ "CLAP", full, f.getFileNameWithoutExtension().toStdString() });
            }
        }
    }
    return candidates;
}

std::vector<DiscoveredPluginInfo> PluginHostManager::runOutOfProcessScan(
    const std::vector<ScanCandidate>& candidates,
    std::vector<std::string>& inOutBlacklist,
    const std::function<void(int done, int total, const std::string& currentName)>& onProgress) {

    std::vector<DiscoveredPluginInfo> results;
    const auto exePath = juce::File::getSpecialLocation(juce::File::currentExecutableFile).getFullPathName();
    const int total = static_cast<int>(candidates.size());

    for (int i = 0; i < total; ++i) {
        if (cancelRequested_.load(std::memory_order_acquire)) break;
        const auto& c = candidates[static_cast<size_t>(i)];
        if (onProgress) onProgress(i, total, c.displayName);

        juce::StringArray args;
        args.add(exePath);
        args.add("--scan-plugin");
        args.add(c.format);
        args.add(c.path);

        juce::ChildProcess proc;
        if (!proc.start(args)) {
            continue;
        }

        const bool finishedInTime = proc.waitForProcessToFinish(15000);
        if (!finishedInTime) {
            proc.kill();
            inOutBlacklist.push_back(c.path);
            continue;
        }

        const int exitCode = proc.getExitCode();
        const auto output = proc.readAllProcessOutput().toStdString();
        if (exitCode != 0) {
            inOutBlacklist.push_back(c.path);
            continue;
        }

        // Find JSON array in stdout
        const auto startPos = output.find('[');
        const auto endPos = output.rfind(']');
        if (startPos == std::string::npos || endPos == std::string::npos || endPos < startPos) {
            continue;
        }

        try {
            auto arr = json::parse(output.substr(startPos, endPos - startPos + 1));
            for (const auto& item : arr) {
                DiscoveredPluginInfo info;
                info.id = item.value("id", "");
                info.name = item.value("name", "");
                info.manufacturer = item.value("manufacturer", "Unknown");
                info.format = item.value("format", c.format);
                info.fileOrIdentifier = item.value("fileOrIdentifier", c.path);
                info.isInstrument = item.value("isInstrument", false);
                if (item.contains("xml")) {
                    if (auto xml = juce::parseXML(item.at("xml").get<std::string>())) {
                        info.juceDesc.loadFromXml(*xml);
                    }
                }
                if (!info.id.empty() && !info.name.empty()) {
                    results.push_back(std::move(info));
                }
            }
        } catch (...) {}
    }

    if (onProgress) onProgress(total, total, "Done");
    return results;
}

std::string PluginHostManager::scanSinglePluginFileToJson(const std::string& format, const std::string& filePath) {
    json arr = json::array();

    if (format == "VST3") {
        juce::VST3PluginFormat vst3;
        juce::OwnedArray<juce::PluginDescription> types;
        vst3.findAllTypesForFile(types, filePath);
        for (const auto* desc : types) {
            if (!desc) continue;
            json item = {
                {"id", desc->createIdentifierString().toStdString()},
                {"name", desc->name.toStdString()},
                {"manufacturer", desc->manufacturerName.isNotEmpty() ? desc->manufacturerName.toStdString() : "Unknown"},
                {"format", "VST3"},
                {"fileOrIdentifier", desc->fileOrIdentifier.toStdString()},
                {"isInstrument", desc->isInstrument}
            };
            if (auto xml = desc->createXml()) {
                item["xml"] = xml->toString().toStdString();
            }
            arr.push_back(std::move(item));
        }
    } else if (format == "CLAP") {
        juce::DynamicLibrary lib;
        if (lib.open(filePath)) {
            if (auto* entry = static_cast<const clap_plugin_entry_t*>(lib.getFunction("clap_entry"))) {
                if (entry->init && entry->init(filePath.c_str())) {
                    if (auto* factory = static_cast<const clap_plugin_factory_t*>(entry->get_factory(CLAP_PLUGIN_FACTORY_ID))) {
                        const uint32_t count = factory->get_plugin_count(factory);
                        for (uint32_t i = 0; i < count; ++i) {
                            if (const auto* desc = factory->get_plugin_descriptor(factory, i)) {
                                bool isInst = false;
                                if (desc->features) {
                                    for (const char* const* f = desc->features; *f != nullptr; ++f) {
                                        if (std::string(*f) == CLAP_PLUGIN_FEATURE_INSTRUMENT) {
                                            isInst = true;
                                            break;
                                        }
                                    }
                                }
                                arr.push_back({
                                    {"id", std::string("clap:") + (desc->id ? desc->id : filePath)},
                                    {"name", desc->name ? desc->name : juce::File(filePath).getFileNameWithoutExtension().toStdString()},
                                    {"manufacturer", desc->vendor && desc->vendor[0] ? desc->vendor : "CLAP"},
                                    {"format", "CLAP"},
                                    {"fileOrIdentifier", filePath},
                                    {"isInstrument", isInst}
                                });
                            }
                        }
                    }
                    if (entry->deinit) entry->deinit();
                }
            }
            lib.close();
        }
    }

    return arr.dump();
}

void PluginHostManager::scanPlugins() {
    cancelScan();
    cancelRequested_.store(false, std::memory_order_release);
    scanning_.store(true, std::memory_order_release);

    std::vector<std::string> pathsCopy;
    std::vector<std::string> blacklistCopy;
    {
        std::lock_guard<std::mutex> lock(dataMutex_);
        pathsCopy = searchPaths_;
        blacklistCopy = blacklist_;
    }

    auto candidates = collectScanCandidates(pathsCopy, blacklistCopy);
    auto results = runOutOfProcessScan(candidates, blacklistCopy, nullptr);
    {
        std::lock_guard<std::mutex> lock(dataMutex_);
        discovered_ = std::move(results);
        blacklist_ = std::move(blacklistCopy);
    }
    saveCachedPlugins();
    scanning_.store(false, std::memory_order_release);
}

void PluginHostManager::startAsyncScan(std::function<void(int done, int total, const std::string& currentName)> onProgress,
                                       std::function<void()> onFinished) {
    cancelScan();
    cancelRequested_.store(false, std::memory_order_release);
    scanning_.store(true, std::memory_order_release);

    std::vector<std::string> pathsCopy;
    std::vector<std::string> blacklistCopy;
    {
        std::lock_guard<std::mutex> lock(dataMutex_);
        pathsCopy = searchPaths_;
        blacklistCopy = blacklist_;
    }

    auto candidates = collectScanCandidates(pathsCopy, blacklistCopy);
    scanThread_ = std::make_unique<ScanThread>(*this, std::move(candidates), std::move(blacklistCopy),
                                               std::move(onProgress), std::move(onFinished));
    scanThread_->startThread();
}

void PluginHostManager::cancelScan() {
    cancelRequested_.store(true, std::memory_order_release);
    if (scanThread_) {
        scanThread_->signalThreadShouldExit();
        scanThread_->waitForThreadToExit(4000);
        scanThread_.reset();
    }
    scanning_.store(false, std::memory_order_release);
}

namespace {
std::atomic<bool> gRunningInSandboxWorker{false};
} // namespace

void PluginHostManager::setRunningInSandboxWorker(bool inWorker) noexcept {
    gRunningInSandboxWorker.store(inWorker, std::memory_order_release);
}

bool PluginHostManager::isRunningInSandboxWorker() noexcept {
    return gRunningInSandboxWorker.load(std::memory_order_acquire);
}

bool PluginHostManager::configureStereoPluginBusLayout(juce::AudioPluginInstance& instance, bool enableSidechain) {
    const int inBuses = instance.getBusCount(true);
    const int outBuses = instance.getBusCount(false);
    if (inBuses == 0 && outBuses == 0) {
        return true;
    }

    auto buildLayout = [&](juce::AudioChannelSet mainIn, juce::AudioChannelSet mainOut) {
        juce::AudioProcessor::BusesLayout layout = instance.getBusesLayout();
        if (inBuses > 0) {
            layout.inputBuses.getReference(0) = mainIn;
            for (int i = 1; i < inBuses; ++i) {
                layout.inputBuses.getReference(i) = (enableSidechain && i == 1)
                    ? juce::AudioChannelSet::stereo()
                    : juce::AudioChannelSet::disabled();
            }
        }
        if (outBuses > 0) {
            layout.outputBuses.getReference(0) = mainOut;
            for (int i = 1; i < outBuses; ++i) {
                layout.outputBuses.getReference(i) = juce::AudioChannelSet::disabled();
            }
        }
        return layout;
    };

    if (inBuses > 0) {
        // 1. Stereo In / Stereo Out
        auto stereoLayout = buildLayout(juce::AudioChannelSet::stereo(), juce::AudioChannelSet::stereo());
        if (instance.checkBusesLayoutSupported(stereoLayout)) {
            return instance.setBusesLayout(stereoLayout);
        }
        // 2. Fallback: Mono In / Stereo Out
        auto monoInStereoOut = buildLayout(juce::AudioChannelSet::mono(), juce::AudioChannelSet::stereo());
        if (instance.checkBusesLayoutSupported(monoInStereoOut)) {
            return instance.setBusesLayout(monoInStereoOut);
        }
        // 3. Fallback: Mono In / Mono Out
        auto monoMono = buildLayout(juce::AudioChannelSet::mono(), juce::AudioChannelSet::mono());
        if (instance.checkBusesLayoutSupported(monoMono)) {
            return instance.setBusesLayout(monoMono);
        }
    } else if (outBuses > 0) {
        // Instrument with 0 input buses: Stereo Out
        auto outOnly = buildLayout(juce::AudioChannelSet::disabled(), juce::AudioChannelSet::stereo());
        if (instance.checkBusesLayoutSupported(outOnly)) {
            return instance.setBusesLayout(outOnly);
        }
    }
    return false;
}

std::shared_ptr<juce::AudioPluginInstance> PluginHostManager::createPluginInstance(
    const std::string& slotId,
    const DiscoveredPluginInfo& info,
    double sampleRate,
    int blockSize) {

    if (info.format == "Native") {
        auto nativeDev = NativeDeviceRegistry::createDevice(info.id);
        if (!nativeDev) return nullptr;
        nativeDev->setNonRealtime(false);
        nativeDev->prepareToPlay(sampleRate, blockSize);
        std::lock_guard<std::mutex> lock(activeInstancesMutex_);
        activeInstances_[slotId] = nativeDev;
        return nativeDev;
    }

    if (info.format == "Stock") {
        auto stock = createStockPluginInstance(info.id);
        if (!stock) return nullptr;
        stock->setNonRealtime(false);
        stock->prepareToPlay(sampleRate, blockSize);
        std::lock_guard<std::mutex> lock(activeInstancesMutex_);
        activeInstances_[slotId] = stock;
        return stock;
    }

    if (info.format == "CLAP") {
        auto clapInst = ClapPluginInstance::createFromFile(info.fileOrIdentifier, info.id);
        if (!clapInst) return nullptr;
        configureStereoPluginBusLayout(*clapInst, false);
        clapInst->setNonRealtime(false);
        clapInst->prepareToPlay(sampleRate, blockSize);
        std::lock_guard<std::mutex> lock(activeInstancesMutex_);
        activeInstances_[slotId] = clapInst;
        return clapInst;
    }

    if (info.format == "VST3" && isSandboxingEnabled() && !isRunningInSandboxWorker()) {
        auto sandboxed = std::make_shared<SandboxedPluginInstance>(
            info.juceDesc, sampleRate, blockSize, info.format, info.fileOrIdentifier);
        if (sandboxed->launchWorker()) {
            configureStereoPluginBusLayout(*sandboxed, false);
            sandboxed->setNonRealtime(false);
            sandboxed->prepareToPlay(sampleRate, blockSize);
            std::lock_guard<std::mutex> lock(activeInstancesMutex_);
            activeInstances_[slotId] = sandboxed;
            return sandboxed;
        }
        // If sandbox worker fails to start (e.g. headless test runner), fall through to in-process
    }

    juce::String error;
    auto instance = formatManager_.createPluginInstance(info.juceDesc, sampleRate, blockSize, error);
    if (!instance) return nullptr;

    configureStereoPluginBusLayout(*instance, false);
    instance->setNonRealtime(false);
    instance->prepareToPlay(sampleRate, blockSize);
    std::shared_ptr<juce::AudioPluginInstance> shared(std::move(instance));
    {
        std::lock_guard<std::mutex> lock(activeInstancesMutex_);
        activeInstances_[slotId] = shared;
    }
    return shared;
}

void PluginHostManager::prepareAllInstances(double sampleRate, int blockSize) {
    prepareAllInstancesForOffline(sampleRate, blockSize, false);
}

void PluginHostManager::prepareAllInstancesForOffline(double sampleRate, int blockSize, bool nonRealtime) {
    std::vector<std::shared_ptr<juce::AudioPluginInstance>> instances;
    {
        std::lock_guard<std::mutex> lock(activeInstancesMutex_);
        instances.reserve(activeInstances_.size());
        for (const auto& [id, inst] : activeInstances_) {
            if (inst) instances.push_back(inst);
        }
    }
    for (auto& inst : instances) {
        inst->setNonRealtime(nonRealtime);
        inst->prepareToPlay(sampleRate, blockSize);
    }
}

std::shared_ptr<juce::AudioPluginInstance> PluginHostManager::getSlotInstance(const std::string& slotId) const {
    std::lock_guard<std::mutex> lock(activeInstancesMutex_);
    auto it = activeInstances_.find(slotId);
    return (it != activeInstances_.end()) ? it->second : nullptr;
}

void PluginHostManager::removeSlotInstance(const std::string& slotId) {
    std::lock_guard<std::mutex> lock(activeInstancesMutex_);
    activeInstances_.erase(slotId);
}

void PluginHostManager::clearAllSlotInstances() {
    std::lock_guard<std::mutex> lock(activeInstancesMutex_);
    activeInstances_.clear();
}

std::string PluginHostManager::savePluginStateBase64(juce::AudioPluginInstance& instance) {
    juce::MemoryBlock mb;
    instance.getStateInformation(mb);
    return mb.toBase64Encoding().toStdString();
}

bool PluginHostManager::restorePluginStateBase64(juce::AudioPluginInstance& instance, const std::string& base64) {
    juce::MemoryBlock mb;
    if (!mb.fromBase64Encoding(base64)) return false;
    instance.setStateInformation(mb.getData(), static_cast<int>(mb.getSize()));
    return true;
}

} // namespace angeldaw
