#include "MultiSamplerDevice.h"
#include "../../../ui/theme/AngelDawLookAndFeel.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

namespace {
constexpr float kSyncBeats[] = {
    4.0f,   // 1/1
    2.0f,   // 1/2
    1.0f,   // 1/4
    1.5f,   // 1/4.
    0.5f,   // 1/8
    0.75f,  // 1/8.
    0.25f,  // 1/16
    0.125f  // 1/32
};

inline bool isSupportedAudioFile(const juce::File& f) {
    const auto ext = f.getFileExtension().toLowerCase();
    return ext == ".wav" || ext == ".aif" || ext == ".aiff"
        || ext == ".flac" || ext == ".ogg" || ext == ".mp3";
}
} // namespace

MultiSamplerDevice::MultiSamplerDevice()
    : NativeDeviceBase(createParameterLayout(), false, false),
      aliveFlag_(std::make_shared<std::atomic<bool>>(true)) {
    zoneSnapshots_[0].reserve(kMaxZones);
    zoneSnapshots_[1].reserve(kMaxZones);
    zones_.reserve(kMaxZones);
}

MultiSamplerDevice::~MultiSamplerDevice() {
    if (aliveFlag_) {
        aliveFlag_->store(false, std::memory_order_release);
    }
}

juce::Colour MultiSamplerDevice::getAccentColour() const {
    return Palette::accentTeal;
}

juce::AudioProcessorValueTreeState::ParameterLayout MultiSamplerDevice::createParameterLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        "rr_mode", "Round-Robin",
        juce::StringArray{ "Off", "Sequential", "Random" }, 0));
    layout.add(std::make_unique<juce::AudioParameterBool>(
        "mono_legato", "Mono / Legato", false));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        "glide_ms", "Glide",
        juce::NormalisableRange<float>(0.0f, 500.0f, 0.5f, 0.45f), 0.0f));
    layout.add(std::make_unique<juce::AudioParameterInt>(
        "max_poly", "Polyphony", 1, SamplerVoiceCore::kMaxVoices, 16));
    layout.add(std::make_unique<juce::AudioParameterInt>(
        "transpose", "Transpose", -24, 24, 0));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        "detune", "Detune",
        juce::NormalisableRange<float>(-100.0f, 100.0f, 0.5f), 0.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        "gain", "Gain",
        juce::NormalisableRange<float>(-24.0f, 12.0f, 0.1f), 0.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        "pan", "Pan",
        juce::NormalisableRange<float>(-1.0f, 1.0f, 0.01f), 0.0f));

    // Amp ADSR
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        "amp_attack", "Amp Attack",
        juce::NormalisableRange<float>(0.5f, 5000.0f, 0.1f, 0.3f), 2.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        "amp_decay", "Amp Decay",
        juce::NormalisableRange<float>(5.0f, 5000.0f, 0.1f, 0.3f), 180.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        "amp_sustain", "Amp Sustain",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.005f), 1.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        "amp_release", "Amp Release",
        juce::NormalisableRange<float>(5.0f, 5000.0f, 0.1f, 0.3f), 60.0f));

    // Filter & Filter ADSR
    layout.add(std::make_unique<juce::AudioParameterBool>(
        "filter_enabled", "Filter", true));
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        "filter_type", "Filter Type",
        juce::StringArray{ "LP 12", "LP 24", "HP 12", "HP 24", "BP 12", "Notch" }, 1));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        "filter_cutoff", "Cutoff",
        juce::NormalisableRange<float>(20.0f, 20000.0f, 1.0f, 0.25f), 18000.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        "filter_res", "Resonance",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.005f), 0.15f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        "filter_drive", "Drive",
        juce::NormalisableRange<float>(0.0f, 24.0f, 0.1f), 0.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        "filter_keytrack", "Keytrack",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.0f));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        "filt_attack", "Filt Attack",
        juce::NormalisableRange<float>(0.5f, 5000.0f, 0.1f, 0.3f), 5.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        "filt_decay", "Filt Decay",
        juce::NormalisableRange<float>(5.0f, 5000.0f, 0.1f, 0.3f), 250.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        "filt_sustain", "Filt Sustain",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.005f), 0.5f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        "filt_release", "Filt Release",
        juce::NormalisableRange<float>(5.0f, 5000.0f, 0.1f, 0.3f), 150.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        "filt_env_amt", "Filt Env Amt",
        juce::NormalisableRange<float>(-1.0f, 1.0f, 0.01f), 0.0f));

    // LFO & Velocity
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        "lfo_shape", "LFO Shape",
        juce::StringArray{ "Sine", "Triangle", "Saw", "Square", "S&H" }, 0));
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        "lfo_target", "LFO Target",
        juce::StringArray{ "None", "Pitch", "Filter", "Volume", "Pan" }, 0));
    layout.add(std::make_unique<juce::AudioParameterBool>(
        "lfo_sync", "LFO Sync", false));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        "lfo_rate_hz", "LFO Rate",
        juce::NormalisableRange<float>(0.05f, 20.0f, 0.01f, 0.4f), 2.0f));
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        "lfo_rate_sync", "LFO Sync Rate",
        juce::StringArray{ "1/1", "1/2", "1/4", "1/4.", "1/8", "1/8.", "1/16", "1/32" }, 4));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        "lfo_depth", "LFO Depth",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.005f), 0.0f));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        "vel_to_vol", "Vel -> Vol",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.8f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        "vel_to_filter", "Vel -> Filter",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.0f));

    return layout;
}

