#include "RecorderEngine.h"

#include "../model/ProjectModel.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <thread>
#include <unordered_map>

namespace angeldaw {

RecorderEngine::DiskSpaceCheck RecorderEngine::checkFreeDiskSpaceBytes(const std::filesystem::path& dir,
                                                                           uint64_t minSafeBytes) {
    DiskSpaceCheck result;
    if (dir.empty()) {
        result.ok = false;
        return result;
    }

    std::error_code ec;
    std::filesystem::path probe = dir;
    while (!probe.empty() && !std::filesystem::exists(probe, ec)) {
        auto parent = probe.parent_path();
        if (parent == probe) break;
        probe = std::move(parent);
    }
    if (probe.empty()) {
        result.ok = false;
        return result;
    }

    const auto spaceInfo = std::filesystem::space(probe, ec);
    if (ec) {
        result.ok = false;
        return result;
    }

    result.availableBytes = static_cast<uint64_t>(spaceInfo.available);
    result.ok = (result.availableBytes >= minSafeBytes);
    return result;
}

void RecorderEngine::parseInputSpec(const std::string& inputDeviceName, int& outStartChannel, int& outNumChannels) noexcept {
    outStartChannel = 0;
    outNumChannels = 2;
    if (inputDeviceName.empty() || inputDeviceName == "All Ins" || inputDeviceName == "None") {
        return;
    }

    auto parseFirstInt = [](const std::string& s) -> int {
        int val = 0;
        bool inNum = false;
        for (unsigned char c : s) {
            if (std::isdigit(c)) {
                inNum = true;
                val = val * 10 + (c - '0');
            } else if (inNum) {
                break;
            }
        }
        return val;
    };

    if (inputDeviceName.rfind("Mono In ", 0) == 0) {
        const int ch1 = parseFirstInt(inputDeviceName);
        outStartChannel = std::max(0, ch1 - 1);
        outNumChannels = 1;
    } else if (inputDeviceName.rfind("Stereo In ", 0) == 0) {
        const int ch1 = parseFirstInt(inputDeviceName);
        outStartChannel = std::max(0, ch1 - 1);
        outNumChannels = 2;
    }
}

RecorderEngine::TrackCapture::TrackCapture() : juce::Thread("AngelDawTrackCapture") {}

RecorderEngine::TrackCapture::~TrackCapture() {
    stopAndClose();
}

bool RecorderEngine::TrackCapture::start(const TrackRecordRequest& req, double sampleRate) {
    stopAndClose();

    std::error_code ec;
    std::filesystem::create_directories(req.recordingsDir, ec);
    if (ec) return false;

    trackId_ = req.trackId;
    startChannel_ = std::max(0, req.startChannel);
    numChannels_ = std::clamp(req.numChannels, 1, 2);
    filePath_ = req.recordingsDir / (req.fileStem + ".wav");

    juce::File outFile(filePath_.string());
    if (outFile.existsAsFile()) {
        outFile.deleteFile();
    }
    auto stream = std::unique_ptr<juce::FileOutputStream>(outFile.createOutputStream());
    if (!stream) return false;

    juce::WavAudioFormat wav;
    ringBuffer_.setSize(numChannels_, kFifoCapacity, false, true, false);
    fifo_.reset();

    peakCount_.store(0, std::memory_order_relaxed);
    recordedSamples_.store(0, std::memory_order_relaxed);
    curBucketMin_ = 0.0f;
    curBucketMax_ = 0.0f;
    curBucketSamples_ = 0;

    {
        const juce::ScopedLock sl(writerLock_);
        writer_.reset(wav.createWriterFor(stream.release(), sampleRate, static_cast<unsigned int>(numChannels_), 24, {}, 0));
    }
    if (!writer_) return false;

    active_.store(true, std::memory_order_release);
    startThread();
    return true;
}

CompletedAudioTake RecorderEngine::TrackCapture::stopAndClose() {
    active_.store(false, std::memory_order_release);
    signalThreadShouldExit();
    waitForThreadToExit(2000);

    {
        const juce::ScopedLock sl(writerLock_);
        writer_.reset();
    }
    return { trackId_, filePath_, numChannels_ };
}

void RecorderEngine::TrackCapture::pushFromAudioThread(const float* const* inputChannelData,
                                                       int totalInputChannels,
                                                       int numSamples) noexcept {
    if (!active_.load(std::memory_order_acquire) || numSamples <= 0 || !inputChannelData) return;

    const auto scope = fifo_.write(numSamples);
    const int ringCh = ringBuffer_.getNumChannels();

    auto writeBlock = [&](int destStart, int srcOffset, int count) {
        if (count <= 0) return;
        for (int ch = 0; ch < ringCh; ++ch) {
            const int hwCh = startChannel_ + ch;
            if (hwCh >= 0 && hwCh < totalInputChannels && inputChannelData[hwCh]) {
                ringBuffer_.copyFrom(ch, destStart, inputChannelData[hwCh] + srcOffset, count);
            } else {
                ringBuffer_.clear(ch, destStart, count);
            }
        }
    };

    writeBlock(scope.startIndex1, 0, scope.blockSize1);
    writeBlock(scope.startIndex2, scope.blockSize1, scope.blockSize2);

    // Lock-free, zero-allocation SPSC peak ring update for live waveform preview
    const float* ch0 = (startChannel_ >= 0 && startChannel_ < totalInputChannels) ? inputChannelData[startChannel_] : nullptr;
    const float* ch1 = (numChannels_ > 1 && startChannel_ + 1 >= 0 && startChannel_ + 1 < totalInputChannels)
                           ? inputChannelData[startChannel_ + 1]
                           : nullptr;
    for (int s = 0; s < numSamples; ++s) {
        float v = ch0 ? ch0[s] : 0.0f;
        if (ch1) {
            v = 0.5f * (v + ch1[s]);
        }
        if (curBucketSamples_ == 0) {
            curBucketMin_ = v;
            curBucketMax_ = v;
        } else {
            if (v < curBucketMin_) curBucketMin_ = v;
            if (v > curBucketMax_) curBucketMax_ = v;
        }
        ++curBucketSamples_;
        if (curBucketSamples_ >= kSamplesPerPeakBucket) {
            const uint32_t idx = peakCount_.load(std::memory_order_relaxed);
            if (idx < kMaxPeakBuckets) {
                peakRing_[idx] = { curBucketMin_, curBucketMax_ };
                peakCount_.store(idx + 1, std::memory_order_release);
            }
            curBucketMin_ = 0.0f;
            curBucketMax_ = 0.0f;
            curBucketSamples_ = 0;
        }
    }
    recordedSamples_.fetch_add(numSamples, std::memory_order_release);
}

void RecorderEngine::TrackCapture::copyPeaks(std::vector<PeakBucket>& out, int64_t& outRecordedSamples) const {
    const uint32_t count = std::min<uint32_t>(peakCount_.load(std::memory_order_acquire), kMaxPeakBuckets);
    out.resize(count);
    for (uint32_t i = 0; i < count; ++i) {
        out[i] = peakRing_[i];
    }
    outRecordedSamples = recordedSamples_.load(std::memory_order_acquire);
}

void RecorderEngine::TrackCapture::run() {
    juce::AudioBuffer<float> temp(ringBuffer_.getNumChannels(), 1024);

    while (!threadShouldExit() || fifo_.getNumReady() > 0) {
        const int ready = fifo_.getNumReady();
        if (ready <= 0) {
            wait(10);
            continue;
        }

        const int toRead = std::min(ready, 1024);
        const auto scope = fifo_.read(toRead);
        const int channels = ringBuffer_.getNumChannels();

        if (scope.blockSize1 > 0) {
            for (int ch = 0; ch < channels; ++ch) {
                temp.copyFrom(ch, 0, ringBuffer_, ch, scope.startIndex1, scope.blockSize1);
            }
        }
        if (scope.blockSize2 > 0) {
            for (int ch = 0; ch < channels; ++ch) {
                temp.copyFrom(ch, scope.blockSize1, ringBuffer_, ch, scope.startIndex2, scope.blockSize2);
            }
        }

        const juce::ScopedLock sl(writerLock_);
        if (writer_) {
            writer_->writeFromAudioSampleBuffer(temp, 0, toRead);
        }
    }
}

RecorderEngine::RecorderEngine() = default;

RecorderEngine::~RecorderEngine() {
    stopAllAudioRecording();
}

bool RecorderEngine::startMultiAudioRecording(const std::vector<TrackRecordRequest>& requests, double sampleRate) {
    stopAllAudioRecording();
    if (requests.empty()) return false;

    const int count = std::min(static_cast<int>(requests.size()), kMaxSimultaneousTracks);
    int started = 0;
    {
        std::lock_guard<std::mutex> lock(capturesMutex_);
        for (int i = 0; i < count; ++i) {
            auto cap = std::make_unique<TrackCapture>();
            if (cap->start(requests[static_cast<size_t>(i)], sampleRate)) {
                rtCaptures_[static_cast<size_t>(started)] = cap.get();
                captures_.push_back(std::move(cap));
                ++started;
            }
        }
    }

    if (started == 0) return false;
    rtCaptureCount_.store(started, std::memory_order_release);
    audioRecording_.store(true, std::memory_order_release);
    return true;
}

std::vector<CompletedAudioTake> RecorderEngine::stopAllAudioRecording() {
    audioRecording_.store(false, std::memory_order_release);
    rtCaptureCount_.store(0, std::memory_order_release);

    // Wait for any in-flight audio callback to finish reading rtCaptures_ before destroying TrackCapture objects
    while (rtActiveCallbacks_.load(std::memory_order_acquire) > 0) {
        std::this_thread::yield();
    }

    std::vector<std::unique_ptr<TrackCapture>> localCaptures;
    {
        std::lock_guard<std::mutex> lock(capturesMutex_);
        localCaptures.swap(captures_);
        rtCaptures_.fill(nullptr);
    }

    std::vector<CompletedAudioTake> results;
    results.reserve(localCaptures.size());
    for (auto& cap : localCaptures) {
        if (cap) {
            results.push_back(cap->stopAndClose());
        }
    }
    return results;
}

bool RecorderEngine::isTrackRecording(const std::string& trackId) const {
    if (!audioRecording_.load(std::memory_order_acquire)) return false;
    std::lock_guard<std::mutex> lock(capturesMutex_);
    for (const auto& cap : captures_) {
        if (cap && cap->isActive() && cap->getTrackId() == trackId) {
            return true;
        }
    }
    return false;
}

bool RecorderEngine::copyLivePeaks(const std::string& trackId,
                                   std::vector<PeakBucket>& out,
                                   int64_t& outRecordedSamples) const {
    out.clear();
    outRecordedSamples = 0;
    if (!audioRecording_.load(std::memory_order_acquire)) return false;
    std::lock_guard<std::mutex> lock(capturesMutex_);
    for (const auto& cap : captures_) {
        if (cap && cap->isActive() && cap->getTrackId() == trackId) {
            cap->copyPeaks(out, outRecordedSamples);
            return true;
        }
    }
    return false;
}

bool RecorderEngine::startAudioRecording(const std::filesystem::path& recordingsDir,
                                         const std::string& fileStem,
                                         double sampleRate,
                                         int numChannels,
                                         int startChannel) {
    TrackRecordRequest req;
    req.trackId = "default";
    req.recordingsDir = recordingsDir;
    req.fileStem = fileStem;
    req.startChannel = startChannel;
    req.numChannels = numChannels;
    return startMultiAudioRecording({ req }, sampleRate);
}

std::filesystem::path RecorderEngine::stopAudioRecording() {
    const auto takes = stopAllAudioRecording();
    return takes.empty() ? std::filesystem::path{} : takes.front().filePath;
}

void RecorderEngine::pushAudioSamples(const float* const* inputChannelData, int numChannels, int numSamples) noexcept {
    if (!audioRecording_.load(std::memory_order_acquire) || numSamples <= 0 || !inputChannelData) return;
    struct ActiveGuard {
        std::atomic<int>& counter;
        explicit ActiveGuard(std::atomic<int>& c) noexcept : counter(c) {
            counter.fetch_add(1, std::memory_order_acq_rel);
        }
        ~ActiveGuard() noexcept {
            counter.fetch_sub(1, std::memory_order_release);
        }
    } guard(rtActiveCallbacks_);

    if (!audioRecording_.load(std::memory_order_acquire)) return;
    const int count = std::min(rtCaptureCount_.load(std::memory_order_acquire), kMaxSimultaneousTracks);
    for (int i = 0; i < count; ++i) {
        if (auto* cap = rtCaptures_[static_cast<size_t>(i)]) {
            cap->pushFromAudioThread(inputChannelData, numChannels, numSamples);
        }
    }
}

void RecorderEngine::mergeMidiOverdub(MidiClip& targetClip,
                                      const juce::MidiBuffer& incomingMidi,
                                      double playheadBeat,
                                      double sampleRate,
                                      double bpm,
                                      double quantizeGridBeats) {
    if (sampleRate <= 0.0 || bpm <= 0.0) return;

    const double beatsPerSample = bpm / (60.0 * sampleRate);
    std::unordered_map<int, double> activeNoteStarts;

    for (const auto metadata : incomingMidi) {
        const auto msg = metadata.getMessage();
        const double absBeat = playheadBeat + static_cast<double>(metadata.samplePosition) * beatsPerSample;
        double relBeat = std::max(0.0, absBeat - targetClip.startBeat);
        if (quantizeGridBeats > 0.0) {
            relBeat = std::round(relBeat / quantizeGridBeats) * quantizeGridBeats;
        }

        if (msg.isNoteOn()) {
            activeNoteStarts[msg.getNoteNumber()] = relBeat;
            MidiNote n;
            n.id = ProjectModel::generateId("n");
            n.pitch = msg.getNoteNumber();
            n.startBeat = relBeat;
            n.lengthBeats = (quantizeGridBeats > 0.0) ? quantizeGridBeats : 0.25;
            n.velocity = msg.getFloatVelocity();
            targetClip.notes.push_back(std::move(n));
        } else if (msg.isNoteOff()) {
            auto it = activeNoteStarts.find(msg.getNoteNumber());
            if (it != activeNoteStarts.end()) {
                const double dur = std::max(0.125, relBeat - it->second);
                for (auto nit = targetClip.notes.rbegin(); nit != targetClip.notes.rend(); ++nit) {
                    if (nit->pitch == msg.getNoteNumber()) {
                        nit->lengthBeats = dur;
                        break;
                    }
                }
                activeNoteStarts.erase(it);
            }
        }
    }
}

} // namespace angeldaw
