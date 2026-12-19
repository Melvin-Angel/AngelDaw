#include "WarpEngine.h"

#include <signalsmith-stretch.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <juce_dsp/juce_dsp.h>

namespace angeldaw {

struct WarpEngine::Impl {
    signalsmith::stretch::SignalsmithStretch<float> stretcher;
    double sampleRate = 44100.0;
    int channels = 2;
};

WarpEngine::WarpEngine() : impl_(std::make_unique<Impl>()) {}
WarpEngine::~WarpEngine() = default;

void WarpEngine::prepare(double sampleRate, int channels, int /*maxBlockSize*/) {
    impl_->sampleRate = sampleRate;
    impl_->channels = std::max(1, channels);
    impl_->stretcher.presetDefault(impl_->channels, static_cast<float>(sampleRate));
}

std::vector<WarpMarker> WarpEngine::detectTransients(const juce::AudioBuffer<float>& source,
                                                     double sampleRate,
                                                     double estimatedBpm) {
    std::vector<WarpMarker> markers;
    const int numSamples = source.getNumSamples();
    if (numSamples <= 0 || sampleRate <= 0.0) return markers;

    const int hop = std::max(128, static_cast<int>(sampleRate * 0.01)); // 10 ms hop
    const int minSpacing = static_cast<int>(sampleRate * 0.08);       // 80 ms refractory
    float prevEnergy = 0.0f;
    int lastMarkerSample = -minSpacing;

    // Always place marker at beat 0
    markers.push_back({ 0, 0.0, true });

    for (int i = 0; i + hop <= numSamples; i += hop) {
        float energy = 0.0f;
        for (int ch = 0; ch < source.getNumChannels(); ++ch) {
            const float* ptr = source.getReadPointer(ch, i);
            for (int n = 0; n < hop; ++n) {
                energy += ptr[n] * ptr[n];
            }
        }
        energy /= static_cast<float>(hop * std::max(1, source.getNumChannels()));

        const float flux = energy - prevEnergy;
        if (flux > 0.015f && energy > prevEnergy * 2.2f && (i - lastMarkerSample) >= minSpacing) {
            const double beatPos = (static_cast<double>(i) / sampleRate) * (estimatedBpm / 60.0);
            markers.push_back({ static_cast<int64_t>(i), beatPos, true });
            lastMarkerSample = i;
        }
        prevEnergy = 0.85f * prevEnergy + 0.15f * energy;
    }

    return markers;
}

std::optional<double> WarpEngine::parseBpmFromFilename(const std::string& filename) {
    if (filename.empty()) return std::nullopt;

    std::string stem = filename;
    const auto slashPos = stem.find_last_of("/\\");
    if (slashPos != std::string::npos) {
        stem = stem.substr(slashPos + 1);
    }
    const auto dotPos = stem.find_last_of('.');
    if (dotPos != std::string::npos) {
        std::string ext = stem.substr(dotPos + 1);
        for (char& ch : ext) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        if (ext == "wav" || ext == "aif" || ext == "aiff" || ext == "mp3" || ext == "flac" || ext == "ogg" || ext == "m4a") {
            stem = stem.substr(0, dotPos);
        }
    }

    std::string lower = stem;
    for (char& ch : lower) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));

    auto parseNumberAt = [&](size_t pos, size_t& endPos, double& outVal) -> bool {
        if (pos >= lower.size() || !std::isdigit(static_cast<unsigned char>(lower[pos]))) return false;
        size_t i = pos;
        bool seenDot = false;
        while (i < lower.size()) {
            const char c = lower[i];
            if (std::isdigit(static_cast<unsigned char>(c))) {
                ++i;
            } else if (c == '.' && !seenDot && i + 1 < lower.size() && std::isdigit(static_cast<unsigned char>(lower[i + 1]))) {
                seenDot = true;
                ++i;
            } else {
                break;
            }
        }
        try {
            outVal = std::stod(lower.substr(pos, i - pos));
            endPos = i;
            return true;
        } catch (...) {
            return false;
        }
    };

    auto isDelim = [](char c) {
        return c == '_' || c == '-' || c == ' ' || c == '.' || c == '(' || c == ')' || c == '[' || c == ']';
    };

    // Pass 1: Explicit "bpm" tagged numbers (e.g. "140bpm", "140 BPM", "92.5-bpm", "bpm_140")
    for (size_t i = 0; i < lower.size(); ++i) {
        if (std::isdigit(static_cast<unsigned char>(lower[i]))) {
            if (i > 0 && std::isalpha(static_cast<unsigned char>(lower[i - 1]))) {
                // Skip if preceded by letter unless it's "bpm"
                if (i < 3 || lower.substr(i - 3, 3) != "bpm") continue;
            }
            size_t endPos = i;
            double val = 0.0;
            if (parseNumberAt(i, endPos, val)) {
                size_t k = endPos;
                while (k < lower.size() && (lower[k] == ' ' || lower[k] == '-' || lower[k] == '_')) ++k;
                const bool hasTrailingBpm = (k + 3 <= lower.size() && lower.substr(k, 3) == "bpm"
                                             && (k + 3 == lower.size() || !std::isalpha(static_cast<unsigned char>(lower[k + 3]))));
                bool hasLeadingBpm = false;
                if (i >= 3) {
                    size_t p = i;
                    while (p > 0 && (lower[p - 1] == ' ' || lower[p - 1] == '-' || lower[p - 1] == '_')) --p;
                    if (p >= 3 && lower.substr(p - 3, 3) == "bpm") {
                        hasLeadingBpm = (p == 3 || !std::isalpha(static_cast<unsigned char>(lower[p - 4])));
                    }
                }
                if ((hasTrailingBpm || hasLeadingBpm) && val >= 55.0 && val <= 220.0) {
                    return std::round(val * 10.0) / 10.0;
                }
                i = endPos;
            }
        }
    }

    // Pass 2: Delimited standalone numbers in musical BPM range [55..220] (e.g. "_128_", "Loop 140")
    for (size_t i = 0; i < lower.size(); ++i) {
        if (std::isdigit(static_cast<unsigned char>(lower[i]))) {
            const bool leftOk = (i == 0 || isDelim(lower[i - 1]));
            size_t endPos = i;
            double val = 0.0;
            if (leftOk && parseNumberAt(i, endPos, val)) {
                const bool rightOk = (endPos == lower.size() || isDelim(lower[endPos]));
                if (rightOk && val >= 55.0 && val <= 220.0) {
                    return std::round(val * 10.0) / 10.0;
                }
                i = endPos;
            }
        }
    }

    return std::nullopt;
}

