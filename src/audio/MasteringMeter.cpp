#include "MasteringMeter.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

namespace {

constexpr double kMinDb = -70.0;
constexpr double kPi = 3.14159265358979323846;

inline float linearToDbSafe(float lin) noexcept {
    if (lin <= 1e-6f) return -70.0f;
    return std::max(-70.0f, 20.0f * std::log10(lin));
}

inline float energyToLufs(double meanEnergy) noexcept {
    if (meanEnergy <= 1e-12) return -70.0f;
    return std::max(-70.0f, static_cast<float>(-0.691 + 10.0 * std::log10(meanEnergy)));
}

inline float catmullRom(float p0, float p1, float p2, float p3, float t) noexcept {
    const float t2 = t * t;
    const float t3 = t2 * t;
    return 0.5f * ((2.0f * p1)
                   + (-p0 + p2) * t
                   + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t2
                   + (-p0 + 3.0f * p1 - 3.0f * p2 + p3) * t3);
}

} // namespace

MasteringMeter::MasteringMeter() {
    drainL_.resize(kRingCapacity);
    drainR_.resize(kRingCapacity);
    smoothedSpectrumDb_.fill(-70.0f);
    peakHoldSpectrumDb_.fill(-70.0f);
    rawSpectrumDb_.fill(-70.0f);
    prepare(44100.0);
}

void MasteringMeter::prepare(double sampleRate) {
    sampleRate_ = std::max(8000.0, sampleRate);
    subBlockSizeSamples_ = std::max(1, static_cast<int>(std::round(sampleRate_ * 0.1)));
    updateKWeightingCoefficients(sampleRate_);
    stage1L_.reset();
    stage1R_.reset();
    stage2L_.reset();
    stage2R_.reset();
    subBlockPos_ = 0;
    subBlockEnergyAcc_ = 0.0;
    subBlockHistory_.fill(0.0);
    subBlockHistoryCount_ = 0;
    subBlockHistoryWriteIdx_ = 0;
    tpHistL_.fill(0.0f);
    tpHistR_.fill(0.0f);
    monoFftRing_.fill(0.0f);
    monoFftWritePos_ = 0;
    samplesSinceLastFft_ = 0;
}

void MasteringMeter::updateKWeightingCoefficients(double fs) {
    // Stage 1: ITU-R BS.1770-4 High-Shelf (+3.9998 dB @ 1681.97 Hz)
    {
        constexpr double dbGain = 3.999843853973347;
        constexpr double f0 = 1681.974450955533;
        constexpr double q = 0.7071752369554196;
        const double k = std::tan(kPi * f0 / fs);
        const double vh = std::pow(10.0, dbGain / 20.0);
        const double vb = std::pow(vh, 0.4996667741545416);
        const double a0 = 1.0 + k / q + k * k;
        stage1L_.b0 = (vh + vb * k / q + k * k) / a0;
        stage1L_.b1 = 2.0 * (k * k - vh) / a0;
        stage1L_.b2 = (vh - vb * k / q + k * k) / a0;
        stage1L_.a1 = 2.0 * (k * k - 1.0) / a0;
        stage1L_.a2 = (1.0 - k / q + k * k) / a0;
        stage1R_ = stage1L_;
    }

    // Stage 2: ITU-R BS.1770-4 RLB High-Pass (38.135 Hz, Q = 0.50033)
    {
        constexpr double f0 = 38.13547087602444;
        constexpr double q = 0.5003270373238773;
        const double k = std::tan(kPi * f0 / fs);
        const double a0 = 1.0 + k / q + k * k;
        stage2L_.b0 = 1.0 / a0;
        stage2L_.b1 = -2.0 / a0;
        stage2L_.b2 = 1.0 / a0;
        stage2L_.a1 = 2.0 * (k * k - 1.0) / a0;
        stage2L_.a2 = (1.0 - k / q + k * k) / a0;
        stage2R_ = stage2L_;
    }
}

