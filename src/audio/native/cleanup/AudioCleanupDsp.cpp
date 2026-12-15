#include "AudioCleanupDsp.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <numeric>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_core/juce_core.h>
#include <juce_dsp/juce_dsp.h>
#include <nlohmann/json.hpp>

namespace angeldaw::cleanup {

namespace {

constexpr int kFftOrder = 11;
constexpr int kFftSize = 1 << kFftOrder; // 2048
constexpr int kHopSize = kFftSize / 4;   // 512 (75% overlap)
constexpr int kNumBins = kFftSize / 2 + 1; // 1025
constexpr float kTwoPi = 6.28318530717958647692f;

std::vector<float> makePeriodicHannWindow(int size) {
    std::vector<float> w(static_cast<size_t>(size), 0.0f);
    for (int i = 0; i < size; ++i) {
        w[static_cast<size_t>(i)] = 0.5f * (1.0f - std::cos(kTwoPi * static_cast<float>(i) / static_cast<float>(size)));
    }
    return w;
}

struct BiquadCoeffs {
    double b0 = 1.0, b1 = 0.0, b2 = 0.0;
    double a1 = 0.0, a2 = 0.0;
};

BiquadCoeffs makeNotchCoeffs(double sampleRate, double freqHz, double q) {
    const double sr = std::max(8000.0, sampleRate);
    const double f0 = std::clamp(freqHz, 5.0, sr * 0.45);
    const double w0 = (2.0 * 3.14159265358979323846 * f0) / sr;
    const double cosW0 = std::cos(w0);
    const double alpha = std::sin(w0) / (2.0 * std::max(0.5, q));
    const double a0 = 1.0 + alpha;

    BiquadCoeffs c;
    c.b0 = 1.0 / a0;
    c.b1 = (-2.0 * cosW0) / a0;
    c.b2 = 1.0 / a0;
    c.a1 = (-2.0 * cosW0) / a0;
    c.a2 = (1.0 - alpha) / a0;
    return c;
}

BiquadCoeffs makeButterworthHpfCoeffs(double sampleRate, double freqHz) {
    const double sr = std::max(8000.0, sampleRate);
    const double f0 = std::clamp(freqHz, 5.0, sr * 0.45);
    const double w0 = (2.0 * 3.14159265358979323846 * f0) / sr;
    const double cosW0 = std::cos(w0);
    const double alpha = std::sin(w0) / std::sqrt(2.0); // Q = 1/sqrt(2)
    const double a0 = 1.0 + alpha;

    BiquadCoeffs c;
    c.b0 = ((1.0 + cosW0) * 0.5) / a0;
    c.b1 = -(1.0 + cosW0) / a0;
    c.b2 = ((1.0 + cosW0) * 0.5) / a0;
    c.a1 = (-2.0 * cosW0) / a0;
    c.a2 = (1.0 - alpha) / a0;
    return c;
}

// Forward-backward (zero-phase) biquad pass on a single channel
void applyZeroPhaseBiquad(float* data, int numSamples, const BiquadCoeffs& c) {
    if (!data || numSamples <= 1) return;

    // Forward pass (Direct Form II Transposed)
    double z1 = 0.0, z2 = 0.0;
    for (int i = 0; i < numSamples; ++i) {
        const double x = static_cast<double>(data[i]);
        const double y = c.b0 * x + z1;
        z1 = c.b1 * x - c.a1 * y + z2;
        z2 = c.b2 * x - c.a2 * y;
        data[i] = static_cast<float>(y);
    }

    // Backward pass
    z1 = 0.0;
    z2 = 0.0;
    for (int i = numSamples - 1; i >= 0; --i) {
        const double x = static_cast<double>(data[i]);
        const double y = c.b0 * x + z1;
        z1 = c.b1 * x - c.a1 * y + z2;
        z2 = c.b2 * x - c.a2 * y;
        data[i] = static_cast<float>(y);
    }
}

float scoreHumCandidate(const NoiseProfile& profile, float baseHz) {
    if (!profile.isValid() || baseHz <= 0.0f) return 0.0f;
    const double binHz = profile.sampleRate / static_cast<double>(profile.fftSize);
    float totalRatio = 0.0f;
    int harmonicsChecked = 0;

    // Check harmonics 1..4 using linear interpolation at exact harmonic frequency
    // so 50/100/150/200 Hz and 60/120/180/240 Hz don't bleed into each other's peak window.
    for (int h = 1; h <= 4; ++h) {
        const double targetHz = static_cast<double>(baseHz) * static_cast<double>(h);
        if (targetHz >= profile.sampleRate * 0.45) break;

        const double exactBin = targetHz / binHz;
        const int b0 = static_cast<int>(std::floor(exactBin));
        const int b1 = b0 + 1;
        if (b0 < 1 || b1 >= kNumBins) continue;
        const float frac = static_cast<float>(exactBin - static_cast<double>(b0));
        const float peak = profile.powerSpectrum[static_cast<size_t>(b0)] * (1.0f - frac)
                         + profile.powerSpectrum[static_cast<size_t>(b1)] * frac;

        // Local floor from bins 2..5 away on both sides
        std::vector<float> neighbors;
        neighbors.reserve(8);
        for (int off = 2; off <= 5; ++off) {
            if (b0 - off >= 1) neighbors.push_back(profile.powerSpectrum[static_cast<size_t>(b0 - off)]);
            if (b1 + off < kNumBins) neighbors.push_back(profile.powerSpectrum[static_cast<size_t>(b1 + off)]);
        }
        if (neighbors.empty()) continue;
        std::nth_element(neighbors.begin(), neighbors.begin() + neighbors.size() / 2, neighbors.end());
        const float medianFloor = std::max(1e-18f, neighbors[neighbors.size() / 2]);
        const float ratio = peak / medianFloor;
        if (ratio > 2.5f) {
            totalRatio += ratio * (h >= 2 ? 1.5f : 1.0f);
        }
        ++harmonicsChecked;
    }

    return harmonicsChecked > 0 ? totalRatio : 0.0f;
}

float measureExactFreqPower(const juce::AudioBuffer<float>& buffer,
                            double sampleRate,
                            int startSample,
                            int numSamples,
                            double freqHz) {
    const int n = std::min(numSamples, static_cast<int>(sampleRate * 0.5));
    if (n <= 16) return 0.0f;
    const double omega = (2.0 * 3.14159265358979323846 * freqHz) / sampleRate;
    const double coeff = 2.0 * std::cos(omega);
    double totalPower = 0.0;
    const int chans = buffer.getNumChannels();
    for (int ch = 0; ch < chans; ++ch) {
        const float* ptr = buffer.getReadPointer(ch, startSample);
        double q1 = 0.0, q2 = 0.0;
        for (int i = 0; i < n; ++i) {
            const double q0 = coeff * q1 - q2 + static_cast<double>(ptr[i]);
            q2 = q1;
            q1 = q0;
        }
        const double magSq = q1 * q1 + q2 * q2 - q1 * q2 * coeff;
        totalPower += magSq / (static_cast<double>(n) * static_cast<double>(n));
    }
    return static_cast<float>(totalPower / static_cast<double>(chans));
}

std::string sanitizeFilename(const std::string& name) {
    std::string out;
    out.reserve(name.size());
    for (unsigned char c : name) {
        if (std::isalnum(c) || c == '-' || c == '_') {
            out.push_back(static_cast<char>(c));
        } else if (c == ' ') {
            out.push_back('_');
        }
    }
    if (out.empty()) out = "profile";
    return out;
}

} // namespace

QuietRegion findQuietestRegion(const juce::AudioBuffer<float>& buffer,
                               double sampleRate,
                               int windowMs) {
    QuietRegion region;
    const int totalSamples = buffer.getNumSamples();
    const int numChannels = buffer.getNumChannels();
    if (totalSamples <= 0 || numChannels <= 0) return region;

    const double sr = std::max(8000.0, sampleRate);
    const int winSamples = std::clamp(static_cast<int>(std::llround(sr * static_cast<double>(windowMs) / 1000.0)),
                                      1,
                                      totalSamples);
    if (winSamples >= totalSamples) {
        region.startSample = 0;
        region.numSamples = totalSamples;
        return region;
    }

    const int step = std::max(1, winSamples / 4);
    double bestNonZeroRms = 1e30;
    int bestNonZeroStart = -1;
    double bestAnyRms = 1e30;
    int bestAnyStart = 0;

    for (int start = 0; start + winSamples <= totalSamples; start += step) {
        double sumSq = 0.0;
        for (int ch = 0; ch < numChannels; ++ch) {
            const float* ptr = buffer.getReadPointer(ch, start);
            for (int i = 0; i < winSamples; ++i) {
                const double s = static_cast<double>(ptr[i]);
                sumSq += s * s;
            }
        }
        const double rms = std::sqrt(sumSq / static_cast<double>(winSamples * numChannels));
        if (rms < bestAnyRms) {
            bestAnyRms = rms;
            bestAnyStart = start;
        }
        if (rms > 1.0e-7 && rms < bestNonZeroRms) {
            bestNonZeroRms = rms;
            bestNonZeroStart = start;
        }
    }

    region.startSample = (bestNonZeroStart >= 0) ? bestNonZeroStart : bestAnyStart;
    region.numSamples = winSamples;
    return region;
}

NoiseProfile captureNoiseProfile(const juce::AudioBuffer<float>& buffer,
                                 double sampleRate,
                                 int startSample,
                                 int numSamples,
                                 const std::string& profileName) {
    NoiseProfile profile;
    profile.name = profileName.empty() ? "Captured Profile" : profileName;
    profile.sampleRate = std::max(8000.0, sampleRate);
    profile.fftSize = kFftSize;
    profile.powerSpectrum.assign(kNumBins, 0.0f);

    const int totalSamples = buffer.getNumSamples();
    const int numChannels = buffer.getNumChannels();
    if (totalSamples <= 0 || numChannels <= 0) return profile;

    const int clampedStart = std::clamp(startSample, 0, totalSamples - 1);
    const int available = totalSamples - clampedStart;
    const int regionLen = std::clamp(numSamples > 0 ? numSamples : available, 1, available);

    juce::dsp::FFT fft(kFftOrder);
    const auto hann = makePeriodicHannWindow(kFftSize);
    std::vector<float> fftData(static_cast<size_t>(kFftSize * 2), 0.0f);
    std::vector<double> accumPower(kNumBins, 0.0);
    int frameCount = 0;

    if (regionLen < kFftSize) {
        // Single zero-padded frame per channel
        for (int ch = 0; ch < numChannels; ++ch) {
            std::fill(fftData.begin(), fftData.end(), 0.0f);
            const float* src = buffer.getReadPointer(ch, clampedStart);
            for (int i = 0; i < regionLen; ++i) {
                fftData[static_cast<size_t>(i)] = src[i] * hann[static_cast<size_t>(i)];
            }
            fft.performRealOnlyForwardTransform(fftData.data(), true);
            for (int k = 0; k < kNumBins; ++k) {
                const double re = static_cast<double>(fftData[static_cast<size_t>(2 * k)]);
                const double im = static_cast<double>(fftData[static_cast<size_t>(2 * k + 1)]);
                accumPower[static_cast<size_t>(k)] += re * re + im * im;
            }
            ++frameCount;
        }
    } else {
        for (int ch = 0; ch < numChannels; ++ch) {
            const float* src = buffer.getReadPointer(ch, clampedStart);
            for (int pos = 0; pos + kFftSize <= regionLen; pos += kHopSize) {
                std::fill(fftData.begin(), fftData.end(), 0.0f);
                for (int i = 0; i < kFftSize; ++i) {
                    fftData[static_cast<size_t>(i)] = src[pos + i] * hann[static_cast<size_t>(i)];
                }
                fft.performRealOnlyForwardTransform(fftData.data(), true);
                for (int k = 0; k < kNumBins; ++k) {
                    const double re = static_cast<double>(fftData[static_cast<size_t>(2 * k)]);
                    const double im = static_cast<double>(fftData[static_cast<size_t>(2 * k + 1)]);
                    accumPower[static_cast<size_t>(k)] += re * re + im * im;
                }
                ++frameCount;
            }
        }
    }

    if (frameCount > 0) {
        const double invFrames = 1.0 / static_cast<double>(frameCount);
        for (int k = 0; k < kNumBins; ++k) {
            profile.powerSpectrum[static_cast<size_t>(k)] = static_cast<float>(accumPower[static_cast<size_t>(k)] * invFrames);
        }
    }

    // Use exact Goertzel harmonic comparison on the time-domain region to distinguish 50 Hz vs 60 Hz
    const double sr = profile.sampleRate;
    float p50 = 0.0f, p60 = 0.0f, pNoise = 0.0f;
    for (int h = 1; h <= 3; ++h) {
        p50 += measureExactFreqPower(buffer, sr, clampedStart, regionLen, 50.0 * h);
        p60 += measureExactFreqPower(buffer, sr, clampedStart, regionLen, 60.0 * h);
        pNoise += measureExactFreqPower(buffer, sr, clampedStart, regionLen, 55.0 * h);
    }
    const float floorRef = std::max(1e-12f, pNoise * 0.5f);
    if (p50 > floorRef * 4.0f && p50 > p60 * 1.3f) {
        profile.detectedHumHz = 50.0f;
    } else if (p60 > floorRef * 4.0f && p60 > p50 * 1.3f) {
        profile.detectedHumHz = 60.0f;
    } else {
        profile.detectedHumHz = detectHumFundamentalHz(profile);
    }
    return profile;
}

float detectHumFundamentalHz(const NoiseProfile& profile) {
    if (!profile.isValid()) return 0.0f;
    const float score50 = scoreHumCandidate(profile, 50.0f);
    const float score60 = scoreHumCandidate(profile, 60.0f);
    if (score50 <= 0.0f && score60 <= 0.0f) return 0.0f;
    if (score50 > score60 * 1.15f) return 50.0f;
    if (score60 > score50 * 1.15f) return 60.0f;
    return (score50 >= score60) ? 50.0f : 60.0f;
}

void processOffline(juce::AudioBuffer<float>& buffer,
                    double sampleRate,
                    const CleanupParams& params,
                    const NoiseProfile* profile) {
    const int numChannels = buffer.getNumChannels();
    const int numSamples = buffer.getNumSamples();
    if (numChannels <= 0 || numSamples <= 1) return;

    const double sr = std::max(8000.0, sampleRate);

    // =========================================================================
    // Stage 1: Zero-Phase Hum & Rumble Removal
    // =========================================================================
    if (params.rumbleHpfEnabled) {
        const auto hpf = makeButterworthHpfCoeffs(sr, std::clamp(params.rumbleHpfHz, 40.0f, 120.0f));
        for (int ch = 0; ch < numChannels; ++ch) {
            applyZeroPhaseBiquad(buffer.getWritePointer(ch), numSamples, hpf);
        }
    }

    if (params.humRemovalEnabled) {
        float humHz = 0.0f;
        if (params.humMode == 1) {
            humHz = 50.0f;
        } else if (params.humMode == 2) {
            humHz = 60.0f;
        } else {
            if (profile && profile->isValid() && profile->detectedHumHz > 0.0f) {
                humHz = profile->detectedHumHz;
            } else {
                const auto quiet = findQuietestRegion(buffer, sr, 450);
                const auto autoProf = captureNoiseProfile(buffer, sr, quiet.startSample, quiet.numSamples, "Auto");
                humHz = autoProf.detectedHumHz;
            }
        }

        if (humHz > 0.0f) {
            const int harmonics = std::clamp(params.humHarmonics, 1, 6);
            const double q = static_cast<double>(std::clamp(params.humQ, 20.0f, 60.0f));
            for (int h = 1; h <= harmonics; ++h) {
                const double f = static_cast<double>(humHz) * static_cast<double>(h);
                if (f >= sr * 0.45) break;
                const auto notch = makeNotchCoeffs(sr, f, q);
                for (int ch = 0; ch < numChannels; ++ch) {
                    applyZeroPhaseBiquad(buffer.getWritePointer(ch), numSamples, notch);
                }
            }
        }
    }

    // =========================================================================
    // Stage 2: Spectral Noise Reduction (STFT Wiener / Soft-Gate)
    // =========================================================================
    if (params.spectralDenoiseEnabled && profile && profile->isValid() && params.reductionDb > 0.01f) {
        // Resample/map noise profile bins to target sampleRate if needed
        std::vector<float> noisePower(kNumBins, 0.0f);
        const double binHzTarget = sr / static_cast<double>(kFftSize);
        const double binHzProfile = profile->sampleRate / static_cast<double>(profile->fftSize);
        for (int k = 0; k < kNumBins; ++k) {
            const double freq = static_cast<double>(k) * binHzTarget;
            const double profBinD = freq / binHzProfile;
            const int b0 = std::clamp(static_cast<int>(std::floor(profBinD)), 0, kNumBins - 1);
            const int b1 = std::clamp(b0 + 1, 0, kNumBins - 1);
            const float frac = static_cast<float>(profBinD - static_cast<double>(b0));
            noisePower[static_cast<size_t>(k)] =
                profile->powerSpectrum[static_cast<size_t>(b0)] * (1.0f - frac)
                + profile->powerSpectrum[static_cast<size_t>(b1)] * frac;
        }

        const float sensitivity = std::clamp(params.sensitivity, 0.5f, 3.0f);
        const float minGain = std::pow(10.0f, -std::clamp(params.reductionDb, 0.0f, 30.0f) / 20.0f);
        const float smooth = std::clamp(params.smoothing, 0.0f, 1.0f);
        const float temporalAlpha = smooth * 0.80f;
        const float freqSideWeight = smooth * 0.22f;
        const float freqCenterWeight = 1.0f - 2.0f * freqSideWeight;

        juce::dsp::FFT fft(kFftOrder);
        const auto hann = makePeriodicHannWindow(kFftSize);

        // Pad edges by kFftSize / 2 so boundary samples get full COLA overlap
        const int pad = kFftSize;
        const int paddedLen = numSamples + 2 * pad;
        std::vector<float> inPadded(static_cast<size_t>(paddedLen), 0.0f);
        std::vector<float> outAccum(static_cast<size_t>(paddedLen), 0.0f);
        std::vector<float> winSumSq(static_cast<size_t>(paddedLen), 0.0f);
        std::vector<float> fftData(static_cast<size_t>(kFftSize * 2), 0.0f);
        std::vector<float> rawGain(kNumBins, 1.0f);
        std::vector<float> freqSmoothedGain(kNumBins, 1.0f);
        std::vector<float> prevGain(kNumBins, 1.0f);

        for (int ch = 0; ch < numChannels; ++ch) {
            std::fill(inPadded.begin(), inPadded.end(), 0.0f);
            std::fill(outAccum.begin(), outAccum.end(), 0.0f);
            std::fill(winSumSq.begin(), winSumSq.end(), 0.0f);
            std::fill(prevGain.begin(), prevGain.end(), 1.0f);

            const float* src = buffer.getReadPointer(ch);
            std::copy(src, src + numSamples, inPadded.data() + pad);

            for (int pos = 0; pos + kFftSize <= paddedLen; pos += kHopSize) {
                std::fill(fftData.begin(), fftData.end(), 0.0f);
                for (int i = 0; i < kFftSize; ++i) {
                    fftData[static_cast<size_t>(i)] = inPadded[static_cast<size_t>(pos + i)] * hann[static_cast<size_t>(i)];
                }

                fft.performRealOnlyForwardTransform(fftData.data(), true);

                // Compute Wiener / soft-gate gain per bin
                for (int k = 0; k < kNumBins; ++k) {
                    const float re = fftData[static_cast<size_t>(2 * k)];
                    const float im = fftData[static_cast<size_t>(2 * k + 1)];
                    const float sigPow = re * re + im * im;
                    const float nPow = noisePower[static_cast<size_t>(k)] * sensitivity;
                    float g = 1.0f;
                    if (sigPow > 1.0e-18f && nPow > 0.0f) {
                        const float ratio = (sigPow - nPow) / sigPow;
                        g = std::clamp(ratio, minGain, 1.0f);
                    } else if (nPow > 0.0f) {
                        g = minGain;
                    }
                    rawGain[static_cast<size_t>(k)] = g;
                }

                // Frequency smoothing
                if (freqSideWeight > 0.0f) {
                    freqSmoothedGain[0] = rawGain[0];
                    freqSmoothedGain[kNumBins - 1] = rawGain[kNumBins - 1];
                    for (int k = 1; k < kNumBins - 1; ++k) {
                        freqSmoothedGain[static_cast<size_t>(k)] =
                            freqSideWeight * rawGain[static_cast<size_t>(k - 1)]
                            + freqCenterWeight * rawGain[static_cast<size_t>(k)]
                            + freqSideWeight * rawGain[static_cast<size_t>(k + 1)];
                    }
                } else {
                    freqSmoothedGain = rawGain;
                }

                // Temporal smoothing + apply gain
                for (int k = 0; k < kNumBins; ++k) {
                    const float g = temporalAlpha * prevGain[static_cast<size_t>(k)]
                                  + (1.0f - temporalAlpha) * freqSmoothedGain[static_cast<size_t>(k)];
                    prevGain[static_cast<size_t>(k)] = g;

                    fftData[static_cast<size_t>(2 * k)] *= g;
                    fftData[static_cast<size_t>(2 * k + 1)] *= g;
                }

                fft.performRealOnlyInverseTransform(fftData.data());

                for (int i = 0; i < kFftSize; ++i) {
                    const float w = hann[static_cast<size_t>(i)];
                    outAccum[static_cast<size_t>(pos + i)] += fftData[static_cast<size_t>(i)] * w;
                    winSumSq[static_cast<size_t>(pos + i)] += w * w;
                }
            }

            float* dst = buffer.getWritePointer(ch);
            for (int i = 0; i < numSamples; ++i) {
                const float denom = winSumSq[static_cast<size_t>(pad + i)];
                dst[i] = (denom > 1.0e-6f) ? (outAccum[static_cast<size_t>(pad + i)] / denom) : src[i];
            }
        }
    }
}

std::filesystem::path getNoiseProfilesDirectory() {
    const auto appData = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
    const auto dir = std::filesystem::path(appData.getFullPathName().toStdString()) / "AngelDaw" / "noise_profiles";
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    return dir;
}

bool saveNoiseProfile(const NoiseProfile& profile, std::string* outError) {
    if (!profile.isValid()) {
        if (outError) *outError = "Noise profile is invalid.";
        return false;
    }

    const auto dir = getNoiseProfilesDirectory();
    const auto filePath = dir / (sanitizeFilename(profile.name) + ".json");

    nlohmann::json j;
    j["name"] = profile.name;
    j["sampleRate"] = profile.sampleRate;
    j["fftSize"] = profile.fftSize;
    j["detectedHumHz"] = profile.detectedHumHz;
    j["powerSpectrum"] = profile.powerSpectrum;

    std::ofstream ofs(filePath, std::ios::binary | std::ios::trunc);
    if (!ofs.is_open()) {
        if (outError) *outError = "Failed to open profile file for writing: " + filePath.string();
        return false;
    }
    ofs << j.dump(2);
    ofs.close();
    return true;
}

bool loadNoiseProfile(const std::filesystem::path& filePath,
                      NoiseProfile& outProfile,
                      std::string* outError) {
    std::ifstream ifs(filePath, std::ios::binary);
    if (!ifs.is_open()) {
        if (outError) *outError = "Failed to open profile file: " + filePath.string();
        return false;
    }

    try {
        nlohmann::json j;
        ifs >> j;
        NoiseProfile p;
        p.name = j.value("name", filePath.stem().string());
        p.sampleRate = j.value("sampleRate", 48000.0);
        p.fftSize = j.value("fftSize", kFftSize);
        p.detectedHumHz = j.value("detectedHumHz", 0.0f);
        p.powerSpectrum = j.at("powerSpectrum").get<std::vector<float>>();
        if (!p.isValid()) {
            if (outError) *outError = "Loaded noise profile has invalid dimensions.";
            return false;
        }
        outProfile = std::move(p);
        return true;
    } catch (const std::exception& e) {
        if (outError) *outError = std::string("JSON parse error: ") + e.what();
        return false;
    }
}

std::vector<NoiseProfile> loadAllSavedNoiseProfiles() {
    std::vector<NoiseProfile> profiles;
    const auto dir = getNoiseProfilesDirectory();
    std::error_code ec;
    if (!std::filesystem::exists(dir, ec)) return profiles;

    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        if (!entry.is_regular_file()) continue;
        if (entry.path().extension() != ".json") continue;
        NoiseProfile p;
        if (loadNoiseProfile(entry.path(), p)) {
            profiles.push_back(std::move(p));
        }
    }
    std::sort(profiles.begin(), profiles.end(), [](const NoiseProfile& a, const NoiseProfile& b) {
        return a.name < b.name;
    });
    return profiles;
}