double WarpEngine::estimateBpm(const juce::AudioBuffer<float>& source,
                               double sampleRate,
                               std::optional<double> filenameBpmHint) {
    if (filenameBpmHint.has_value() && *filenameBpmHint >= 55.0 && *filenameBpmHint <= 220.0) {
        return std::round(*filenameBpmHint * 10.0) / 10.0;
    }
    if (source.getNumSamples() < static_cast<int>(sampleRate * 0.5) || sampleRate <= 0.0) {
        return 120.0;
    }

    const int numSamples = std::min(source.getNumSamples(), static_cast<int>(sampleRate * 20.0));
    const int numChannels = std::max(1, source.getNumChannels());
    std::vector<float> mono(static_cast<size_t>(numSamples), 0.0f);
    double rmsSum = 0.0;
    for (int i = 0; i < numSamples; ++i) {
        float s = 0.0f;
        for (int ch = 0; ch < numChannels; ++ch) {
            s += source.getSample(ch, i);
        }
        s /= static_cast<float>(numChannels);
        mono[static_cast<size_t>(i)] = s;
        rmsSum += static_cast<double>(s) * static_cast<double>(s);
    }
    if (rmsSum / static_cast<double>(numSamples) < 1e-10) {
        return 120.0;
    }

    // Spectral-flux onset detection function (1024-pt FFT, 512-sample hop)
    constexpr int fftOrder = 10;
    constexpr int fftSize = 1 << fftOrder;
    constexpr int hop = 512;
    if (numSamples < fftSize * 2) {
        return 120.0;
    }

    std::vector<float> hann(fftSize, 0.0f);
    for (int n = 0; n < fftSize; ++n) {
        hann[static_cast<size_t>(n)] = 0.5f * (1.0f - std::cos(2.0f * juce::MathConstants<float>::pi * static_cast<float>(n) / static_cast<float>(fftSize - 1)));
    }

    juce::dsp::FFT fft(fftOrder);
    std::vector<float> fftData(static_cast<size_t>(fftSize * 2), 0.0f);
    std::vector<float> prevLogMag(fftSize / 2, 0.0f);
    std::vector<double> rawOdf;
    rawOdf.reserve(static_cast<size_t>((numSamples - fftSize) / hop + 1));

    for (int start = 0; start + fftSize <= numSamples; start += hop) {
        std::fill(fftData.begin(), fftData.end(), 0.0f);
        for (int n = 0; n < fftSize; ++n) {
            fftData[static_cast<size_t>(n)] = mono[static_cast<size_t>(start + n)] * hann[static_cast<size_t>(n)];
        }
        fft.performFrequencyOnlyForwardTransform(fftData.data());

        double flux = 0.0;
        for (int b = 1; b < fftSize / 2; ++b) {
            const float logMag = std::log1p(10.0f * fftData[static_cast<size_t>(b)]);
            const float diff = logMag - prevLogMag[static_cast<size_t>(b)];
            if (diff > 0.0f) {
                flux += static_cast<double>(diff);
            }
            prevLogMag[static_cast<size_t>(b)] = logMag;
        }
        rawOdf.push_back(flux);
    }

    const int nFrames = static_cast<int>(rawOdf.size());
    std::vector<double> odf(static_cast<size_t>(nFrames), 0.0);
    double odfEnergy = 0.0;
    for (int i = 0; i < nFrames; ++i) {
        const int w0 = std::max(0, i - 8);
        const int w1 = std::min(nFrames - 1, i + 8);
        double localMean = 0.0;
        for (int j = w0; j <= w1; ++j) localMean += rawOdf[static_cast<size_t>(j)];
        localMean /= static_cast<double>(w1 - w0 + 1);
        const double v = std::max(0.0, rawOdf[static_cast<size_t>(i)] - localMean);
        odf[static_cast<size_t>(i)] = v;
        odfEnergy += v * v;
    }

    const double frameRate = sampleRate / static_cast<double>(hop);
    const double durationSec = static_cast<double>(source.getNumSamples()) / sampleRate;

    // Autocorrelation over 60..185 BPM if ODF has rhythmic transients
    if (odfEnergy > 1e-6 && nFrames > 16) {
        auto normalizedAcf = [&](int lag) -> double {
            if (lag <= 0 || lag >= nFrames - 1) return 0.0;
            double num = 0.0;
            double denA = 0.0;
            double denB = 0.0;
            const int len = nFrames - lag;
            for (int i = 0; i < len; ++i) {
                const double a = odf[static_cast<size_t>(i)];
                const double b = odf[static_cast<size_t>(i + lag)];
                num += a * b;
                denA += a * a;
                denB += b * b;
            }
            const double den = std::sqrt(denA * denB);
            return den > 1e-12 ? (num / den) : 0.0;
        };

        double bestScore = -1.0;
        double bestBpm = 120.0;
        for (double bpm = 60.0; bpm <= 185.0; bpm += 0.5) {
            const int lag = static_cast<int>(std::round((60.0 / bpm) * frameRate));
            if (lag < 2 || lag >= nFrames / 2) continue;

            const double s1 = normalizedAcf(lag);
            const double s2 = normalizedAcf(lag * 2);
            const double sHalf = (lag / 2 >= 2) ? normalizedAcf(lag / 2) : 0.0;
            const double rawScore = s1 + 0.45 * s2 + 0.25 * sHalf;

            // Gentle perceptual prior centered at ~122 BPM to break 70 vs 140 / 60 vs 120 ties naturally
            const double octDist = std::log2(bpm / 122.0);
            const double prior = std::exp(-0.5 * (octDist / 0.55) * (octDist / 0.55));
            const double score = rawScore * (0.85 + 0.15 * prior);

            if (score > bestScore) {
                bestScore = score;
                bestBpm = bpm;
            }
        }

        if (bestScore > 0.12) {
            // If a clean bar-count duration candidate is within +/-2% of the ACF peak, snap to it
            for (int bars : { 4, 8, 2, 16, 1 }) {
                const double candidate = (static_cast<double>(bars) * 4.0 / durationSec) * 60.0;
                if (candidate >= 70.0 && candidate <= 175.0 && std::abs(candidate - bestBpm) <= bestBpm * 0.02) {
                    return std::round(candidate * 2.0) / 2.0;
                }
            }
            return std::round(bestBpm * 2.0) / 2.0;
        }
    }

    // Fallback: bar-count heuristic for non-percussive loops
    for (int bars : { 4, 8, 2, 16, 1 }) {
        const double beats = bars * 4.0;
        const double candidate = (beats / durationSec) * 60.0;
        if (candidate >= 70.0 && candidate <= 175.0) {
            return std::round(candidate * 2.0) / 2.0;
        }
    }
    return 120.0;
}

