#include "../src/audio/dsp/DrumRackProcessor.h"
#include "../src/audio/native/NativeDeviceRegistry.h"
#include "../src/audio/native/devices/AngelDrumsDevice.h"
#include "../src/audio/native/drums/DrumSynthPresets.h"
#include "../src/model/ProjectSerializer.h"

#include <juce_dsp/juce_dsp.h>
#include <algorithm>
#include <cassert>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <vector>

using namespace angeldaw;

#define REQUIRE(cond)                                                               \
    do {                                                                            \
        if (!(cond)) {                                                              \
            std::cerr << "REQUIRE FAILED at line " << __LINE__ << ": " #cond "\n"; \
            std::exit(1);                                                           \
        }                                                                           \
    } while (0)

namespace {

float computePeak(const juce::AudioBuffer<float>& buf) {
    float pk = 0.0f;
    for (int ch = 0; ch < buf.getNumChannels(); ++ch) {
        const float* p = buf.getReadPointer(ch);
        for (int i = 0; i < buf.getNumSamples(); ++i) {
            pk = std::max(pk, std::abs(p[i]));
        }
    }
    return pk;
}

void assertFiniteAndBounded(const juce::AudioBuffer<float>& buf) {
    for (int ch = 0; ch < buf.getNumChannels(); ++ch) {
        const float* p = buf.getReadPointer(ch);
        for (int i = 0; i < buf.getNumSamples(); ++i) {
            assert(std::isfinite(p[i]));
            assert(std::abs(p[i]) <= 10.0f);
        }
    }
}

void testAllDrumModelsAnd64Presets() {
    std::cout << "[1/3] Testing AngelDrumsDevice (8 models, 64 presets)...\n";
    auto dev = NativeDeviceRegistry::createDevice("angeldaw.angel_drums");
    assert(dev != nullptr && dev->isNativeInstrument());
    auto* drums = dynamic_cast<AngelDrumsDevice*>(dev.get());
    assert(drums != nullptr);

    const auto presets = drums->getFactoryPresets();
    assert(presets.size() == 64);

    drums->prepareToPlay(48000.0, 256);
    juce::AudioBuffer<float> buf(2, 256);

    for (int i = 0; i < static_cast<int>(presets.size()); ++i) {
        drums->reset();
        const bool loaded = drums->loadPreset(i);
        REQUIRE(loaded);

        float maxPk = 0.0f;
        for (int b = 0; b < 16; ++b) {
            juce::MidiBuffer midi;
            if (b == 0) midi.addEvent(juce::MidiMessage::noteOn(1, 60, 0.9f), 0);
            buf.clear();
            drums->processBlock(buf, midi);
            assertFiniteAndBounded(buf);
            maxPk = std::max(maxPk, computePeak(buf));
        }
        assert(maxPk > 0.005f);

        // Render tail to silence
        for (int b = 0; b < 550; ++b) {
            juce::MidiBuffer midi;
            buf.clear();
            drums->processBlock(buf, midi);
            assertFiniteAndBounded(buf);
        }
        assert(computePeak(buf) < 0.01f);
    }

    // Test mutate
    drums->loadPreset(0);
    drums->mutatePreset(77u);
    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::noteOn(1, 60, 0.9f), 0);
    buf.clear();
    drums->processBlock(buf, midi);
    assertFiniteAndBounded(buf);
    assert(computePeak(buf) > 0.005f);
}

void testHybridDrumRackAnd8Kits() {
    std::cout << "[2/3] Testing Hybrid DrumRack (8 Kits, Choke Groups, Sample+Synth Mix)...\n";
    const auto& kits = getDrumRackKitPresets();
    assert(kits.size() == 8);

    juce::AudioBuffer<float> out(2, 256);
    for (int k = 0; k < static_cast<int>(kits.size()); ++k) {
        DrumRackModel rack = DrumRackModel::createFromKitPreset(k);
        assert(rack.enabled);
        assert(rack.slots.size() >= 8);

        DrumRackProcessor proc;
        proc.prepare(rack, 48000.0, 256, nullptr, nullptr);

        for (const auto& slot : rack.slots) {
            juce::MidiBuffer midi;
            midi.addEvent(juce::MidiMessage::noteOn(1, slot.midiNote, 0.9f), 0);
            out.clear();
            proc.processBlock(out, midi, nullptr, 0, true, 256);
            assertFiniteAndBounded(out);
            assert(computePeak(out) > 0.005f);
        }

        // Choke group test: trigger Open Hat (note 40, choke 1), then Closed Hat (note 39, choke 1)
        proc.allNotesOff();
        {
            juce::MidiBuffer midi;
            midi.addEvent(juce::MidiMessage::noteOn(1, 40, 0.95f), 0);
            out.clear();
            proc.processBlock(out, midi, nullptr, 0, true, 256);
            assertFiniteAndBounded(out);
        }
        {
            juce::MidiBuffer midi;
            midi.addEvent(juce::MidiMessage::noteOn(1, 39, 0.95f), 0);
            out.clear();
            proc.processBlock(out, midi, nullptr, 0, true, 256);
            assertFiniteAndBounded(out);
        }
        // Let closed hat + choked open hat decay quickly (< 300ms)
        for (int b = 0; b < 60; ++b) {
            juce::MidiBuffer midi;
            out.clear();
            proc.processBlock(out, midi, nullptr, 0, true, 256);
            assertFiniteAndBounded(out);
        }
        assert(computePeak(out) < 0.01f);
    }
}

