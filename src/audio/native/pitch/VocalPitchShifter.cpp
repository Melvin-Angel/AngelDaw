#include "VocalPitchShifter.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace angeldaw {

namespace {
constexpr float kPi = 3.14159265358979323846f;
constexpr float kMaxBoostLog = 2.07232658f; // +18 dB in natural log domain
} // namespace

void VocalPitchShifter::prepare(double sampleRate, int /*maxBlockSize*/) {
    sampleRate_ = std::max(8000.0, sampleRate);
    inRingL_.assign(kRingSize, 0.0f);
    inRingR_.assign(kRingSize, 0.0f);
    epochRing_.assign(kRingSize, 0.0f);
    outRingL_.assign(kRingSize, 0.0f);
    outRingR_.assign(kRingSize, 0.0f);
    normRing_.assign(kRingSize, 0.0f);

    fft_ = std::make_unique<juce::dsp::FFT>(kFftOrder);
    hannWindow_.resize(kFftSize);
    for (int n = 0; n < kFftSize; ++n) {
        hannWindow_[static_cast<size_t>(n)] =
            0.5f * (1.0f - std::cos(2.0f * kPi * static_cast<float>(n) / static_cast<float>(kFftSize)));
    }

    // Low-quefrency lifter below ~sampleRate / 650 Hz with raised-cosine taper
    cepLifter_.assign(kFftSize, 0.0f);
    const int qCutoff = std::clamp(static_cast<int>(std::llround(sampleRate_ / 650.0)), 16, kFftSize / 4);
    const int qTaper = std::max(8, qCutoff / 4);
    const int qFlat = std::max(1, qCutoff - qTaper);
    cepLifter_[0] = 1.0f;
    for (int n = 1; n < kFftSize / 2; ++n) {
        float g = 0.0f;
        if (n <= qFlat) {
            g = 1.0f;
        } else if (n < qCutoff) {
            const float t = static_cast<float>(n - qFlat) / static_cast<float>(qTaper);
            g = 0.5f * (1.0f + std::cos(kPi * t));
        }
        cepLifter_[static_cast<size_t>(n)] = g;
        cepLifter_[static_cast<size_t>(kFftSize - n)] = g;
    }

    stftInL_.assign(kStftRingSize, 0.0f);
    stftInR_.assign(kStftRingSize, 0.0f);
    stftOutL_.assign(kStftRingSize, 0.0f);
    stftOutR_.assign(kStftRingSize, 0.0f);
    stftNorm_.assign(kStftRingSize, 0.0f);
    fftWorkL_.assign(kFftSize * 2, 0.0f);
    fftWorkR_.assign(kFftSize * 2, 0.0f);
    cepWork_.assign(kFftSize * 2, 0.0f);
    envOrig_.assign(kFftSize / 2 + 1, 0.0f);
    binGain_.assign(kFftSize / 2 + 1, 1.0f);

    reset();
}

void VocalPitchShifter::reset() noexcept {
    std::fill(inRingL_.begin(), inRingL_.end(), 0.0f);
    std::fill(inRingR_.begin(), inRingR_.end(), 0.0f);
    std::fill(epochRing_.begin(), epochRing_.end(), 0.0f);
    std::fill(outRingL_.begin(), outRingL_.end(), 0.0f);
    std::fill(outRingR_.begin(), outRingR_.end(), 0.0f);
    std::fill(normRing_.begin(), normRing_.end(), 0.0f);
    epochLp1_ = 0.0f;
    epochLp2_ = 0.0f;

    std::fill(stftInL_.begin(), stftInL_.end(), 0.0f);
    std::fill(stftInR_.begin(), stftInR_.end(), 0.0f);
    std::fill(stftOutL_.begin(), stftOutL_.end(), 0.0f);
    std::fill(stftOutR_.begin(), stftOutR_.end(), 0.0f);
    std::fill(stftNorm_.begin(), stftNorm_.end(), 0.0f);

    pitchMarks_.fill(0.0);
    markWriteIdx_ = 0;
    markCount_ = 0;
    nextExpectedMark_ = 0;
    writePos_ = 0;
    synthCountdown_ = 0.0;
    stftWritePos_ = 0;
    stftHopCount_ = 0;
    dryBlend_ = 0.0f;
    formantWet_ = 0.0f;
    smoothedRatio_ = 1.0f;
    smoothedFormant_ = 1.0f;
}

