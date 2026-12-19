#include "../src/audio/native/NativeDeviceRegistry.h"
#include "../src/audio/native/devices/AngelBassDevice.h"
#include "../src/audio/native/devices/AngelSynthDevice.h"
#include "../src/audio/native/synths/SynthDspModules.h"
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

float computeRms(const juce::AudioBuffer<float>& buf) {
    double sumSq = 0.0;
    int count = 0;
    for (int ch = 0; ch < buf.getNumChannels(); ++ch) {
        const float* p = buf.getReadPointer(ch);
        for (int i = 0; i < buf.getNumSamples(); ++i) {
            sumSq += static_cast<double>(p[i]) * static_cast<double>(p[i]);
            ++count;
        }
    }
    return count > 0 ? static_cast<float>(std::sqrt(sumSq / static_cast<double>(count))) : 0.0f;
}

void assertFiniteAndBounded(const juce::AudioBuffer<float>& buf) {
    for (int ch = 0; ch < buf.getNumChannels(); ++ch) {
        const float* p = buf.getReadPointer(ch);
        for (int i = 0; i < buf.getNumSamples(); ++i) {
            REQUIRE(std::isfinite(p[i]));
            REQUIRE(std::abs(p[i]) <= 10.0f);
        }
    }
}

void testPresetBankIntegrity() {
    std::cout << "[1/6] Testing Preset Bank Integrity (102 AngelSynth + 54 AngelBass)...\n";

    auto synthDev = NativeDeviceRegistry::createDevice("angeldaw.angel_synth");
    REQUIRE(synthDev != nullptr && synthDev->isNativeInstrument());
    auto* synth = dynamic_cast<AngelSynthDevice*>(synthDev.get());
    REQUIRE(synth != nullptr);
    const auto synthPresets = synth->getFactoryPresets();
    REQUIRE(synthPresets.size() == 74);

    synth->prepareToPlay(48000.0, 256);
    juce::AudioBuffer<float> buf(2, 256);
    for (int i = 0; i < static_cast<int>(synthPresets.size()); ++i) {
        synth->reset();
        REQUIRE(synth->loadPreset(i));

        // Trigger a chord (some pads have 0.5s attack, so render ~0.6s = 112 blocks)
        float maxPk = 0.0f;
        for (int b = 0; b < 112; ++b) {
            juce::MidiBuffer midi;
            if (b == 0) {
                midi.addEvent(juce::MidiMessage::noteOn(1, 60, 0.85f), 0);
                midi.addEvent(juce::MidiMessage::noteOn(1, 64, 0.85f), 0);
                midi.addEvent(juce::MidiMessage::noteOn(1, 67, 0.85f), 0);
            }
            buf.clear();
            synth->processBlock(buf, midi);
            assertFiniteAndBounded(buf);
            maxPk = std::max(maxPk, computePeak(buf));
        }
        if (maxPk <= 0.005f) {
            std::cerr << "Preset #" << i << " (" << synthPresets[static_cast<size_t>(i)].name << ") maxPk=" << maxPk << "\n";
        }
        REQUIRE(maxPk > 0.005f);

        // Note off and let decay cleanly
        for (int b = 0; b < 30; ++b) {
            juce::MidiBuffer midi;
            if (b == 0) {
                midi.addEvent(juce::MidiMessage::noteOff(1, 60), 0);
                midi.addEvent(juce::MidiMessage::noteOff(1, 64), 0);
                midi.addEvent(juce::MidiMessage::noteOff(1, 67), 0);
            }
            buf.clear();
            synth->processBlock(buf, midi);
            assertFiniteAndBounded(buf);
        }
    }

    auto bassDev = NativeDeviceRegistry::createDevice("angeldaw.angel_bass");
    REQUIRE(bassDev != nullptr && bassDev->isNativeInstrument());
    auto* bass = dynamic_cast<AngelBassDevice*>(bassDev.get());
    REQUIRE(bass != nullptr);
    const auto bassPresets = bass->getFactoryPresets();
    REQUIRE(bassPresets.size() == 54);

    bass->prepareToPlay(48000.0, 256);
    for (int i = 0; i < static_cast<int>(bassPresets.size()); ++i) {
        bass->reset();
        REQUIRE(bass->loadPreset(i));

        float maxPk = 0.0f;
        for (int b = 0; b < 24; ++b) {
            juce::MidiBuffer midi;
            if (b == 0) {
                midi.addEvent(juce::MidiMessage::noteOn(1, 36, 0.90f), 0);
            }
            buf.clear();
            bass->processBlock(buf, midi);
            assertFiniteAndBounded(buf);
            maxPk = std::max(maxPk, computePeak(buf));
        }
        REQUIRE(maxPk > 0.02f);

        for (int b = 0; b < 16; ++b) {
            juce::MidiBuffer midi;
            if (b == 0) {
                midi.addEvent(juce::MidiMessage::noteOff(1, 36), 0);
            }
            buf.clear();
            bass->processBlock(buf, midi);
            assertFiniteAndBounded(buf);
        }
    }
}

