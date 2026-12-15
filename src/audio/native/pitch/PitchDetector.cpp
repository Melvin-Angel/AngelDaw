#include "PitchDetector.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

float PitchDetector::hzToMidi(float hz) noexcept {
    if (hz <= 10.0f) return 0.0f;
    return 69.0f + 12.0f * std::log2(hz / 440.0f);
}

float PitchDetector::midiToHz(float midi) noexcept {
    return 440.0f * std::pow(2.0f, (midi - 69.0f) / 12.0f);
}

void PitchDetector::prepare(double sampleRate, WindowMode mode) {
    sampleRate_ = std::max(8000.0, sampleRate);
    mode_ = mode;

    // 65 Hz .. 1200 Hz vocal range
    minLag_ = std::max(8, static_cast<int>(sampleRate_ / 1200.0));
    maxLag_ = std::max(minLag_ + 16, static_cast<int>(sampleRate_ / 65.0));

    if (mode_ == WindowMode::LowLatency) {
        // Keep enough samples after the largest tested lag for meaningful YIN comparisons
        // while still covering vocal fundamentals down to ~80 Hz.
        windowSize_ = std::clamp(static_cast<int>(sampleRate_ * 0.020), 512, 1024);
        maxLag_ = std::min(maxLag_, (windowSize_ * 5) / 8);
    } else {
        windowSize_ = std::clamp(static_cast<int>(sampleRate_ * 0.032), 1024, 2048);
        maxLag_ = std::min(maxLag_, windowSize_ / 2);
    }

    yinInput_.assign(static_cast<size_t>(windowSize_), 0.0f);
    yinDiff_.assign(static_cast<size_t>(maxLag_ + 2), 0.0f);
    cmndf_.assign(static_cast<size_t>(maxLag_ + 2), 1.0f);
    reset();
}

void PitchDetector::reset() noexcept {
    recentMidi_.fill(0.0f);
    historyWriteIdx_ = 0;
    historyCount_ = 0;
    wasVoiced_ = false;
    voicedHangoverFrames_ = 0;
}

