#include "AudioEngine.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <juce_audio_formats/juce_audio_formats.h>
#include <nlohmann/json.hpp>

namespace angeldaw {

AudioEngine::AudioEngine() {
    deviceManager_.addChangeListener(this);
    loadLatencySettings();
}

AudioEngine::~AudioEngine() {
    shutdown();
}

bool AudioEngine::initializeDefaultDevice() {
    bool ok = true;
    const auto settingsFile = PluginHostManager::getAppDataDir().getChildFile("audio_settings.xml");
    std::unique_ptr<juce::XmlElement> savedXml;
    if (settingsFile.existsAsFile()) {
        savedXml = juce::XmlDocument::parse(settingsFile);
    }

#if JUCE_LINUX
    if (!savedXml) {
        for (auto* dt : deviceManager_.getAvailableDeviceTypes()) {
            if (dt && dt->getTypeName().containsIgnoreCase("JACK")) {
                deviceManager_.setCurrentAudioDeviceType(dt->getTypeName(), true);
                break;
            }
        }
    }
#endif

    auto err = deviceManager_.initialise(16, 16, savedXml.get(), true);
    if (err.isNotEmpty()) {
        lastInitError_ = err.toStdString();
        err = deviceManager_.initialiseWithDefaultDevices(2, 2);
        if (err.isNotEmpty()) {
            lastInitError_ = err.toStdString();
            // Fallback to output-only if default input/output sample rates mismatch
            err = deviceManager_.initialise(0, 2, nullptr, true);
            ok = err.isEmpty();
            if (err.isNotEmpty()) lastInitError_ = err.toStdString();
            else lastInitError_.clear();
        } else {
            lastInitError_.clear();
        }
    } else {
        lastInitError_.clear();
    }
    ensureActiveInputChannels();
    deviceManager_.addAudioCallback(this);

    // Enable available MIDI inputs
    for (const auto& info : juce::MidiInput::getAvailableDevices()) {
        deviceManager_.setMidiInputDeviceEnabled(info.identifier, true);
    }
    deviceManager_.addMidiInputDeviceCallback({}, this);
    return ok;
}

void AudioEngine::shutdown() {
    deviceManager_.removeChangeListener(this);
    deviceManager_.removeMidiInputDeviceCallback({}, this);
    deviceManager_.removeAudioCallback(this);
    deviceManager_.closeAudioDevice();
    activeSnapshot_.store(nullptr, std::memory_order_release);
    currentSnapshot_.reset();
    retiredSnapshots_.clear();
    activeCleanupPreview_.store(nullptr, std::memory_order_release);
    currentCleanupPreview_.reset();
    retiredCleanupPreviews_.clear();
}

void AudioEngine::ensureActiveInputChannels() {
    if (adjustingInputChannels_) return;
    auto* dev = deviceManager_.getCurrentAudioDevice();
    if (!dev || dev->getInputChannelNames().isEmpty()) return;
    if (dev->getActiveInputChannels().countNumberOfSetBits() > 0) return;

    auto setup = deviceManager_.getAudioDeviceSetup();
    if (setup.inputDeviceName.isNotEmpty() || deviceManager_.getCurrentAudioDeviceType() == "ASIO") {
        adjustingInputChannels_ = true;
        setup.useDefaultInputChannels = false;
        setup.inputChannels.clear();
        setup.inputChannels.setRange(0, std::min(2, dev->getInputChannelNames().size()), true);
        const auto e = deviceManager_.setAudioDeviceSetup(setup, true);
        if (e.isNotEmpty()) {
            lastInitError_ = e.toStdString();
        } else {
            lastInitError_.clear();
        }
        adjustingInputChannels_ = false;
    }
}

void AudioEngine::changeListenerCallback(juce::ChangeBroadcaster* source) {
    if (source != &deviceManager_) return;
    ensureActiveInputChannels();
    if (auto xml = deviceManager_.createStateXml()) {
        const auto settingsFile = PluginHostManager::getAppDataDir().getChildFile("audio_settings.xml");
        xml->writeTo(settingsFile);
    }
    if (onAudioDeviceChanged) {
        auto cb = onAudioDeviceChanged;
        juce::MessageManager::callAsync([cb]() { cb(); });
    }
}

void AudioEngine::rebuildGraph(const ProjectModel& project) {
    transport_.setBpm(project.bpm);
    transport_.setLoopRegion(project.loopStartBeat, project.loopLengthBeats, project.loopEnabled);

    auto snap = AudioGraphBuilder::buildSnapshot(
        project,
        currentSampleRate_,
        currentBlockSize_,
        [this](const std::string& slotId) {
            return pluginHost_.getSlotInstance(slotId);
        },
        &audioCache_);

    const uint64_t epoch = audioCallbackEpoch_.load(std::memory_order_acquire);
    if (currentSnapshot_) {
        retiredSnapshots_.push_back({ std::move(currentSnapshot_), epoch });
    }
    currentSnapshot_ = std::move(snap);
    activeSnapshot_.store(currentSnapshot_.get(), std::memory_order_release);

    while (!retiredSnapshots_.empty() && epoch > retiredSnapshots_.front().retiredAtEpoch + 1) {
        retiredSnapshots_.pop_front();
    }
}

void AudioEngine::syncAtomicParameters(const ProjectModel& project) {
    midiLearn_.syncMappings(project.midiMappings);
    auto* snap = activeSnapshot_.load(std::memory_order_acquire);
    if (!snap) return;

    bool anySolo = false;
    auto updateTrack = [&](const TrackModel& t) {
        if ((t.type == TrackType::Audio || t.type == TrackType::Midi) && t.solo) {
            anySolo = true;
        }
        if (auto* node = snap->findNodeByTrackId(t.id)) {
            node->mute.store(t.mute, std::memory_order_relaxed);
            node->solo.store(t.solo, std::memory_order_relaxed);
            node->recordArm.store(t.recordArm, std::memory_order_relaxed);
            node->monitorModeAtomic.store(static_cast<int>(t.monitorMode), std::memory_order_relaxed);
            {
                int chL = 0, chR = 1;
                AudioGraphBuilder::parseAudioInputChannels(t.audioInputChannel, chL, chR);
                node->audioInputChL.store(chL, std::memory_order_relaxed);
                node->audioInputChR.store(chR, std::memory_order_relaxed);
            }
            {
                int mMode = 0;
                uint64_t mHash = 0;
                AudioGraphBuilder::parseMidiInputRouting(t.midiInputDevice, mMode, mHash);
                node->midiFilterMode.store(mMode, std::memory_order_relaxed);
                node->midiDeviceHash.store(mHash, std::memory_order_relaxed);
            }
            node->inputGainLinear.store(AudioGraphBuilder::dbToLinear(std::clamp(t.inputGainDb, -24.0f, 24.0f)), std::memory_order_relaxed);
            node->linearVolume.store(AudioGraphBuilder::dbToLinear(t.volumeDb), std::memory_order_relaxed);
            node->pan.store(std::clamp(t.pan, -1.0f, 1.0f), std::memory_order_relaxed);
            node->utility.setParameters(t.utility);

            for (size_t i = 0; i < t.pluginSlots.size() && i < node->plugins.size(); ++i) {
                if (node->plugins[i]) {
                    node->plugins[i]->bypassed.store(t.pluginSlots[i].bypassed, std::memory_order_relaxed);
                }
            }
            for (size_t i = 0; i < t.sends.size() && i < node->sends.size(); ++i) {
                if (node->sends[i]) {
                    node->sends[i]->linearGain.store(AudioGraphBuilder::dbToLinear(t.sends[i].levelDb), std::memory_order_relaxed);
                }
            }
            if (node->drumRack && t.drumRack.enabled) {
                node->drumRack->syncParameters(t.drumRack);
            }
        }
    };

    for (const auto& t : project.tracks) updateTrack(t);
    for (const auto& r : project.returns) updateTrack(r);
    updateTrack(project.master);
    snap->anyLeafSoloed.store(anySolo, std::memory_order_relaxed);

    if (checkPluginLatencyOrBypassChanged()) {
        graphRebuildNeeded_.store(true, std::memory_order_release);
    }
}

TrackMeterReading AudioEngine::getTrackMeterReading(const std::string& trackId) const noexcept {
    TrackMeterReading reading;
    const auto* snap = activeSnapshot_.load(std::memory_order_acquire);
    if (!snap) return reading;
    for (const auto& n : snap->nodes) {
        if (n && n->trackId == trackId) {
            reading.peakL = n->peakL.load(std::memory_order_relaxed);
            reading.peakR = n->peakR.load(std::memory_order_relaxed);
            reading.prePeakL = n->prePeakL.load(std::memory_order_relaxed);
            reading.prePeakR = n->prePeakR.load(std::memory_order_relaxed);
            reading.clippedL = n->clippedL.load(std::memory_order_relaxed);
            reading.clippedR = n->clippedR.load(std::memory_order_relaxed);
            break;
        }
    }
    return reading;
}

void AudioEngine::resetTrackClipLatch(const std::string& trackId) noexcept {
    auto* snap = activeSnapshot_.load(std::memory_order_acquire);
    if (!snap) return;
    if (auto* n = snap->findNodeByTrackId(trackId)) {
        n->clippedL.store(false, std::memory_order_relaxed);
        n->clippedR.store(false, std::memory_order_relaxed);
    }
}

void AudioEngine::resetAllClipLatches() noexcept {
    auto* snap = activeSnapshot_.load(std::memory_order_acquire);
    if (!snap) return;
    for (const auto& n : snap->nodes) {
        if (n) {
            n->clippedL.store(false, std::memory_order_relaxed);
            n->clippedR.store(false, std::memory_order_relaxed);
        }
    }
}

bool AudioEngine::hasRecentXrun() const noexcept {
    const int64_t last = lastXrunMs_.load(std::memory_order_relaxed);
    if (last <= 0) return false;
    const int64_t now = static_cast<int64_t>(juce::Time::getMillisecondCounter());
    return (now - last) < 2000;
}

bool AudioEngine::checkPluginLatencyOrBypassChanged() const noexcept {
    const auto* snap = activeSnapshot_.load(std::memory_order_acquire);
    if (!snap) return false;
    for (const auto& node : snap->nodes) {
        if (!node) continue;
        for (const auto& p : node->plugins) {
            if (!p || !p->instance) continue;
            const int curLat = std::max(0, p->instance->getLatencySamples());
            const bool curByp = p->bypassed.load(std::memory_order_relaxed);
            if (curLat != p->lastKnownLatencySamples) {
                return true;
            }
            if (curByp != p->lastKnownBypassed && (curLat > 0 || p->lastKnownLatencySamples > 0)) {
                return true;
            }
        }
    }
    return false;
}

void AudioEngine::drainRecordedMidi(juce::MidiBuffer& outRawBuffer, juce::MidiBuffer* outPadBuffer) {
    const juce::SpinLock::ScopedTryLockType lock(midiLock_);
    if (lock.isLocked()) {
        if (!overdubMidi_.isEmpty()) {
            outRawBuffer.addEvents(overdubMidi_, 0, -1, 0);
            overdubMidi_.clear();
        }
        if (outPadBuffer && !overdubPadMidi_.isEmpty()) {
            outPadBuffer->addEvents(overdubPadMidi_, 0, -1, 0);
            overdubPadMidi_.clear();
        }
    }
}

void AudioEngine::clearRecordedMidi() {
    const juce::SpinLock::ScopedLockType lock(midiLock_);
    overdubMidi_.clear();
    overdubPadMidi_.clear();
}

void AudioEngine::triggerPreviewNote(int midiPitch, float velocity) {
    const juce::SpinLock::ScopedLockType lock(midiLock_);
    const auto msg = juce::MidiMessage::noteOn(1, std::clamp(midiPitch, 0, 127), std::clamp(velocity, 0.05f, 1.0f));
    incomingMidi_.addEvent(msg, 0);
    incomingQwertyMidi_.addEvent(msg, 0);
}

void AudioEngine::triggerPadNotes(const std::string& trackId, const int* notes,
                                  int noteCount, float velocity) {
    if (!notes || noteCount <= 0) return;
    const uint64_t trackHash = AudioGraphBuilder::hashDeviceName(trackId);
    const float safeVelocity = std::clamp(std::isfinite(velocity) ? velocity : 0.8f, 0.05f, 1.0f);
    const juce::SpinLock::ScopedLockType lock(midiLock_);
    incomingPadTrackHash_ = trackHash;
    for (int i = 0; i < std::min(noteCount, 8); ++i) {
        const auto msg = juce::MidiMessage::noteOn(1, std::clamp(notes[i], 0, 127), safeVelocity);
        incomingPadMidi_.addEvent(msg, 0);
        if (transport_.isRecording() && !transport_.isCountingIn() &&
            transport_.isWithinPunchWindow(transport_.getPlayheadBeats())) {
            overdubPadMidi_.addEvent(msg, 0);
        }
    }
}

void AudioEngine::releasePadNotes(const std::string& trackId, const int* notes, int noteCount) {
    if (!notes || noteCount <= 0) return;
    const uint64_t trackHash = AudioGraphBuilder::hashDeviceName(trackId);
    const juce::SpinLock::ScopedLockType lock(midiLock_);
    incomingPadTrackHash_ = trackHash;
    for (int i = 0; i < std::min(noteCount, 8); ++i) {
        const auto msg = juce::MidiMessage::noteOff(1, std::clamp(notes[i], 0, 127));
        incomingPadMidi_.addEvent(msg, 0);
        if (transport_.isRecording() && !transport_.isCountingIn() &&
            transport_.isWithinPunchWindow(transport_.getPlayheadBeats())) {
            overdubPadMidi_.addEvent(msg, 0);
        }
    }
}

void AudioEngine::injectLiveMidiMessage(const juce::MidiMessage& message) {
    const juce::SpinLock::ScopedLockType lock(midiLock_);
    incomingMidi_.addEvent(message, 0);
    incomingQwertyMidi_.addEvent(message, 0);
    if (transport_.isRecording() && !transport_.isCountingIn() &&
        transport_.isWithinPunchWindow(transport_.getPlayheadBeats())) {
        overdubMidi_.addEvent(message, 0);
    }
}

std::vector<std::string> AudioEngine::getAvailableAudioInputOptions() const {
    std::vector<std::string> opts = { "Stereo In 1/2", "Mono In 1 (Mic)", "Mono In 2" };
    if (auto* dev = deviceManager_.getCurrentAudioDevice()) {
        const auto chNames = dev->getInputChannelNames();
        const int numCh = std::min(16, chNames.size());
        for (int ch = 2; ch + 1 < numCh; ch += 2) {
            opts.push_back("Stereo In " + std::to_string(ch + 1) + "/" + std::to_string(ch + 2));
        }
        for (int ch = 2; ch < numCh; ++ch) {
            opts.push_back("Mono In " + std::to_string(ch + 1));
        }
    }
    opts.push_back("None");
    return opts;
}

std::string AudioEngine::getActiveAudioInputDeviceName() const {
    const auto setup = deviceManager_.getAudioDeviceSetup();
    if (setup.inputDeviceName.isNotEmpty()) {
        return setup.inputDeviceName.toStdString();
    }
    if (auto* dev = deviceManager_.getCurrentAudioDevice()) {
        return dev->getName().toStdString();
    }
    return "Default Audio Input";
}

std::string AudioEngine::getAudioInputDiagnostics() const {
    const auto typeName = deviceManager_.getCurrentAudioDeviceType();
    auto* dev = deviceManager_.getCurrentAudioDevice();
    if (!dev) {
        if (!lastInitError_.empty()) {
            return "No audio device (" + lastInitError_ + ")";
        }
        return "No active audio device";
    }
    const auto setup = deviceManager_.getAudioDeviceSetup();
    const juce::String inName = setup.inputDeviceName.isNotEmpty() ? setup.inputDeviceName : dev->getName();
    const int activeIn = dev->getActiveInputChannels().countNumberOfSetBits();
    const int sr = static_cast<int>(std::llround(dev->getCurrentSampleRate()));
    const int buf = dev->getCurrentBufferSizeSamples();
    if (activeIn <= 0) {
        std::string msg = typeName.toStdString() + " | " + inName.toStdString()
                        + " | 0 active input channels @ " + std::to_string(sr) + " Hz";
        if (!lastInitError_.empty()) msg += " (" + lastInitError_ + ")";
        return msg;
    }
    return typeName.toStdString() + " | " + inName.toStdString()
         + " | " + std::to_string(activeIn) + " in @ " + std::to_string(sr)
         + " Hz (" + std::to_string(buf) + " smp)";
}

std::vector<std::string> AudioEngine::getAvailableMidiInputOptions() const {
    std::vector<std::string> opts = { "All Ins", "QWERTY Keys" };
    for (const auto& info : juce::MidiInput::getAvailableDevices()) {
        opts.push_back(info.name.toStdString());
    }
    opts.push_back("None");
    return opts;
}

void AudioEngine::auditionSampleFile(const std::filesystem::path& filePath, bool autoPlay) {
    double sr = 44100.0;
    auto buf = audioCache_.getRawBuffer(filePath.string(), sr);
    const double targetSr = (currentSampleRate_ > 8000.0) ? currentSampleRate_ : sr;
    if (buf && buf->getNumSamples() > 0 && std::abs(sr - targetSr) >= 1.0) {
        auto resampled = std::make_shared<juce::AudioBuffer<float>>(buf->getNumChannels(), 1);
        WarpEngine resampler;
        resampler.prepare(targetSr, buf->getNumChannels(), 1024);
        resampler.processOffline(*buf, *resampled, sr, targetSr, 120.0, 120.0, 0, WarpMode::Complex);
        buf = std::move(resampled);
        sr = targetSr;
    }
    std::lock_guard<std::mutex> lock(auditionMutex_);
    auditionBuffer_ = std::move(buf);
    auditionFileName_ = filePath.filename().string();
    const int64_t total = auditionBuffer_ ? auditionBuffer_->getNumSamples() : 0;
    auditionTotalSamples_.store(total, std::memory_order_release);
    auditionSampleRate_.store(std::max(8000.0, sr), std::memory_order_release);
    auditionReadPos_.store(auditionBuffer_ ? 0 : -1, std::memory_order_release);
    auditionPlaying_.store(autoPlay && total > 0, std::memory_order_release);
}

void AudioEngine::stopAudition() noexcept {
    auditionPlaying_.store(false, std::memory_order_release);
    if (auditionTotalSamples_.load(std::memory_order_acquire) > 0) {
        auditionReadPos_.store(0, std::memory_order_release);
    } else {
        auditionReadPos_.store(-1, std::memory_order_release);
    }
}

void AudioEngine::toggleAuditionPlayPause() noexcept {
    const int64_t total = auditionTotalSamples_.load(std::memory_order_acquire);
    if (total <= 0) return;
    if (auditionPlaying_.load(std::memory_order_acquire)) {
        auditionPlaying_.store(false, std::memory_order_release);
    } else {
        const int64_t cur = auditionReadPos_.load(std::memory_order_acquire);
        if (cur < 0 || cur >= total) {
            auditionReadPos_.store(0, std::memory_order_release);
        }
        auditionPlaying_.store(true, std::memory_order_release);
    }
}

void AudioEngine::setAuditionPlaying(bool playing) noexcept {
    const int64_t total = auditionTotalSamples_.load(std::memory_order_acquire);
    if (total <= 0) {
        auditionPlaying_.store(false, std::memory_order_release);
        return;
    }
    if (playing) {
        const int64_t cur = auditionReadPos_.load(std::memory_order_acquire);
        if (cur < 0 || cur >= total) {
            auditionReadPos_.store(0, std::memory_order_release);
        }
    }
    auditionPlaying_.store(playing, std::memory_order_release);
}

void AudioEngine::setAuditionPositionNormalized(double norm01) noexcept {
    const int64_t total = auditionTotalSamples_.load(std::memory_order_acquire);
    if (total <= 0) return;
    const double clamped = std::clamp(norm01, 0.0, 1.0);
    const int64_t target = std::clamp<int64_t>(static_cast<int64_t>(std::llround(clamped * static_cast<double>(total - 1))), 0, total - 1);
    auditionReadPos_.store(target, std::memory_order_release);
}

double AudioEngine::getAuditionPositionNormalized() const noexcept {
    const int64_t total = auditionTotalSamples_.load(std::memory_order_acquire);
    const int64_t pos = auditionReadPos_.load(std::memory_order_acquire);
    if (total <= 0 || pos <= 0) return 0.0;
    return std::clamp(static_cast<double>(pos) / static_cast<double>(total), 0.0, 1.0);
}

double AudioEngine::getAuditionDurationSeconds() const noexcept {
    const int64_t total = auditionTotalSamples_.load(std::memory_order_acquire);
    const double sr = std::max(8000.0, auditionSampleRate_.load(std::memory_order_relaxed));
    return static_cast<double>(total) / sr;
}

double AudioEngine::getAuditionPositionSeconds() const noexcept {
    const int64_t pos = std::max<int64_t>(0, auditionReadPos_.load(std::memory_order_acquire));
    const double sr = std::max(8000.0, auditionSampleRate_.load(std::memory_order_relaxed));
    return static_cast<double>(pos) / sr;
}

std::string AudioEngine::getAuditionFileName() const {
    std::lock_guard<std::mutex> lock(auditionMutex_);
    return auditionFileName_;
}

std::shared_ptr<const juce::AudioBuffer<float>> AudioEngine::getAuditionBuffer() const {
    std::lock_guard<std::mutex> lock(auditionMutex_);
    return auditionBuffer_;
}

void AudioEngine::updateCleanupPreviewBuffers(std::shared_ptr<const juce::AudioBuffer<float>> dryBuf,
                                              std::shared_ptr<const juce::AudioBuffer<float>> cleanedBuf,
                                              double sampleRate) {
    auto next = std::make_shared<CleanupPreviewData>();
    next->dry = std::move(dryBuf);
    next->cleaned = std::move(cleanedBuf);
    next->sampleRate = std::max(8000.0, sampleRate);
    int64_t n = 0;
    if (next->dry) n = next->dry->getNumSamples();
    if (next->cleaned) n = std::max<int64_t>(n, next->cleaned->getNumSamples());
    next->numSamples = n;

    const uint64_t epoch = audioCallbackEpoch_.load(std::memory_order_acquire);
    if (currentCleanupPreview_) {
        retiredCleanupPreviews_.push_back({ std::move(currentCleanupPreview_), epoch });
    }
    currentCleanupPreview_ = std::move(next);
    cleanupPreviewTotalSamples_.store(n, std::memory_order_release);
    if (n <= 0) {
        cleanupPreviewReadPos_.store(0, std::memory_order_release);
    } else if (cleanupPreviewReadPos_.load(std::memory_order_acquire) >= n) {
        cleanupPreviewReadPos_.store(0, std::memory_order_release);
    }
    activeCleanupPreview_.store(currentCleanupPreview_.get(), std::memory_order_release);

    while (!retiredCleanupPreviews_.empty() && epoch > retiredCleanupPreviews_.front().retiredAtEpoch + 1) {
        retiredCleanupPreviews_.pop_front();
    }
}

void AudioEngine::startCleanupPreview(std::shared_ptr<const juce::AudioBuffer<float>> dryBuf,
                                      std::shared_ptr<const juce::AudioBuffer<float>> cleanedBuf,
                                      double sampleRate,
                                      bool startWithCleaned) {
    updateCleanupPreviewBuffers(std::move(dryBuf), std::move(cleanedBuf), sampleRate);
    cleanupPreviewReadPos_.store(0, std::memory_order_release);
    cleanupPreviewUseCleaned_.store(startWithCleaned, std::memory_order_release);
    cleanupPreviewPlaying_.store(cleanupPreviewTotalSamples_.load(std::memory_order_acquire) > 0,
                                  std::memory_order_release);
}

void AudioEngine::setCleanupPreviewPlaying(bool playing) noexcept {
    if (cleanupPreviewTotalSamples_.load(std::memory_order_acquire) <= 0) {
        cleanupPreviewPlaying_.store(false, std::memory_order_release);
        return;
    }
    cleanupPreviewPlaying_.store(playing, std::memory_order_release);
}

void AudioEngine::stopCleanupPreview() noexcept {
    cleanupPreviewPlaying_.store(false, std::memory_order_release);
    cleanupPreviewReadPos_.store(0, std::memory_order_release);
}

double AudioEngine::getCleanupPreviewPositionNormalized() const noexcept {
    const int64_t total = cleanupPreviewTotalSamples_.load(std::memory_order_acquire);
    const int64_t pos = cleanupPreviewReadPos_.load(std::memory_order_acquire);
    if (total <= 0 || pos <= 0) return 0.0;
    return std::clamp(static_cast<double>(pos) / static_cast<double>(total), 0.0, 1.0);
}

void AudioEngine::setCleanupPreviewPositionNormalized(double norm01) noexcept {
    const int64_t total = cleanupPreviewTotalSamples_.load(std::memory_order_acquire);
    if (total <= 0) return;
    const double clamped = std::clamp(norm01, 0.0, 1.0);
    const int64_t target = std::clamp<int64_t>(
        static_cast<int64_t>(std::llround(clamped * static_cast<double>(total - 1))),
        0, total - 1);
    cleanupPreviewReadPos_.store(target, std::memory_order_release);
}

bool AudioEngine::exportToWav(const ProjectModel& project, const std::filesystem::path& outWavPath, double lengthBeats) {
    ExportOptions opts;
    opts.format = ExportOptions::Format::WAV;
    opts.scope = ExportOptions::Scope::MasterMix;
    opts.sampleRate = currentSampleRate_ > 0.0 ? currentSampleRate_ : 44100.0;
    opts.bitDepth = 24;
    opts.lengthBeats = lengthBeats;
    return exportAudio(project, outWavPath, opts, nullptr);
}

void AudioEngine::applyDitherToBuffer(juce::AudioBuffer<float>& buffer,
                                        int numSamples,
                                        int bitDepth,
                                        DitherMode mode,
                                        std::array<float, 2>& errState,
                                        uint32_t& rngState) noexcept {
    if (mode == DitherMode::Off || bitDepth >= 32 || numSamples <= 0) return;

    const float lsb = (bitDepth <= 16) ? (1.0f / 32768.0f) : (1.0f / 8388608.0f);
    auto nextUniform = [&rngState]() -> float {
        rngState = rngState * 1664525u + 1013904223u;
        return static_cast<float>(rngState >> 8) / 16777216.0f; // [0, 1)
    };

    const int nCh = std::min(buffer.getNumChannels(), 2);
    for (int i = 0; i < numSamples; ++i) {
        for (int ch = 0; ch < nCh; ++ch) {
            const float x = buffer.getSample(ch, i);
            const float tpdf = (nextUniform() - nextUniform()) * lsb;
            if (mode == DitherMode::TPDF) {
                buffer.setSample(ch, i, std::clamp(x + tpdf, -1.0f, 1.0f));
            } else {
                // 1st-order high-pass error-feedback noise shaping
                const float shapedIn = x + tpdf - 0.5f * errState[static_cast<size_t>(ch)];
                const float quantized = std::round(shapedIn / lsb) * lsb;
                errState[static_cast<size_t>(ch)] = quantized - shapedIn;
                buffer.setSample(ch, i, std::clamp(quantized, -1.0f, 1.0f));
            }
        }
    }
}

bool AudioEngine::exportAudio(const ProjectModel& project,
                              const std::filesystem::path& outPath,
                              const ExportOptions& opts,
                              std::string* outError) {
    if (opts.scope == ExportOptions::Scope::MidiFile) {
        const bool ok = exportMidiFile(project, outPath);
        if (!ok && outError) *outError = "Failed to write MIDI file.";
        return ok;
    }

    const double sr = std::max(8000.0, opts.sampleRate);
    const int blockSize = 512;
    const int64_t startSample = project.beatToSample(std::max(0.0, opts.startBeat), sr);
    const int64_t endSample = project.beatToSample(std::max(opts.startBeat + 0.25, opts.startBeat + opts.lengthBeats), sr);
    const int64_t totalSamples = std::max<int64_t>(0, endSample - startSample);
    if (totalSamples <= 0) {
        if (outError) *outError = "Export length is zero.";
        return false;
    }

    struct OfflineExportGuard {
        AudioEngine& eng;
        OfflineExportGuard(AudioEngine& e, double exportSr, int exportBs) : eng(e) {
            eng.offlineExportActive_.store(true, std::memory_order_release);
            eng.pluginHost_.prepareAllInstancesForOffline(exportSr, exportBs, true);
        }
        ~OfflineExportGuard() {
            eng.pluginHost_.prepareAllInstancesForOffline(eng.currentSampleRate_, eng.currentBlockSize_, false);
            eng.offlineExportActive_.store(false, std::memory_order_release);
        }
    } exportGuard(*this, sr, blockSize);

    auto createFormat = [&](std::unique_ptr<juce::AudioFormat>& fmt, int& bits) -> bool {
        bits = opts.bitDepth;
        switch (opts.format) {
            case ExportOptions::Format::WAV:
                fmt = std::make_unique<juce::WavAudioFormat>();
                return true;
            case ExportOptions::Format::FLAC:
                fmt = std::make_unique<juce::FlacAudioFormat>();
                bits = std::min(24, opts.bitDepth);
                return true;
            case ExportOptions::Format::OGG:
                fmt = std::make_unique<juce::OggVorbisAudioFormat>();
                bits = 32;
                return true;
            case ExportOptions::Format::MP3: {
                juce::File lameExe;
                const auto exeDir = juce::File::getSpecialLocation(juce::File::currentExecutableFile).getParentDirectory();
                if (exeDir.getChildFile("lame.exe").existsAsFile()) lameExe = exeDir.getChildFile("lame.exe");
                else if (juce::File("C:/AngelDaw/tools/lame.exe").existsAsFile()) lameExe = juce::File("C:/AngelDaw/tools/lame.exe");
                if (!lameExe.existsAsFile()) {
                    if (outError) *outError = "MP3 export requires lame.exe alongside AngelDaw.exe (use WAV, FLAC, or OGG instead).";
                    return false;
                }
                fmt = std::make_unique<juce::LAMEEncoderAudioFormat>(lameExe);
                bits = 16;
                return true;
            }
        }
        return false;
    };

    auto renderProjectToFile = [&](const ProjectModel& proj, const std::filesystem::path& targetPath) -> bool {
        std::unique_ptr<juce::AudioFormat> fmt;
        int bits = 24;
        if (!createFormat(fmt, bits) || !fmt) return false;

        auto snap = AudioGraphBuilder::buildSnapshot(
            proj, sr, blockSize,
            [this](const std::string& slotId) { return pluginHost_.getSlotInstance(slotId); },
            &audioCache_);

        juce::File outFile(targetPath.string());
        if (outFile.getParentDirectory() != juce::File()) {
            outFile.getParentDirectory().createDirectory();
        }
        if (outFile.existsAsFile()) outFile.deleteFile();
        auto stream = std::unique_ptr<juce::FileOutputStream>(outFile.createOutputStream());
        if (!stream) {
            if (outError) *outError = "Cannot open output file: " + targetPath.string();
            return false;
        }

        std::unique_ptr<juce::AudioFormatWriter> writer(fmt->createWriterFor(stream.release(), sr, 2, bits, {}, 0));
        if (!writer) {
            if (outError) *outError = "Codec writer initialization failed for " + targetPath.string();
            return false;
        }

        // Render into memory buffer so Normalize, Auto-Detect Silence Tail, and Dither work uniformly
        std::vector<juce::AudioBuffer<float>> renderedChunks;
        const int64_t maxTailSamples = (opts.tailMode == ExportTailMode::FixedSeconds)
            ? static_cast<int64_t>(std::clamp(opts.fixedTailSeconds, 0.0, 30.0) * sr)
            : ((opts.tailMode == ExportTailMode::AutoDetectSilence) ? static_cast<int64_t>(15.0 * sr) : 0);

        int64_t totalRendered = 0;
        for (int64_t pos = 0; pos < totalSamples; pos += blockSize) {
            const int n = static_cast<int>(std::min<int64_t>(blockSize, totalSamples - pos));
            juce::AudioBuffer<float> block(2, n);
            AudioGraphBuilder::renderBlock(*snap, block, n, startSample + pos, true, nullptr, nullptr);
            renderedChunks.push_back(std::move(block));
            totalRendered += n;
        }

        if (maxTailSamples > 0) {
            const int64_t silenceThresholdSamples = static_cast<int64_t>(0.250 * sr); // 250 ms
            int64_t silentRun = 0;
            int64_t tailPos = 0;
            while (tailPos < maxTailSamples) {
                const int n = static_cast<int>(std::min<int64_t>(blockSize, maxTailSamples - tailPos));
                juce::AudioBuffer<float> block(2, n);
                AudioGraphBuilder::renderBlock(*snap, block, n, startSample + totalSamples + tailPos, true, nullptr, nullptr);

                double sumSq = 0.0;
                for (int ch = 0; ch < 2; ++ch) {
                    const float* p = block.getReadPointer(ch);
                    for (int k = 0; k < n; ++k) sumSq += static_cast<double>(p[k]) * static_cast<double>(p[k]);
                }
                const float rms = static_cast<float>(std::sqrt(sumSq / static_cast<double>(2 * n)));
                renderedChunks.push_back(std::move(block));
                totalRendered += n;
                tailPos += n;

                if (opts.tailMode == ExportTailMode::AutoDetectSilence) {
                    if (rms < 1.0e-4f) { // -80 dBFS
                        silentRun += n;
                        if (silentRun >= silenceThresholdSamples) break;
                    } else {
                        silentRun = 0;
                    }
                }
            }
        }

        // Apply 10 ms clean end fade-out if tail padding was used
        if (maxTailSamples > 0 && !renderedChunks.empty()) {
            const int fadeLen = std::min<int>(static_cast<int>(0.010 * sr), renderedChunks.back().getNumSamples());
            if (fadeLen > 1) {
                auto& lastBlk = renderedChunks.back();
                const int startIdx = lastBlk.getNumSamples() - fadeLen;
                for (int k = 0; k < fadeLen; ++k) {
                    const float g = 1.0f - static_cast<float>(k) / static_cast<float>(fadeLen - 1);
                    for (int ch = 0; ch < 2; ++ch) {
                        lastBlk.setSample(ch, startIdx + k, lastBlk.getSample(ch, startIdx + k) * g);
                    }
                }
            }
        }

        float normGain = 1.0f;
        if (opts.normalize) {
            float peak = 0.0f;
            for (const auto& c : renderedChunks) {
                for (int ch = 0; ch < 2; ++ch) {
                    peak = std::max(peak, c.getMagnitude(ch, 0, c.getNumSamples()));
                }
            }
            if (peak > 1.0e-5f) {
                normGain = juce::Decibels::decibelsToGain(opts.normalizeTargetDb) / peak;
            }
        }

        std::array<float, 2> errState{ 0.0f, 0.0f };
        uint32_t rngState = 0x5A17C3D1u;
        for (auto& c : renderedChunks) {
            if (normGain != 1.0f) c.applyGain(normGain);
            applyDitherToBuffer(c, c.getNumSamples(), bits, opts.ditherMode, errState, rngState);
            writer->writeFromAudioSampleBuffer(c, 0, c.getNumSamples());
        }
        return true;
    };

    auto cloneSoloProject = [&](const std::string& soloTrackId) {
        ProjectModel soloProj;
        soloProj.projectName = project.projectName;
        soloProj.bpm = project.bpm;
        soloProj.timeSigNumerator = project.timeSigNumerator;
        soloProj.timeSigDenominator = project.timeSigDenominator;
        soloProj.projectKey = project.projectKey;
        soloProj.globalSwingPercent = project.globalSwingPercent;
        soloProj.globalGrooveId = project.globalGrooveId;
        soloProj.tempoAutomation = project.tempoAutomation;
        soloProj.timeSignatureChanges = project.timeSignatureChanges;
        soloProj.tracks = project.tracks;
        soloProj.returns = project.returns;
        soloProj.master = project.master;
        std::string parentId;
        for (auto& st : soloProj.tracks) {
            if (st.id == soloTrackId) {
                st.solo = true;
                st.mute = false;
                parentId = st.parentGroupId;
            } else {
                st.solo = false;
            }
        }
        while (!parentId.empty()) {
            auto* parent = soloProj.findTrackById(parentId);
            if (!parent) break;
            parent->mute = false;
            parentId = parent->parentGroupId;
        }
        return soloProj;
    };

    if (opts.scope == ExportOptions::Scope::AllTrackStems) {
        std::string ext = ".wav";
        if (opts.format == ExportOptions::Format::FLAC) ext = ".flac";
        else if (opts.format == ExportOptions::Format::OGG) ext = ".ogg";
        else if (opts.format == ExportOptions::Format::MP3) ext = ".mp3";

        std::filesystem::path stemDir = outPath;
        if (stemDir.has_extension()) stemDir = stemDir.parent_path() / (stemDir.stem().string() + "_Stems");
        std::error_code ec;
        std::filesystem::create_directories(stemDir, ec);

        bool anyOk = false;
        for (const auto& t : project.tracks) {
            if (t.type != TrackType::Audio && t.type != TrackType::Midi) continue;
            ProjectModel soloProj = cloneSoloProject(t.id);
            std::string safeName;
            for (unsigned char c : t.name) {
                if (std::isalnum(c) || c == '_' || c == '-') safeName.push_back(static_cast<char>(c));
                else if (c == ' ') safeName.push_back('_');
            }
            if (safeName.empty()) safeName = t.id;
            if (renderProjectToFile(soloProj, stemDir / (safeName + ext))) {
                anyOk = true;
            }
        }
        return anyOk;
    }

    if (opts.scope == ExportOptions::Scope::SelectedTrack && !opts.selectedTrackId.empty()) {
        ProjectModel soloProj = cloneSoloProject(opts.selectedTrackId);
        return renderProjectToFile(soloProj, outPath);
    }

    return renderProjectToFile(project, outPath);
}

bool AudioEngine::exportMidiFile(const ProjectModel& project, const std::filesystem::path& outMidPath) {
    constexpr int kTpq = 960;
    juce::MidiFile midiFile;
    midiFile.setTicksPerQuarterNote(kTpq);

    // Track 0: Tempo & Time Signature meta-events
    juce::MidiMessageSequence metaSeq;
    const int usPerQuarter = static_cast<int>(std::llround(60000000.0 / std::max(20.0, project.bpm)));
    metaSeq.addEvent(juce::MidiMessage::tempoMetaEvent(usPerQuarter), 0.0);
    metaSeq.addEvent(juce::MidiMessage::timeSignatureMetaEvent(project.timeSigNumerator, project.timeSigDenominator), 0.0);
    for (const auto& pt : project.tempoAutomation) {
        const int us = static_cast<int>(std::llround(60000000.0 / std::clamp(static_cast<double>(pt.value), 20.0, 999.0)));
        metaSeq.addEvent(juce::MidiMessage::tempoMetaEvent(us), pt.beat * kTpq);
    }
    for (const auto& ts : project.timeSignatureChanges) {
        metaSeq.addEvent(juce::MidiMessage::timeSignatureMetaEvent(ts.numerator, ts.denominator), ts.beat * kTpq);
    }
    metaSeq.sort();
    midiFile.addTrack(metaSeq);

    for (const auto& t : project.tracks) {
        if (t.type != TrackType::Midi) continue;
        juce::MidiMessageSequence seq;
        seq.addEvent(juce::MidiMessage::textMetaEvent(3, t.name), 0.0);
        for (const auto& mc : t.midiClips) {
            if (mc.muted) continue;
            for (const auto& n : mc.notes) {
                if (n.muted) continue;
                const double startTick = (mc.startBeat + n.startBeat) * kTpq;
                const double endTick = startTick + std::max(0.03125, n.lengthBeats) * kTpq;
                seq.addEvent(juce::MidiMessage::noteOn(1, std::clamp(n.pitch, 0, 127), std::clamp(n.velocity, 0.05f, 1.0f)), startTick);
                seq.addEvent(juce::MidiMessage::noteOff(1, std::clamp(n.pitch, 0, 127)), endTick);
            }
            for (const auto& cc : mc.ccEvents) {
                const double tick = (mc.startBeat + cc.beat) * kTpq;
                if (cc.controller == 128) {
                    const int pw = std::clamp(static_cast<int>(std::llround((cc.value + 1.0f) * 8192.0f)), 0, 16383);
                    seq.addEvent(juce::MidiMessage::pitchWheel(1, pw), tick);
                } else {
                    const int val7 = std::clamp(static_cast<int>(std::llround(cc.value * 127.0f)), 0, 127);
                    seq.addEvent(juce::MidiMessage::controllerEvent(1, cc.controller, val7), tick);
                }
            }
        }
        seq.updateMatchedPairs();
        seq.sort();
        midiFile.addTrack(seq);
    }

    juce::File outFile(outMidPath.string());
    if (outFile.existsAsFile()) outFile.deleteFile();
    auto stream = std::unique_ptr<juce::FileOutputStream>(outFile.createOutputStream());
    if (!stream) return false;
    return midiFile.writeTo(*stream);
}

bool AudioEngine::freezeTrackToWav(const ProjectModel& project, const std::string& trackId,
                                   const std::filesystem::path& outWavPath, double lengthBeats,
                                   double startBeat) {
    ProjectModel soloProject;
    soloProject.projectName = project.projectName;
    soloProject.bpm = project.bpm;
    soloProject.timeSigNumerator = project.timeSigNumerator;
    soloProject.timeSigDenominator = project.timeSigDenominator;
    soloProject.projectKey = project.projectKey;
    soloProject.tracks = project.tracks;
    soloProject.returns = project.returns;
    soloProject.master = project.master;

    auto isDescendantOf = [&](const std::string& candidateId, const std::string& ancestorId) -> bool {
        std::string cur = candidateId;
        int guard = 0;
        while (!cur.empty() && guard++ < 16) {
            const auto* tr = soloProject.findTrackById(cur);
            if (!tr) break;
            if (tr->parentGroupId == ancestorId) return true;
            cur = tr->parentGroupId;
        }
        return false;
    };

    bool found = false;
    bool isGroup = false;
    std::string parentId;
    for (const auto& t : soloProject.tracks) {
        if (t.id == trackId) {
            found = true;
            isGroup = (t.type == TrackType::Group);
            parentId = t.parentGroupId;
            break;
        }
    }
    if (!found) return false;

    for (auto& t : soloProject.tracks) {
        if (t.id == trackId) {
            t.solo = true;
            t.mute = false;
        } else if (isGroup && isDescendantOf(t.id, trackId)) {
            // Solo all descendants of the bounced group (muted children stay muted)
            t.solo = !t.mute;
        } else {
            t.solo = false;
        }
    }
    while (!parentId.empty()) {
        auto* parent = soloProject.findTrackById(parentId);
        if (!parent) break;
        parent->mute = false;
        parentId = parent->parentGroupId;
    }

    if (startBeat > 1e-6) {
        ExportOptions opts;
        opts.format = ExportOptions::Format::WAV;
        opts.scope = ExportOptions::Scope::MasterMix;
        opts.sampleRate = getSampleRate();
        opts.bitDepth = 24;
        opts.startBeat = startBeat;
        opts.lengthBeats = std::max(0.25, lengthBeats);
        opts.tailMode = ExportTailMode::None;
        return exportAudio(soloProject, outWavPath, opts);
    }
    return exportToWav(soloProject, outWavPath, lengthBeats);
}

int AudioEngine::getReportedInputLatencySamples() const noexcept {
    if (auto* dev = deviceManager_.getCurrentAudioDevice()) {
        const int inLat = std::max(0, dev->getInputLatencyInSamples());
        const int buf = std::max(0, dev->getCurrentBufferSizeSamples());
        return inLat > 0 ? inLat : buf;
    }
    return 0;
}

void AudioEngine::setManualLatencyOffsetMs(double ms) {
    manualLatencyOffsetMs_.store(std::clamp(ms, -250.0, 250.0), std::memory_order_relaxed);
    saveLatencySettings();
}

void AudioEngine::loadLatencySettings() {
    const auto f = PluginHostManager::getAppDataDir().getChildFile("audio_latency.json");
    if (!f.existsAsFile()) return;
    try {
        std::ifstream in(f.getFullPathName().toStdString());
        nlohmann::json j;
        in >> j;
        manualLatencyOffsetMs_.store(std::clamp(j.value("manualLatencyOffsetMs", 0.0), -250.0, 250.0), std::memory_order_relaxed);
    } catch (...) {}
}

void AudioEngine::saveLatencySettings() const {
    const auto f = PluginHostManager::getAppDataDir().getChildFile("audio_latency.json");
    try {
        nlohmann::json j{{"manualLatencyOffsetMs", manualLatencyOffsetMs_.load(std::memory_order_relaxed)}};
        std::ofstream out(f.getFullPathName().toStdString(), std::ios::trunc);
        out << j.dump(2);
    } catch (...) {}
}

double AudioEngine::computeCompensatedClipStartBeat(double recordStartBeat,
                                                    int reportedInputLatencySamples,
                                                    double manualOffsetMs,
                                                    double sampleRate,
                                                    double bpm,
                                                    double& outOffsetBeats) noexcept {
    outOffsetBeats = 0.0;
    if (sampleRate <= 0.0 || bpm <= 0.0) return std::max(0.0, recordStartBeat);
    const double totalSamples = std::max(0.0, static_cast<double>(reportedInputLatencySamples) + (manualOffsetMs * 0.001 * sampleRate));
    const double latencyBeats = (totalSamples / sampleRate) * (bpm / 60.0);
    if (recordStartBeat >= latencyBeats) {
        return recordStartBeat - latencyBeats;
    }
    outOffsetBeats = latencyBeats - recordStartBeat;
    return 0.0;
}

void AudioEngine::startLoopbackCalibration() noexcept {
    loopbackResultMs_.store(-1.0, std::memory_order_relaxed);
    loopbackSamplesElapsed_.store(0, std::memory_order_relaxed);
    loopbackState_.store(static_cast<int>(LoopbackState::Settling), std::memory_order_release);
}

void AudioEngine::cancelLoopbackCalibration() noexcept {
    loopbackState_.store(static_cast<int>(LoopbackState::Idle), std::memory_order_release);
}

bool AudioEngine::isLoopbackCalibrating() const noexcept {
    const int st = loopbackState_.load(std::memory_order_acquire);
    return st == static_cast<int>(LoopbackState::Settling) || st == static_cast<int>(LoopbackState::Listening);
}

std::string AudioEngine::getLoopbackStatusText() const {
    const auto st = static_cast<LoopbackState>(loopbackState_.load(std::memory_order_acquire));
    switch (st) {
        case LoopbackState::Settling:
        case LoopbackState::Listening: return "Calibrating loopback (listening)...";
        case LoopbackState::Done: {
            const double ms = loopbackResultMs_.load(std::memory_order_acquire);
            return "Measured round-trip: " + juce::String(ms, 2).toStdString() + " ms";
        }
        case LoopbackState::TimedOut:  return "No loopback pulse detected (check cable/gain)";
        case LoopbackState::Idle:
        default:                       return "Connect Out 1 -> In 1 and click Calibrate";
    }
}

void AudioEngine::audioDeviceAboutToStart(juce::AudioIODevice* device) {
    int inCh = 2;
    if (device) {
        currentSampleRate_ = device->getCurrentSampleRate();
        currentBlockSize_ = std::max(64, device->getCurrentBufferSizeSamples());
        inCh = std::clamp(std::max(2, device->getActiveInputChannels().countNumberOfSetBits()), 2, 16);
    }
    transport_.setSampleRate(currentSampleRate_);
    scratchOutBuffer_.setSize(2, std::max(4096, currentBlockSize_), false, true, false);
    scratchInBuffer_.setSize(inCh, std::max(4096, currentBlockSize_), false, true, false);
    pluginHost_.prepareAllInstances(currentSampleRate_, currentBlockSize_);
    masteringMeter_.prepare(currentSampleRate_);
    graphRebuildNeeded_.store(true, std::memory_order_release);
}

void AudioEngine::audioDeviceStopped() {
    cpuLoadPercent_.store(0.0, std::memory_order_relaxed);
}

void AudioEngine::handleIncomingMidiMessage(juce::MidiInput* source, const juce::MidiMessage& message) {
    const juce::SpinLock::ScopedTryLockType lock(midiLock_);
    if (lock.isLocked()) {
        incomingMidi_.addEvent(message, 0);
        if (source) {
            const uint64_t h = AudioGraphBuilder::hashDeviceName(source->getName().toStdString());
            int slotIdx = -1;
            for (int i = 0; i < numDeviceMidiSlots_; ++i) {
                if (incomingDeviceMidi_[static_cast<size_t>(i)].deviceHash == h) {
                    slotIdx = i;
                    break;
                }
            }
            if (slotIdx < 0 && numDeviceMidiSlots_ < static_cast<int>(incomingDeviceMidi_.size())) {
                slotIdx = numDeviceMidiSlots_++;
                incomingDeviceMidi_[static_cast<size_t>(slotIdx)].deviceHash = h;
            }
            if (slotIdx >= 0) {
                incomingDeviceMidi_[static_cast<size_t>(slotIdx)].buffer.addEvent(message, 0);
            }
        }
        if (transport_.isRecording() && !transport_.isCountingIn() &&
            transport_.isWithinPunchWindow(transport_.getPlayheadBeats())) {
            overdubMidi_.addEvent(message, 0);
        }
    }
}

void AudioEngine::audioDeviceIOCallbackWithContext(
    const float* const* inputChannelData,
    int numInputChannels,
    float* const* outputChannelData,
    int numOutputChannels,
    int numSamples,
    const juce::AudioIODeviceCallbackContext& /*context*/) {

    juce::ScopedNoDenormals noDenormals;

    if (offlineExportActive_.load(std::memory_order_acquire)) {
        for (int ch = 0; ch < numOutputChannels; ++ch) {
            if (outputChannelData[ch]) {
                juce::FloatVectorOperations::clear(outputChannelData[ch], numSamples);
            }
        }
        audioCallbackEpoch_.fetch_add(1, std::memory_order_release);
        return;
    }

    const double startSec = juce::Time::getMillisecondCounterHiRes() * 0.001;

    if (!transport_.isCountingIn() && recorder_.isAudioRecording() && inputChannelData && numInputChannels > 0 &&
        transport_.isWithinPunchWindow(transport_.getPlayheadBeats())) {
        recorder_.pushAudioSamples(inputChannelData, numInputChannels, numSamples);
    }

    // Handle audible metronome count-in before recording/playback engages
    if (transport_.isCountingIn()) {
        for (int ch = 0; ch < numOutputChannels; ++ch) {
            if (outputChannelData[ch]) {
                juce::FloatVectorOperations::clear(outputChannelData[ch], numSamples);
            }
        }
        const double samplesPerBeat = (currentSampleRate_ * 60.0) / std::max(20.0, transport_.getBpm());
        const int sigNum = std::max(1, timeSigNum_.load(std::memory_order_relaxed));
        const int clickLen = static_cast<int>(currentSampleRate_ * 0.025);
        const auto metro = transport_.getMetronomeSettings();
        static int64_t countInSamplePos = 0;
        for (int i = 0; i < numSamples; ++i) {
            const double beatPos = static_cast<double>(countInSamplePos) / samplesPerBeat;
            const int64_t beatIdx = static_cast<int64_t>(std::floor(beatPos));
            const int64_t offsetInBeat = countInSamplePos - static_cast<int64_t>(std::llround(static_cast<double>(beatIdx) * samplesPerBeat));
            if (offsetInBeat >= 0 && offsetInBeat < clickLen) {
                const bool isDownbeat = metro.accentDownbeat && ((beatIdx % sigNum) == 0);
                float freq = isDownbeat ? 1480.0f : 920.0f;
                float decayDenom = 0.25f;
                if (metro.tone == MetronomeTone::Woodblock) {
                    freq = isDownbeat ? 1050.0f : 780.0f;
                    decayDenom = 0.16f;
                } else if (metro.tone == MetronomeTone::SoftClick) {
                    freq = isDownbeat ? 820.0f : 600.0f;
                    decayDenom = 0.22f;
                }
                const float env = std::exp(-static_cast<float>(offsetInBeat) / (static_cast<float>(clickLen) * decayDenom));
                const float click = std::sin(2.0f * juce::MathConstants<float>::pi * freq * static_cast<float>(offsetInBeat) / static_cast<float>(currentSampleRate_))
                                    * env * (isDownbeat ? 0.42f : 0.26f) * std::clamp(metro.volume, 0.0f, 1.5f);
                for (int ch = 0; ch < numOutputChannels; ++ch) {
                    if (outputChannelData[ch]) outputChannelData[ch][i] += click;
                }
            }
            ++countInSamplePos;
        }
        if (transport_.advanceCountIn(numSamples) == 0) {
            countInSamplePos = 0;
        }
        // Lock-free loopback calibration pulse emit & detect
    const int lbState = loopbackState_.load(std::memory_order_acquire);
    if (lbState == static_cast<int>(LoopbackState::Settling)) {
        // Emit 0.5f click impulse on output ch 0/1 and start listening
        for (int ch = 0; ch < std::min(2, numOutputChannels); ++ch) {
            if (outputChannelData[ch] && numSamples > 0) outputChannelData[ch][0] += 0.5f;
        }
        loopbackSamplesElapsed_.store(numSamples, std::memory_order_relaxed);
        loopbackState_.store(static_cast<int>(LoopbackState::Listening), std::memory_order_release);
    } else if (lbState == static_cast<int>(LoopbackState::Listening)) {
        int64_t elapsed = loopbackSamplesElapsed_.load(std::memory_order_relaxed);
        bool detected = false;
        if (inputChannelData && numInputChannels > 0 && inputChannelData[0]) {
            for (int i = 0; i < numSamples; ++i) {
                if (std::abs(inputChannelData[0][i]) >= 0.12f) {
                    const int64_t totalSmp = elapsed + i;
                    const double ms = (static_cast<double>(totalSmp) * 1000.0) / std::max(8000.0, currentSampleRate_);
                    loopbackResultMs_.store(ms, std::memory_order_release);
                    loopbackState_.store(static_cast<int>(LoopbackState::Done), std::memory_order_release);
                    detected = true;
                    break;
                }
            }
        }
        if (!detected) {
            elapsed += numSamples;
            loopbackSamplesElapsed_.store(elapsed, std::memory_order_relaxed);
            if (elapsed > static_cast<int64_t>(currentSampleRate_ * 1.5)) {
                loopbackState_.store(static_cast<int>(LoopbackState::TimedOut), std::memory_order_release);
            }
        }
    }

    audioCallbackEpoch_.fetch_add(1, std::memory_order_release);
        return;
    }

    for (int ch = 0; ch < numOutputChannels; ++ch) {
        if (outputChannelData[ch]) {
            juce::FloatVectorOperations::clear(outputChannelData[ch], numSamples);
        }
    }

    scratchInBuffer_.clear(0, std::min(numSamples, scratchInBuffer_.getNumSamples()));
    activeCallbackInputChannels_.store(inputChannelData ? numInputChannels : 0, std::memory_order_relaxed);
    if (inputChannelData && numInputChannels > 0 && numSamples <= scratchInBuffer_.getNumSamples()) {
        for (int ch = 0; ch < 4; ++ch) {
            float chPeak = 0.0f;
            if (ch < numInputChannels && inputChannelData[ch]) {
                const auto mm = juce::FloatVectorOperations::findMinAndMax(inputChannelData[ch], numSamples);
                chPeak = std::max(std::abs(mm.getStart()), std::abs(mm.getEnd()));
            }
            inputChannelPeaks_[static_cast<size_t>(ch)].store(chPeak, std::memory_order_relaxed);
        }
        const int copyInCh = std::min(scratchInBuffer_.getNumChannels(), numInputChannels);
        for (int ch = 0; ch < copyInCh; ++ch) {
            if (inputChannelData[ch]) {
                const float* src = inputChannelData[ch];
                float* dst = scratchInBuffer_.getWritePointer(ch);
                for (int i = 0; i < numSamples; ++i) {
                    const float s = src[i];
                    dst[i] = std::isfinite(s) ? s : 0.0f;
                }
            }
        }
        // Mirror single-channel mono USB/interface mic to Ch 2 so Stereo In 1/2 stays centered
        if (numInputChannels == 1 && inputChannelData[0] && scratchInBuffer_.getNumChannels() >= 2) {
            scratchInBuffer_.copyFrom(1, 0, scratchInBuffer_, 0, 0, numSamples);
        }
        float peak0 = scratchInBuffer_.getMagnitude(0, 0, numSamples);
        float peak1 = scratchInBuffer_.getNumChannels() > 1 ? scratchInBuffer_.getMagnitude(1, 0, numSamples) : peak0;
        for (int ch = 2; ch < copyInCh; ++ch) {
            peak0 = std::max(peak0, scratchInBuffer_.getMagnitude(ch, 0, numSamples));
        }
        inputPeakL_.store(peak0, std::memory_order_relaxed);
        inputPeakR_.store(peak1, std::memory_order_relaxed);
    } else {
        for (auto& p : inputChannelPeaks_) p.store(0.0f, std::memory_order_relaxed);
        inputPeakL_.store(0.0f, std::memory_order_relaxed);
        inputPeakR_.store(0.0f, std::memory_order_relaxed);
    }

    blockMidi_.clear();
    blockQwertyMidi_.clear();
    blockPadMidi_.clear();
    blockPadTrackHash_ = 0;
    int numDevSlots = 0;
    {
        const juce::SpinLock::ScopedTryLockType lock(midiLock_);
        if (lock.isLocked()) {
            if (!incomingMidi_.isEmpty()) blockMidi_.swapWith(incomingMidi_);
            if (!blockMidi_.isEmpty()) midiLearn_.processMidiBufferOnAudioThread(blockMidi_);
            if (!incomingQwertyMidi_.isEmpty()) blockQwertyMidi_.swapWith(incomingQwertyMidi_);
            if (!incomingPadMidi_.isEmpty()) {
                blockPadMidi_.swapWith(incomingPadMidi_);
                blockPadTrackHash_ = incomingPadTrackHash_;
            }
            numDevSlots = numDeviceMidiSlots_;
            for (int i = 0; i < numDevSlots; ++i) {
                blockDeviceMidi_[static_cast<size_t>(i)].deviceHash = incomingDeviceMidi_[static_cast<size_t>(i)].deviceHash;
                blockDeviceMidi_[static_cast<size_t>(i)].buffer.clear();
                if (!incomingDeviceMidi_[static_cast<size_t>(i)].buffer.isEmpty()) {
                    blockDeviceMidi_[static_cast<size_t>(i)].buffer.swapWith(incomingDeviceMidi_[static_cast<size_t>(i)].buffer);
                }
            }
        }
    }

    LiveMidiRouting midiRouting;
    midiRouting.allMidi = &blockMidi_;
    midiRouting.qwertyMidi = &blockQwertyMidi_;
    midiRouting.padMidi = &blockPadMidi_;
    midiRouting.padTrackHash = blockPadTrackHash_;
    midiRouting.numDeviceSlots = numDevSlots;
    for (int i = 0; i < numDevSlots; ++i) {
        midiRouting.deviceSlots[static_cast<size_t>(i)] = {
            blockDeviceMidi_[static_cast<size_t>(i)].deviceHash,
            &blockDeviceMidi_[static_cast<size_t>(i)].buffer
        };
    }

    auto* snap = activeSnapshot_.load(std::memory_order_acquire);
        if (snap && numSamples <= scratchOutBuffer_.getNumSamples()) {
        AudioGraphBuilder::renderTransportBlock(
            *snap,
            transport_,
            scratchOutBuffer_,
            numSamples,
            &blockMidi_,
            &scratchInBuffer_,
            metronomeEnabled_.load(std::memory_order_relaxed),
            timeSigNum_.load(std::memory_order_relaxed),
            &midiRouting);

        const int chToCopy = std::min(numOutputChannels, scratchOutBuffer_.getNumChannels());
        for (int ch = 0; ch < chToCopy; ++ch) {
            if (outputChannelData[ch]) {
                juce::FloatVectorOperations::copy(outputChannelData[ch], scratchOutBuffer_.getReadPointer(ch), numSamples);
            }
        }

        const uint64_t targetHash = analyzerTrackHash_.load(std::memory_order_relaxed);
        const float* meterL = scratchOutBuffer_.getReadPointer(0);
        const float* meterR = scratchOutBuffer_.getReadPointer(1);
        if (targetHash != 0) {
            for (const auto& n : snap->nodes) {
                if (n && n->trackIdHash == targetHash && n->buffer.getNumChannels() >= 2) {
                    meterL = n->buffer.getReadPointer(0);
                    meterR = n->buffer.getReadPointer(1);
                    break;
                }
            }
        }
        masteringMeter_.pushSamples(meterL, meterR, numSamples);
    }

    // Mix lock-free Dry/Cleaned A/B cleanup preview if playing
    if (cleanupPreviewPlaying_.load(std::memory_order_acquire)) {
        if (const CleanupPreviewData* preview = activeCleanupPreview_.load(std::memory_order_acquire)) {
            const bool useCleaned = cleanupPreviewUseCleaned_.load(std::memory_order_acquire);
            const juce::AudioBuffer<float>* srcBuf = useCleaned ? preview->cleaned.get() : preview->dry.get();
            if (!srcBuf) srcBuf = preview->dry.get();
            if (srcBuf && srcBuf->getNumSamples() > 0 && srcBuf->getNumChannels() > 0) {
                const int64_t total = srcBuf->getNumSamples();
                int64_t pos = cleanupPreviewReadPos_.load(std::memory_order_acquire);
                if (pos < 0 || pos >= total) pos = 0;

                const int srcChans = srcBuf->getNumChannels();
                int remaining = numSamples;
                int outOffset = 0;
                while (remaining > 0) {
                    const int chunk = static_cast<int>(std::min<int64_t>(remaining, total - pos));
                    for (int ch = 0; ch < numOutputChannels; ++ch) {
                        if (!outputChannelData[ch]) continue;
                        const int srcCh = std::min(ch, srcChans - 1);
                        juce::FloatVectorOperations::add(outputChannelData[ch] + outOffset,
                                                         srcBuf->getReadPointer(srcCh, static_cast<int>(pos)),
                                                         chunk);
                    }
                    pos += chunk;
                    if (pos >= total) pos = 0; // Seamless loop for A/B auditioning
                    outOffset += chunk;
                    remaining -= chunk;
                }
                cleanupPreviewReadPos_.store(pos, std::memory_order_release);
            }
        }
    }

    // Mix browser sample audition if playing
    if (auditionPlaying_.load(std::memory_order_acquire)) {
        const int64_t audPos = auditionReadPos_.load(std::memory_order_acquire);
        if (audPos >= 0) {
            std::unique_lock<std::mutex> lock(auditionMutex_, std::try_to_lock);
            if (lock.owns_lock() && auditionBuffer_) {
                const int64_t avail = auditionBuffer_->getNumSamples() - audPos;
                if (avail > 0) {
                    const int copyN = static_cast<int>(std::min<int64_t>(avail, numSamples));
                    for (int ch = 0; ch < std::min(numOutputChannels, auditionBuffer_->getNumChannels()); ++ch) {
                        if (outputChannelData[ch]) {
                            juce::FloatVectorOperations::add(outputChannelData[ch],
                                                             auditionBuffer_->getReadPointer(ch, static_cast<int>(audPos)),
                                                             copyN);
                        }
                    }
                    auditionReadPos_.store(audPos + copyN, std::memory_order_release);
                } else {
                    auditionPlaying_.store(false, std::memory_order_release);
                    auditionReadPos_.store(0, std::memory_order_release);
                }
            }
        }
    }

    // Lock-free loopback calibration pulse emit & detect
    const int lbState = loopbackState_.load(std::memory_order_acquire);
    if (lbState == static_cast<int>(LoopbackState::Settling)) {
        // Emit 0.5f click impulse on output ch 0/1 and start listening
        for (int ch = 0; ch < std::min(2, numOutputChannels); ++ch) {
            if (outputChannelData[ch] && numSamples > 0) outputChannelData[ch][0] += 0.5f;
        }
        loopbackSamplesElapsed_.store(numSamples, std::memory_order_relaxed);
        loopbackState_.store(static_cast<int>(LoopbackState::Listening), std::memory_order_release);
    } else if (lbState == static_cast<int>(LoopbackState::Listening)) {
        int64_t elapsed = loopbackSamplesElapsed_.load(std::memory_order_relaxed);
        bool detected = false;
        if (inputChannelData && numInputChannels > 0 && inputChannelData[0]) {
            for (int i = 0; i < numSamples; ++i) {
                if (std::abs(inputChannelData[0][i]) >= 0.12f) {
                    const int64_t totalSmp = elapsed + i;
                    const double ms = (static_cast<double>(totalSmp) * 1000.0) / std::max(8000.0, currentSampleRate_);
                    loopbackResultMs_.store(ms, std::memory_order_release);
                    loopbackState_.store(static_cast<int>(LoopbackState::Done), std::memory_order_release);
                    detected = true;
                    break;
                }
            }
        }
        if (!detected) {
            elapsed += numSamples;
            loopbackSamplesElapsed_.store(elapsed, std::memory_order_relaxed);
            if (elapsed > static_cast<int64_t>(currentSampleRate_ * 1.5)) {
                loopbackState_.store(static_cast<int>(LoopbackState::TimedOut), std::memory_order_release);
            }
        }
    }

    // Clamp final hardware DAC output strictly to [-1.0f, +1.0f] (after Master metering and never on offline 32-bit float export)
    for (int ch = 0; ch < numOutputChannels; ++ch) {
        if (float* dst = outputChannelData[ch]) {
            for (int i = 0; i < numSamples; ++i) {
                const float s = dst[i];
                dst[i] = std::isfinite(s) ? std::clamp(s, -1.0f, 1.0f) : 0.0f;
            }
        }
    }

    audioCallbackEpoch_.fetch_add(1, std::memory_order_release);

    const double endSec = juce::Time::getMillisecondCounterHiRes() * 0.001;
    const double elapsedSec = endSec - startSec;
    const double budgetSec = static_cast<double>(numSamples) / std::max(8000.0, currentSampleRate_);
    if (budgetSec > 0.0 && elapsedSec > budgetSec) {
        xrunCount_.fetch_add(1, std::memory_order_relaxed);
        lastXrunMs_.store(static_cast<int64_t>(juce::Time::getMillisecondCounter()), std::memory_order_relaxed);
    }
    const double load = (budgetSec > 0.0) ? (elapsedSec / budgetSec) * 100.0 : 0.0;
    cpuLoadPercent_.store(std::clamp(load, 0.0, 100.0), std::memory_order_relaxed);
}

} // namespace angeldaw