void MultiSamplerDevice::prepareNative(double sampleRate, int /*maxBlockSize*/) {
    lastSampleRate_ = std::max(8000.0, sampleRate);
    voiceCore_.prepare(lastSampleRate_);
}

void MultiSamplerDevice::resetNative() {
    voiceCore_.reset();
    rrCounters_.fill(0);
    lastTriggeredZoneId_.store(-1, std::memory_order_relaxed);
}

void MultiSamplerDevice::publishZonesLocked() {
    const int cur = activeZoneSnap_.load(std::memory_order_acquire);
    const int next = 1 - cur;
    zoneSnapshots_[static_cast<size_t>(next)] = zones_;
    activeZoneSnap_.store(next, std::memory_order_release);
    zoneCount_.store(static_cast<int>(zones_.size()), std::memory_order_relaxed);
}

void MultiSamplerDevice::addSampleFiles(const std::vector<juce::File>& files, int dropKey, int dropVel) {
    std::vector<std::pair<int, juce::File>> toLoad;
    bool wasEmpty = false;

    {
        std::lock_guard<std::mutex> lock(zoneEditMutex_);
        wasEmpty = zones_.empty();

        for (const auto& file : files) {
            if (static_cast<int>(zones_.size()) >= kMaxZones) break;
            if (!file.existsAsFile() || !isSupportedAudioFile(file)) continue;

            SampleZone z;
            z.id = nextZoneId_++;
            z.filePath = file.getFullPathName().toStdString();
            z.displayName = file.getFileNameWithoutExtension().toStdString();

            const int parsedRoot = SampleAsset::parseMidiNoteFromFilename(file.getFileName().toStdString());
            if (dropKey >= 0) {
                z.rootKey = std::clamp(dropKey, 0, 127);
                z.lowKey = z.rootKey;
                z.highKey = z.rootKey;
            } else {
                z.rootKey = std::clamp(parsedRoot, 0, 127);
                z.lowKey = 0;
                z.highKey = 127;
            }

            if (dropVel >= 1) {
                const int v = std::clamp(dropVel, 1, 127);
                z.lowVel = std::max(1, v - 16);
                z.highVel = std::min(127, v + 16);
            }

            zones_.push_back(z);
            toLoad.emplace_back(z.id, file);
        }

        if (!toLoad.empty()) {
            if (dropKey < 0 && toLoad.size() > 1 && wasEmpty) {
                // Auto-map by pitch when dropping/importing a multi-sample set onto an empty instrument
                std::sort(zones_.begin(), zones_.end(),
                          [](const SampleZone& a, const SampleZone& b) { return a.rootKey < b.rootKey; });
                const size_t n = zones_.size();
                for (size_t i = 0; i < n; ++i) {
                    if (i == 0) zones_[i].lowKey = 0;
                    if (i + 1 == n) {
                        zones_[i].highKey = 127;
                    } else if (zones_[i].rootKey != zones_[i + 1].rootKey) {
                        const int mid = (zones_[i].rootKey + zones_[i + 1].rootKey) / 2;
                        zones_[i].highKey = mid;
                        zones_[i + 1].lowKey = std::min(127, mid + 1);
                    } else {
                        zones_[i + 1].lowKey = zones_[i].lowKey;
                    }
                }
            }
            publishZonesLocked();
        }
    }

    if (onZonesChanged) {
        onZonesChanged();
    }

    auto alive = aliveFlag_;
    for (const auto& [zoneId, file] : toLoad) {
        SampleAssetLoader::getInstance().loadAsync(
            file,
            file.getFullPathName().toStdString(),
            [this, alive, zoneId](std::shared_ptr<const SampleAsset> loadedAsset) {
                if (!alive || !alive->load(std::memory_order_acquire) || !loadedAsset) return;
                juce::MessageManager::callAsync([this, alive, zoneId, loadedAsset]() {
                    if (!alive || !alive->load(std::memory_order_acquire)) return;
                    {
                        std::lock_guard<std::mutex> lock(zoneEditMutex_);
                        for (auto& z : zones_) {
                            if (z.id == zoneId) {
                                z.asset = loadedAsset;
                                break;
                            }
                        }
                        publishZonesLocked();
                    }
                    if (onZonesChanged) {
                        onZonesChanged();
                    }
                });
            });
    }
}

