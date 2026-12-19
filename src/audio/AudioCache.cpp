#include "AudioCache.h"
#include "native/pitch/VocalNoteAnalyzer.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace angeldaw {

AudioClipCache::AudioClipCache() {
    formatManager_.registerBasicFormats();
}

void AudioClipCache::setProjectFolder(const std::filesystem::path& folder) {
    std::lock_guard<std::mutex> lock(mutex_);
    projectFolder_ = folder;
}

std::filesystem::path AudioClipCache::getProjectFolder() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return projectFolder_;
}

void AudioClipCache::registerBuffer(const std::string& pathKey,
                                    std::shared_ptr<const juce::AudioBuffer<float>> buffer,
                                    double sampleRate) {
    std::lock_guard<std::mutex> lock(mutex_);
    rawCache_[pathKey] = { std::move(buffer), sampleRate };
    warpedCache_.clear();
}

void AudioClipCache::invalidatePath(const std::string& relativeOrAbsPath) {
    std::lock_guard<std::mutex> lock(mutex_);
    rawCache_.erase(relativeOrAbsPath);
    warpedCache_.clear();
}

void AudioClipCache::clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    rawCache_.clear();
    warpedCache_.clear();
}

std::shared_ptr<const juce::AudioBuffer<float>> AudioClipCache::generateDemoBufferIfKnown(
    const std::string& path, double sampleRate) {

    const bool isMelody = path.find("Melody_Chop_140_Cmin") != std::string::npos;
    const bool isVocal = path.find("Verse_Take_1") != std::string::npos;
    if (!isMelody && !isVocal) return nullptr;

    const double bpm = 140.0;
    const int bars = isMelody ? 8 : 9;
    const double durationSec = (bars * 4.0 * 60.0) / bpm;
    const int numSamples = static_cast<int>(durationSec * sampleRate);
    auto buf = std::make_shared<juce::AudioBuffer<float>>(2, numSamples);

    // C minor pentatonic / natural minor arp & vocal pad so demo plays cleanly
    const float melodyFreqs[4] = { 261.63f, 311.13f, 392.00f, 466.16f }; // C4 Eb4 G4 Bb4
    const double samplesPerBeat = (sampleRate * 60.0) / bpm;

    for (int i = 0; i < numSamples; ++i) {
        const double t = static_cast<double>(i) / sampleRate;
        const double beat = static_cast<double>(i) / samplesPerBeat;
        const int step = static_cast<int>(beat * 2.0) % 4;
        const double stepPhase = std::fmod(beat * 2.0, 1.0);
        const float env = static_cast<float>(std::exp(-stepPhase * 3.5) * std::min(1.0, stepPhase * 35.0));

        float l = 0.0f, r = 0.0f;
        if (isMelody) {
            const float f = melodyFreqs[step];
            const float s1 = std::sin(2.0f * juce::MathConstants<float>::pi * f * static_cast<float>(t));
            const float s2 = 0.35f * std::sin(2.0f * juce::MathConstants<float>::pi * (f * 2.0f) * static_cast<float>(t));
            l = (s1 + s2) * env * 0.22f;
            r = (s1 * 0.92f + s2) * env * 0.22f;
        } else {
            // Soft formant-like pad on C3/G3
            const float f = (static_cast<int>(beat / 4.0) % 2 == 0) ? 130.81f : 196.00f;
            const float breath = 0.5f + 0.5f * std::sin(2.0f * juce::MathConstants<float>::pi * 0.5f * static_cast<float>(t));
            const float s = std::sin(2.0f * juce::MathConstants<float>::pi * f * static_cast<float>(t));
            l = s * breath * 0.10f;
            r = s * breath * 0.10f;
        }
        buf->setSample(0, i, l);
        buf->setSample(1, i, r);
    }

    return buf;
}