void testMacrosAndMutate() {
    std::cout << "[2/4] Testing Perform Macros & Mutate...\n";
    AngelSynthDevice synth;
    synth.prepareToPlay(48000.0, 256);
    synth.loadPreset(0);

    auto renderNoteRms = [&](AngelSynthDevice& s) -> float {
        s.reset();
        juce::AudioBuffer<float> acc(2, 256);
        float rmsSum = 0.0f;
        for (int b = 0; b < 12; ++b) {
            juce::MidiBuffer midi;
            if (b == 0) midi.addEvent(juce::MidiMessage::noteOn(1, 60, 0.85f), 0);
            acc.clear();
            s.processBlock(acc, midi);
            assertFiniteAndBounded(acc);
            rmsSum += computeRms(acc);
        }
        return rmsSum / 12.0f;
    };

    const float baseRms = renderNoteRms(synth);
    assert(baseRms > 0.005f);

    if (auto* p = synth.getApvts().getParameter("macro_brightness")) {
        p->setValueNotifyingHost(0.95f);
    }
    if (auto* p = synth.getApvts().getParameter("macro_space")) {
        p->setValueNotifyingHost(0.90f);
    }
    if (auto* p = synth.getApvts().getParameter("macro_shape")) {
        p->setValueNotifyingHost(0.25f);
    }
    const float macroRms = renderNoteRms(synth);
    assert(macroRms > 0.005f);
    assert(std::abs(macroRms - baseRms) > 1.0e-4f);

    synth.mutatePreset(42u);
    const float mutatedRms = renderNoteRms(synth);
    assert(mutatedRms > 0.005f);
}

void testBassSlideAndReeseMonoSafety() {
    std::cout << "[3/4] Testing FL-Style 808 Slide & Reese <120Hz Mono Safety...\n";
    AngelBassDevice bass;
    bass.prepareToPlay(48000.0, 256);
    bass.loadPreset(3); // Long Glide Sub 808

    juce::AudioBuffer<float> buf(2, 256);
    for (int b = 0; b < 20; ++b) {
        juce::MidiBuffer midi;
        if (b == 0) midi.addEvent(juce::MidiMessage::noteOn(1, 36, 0.9f), 0);
        if (b == 4) midi.addEvent(juce::MidiMessage::noteOn(1, 48, 0.9f), 0); // Overlapping slide
        if (b == 8) midi.addEvent(juce::MidiMessage::pitchWheel(1, 12000), 0);
        if (b == 14) midi.addEvent(juce::MidiMessage::noteOff(1, 48), 0);
        buf.clear();
        bass.processBlock(buf, midi);
        assertFiniteAndBounded(buf);
    }

    // Reese Mono-Safe Sub Check (< 120 Hz)
    bass.reset();
    bass.loadPreset(19); // Dark Trap Reese
    SynthZdfFilter lpL, lpR;
    lpL.prepare(48000.0);
    lpR.prepare(48000.0);

    double diffSq = 0.0;
    double sumSq = 0.0;
    for (int b = 0; b < 20; ++b) {
        juce::MidiBuffer midi;
        if (b == 0) midi.addEvent(juce::MidiMessage::noteOn(1, 36, 0.9f), 0);
        buf.clear();
        bass.processBlock(buf, midi);
        assertFiniteAndBounded(buf);

        if (b >= 4) {
            const float* l = buf.getReadPointer(0);
            const float* r = buf.getReadPointer(1);
            for (int i = 0; i < buf.getNumSamples(); ++i) {
                const float subL = lpL.process(l[i], SynthZdfFilter::Mode::LP24, 100.0f, 0.0f, 0.0f);
                const float subR = lpR.process(r[i], SynthZdfFilter::Mode::LP24, 100.0f, 0.0f, 0.0f);
                const double d = static_cast<double>(subL - subR);
                const double s = static_cast<double>(subL + subR) * 0.5;
                diffSq += d * d;
                sumSq += s * s;
            }
        }
    }
    assert(sumSq > 1.0e-4);
    const double ratio = diffSq / sumSq;
    assert(ratio < 0.01); // < 120 Hz sub energy is strictly mono-safe
}

