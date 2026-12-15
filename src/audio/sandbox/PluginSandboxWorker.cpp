#include "PluginSandboxWorker.h"
#include "../PluginHostManager.h"
#include "../PluginProcessing.h"

#include <algorithm>
#include <cstring>
#include <thread>

namespace angeldaw {

class PluginSandboxWorker::EditorWindow : public juce::DocumentWindow {
public:
    explicit EditorWindow(juce::AudioProcessorEditor* editor, const juce::String& title)
        : juce::DocumentWindow(title, juce::Colour(0xff1c1f26), juce::DocumentWindow::closeButton) {
        setUsingNativeTitleBar(true);
        setContentOwned(editor, true);
        setResizable(editor ? editor->isResizable() : false, false);
        centreWithSize(getWidth(), getHeight());
        setVisible(true);
    }

    void closeButtonPressed() override {
        setVisible(false);
    }
};

class PluginSandboxWorker::AudioWorkerThread : public juce::Thread {
public:
    explicit AudioWorkerThread(PluginSandboxWorker& owner)
        : juce::Thread("AngelDawPluginSandboxAudio"), owner_(owner) {}

    void run() override {
        uint64_t lastReq = 0;
        int idleSpins = 0;
        while (!threadShouldExit()) {
            if (owner_.shmBlock_ == nullptr || owner_.audioPaused_.load(std::memory_order_acquire)) {
                wait(1);
                continue;
            }
            const uint64_t req = owner_.shmBlock_->reqSeq.load(std::memory_order_acquire);
            if (req > lastReq) {
                owner_.processAudioRequest();
                lastReq = req;
                owner_.shmBlock_->respSeq.store(req, std::memory_order_release);
                idleSpins = 0;
            } else {
                if (++idleSpins < 200) {
                    std::this_thread::yield();
                } else {
                    wait(1);
                }
            }
        }
    }

private:
    PluginSandboxWorker& owner_;
};

PluginSandboxWorker::PluginSandboxWorker() {
    formatManager_.addDefaultFormats();
}

PluginSandboxWorker::~PluginSandboxWorker() {
    stop();
}

bool PluginSandboxWorker::start(const std::string& shmName,
                                const std::string& format,
                                const std::string& pluginPath) {
    PluginHostManager::setRunningInSandboxWorker(true);

    if (!shm_.open(shmName, sizeof(SandboxSharedBlock))) {
        return false;
    }
    shmBlock_ = static_cast<SandboxSharedBlock*>(shm_.data());
    if (shmBlock_ == nullptr || shmBlock_->magic != kSandboxMagic || shmBlock_->version != kSandboxVersion) {
        shm_.close();
        shmBlock_ = nullptr;
        return false;
    }

    juce::AudioPluginFormat* targetFormat = nullptr;
    for (int i = 0; i < formatManager_.getNumFormats(); ++i) {
        auto* fmt = formatManager_.getFormat(i);
        if (fmt != nullptr && fmt->getName().equalsIgnoreCase(juce::String(format))) {
            targetFormat = fmt;
            break;
        }
    }
    if (targetFormat == nullptr) {
        shmBlock_->workerReady.store(-1, std::memory_order_release);
        return false;
    }

    juce::OwnedArray<juce::PluginDescription> descs;
    targetFormat->findAllTypesForFile(descs, pluginPath);
    if (descs.isEmpty()) {
        shmBlock_->workerReady.store(-1, std::memory_order_release);
        return false;
    }

    const double sr = std::max(8000.0, shmBlock_->sampleRate);
    const int bs = std::clamp(shmBlock_->preparedBlockSize, 32, kSandboxMaxBlockSize);
    juce::String error;
    instance_ = formatManager_.createPluginInstance(*descs[0], sr, bs, error);
    if (!instance_) {
        shmBlock_->workerReady.store(-1, std::memory_order_release);
        return false;
    }

    PluginHostManager::configureStereoPluginBusLayout(*instance_, false);
    instance_->setNonRealtime(shmBlock_->nonRealtime != 0);
    instance_->prepareToPlay(sr, bs);

    const int maxCh = std::max({2, instance_->getTotalNumInputChannels(), instance_->getTotalNumOutputChannels()});
    scratchBuffer_.setSize(maxCh, kSandboxMaxBlockSize, false, true, false);
    stereoBuffer_.setSize(2, kSandboxMaxBlockSize, false, true, false);

    shmBlock_->numInputChannels = instance_->getTotalNumInputChannels();
    shmBlock_->numOutputChannels = instance_->getTotalNumOutputChannels();
    shmBlock_->latencySamples = std::max(0, instance_->getLatencySamples());
    shmBlock_->workerHeartbeatMs.store(
        static_cast<uint64_t>(juce::Time::getMillisecondCounter()), std::memory_order_release);
    shmBlock_->workerReady.store(1, std::memory_order_release);

    audioThread_ = std::make_unique<AudioWorkerThread>(*this);
    audioThread_->startThread(juce::Thread::Priority::highest);
    startTimer(10);
    return true;
}

void PluginSandboxWorker::stop() {
    stopTimer();
    if (shmBlock_ != nullptr) {
        shmBlock_->workerShuttingDown.store(1, std::memory_order_release);
    }
    if (audioThread_) {
        audioThread_->signalThreadShouldExit();
        audioThread_->waitForThreadToExit(1500);
        audioThread_.reset();
    }
    editorWindow_.reset();
    instance_.reset();
    shmBlock_ = nullptr;
    shm_.close();
}

void PluginSandboxWorker::processAudioRequest() {
    juce::ScopedNoDenormals noDenormals;
    if (!instance_ || shmBlock_ == nullptr) return;

    const int numSamples = std::clamp(shmBlock_->numSamples, 1, kSandboxMaxBlockSize);
    const int numCh = std::clamp(shmBlock_->numChannels, 1, 2);

    stereoBuffer_.clear(0, numSamples);
    for (int ch = 0; ch < numCh; ++ch) {
        std::memcpy(stereoBuffer_.getWritePointer(ch), shmBlock_->inputAudio[ch],
                    static_cast<size_t>(numSamples) * sizeof(float));
    }
    if (numCh == 1) {
        stereoBuffer_.copyFrom(1, 0, stereoBuffer_, 0, 0, numSamples);
    }

    midiBuffer_.clear();
    const int inMidiCount = std::clamp(shmBlock_->numInputMidi, 0, kSandboxMaxMidiEvents);
    for (int i = 0; i < inMidiCount; ++i) {
        const auto& ev = shmBlock_->inputMidi[i];
        if (ev.numBytes > 0 && ev.numBytes <= kSandboxMaxMidiDataBytes) {
            midiBuffer_.addEvent(ev.data, ev.numBytes, std::clamp(ev.sampleOffset, 0, numSamples - 1));
        }
    }

    // Apply any pending lock-free parameter updates
    uint32_t rIdx = shmBlock_->paramReadIdx.load(std::memory_order_relaxed);
    const uint32_t wIdx = shmBlock_->paramWriteIdx.load(std::memory_order_acquire);
    const auto& params = instance_->getParameters();
    while (rIdx != wIdx) {
        const auto& upd = shmBlock_->paramRing[rIdx % kSandboxMaxParamUpdates];
        if (upd.paramIndex >= 0 && upd.paramIndex < params.size()) {
            params[upd.paramIndex]->setValue(upd.value);
        }
        ++rIdx;
    }
    shmBlock_->paramReadIdx.store(rIdx, std::memory_order_release);

    processHostedPlugin(*instance_, stereoBuffer_, numSamples, midiBuffer_, scratchBuffer_,
                        nullptr, 1.0f, shmBlock_->preparedBlockSize);

    for (int ch = 0; ch < numCh; ++ch) {
        const float* src = stereoBuffer_.getReadPointer(ch);
        float* dst = shmBlock_->outputAudio[ch];
        for (int i = 0; i < numSamples; ++i) {
            const float s = src[i];
            dst[i] = std::isfinite(s) ? s : 0.0f;
        }
    }

    int outMidiCount = 0;
    for (const auto meta : midiBuffer_) {
        if (outMidiCount >= kSandboxMaxMidiEvents) break;
        if (meta.numBytes > 0 && meta.numBytes <= kSandboxMaxMidiDataBytes) {
            auto& dst = shmBlock_->outputMidi[outMidiCount++];
            dst.sampleOffset = meta.samplePosition;
            dst.numBytes = meta.numBytes;
            std::memcpy(dst.data, meta.data, static_cast<size_t>(meta.numBytes));
        }
    }
    shmBlock_->numOutputMidi = outMidiCount;
    shmBlock_->latencySamples = std::max(0, instance_->getLatencySamples());
}

void PluginSandboxWorker::timerCallback() {
    if (shmBlock_ == nullptr) return;

    shmBlock_->workerHeartbeatMs.store(
        static_cast<uint64_t>(juce::Time::getMillisecondCounter()), std::memory_order_release);

    const int32_t rawCmd = shmBlock_->controlCmd.exchange(
        static_cast<int32_t>(SandboxControlCmd::None), std::memory_order_acq_rel);
    if (rawCmd != static_cast<int32_t>(SandboxControlCmd::None)) {
        handleControlCommand(static_cast<SandboxControlCmd>(rawCmd));
    }
}

void PluginSandboxWorker::handleControlCommand(SandboxControlCmd cmd) {
    if (!instance_ || shmBlock_ == nullptr) {
        if (shmBlock_) shmBlock_->controlStatus.store(-1, std::memory_order_release);
        return;
    }

    switch (cmd) {
        case SandboxControlCmd::Prepare: {
            audioPaused_.store(true, std::memory_order_release);
            const double sr = std::max(8000.0, shmBlock_->controlDoubleArg0);
            const int bs = std::clamp(shmBlock_->controlIntArg0, 32, kSandboxMaxBlockSize);
            shmBlock_->sampleRate = sr;
            shmBlock_->preparedBlockSize = bs;
            instance_->setNonRealtime(shmBlock_->nonRealtime != 0);
            instance_->prepareToPlay(sr, bs);
            shmBlock_->latencySamples = std::max(0, instance_->getLatencySamples());
            audioPaused_.store(false, std::memory_order_release);
            shmBlock_->controlStatus.store(1, std::memory_order_release);
            break;
        }
        case SandboxControlCmd::SetState: {
            const int32_t sz = std::clamp(shmBlock_->controlPayloadSize.load(std::memory_order_acquire),
                                          0, kSandboxMaxControlPayload);
            if (sz > 0) {
                instance_->setStateInformation(shmBlock_->controlPayload, sz);
                shmBlock_->latencySamples = std::max(0, instance_->getLatencySamples());
            }
            shmBlock_->controlStatus.store(1, std::memory_order_release);
            break;
        }
        case SandboxControlCmd::GetState: {
            juce::MemoryBlock mb;
            instance_->getStateInformation(mb);
            const int32_t sz = static_cast<int32_t>(std::min<size_t>(mb.getSize(), kSandboxMaxControlPayload));
            if (sz > 0) {
                std::memcpy(shmBlock_->controlPayload, mb.getData(), static_cast<size_t>(sz));
            }
            shmBlock_->controlPayloadSize.store(sz, std::memory_order_release);
            shmBlock_->controlStatus.store(1, std::memory_order_release);
            break;
        }
        case SandboxControlCmd::ShowEditor: {
            if (!editorWindow_) {
                if (auto* ed = instance_->createEditor()) {
                    editorWindow_ = std::make_unique<EditorWindow>(ed, instance_->getName());
                }
            } else {
                editorWindow_->setVisible(true);
                editorWindow_->toFront(true);
            }
            shmBlock_->controlStatus.store(1, std::memory_order_release);
            break;
        }
        case SandboxControlCmd::HideEditor: {
            if (editorWindow_) {
                editorWindow_->setVisible(false);
            }
            shmBlock_->controlStatus.store(1, std::memory_order_release);
            break;
        }
        case SandboxControlCmd::Quit: {
            shmBlock_->controlStatus.store(1, std::memory_order_release);
            if (auto* app = juce::JUCEApplicationBase::getInstance()) {
                app->systemRequestedQuit();
            }
            break;
        }
        case SandboxControlCmd::None:
        default:
            break;
    }
}

} // namespace angeldaw