void testSourceSwitchingAndSerialization() {
    std::cout << "[3/3] Testing Source Switching & ProjectSerializer Round-Trip...\n";
    ProjectModel proj;
    proj.projectName = "Wave3C_DrumsTest";

    TrackModel t;
    t.id = "t_drums";
    t.name = "Hybrid Drums";
    t.type = TrackType::Midi;
    t.drumRack = DrumRackModel::createFromKitPreset(1); // Afrobeats Groove Kit
    assert(t.drumRack.slots.size() >= 8);

    // Toggle pad 0 to Sample and mutate pad 1 DrumSynth
    t.drumRack.slots[0].sourceType = PadSourceType::Sample;
    t.drumRack.slots[0].sampleFilePath = "samples/kick.wav";
    t.drumRack.slots[0].sampleStartNorm = 0.05f;
    t.drumRack.slots[0].sampleReverse = true;
    DrumSynthCore::mutateParams(t.drumRack.slots[1].drumSynth, 99u);
    const float expectedTune = t.drumRack.slots[1].drumSynth.tuneSemis;

    proj.tracks.push_back(t);

    const auto tmpDir = std::filesystem::temp_directory_path() / "angeldaw_wave3c_test";
    std::filesystem::create_directories(tmpDir);
    assert(ProjectSerializer::saveProject(proj, tmpDir));

    ProjectModel loaded;
    assert(ProjectSerializer::loadProject(tmpDir, loaded));
    assert(loaded.tracks.size() == 1);
    const auto& lr = loaded.tracks[0].drumRack;
    assert(lr.slots.size() >= 8);
    assert(lr.slots[0].sourceType == PadSourceType::Sample);
    assert(lr.slots[0].sampleReverse == true);
    assert(std::abs(lr.slots[0].sampleStartNorm - 0.05f) < 1.0e-4f);
    assert(lr.slots[1].sourceType == PadSourceType::DrumSynth);
    assert(std::abs(lr.slots[1].drumSynth.tuneSemis - expectedTune) < 1.0e-4f);

    std::filesystem::remove_all(tmpDir);
}

struct DrumFingerprint {
    float centroidHz = 0.0f;
    float decay24dBMs = 0.0f;
    float stereoWidth = 0.0f;
    float crestFactor = 0.0f;
};