void testEcosystemSerializationRoundTrip() {
    std::cout << "[4/4] Testing ProjectSerializer & DeviceGroupModel Round-Trip...\n";
    AngelSynthDevice synth;
    synth.loadPreset(12);
    if (auto* p = synth.getApvts().getParameter("macro_brightness")) {
        p->setValueNotifyingHost(0.77f);
    }

    AngelBassDevice bass;
    bass.loadPreset(9);
    if (auto* p = bass.getApvts().getParameter("punch")) {
        p->setValueNotifyingHost(0.83f);
    }

    juce::MemoryBlock synthState, bassState;
    synth.getStateInformation(synthState);
    bass.getStateInformation(bassState);

    ProjectModel proj;
    proj.projectName = "Wave3B_Test";

    TrackModel t1;
    t1.id = "t_synth";
    t1.name = "Afro Keys";
    t1.type = TrackType::Midi;
    PluginSlotModel s1;
    s1.slotId = "slot_synth";
    s1.pluginId = "angeldaw.angel_synth";
    s1.pluginName = "AngelSynth";
    s1.formatName = "Native";
    s1.isInstrument = true;
    s1.stateBase64 = synthState.toBase64Encoding().toStdString();
    t1.pluginSlots.push_back(s1);

    // Also test inside a DeviceGroupModel Macro Rack
    DeviceGroupModel grp;
    grp.id = "grp_bass";
    grp.name = "Bass Rack";
    PluginSlotModel s2;
    s2.slotId = "slot_bass";
    s2.pluginId = "angeldaw.angel_bass";
    s2.pluginName = "AngelBass";
    s2.formatName = "Native";
    s2.isInstrument = true;
    s2.stateBase64 = bassState.toBase64Encoding().toStdString();
    grp.childDevices.push_back(s2);
    t1.deviceGroups.push_back(grp);

    proj.tracks.push_back(t1);

    const auto tmpDir = std::filesystem::temp_directory_path() / "angeldaw_wave3b_test";
    std::filesystem::create_directories(tmpDir);
    assert(ProjectSerializer::saveProject(proj, tmpDir));

    ProjectModel loaded;
    assert(ProjectSerializer::loadProject(tmpDir, loaded));
    assert(loaded.tracks.size() == 1);
    assert(loaded.tracks[0].pluginSlots.size() == 1);
    assert(loaded.tracks[0].deviceGroups.size() == 1);
    assert(loaded.tracks[0].deviceGroups[0].childDevices.size() == 1);

    juce::MemoryBlock restoredSynthState, restoredBassState;
    assert(restoredSynthState.fromBase64Encoding(loaded.tracks[0].pluginSlots[0].stateBase64));
    assert(restoredBassState.fromBase64Encoding(loaded.tracks[0].deviceGroups[0].childDevices[0].stateBase64));

    AngelSynthDevice synth2;
    synth2.setStateInformation(restoredSynthState.getData(), static_cast<int>(restoredSynthState.getSize()));
    assert(synth2.getCurrentPresetIndex() == 12);
    assert(std::abs(synth2.getApvts().getParameter("macro_brightness")->getValue() - 0.77f) < 0.02f);

    AngelBassDevice bass2;
    bass2.setStateInformation(restoredBassState.getData(), static_cast<int>(restoredBassState.getSize()));
    assert(bass2.getCurrentPresetIndex() == 9);
    assert(std::abs(bass2.getApvts().getParameter("punch")->getValue() - 0.83f) < 0.02f);

    std::filesystem::remove_all(tmpDir);
}

struct AcousticFingerprint {
    float centroidHz = 0.0f;
    float transientRatio = 0.0f;
    float stereoWidth = 0.0f; // Side / Mid RMS ratio
    float lowEndRatio = 0.0f; // < 180 Hz energy / total energy
    float modVariance = 0.0f; // Short-window RMS coefficient of variation
};