void WarpEngine::processOffline(const juce::AudioBuffer<float>& source,
                                juce::AudioBuffer<float>& dest,
                                double sourceSampleRate,
                                double destSampleRate,
                                double sourceBpm,
                                double targetBpm,
                                int pitchSemitones,
                                WarpMode mode) {
    processOffline(source, dest, sourceSampleRate, destSampleRate,
                   sourceBpm, targetBpm, pitchSemitones, mode, {});
}

namespace {

juce::AudioBuffer<float> resampleBufferCubic(const juce::AudioBuffer<float>& src,
                                             double srcSr,
                                             double dstSr) {
    const int inSamples = src.getNumSamples();
    const int channels = src.getNumChannels();
    if (inSamples <= 0 || channels <= 0 || srcSr <= 0.0 || dstSr <= 0.0) {
        return juce::AudioBuffer<float>(std::max(1, channels), 1);
    }
    const double ratio = dstSr / srcSr;
    const int outSamples = std::max(1, static_cast<int>(std::llround(static_cast<double>(inSamples) * ratio)));
    juce::AudioBuffer<float> out(channels, outSamples);
    const double invRatio = srcSr / dstSr;

    for (int ch = 0; ch < channels; ++ch) {
        const float* s = src.getReadPointer(ch);
        float* d = out.getWritePointer(ch);
        for (int i = 0; i < outSamples; ++i) {
            const double pos = static_cast<double>(i) * invRatio;
            const int i1 = std::clamp(static_cast<int>(pos), 0, inSamples - 1);
            const int i0 = std::max(0, i1 - 1);
            const int i2 = std::min(inSamples - 1, i1 + 1);
            const int i3 = std::min(inSamples - 1, i1 + 2);
            const float t = static_cast<float>(pos - static_cast<double>(i1));
            const float y0 = s[i0], y1 = s[i1], y2 = s[i2], y3 = s[i3];
            const float c0 = y1;
            const float c1 = 0.5f * (y2 - y0);
            const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
            const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
            const float v = ((c3 * t + c2) * t + c1) * t + c0;
            d[i] = std::isfinite(v) ? v : 0.0f;
        }
    }
    return out;
}

void stretchLatencyCompensated(signalsmith::stretch::SignalsmithStretch<float>& stretcher,
                               const juce::AudioBuffer<float>& inBuf,
                               juce::AudioBuffer<float>& outBuf,
                               int channels,
                               double sampleRate,
                               int pitchSemitones) {
    const int inSamples = inBuf.getNumSamples();
    const int outSamples = outBuf.getNumSamples();
    if (inSamples <= 0 || outSamples <= 0 || channels <= 0) {
        outBuf.clear();
        return;
    }

    stretcher.presetDefault(channels, static_cast<float>(sampleRate));
    stretcher.reset();
    stretcher.setTransposeSemitones(static_cast<float>(pitchSemitones));

    const int inLat = std::max(0, stretcher.inputLatency());
    const int outLat = std::max(0, stretcher.outputLatency());

    juce::AudioBuffer<float> paddedIn(channels, inSamples + inLat);
    paddedIn.clear();
    for (int ch = 0; ch < channels; ++ch) {
        paddedIn.copyFrom(ch, 0, inBuf, ch, 0, inSamples);
    }

    juce::AudioBuffer<float> paddedOut(channels, outSamples + outLat);
    paddedOut.clear();

    std::vector<const float*> inPtrs(static_cast<size_t>(channels));
    std::vector<float*> outPtrs(static_cast<size_t>(channels));
    for (int ch = 0; ch < channels; ++ch) {
        inPtrs[static_cast<size_t>(ch)] = paddedIn.getReadPointer(ch);
        outPtrs[static_cast<size_t>(ch)] = paddedOut.getWritePointer(ch);
    }
    stretcher.process(inPtrs.data(), inSamples + inLat, outPtrs.data(), outSamples + outLat);

    for (int ch = 0; ch < channels; ++ch) {
        const float* src = paddedOut.getReadPointer(ch, outLat);
        float* dst = outBuf.getWritePointer(ch);
        for (int i = 0; i < outSamples; ++i) {
            dst[i] = std::isfinite(src[i]) ? src[i] : 0.0f;
        }
    }
}

} // namespace