std::shared_ptr<const juce::AudioBuffer<float>> AudioClipCache::getRawBuffer(
    const std::string& relativeOrAbsPath,
    double& outSampleRate) {

    if (relativeOrAbsPath.empty()) return nullptr;

    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = rawCache_.find(relativeOrAbsPath);
        if (it != rawCache_.end()) {
            outSampleRate = it->second.sampleRate;
            return it->second.buffer;
        }
    }

    juce::File file(relativeOrAbsPath);
    if (!file.existsAsFile()) {
        std::filesystem::path folder;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            folder = projectFolder_;
        }
        if (!folder.empty()) {
            std::string norm = relativeOrAbsPath;
            std::replace(norm.begin(), norm.end(), '\\', '/');
            const auto resolved = (folder / std::filesystem::path(norm)).lexically_normal();
            file = juce::File(resolved.string());
        }
    }

    std::shared_ptr<const juce::AudioBuffer<float>> loaded;
    double sr = 44100.0;

    if (file.existsAsFile()) {
        // Read the entire file into RAM first so FUSE/cloud mounts (e.g. ExpanDrive / Google Drive)
        // cannot produce partial/short reads that misalign 24-bit/32-bit sample frames into static.
        std::unique_ptr<juce::AudioFormatReader> reader;
        juce::MemoryBlock fileBytes;
        const int64_t fileSize = file.getSize();
        if (fileSize > 0 && fileSize <= 256 * 1024 * 1024 && file.loadFileAsData(fileBytes) && fileBytes.getSize() > 0) {
            auto memStream = std::make_unique<juce::MemoryInputStream>(fileBytes.getData(), fileBytes.getSize(), true);
            reader.reset(formatManager_.createReaderFor(std::move(memStream)));
        }
        if (!reader) {
            reader.reset(formatManager_.createReaderFor(file));
        }

        if (reader && reader->lengthInSamples > 0) {
            const int numSamples = static_cast<int>(std::min<int64_t>(reader->lengthInSamples, 44100 * 600));
            const int ch = std::clamp(static_cast<int>(reader->numChannels), 1, 2);
            auto buf = std::make_shared<juce::AudioBuffer<float>>(2, numSamples);
            buf->clear();

            // Read in bounded 65536-sample chunks for codec stability
            constexpr int kChunkSize = 65536;
            int offset = 0;
            while (offset < numSamples) {
                const int n = std::min(kChunkSize, numSamples - offset);
                if (!reader->read(buf.get(), offset, n, offset, true, ch > 1)) {
                    break;
                }
                offset += n;
            }
            if (ch == 1) {
                buf->copyFrom(1, 0, *buf, 0, 0, numSamples);
            }
            for (int c = 0; c < buf->getNumChannels(); ++c) {
                float* ptr = buf->getWritePointer(c);
                for (int i = 0; i < numSamples; ++i) {
                    if (!std::isfinite(ptr[i])) ptr[i] = 0.0f;
                }
            }
            sr = reader->sampleRate;
            loaded = std::move(buf);
        }
    }

    if (!loaded) {
        loaded = generateDemoBufferIfKnown(relativeOrAbsPath, 44100.0);
        sr = 44100.0;
    }

    if (loaded) {
        std::lock_guard<std::mutex> lock(mutex_);
        rawCache_[relativeOrAbsPath] = { loaded, sr };
    }
    outSampleRate = sr;
    return loaded;
}

namespace {
inline void hashMix(uint64_t& h, uint64_t v) noexcept {
    h ^= v;
    h *= 1099511628211ULL;
}

inline uint64_t doubleBits(double d) noexcept {
    uint64_t bits = 0;
    std::memcpy(&bits, &d, sizeof(bits));
    return bits;
}

inline uint64_t floatBits(float f) noexcept {
    uint32_t bits = 0;
    std::memcpy(&bits, &f, sizeof(bits));
    return static_cast<uint64_t>(bits);
}

uint64_t hashWarpMarkers(const std::vector<WarpMarker>& markers) noexcept {
    uint64_t h = 14695981039346656037ULL;
    hashMix(h, static_cast<uint64_t>(markers.size()));
    for (const auto& m : markers) {
        hashMix(h, static_cast<uint64_t>(m.sourceSample));
        hashMix(h, doubleBits(m.beatPosition));
        hashMix(h, m.isAutoDetected ? 1ULL : 0ULL);
    }
    return h;
}

uint64_t hashSegments(const AudioClip& clip) noexcept {
    uint64_t h = 14695981039346656037ULL;
    hashMix(h, static_cast<uint64_t>(clip.segments.size()));
    if (!clip.segments.empty()) {
        hashMix(h, doubleBits(clip.lengthBeats));
    }
    for (const auto& s : clip.segments) {
        hashMix(h, doubleBits(s.startBeat));
        hashMix(h, doubleBits(s.lengthBeats));
        hashMix(h, doubleBits(s.sourceOffsetBeats));
        hashMix(h, s.reversed ? 1ULL : 0ULL);
        hashMix(h, s.muted ? 1ULL : 0ULL);
        hashMix(h, floatBits(s.gainDb));
        hashMix(h, static_cast<uint64_t>(static_cast<int64_t>(s.pitchSemitones)));
    }
    return h;
}
} // namespace

void AudioClipCache::invalidateTunedCache() {
    std::lock_guard<std::mutex> lock(mutex_);
    warpedCache_.clear();
}

