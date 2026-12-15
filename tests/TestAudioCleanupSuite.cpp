#include "../src/audio/native/cleanup/AudioCleanupDsp.h"
#include "../src/model/ProjectCommands.h"
#include "../src/model/ProjectModel.h"

#include <cmath>
#include <filesystem>
#include <iostream>
#include <random>
#include <vector>

#define REQUIRE(cond)                                                                      \
    do {                                                                                   \
        if (!(cond)) {                                                                     \
            std::cout << "REQUIRE failed at " << __FILE__ << ":" << __LINE__               \
                      << " -> " << #cond << std::endl;                                     \
            return 1;                                                                      \
        }                                                                                  \
    } while (false)

namespace {

constexpr double kPi = 3.14159265358979323846;

double measureToneAmplitude(const juce::AudioBuffer<float>& buf, int ch, double sampleRate, double freqHz, int startSample, int numSamples) {
    double sumCos = 0.0;
    double sumSin = 0.0;
    const float* ptr = buf.getReadPointer(ch, startSample);
    for (int i = 0; i < numSamples; ++i) {
        const double phase = 2.0 * kPi * freqHz * static_cast<double>(i) / sampleRate;
        sumCos += static_cast<double>(ptr[i]) * std::cos(phase);
        sumSin += static_cast<double>(ptr[i]) * std::sin(phase);
    }
    return 2.0 * std::sqrt(sumCos * sumCos + sumSin * sumSin) / static_cast<double>(numSamples);
}

double computeRms(const juce::AudioBuffer<float>& buf, int ch, int startSample, int numSamples) {
    double sumSq = 0.0;
    const float* ptr = buf.getReadPointer(ch, startSample);
    for (int i = 0; i < numSamples; ++i) {
        const double s = static_cast<double>(ptr[i]);
        sumSq += s * s;
    }
    return std::sqrt(sumSq / static_cast<double>(numSamples));
}

} // namespace