void MultiSamplerDevice::autoMapByPitch() {
    {
        std::lock_guard<std::mutex> lock(zoneEditMutex_);
        if (zones_.empty()) return;

        for (auto& z : zones_) {
            if (z.asset && z.asset->rootKeyMidi >= 0 && z.asset->rootKeyMidi <= 127) {
                z.rootKey = z.asset->rootKeyMidi;
            } else {
                z.rootKey = std::clamp(SampleAsset::parseMidiNoteFromFilename(z.displayName), 0, 127);
            }
        }

        std::sort(zones_.begin(), zones_.end(), [](const SampleZone& a, const SampleZone& b) {
            if (a.rootKey != b.rootKey) return a.rootKey < b.rootKey;
            return a.id < b.id;
        });

        const size_t n = zones_.size();
        size_t i = 0;
        while (i < n) {
            size_t groupEnd = i + 1;
            while (groupEnd < n && zones_[groupEnd].rootKey == zones_[i].rootKey) {
                ++groupEnd;
            }
            const int low = (i == 0) ? 0 : std::clamp((zones_[i - 1].rootKey + zones_[i].rootKey) / 2 + 1, 0, 127);
            const int high = (groupEnd >= n) ? 127 : std::clamp((zones_[i].rootKey + zones_[groupEnd].rootKey) / 2, low, 127);
            for (size_t j = i; j < groupEnd; ++j) {
                zones_[j].lowKey = low;
                zones_[j].highKey = high;
            }
            i = groupEnd;
        }
        publishZonesLocked();
    }
    if (onZonesChanged) onZonesChanged();
}

void MultiSamplerDevice::autoMapChromatically(int startMidi) {
    {
        std::lock_guard<std::mutex> lock(zoneEditMutex_);
        if (zones_.empty()) return;
        const int base = std::clamp(startMidi, 0, 127);
        for (size_t i = 0; i < zones_.size(); ++i) {
            const int key = std::clamp(base + static_cast<int>(i), 0, 127);
            zones_[i].lowKey = key;
            zones_[i].highKey = key;
            zones_[i].rootKey = key;
        }
        publishZonesLocked();
    }
    if (onZonesChanged) onZonesChanged();
}