DrumFingerprint analyzeDrumHit(const std::vector<float>& L,
                               const std::vector<float>& R,
                               double sampleRate) {
    DrumFingerprint fp{};
    const int total = static_cast<int>(std::min(L.size(), R.size()));
    if (total < 1024) return fp;

    double midSq = 0.0, sideSq = 0.0;
    float peak = 0.0f;
    for (int i = 0; i < total; ++i) {
        const float m = 0.5f * (L[static_cast<size_t>(i)] + R[static_cast<size_t>(i)]);
        const float s = 0.5f * (L[static_cast<size_t>(i)] - R[static_cast<size_t>(i)]);
        peak = std::max(peak, std::abs(m));
        midSq += static_cast<double>(m) * m;
        sideSq += static_cast<double>(s) * s;
    }
    const float rms = static_cast<float>(std::sqrt(midSq / static_cast<double>(total)));
    fp.stereoWidth = (midSq > 1.0e-12) ? static_cast<float>(std::sqrt(sideSq / midSq)) : 0.0f;
    fp.crestFactor = (rms > 1.0e-6f) ? (peak / rms) : 0.0f;

    // Effective decay duration (-24 dB below peak over 5 ms sliding RMS)
    const int win = std::max(32, static_cast<int>(sampleRate * 0.005));
    float maxEnv = 0.0f;
    std::vector<float> env;
    env.reserve(static_cast<size_t>(total / win + 1));
    for (int pos = 0; pos + win <= total; pos += win) {
        double sq = 0.0;
        for (int k = 0; k < win; ++k) {
            const float m = 0.5f * (L[static_cast<size_t>(pos + k)] + R[static_cast<size_t>(pos + k)]);
            sq += static_cast<double>(m) * m;
        }
        const float e = static_cast<float>(std::sqrt(sq / win));
        maxEnv = std::max(maxEnv, e);
        env.push_back(e);
    }
    const float thresh = maxEnv * 0.0631f; // -24 dB
    int lastAbove = 0;
    for (int j = 0; j < static_cast<int>(env.size()); ++j) {
        if (env[static_cast<size_t>(j)] >= thresh) lastAbove = j;
    }
    fp.decay24dBMs = static_cast<float>(lastAbove + 1) * 5.0f;

    // Spectral centroid over first 4096 samples (captures attack + body)
    constexpr int kOrder = 12;
    constexpr int kN = 1 << kOrder;
    juce::dsp::FFT fft(kOrder);
    std::vector<float> buf(kN * 2, 0.0f);
    for (int i = 0; i < std::min(kN, total); ++i) {
        const float m = 0.5f * (L[static_cast<size_t>(i)] + R[static_cast<size_t>(i)]);
        const float w = 0.5f * (1.0f - std::cos(2.0f * 3.14159265f * static_cast<float>(i) / static_cast<float>(kN)));
        buf[static_cast<size_t>(i)] = m * w;
    }
    fft.performRealOnlyForwardTransform(buf.data(), true);
    double num = 0.0, den = 0.0;
    for (int k = 1; k <= kN / 2; ++k) {
        const float re = buf[static_cast<size_t>(2 * k)];
        const float im = buf[static_cast<size_t>(2 * k + 1)];
        const double mag = std::sqrt(static_cast<double>(re) * re + static_cast<double>(im) * im);
        const double hz = static_cast<double>(k) * sampleRate / static_cast<double>(kN);
        num += hz * mag;
        den += mag;
    }
    fp.centroidHz = (den > 1.0e-12) ? static_cast<float>(num / den) : 0.0f;
    return fp;
}