std::shared_ptr<const juce::AudioBuffer<float>> AudioClipCache::getWarpedBufferForClip(
    const AudioClip& clip,
    double projectBpm,
    double targetSampleRate) {

    double srcSr = 44100.0;
    auto raw = getRawBuffer(clip.relativeFilePath, srcSr);
    if (!raw) return nullptr;

    const double effBpm = clip.warped ? projectBpm : clip.sourceBpm;
    const int effPitch = clip.pitchSemitones;
    const uint64_t wmHash = hashWarpMarkers(clip.warpMarkers);
    const uint64_t segHash = hashSegments(clip);
    const bool hasTuning = clip.tuning.enabled && !clip.tuning.blobs.empty();
    uint64_t tuneHash = 0;
    if (hasTuning) {
        tuneHash = 14695981039346656037ULL;
        auto mix = [&](uint64_t v) { tuneHash ^= v; tuneHash *= 1099511628211ULL; };
        mix(static_cast<uint64_t>(std::llround(clip.tuning.globalPitchCenter * 10.0f)));
        mix(static_cast<uint64_t>(std::llround(clip.tuning.globalPitchDrift * 10.0f)));
        for (const auto& b : clip.tuning.blobs) {
            mix(static_cast<uint64_t>(b.startSample));
            mix(static_cast<uint64_t>(b.endSample));
            mix(static_cast<uint64_t>(std::llround(b.editedMidiPitch * 100.0f)));
            mix(static_cast<uint64_t>(std::llround(b.pitchDriftAmount * 100.0f)));
            mix(static_cast<uint64_t>(std::llround(b.vibratoDepth * 100.0f)));
            mix(static_cast<uint64_t>(std::llround(b.formantShiftSt * 10.0f)));
            mix(static_cast<uint64_t>(std::llround(b.gainDb * 10.0f)));
        }
    }

    const std::string key = clip.relativeFilePath
        + "|" + std::to_string(clip.warped ? 1 : 0)
        + "|" + std::to_string(static_cast<int>(std::round(effBpm * 10.0)))
        + "|t" + std::to_string(tuneHash)
        + "|" + std::to_string(static_cast<int>(std::round(clip.sourceBpm * 10.0)))
        + "|" + std::to_string(effPitch)
        + "|" + std::to_string(static_cast<int>(clip.warpMode))
        + "|" + std::to_string(clip.reversed ? 1 : 0)
        + "|" + std::to_string(static_cast<int>(std::round(targetSampleRate)))
        + "|wm=" + std::to_string(wmHash)
        + "|seg=" + std::to_string(segHash);

    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = warpedCache_.find(key);
        if (it != warpedCache_.end()) return it->second;
    }

    if (hasTuning) {
        raw = std::make_shared<juce::AudioBuffer<float>>(VocalNoteAnalyzer::renderTunedClip(
            *raw, srcSr, clip.tuning.blobs,
            clip.tuning.globalPitchCenter * 0.01f,
            clip.tuning.globalPitchDrift * 0.01f));
    }

    const bool hasManualWarpMarkers = clip.warped && std::any_of(
        clip.warpMarkers.begin(), clip.warpMarkers.end(),
        [](const WarpMarker& m) { return !m.isAutoDetected; });

    std::shared_ptr<juce::AudioBuffer<float>> baseBuf;
    const bool needsResample = std::abs(srcSr - targetSampleRate) >= 1.0;
    const bool needsTempoChange = clip.warped && std::abs(effBpm - clip.sourceBpm) >= 0.05;
    const bool needsWarpOrPitch = hasManualWarpMarkers || needsTempoChange || effPitch != 0 || needsResample;
    if (!needsWarpOrPitch) {
        if (!clip.reversed && clip.segments.empty()) {
            std::lock_guard<std::mutex> lock(mutex_);
            warpedCache_[key] = raw;
            return raw;
        }
        baseBuf = std::make_shared<juce::AudioBuffer<float>>(*raw);
    } else {
        WarpEngine warp;
        warp.prepare(targetSampleRate, 2, 1024);
        baseBuf = std::make_shared<juce::AudioBuffer<float>>(2, 1);
        warp.processOffline(*raw, *baseBuf, srcSr, targetSampleRate,
                            clip.sourceBpm, effBpm, effPitch, clip.warpMode,
                            clip.warped ? clip.warpMarkers : std::vector<WarpMarker>{});
    }

    std::shared_ptr<juce::AudioBuffer<float>> resultBuf;

    if (clip.segments.empty()) {
        resultBuf = std::move(baseBuf);
        if (clip.reversed && resultBuf && resultBuf->getNumSamples() > 1) {
            const int n = resultBuf->getNumSamples();
            for (int ch = 0; ch < resultBuf->getNumChannels(); ++ch) {
                float* ptr = resultBuf->getWritePointer(ch);
                std::reverse(ptr, ptr + n);
            }
        }
    } else {
        const double safeBpm = std::max(20.0, effBpm);
        const double samplesPerBeat = (targetSampleRate * 60.0) / safeBpm;
        double maxEndBeat = std::max(0.25, clip.lengthBeats);
        for (const auto& s : clip.segments) {
            maxEndBeat = std::max(maxEndBeat, s.startBeat + s.lengthBeats);
        }

        const int totalOutSamples = std::max(1, static_cast<int>(std::round(maxEndBeat * samplesPerBeat)));
        const int numCh = std::max(1, baseBuf->getNumChannels());
        const int baseLen = baseBuf->getNumSamples();
        resultBuf = std::make_shared<juce::AudioBuffer<float>>(numCh, totalOutSamples);
        resultBuf->clear();

        // 4 ms equal-power micro-crossfade at segment boundaries to prevent clicks
        const int xfadeSamples = std::clamp(static_cast<int>(std::round(targetSampleRate * 0.004)), 16, 512);

        for (const auto& seg : clip.segments) {
            if (seg.muted || seg.lengthBeats <= 1e-4 || baseLen <= 0) continue;

            const int dstStart = std::max(0, static_cast<int>(std::round(seg.startBeat * samplesPerBeat)));
            const int segLen = std::max(1, static_cast<int>(std::round(seg.lengthBeats * samplesPerBeat)));
            if (dstStart >= totalOutSamples) continue;

            int64_t srcStart = static_cast<int64_t>(std::round(seg.sourceOffsetBeats * samplesPerBeat));
            if (srcStart < 0) srcStart = 0;

            juce::AudioBuffer<float> segBuf(numCh, segLen);
            segBuf.clear();
            for (int i = 0; i < segLen; ++i) {
                int64_t sIdx = srcStart + i;
                if (clip.looped && baseLen > 0) {
                    sIdx %= baseLen;
                }
                if (sIdx >= 0 && sIdx < baseLen) {
                    for (int ch = 0; ch < numCh; ++ch) {
                        segBuf.setSample(ch, i, baseBuf->getSample(ch, static_cast<int>(sIdx)));
                    }
                }
            }

            if (seg.pitchSemitones != 0) {
                WarpEngine segWarp;
                segWarp.prepare(targetSampleRate, numCh, 1024);
                juce::AudioBuffer<float> pitched(numCh, segLen);
                segWarp.processOffline(segBuf, pitched, targetSampleRate, targetSampleRate,
                                       safeBpm, safeBpm, seg.pitchSemitones, clip.warpMode);
                const int copyLen = std::min(segLen, pitched.getNumSamples());
                for (int ch = 0; ch < numCh; ++ch) {
                    segBuf.copyFrom(ch, 0, pitched, ch, 0, copyLen);
                }
            }

            const bool effectiveRev = (seg.reversed != clip.reversed);
            if (effectiveRev && segLen > 1) {
                for (int ch = 0; ch < numCh; ++ch) {
                    float* ptr = segBuf.getWritePointer(ch);
                    std::reverse(ptr, ptr + segLen);
                }
            }

            const float segGain = std::pow(10.0f, seg.gainDb / 20.0f);
            const int fade = std::min(xfadeSamples, segLen / 4);
            const int writeLen = std::min(segLen, totalOutSamples - dstStart);

            for (int i = 0; i < writeLen; ++i) {
                float env = 1.0f;
                if (fade > 0 && i < fade) {
                    env = static_cast<float>(std::sin((static_cast<double>(i) / static_cast<double>(fade)) * juce::MathConstants<double>::halfPi));
                } else if (fade > 0 && i >= segLen - fade) {
                    const int rem = segLen - 1 - i;
                    env = static_cast<float>(std::sin((static_cast<double>(rem) / static_cast<double>(fade)) * juce::MathConstants<double>::halfPi));
                }
                const float g = segGain * env;
                for (int ch = 0; ch < numCh; ++ch) {
                    resultBuf->addSample(ch, dstStart + i, segBuf.getSample(ch, i) * g);
                }
            }
        }
    }

    {
        std::lock_guard<std::mutex> lock(mutex_);
        warpedCache_[key] = resultBuf;
    }
    return resultBuf;
}

} // namespace angeldaw