void VocalPitchShifter::setQualityMode(QualityMode mode) noexcept {
    mode_ = mode;
}

int VocalPitchShifter::getPsolaLatencySamples() const noexcept {
    const double sec = (mode_ == QualityMode::LowLatency) ? 0.014 : 0.032;
    return std::clamp(static_cast<int>(sampleRate_ * sec), 64, 4096);
}

int VocalPitchShifter::getLatencySamples() const noexcept {
    const int psolaLat = getPsolaLatencySamples();
    return (mode_ == QualityMode::Standard) ? (psolaLat + kFftSize) : psolaLat;
}

void VocalPitchShifter::emitGrain(double readCenterPos, int64_t writeCenterPos, int halfWinSamples, float grainRate) noexcept {
    const int hw = std::clamp(halfWinSamples, 32, 2048);
    const float invLen = 1.0f / static_cast<float>(hw);

    auto hermite4 = [](float ym1, float y0, float y1, float y2, float t) noexcept -> float {
        const float c0 = y0;
        const float c1 = 0.5f * (y1 - ym1);
        const float c2 = ym1 - 2.5f * y0 + 2.0f * y1 - 0.5f * y2;
        const float c3 = 0.5f * (y2 - ym1) + 1.5f * (y0 - y1);
        return ((c3 * t + c2) * t + c1) * t + c0;
    };

    for (int k = -hw; k <= hw; ++k) {
        const float u = static_cast<float>(k) * invLen; // [-1, 1]
        const float w = 0.5f * (1.0f + std::cos(kPi * u)); // Hann window

        const double srcPos = readCenterPos + static_cast<double>(k) * static_cast<double>(grainRate);
        const int64_t srcFloor = static_cast<int64_t>(std::floor(srcPos));
        const int i0 = static_cast<int>(srcFloor & kRingMask);
        const int im1 = (i0 - 1) & kRingMask;
        const int i1 = (i0 + 1) & kRingMask;
        const int i2 = (i0 + 2) & kRingMask;
        const float frac = static_cast<float>(srcPos - static_cast<double>(srcFloor));

        const float sL = hermite4(inRingL_[static_cast<size_t>(im1)],
                                  inRingL_[static_cast<size_t>(i0)],
                                  inRingL_[static_cast<size_t>(i1)],
                                  inRingL_[static_cast<size_t>(i2)], frac);
        const float sR = hermite4(inRingR_[static_cast<size_t>(im1)],
                                  inRingR_[static_cast<size_t>(i0)],
                                  inRingR_[static_cast<size_t>(i1)],
                                  inRingR_[static_cast<size_t>(i2)], frac);

        const int dstIdx = static_cast<int>((writeCenterPos + k) & kRingMask);
        outRingL_[static_cast<size_t>(dstIdx)] += sL * w;
        outRingR_[static_cast<size_t>(dstIdx)] += sR * w;
        normRing_[static_cast<size_t>(dstIdx)] += w;
    }
}