PitchFrame PitchDetector::detectFrame(const float* samples, int numSamples) noexcept {
    PitchFrame out{};
    if (!samples || numSamples < windowSize_ || maxLag_ <= minLag_) {
        wasVoiced_ = false;
        voicedHangoverFrames_ = 0;
        return out;
    }

    // 1. RMS, Zero-Crossing Rate, and High-Frequency Energy Ratio on RAW un-filtered input
    double sumSq = 0.0;
    double diffSq = 0.0;
    int zc = 0;
    float prev = std::isfinite(samples[0]) ? samples[0] : 0.0f;
    for (int i = 0; i < windowSize_; ++i) {
        const float s = std::isfinite(samples[i]) ? samples[i] : 0.0f;
        sumSq += static_cast<double>(s) * static_cast<double>(s);
        if (i > 0) {
            if ((s >= 0.0f && prev < 0.0f) || (s < 0.0f && prev >= 0.0f)) ++zc;
            const float d = s - prev;
            diffSq += static_cast<double>(d) * static_cast<double>(d);
        }
        prev = s;
    }

    out.rms = static_cast<float>(std::sqrt(sumSq / static_cast<double>(windowSize_)));
    out.zcr = static_cast<float>(zc) / static_cast<float>(std::max(1, windowSize_ - 1));
    out.hfRatio = (sumSq > 1.0e-12) ? static_cast<float>(diffSq / sumSq) : 0.0f;

    // Sibilance override (hysteresis-aware)
    if (wasVoiced_) {
        out.isSibilant = (out.zcr > 0.28f || out.hfRatio > 0.95f);
    } else {
        out.isSibilant = (out.zcr > 0.24f || out.hfRatio > 0.85f);
    }

    if (out.rms < 0.0018f) {
        wasVoiced_ = false;
        voicedHangoverFrames_ = 0;
        return out;
    }

    // 1A. Pre-YIN band-conditioned scratch buffer: 60 Hz 1-pole HPF + 1400 Hz 1-pole LPF
    constexpr float kTwoPi = 6.28318530717958647692f;
    const float hpfAlpha = std::exp(-kTwoPi * 60.0f / static_cast<float>(sampleRate_));
    const float lpfAlpha = 1.0f - std::exp(-kTwoPi * 1400.0f / static_cast<float>(sampleRate_));
    float hpState = 0.0f;
    float prevIn = std::isfinite(samples[0]) ? samples[0] : 0.0f;
    float lpState = 0.0f;
    for (int i = 0; i < windowSize_; ++i) {
        const float x = std::isfinite(samples[i]) ? samples[i] : 0.0f;
        hpState = hpfAlpha * (hpState + x - prevIn);
        prevIn = x;
        lpState += lpfAlpha * (hpState - lpState);
        yinInput_[static_cast<size_t>(i)] = lpState;
    }

    // 2. YIN Difference Function d(tau) on band-conditioned yinInput_
    const int intLen = windowSize_ - maxLag_;
    if (intLen < 32) {
        wasVoiced_ = false;
        voicedHangoverFrames_ = 0;
        return out;
    }

    yinDiff_[0] = 0.0f;
    for (int tau = 1; tau <= maxLag_; ++tau) {
        double acc = 0.0;
        for (int j = 0; j < intLen; ++j) {
            const float d = yinInput_[static_cast<size_t>(j)] - yinInput_[static_cast<size_t>(j + tau)];
            acc += static_cast<double>(d) * static_cast<double>(d);
        }
        yinDiff_[static_cast<size_t>(tau)] = static_cast<float>(acc);
    }

    // 3. Cumulative Mean Normalized Difference Function (CMNDF)
    cmndf_[0] = 1.0f;
    double runningSum = 0.0;
    for (int tau = 1; tau <= maxLag_; ++tau) {
        runningSum += static_cast<double>(yinDiff_[static_cast<size_t>(tau)]);
        if (runningSum > 1.0e-12) {
            cmndf_[static_cast<size_t>(tau)] = static_cast<float>(
                static_cast<double>(yinDiff_[static_cast<size_t>(tau)]) * static_cast<double>(tau) / runningSum);
        } else {
            cmndf_[static_cast<size_t>(tau)] = 1.0f;
        }
    }

    // 4. Absolute threshold search (0.16 for YIN) + global fallback
    constexpr float kThreshold = 0.16f;
    int bestTau = -1;
    for (int tau = minLag_; tau < maxLag_; ++tau) {
        if (cmndf_[static_cast<size_t>(tau)] < kThreshold) {
            while (tau + 1 < maxLag_ && cmndf_[static_cast<size_t>(tau + 1)] < cmndf_[static_cast<size_t>(tau)]) {
                ++tau;
            }
            bestTau = tau;
            break;
        }
    }

    if (bestTau < 0) {
        float minVal = 1.0f;
        for (int tau = minLag_; tau < maxLag_; ++tau) {
            if (cmndf_[static_cast<size_t>(tau)] < minVal) {
                minVal = cmndf_[static_cast<size_t>(tau)];
                bestTau = tau;
            }
        }
    }

    if (bestTau < minLag_ || bestTau >= maxLag_) {
        wasVoiced_ = false;
        voicedHangoverFrames_ = 0;
        return out;
    }

    const float bestCmndf = cmndf_[static_cast<size_t>(bestTau)];
    out.confidence = std::clamp(1.0f - bestCmndf, 0.0f, 1.0f);

    // 5. Parabolic sub-sample interpolation for < 1 cent accuracy
    float refinedTau = static_cast<float>(bestTau);
    if (bestTau > 1 && bestTau + 1 <= maxLag_) {
        const float y0 = cmndf_[static_cast<size_t>(bestTau - 1)];
        const float y1 = cmndf_[static_cast<size_t>(bestTau)];
        const float y2 = cmndf_[static_cast<size_t>(bestTau + 1)];
        const float denom = 2.0f * (y0 - 2.0f * y1 + y2);
        if (std::abs(denom) > 1.0e-7f) {
            const float delta = std::clamp((y0 - y2) / denom, -0.5f, 0.5f);
            refinedTau += delta;
        }
    }

    const float f0 = static_cast<float>(sampleRate_) / std::max(1.0f, refinedTau);
    if (f0 < 60.0f || f0 > 1250.0f) {
        wasVoiced_ = false;
        voicedHangoverFrames_ = 0;
        return out;
    }

    float midi = hzToMidi(f0);

    // 6. True 5-frame sorted median octave-error suppression (both LowLatency & HighPrecision)
    if (historyCount_ >= 2 && out.confidence < 0.94f) {
        float tmp[5]{};
        for (int i = 0; i < historyCount_; ++i) {
            tmp[i] = recentMidi_[static_cast<size_t>(i)];
        }
        std::sort(tmp, tmp + historyCount_);
        const float med = tmp[historyCount_ / 2];

        auto hasCmndfDip = [&](float candTau) noexcept -> bool {
            const int lag = static_cast<int>(std::llround(candTau));
            if (lag < minLag_ || lag > maxLag_) return false;
            return cmndf_[static_cast<size_t>(lag)] < 0.42f;
        };

        if (std::abs((midi + 12.0f) - med) < 3.5f && hasCmndfDip(refinedTau * 0.5f)) {
            midi += 12.0f;
        } else if (std::abs((midi - 12.0f) - med) < 3.5f && hasCmndfDip(refinedTau * 2.0f)) {
            midi -= 12.0f;
        } else if (std::abs((midi + 24.0f) - med) < 3.5f && hasCmndfDip(refinedTau * 0.25f)) {
            midi += 24.0f;
        } else if (std::abs((midi - 24.0f) - med) < 3.5f && hasCmndfDip(refinedTau * 4.0f)) {
            midi -= 24.0f;
        }
    }

    // 7. Dual-threshold Schmitt-trigger voiced/unvoiced hysteresis + 1-frame hangover
    if (!wasVoiced_) {
        if (out.rms >= 0.0030f && out.confidence >= 0.65f &&
            out.zcr <= 0.22f && out.hfRatio <= 0.80f && !out.isSibilant) {
            out.isVoiced = true;
            wasVoiced_ = true;
            voicedHangoverFrames_ = 0;
        }
    } else {
        if (out.rms >= 0.0018f && out.confidence >= 0.48f &&
            out.zcr <= 0.30f && out.hfRatio <= 1.05f && !out.isSibilant) {
            out.isVoiced = true;
            voicedHangoverFrames_ = 0;
        } else if (voicedHangoverFrames_ < 1 && !out.isSibilant &&
                   out.rms >= 0.0018f && out.confidence >= 0.40f) {
            out.isVoiced = true;
            ++voicedHangoverFrames_;
        } else {
            out.isVoiced = false;
            wasVoiced_ = false;
            voicedHangoverFrames_ = 0;
        }
    }

    if (out.isVoiced) {
        out.f0Hz = midiToHz(midi);
        out.midiFloat = midi;
        recentMidi_[static_cast<size_t>(historyWriteIdx_)] = midi;
        historyWriteIdx_ = (historyWriteIdx_ + 1) % 5;
        if (historyCount_ < 5) ++historyCount_;
    }

    return out;
}

} // namespace angeldaw