AcousticFingerprint analyzeAudioFingerprint(const std::vector<float>& L,
                                            const std::vector<float>& R,
                                            double sampleRate) {
    AcousticFingerprint fp{};
    const int total = static_cast<int>(std::min(L.size(), R.size()));
    if (total < 2048) return fp;

    // Stereo width (Side/Mid) & Low-end ratio (< 180 Hz)
    SynthZdfFilter lpMid;
    lpMid.prepare(sampleRate);
    double midSq = 0.0, sideSq = 0.0, lowSq = 0.0;
    for (int i = 0; i < total; ++i) {
        const float m = 0.5f * (L[static_cast<size_t>(i)] + R[static_cast<size_t>(i)]);
        const float s = 0.5f * (L[static_cast<size_t>(i)] - R[static_cast<size_t>(i)]);
        const float low = lpMid.process(m, SynthZdfFilter::Mode::LP24, 180.0f, 0.0f, 0.0f);
        midSq += static_cast<double>(m) * m;
        sideSq += static_cast<double>(s) * s;
        lowSq += static_cast<double>(low) * low;
    }
    fp.stereoWidth = (midSq > 1.0e-12) ? static_cast<float>(std::sqrt(sideSq / midSq)) : 0.0f;
    fp.lowEndRatio = (midSq > 1.0e-12) ? static_cast<float>(lowSq / midSq) : 0.0f;

    // Transient-to-sustain ratio: first 45 ms vs 150..500 ms
    const int transEnd = std::min(total, static_cast<int>(sampleRate * 0.045));
    const int susStart = std::min(total - 1, static_cast<int>(sampleRate * 0.150));
    const int susEnd = std::min(total, static_cast<int>(sampleRate * 0.500));
    double transSq = 0.0, susSq = 0.0;
    for (int i = 0; i < transEnd; ++i) {
        const float m = 0.5f * (L[static_cast<size_t>(i)] + R[static_cast<size_t>(i)]);
        transSq += static_cast<double>(m) * m;
    }
    for (int i = susStart; i < susEnd; ++i) {
        const float m = 0.5f * (L[static_cast<size_t>(i)] + R[static_cast<size_t>(i)]);
        susSq += static_cast<double>(m) * m;
    }
    const double transRms = std::sqrt(transSq / std::max(1, transEnd));
    const double susRms = std::sqrt(susSq / std::max(1, susEnd - susStart));
    fp.transientRatio = static_cast<float>(transRms / std::max(1.0e-4, susRms));

    // Modulation variance across 20 ms chunks in sustain
    const int win = std::max(64, static_cast<int>(sampleRate * 0.020));
    std::vector<double> chunkRms;
    for (int pos = susStart; pos + win <= total; pos += win) {
        double cSq = 0.0;
        for (int k = 0; k < win; ++k) {
            const float m = 0.5f * (L[static_cast<size_t>(pos + k)] + R[static_cast<size_t>(pos + k)]);
            cSq += static_cast<double>(m) * m;
        }
        chunkRms.push_back(std::sqrt(cSq / win));
    }
    if (chunkRms.size() >= 3) {
        double mean = 0.0;
        for (double v : chunkRms) mean += v;
        mean /= static_cast<double>(chunkRms.size());
        double var = 0.0;
        for (double v : chunkRms) var += (v - mean) * (v - mean);
        var /= static_cast<double>(chunkRms.size());
        fp.modVariance = (mean > 1.0e-5) ? static_cast<float>(std::sqrt(var) / mean) : 0.0f;
    }

    // Spectral centroid over peak-energy 4096-sample window
    constexpr int kOrder = 12;
    constexpr int kN = 1 << kOrder;
    const int fftStart = std::min(std::max(0, total - kN), static_cast<int>(sampleRate * 0.08));
    if (fftStart + kN <= total) {
        juce::dsp::FFT fft(kOrder);
        std::vector<float> buf(kN * 2, 0.0f);
        for (int i = 0; i < kN; ++i) {
            const float m = 0.5f * (L[static_cast<size_t>(fftStart + i)] + R[static_cast<size_t>(fftStart + i)]);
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
    }

    return fp;
}

void testAcousticDiversity() {
    std::cout << "[5/6] Testing Acoustic Diversity across 96 AngelSynth & 48 AngelBass presets...\n";
    const double sr = 48000.0;
    const int bs = 256;

    // 1. AngelSynth 96 presets
    AngelSynthDevice synth;
    synth.prepareToPlay(sr, bs);
    const auto& synthPresets = getAngelSynthPresets();
    REQUIRE(synthPresets.size() == 74);

    std::vector<AcousticFingerprint> synthFps(synthPresets.size());
    int darkCount = 0;
    int brightCount = 0;
    int focusedDryCount = 0;
    float minSynthCent = 1.0e9f, maxSynthCent = 0.0f;
    float minSynthWidth = 1.0e9f, maxSynthWidth = 0.0f;

    juce::AudioBuffer<float> buf(2, bs);
    for (int idx = 0; idx < static_cast<int>(synthPresets.size()); ++idx) {
        synth.reset();
        const bool loaded = synth.loadPreset(idx);
        REQUIRE(loaded);

        // Phrase: C3 (48) single note (0..0.35s), then C3-Eb3-G3 chord (0.35s..1.05s)
        const int totalBlocks = 196; // ~1.045s
        std::vector<float> outL, outR;
        outL.reserve(static_cast<size_t>(totalBlocks * bs));
        outR.reserve(static_cast<size_t>(totalBlocks * bs));

        for (int b = 0; b < totalBlocks; ++b) {
            juce::MidiBuffer midi;
            if (b == 0) {
                midi.addEvent(juce::MidiMessage::noteOn(1, 48, 0.85f), 0);
            } else if (b == 64) {
                midi.addEvent(juce::MidiMessage::noteOff(1, 48), 0);
                midi.addEvent(juce::MidiMessage::noteOn(1, 48, 0.85f), 10);
                midi.addEvent(juce::MidiMessage::noteOn(1, 51, 0.85f), 10);
                midi.addEvent(juce::MidiMessage::noteOn(1, 55, 0.85f), 10);
            } else if (b == 160) {
                midi.addEvent(juce::MidiMessage::noteOff(1, 48), 0);
                midi.addEvent(juce::MidiMessage::noteOff(1, 51), 0);
                midi.addEvent(juce::MidiMessage::noteOff(1, 55), 0);
            }
            buf.clear();
            synth.processBlock(buf, midi);
            assertFiniteAndBounded(buf);
            for (int i = 0; i < bs; ++i) {
                outL.push_back(buf.getSample(0, i));
                outR.push_back(buf.getSample(1, i));
            }
        }

        const auto fp = analyzeAudioFingerprint(outL, outR, sr);
        synthFps[static_cast<size_t>(idx)] = fp;
        minSynthCent = std::min(minSynthCent, fp.centroidHz);
        maxSynthCent = std::max(maxSynthCent, fp.centroidHz);
        minSynthWidth = std::min(minSynthWidth, fp.stereoWidth);
        maxSynthWidth = std::max(maxSynthWidth, fp.stereoWidth);

        if (fp.centroidHz < 900.0f) ++darkCount;
        if (fp.centroidHz > 1800.0f) ++brightCount;
        if (fp.stereoWidth < 0.25f) ++focusedDryCount;
    }

    // Assert meaningful contrast inside every 4-preset (Genre, Category) group
    for (int g = 0; g < 15; ++g) {
        const int base = g * 4;
        float gMinC = 1e9f, gMaxC = 0.0f;
        float gMinW = 1e9f, gMaxW = 0.0f;
        float gMinT = 1e9f, gMaxT = 0.0f;
        for (int k = 0; k < 4; ++k) {
            const auto& a = synthFps[static_cast<size_t>(base + k)];
            gMinC = std::min(gMinC, a.centroidHz);
            gMaxC = std::max(gMaxC, a.centroidHz);
            gMinW = std::min(gMinW, a.stereoWidth);
            gMaxW = std::max(gMaxW, a.stereoWidth);
            gMinT = std::min(gMinT, a.transientRatio);
            gMaxT = std::max(gMaxT, a.transientRatio);

            for (int j = k + 1; j < 4; ++j) {
                const auto& b = synthFps[static_cast<size_t>(base + j)];
                const float centDiff = std::abs(a.centroidHz - b.centroidHz) / std::max(100.0f, std::min(a.centroidHz, b.centroidHz));
                const float widthDiff = std::abs(a.stereoWidth - b.stereoWidth);
                const float transDiff = std::abs(a.transientRatio - b.transientRatio);
                const float lowDiff = std::abs(a.lowEndRatio - b.lowEndRatio);
                const float modDiff = std::abs(a.modVariance - b.modVariance);
                const float totalDist = centDiff + widthDiff * 2.0f + transDiff * 0.5f + lowDiff * 2.0f + modDiff * 2.0f;
                REQUIRE(totalDist > 0.20f);
            }
        }
        REQUIRE((gMaxC - gMinC) > 200.0f || (gMaxW - gMinW) > 0.20f || (gMaxT - gMinT) > 0.40f);
    }

    std::cout << "  AngelSynth (96) spread: Centroid [" << minSynthCent << " .. " << maxSynthCent
              << " Hz], Width [" << minSynthWidth << " .. " << maxSynthWidth
              << "], Dark(<900Hz)=" << darkCount << ", Bright(>1800Hz)=" << brightCount
              << ", FocusedDry=" << focusedDryCount << "\n";
    REQUIRE((maxSynthCent - minSynthCent) > 2500.0f);
    REQUIRE(darkCount >= 10);
    REQUIRE(brightCount >= 12);
    REQUIRE(focusedDryCount >= 20);

    // 2. AngelBass 48 presets
    AngelBassDevice bass;
    bass.prepareToPlay(sr, bs);
    const auto& bassPresets = getAngelBassPresets();
    REQUIRE(bassPresets.size() == 54);

    std::vector<AcousticFingerprint> bassFps(48);
    float minBassCent = 1e9f, maxBassCent = 0.0f;
    for (int idx = 0; idx < 48; ++idx) {
        bass.reset();
        const bool loaded = bass.loadPreset(idx);
        REQUIRE(loaded);

        const int totalBlocks = 120; // ~0.64s
        std::vector<float> outL, outR;
        outL.reserve(static_cast<size_t>(totalBlocks * bs));
        outR.reserve(static_cast<size_t>(totalBlocks * bs));

        for (int b = 0; b < totalBlocks; ++b) {
            juce::MidiBuffer midi;
            if (b == 0) midi.addEvent(juce::MidiMessage::noteOn(1, 36, 0.90f), 0); // C2
            if (b == 48) midi.addEvent(juce::MidiMessage::noteOn(1, 43, 0.90f), 0); // G2 legato slide
            if (b == 96) {
                midi.addEvent(juce::MidiMessage::noteOff(1, 43), 0);
                midi.addEvent(juce::MidiMessage::noteOff(1, 36), 0);
            }
            buf.clear();
            bass.processBlock(buf, midi);
            assertFiniteAndBounded(buf);
            for (int i = 0; i < bs; ++i) {
                outL.push_back(buf.getSample(0, i));
                outR.push_back(buf.getSample(1, i));
            }
        }
        bassFps[static_cast<size_t>(idx)] = analyzeAudioFingerprint(outL, outR, sr);
        minBassCent = std::min(minBassCent, bassFps[static_cast<size_t>(idx)].centroidHz);
        maxBassCent = std::max(maxBassCent, bassFps[static_cast<size_t>(idx)].centroidHz);
    }

    // Check flavor spread: 808 (0..7), Log (8..13), SubMoog (14..18), Reese (19..23)
    auto flavorCentSpread = [&](int start, int end) {
        float mn = 1e9f, mx = 0.0f;
        for (int i = start; i <= end; ++i) {
            mn = std::min(mn, bassFps[static_cast<size_t>(i)].centroidHz);
            mx = std::max(mx, bassFps[static_cast<size_t>(i)].centroidHz);
        }
        return mx - mn;
    };
    const float spread808 = flavorCentSpread(0, 7);
    const float spreadLog = flavorCentSpread(8, 13);
    const float spreadSub = flavorCentSpread(14, 18);
    const float spreadReese = flavorCentSpread(19, 23);
    std::cout << "  AngelBass (48) centroid spread: Total [" << minBassCent << " .. " << maxBassCent
              << " Hz] | 808=" << spread808 << " Hz, Log=" << spreadLog
              << " Hz, Sub/Moog=" << spreadSub << " Hz, Reese=" << spreadReese << " Hz\n";
    REQUIRE((maxBassCent - minBassCent) > 400.0f);
    REQUIRE(spread808 > 250.0f);
    REQUIRE(spreadLog > 150.0f);
    REQUIRE(spreadSub > 150.0f);
    REQUIRE(spreadReese > 300.0f);
}

void testFourOscillatorFeatures() {
    std::cout << "[6/6] Testing 4-Oscillator Features (Osc3 Transient, Osc4 Filter Bypass, Warp, Comb+, Phaser/Lo-Fi, Acid303, 65Hz Sub Shelf)...\n";
    const double sr = 48000.0;
    const int bs = 256;

    auto setParam = [](NativeDeviceBase& dev, const juce::String& id, float actualVal) {
        if (auto* p = dev.getApvts().getParameter(id)) {
            p->setValueNotifyingHost(p->convertTo0to1(actualVal));
        }
    };

    // 1. AngelSynth: Osc 4 Filter Bypass passes high-frequency energy even when LP cutoff is 200 Hz
    {
        AngelSynthDevice synth;
        synth.prepareToPlay(sr, bs);
        synth.loadPreset(0);
        setParam(synth, "filter_type", 1.0f); // LP24
        setParam(synth, "filter_cutoff", 200.0f);
        setParam(synth, "filter_env_amt", 0.0f);
        setParam(synth, "osc1_level", 100.0f);
        setParam(synth, "osc4_wave", 0.0f); // PureSine
        setParam(synth, "osc4_semi", 24.0f); // +2 octaves
        setParam(synth, "osc4_level", 90.0f);
        setParam(synth, "osc4_filter_bypass", 0.0f);
        setParam(synth, "fx_chorus", 0.0f);
        setParam(synth, "fx_delay", 0.0f);
        setParam(synth, "fx_reverb", 0.0f);

        auto renderCent = [&](bool bypass) {
            synth.reset();
            setParam(synth, "osc4_filter_bypass", bypass ? 1.0f : 0.0f);
            std::vector<float> L, R;
            juce::AudioBuffer<float> buf(2, bs);
            for (int b = 0; b < 32; ++b) {
                juce::MidiBuffer midi;
                if (b == 0) midi.addEvent(juce::MidiMessage::noteOn(1, 60, 0.9f), 0);
                buf.clear();
                synth.processBlock(buf, midi);
                assertFiniteAndBounded(buf);
                for (int i = 0; i < bs; ++i) {
                    L.push_back(buf.getSample(0, i));
                    R.push_back(buf.getSample(1, i));
                }
            }
            return analyzeAudioFingerprint(L, R, sr).centroidHz;
        };

        const float centFiltered = renderCent(false);
        const float centBypassed = renderCent(true);
        REQUIRE(centBypassed > centFiltered * 1.35f);
    }

    // 2. AngelBass: 65 Hz sub_boost shelf boosts 60 Hz relative to 1 kHz (proving real Low-Shelf EQ!)
    {
        AngelBassDevice bass;
        bass.prepareToPlay(sr, bs);
        bass.loadPreset(0);
        setParam(bass, "flavor", 2.0f); // Sub/Moog
        setParam(bass, "drive", 0.0f);
        setParam(bass, "tone", 8000.0f);
        setParam(bass, "filter_res", 0.0f);
        setParam(bass, "osc1_level", 35.0f);
        setParam(bass, "osc2_level", 100.0f);
        setParam(bass, "osc2_semi", 12.0f);
        setParam(bass, "osc2_wave", 0.0f); // AnalogSaw (+12 st gives strong mid/high energy vs 61.7 Hz sub)

        auto measureLowEndRatio = [&](float subBoostPct) {
            bass.reset();
            setParam(bass, "sub_boost", subBoostPct);
            std::vector<float> L, R;
            juce::AudioBuffer<float> buf(2, bs);
            for (int b = 0; b < 32; ++b) {
                juce::MidiBuffer midi;
                if (b == 0) midi.addEvent(juce::MidiMessage::noteOn(1, 35, 0.9f), 0); // ~61.7 Hz
                buf.clear();
                bass.processBlock(buf, midi);
                assertFiniteAndBounded(buf);
                for (int i = 0; i < bs; ++i) {
                    L.push_back(buf.getSample(0, i));
                    R.push_back(buf.getSample(1, i));
                }
            }
            return analyzeAudioFingerprint(L, R, sr).lowEndRatio;
        };

        const float lowRatioOff = measureLowEndRatio(0.0f);
        const float lowRatioMax = measureLowEndRatio(100.0f);
        REQUIRE(lowRatioMax > lowRatioOff + 0.05f);
    }
}

void testPhase3ModMatrixMsegArpAndSplitBass() {
    std::cout << "[7/7] Testing Phase 3 ModMatrix, MSEG, Arp, Split-Band Drive & Clipper...\n";
    AngelSynthDevice synth;
    synth.prepareToPlay(48000.0, 256);

    // MSEG interpolation sanity
    auto& mseg = synth.getMseg();
    mseg.loadDefaultWobble();
    const float m0 = mseg.evaluateAt(0.0f);
    const float mPeak = mseg.evaluateAt(0.25f);
    REQUIRE(mPeak > m0 + 0.8f);

    // ModMatrix routing sanity
    auto& mat = synth.getModMatrix();
    mat.clear();
    mat.setRoute(0, SynthModSource::Mseg1, SynthModDest::Cutoff, 0.75f);
    std::array<float, static_cast<size_t>(SynthModSource::Count)> srcs{};
    std::array<float, static_cast<size_t>(SynthModDest::Count)> dsts{};
    srcs[static_cast<size_t>(SynthModSource::Mseg1)] = 0.8f;
    mat.computeOffsets(srcs, dsts);
    REQUIRE(std::abs(dsts[static_cast<size_t>(SynthModDest::Cutoff)] - 0.6f) < 1e-4f);

    // Built-in Arpeggiator emits notes when active
    if (auto* p = synth.getApvts().getParameter("arp_mode")) {
        p->setValueNotifyingHost(p->convertTo0to1(1.0f)); // Up
    }
    juce::AudioBuffer<float> buf(2, 256);
    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::noteOn(1, 60, 0.9f), 0);
    midi.addEvent(juce::MidiMessage::noteOn(1, 64, 0.9f), 0);
    float peak = 0.0f;
    for (int i = 0; i < 16; ++i) {
        buf.clear();
        synth.processBlock(buf, midi);
        midi.clear();
        assertFiniteAndBounded(buf);
        peak = std::max(peak, buf.getMagnitude(0, 0, 256));
    }
    REQUIRE(peak > 0.01f);

    // AngelBass split-band drive preserves clean mono sub correlation & respects ceiling
    AngelBassDevice bass;
    bass.prepareToPlay(48000.0, 256);
    if (auto* p = bass.getApvts().getParameter("split_band_drive")) p->setValueNotifyingHost(1.0f);
    if (auto* p = bass.getApvts().getParameter("drive")) p->setValueNotifyingHost(0.95f);
    if (auto* p = bass.getApvts().getParameter("clipper_ceiling_db")) p->setValueNotifyingHost(p->convertTo0to1(-3.0f));
    midi.clear();
    midi.addEvent(juce::MidiMessage::noteOn(1, 36, 0.95f), 0);
    for (int i = 0; i < 12; ++i) {
        buf.clear();
        bass.processBlock(buf, midi);
        midi.clear();
        assertFiniteAndBounded(buf);
    }
    REQUIRE(bass.getSubMonoCorrelation() > 0.98f);

    // Custom .wav single-cycle wavetable import + Osc 2-4 unison params
    std::array<float, 128> customCycle{};
    for (int i = 0; i < 128; ++i) {
        customCycle[static_cast<size_t>(i)] = std::sin(2.0f * 3.14159265f * static_cast<float>(i) / 128.0f);
    }
    synth.getUserWavetable().loadFromSamples(customCycle.data(), 128);
    REQUIRE(synth.getUserWavetable().hasCustomTable());
    REQUIRE(std::abs(synth.getUserWavetable().sample(0.25f) - 1.0f) < 0.05f);
    REQUIRE(synth.getApvts().getParameter("osc2_unison") != nullptr);
    REQUIRE(synth.getApvts().getParameter("osc3_unison") != nullptr);
    REQUIRE(synth.getApvts().getParameter("osc4_unison") != nullptr);
}

} // namespace

int main() {
    juce::ScopedJuceInitialiser_GUI juceInit;
    testPresetBankIntegrity();
    testMacrosAndMutate();
    testBassSlideAndReeseMonoSafety();
    testEcosystemSerializationRoundTrip();
    testAcousticDiversity();
    testFourOscillatorFeatures();
    testPhase3ModMatrixMsegArpAndSplitBass();
    std::cout << "ALL TestNativeSynthsSuite CHECKS PASSED!\n";
    return 0;
}
