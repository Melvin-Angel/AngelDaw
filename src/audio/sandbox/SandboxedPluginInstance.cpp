#include "SandboxedPluginInstance.h"

#include <algorithm>
#include <cstring>
#include <thread>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace angeldaw {

// ============================================================================
// Cross-platform SharedMemoryRegion
// ============================================================================

bool SharedMemoryRegion::create(const std::string& name, size_t sizeBytes) {
    close();
    name_ = name;
    size_ = sizeBytes;
    isOwner_ = true;

#ifdef _WIN32
    HANDLE hMap = CreateFileMappingA(
        INVALID_HANDLE_VALUE,
        nullptr,
        PAGE_READWRITE,
        static_cast<DWORD>((sizeBytes >> 32) & 0xFFFFFFFFu),
        static_cast<DWORD>(sizeBytes & 0xFFFFFFFFu),
        name.c_str());
    if (hMap == nullptr) {
        size_ = 0;
        isOwner_ = false;
        return false;
    }
    void* ptr = MapViewOfFile(hMap, FILE_MAP_ALL_ACCESS, 0, 0, sizeBytes);
    if (ptr == nullptr) {
        CloseHandle(hMap);
        size_ = 0;
        isOwner_ = false;
        return false;
    }
    handle_ = static_cast<void*>(hMap);
    view_ = ptr;
    std::memset(view_, 0, sizeBytes);
    return true;
#else
    const std::string posixName = (!name.empty() && name[0] == '/') ? name : ("/" + name);
    name_ = posixName;
    int fd = shm_open(posixName.c_str(), O_CREAT | O_RDWR, 0600);
    if (fd < 0) {
        size_ = 0;
        isOwner_ = false;
        return false;
    }
    if (ftruncate(fd, static_cast<off_t>(sizeBytes)) != 0) {
        ::close(fd);
        shm_unlink(posixName.c_str());
        size_ = 0;
        isOwner_ = false;
        return false;
    }
    void* ptr = mmap(nullptr, sizeBytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (ptr == MAP_FAILED) {
        ::close(fd);
        shm_unlink(posixName.c_str());
        size_ = 0;
        isOwner_ = false;
        return false;
    }
    fd_ = fd;
    view_ = ptr;
    std::memset(view_, 0, sizeBytes);
    return true;
#endif
}

bool SharedMemoryRegion::open(const std::string& name, size_t sizeBytes) {
    close();
    name_ = name;
    size_ = sizeBytes;
    isOwner_ = false;

#ifdef _WIN32
    HANDLE hMap = OpenFileMappingA(FILE_MAP_ALL_ACCESS, FALSE, name.c_str());
    if (hMap == nullptr) {
        size_ = 0;
        return false;
    }
    void* ptr = MapViewOfFile(hMap, FILE_MAP_ALL_ACCESS, 0, 0, sizeBytes);
    if (ptr == nullptr) {
        CloseHandle(hMap);
        size_ = 0;
        return false;
    }
    handle_ = static_cast<void*>(hMap);
    view_ = ptr;
    return true;
#else
    const std::string posixName = (!name.empty() && name[0] == '/') ? name : ("/" + name);
    name_ = posixName;
    int fd = shm_open(posixName.c_str(), O_RDWR, 0600);
    if (fd < 0) {
        size_ = 0;
        return false;
    }
    void* ptr = mmap(nullptr, sizeBytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (ptr == MAP_FAILED) {
        ::close(fd);
        size_ = 0;
        return false;
    }
    fd_ = fd;
    view_ = ptr;
    return true;
#endif
}

void SharedMemoryRegion::close() {
#ifdef _WIN32
    if (view_ != nullptr) {
        UnmapViewOfFile(view_);
        view_ = nullptr;
    }
    if (handle_ != nullptr) {
        CloseHandle(static_cast<HANDLE>(handle_));
        handle_ = nullptr;
    }
#else
    if (view_ != nullptr) {
        munmap(view_, size_);
        view_ = nullptr;
    }
    if (fd_ >= 0) {
        ::close(fd_);
        fd_ = -1;
    }
    if (isOwner_ && !name_.empty()) {
        shm_unlink(name_.c_str());
    }
#endif
    size_ = 0;
    isOwner_ = false;
}

// ============================================================================
// Lightweight Editor Proxy for Sandboxed Plugin
// ============================================================================

namespace {

class SandboxedEditorProxy : public juce::AudioProcessorEditor {
public:
    explicit SandboxedEditorProxy(SandboxedPluginInstance& owner)
        : juce::AudioProcessorEditor(&owner), owner_(owner) {
        setSize(340, 120);
        owner_.sendControlCommand(SandboxControlCmd::ShowEditor, 0, 0.0, nullptr, 0, 500);
    }

    ~SandboxedEditorProxy() override {
        owner_.sendControlCommand(SandboxControlCmd::HideEditor, 0, 0.0, nullptr, 0, 500);
    }

    void paint(juce::Graphics& g) override {
        g.fillAll(juce::Colour(0xff1c1f26));
        g.setColour(juce::Colours::white.withAlpha(0.85f));
        g.setFont(14.0f);
        const juce::String status = owner_.isCrashed()
            ? "Sandboxed plugin crashed (reload to recover)"
            : "Plugin UI is open in sandboxed worker window";
        g.drawText(status, getLocalBounds().reduced(12), juce::Justification::centred, true);
    }

private:
    SandboxedPluginInstance& owner_;
};

std::atomic<uint64_t> gSandboxCounter{0};

} // namespace

// ============================================================================
// SandboxedPluginInstance
// ============================================================================

juce::AudioProcessor::BusesProperties SandboxedPluginInstance::makeBusesProperties(const juce::PluginDescription& desc) {
    if (desc.isInstrument) {
        return BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true);
    }
    return BusesProperties()
        .withInput("Input", juce::AudioChannelSet::stereo(), true)
        .withOutput("Output", juce::AudioChannelSet::stereo(), true);
}

std::string SandboxedPluginInstance::makeUniqueShmName() {
    const uint64_t seq = gSandboxCounter.fetch_add(1, std::memory_order_relaxed);
#ifdef _WIN32
    const auto pid = static_cast<uint64_t>(::GetCurrentProcessId());
#else
    const auto pid = static_cast<uint64_t>(::getpid());
#endif
    return "angeldaw_sbx_" + std::to_string(pid) + "_" + std::to_string(seq);
}

SandboxedPluginInstance::SandboxedPluginInstance(const juce::PluginDescription& desc,
                                                 double sampleRate,
                                                 int blockSize,
                                                 std::string format,
                                                 std::string pluginPath)
    : juce::AudioPluginInstance(makeBusesProperties(desc)),
      description_(desc),
      format_(std::move(format)),
      pluginPath_(std::move(pluginPath)),
      lastSampleRate_(sampleRate),
      lastBlockSize_(std::max(64, blockSize)) {
}

SandboxedPluginInstance::~SandboxedPluginInstance() {
    shutdownWorker();
}

bool SandboxedPluginInstance::launchWorker() {
    shutdownWorker();

    const std::string shmName = makeUniqueShmName();
    if (!shm_.create(shmName, sizeof(SandboxSharedBlock))) {
        crashed_.store(true, std::memory_order_release);
        return false;
    }

    shmBlock_ = new (shm_.data()) SandboxSharedBlock();
    shmBlock_->magic = kSandboxMagic;
    shmBlock_->version = kSandboxVersion;
    shmBlock_->sampleRate = lastSampleRate_;
    shmBlock_->preparedBlockSize = lastBlockSize_;
    shmBlock_->nonRealtime = isNonRealtime() ? 1 : 0;

    const auto exeFile = juce::File::getSpecialLocation(juce::File::currentExecutableFile);
    juce::StringArray args;
    args.add(exeFile.getFullPathName());
    args.add("--host-plugin");
    args.add(shmName);
    args.add(format_);
    args.add(pluginPath_);

    childProcess_ = std::make_unique<juce::ChildProcess>();
    if (!childProcess_->start(args)) {
        childProcess_.reset();
        shmBlock_ = nullptr;
        shm_.close();
        crashed_.store(true, std::memory_order_release);
        return false;
    }

    const double deadlineMs = juce::Time::getMillisecondCounterHiRes() + 5000.0;
    while (juce::Time::getMillisecondCounterHiRes() < deadlineMs) {
        const int32_t ready = shmBlock_->workerReady.load(std::memory_order_acquire);
        if (ready == 1) {
            crashed_.store(false, std::memory_order_release);
            workerReady_.store(true, std::memory_order_release);
            setLatencySamples(std::max(0, shmBlock_->latencySamples));
            return true;
        }
        if (ready < 0 || !childProcess_->isRunning()) {
            break;
        }
        juce::Thread::sleep(5);
    }

    shutdownWorker();
    crashed_.store(true, std::memory_order_release);
    return false;
}

void SandboxedPluginInstance::shutdownWorker() {
    workerReady_.store(false, std::memory_order_release);
    if (shmBlock_ != nullptr && childProcess_ != nullptr && childProcess_->isRunning()) {
        sendControlCommand(SandboxControlCmd::Quit, 0, 0.0, nullptr, 0, 250);
        if (!childProcess_->waitForProcessToFinish(500)) {
            childProcess_->kill();
        }
    } else if (childProcess_ != nullptr) {
        childProcess_->kill();
    }
    childProcess_.reset();
    shmBlock_ = nullptr;
    shm_.close();
}

bool SandboxedPluginInstance::reloadFromCachedState() {
    crashed_.store(false, std::memory_order_release);
    if (!launchWorker()) {
        return false;
    }
    if (cachedState_.getSize() > 0) {
        setStateInformation(cachedState_.getData(), static_cast<int>(cachedState_.getSize()));
    }
    prepareToPlay(lastSampleRate_, lastBlockSize_);
    return true;
}

void SandboxedPluginInstance::simulateCrashForTesting() {
    crashed_.store(true, std::memory_order_release);
    workerReady_.store(false, std::memory_order_release);
    if (childProcess_) {
        childProcess_->kill();
    }
}

void SandboxedPluginInstance::fillInPluginDescription(juce::PluginDescription& description) const {
    description = description_;
}

bool SandboxedPluginInstance::isBusesLayoutSupported(const BusesLayout& layouts) const {
    const auto& mainOut = layouts.getMainOutputChannelSet();
    if (mainOut != juce::AudioChannelSet::stereo() && mainOut != juce::AudioChannelSet::mono()) {
        return false;
    }
    if (description_.isInstrument) {
        return layouts.inputBuses.isEmpty() || layouts.getMainInputChannelSet().isDisabled();
    }
    const auto& mainIn = layouts.getMainInputChannelSet();
    return mainIn == juce::AudioChannelSet::stereo() || mainIn == juce::AudioChannelSet::mono();
}

void SandboxedPluginInstance::prepareToPlay(double sampleRate, int maximumExpectedSamplesPerBlock) {
    lastSampleRate_ = sampleRate;
    lastBlockSize_ = std::max(1, maximumExpectedSamplesPerBlock);
    if (crashed_.load(std::memory_order_acquire) || !workerReady_.load(std::memory_order_acquire) || !shmBlock_) {
        return;
    }
    shmBlock_->nonRealtime = isNonRealtime() ? 1 : 0;
    if (sendControlCommand(SandboxControlCmd::Prepare, lastBlockSize_, lastSampleRate_, nullptr, 0, 2000)) {
        setLatencySamples(std::max(0, shmBlock_->latencySamples));
    }
}

void SandboxedPluginInstance::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) {
    juce::ScopedNoDenormals noDenormals;

    if (crashed_.load(std::memory_order_acquire) || !workerReady_.load(std::memory_order_acquire) || shmBlock_ == nullptr) {
        buffer.clear();
        return;
    }

    const int numSamples = std::min(buffer.getNumSamples(), kSandboxMaxBlockSize);
    const int numCh = std::min(buffer.getNumChannels(), kSandboxMaxChannels);
    if (numSamples <= 0 || numCh <= 0) {
        return;
    }

    shmBlock_->numChannels = numCh;
    shmBlock_->numSamples = numSamples;
    shmBlock_->sampleRate = lastSampleRate_;

    for (int ch = 0; ch < numCh; ++ch) {
        std::memcpy(shmBlock_->inputAudio[ch], buffer.getReadPointer(ch),
                    static_cast<size_t>(numSamples) * sizeof(float));
    }

    int midiCount = 0;
    for (const auto meta : midiMessages) {
        if (midiCount >= kSandboxMaxMidiEvents) break;
        const int sz = meta.numBytes;
        if (sz > 0 && sz <= kSandboxMaxMidiDataBytes) {
            auto& dst = shmBlock_->inputMidi[midiCount++];
            dst.sampleOffset = meta.samplePosition;
            dst.numBytes = sz;
            std::memcpy(dst.data, meta.data, static_cast<size_t>(sz));
        }
    }
    shmBlock_->numInputMidi = midiCount;

    const uint64_t nextReq = shmBlock_->reqSeq.load(std::memory_order_relaxed) + 1;
    shmBlock_->reqSeq.store(nextReq, std::memory_order_release);

    // Bounded spin/yield timeout (15 ms max) so audio thread never stalls indefinitely
    const double deadlineMs = juce::Time::getMillisecondCounterHiRes() + 15.0;
    while (shmBlock_->respSeq.load(std::memory_order_acquire) < nextReq) {
        if (juce::Time::getMillisecondCounterHiRes() >= deadlineMs
            || shmBlock_->workerShuttingDown.load(std::memory_order_acquire) != 0) {
            crashed_.store(true, std::memory_order_release);
            buffer.clear();
            return;
        }
        std::this_thread::yield();
    }

    for (int ch = 0; ch < numCh; ++ch) {
        float* dst = buffer.getWritePointer(ch);
        const float* src = shmBlock_->outputAudio[ch];
        for (int i = 0; i < numSamples; ++i) {
            const float s = src[i];
            dst[i] = std::isfinite(s) ? s : 0.0f;
        }
    }

    if (shmBlock_->numOutputMidi > 0) {
        midiMessages.clear();
        const int outMidiCount = std::min(shmBlock_->numOutputMidi, kSandboxMaxMidiEvents);
        for (int i = 0; i < outMidiCount; ++i) {
            const auto& ev = shmBlock_->outputMidi[i];
            if (ev.numBytes > 0 && ev.numBytes <= kSandboxMaxMidiDataBytes) {
                midiMessages.addEvent(ev.data, ev.numBytes, ev.sampleOffset);
            }
        }
    }
}