void MasteringMeter::pushSamples(const float* left, const float* right, int numSamples) noexcept {
    if (!left || numSamples <= 0) return;
    const float* srcR = right ? right : left;
    const int freeSpace = fifo_.getFreeSpace();
    const int toWrite = std::min(freeSpace, numSamples);
    if (toWrite <= 0) return;

    int start1 = 0, size1 = 0, start2 = 0, size2 = 0;
    fifo_.prepareToWrite(toWrite, start1, size1, start2, size2);
    for (int i = 0; i < size1; ++i) {
        ringL_[static_cast<size_t>(start1 + i)] = left[i];
        ringR_[static_cast<size_t>(start1 + i)] = srcR[i];
    }
    for (int i = 0; i < size2; ++i) {
        ringL_[static_cast<size_t>(start2 + i)] = left[size1 + i];
        ringR_[static_cast<size_t>(start2 + i)] = srcR[size1 + i];
    }
    fifo_.finishedWrite(size1 + size2);
}

void MasteringMeter::processAvailableSamples() {
    const int ready = fifo_.getNumReady();
    if (ready <= 0) {
        // Gentle peak decay even when idle
        for (int b = 0; b < kNumSpectrumBands; ++b) {
            smoothedSpectrumDb_[static_cast<size_t>(b)] = std::max(-70.0f, smoothedSpectrumDb_[static_cast<size_t>(b)] - 1.5f);
            peakHoldSpectrumDb_[static_cast<size_t>(b)] = std::max(-70.0f, peakHoldSpectrumDb_[static_cast<size_t>(b)] - 0.35f);
        }
        return;
    }

    const int toRead = std::min(ready, kRingCapacity);
    int start1 = 0, size1 = 0, start2 = 0, size2 = 0;
    fifo_.prepareToRead(toRead, start1, size1, start2, size2);
    for (int i = 0; i < size1; ++i) {
        drainL_[static_cast<size_t>(i)] = ringL_[static_cast<size_t>(start1 + i)];
        drainR_[static_cast<size_t>(i)] = ringR_[static_cast<size_t>(start1 + i)];
    }
    for (int i = 0; i < size2; ++i) {
        drainL_[static_cast<size_t>(size1 + i)] = ringL_[static_cast<size_t>(start2 + i)];
        drainR_[static_cast<size_t>(size1 + i)] = ringR_[static_cast<size_t>(start2 + i)];
    }
    fifo_.finishedRead(size1 + size2);

    const int n = size1 + size2;
    blockSamplePeak_ = 0.0f;
    blockTruePeak_ = 0.0f;

    for (int i = 0; i < n; ++i) {
        const float l = drainL_[static_cast<size_t>(i)];
        const float r = drainR_[static_cast<size_t>(i)];

        // Sample peak
        blockSamplePeak_ = std::max(blockSamplePeak_, std::max(std::abs(l), std::abs(r)));

        // 4x oversampled Catmull-Rom inter-sample true peak estimate
        tpHistL_[0] = tpHistL_[1]; tpHistL_[1] = tpHistL_[2]; tpHistL_[2] = tpHistL_[3]; tpHistL_[3] = l;
        tpHistR_[0] = tpHistR_[1]; tpHistR_[1] = tpHistR_[2]; tpHistR_[2] = tpHistR_[3]; tpHistR_[3] = r;
        blockTruePeak_ = std::max(blockTruePeak_, std::max(std::abs(tpHistL_[1]), std::abs(tpHistR_[1])));
        for (int sub = 1; sub <= 3; ++sub) {
            const float t = static_cast<float>(sub) * 0.25f;
            const float interpL = std::abs(catmullRom(tpHistL_[0], tpHistL_[1], tpHistL_[2], tpHistL_[3], t));
            const float interpR = std::abs(catmullRom(tpHistR_[0], tpHistR_[1], tpHistR_[2], tpHistR_[3], t));
            blockTruePeak_ = std::max(blockTruePeak_, std::max(interpL, interpR));
        }

        // K-weighting filter & energy accumulation
        const double kwL = stage2L_.process(stage1L_.process(static_cast<double>(l)));
        const double kwR = stage2R_.process(stage1R_.process(static_cast<double>(r)));
        subBlockEnergyAcc_ += kwL * kwL + kwR * kwR;
        ++subBlockPos_;

        if (subBlockPos_ >= subBlockSizeSamples_) {
            const double meanSubEnergy = subBlockEnergyAcc_ / static_cast<double>(subBlockSizeSamples_);
            updateLoudnessFromSubBlock(meanSubEnergy);
            subBlockPos_ = 0;
            subBlockEnergyAcc_ = 0.0;
        }

        // Mono FFT ring
        monoFftRing_[static_cast<size_t>(monoFftWritePos_)] = 0.5f * (l + r);
        monoFftWritePos_ = (monoFftWritePos_ + 1) & (kFftSize - 1);
        ++samplesSinceLastFft_;
    }

    loudness_.samplePeakDb = linearToDbSafe(blockSamplePeak_);
    loudness_.truePeakDb = linearToDbSafe(blockTruePeak_);
    loudness_.truePeakHoldDb = std::max(loudness_.truePeakHoldDb, loudness_.truePeakDb);
    if (blockTruePeak_ >= 0.999f || blockSamplePeak_ >= 0.999f) {
        loudness_.clipped = true;
    }

    if (samplesSinceLastFft_ >= 512) {
        computeFftSpectrum();
        samplesSinceLastFft_ = 0;
    }
}