void VocalPitchShifter::processStftFormantFrame(int nCh, float formantAlpha, float detectedF0Hz) noexcept {
    if (!fft_) return;
    const float safeAlpha = std::clamp(formantAlpha, 0.25f, 4.0f);
    const int halfBins = kFftSize / 2;

    // Pitch-adaptive cepstral lifter (zero allocation, reuses cepLifter_)
    const float safeLifterF0 = std::clamp(detectedF0Hz, 75.0f, 1100.0f);
    const int qCutoff = std::clamp(static_cast<int>(std::llround(0.75 * sampleRate_ / static_cast<double>(safeLifterF0))), 12, 220);
    const int qTaper  = std::max(6, qCutoff / 4);
    const int qFlat   = std::max(1, qCutoff - qTaper);
    std::fill(cepLifter_.begin(), cepLifter_.end(), 0.0f);
    cepLifter_[0] = 1.0f;
    for (int n = 1; n < halfBins; ++n) {
        float g = 0.0f;
        if (n <= qFlat) {
            g = 1.0f;
        } else if (n < qCutoff) {
            const float t = static_cast<float>(n - qFlat) / static_cast<float>(qTaper);
            g = 0.5f * (1.0f + std::cos(kPi * t));
        }
        cepLifter_[static_cast<size_t>(n)] = g;
        cepLifter_[static_cast<size_t>(kFftSize - n)] = g;
    }

    // 1. Analysis windowing
    std::fill(fftWorkL_.begin(), fftWorkL_.end(), 0.0f);
    for (int n = 0; n < kFftSize; ++n) {
        const int srcIdx = static_cast<int>((stftWritePos_ - (kFftSize - 1) + n) & kStftRingMask);
        fftWorkL_[static_cast<size_t>(n)] = stftInL_[static_cast<size_t>(srcIdx)] * hannWindow_[static_cast<size_t>(n)];
    }
    fft_->performRealOnlyForwardTransform(fftWorkL_.data(), true);

    if (nCh > 1) {
        std::fill(fftWorkR_.begin(), fftWorkR_.end(), 0.0f);
        for (int n = 0; n < kFftSize; ++n) {
            const int srcIdx = static_cast<int>((stftWritePos_ - (kFftSize - 1) + n) & kStftRingMask);
            fftWorkR_[static_cast<size_t>(n)] = stftInR_[static_cast<size_t>(srcIdx)] * hannWindow_[static_cast<size_t>(n)];
        }
        fft_->performRealOnlyForwardTransform(fftWorkR_.data(), true);
    }

    // 2. Log-magnitude spectrum -> Real cepstrum
    std::fill(cepWork_.begin(), cepWork_.end(), 0.0f);
    for (int k = 0; k <= halfBins; ++k) {
        const float reL = fftWorkL_[static_cast<size_t>(2 * k)];
        const float imL = fftWorkL_[static_cast<size_t>(2 * k + 1)];
        float magSq = reL * reL + imL * imL;
        if (nCh > 1) {
            const float reR = fftWorkR_[static_cast<size_t>(2 * k)];
            const float imR = fftWorkR_[static_cast<size_t>(2 * k + 1)];
            magSq = 0.5f * (magSq + reR * reR + imR * imR);
        }
        const float mag = std::sqrt(std::max(0.0f, magSq));
        cepWork_[static_cast<size_t>(2 * k)] = std::log(std::max(mag, 1.0e-6f));
    }

    // 3. Lifter cepstrum & transform back to smooth log spectral envelope E[k]
    fft_->performRealOnlyInverseTransform(cepWork_.data());
    for (int n = 0; n < kFftSize; ++n) {
        cepWork_[static_cast<size_t>(n)] *= cepLifter_[static_cast<size_t>(n)];
    }
    std::fill(cepWork_.begin() + kFftSize, cepWork_.end(), 0.0f);
    fft_->performRealOnlyForwardTransform(cepWork_.data(), true);

    for (int k = 0; k <= halfBins; ++k) {
        envOrig_[static_cast<size_t>(k)] = cepWork_[static_cast<size_t>(2 * k)];
    }

    // 4. Warp spectral envelope E_warped[k] = E(k / formantAlpha) & compute clamped transfer gain
    double inEnergy = 0.0;
    double outEnergy = 0.0;
    for (int k = 0; k <= halfBins; ++k) {
        const float srcBin = static_cast<float>(k) / safeAlpha;
        float eWarped = envOrig_[static_cast<size_t>(halfBins)];
        if (srcBin <= static_cast<float>(halfBins)) {
            const int b0 = std::clamp(static_cast<int>(std::floor(srcBin)), 0, halfBins - 1);
            const float frac = std::clamp(srcBin - static_cast<float>(b0), 0.0f, 1.0f);
            eWarped = envOrig_[static_cast<size_t>(b0)] +
                      frac * (envOrig_[static_cast<size_t>(b0 + 1)] - envOrig_[static_cast<size_t>(b0)]);
        } else {
            // Gentle high-frequency roll-off on downward shifts so HF noise isn't boosted
            const float excess = (srcBin - static_cast<float>(halfBins)) / static_cast<float>(halfBins);
            eWarped -= std::min(2.5f, excess * 1.5f);
        }

        const float logGain = std::clamp(eWarped - envOrig_[static_cast<size_t>(k)], -kMaxBoostLog, kMaxBoostLog);
        const float g = std::exp(logGain);
        binGain_[static_cast<size_t>(k)] = g;

        const float reL = fftWorkL_[static_cast<size_t>(2 * k)];
        const float imL = fftWorkL_[static_cast<size_t>(2 * k + 1)];
        double e = static_cast<double>(reL) * reL + static_cast<double>(imL) * imL;
        if (nCh > 1) {
            const float reR = fftWorkR_[static_cast<size_t>(2 * k)];
            const float imR = fftWorkR_[static_cast<size_t>(2 * k + 1)];
            e = 0.5 * (e + static_cast<double>(reR) * reR + static_cast<double>(imR) * imR);
        }
        inEnergy += e;
        outEnergy += e * static_cast<double>(g) * g;
    }

    const float rmsMatch = (outEnergy > 1.0e-12)
        ? std::clamp(static_cast<float>(std::sqrt(inEnergy / outEnergy)), 0.5f, 2.0f)
        : 1.0f;
    const float postScale = 0.7f * rmsMatch + 0.3f;

    // 5. Apply gain (preserving exact phase) and inverse-FFT + synthesis window OLA
    for (int k = 0; k <= halfBins; ++k) {
        const float g = binGain_[static_cast<size_t>(k)] * postScale;
        fftWorkL_[static_cast<size_t>(2 * k)] *= g;
        fftWorkL_[static_cast<size_t>(2 * k + 1)] *= g;
    }
    fft_->performRealOnlyInverseTransform(fftWorkL_.data());

    if (nCh > 1) {
        for (int k = 0; k <= halfBins; ++k) {
            const float g = binGain_[static_cast<size_t>(k)] * postScale;
            fftWorkR_[static_cast<size_t>(2 * k)] *= g;
            fftWorkR_[static_cast<size_t>(2 * k + 1)] *= g;
        }
        fft_->performRealOnlyInverseTransform(fftWorkR_.data());
    }

    for (int n = 0; n < kFftSize; ++n) {
        const float w = hannWindow_[static_cast<size_t>(n)];
        const int dstIdx = static_cast<int>((stftWritePos_ + 1 + n) & kStftRingMask);
        const float sL = fftWorkL_[static_cast<size_t>(n)] * w;
        const float sR = (nCh > 1) ? (fftWorkR_[static_cast<size_t>(n)] * w) : sL;
        stftOutL_[static_cast<size_t>(dstIdx)] += std::isfinite(sL) ? sL : 0.0f;
        stftOutR_[static_cast<size_t>(dstIdx)] += std::isfinite(sR) ? sR : 0.0f;
        stftNorm_[static_cast<size_t>(dstIdx)] += w * w;
    }
}