juce::AudioProcessorEditor* SandboxedPluginInstance::createEditor() {
    return new SandboxedEditorProxy(*this);
}

void SandboxedPluginInstance::getStateInformation(juce::MemoryBlock& destData) {
    if (crashed_.load(std::memory_order_acquire) || !workerReady_.load(std::memory_order_acquire) || !shmBlock_) {
        destData = cachedState_;
        return;
    }
    std::lock_guard<std::mutex> lock(controlMutex_);
    shmBlock_->controlStatus.store(0, std::memory_order_release);
    shmBlock_->controlCmd.store(static_cast<int32_t>(SandboxControlCmd::GetState), std::memory_order_release);

    const double deadlineMs = juce::Time::getMillisecondCounterHiRes() + 2000.0;
    while (juce::Time::getMillisecondCounterHiRes() < deadlineMs) {
        const int32_t status = shmBlock_->controlStatus.load(std::memory_order_acquire);
        if (status != 0) {
            if (status > 0) {
                const int32_t sz = std::clamp(shmBlock_->controlPayloadSize.load(std::memory_order_acquire),
                                              0, kSandboxMaxControlPayload);
                cachedState_.replaceAll(shmBlock_->controlPayload, static_cast<size_t>(sz));
                destData = cachedState_;
                return;
            }
            break;
        }
        juce::Thread::sleep(2);
    }
    destData = cachedState_;
}

