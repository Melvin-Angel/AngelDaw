#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <vector>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>

namespace angeldaw {

/**
 * Dual-mode, zero-allocation real-time Vocal Pitch & Formant Shifter.
 * - LowLatency: ~10 ms TD-PSOLA for live tracking while recording.
 * - Standard: ~32 ms formant-preserving TD-PSOLA + ~21 ms pre-allocated cepstral
 *   spectral-envelope formant warper + automatic sibilance/unvoiced dry bypass.
 */
class VocalPitchShifter {
public:
    enum class QualityMode : int {
        LowLatency = 0,
        Standard = 1
    };

    void prepare(double sampleRate, int maxBlockSize);
    void reset() noexcept;

    void setQualityMode(QualityMode mode) noexcept;
    QualityMode getQualityMode() const noexcept { return mode_; }
    int getLatencySamples() const noexcept;

    /**
     * Process a stereo (or mono) block in-place.
     * Zero allocations, zero locks.
     */
    void processBlock(juce::AudioBuffer<float>& buffer,
                      int numSamples,
                      float detectedF0Hz,
                      float pitchRatio,
                      float formantSemitones,
                      bool preserveFormants,
                      bool isVoiced,
                      bool isSibilant,
                      float ratioSmoothMs = 2.5f) noexcept;

private:
    static constexpr int kRingSize = 16384;
    static constexpr int kRingMask = kRingSize - 1;

    static constexpr int kFftOrder = 10;
    static constexpr int kFftSize = 1 << kFftOrder; // 1024
    static constexpr int kHopSize = kFftSize / 4;   // 256 (75% overlap)
    static constexpr int kStftRingSize = 4096;
    static constexpr int kStftRingMask = kStftRingSize - 1;

    int getPsolaLatencySamples() const noexcept;
    void emitGrain(double readCenterPos, int64_t writeCenterPos, int halfWinSamples, float grainRate) noexcept;
    void processStftFormantFrame(int nCh, float formantAlpha, float detectedF0Hz) noexcept;

    double sampleRate_ = 48000.0;
    QualityMode mode_ = QualityMode::Standard;

    // Pre-allocated input, epoch-tracking sidechain & OLA output rings for TD-PSOLA
    std::vector<float> inRingL_;
    std::vector<float> inRingR_;
    std::vector<float> epochRing_;
    std::vector<float> outRingL_;
    std::vector<float> outRingR_;
    std::vector<float> normRing_;

    // 2-stage cascaded 1-pole LPF (~700 Hz) for jitter-free glottal epoch tracking
    float epochLp1_ = 0.0f;
    float epochLp2_ = 0.0f;

    static constexpr int kMaxMarks = 64;
    std::array<double, kMaxMarks> pitchMarks_{};
    int markWriteIdx_ = 0;
    int markCount_ = 0;
    int64_t nextExpectedMark_ = 0;

    int64_t writePos_ = 0;
    double synthCountdown_ = 0.0;
    float dryBlend_ = 0.0f; // 0 = wet, 1 = dry bypass (unvoiced/sibilance)
    float smoothedRatio_ = 1.0f;
    float smoothedFormant_ = 1.0f;

    // Pre-allocated STFT cepstral spectral-envelope formant warper (Standard mode)
    std::unique_ptr<juce::dsp::FFT> fft_;
    std::vector<float> hannWindow_;
    std::vector<float> cepLifter_;
    std::vector<float> stftInL_;
    std::vector<float> stftInR_;
    std::vector<float> stftOutL_;
    std::vector<float> stftOutR_;
    std::vector<float> stftNorm_;
    std::vector<float> fftWorkL_;
    std::vector<float> fftWorkR_;
    std::vector<float> cepWork_;
    std::vector<float> envOrig_;
    std::vector<float> binGain_;

    int64_t stftWritePos_ = 0;
    int stftHopCount_ = 0;
    float formantWet_ = 0.0f; // 0 = phase-aligned STFT bypass, 1 = cepstral warped
};

} // namespace angeldaw