void MasteringMeter::updateLoudnessFromSubBlock(double meanSubEnergy) {
    subBlockHistory_[static_cast<size_t>(subBlockHistoryWriteIdx_)] = meanSubEnergy;
    subBlockHistoryWriteIdx_ = (subBlockHistoryWriteIdx_ + 1) % 30;
    subBlockHistoryCount_ = std::min(30, subBlockHistoryCount_ + 1);

    // Momentary (last 4 x 100ms = 400ms)
    const int mCount = std::min(4, subBlockHistoryCount_);
    double mSum = 0.0;
    for (int i = 0; i < mCount; ++i) {
        const int idx = (subBlockHistoryWriteIdx_ - 1 - i + 30) % 30;
        mSum += subBlockHistory_[static_cast<size_t>(idx)];
    }
    const double mMean = mSum / static_cast<double>(std::max(1, mCount));
    loudness_.momentaryLufs = energyToLufs(mMean);

    // Short-Term (last 30 x 100ms = 3.0s)
    double sSum = 0.0;
    for (int i = 0; i < subBlockHistoryCount_; ++i) {
        const int idx = (subBlockHistoryWriteIdx_ - 1 - i + 30) % 30;
        sSum += subBlockHistory_[static_cast<size_t>(idx)];
    }
    const double sMean = sSum / static_cast<double>(std::max(1, subBlockHistoryCount_));
    loudness_.shortTermLufs = energyToLufs(sMean);

    // Integrated LUFS with BS.1770-4 dual-stage gating (-70 LUFS absolute, -10 LU relative)
    if (subBlockHistoryCount_ >= 4 && energyToLufs(mMean) > -70.0f) {
        if (gated400msEnergies_.size() < 36000) {
            gated400msEnergies_.push_back(mMean);
        }
        double absSum = 0.0;
        for (double e : gated400msEnergies_) absSum += e;
        const double absMean = absSum / static_cast<double>(gated400msEnergies_.size());
        const double relThresholdLufs = static_cast<double>(energyToLufs(absMean)) - 10.0;

        double relSum = 0.0;
        int relCount = 0;
        for (double e : gated400msEnergies_) {
            if (static_cast<double>(energyToLufs(e)) > relThresholdLufs) {
                relSum += e;
                ++relCount;
            }
        }
        if (relCount > 0) {
            loudness_.integratedLufs = energyToLufs(relSum / static_cast<double>(relCount));
        }
    }
}