void MultiSamplerDevice::autoMapVelocityLayers() {
    {
        std::lock_guard<std::mutex> lock(zoneEditMutex_);
        const int n = static_cast<int>(zones_.size());
        if (n == 0) return;

        // Check if zones share any key ranges; if all have distinct keys, stack across 0..127
        bool anySharedKeyRange = false;
        for (int i = 0; i < n && !anySharedKeyRange; ++i) {
            for (int j = i + 1; j < n; ++j) {
                if (zones_[static_cast<size_t>(i)].lowKey == zones_[static_cast<size_t>(j)].lowKey &&
                    zones_[static_cast<size_t>(i)].highKey == zones_[static_cast<size_t>(j)].highKey) {
                    anySharedKeyRange = true;
                    break;
                }
            }
        }

        if (!anySharedKeyRange) {
            for (int i = 0; i < n; ++i) {
                auto& z = zones_[static_cast<size_t>(i)];
                z.lowKey = 0;
                z.highKey = 127;
                z.lowVel = 1 + (i * 127) / n;
                z.highVel = (i + 1 == n) ? 127 : ((i + 1) * 127) / n;
            }
        } else {
            // Split velocity per matching (lowKey, highKey) group
            std::vector<bool> visited(static_cast<size_t>(n), false);
            for (int i = 0; i < n; ++i) {
                if (visited[static_cast<size_t>(i)]) continue;
                std::vector<int> group;
                for (int j = i; j < n; ++j) {
                    if (!visited[static_cast<size_t>(j)] &&
                        zones_[static_cast<size_t>(j)].lowKey == zones_[static_cast<size_t>(i)].lowKey &&
                        zones_[static_cast<size_t>(j)].highKey == zones_[static_cast<size_t>(i)].highKey) {
                        visited[static_cast<size_t>(j)] = true;
                        group.push_back(j);
                    }
                }
                const int gCount = static_cast<int>(group.size());
                for (int k = 0; k < gCount; ++k) {
                    auto& z = zones_[static_cast<size_t>(group[static_cast<size_t>(k)])];
                    z.lowVel = 1 + (k * 127) / gCount;
                    z.highVel = (k + 1 == gCount) ? 127 : ((k + 1) * 127) / gCount;
                }
            }
        }
        publishZonesLocked();
    }
    if (onZonesChanged) onZonesChanged();
}

std::vector<MultiSamplerDevice::SampleZone> MultiSamplerDevice::getZonesSnapshot() const {
    std::lock_guard<std::mutex> lock(zoneEditMutex_);
    return zones_;
}

void MultiSamplerDevice::updateZone(int zoneId, const SampleZone& updated) {
    {
        std::lock_guard<std::mutex> lock(zoneEditMutex_);
        for (auto& z : zones_) {
            if (z.id == zoneId) {
                const auto keptAsset = z.asset;
                const auto keptPath = z.filePath;
                const auto keptName = z.displayName;
                z = updated;
                z.id = zoneId;
                if (!z.asset) z.asset = keptAsset;
                if (z.filePath.empty()) z.filePath = keptPath;
                if (z.displayName.empty()) z.displayName = keptName;

                z.lowKey = std::clamp(z.lowKey, 0, 127);
                z.highKey = std::clamp(std::max(z.lowKey, z.highKey), 0, 127);
                z.rootKey = std::clamp(z.rootKey, 0, 127);
                z.lowVel = std::clamp(z.lowVel, 1, 127);
                z.highVel = std::clamp(std::max(z.lowVel, z.highVel), 1, 127);
                z.rrGroup = std::clamp(z.rrGroup, 1, 8);
                z.gainDb = std::clamp(z.gainDb, -24.0f, 12.0f);
                z.pan = std::clamp(z.pan, -1.0f, 1.0f);
                z.transposeSt = std::clamp(z.transposeSt, -48, 48);
                z.detuneCt = std::clamp(z.detuneCt, -100.0f, 100.0f);
                z.startNorm = std::clamp(z.startNorm, 0.0f, 0.99f);
                z.endNorm = std::clamp(z.endNorm, z.startNorm + 0.01f, 1.0f);
                z.loopStartNorm = std::clamp(z.loopStartNorm, 0.0f, 0.99f);
                z.loopEndNorm = std::clamp(z.loopEndNorm, z.loopStartNorm + 0.01f, 1.0f);
                break;
            }
        }
        publishZonesLocked();
    }
    if (onZonesChanged) onZonesChanged();
}

void MultiSamplerDevice::removeZone(int zoneId) {
    {
        std::lock_guard<std::mutex> lock(zoneEditMutex_);
        zones_.erase(
            std::remove_if(zones_.begin(), zones_.end(),
                           [zoneId](const SampleZone& z) { return z.id == zoneId; }),
            zones_.end());
        publishZonesLocked();
    }
    if (onZonesChanged) onZonesChanged();
}