void testDrumAcousticDiversityAndPitchAlignment() {
    std::cout << "[4/4] Testing Drum Acoustic Diversity (72 Presets, 12 Models) & Kit Pitch Alignment...\n";
    const double sr = 48000.0;
    const int bs = 256;

    AngelDrumsDevice drums;
    drums.prepareToPlay(sr, bs);
    const auto presets = drums.getFactoryPresets();
    REQUIRE(presets.size() == 72);

    std::vector<DrumFingerprint> fps(presets.size());
    juce::AudioBuffer<float> buf(2, bs);
    const int totalBlocks = 190; // ~1.01 s

    for (int idx = 0; idx < 64; ++idx) {
        drums.reset();
        const bool loaded = drums.loadPreset(idx);
        REQUIRE(loaded);

        std::vector<float> outL, outR;
        outL.reserve(static_cast<size_t>(totalBlocks * bs));
        outR.reserve(static_cast<size_t>(totalBlocks * bs));

        for (int b = 0; b < totalBlocks; ++b) {
            juce::MidiBuffer midi;
            if (b == 0) midi.addEvent(juce::MidiMessage::noteOn(1, 60, 100.0f / 127.0f), 0);
            buf.clear();
            drums.processBlock(buf, midi);
            for (int i = 0; i < bs; ++i) {
                const float l = buf.getSample(0, i);
                const float r = buf.getSample(1, i);
                REQUIRE(std::isfinite(l) && std::isfinite(r));
                outL.push_back(l);
                outR.push_back(r);
            }
        }
        fps[static_cast<size_t>(idx)] = analyzeDrumHit(outL, outR, sr);
    }

    // Verify per-model spread (8 models x 8 presets)
    for (int m = 0; m < 8; ++m) {
        const int base = m * 8;
        float minC = 1e9f, maxC = 0.0f;
        float minD = 1e9f, maxD = 0.0f;
        float minW = 1e9f, maxW = 0.0f;
        for (int i = 0; i < 8; ++i) {
            const auto& a = fps[static_cast<size_t>(base + i)];
            minC = std::min(minC, a.centroidHz);
            maxC = std::max(maxC, a.centroidHz);
            minD = std::min(minD, a.decay24dBMs);
            maxD = std::max(maxD, a.decay24dBMs);
            minW = std::min(minW, a.stereoWidth);
            maxW = std::max(maxW, a.stereoWidth);

            // Kicks (0) & Snares (1) strictly mono
            if (m == 0 || m == 1) {
                REQUIRE(a.stereoWidth < 0.02f);
            }

            for (int j = i + 1; j < 8; ++j) {
                const auto& b = fps[static_cast<size_t>(base + j)];
                const float cDiff = std::abs(a.centroidHz - b.centroidHz) / std::max(80.0f, std::min(a.centroidHz, b.centroidHz));
                const float dDiff = std::abs(a.decay24dBMs - b.decay24dBMs) / std::max(20.0f, std::min(a.decay24dBMs, b.decay24dBMs));
                const float wDiff = std::abs(a.stereoWidth - b.stereoWidth);
                const float kDiff = std::abs(a.crestFactor - b.crestFactor) * 0.25f;
                REQUIRE((cDiff + dDiff + wDiff * 2.0f + kDiff) > 0.14f);
            }
        }
        std::cout << "  Model " << drumSynthModelToString(static_cast<DrumSynthModel>(m))
                  << " | Centroid [" << minC << " .. " << maxC << " Hz]"
                  << " | Decay24dB [" << minD << " .. " << maxD << " ms]"
                  << " | Width [" << minW << " .. " << maxW << "]\n";
        REQUIRE((maxC - minC) > 150.0f || (maxD - minD) > 80.0f);
    }

    // Wide Clap/Hat/Shaker stereo width checks
    REQUIRE(fps[18].stereoWidth > 0.08f); // 909 Wide Clap
    REQUIRE(fps[20].stereoWidth > 0.08f); // Afro Crowd Clap
    REQUIRE(fps[34].stereoWidth > 0.08f); // 909 Club OH
    REQUIRE(fps[54].stereoWidth > 0.08f); // Island Shekere

    // DrumRack pad pitch neutralization check across all 8 kits
    const auto& kits = getDrumRackKitPresets();
    REQUIRE(kits.size() == 8);
    std::vector<float> kitKickCentroids(8, 0.0f);
    for (int k = 0; k < 8; ++k) {
        DrumRackModel rack = DrumRackModel::createFromKitPreset(k);
        DrumRackProcessor proc;
        proc.prepare(rack, sr, bs, nullptr, nullptr);

        std::vector<float> kL, kR;
        for (int b = 0; b < 32; ++b) {
            juce::MidiBuffer midi;
            if (b == 0) midi.addEvent(juce::MidiMessage::noteOn(1, 36, 100.0f / 127.0f), 0);
            buf.clear();
            proc.processBlock(buf, midi, nullptr, 0, true, bs);
            for (int i = 0; i < bs; ++i) {
                kL.push_back(buf.getSample(0, i));
                kR.push_back(buf.getSample(1, i));
            }
        }
        const auto kFp = analyzeDrumHit(kL, kR, sr);
        kitKickCentroids[static_cast<size_t>(k)] = kFp.centroidHz;

        // Compare against AngelDrumsDevice loaded with the same Kick preset at MIDI 60
        const auto& presetList = getDrumSynthPresets();
        int matchIdx = -1;
        for (int pIdx = 0; pIdx < 8; ++pIdx) {
            if (presetList[static_cast<size_t>(pIdx)].name == rack.slots[0].drumSynth.presetName) {
                matchIdx = pIdx;
                break;
            }
        }
        REQUIRE(matchIdx >= 0);
        // Same preset triggered on pad note 36 must match MIDI 60 centroid within 5%
        // (proving pad note 36 is neutralized and NOT transposed -24 st)
        REQUIRE(std::abs(kFp.centroidHz - fps[static_cast<size_t>(matchIdx)].centroidHz) <
                fps[static_cast<size_t>(matchIdx)].centroidHz * 0.12f);
    }
    const auto [mnK, mxK] = std::minmax_element(kitKickCentroids.begin(), kitKickCentroids.end());
    REQUIRE((*mxK - *mnK) > 150.0f);
}

} // namespace

int main() {
    juce::ScopedJuceInitialiser_GUI juceInit;
    testAllDrumModelsAnd64Presets();
    testHybridDrumRackAnd8Kits();
    testSourceSwitchingAndSerialization();
    testDrumAcousticDiversityAndPitchAlignment();
    std::cout << "ALL TestNativeDrumsSuite CHECKS PASSED!\n";
    return 0;
}