void MasteringMeter::computeFftSpectrum() {
    fftBuffer_.fill(0.0f);
    for (int i = 0; i < kFftSize; ++i) {
        const int idx = (monoFftWritePos_ + i) & (kFftSize - 1);
        fftBuffer_[static_cast<size_t>(i)] = monoFftRing_[static_cast<size_t>(idx)];
    }
    window_.multiplyWithWindowingTable(fftBuffer_.data(), kFftSize);
    fft_.performFrequencyOnlyForwardTransform(fftBuffer_.data());

    const float normFactor = static_cast<float>(kFftSize) * 0.25f;
    const float slopeDbPerOct = (slopeMode_ == SlopeMode::Tilt45dB) ? 4.5f
                              : (slopeMode_ == SlopeMode::Tilt3dB) ? 3.0f
                              : 0.0f;

    const int nyquistBin = kFftSize / 2;
    for (int b = 0; b < kNumSpectrumBands; ++b) {
        const float fCenter = bandIndexToFreqHz(b);
        const float fLow = (b == 0) ? 18.0f : 0.5f * (bandIndexToFreqHz(b - 1) + fCenter);
        const float fHigh = (b == kNumSpectrumBands - 1) ? 20000.0f : 0.5f * (fCenter + bandIndexToFreqHz(b + 1));

        const int binLo = std::clamp(static_cast<int>(std::floor(fLow * kFftSize / sampleRate_)), 1, nyquistBin - 1);
        const int binHi = std::clamp(static_cast<int>(std::ceil(fHigh * kFftSize / sampleRate_)), binLo, nyquistBin - 1);

        float maxMag = 0.0f;
        for (int bin = binLo; bin <= binHi; ++bin) {
            maxMag = std::max(maxMag, fftBuffer_[static_cast<size_t>(bin)]);
        }

        float db = linearToDbSafe(maxMag / normFactor);
        if (slopeDbPerOct != 0.0f) {
            const float octFrom1k = std::log2(std::max(20.0f, fCenter) / 1000.0f);
            db += slopeDbPerOct * octFrom1k;
        }
        db = std::clamp(db, static_cast<float>(kMinDb), 6.0f);
        rawSpectrumDb_[static_cast<size_t>(b)] = db;

        float& sm = smoothedSpectrumDb_[static_cast<size_t>(b)];
        if (db > sm) {
            sm = sm + 0.72f * (db - sm);
        } else {
            sm = sm + 0.24f * (db - sm);
        }

        float& pk = peakHoldSpectrumDb_[static_cast<size_t>(b)];
        if (sm >= pk) {
            pk = sm;
        } else {
            pk = std::max(-70.0f, pk - 0.28f);
        }
    }
}

void MasteringMeter::resetIntegrated() {
    gated400msEnergies_.clear();
    subBlockHistory_.fill(0.0);
    subBlockHistoryCount_ = 0;
    subBlockHistoryWriteIdx_ = 0;
    loudness_.integratedLufs = -70.0f;
    loudness_.truePeakHoldDb = -70.0f;
    loudness_.clipped = false;
}

void MasteringMeter::resetClipIndicator() {
    loudness_.clipped = false;
    loudness_.truePeakHoldDb = loudness_.truePeakDb;
}

float MasteringMeter::bandIndexToFreqHz(int bandIndex) noexcept {
    const float t = static_cast<float>(std::clamp(bandIndex, 0, kNumSpectrumBands - 1))
                  / static_cast<float>(kNumSpectrumBands - 1);
    // Log-spaced from 20 Hz to 20,000 Hz
    return 20.0f * std::pow(1000.0f, t);
}

} // namespace angeldaw