int MultiSamplerDevice::addZone(SampleZone zone) {
    int assignedId = 0;
    {
        std::lock_guard<std::mutex> lock(zoneEditMutex_);
        if (static_cast<int>(zones_.size()) >= kMaxZones) return -1;
        if (zone.id <= 0) zone.id = nextZoneId_++;
        else nextZoneId_ = std::max(nextZoneId_, zone.id + 1);
        assignedId = zone.id;
        zones_.push_back(std::move(zone));
        publishZonesLocked();
    }
    if (onZonesChanged) onZonesChanged();
    return assignedId;
}

void MultiSamplerDevice::clearZones() {
    {
        std::lock_guard<std::mutex> lock(zoneEditMutex_);
        zones_.clear();
        publishZonesLocked();
    }
    if (onZonesChanged) onZonesChanged();
}

void MultiSamplerDevice::triggerPreviewNote(int midiNote, int vel127) noexcept {
    pendingPreviewVel_.store(std::clamp(vel127, 1, 127), std::memory_order_relaxed);
    pendingPreviewNoteOn_.store(std::clamp(midiNote, 0, 127), std::memory_order_release);
}

void MultiSamplerDevice::stopPreviewNote(int midiNote) noexcept {
    pendingPreviewNoteOff_.store(std::clamp(midiNote, 0, 127), std::memory_order_release);
}

SamplerVoiceParams MultiSamplerDevice::buildBaseVoiceParams() const noexcept {
    SamplerVoiceParams p;
    p.rootKeyMidi = 60; // Zone-relative pitch is passed via finePitchSemitones in noteOn
    p.transposeSemitones = static_cast<int>(std::lround(getParamValue("transpose", 0.0f)));
    p.detuneCents = getParamValue("detune", 0.0f);

    p.monoLegato = getParamValue("mono_legato", 0.0f) >= 0.5f;
    p.glideMs = getParamValue("glide_ms", 0.0f);
    p.maxPolyphony = std::clamp(static_cast<int>(std::lround(getParamValue("max_poly", 16.0f))), 1, SamplerVoiceCore::kMaxVoices);

    p.gainLinear = std::pow(10.0f, getParamValue("gain", 0.0f) / 20.0f);
    p.pan = getParamValue("pan", 0.0f);

    p.ampAttackMs = getParamValue("amp_attack", 2.0f);
    p.ampDecayMs = getParamValue("amp_decay", 180.0f);
    p.ampSustain = getParamValue("amp_sustain", 1.0f);
    p.ampReleaseMs = getParamValue("amp_release", 60.0f);

    p.filterEnabled = getParamValue("filter_enabled", 1.0f) >= 0.5f;
    p.filterType = static_cast<SamplerVoiceParams::FilterType>(
        std::clamp(static_cast<int>(std::lround(getParamValue("filter_type", 1.0f))), 0, 5));
    p.filterCutoffHz = getParamValue("filter_cutoff", 18000.0f);
    p.filterRes = getParamValue("filter_res", 0.15f);
    p.filterDriveDb = getParamValue("filter_drive", 0.0f);
    p.filterKeyTrack = getParamValue("filter_keytrack", 0.0f);

    p.filtAttackMs = getParamValue("filt_attack", 5.0f);
    p.filtDecayMs = getParamValue("filt_decay", 250.0f);
    p.filtSustain = getParamValue("filt_sustain", 0.5f);
    p.filtReleaseMs = getParamValue("filt_release", 150.0f);
    p.filtEnvAmt = getParamValue("filt_env_amt", 0.0f);

    p.lfoShape = static_cast<SamplerVoiceParams::LfoShape>(
        std::clamp(static_cast<int>(std::lround(getParamValue("lfo_shape", 0.0f))), 0, 4));
    p.lfoTarget = static_cast<SamplerVoiceParams::LfoTarget>(
        std::clamp(static_cast<int>(std::lround(getParamValue("lfo_target", 0.0f))), 0, 4));
    p.lfoSync = getParamValue("lfo_sync", 0.0f) >= 0.5f;
    p.lfoRateHz = getParamValue("lfo_rate_hz", 2.0f);
    const int syncIdx = std::clamp(static_cast<int>(std::lround(getParamValue("lfo_rate_sync", 4.0f))), 0, 7);
    p.lfoBeats = kSyncBeats[syncIdx];
    p.lfoDepth = getParamValue("lfo_depth", 0.0f);

    p.velToVol = getParamValue("vel_to_vol", 0.8f);
    p.velToFilter = getParamValue("vel_to_filter", 0.0f);

    return p;
}