void VocalPitchShifter::processBlock(juce::AudioBuffer<float>& buffer,
                                     int numSamples,
                                     float detectedF0Hz,
                                     float pitchRatio,
                                     float formantSemitones,
                                     bool preserveFormants,
                                     bool isVoiced,
                                     bool isSibilant,
                                     float ratioSmoothMs) noexcept {
    juce::ScopedNoDenormals noDenormals;
    if (numSamples <= 0 || buffer.getNumChannels() <= 0 || inRingL_.empty()) return;

    const int nCh = buffer.getNumChannels();
    float* chL = buffer.getWritePointer(0);
    float* chR = (nCh > 1) ? buffer.getWritePointer(1) : chL;

    const int psolaLatency = getPsolaLatencySamples();
    const int totalLatency = getLatencySamples();
    const int readLag = psolaLatency / 2;
    const int maxHalfWin = std::max(32, psolaLatency - readLag - 4);
    const float targetRatio = std::clamp(pitchRatio, 0.25f, 4.0f);
    const float formantOffset = std::pow(2.0f, std::clamp(formantSemitones, -12.0f, 12.0f) / 12.0f);
    const float targetFormant = preserveFormants
        ? formantOffset
        : (mode_ == QualityMode::Standard ? (targetRatio * formantOffset) : targetRatio);

    // Bypass unvoiced/sibilant frames cleanly to preserve crisp consonants and avoid noise
    const float targetDry = (!isVoiced || isSibilant) ? 1.0f : 0.0f;

    const float safeF0 = (detectedF0Hz >= 60.0f && detectedF0Hz <= 1250.0f) ? detectedF0Hz : 180.0f;
    const double srcPeriod = std::clamp(sampleRate_ / static_cast<double>(safeF0), 32.0, 1200.0);
    const int searchRadius = std::max(4, static_cast<int>(std::llround(srcPeriod * 0.25)));

    const float epochLpAlpha = 1.0f - std::exp(-2.0f * kPi * 700.0f / static_cast<float>(sampleRate_));
    const bool instantRatioSnap = (ratioSmoothMs <= 0.5f);
    const float ratioAlpha = instantRatioSnap
        ? 1.0f
        : (1.0f - std::exp(-1.0f / std::max(1.0f, ratioSmoothMs * 0.001f * static_cast<float>(sampleRate_))));

    for (int i = 0; i < numSamples; ++i) {
        if (instantRatioSnap) {
            smoothedRatio_ = targetRatio;
        } else {
            smoothedRatio_ += ratioAlpha * (targetRatio - smoothedRatio_);
        }
        smoothedFormant_ += 0.008f * (targetFormant - smoothedFormant_);
        dryBlend_ += 0.004f * (targetDry - dryBlend_);

        const float inL = std::isfinite(chL[i]) ? chL[i] : 0.0f;
        const float inR = (nCh > 1) ? (std::isfinite(chR[i]) ? chR[i] : 0.0f) : inL;
        const int wIdx = static_cast<int>(writePos_ & kRingMask);

        inRingL_[static_cast<size_t>(wIdx)] = inL;
        inRingR_[static_cast<size_t>(wIdx)] = inR;

        // 2-stage cascaded 700 Hz LPF sidechain for jitter-free glottal epoch tracking
        const float monoIn = 0.5f * (inL + inR);
        epochLp1_ += epochLpAlpha * (monoIn - epochLp1_);
        epochLp2_ += epochLpAlpha * (epochLp1_ - epochLp2_);
        epochRing_[static_cast<size_t>(wIdx)] = epochLp2_;

        // Track input pitch marks on low-passed sidechain with local-peak preference + parabolic refinement
        if (writePos_ - nextExpectedMark_ > static_cast<int64_t>(srcPeriod * 1.5)) {
            nextExpectedMark_ = writePos_;
        }
        if (writePos_ >= nextExpectedMark_ + searchRadius + 1 && nextExpectedMark_ >= searchRadius + 1) {
            const int64_t sStart = nextExpectedMark_ - searchRadius;
            const int64_t sEnd = nextExpectedMark_ + searchRadius;
            int64_t bestLocalMark = nextExpectedMark_;
            float bestLocalScore = -1.0e9f;
            bool foundLocalPeak = false;

            int64_t bestFallbackMark = nextExpectedMark_;
            float bestFallbackScore = -1.0e9f;

            const float invRadius = 1.0f / static_cast<float>(std::max(1, searchRadius));
            for (int64_t p = sStart; p <= sEnd; ++p) {
                const int pIdx = static_cast<int>(p & kRingMask);
                const int pPrev = (pIdx - 1) & kRingMask;
                const int pNext = (pIdx + 1) & kRingMask;
                const float v = epochRing_[static_cast<size_t>(pIdx)];
                const float distNorm = static_cast<float>(p - nextExpectedMark_) * invRadius;
                const float score = v * (1.0f - 0.18f * distNorm * distNorm);

                if (v >= epochRing_[static_cast<size_t>(pPrev)] &&
                    v >= epochRing_[static_cast<size_t>(pNext)] &&
                    v > 0.0f) {
                    if (score > bestLocalScore) {
                        bestLocalScore = score;
                        bestLocalMark = p;
                        foundLocalPeak = true;
                    }
                }
                if (score > bestFallbackScore) {
                    bestFallbackScore = score;
                    bestFallbackMark = p;
                }
            }

            const int64_t bestMark = foundLocalPeak ? bestLocalMark : bestFallbackMark;
            const int bIdx = static_cast<int>(bestMark & kRingMask);
            const float y0 = epochRing_[static_cast<size_t>((bIdx - 1) & kRingMask)];
            const float y1 = epochRing_[static_cast<size_t>(bIdx)];
            const float y2 = epochRing_[static_cast<size_t>((bIdx + 1) & kRingMask)];
            const float denom = 2.0f * (y0 - 2.0f * y1 + y2);
            double delta = 0.0;
            if (std::abs(denom) > 1.0e-7f) {
                delta = static_cast<double>(std::clamp((y0 - y2) / denom, -0.5f, 0.5f));
            }
            const double bestMarkFrac = static_cast<double>(bestMark) + delta;

            pitchMarks_[static_cast<size_t>(markWriteIdx_)] = bestMarkFrac;
            markWriteIdx_ = (markWriteIdx_ + 1) % kMaxMarks;
            if (markCount_ < kMaxMarks) ++markCount_;
            nextExpectedMark_ = bestMark + static_cast<int64_t>(std::llround(srcPeriod));
        }

        // Emit pitch-synchronous TD-PSOLA grain when synthesis countdown reaches 0
        if (synthCountdown_ <= 0.0) {
            const double synthPeriod = std::clamp(srcPeriod / static_cast<double>(smoothedRatio_), 20.0, 1600.0);
            const int halfWin = (srcPeriod > static_cast<double>(maxHalfWin))
                ? maxHalfWin
                : std::clamp(static_cast<int>(std::llround(std::max(srcPeriod * 0.95, synthPeriod * 0.65))), 48, maxHalfWin);
            // Standard mode decouples formant shifting to the cepstral warper (grainRate = 1.0f)
            const float grainRate = (mode_ == QualityMode::Standard)
                ? 1.0f
                : (preserveFormants ? smoothedFormant_ : smoothedRatio_);

            const double idealRead = static_cast<double>(writePos_ - readLag);
            const int64_t margin = static_cast<int64_t>(std::ceil(
                static_cast<double>(halfWin) * static_cast<double>(std::max(1.0f, grainRate)))) + 3;
            const double maxAllowedRead = static_cast<double>(writePos_ - margin);
            const double minAllowedRead = static_cast<double>(writePos_ - kRingSize + margin + 4);

            double bestRead = std::clamp(idealRead, minAllowedRead, maxAllowedRead);
            double bestDist = std::numeric_limits<double>::max();
            for (int m = 0; m < markCount_; ++m) {
                const double cand = pitchMarks_[static_cast<size_t>(m)];
                if (cand >= minAllowedRead && cand <= maxAllowedRead) {
                    const double d = std::abs(cand - idealRead);
                    if (d < bestDist) {
                        bestDist = d;
                        bestRead = cand;
                    }
                }
            }

            const int64_t outCenter = writePos_ + (psolaLatency - readLag);
            emitGrain(bestRead, outCenter, halfWin, grainRate);
            synthCountdown_ += synthPeriod;
        }
        synthCountdown_ -= 1.0;

        // Read latency-aligned dry and OLA-normalized PSOLA output at writePos_
        const int psolaDryIdx = static_cast<int>((writePos_ - psolaLatency + kRingSize) & kRingMask);
        const float psolaDryL = inRingL_[static_cast<size_t>(psolaDryIdx)];
        const float psolaDryR = inRingR_[static_cast<size_t>(psolaDryIdx)];

        const float norm = normRing_[static_cast<size_t>(wIdx)];
        float psolaWetL = psolaDryL;
        float psolaWetR = psolaDryR;
        if (norm > 1.0e-4f) {
            const float invNorm = 1.0f / norm;
            const float rawWetL = outRingL_[static_cast<size_t>(wIdx)] * invNorm;
            const float rawWetR = outRingR_[static_cast<size_t>(wIdx)] * invNorm;
            if (norm < 0.05f) {
                const float t = norm / 0.05f;
                psolaWetL = psolaDryL + t * (rawWetL - psolaDryL);
                psolaWetR = psolaDryR + t * (rawWetR - psolaDryR);
            } else {
                psolaWetL = rawWetL;
                psolaWetR = rawWetR;
            }
        }

        // Clear consumed OLA slot
        outRingL_[static_cast<size_t>(wIdx)] = 0.0f;
        outRingR_[static_cast<size_t>(wIdx)] = 0.0f;
        normRing_[static_cast<size_t>(wIdx)] = 0.0f;

        float outL = 0.0f;
        float outR = 0.0f;

        if (mode_ == QualityMode::Standard) {
            const float targetFormantWet = (!isVoiced || isSibilant || std::abs(smoothedFormant_ - 1.0f) < 0.005f)
                ? 0.0f
                : 1.0f;
            formantWet_ += 0.004f * (targetFormantWet - formantWet_);

            const int stftWIdx = static_cast<int>(stftWritePos_ & kStftRingMask);
            stftInL_[static_cast<size_t>(stftWIdx)] = psolaWetL;
            stftInR_[static_cast<size_t>(stftWIdx)] = psolaWetR;

            ++stftHopCount_;
            if (stftHopCount_ >= kHopSize) {
                stftHopCount_ = 0;
                if (formantWet_ > 1.0e-4f || targetFormantWet > 1.0e-4f) {
                    processStftFormantFrame(nCh, smoothedFormant_, safeF0);
                }
            }

            // Phase-aligned STFT bypass (exact kFftSize sample delay)
            const int bypassIdx = static_cast<int>((stftWritePos_ - kFftSize + kStftRingSize) & kStftRingMask);
            const float bypassL = stftInL_[static_cast<size_t>(bypassIdx)];
            const float bypassR = stftInR_[static_cast<size_t>(bypassIdx)];

            const float sNorm = stftNorm_[static_cast<size_t>(stftWIdx)];
            const float stftWetL = (sNorm > 1.0e-5f) ? (stftOutL_[static_cast<size_t>(stftWIdx)] / sNorm) : bypassL;
            const float stftWetR = (sNorm > 1.0e-5f) ? (stftOutR_[static_cast<size_t>(stftWIdx)] / sNorm) : bypassR;

            stftOutL_[static_cast<size_t>(stftWIdx)] = 0.0f;
            stftOutR_[static_cast<size_t>(stftWIdx)] = 0.0f;
            stftNorm_[static_cast<size_t>(stftWIdx)] = 0.0f;
            ++stftWritePos_;

            const float tunedL = bypassL * (1.0f - formantWet_) + stftWetL * formantWet_;
            const float tunedR = bypassR * (1.0f - formantWet_) + stftWetR * formantWet_;

            const int totalDryIdx = static_cast<int>((writePos_ - totalLatency + kRingSize) & kRingMask);
            const float dryL = inRingL_[static_cast<size_t>(totalDryIdx)];
            const float dryR = inRingR_[static_cast<size_t>(totalDryIdx)];

            outL = tunedL * (1.0f - dryBlend_) + dryL * dryBlend_;
            outR = tunedR * (1.0f - dryBlend_) + dryR * dryBlend_;
        } else {
            outL = psolaWetL * (1.0f - dryBlend_) + psolaDryL * dryBlend_;
            outR = psolaWetR * (1.0f - dryBlend_) + psolaDryR * dryBlend_;
        }

        if (!std::isfinite(outL)) outL = 0.0f;
        if (!std::isfinite(outR)) outR = 0.0f;

        chL[i] = outL;
        if (nCh > 1) chR[i] = outR;

        ++writePos_;
    }
}

} // namespace angeldaw
