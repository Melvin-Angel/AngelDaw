#include "SampleAsset.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_events/juce_events.h>

namespace angeldaw {

namespace {
void buildPeakCache(SampleAsset& asset) {
    const int n = asset.buffer.getNumSamples();
    asset.peakMin.assign(SampleAsset::kPeakCacheBins, 0.0f);
    asset.peakMax.assign(SampleAsset::kPeakCacheBins, 0.0f);
    if (n <= 0) return;

    const float* L = asset.buffer.getReadPointer(0);
    const float* R = asset.buffer.getNumChannels() > 1 ? asset.buffer.getReadPointer(1) : L;

    for (int b = 0; b < SampleAsset::kPeakCacheBins; ++b) {
        const int s0 = (b * n) / SampleAsset::kPeakCacheBins;
        const int s1 = std::max(s0 + 1, ((b + 1) * n) / SampleAsset::kPeakCacheBins);
        float mn = 0.0f;
        float mx = 0.0f;
        for (int i = s0; i < s1 && i < n; ++i) {
            const float s = 0.5f * (L[i] + R[i]);
            mn = std::min(mn, s);
            mx = std::max(mx, s);
        }
        asset.peakMin[static_cast<size_t>(b)] = mn;
        asset.peakMax[static_cast<size_t>(b)] = mx;
    }
}

void detectTransients(SampleAsset& asset) {
    asset.transientSamples.clear();
    const int n = asset.buffer.getNumSamples();
    if (n < 256) return;

    const float* L = asset.buffer.getReadPointer(0);
    const float* R = asset.buffer.getNumChannels() > 1 ? asset.buffer.getReadPointer(1) : L;

    const int hop = std::max(64, static_cast<int>(0.010 * asset.sampleRate));
    const int minSpacing = std::max(hop * 2, static_cast<int>(0.075 * asset.sampleRate));

    float prevEnergy = 0.0f;
    int lastTrig = -minSpacing;
    for (int pos = 0; pos + hop <= n; pos += hop) {
        float energy = 0.0f;
        for (int i = 0; i < hop; ++i) {
            const float s = 0.5f * (L[pos + i] + R[pos + i]);
            energy += s * s;
        }
        energy = std::sqrt(energy / static_cast<float>(hop));

        if (energy > 0.025f && energy > prevEnergy * 1.85f + 0.015f && (pos - lastTrig) >= minSpacing) {
            asset.transientSamples.push_back(pos);
            lastTrig = pos;
        }
        prevEnergy = 0.65f * prevEnergy + 0.35f * energy;
    }
    if (asset.transientSamples.empty()) {
        asset.transientSamples.push_back(0);
    }
}

int estimateRootKey(const SampleAsset& asset) {
    const int fromName = SampleAsset::parseMidiNoteFromFilename(asset.displayName);
    if (fromName >= 0) return fromName;

    // Simple autocorrelation pitch estimator on first 4096 samples after peak
    const int n = asset.buffer.getNumSamples();
    if (n < 1024) return 60;

    const float* L = asset.buffer.getReadPointer(0);
    int start = 0;
    float maxPk = 0.0f;
    for (int i = 0; i < std::min(n, static_cast<int>(asset.sampleRate * 0.5)); ++i) {
        const float a = std::abs(L[i]);
        if (a > maxPk) { maxPk = a; start = i; }
    }
    const int win = std::min(2048, n - start);
    if (win < 512 || maxPk < 0.01f) return 60;

    const int minLag = std::max(16, static_cast<int>(asset.sampleRate / 1200.0));
    const int maxLag = std::min(win / 2, static_cast<int>(asset.sampleRate / 45.0));
    if (maxLag <= minLag) return 60;

    double bestCorr = 0.0;
    int bestLag = 0;
    double zeroEnergy = 0.0;
    for (int i = 0; i < win / 2; ++i) {
        zeroEnergy += static_cast<double>(L[start + i]) * L[start + i];
    }
    if (zeroEnergy < 1e-6) return 60;

    for (int lag = minLag; lag <= maxLag; ++lag) {
        double corr = 0.0;
        for (int i = 0; i < win / 2; ++i) {
            corr += static_cast<double>(L[start + i]) * L[start + i + lag];
        }
        const double norm = corr / zeroEnergy;
        if (norm > bestCorr) {
            bestCorr = norm;
            bestLag = lag;
        }
    }

    if (bestCorr < 0.45 || bestLag <= 0) return 60;
    const double freq = asset.sampleRate / static_cast<double>(bestLag);
    const int midi = static_cast<int>(std::lround(69.0 + 12.0 * std::log2(freq / 440.0)));
    return std::clamp(midi, 12, 108);
}
} // namespace

int SampleAsset::findNearestZeroCrossing(int sampleIndex, int searchRadius) const noexcept {
    const int n = buffer.getNumSamples();
    if (n <= 1) return 0;
    const int center = std::clamp(sampleIndex, 0, n - 1);
    const float* L = buffer.getReadPointer(0);

    int bestIdx = center;
    int bestDist = searchRadius + 1;
    const int lo = std::max(1, center - searchRadius);
    const int hi = std::min(n - 1, center + searchRadius);
    for (int i = lo; i <= hi; ++i) {
        if ((L[i - 1] <= 0.0f && L[i] >= 0.0f) || (L[i - 1] >= 0.0f && L[i] <= 0.0f)) {
            const int d = std::abs(i - center);
            if (d < bestDist) {
                bestDist = d;
                bestIdx = i;
            }
        }
    }
    return bestIdx;
}

float SampleAsset::computePeakNormalizeGain() const noexcept {
    const int n = buffer.getNumSamples();
    if (n <= 0) return 1.0f;
    float pk = 0.0f;
    for (int ch = 0; ch < buffer.getNumChannels(); ++ch) {
        const float* p = buffer.getReadPointer(ch);
        for (int i = 0; i < n; ++i) {
            pk = std::max(pk, std::abs(p[i]));
        }
    }
    return (pk > 1e-5f) ? std::min(16.0f, 0.98f / pk) : 1.0f;
}

int SampleAsset::parseMidiNoteFromFilename(const std::string& filename) noexcept {
    // Match patterns like "Piano_C3.wav", "808_F#2", "Bass-Bb1"
    static constexpr const char* kNames[12] = {
        "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"
    };
    const auto dotPos = filename.find_last_of('.');
    const std::string stem = (dotPos != std::string::npos) ? filename.substr(0, dotPos) : filename;

    for (size_t i = 0; i < stem.size(); ++i) {
        const char c = static_cast<char>(std::toupper(static_cast<unsigned char>(stem[i])));
        if (c < 'A' || c > 'G') continue;
        // Require separator or start before note letter
        if (i > 0 && std::isalnum(static_cast<unsigned char>(stem[i - 1]))) continue;

        int pitch = -1;
        for (int p = 0; p < 12; ++p) {
            if (kNames[p][0] == c && kNames[p][1] == '\0') { pitch = p; break; }
        }
        if (pitch < 0) continue;

        size_t next = i + 1;
        if (next < stem.size() && (stem[next] == '#' || stem[next] == 's' || stem[next] == 'S')) {
            pitch = (pitch + 1) % 12;
            ++next;
        } else if (next < stem.size() && stem[next] == 'b') {
            pitch = (pitch + 11) % 12;
            ++next;
        }

        if (next < stem.size() && (std::isdigit(static_cast<unsigned char>(stem[next])) ||
            (stem[next] == '-' && next + 1 < stem.size() && std::isdigit(static_cast<unsigned char>(stem[next + 1]))))) {
            int oct = 0;
            if (stem[next] == '-') {
                oct = -(stem[next + 1] - '0');
                ++next;
            } else {
                oct = stem[next] - '0';
            }
            const int midi = (oct + 2) * 12 + pitch; // C3 = 60
            if (midi >= 0 && midi <= 127) return midi;
        }
    }
    return -1;
}

std::shared_ptr<const SampleAsset> SampleAsset::loadFromFile(const juce::File& file,
                                                             const std::string& relativePath) {
    if (!file.existsAsFile()) return nullptr;
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(fm.createReaderFor(file));
    if (!reader || reader->lengthInSamples <= 0) return nullptr;

    const int maxSamples = static_cast<int>(std::min<int64_t>(reader->lengthInSamples, static_cast<int64_t>(reader->sampleRate * 120.0)));
    const int srcCh = std::clamp(static_cast<int>(reader->numChannels), 1, 2);
    juce::AudioBuffer<float> tmp(srcCh, maxSamples);
    reader->read(&tmp, 0, maxSamples, 0, true, srcCh > 1);

    auto asset = std::make_shared<SampleAsset>();
    asset->buffer.setSize(2, maxSamples, false, true, false);
    asset->buffer.copyFrom(0, 0, tmp, 0, 0, maxSamples);
    asset->buffer.copyFrom(1, 0, tmp, srcCh > 1 ? 1 : 0, 0, maxSamples);
    asset->sampleRate = std::max(8000.0, reader->sampleRate);
    asset->filePath = relativePath.empty() ? file.getFullPathName().toStdString() : relativePath;
    asset->displayName = file.getFileNameWithoutExtension().toStdString();

    buildPeakCache(*asset);
    detectTransients(*asset);
    asset->rootKeyMidi = estimateRootKey(*asset);
    return asset;
}

std::shared_ptr<const SampleAsset> SampleAsset::createFromBuffer(const juce::AudioBuffer<float>& buf,
                                                                   double sr,
                                                                   const std::string& name,
                                                                   int rootKey) {
    if (buf.getNumSamples() <= 0 || buf.getNumChannels() <= 0) return nullptr;
    auto asset = std::make_shared<SampleAsset>();
    const int n = buf.getNumSamples();
    asset->buffer.setSize(2, n, false, true, false);
    asset->buffer.copyFrom(0, 0, buf, 0, 0, n);
    asset->buffer.copyFrom(1, 0, buf, buf.getNumChannels() > 1 ? 1 : 0, 0, n);
    asset->sampleRate = std::max(8000.0, sr);
    asset->displayName = name;
    buildPeakCache(*asset);
    detectTransients(*asset);
    asset->rootKeyMidi = (rootKey >= 0 && rootKey <= 127) ? rootKey : estimateRootKey(*asset);
    return asset;
}

SampleAssetLoader& SampleAssetLoader::getInstance() {
    static SampleAssetLoader instance;
    return instance;
}

void SampleAssetLoader::loadAsync(const juce::File& file,
                                  const std::string& relativePath,
                                  std::function<void(std::shared_ptr<const SampleAsset>)> onLoaded) {
    pool_.addJob([file, relativePath, cb = std::move(onLoaded)]() mutable {
        auto asset = SampleAsset::loadFromFile(file, relativePath);
        if (cb) {
            juce::MessageManager::callAsync([cb = std::move(cb), asset = std::move(asset)]() {
                cb(asset);
            });
        }
    });
}

} // namespace angeldaw