void MultiSamplerDevice::triggerZoneNoteOn(const SampleZone& zone,
                                           int midiNote,
                                           float velNorm,
                                           const SamplerVoiceParams& baseParams) noexcept {
    if (!zone.asset || !zone.asset->isValid()) return;

    SamplerVoiceParams zp = baseParams;
    const int n = zone.asset->getNumSamples();
    zp.startSample = std::clamp(static_cast<int>(std::lround(zone.startNorm * static_cast<float>(n))), 0, std::max(0, n - 2));
    zp.endSample = std::clamp(static_cast<int>(std::lround(zone.endNorm * static_cast<float>(n))), zp.startSample + 1, n);
    zp.loopMode = zone.loopEnabled ? SamplerVoiceParams::LoopMode::Forward : SamplerVoiceParams::LoopMode::Off;
    zp.loopStartSample = std::clamp(static_cast<int>(std::lround(zone.loopStartNorm * static_cast<float>(n))), zp.startSample, zp.endSample - 1);
    zp.loopEndSample = std::clamp(static_cast<int>(std::lround(zone.loopEndNorm * static_cast<float>(n))), zp.loopStartSample + 1, zp.endSample);
    zp.reverse = zone.reverse;
    zp.playbackMode = zone.oneShot ? SamplerVoiceParams::PlaybackMode::OneShot : SamplerVoiceParams::PlaybackMode::Classic;

    const float zoneGain = std::pow(10.0f, zone.gainDb / 20.0f);
    const float adjustedVel = std::clamp(velNorm * zoneGain, 0.01f, 1.0f);
    const float finePitch = static_cast<float>(60 - zone.rootKey)
                          + static_cast<float>(zone.transposeSt)
                          + zone.detuneCt * 0.01f;

    voiceCore_.noteOn(zone.asset.get(), midiNote, adjustedVel, zp, 0, false, finePitch);
    lastTriggeredZoneId_.store(zone.id, std::memory_order_relaxed);
}

void MultiSamplerDevice::processNativeBlock(juce::AudioBuffer<float>& buffer,
                                            juce::MidiBuffer& midiMessages,
                                            const MusicalContext& ctx) {
    const int numSamples = buffer.getNumSamples();
    buffer.clear();
    if (numSamples <= 0) return;

    const SamplerVoiceParams baseParams = buildBaseVoiceParams();
    const int rrModeInt = std::clamp(static_cast<int>(std::lround(getParamValue("rr_mode", 0.0f))), 0, 2);
    const auto rrMode = static_cast<RoundRobinMode>(rrModeInt);

    const int snapIdx = activeZoneSnap_.load(std::memory_order_acquire);
    const auto& snapZones = zoneSnapshots_[static_cast<size_t>(snapIdx)];

    auto handleNoteOn = [&](int note, int vel127) noexcept {
        std::array<int, kMaxZones> matched{};
        int matchCount = 0;
        const int zoneCount = std::min(static_cast<int>(snapZones.size()), kMaxZones);
        for (int i = 0; i < zoneCount; ++i) {
            const auto& z = snapZones[static_cast<size_t>(i)];
            if (!z.asset || !z.asset->isValid()) continue;
            if (note >= z.lowKey && note <= z.highKey &&
                vel127 >= z.lowVel && vel127 <= z.highVel) {
                matched[static_cast<size_t>(matchCount++)] = i;
            }
        }
        if (matchCount <= 0) return;

        int chosenIdx = matched[0];
        if (matchCount > 1) {
            if (rrMode == RoundRobinMode::Sequential) {
                const uint32_t c = rrCounters_[static_cast<size_t>(note & 0x7f)]++;
                chosenIdx = matched[static_cast<size_t>(c % static_cast<uint32_t>(matchCount))];
            } else if (rrMode == RoundRobinMode::Random) {
                rngState_ ^= rngState_ << 13;
                rngState_ ^= rngState_ >> 17;
                rngState_ ^= rngState_ << 5;
                chosenIdx = matched[static_cast<size_t>(rngState_ % static_cast<uint32_t>(matchCount))];
            }
        }

        const float velNorm = static_cast<float>(vel127) / 127.0f;
        triggerZoneNoteOn(snapZones[static_cast<size_t>(chosenIdx)], note, velNorm, baseParams);
    };

    // Lock-free UI audition triggers
    const int previewOn = pendingPreviewNoteOn_.exchange(-1, std::memory_order_acq_rel);
    if (previewOn >= 0 && previewOn <= 127) {
        const int previewVel = std::clamp(pendingPreviewVel_.load(std::memory_order_relaxed), 1, 127);
        handleNoteOn(previewOn, previewVel);
    }
    const int previewOff = pendingPreviewNoteOff_.exchange(-1, std::memory_order_acq_rel);
    if (previewOff >= 0 && previewOff <= 127) {
        voiceCore_.noteOff(previewOff, baseParams);
    }

    int cursor = 0;
    for (const auto meta : midiMessages) {
        const int evtSample = std::clamp(meta.samplePosition, 0, numSamples - 1);
        if (evtSample > cursor) {
            voiceCore_.renderBlock(buffer, cursor, evtSample - cursor, baseParams, ctx);
            cursor = evtSample;
        }

        const auto msg = meta.getMessage();
        if (msg.isNoteOn()) {
            const int note = std::clamp(msg.getNoteNumber(), 0, 127);
            const int vel127 = std::clamp(static_cast<int>(msg.getVelocity()), 0, 127);
            if (vel127 > 0) {
                handleNoteOn(note, vel127);
            } else {
                voiceCore_.noteOff(note, baseParams);
            }
        } else if (msg.isNoteOff()) {
            voiceCore_.noteOff(std::clamp(msg.getNoteNumber(), 0, 127), baseParams);
        } else if (msg.isAllNotesOff() || msg.isAllSoundOff()) {
            voiceCore_.allNotesOff();
        }
    }

    if (cursor < numSamples) {
        voiceCore_.renderBlock(buffer, cursor, numSamples - cursor, baseParams, ctx);
    }
}