void WarpEngine::processOffline(const juce::AudioBuffer<float>& source,
                                juce::AudioBuffer<float>& dest,
                                double sourceSampleRate,
                                double destSampleRate,
                                double sourceBpm,
                                double targetBpm,
                                int pitchSemitones,
                                WarpMode mode,
                                const std::vector<WarpMarker>& warpMarkers) {
    const int rawInSamples = source.getNumSamples();
    const int channels = std::min(source.getNumChannels(), dest.getNumChannels());
    if (rawInSamples <= 0 || channels <= 0 || sourceSampleRate <= 0.0 || destSampleRate <= 0.0) {
        dest.clear();
        return;
    }

    // Resample source to destSampleRate first so all downstream warp/stretch/slice
    // algorithms operate at a single consistent sample rate without pitch drift.
    juce::AudioBuffer<float> resampledStorage;
    const bool needsResample = std::abs(sourceSampleRate - destSampleRate) >= 1.0;
    const juce::AudioBuffer<float>& workSrc = needsResample
        ? (resampledStorage = resampleBufferCubic(source, sourceSampleRate, destSampleRate))
        : source;
    const int inSamples = workSrc.getNumSamples();
    const double srScale = needsResample ? (destSampleRate / sourceSampleRate) : 1.0;

    const bool hasManualMarkers = std::any_of(warpMarkers.begin(), warpMarkers.end(),
                                              [](const WarpMarker& m) { return !m.isAutoDetected; });

    if (hasManualMarkers && !warpMarkers.empty()) {
        std::vector<WarpMarker> sorted = warpMarkers;
        if (needsResample) {
            for (auto& m : sorted) {
                m.sourceSample = static_cast<int64_t>(std::llround(static_cast<double>(m.sourceSample) * srScale));
            }
        }
        std::sort(sorted.begin(), sorted.end(),
                  [](const WarpMarker& a, const WarpMarker& b) {
                      return a.sourceSample < b.sourceSample;
                  });

        const double safeSourceBpm = std::max(20.0, sourceBpm);
        const double safeTargetBpm = std::max(20.0, targetBpm);
        const double srcSamplesPerBeat = (destSampleRate * 60.0) / safeSourceBpm;
        const double dstSamplesPerBeat = (destSampleRate * 60.0) / safeTargetBpm;

        // Ensure anchor at start (0, 0) and end (inSamples, endBeat)
        if (sorted.front().sourceSample > 0) {
            sorted.insert(sorted.begin(), WarpMarker{ 0, 0.0, true });
        }
        const auto& lastM = sorted.back();
        if (lastM.sourceSample < inSamples) {
            const double tailBeats = static_cast<double>(inSamples - lastM.sourceSample) / srcSamplesPerBeat;
            sorted.push_back(WarpMarker{ inSamples, lastM.beatPosition + tailBeats, true });
        }

        const double totalBeats = std::max(0.25, sorted.back().beatPosition);
        const int totalOutSamples = std::max(1, static_cast<int>(std::round(totalBeats * dstSamplesPerBeat)));
        dest.setSize(channels, totalOutSamples, false, true, false);
        dest.clear();

        const int xfadeSamples = std::clamp(static_cast<int>(std::round(destSampleRate * 0.003)), 8, 256);

        for (size_t k = 0; k + 1 < sorted.size(); ++k) {
            const int64_t s0 = std::clamp<int64_t>(sorted[k].sourceSample, 0, inSamples);
            const int64_t s1 = std::clamp<int64_t>(sorted[k + 1].sourceSample, s0, inSamples);
            const int spanIn = static_cast<int>(s1 - s0);
            const int d0 = std::clamp(static_cast<int>(std::round(sorted[k].beatPosition * dstSamplesPerBeat)), 0, totalOutSamples);
            const int d1 = std::clamp(static_cast<int>(std::round(sorted[k + 1].beatPosition * dstSamplesPerBeat)), d0, totalOutSamples);
            const int spanOut = d1 - d0;
            if (spanIn <= 1 || spanOut <= 1) continue;

            juce::AudioBuffer<float> sliceIn(channels, spanIn);
            for (int ch = 0; ch < channels; ++ch) {
                sliceIn.copyFrom(ch, 0, workSrc, ch, static_cast<int>(s0), spanIn);
            }

            juce::AudioBuffer<float> sliceOut(channels, spanOut);
            sliceOut.clear();

            if (mode == WarpMode::Repitch) {
                for (int ch = 0; ch < channels; ++ch) {
                    const float* srcPtr = sliceIn.getReadPointer(ch);
                    float* dstPtr = sliceOut.getWritePointer(ch);
                    for (int i = 0; i < spanOut; ++i) {
                        const double pos = (static_cast<double>(i) / static_cast<double>(spanOut)) * static_cast<double>(spanIn - 1);
                        const int idx0 = static_cast<int>(pos);
                        const int idx1 = std::min(idx0 + 1, spanIn - 1);
                        const float frac = static_cast<float>(pos - idx0);
                        dstPtr[i] = srcPtr[idx0] + frac * (srcPtr[idx1] - srcPtr[idx0]);
                    }
                }
            } else {
                stretchLatencyCompensated(impl_->stretcher, sliceIn, sliceOut, channels, destSampleRate, pitchSemitones);
            }

            const int fade = std::min(xfadeSamples, spanOut / 4);
            for (int i = 0; i < spanOut && (d0 + i) < totalOutSamples; ++i) {
                float env = 1.0f;
                if (k > 0 && fade > 0 && i < fade) {
                    env = static_cast<float>(std::sin((static_cast<double>(i) / static_cast<double>(fade)) * juce::MathConstants<double>::halfPi));
                } else if (k + 2 < sorted.size() && fade > 0 && i >= spanOut - fade) {
                    const int rem = spanOut - 1 - i;
                    env = static_cast<float>(std::sin((static_cast<double>(rem) / static_cast<double>(fade)) * juce::MathConstants<double>::halfPi));
                }
                for (int ch = 0; ch < channels; ++ch) {
                    dest.addSample(ch, d0 + i, sliceOut.getSample(ch, i) * env);
                }
            }
        }
        return;
    }

    const double tempoRatio = std::clamp(sourceBpm / std::max(1.0, targetBpm), 0.25, 4.0);
    const int outSamples = std::max(1, static_cast<int>(std::round(static_cast<double>(inSamples) * tempoRatio)));
    dest.setSize(channels, outSamples, false, true, false);

    // Fast path: pure sample-rate conversion with no tempo change and no pitch shift
    if (std::abs(tempoRatio - 1.0) < 1e-4 && pitchSemitones == 0) {
        for (int ch = 0; ch < channels; ++ch) {
            dest.copyFrom(ch, 0, workSrc, ch, 0, std::min(inSamples, outSamples));
        }
        return;
    }

    if (mode == WarpMode::Repitch) {
        // Resampling locked to tempo ratio (plus optional pitchSemitones if set)
        const double pitchFactor = (pitchSemitones != 0) ? std::pow(2.0, static_cast<double>(pitchSemitones) / 12.0) : 1.0;
        const double step = (static_cast<double>(inSamples) / static_cast<double>(outSamples)) * pitchFactor;
        for (int ch = 0; ch < channels; ++ch) {
            const float* src = workSrc.getReadPointer(ch);
            float* dst = dest.getWritePointer(ch);
            for (int i = 0; i < outSamples; ++i) {
                const double pos = static_cast<double>(i) * step;
                if (pos >= static_cast<double>(inSamples - 1)) {
                    dst[i] = 0.0f;
                    continue;
                }
                const int i1 = std::clamp(static_cast<int>(pos), 0, inSamples - 1);
                const int i0 = std::max(0, i1 - 1);
                const int i2 = std::min(inSamples - 1, i1 + 1);
                const int i3 = std::min(inSamples - 1, i1 + 2);
                const float t = static_cast<float>(pos - static_cast<double>(i1));
                const float y0 = src[i0], y1 = src[i1], y2 = src[i2], y3 = src[i3];
                const float c0 = y1;
                const float c1 = 0.5f * (y2 - y0);
                const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
                const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
                const float v = ((c3 * t + c2) * t + c1) * t + c0;
                dst[i] = std::isfinite(v) ? v : 0.0f;
            }
        }
        return;
    }

    if (mode == WarpMode::Beats) {
        // Transient-preserving slice/windowed playback without overlapping/clipping slices
        auto markers = detectTransients(workSrc, destSampleRate, sourceBpm);
        dest.clear();
        for (size_t m = 0; m < markers.size(); ++m) {
            const int64_t srcStart = markers[m].sourceSample;
            const int64_t srcEnd = (m + 1 < markers.size()) ? markers[m + 1].sourceSample : inSamples;
            const int64_t rawSegLen = std::max<int64_t>(0, srcEnd - srcStart);
            const int64_t dstStart = static_cast<int64_t>(std::round(static_cast<double>(srcStart) * tempoRatio));
            const int64_t nextDstStart = (m + 1 < markers.size())
                ? static_cast<int64_t>(std::round(static_cast<double>(markers[m + 1].sourceSample) * tempoRatio))
                : outSamples;
            const int64_t maxSlotLen = std::max<int64_t>(0, nextDstStart - dstStart);
            const int64_t segLen = std::min(rawSegLen, maxSlotLen);
            const int fadeLen = static_cast<int>(std::min<int64_t>(64, segLen / 4));
            for (int64_t k = 0; k < segLen; ++k) {
                const int64_t dIdx = dstStart + k;
                if (dIdx < 0 || dIdx >= outSamples) break;
                float env = 1.0f;
                if (fadeLen > 0 && k < fadeLen) env = static_cast<float>(k) / static_cast<float>(fadeLen);
                else if (fadeLen > 0 && k > segLen - fadeLen) env = static_cast<float>(segLen - k) / static_cast<float>(fadeLen);
                for (int ch = 0; ch < channels; ++ch) {
                    dest.addSample(ch, static_cast<int>(dIdx), workSrc.getSample(ch, static_cast<int>(srcStart + k)) * env);
                }
            }
        }
        if (pitchSemitones != 0) {
            juce::AudioBuffer<float> pitched(channels, outSamples);
            stretchLatencyCompensated(impl_->stretcher, dest, pitched, channels, destSampleRate, pitchSemitones);
            dest = std::move(pitched);
        }
        return;
    }

    // Complex mode: Signalsmith Stretch (latency-compensated time-stretch + independent pitch shift)
    stretchLatencyCompensated(impl_->stretcher, workSrc, dest, channels, destSampleRate, pitchSemitones);
}

} // namespace angeldaw