void SandboxedPluginInstance::setStateInformation(const void* data, int sizeInBytes) {
    if (data == nullptr || sizeInBytes <= 0) return;
    cachedState_.replaceAll(data, static_cast<size_t>(sizeInBytes));

    if (crashed_.load(std::memory_order_acquire) || !workerReady_.load(std::memory_order_acquire) || !shmBlock_) {
        return;
    }
    if (sizeInBytes > kSandboxMaxControlPayload) return;

    if (sendControlCommand(SandboxControlCmd::SetState, 0, 0.0, data, sizeInBytes, 2000)) {
        setLatencySamples(std::max(0, shmBlock_->latencySamples));
    }
}

bool SandboxedPluginInstance::sendControlCommand(SandboxControlCmd cmd,
                                                 int32_t intArg0,
                                                 double doubleArg0,
                                                 const void* payload,
                                                 int32_t payloadSize,
                                                 int timeoutMs) {
    if (shmBlock_ == nullptr || childProcess_ == nullptr || !childProcess_->isRunning()) {
        return false;
    }
    std::lock_guard<std::mutex> lock(controlMutex_);
    shmBlock_->controlIntArg0 = intArg0;
    shmBlock_->controlDoubleArg0 = doubleArg0;
    const int32_t clampedSize = std::clamp(payloadSize, 0, kSandboxMaxControlPayload);
    if (payload != nullptr && clampedSize > 0) {
        std::memcpy(shmBlock_->controlPayload, payload, static_cast<size_t>(clampedSize));
    }
    shmBlock_->controlPayloadSize.store(clampedSize, std::memory_order_release);
    shmBlock_->controlStatus.store(0, std::memory_order_release);
    shmBlock_->controlCmd.store(static_cast<int32_t>(cmd), std::memory_order_release);

    const double deadlineMs = juce::Time::getMillisecondCounterHiRes() + static_cast<double>(timeoutMs);
    while (juce::Time::getMillisecondCounterHiRes() < deadlineMs) {
        const int32_t status = shmBlock_->controlStatus.load(std::memory_order_acquire);
        if (status != 0) {
            return status > 0;
        }
        if (!childProcess_->isRunning()) {
            crashed_.store(true, std::memory_order_release);
            return false;
        }
        juce::Thread::sleep(2);
    }
    return false;
}

} // namespace angeldaw