void MultiSamplerDevice::getStateInformation(juce::MemoryBlock& destData) {
    auto state = getApvts().copyState();
    state.setProperty("presetIndex", getCurrentPresetIndex(), nullptr);
    state.setProperty("deviceId", juce::String(getDeviceId()), nullptr);

    juce::ValueTree zonesTree("MultiSamplerZones");
    {
        std::lock_guard<std::mutex> lock(zoneEditMutex_);
        for (const auto& z : zones_) {
            juce::ValueTree zt("Zone");
            zt.setProperty("filePath", juce::String(z.filePath), nullptr);
            zt.setProperty("displayName", juce::String(z.displayName), nullptr);
            zt.setProperty("lowKey", z.lowKey, nullptr);
            zt.setProperty("highKey", z.highKey, nullptr);
            zt.setProperty("rootKey", z.rootKey, nullptr);
            zt.setProperty("lowVel", z.lowVel, nullptr);
            zt.setProperty("highVel", z.highVel, nullptr);
            zt.setProperty("rrGroup", z.rrGroup, nullptr);
            zt.setProperty("gainDb", z.gainDb, nullptr);
            zt.setProperty("pan", z.pan, nullptr);
            zt.setProperty("transposeSt", z.transposeSt, nullptr);
            zt.setProperty("detuneCt", z.detuneCt, nullptr);
            zt.setProperty("startNorm", z.startNorm, nullptr);
            zt.setProperty("endNorm", z.endNorm, nullptr);
            zt.setProperty("loopEnabled", z.loopEnabled, nullptr);
            zt.setProperty("loopStartNorm", z.loopStartNorm, nullptr);
            zt.setProperty("loopEndNorm", z.loopEndNorm, nullptr);
            zt.setProperty("reverse", z.reverse, nullptr);
            zt.setProperty("oneShot", z.oneShot, nullptr);
            zonesTree.addChild(zt, -1, nullptr);
        }
    }
    state.addChild(zonesTree, -1, nullptr);

    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    copyXmlToBinary(*xml, destData);
}