bool deleteSavedNoiseProfile(const std::string& profileName) {
    const auto dir = getNoiseProfilesDirectory();
    const auto filePath = dir / (sanitizeFilename(profileName) + ".json");
    std::error_code ec;
    return std::filesystem::remove(filePath, ec);
}

std::filesystem::path writeCleanedWavNextToProject(const std::filesystem::path& projectDir,
                                                   const std::string& originalRelOrAbsPath,
                                                   const juce::AudioBuffer<float>& buffer,
                                                   double sampleRate,
                                                   std::string& outRelativePath,
                                                   std::string* outError) {
    if (buffer.getNumSamples() <= 0 || buffer.getNumChannels() <= 0) {
        if (outError) *outError = "Cannot write empty audio buffer.";
        return {};
    }

    std::filesystem::path baseDir = projectDir;
    if (baseDir.empty()) {
        baseDir = std::filesystem::path(juce::File::getSpecialLocation(juce::File::tempDirectory).getFullPathName().toStdString())
                  / "AngelDaw_Unsaved";
    }

    const auto cleanedDir = baseDir / "recordings" / "cleaned";
    std::error_code ec;
    std::filesystem::create_directories(cleanedDir, ec);
    if (ec) {
        if (outError) *outError = "Failed to create directory: " + cleanedDir.string() + " (" + ec.message() + ")";
        return {};
    }

    std::filesystem::path origPath(originalRelOrAbsPath);
    std::string stem = origPath.stem().string();
    if (stem.empty()) stem = "audio";
    // Strip any prior _clean_<N> suffix so repeated cleanups don't nest endlessly
    const auto cleanTagPos = stem.rfind("_clean_");
    if (cleanTagPos != std::string::npos && cleanTagPos > 0) {
        bool allDigits = true;
        for (size_t i = cleanTagPos + 7; i < stem.size(); ++i) {
            if (!std::isdigit(static_cast<unsigned char>(stem[i]))) {
                allDigits = false;
                break;
            }
        }
        if (allDigits && cleanTagPos + 7 < stem.size()) {
            stem = stem.substr(0, cleanTagPos);
        }
    }

    int index = 1;
    std::filesystem::path outPath;
    std::string fileName;
    while (true) {
        fileName = stem + "_clean_" + std::to_string(index) + ".wav";
        outPath = cleanedDir / fileName;
        if (!std::filesystem::exists(outPath, ec)) {
            break;
        }
        ++index;
    }

    juce::WavAudioFormat wavFormat;
    juce::File outFile(outPath.string());
    std::unique_ptr<juce::FileOutputStream> stream(outFile.createOutputStream());
    if (!stream || !stream->openedOk()) {
        if (outError) *outError = "Failed to open WAV output stream: " + outPath.string();
        return {};
    }

    const double sr = std::max(8000.0, sampleRate);
    std::unique_ptr<juce::AudioFormatWriter> writer(
        wavFormat.createWriterFor(stream.get(), sr, static_cast<unsigned int>(buffer.getNumChannels()), 24, {}, 0));
    if (!writer) {
        if (outError) *outError = "Failed to create 24-bit WAV writer.";
        return {};
    }
    stream.release(); // writer owns stream

    if (!writer->writeFromAudioSampleBuffer(buffer, 0, buffer.getNumSamples())) {
        if (outError) *outError = "Failed to write audio samples to WAV file.";
        return {};
    }
    writer->flush();

    outRelativePath = projectDir.empty()
        ? outPath.string()
        : ("./recordings/cleaned/" + fileName);
    return outPath;
}

} // namespace angeldaw::cleanup