int main() {
    using namespace angeldaw;
    using namespace angeldaw::cleanup;

    std::cout << "[TestAudioCleanupSuite] Starting..." << std::endl;
    constexpr double sr = 48000.0;

    // -------------------------------------------------------------------------
    // Test 1: Quietest region detection & 50 Hz / 60 Hz hum auto-detection
    // -------------------------------------------------------------------------
    std::cout << "[1/6] Quietest region & 60 Hz hum detection..." << std::endl;
    {
        const int totalSamples = static_cast<int>(sr * 2.0); // 2 seconds
        juce::AudioBuffer<float> buf(1, totalSamples);
        for (int i = 0; i < totalSamples; ++i) {
            const double t = static_cast<double>(i) / sr;
            // Persistent 60 Hz + 120 Hz + 180 Hz hum throughout
            float s = 0.04f * static_cast<float>(std::sin(2.0 * kPi * 60.0 * t))
                    + 0.02f * static_cast<float>(std::sin(2.0 * kPi * 120.0 * t))
                    + 0.01f * static_cast<float>(std::sin(2.0 * kPi * 180.0 * t));
            // Vocal burst only in [0.0s .. 1.0s)
            if (i < static_cast<int>(sr * 1.0)) {
                s += 0.4f * static_cast<float>(std::sin(2.0 * kPi * 440.0 * t));
            }
            buf.setSample(0, i, s);
        }

        const auto quiet = findQuietestRegion(buf, sr, 450);
        REQUIRE(quiet.numSamples > 0);
        REQUIRE(quiet.startSample >= static_cast<int>(sr * 0.9));

        const auto prof = captureNoiseProfile(buf, sr, quiet.startSample, quiet.numSamples, "Test 60Hz");
        REQUIRE(prof.isValid());
        REQUIRE(prof.detectedHumHz == 60.0f);
    }

    // -------------------------------------------------------------------------
    // Test 2: Zero-phase 50 Hz hum notch removal preserves 1 kHz vocal tone
    // -------------------------------------------------------------------------
    std::cout << "[2/6] Zero-phase 50 Hz hum notch removal..." << std::endl;
    {
        const int totalSamples = static_cast<int>(sr * 2.0);
        juce::AudioBuffer<float> buf(2, totalSamples);
        for (int i = 0; i < totalSamples; ++i) {
            const double t = static_cast<double>(i) / sr;
            const float hum = 0.10f * static_cast<float>(std::sin(2.0 * kPi * 50.0 * t))
                            + 0.05f * static_cast<float>(std::sin(2.0 * kPi * 100.0 * t))
                            + 0.03f * static_cast<float>(std::sin(2.0 * kPi * 150.0 * t));
            const float vocal = 0.35f * static_cast<float>(std::sin(2.0 * kPi * 1000.0 * t));
            buf.setSample(0, i, hum + vocal);
            buf.setSample(1, i, hum + vocal);
        }

        const int measureStart = static_cast<int>(sr * 0.25);
        const int measureLen = static_cast<int>(sr * 1.5);
        const double pre50 = measureToneAmplitude(buf, 0, sr, 50.0, measureStart, measureLen);
        const double pre100 = measureToneAmplitude(buf, 0, sr, 100.0, measureStart, measureLen);
        const double pre1000 = measureToneAmplitude(buf, 0, sr, 1000.0, measureStart, measureLen);

        CleanupParams params;
        params.humRemovalEnabled = true;
        params.humMode = 1; // 50 Hz
        params.humHarmonics = 5;
        params.humQ = 40.0f;
        params.spectralDenoiseEnabled = false;

        processOffline(buf, sr, params, nullptr);

        const double post50 = measureToneAmplitude(buf, 0, sr, 50.0, measureStart, measureLen);
        const double post100 = measureToneAmplitude(buf, 0, sr, 100.0, measureStart, measureLen);
        const double post1000 = measureToneAmplitude(buf, 0, sr, 1000.0, measureStart, measureLen);

        const double atten50Db = 20.0 * std::log10(std::max(1e-9, post50) / pre50);
        const double atten100Db = 20.0 * std::log10(std::max(1e-9, post100) / pre100);
        const double loss1000Db = 20.0 * std::log10(post1000 / pre1000);

        REQUIRE(atten50Db < -20.0);
        REQUIRE(atten100Db < -20.0);
        REQUIRE(std::abs(loss1000Db) < 0.5);
    }

    // -------------------------------------------------------------------------
    // Test 3: Rumble HPF (75 Hz) attenuates 25 Hz rumble, preserves 440 Hz
    // -------------------------------------------------------------------------
    std::cout << "[3/6] Rumble HPF..." << std::endl;
    {
        const int totalSamples = static_cast<int>(sr * 1.5);
        juce::AudioBuffer<float> buf(1, totalSamples);
        for (int i = 0; i < totalSamples; ++i) {
            const double t = static_cast<double>(i) / sr;
            buf.setSample(0, i,
                          0.20f * static_cast<float>(std::sin(2.0 * kPi * 25.0 * t))
                          + 0.30f * static_cast<float>(std::sin(2.0 * kPi * 440.0 * t)));
        }

        const int mStart = static_cast<int>(sr * 0.25);
        const int mLen = static_cast<int>(sr * 1.0);
        const double pre25 = measureToneAmplitude(buf, 0, sr, 25.0, mStart, mLen);
        const double pre440 = measureToneAmplitude(buf, 0, sr, 440.0, mStart, mLen);

        CleanupParams params;
        params.humRemovalEnabled = false;
        params.rumbleHpfEnabled = true;
        params.rumbleHpfHz = 80.0f;
        params.spectralDenoiseEnabled = false;
        processOffline(buf, sr, params, nullptr);

        const double post25 = measureToneAmplitude(buf, 0, sr, 25.0, mStart, mLen);
        const double post440 = measureToneAmplitude(buf, 0, sr, 440.0, mStart, mLen);

        REQUIRE(20.0 * std::log10(std::max(1e-9, post25) / pre25) < -18.0);
        REQUIRE(std::abs(20.0 * std::log10(post440 / pre440)) < 0.5);
    }

    // -------------------------------------------------------------------------
    // Test 4: Spectral Denoise reduces broadband hiss while preserving 440 Hz
    // -------------------------------------------------------------------------
    std::cout << "[4/6] Spectral denoise..." << std::endl;
    {
        const int totalSamples = static_cast<int>(sr * 2.0);
        juce::AudioBuffer<float> buf(1, totalSamples);
        std::mt19937 rng(42);
        std::normal_distribution<float> dist(0.0f, 0.02f);

        for (int i = 0; i < totalSamples; ++i) {
            const double t = static_cast<double>(i) / sr;
            float s = dist(rng);
            if (i < static_cast<int>(sr * 1.0)) {
                s += 0.35f * static_cast<float>(std::sin(2.0 * kPi * 440.0 * t));
            }
            buf.setSample(0, i, s);
        }

        const auto quiet = findQuietestRegion(buf, sr, 450);
        const auto prof = captureNoiseProfile(buf, sr, quiet.startSample, quiet.numSamples, "Hiss Profile");
        REQUIRE(prof.isValid());

        const double preNoiseRms = computeRms(buf, 0, static_cast<int>(sr * 1.2), static_cast<int>(sr * 0.6));
        const double preTone = measureToneAmplitude(buf, 0, sr, 440.0, static_cast<int>(sr * 0.2), static_cast<int>(sr * 0.6));

        CleanupParams params;
        params.humRemovalEnabled = false;
        params.spectralDenoiseEnabled = true;
        params.reductionDb = 18.0f;
        params.sensitivity = 1.6f;
        params.smoothing = 0.5f;
        processOffline(buf, sr, params, &prof);

        const double postNoiseRms = computeRms(buf, 0, static_cast<int>(sr * 1.2), static_cast<int>(sr * 0.6));
        const double postTone = measureToneAmplitude(buf, 0, sr, 440.0, static_cast<int>(sr * 0.2), static_cast<int>(sr * 0.6));

        const double noiseReductionDb = 20.0 * std::log10(std::max(1e-9, postNoiseRms) / preNoiseRms);
        REQUIRE(noiseReductionDb < -10.0);
        REQUIRE(postTone > preTone * 0.85);
    }

    // -------------------------------------------------------------------------
    // Test 5: NoiseProfile JSON save/load round-trip
    // -------------------------------------------------------------------------
    std::cout << "[5/6] NoiseProfile JSON save/load..." << std::endl;
    {
        NoiseProfile p;
        p.name = "My Mic + Interface Test";
        p.sampleRate = 48000.0;
        p.fftSize = 2048;
        p.detectedHumHz = 50.0f;
        p.powerSpectrum.assign(1025, 0.00123f);
        p.powerSpectrum[10] = 0.5f;

        std::string err;
        REQUIRE(saveNoiseProfile(p, &err));

        const auto loadedAll = loadAllSavedNoiseProfiles();
        bool found = false;
        for (const auto& item : loadedAll) {
            if (item.name == p.name) {
                found = true;
                REQUIRE(item.detectedHumHz == 50.0f);
                REQUIRE(std::abs(item.powerSpectrum[10] - 0.5f) < 1e-5f);
            }
        }
        REQUIRE(found);
        REQUIRE(deleteSavedNoiseProfile(p.name));
    }

    // -------------------------------------------------------------------------
    // Test 6: Non-destructive WAV export + ProjectSnapshotCommand Undo/Redo
    // -------------------------------------------------------------------------
    std::cout << "[6/6] Non-destructive WAV export & Undo/Redo..." << std::endl;
    {
        const auto tempProject = std::filesystem::temp_directory_path() / "angeldaw_cleanup_test_proj";
        std::error_code ec;
        std::filesystem::remove_all(tempProject, ec);
        std::filesystem::create_directories(tempProject / "recordings", ec);

        juce::AudioBuffer<float> cleanBuf(2, 4800);
        cleanBuf.clear();
        for (int i = 0; i < 4800; ++i) {
            cleanBuf.setSample(0, i, 0.1f * static_cast<float>(std::sin(2.0 * kPi * 440.0 * i / sr)));
            cleanBuf.setSample(1, i, 0.1f * static_cast<float>(std::sin(2.0 * kPi * 440.0 * i / sr)));
        }

        std::string rel1, rel2, err;
        const auto path1 = writeCleanedWavNextToProject(tempProject, "./recordings/take1.wav", cleanBuf, sr, rel1, &err);
        if (path1.empty()) std::cout << "writeCleanedWavNextToProject 1 err: " << err << std::endl;
        REQUIRE(!path1.empty());
        REQUIRE(std::filesystem::exists(path1));
        REQUIRE(rel1 == "./recordings/cleaned/take1_clean_1.wav");

        const auto path2 = writeCleanedWavNextToProject(tempProject, "./recordings/take1.wav", cleanBuf, sr, rel2, &err);
        REQUIRE(!path2.empty());
        REQUIRE(std::filesystem::exists(path2));
        REQUIRE(rel2 == "./recordings/cleaned/take1_clean_2.wav");

        // Undo/Redo test on ProjectModel
        ProjectModel proj = ProjectModel::createBlankProject();
        auto& tr = proj.addTrack(TrackType::Audio, "Vocal");
        const std::string trackId = tr.id;
        AudioClip clip;
        clip.id = "clip_1";
        clip.name = "Take 1";
        clip.relativeFilePath = "./recordings/take1.wav";
        tr.audioClips.push_back(clip);

        const auto before = ProjectStateSnapshot::capture(proj);
        auto* foundTrack = proj.findTrackById(trackId);
        REQUIRE(foundTrack != nullptr && !foundTrack->audioClips.empty());
        foundTrack->audioClips.front().relativeFilePath = rel1;
        const auto after = ProjectStateSnapshot::capture(proj);

        proj.executeCommand(std::make_unique<ProjectSnapshotCommand>("Audio Cleanup", before, after));
        foundTrack = proj.findTrackById(trackId);
        REQUIRE(foundTrack != nullptr && foundTrack->audioClips.front().relativeFilePath == rel1);

        proj.undo();
        foundTrack = proj.findTrackById(trackId);
        REQUIRE(foundTrack != nullptr && foundTrack->audioClips.front().relativeFilePath == "./recordings/take1.wav");

        proj.redo();
        foundTrack = proj.findTrackById(trackId);
        REQUIRE(foundTrack != nullptr && foundTrack->audioClips.front().relativeFilePath == rel1);

        std::filesystem::remove_all(tempProject, ec);
    }

    std::cout << "TestAudioCleanupSuite: ALL TESTS PASSED" << std::endl;
    return 0;
}