void MultiSamplerDevice::setStateInformation(const void* data, int sizeInBytes) {
    std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, sizeInBytes));
    if (!xml) return;
    if (!xml->hasTagName(getApvts().state.getType())) return;

    auto tree = juce::ValueTree::fromXml(*xml);
    auto zonesTree = tree.getChildWithName("MultiSamplerZones");
    if (zonesTree.isValid()) {
        tree.removeChild(zonesTree, nullptr);
    }

    getApvts().replaceState(tree);

    std::vector<std::pair<int, juce::File>> toLoad;
    if (zonesTree.isValid()) {
        std::lock_guard<std::mutex> lock(zoneEditMutex_);
        zones_.clear();
        for (int i = 0; i < zonesTree.getNumChildren() && static_cast<int>(zones_.size()) < kMaxZones; ++i) {
            const auto zt = zonesTree.getChild(i);
            if (!zt.hasType("Zone")) continue;

            SampleZone z;
            z.id = nextZoneId_++;
            z.filePath = zt.getProperty("filePath", "").toString().toStdString();
            z.displayName = zt.getProperty("displayName", "").toString().toStdString();
            z.lowKey = std::clamp(static_cast<int>(zt.getProperty("lowKey", 0)), 0, 127);
            z.highKey = std::clamp(static_cast<int>(zt.getProperty("highKey", 127)), z.lowKey, 127);
            z.rootKey = std::clamp(static_cast<int>(zt.getProperty("rootKey", 60)), 0, 127);
            z.lowVel = std::clamp(static_cast<int>(zt.getProperty("lowVel", 1)), 1, 127);
            z.highVel = std::clamp(static_cast<int>(zt.getProperty("highVel", 127)), z.lowVel, 127);
            z.rrGroup = std::clamp(static_cast<int>(zt.getProperty("rrGroup", 1)), 1, 8);
            z.gainDb = std::clamp(static_cast<float>(zt.getProperty("gainDb", 0.0f)), -24.0f, 12.0f);
            z.pan = std::clamp(static_cast<float>(zt.getProperty("pan", 0.0f)), -1.0f, 1.0f);
            z.transposeSt = std::clamp(static_cast<int>(zt.getProperty("transposeSt", 0)), -48, 48);
            z.detuneCt = std::clamp(static_cast<float>(zt.getProperty("detuneCt", 0.0f)), -100.0f, 100.0f);
            z.startNorm = std::clamp(static_cast<float>(zt.getProperty("startNorm", 0.0f)), 0.0f, 0.99f);
            z.endNorm = std::clamp(static_cast<float>(zt.getProperty("endNorm", 1.0f)), z.startNorm + 0.01f, 1.0f);
            z.loopEnabled = static_cast<bool>(zt.getProperty("loopEnabled", false));
            z.loopStartNorm = std::clamp(static_cast<float>(zt.getProperty("loopStartNorm", 0.0f)), 0.0f, 0.99f);
            z.loopEndNorm = std::clamp(static_cast<float>(zt.getProperty("loopEndNorm", 1.0f)), z.loopStartNorm + 0.01f, 1.0f);
            z.reverse = static_cast<bool>(zt.getProperty("reverse", false));
            z.oneShot = static_cast<bool>(zt.getProperty("oneShot", false));

            zones_.push_back(z);
            if (!z.filePath.empty()) {
                juce::File f(z.filePath);
                if (f.existsAsFile()) {
                    toLoad.emplace_back(z.id, f);
                }
            }
        }
        publishZonesLocked();
    }

    if (onZonesChanged) {
        onZonesChanged();
    }

    auto alive = aliveFlag_;
    for (const auto& [zoneId, file] : toLoad) {
        SampleAssetLoader::getInstance().loadAsync(
            file,
            file.getFullPathName().toStdString(),
            [this, alive, zoneId](std::shared_ptr<const SampleAsset> loadedAsset) {
                if (!alive || !alive->load(std::memory_order_acquire) || !loadedAsset) return;
                juce::MessageManager::callAsync([this, alive, zoneId, loadedAsset]() {
                    if (!alive || !alive->load(std::memory_order_acquire)) return;
                    {
                        std::lock_guard<std::mutex> lock(zoneEditMutex_);
                        for (auto& z : zones_) {
                            if (z.id == zoneId) {
                                z.asset = loadedAsset;
                                break;
                            }
                        }
                        publishZonesLocked();
                    }
                    if (onZonesChanged) {
                        onZonesChanged();
                    }
                });
            });
    }
}

} // namespace angeldaw
