#pragma once

#include <filesystem>
#include <string>
#include <vector>
#include <juce_audio_basics/juce_audio_basics.h>

namespace angeldaw::cleanup {

struct NoiseProfile {
    std::string name = "Untitled Profile";
    double sampleRate = 48000.0;
    int fftSize = 2048;
    float detectedHumHz = 0.0f;            // 0.0f = none, 50.0f, or 60.0f
    std::vector<float> powerSpectrum;      // size == fftSize / 2 + 1 (1025 bins)

    bool isValid() const noexcept {
        return sampleRate > 0.0 && fftSize == 2048
            && powerSpectrum.size() == static_cast<size_t>(fftSize / 2 + 1);
    }
};

struct CleanupParams {
    // Stage 1: Zero-Phase Hum & Rumble Removal
    bool humRemovalEnabled = true;
    int humMode = 0;                       // 0 = Auto (50/60 Hz), 1 = 50 Hz (EU), 2 = 60 Hz (US)
    int humHarmonics = 5;                  // 1..6 (e.g., 50, 100, 150, 200, 250 Hz)
    float humQ = 40.0f;                    // 20.0f..60.0f (tight Q preserves vocals)
    bool rumbleHpfEnabled = false;
    float rumbleHpfHz = 75.0f;             // 40.0f..120.0f (zero-phase 2nd-order Butterworth HPF)

    // Stage 2: Spectral Noise Reduction (STFT Wiener / Soft-Gate)
    bool spectralDenoiseEnabled = true;
    float reductionDb = 16.0f;             // 0.0f..30.0f (max attenuation floor)
    float sensitivity = 1.4f;              // 0.5f..3.0f (noise threshold multiplier)
    float smoothing = 0.5f;                // 0.0f..1.0f (2D time-frequency mask smoothing)
};

struct QuietRegion {
    int startSample = 0;
    int numSamples = 0;
};

/**
 * Slides a window across the buffer to locate the quietest non-silent region
 * suitable for automatic noise-floor profiling.
 */
QuietRegion findQuietestRegion(const juce::AudioBuffer<float>& buffer,
                               double sampleRate,
                               int windowMs = 450);

/**
 * Captures an averaged power-spectrum noise profile from [startSample, startSample + numSamples)
 * using a 2048-point Hann-windowed STFT (75% overlap) and detects 50/60 Hz mains hum.
 */
NoiseProfile captureNoiseProfile(const juce::AudioBuffer<float>& buffer,
                                 double sampleRate,
                                 int startSample,
                                 int numSamples,
                                 const std::string& profileName = "Captured Profile");

/**
 * Detects whether a NoiseProfile contains a 50 Hz or 60 Hz mains hum fundamental.
 * Returns 50.0f, 60.0f, or 0.0f if no significant hum is present.
 */
float detectHumFundamentalHz(const NoiseProfile& profile);

/**
 * Runs the 2-stage offline cleanup pipeline in-place on `buffer`:
 *   Stage 1: Zero-phase (forward-backward) Butterworth rumble HPF + harmonic hum notches.
 *   Stage 2: STFT Wiener / soft-gate spectral noise reduction with 2D mask smoothing.
 */
void processOffline(juce::AudioBuffer<float>& buffer,
                    double sampleRate,
                    const CleanupParams& params,
                    const NoiseProfile* profile);

/**
 * Returns the directory where reusable noise profiles are persisted as JSON.
 */
std::filesystem::path getNoiseProfilesDirectory();

bool saveNoiseProfile(const NoiseProfile& profile, std::string* outError = nullptr);
bool loadNoiseProfile(const std::filesystem::path& filePath,
                      NoiseProfile& outProfile,
                      std::string* outError = nullptr);
std::vector<NoiseProfile> loadAllSavedNoiseProfiles();
bool deleteSavedNoiseProfile(const std::string& profileName);

/**
 * Non-destructively writes a 24-bit WAV file to:
 *   <projectDir>/recordings/cleaned/<originalStem>_clean_<index>.wav
 * Never overwrites existing files. Sets `outRelativePath` to
 *   "./recordings/cleaned/<originalStem>_clean_<index>.wav" (when projectDir is non-empty).
 */
std::filesystem::path writeCleanedWavNextToProject(const std::filesystem::path& projectDir,
                                                   const std::string& originalRelOrAbsPath,
                                                   const juce::AudioBuffer<float>& buffer,
                                                   double sampleRate,
                                                   std::string& outRelativePath,
                                                   std::string* outError = nullptr);

} // namespace angeldaw::cleanup
