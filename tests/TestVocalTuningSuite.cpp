#include "../src/audio/native/NativeDeviceRegistry.h"
#include "../src/audio/native/devices/AngelTuneDevice.h"
#include "../src/audio/native/pitch/PitchDetector.h"
#include "../src/audio/native/pitch/VocalNoteAnalyzer.h"
#include "../src/model/ProjectSerializer.h"

#include <juce_dsp/juce_dsp.h>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <vector>

#define REQUIRE(cond) do { \
    if (!(cond)) { \
        std::cerr << "REQUIRE FAILED at " << __FILE__ << ":" << __LINE__ << " -> " #cond "\n"; \
        std::exit(1); \
    } \
} while (0)

using namespace angeldaw;

namespace {

constexpr double kTwoPi = 6.28318530717958647692;

void testPitchDetectorAccuracyAndUnvoiced() {
    std::cout << "[1/4] Testing PitchDetector (220 Hz, 329.63 Hz, 440 Hz within +-5 cents & noise unvoiced)...\n";
    const double sr = 48000.0;
    PitchDetector det;
    det.prepare(sr, PitchDetector::WindowMode::HighPrecision);
    const int n = det.getWindowSize();

    auto checkTone = [&](float freqHz) {
        std::vector<float> buf(static_cast<size_t>(n));
        for (int i = 0; i < n; ++i) {
            buf[static_cast<size_t>(i)] = 0.6f * std::sin(static_cast<float>(kTwoPi * freqHz * i / sr));
        }
        const PitchFrame pf = det.detectFrame(buf.data(), n);
        REQUIRE(pf.isVoiced);
        const float expectedMidi = PitchDetector::hzToMidi(freqHz);
        const float errCents = std::abs(pf.midiFloat - expectedMidi) * 100.0f;
        REQUIRE(errCents <= 5.0f);
    };

    checkTone(220.0f);
    checkTone(329.62756f);
    checkTone(440.0f);

    // LowLatency mode accuracy down to 110 Hz
    PitchDetector detLow;
    detLow.prepare(sr, PitchDetector::WindowMode::LowLatency);
    const int nLow = detLow.getWindowSize();
    for (float f : { 110.0f, 220.0f, 440.0f }) {
        std::vector<float> buf(static_cast<size_t>(nLow));
        for (int i = 0; i < nLow; ++i) {
            buf[static_cast<size_t>(i)] = 0.6f * std::sin(static_cast<float>(kTwoPi * f * i / sr));
        }
        const PitchFrame pf = detLow.detectFrame(buf.data(), nLow);
        REQUIRE(pf.isVoiced);
        REQUIRE(std::abs(pf.midiFloat - PitchDetector::hzToMidi(f)) * 100.0f <= 5.0f);
    }

    // White noise -> unvoiced
    std::vector<float> noise(static_cast<size_t>(n));
    uint32_t rng = 0x12345678u;
    for (int i = 0; i < n; ++i) {
        rng = rng * 1664525u + 1013904223u;
        noise[static_cast<size_t>(i)] = 0.5f * (static_cast<float>(static_cast<int32_t>(rng)) / 2147483648.0f);
    }
    det.reset();
    const PitchFrame nf = det.detectFrame(noise.data(), n);
    REQUIRE(!nf.isVoiced);
}

void testAngelTuneDeviceScaleLockAndModes() {
    std::cout << "[2/4] Testing AngelTuneDevice (Low Latency 14ms, Standard PDC, Scale Lock & Formant/Octave)...\n";
    auto dev = NativeDeviceRegistry::createDevice("angeldaw.angel_tune");
    REQUIRE(dev != nullptr);
    auto* tune = dynamic_cast<AngelTuneDevice*>(dev.get());
    REQUIRE(tune != nullptr);

    const double sr = 48000.0;
    const int bs = 256;
    tune->prepareToPlay(sr, bs);

    // Low Latency mode check (< 12 ms) + hard-tune output pitch verification (452 Hz -> 440 Hz)
    if (auto* p = tune->getApvts().getParameter("quality_mode")) p->setValueNotifyingHost(0.0f);
    if (auto* p = tune->getApvts().getParameter("retune_ms")) p->setValueNotifyingHost(0.0f);
    if (auto* p = tune->getApvts().getParameter("flex_tune")) p->setValueNotifyingHost(0.0f);
    if (auto* p = tune->getApvts().getParameter("humanize")) p->setValueNotifyingHost(0.0f);
    if (auto* p = tune->getApvts().getParameter("smoothing")) p->setValueNotifyingHost(0.0f);
    juce::AudioBuffer<float> buf(2, bs);
    juce::MidiBuffer midi;
    MusicalContext ctx{ sr, 120.0, 0.0, true, 4, 4, 0, static_cast<int>(ScaleType::Major) }; // C Major

    std::vector<float> outLow;
    double phase = 0.0;
    for (int b = 0; b < 32; ++b) {
        for (int i = 0; i < bs; ++i) {
            const float s = 0.5f * static_cast<float>(std::sin(phase));
            phase += kTwoPi * 452.0 / sr; // A4 + ~47 cents
            buf.setSample(0, i, s);
            buf.setSample(1, i, s);
        }
        tune->setMusicalContext(ctx);
        tune->processBlock(buf, midi);
        for (int i = 0; i < bs; ++i) {
            REQUIRE(std::isfinite(buf.getSample(0, i)));
            REQUIRE(std::abs(buf.getSample(0, i)) <= 4.0f);
            outLow.push_back(buf.getSample(0, i));
        }
    }
    const auto telLow = tune->getTuneTelemetry();
    REQUIRE(telLow.latencyMs >= 12.0f && telLow.latencyMs <= 16.0f);
    REQUIRE(telLow.isVoiced);
    REQUIRE(std::abs(telLow.targetMidi - 69.0f) < 0.01f); // Snapped to A4

    PitchDetector verifyDet;
    verifyDet.prepare(sr, PitchDetector::WindowMode::HighPrecision);
    const PitchFrame lowOutPf = verifyDet.detectFrame(
        outLow.data() + outLow.size() - verifyDet.getWindowSize(),
        verifyDet.getWindowSize());
    REQUIRE(lowOutPf.isVoiced);
    REQUIRE(std::abs(lowOutPf.midiFloat - 69.0f) * 100.0f < 25.0f);

    // Standard mode hard-tune output pitch verification (452 Hz -> 440 Hz)
    if (auto* p = tune->getApvts().getParameter("quality_mode")) p->setValueNotifyingHost(1.0f);
    std::vector<float> outStd;
    for (int b = 0; b < 32; ++b) {
        for (int i = 0; i < bs; ++i) {
            const float s = 0.5f * static_cast<float>(std::sin(phase));
            phase += kTwoPi * 452.0 / sr;
            buf.setSample(0, i, s);
            buf.setSample(1, i, s);
        }
        tune->setMusicalContext(ctx);
        tune->processBlock(buf, midi);
        for (int i = 0; i < bs; ++i) {
            REQUIRE(std::isfinite(buf.getSample(0, i)));
            outStd.push_back(buf.getSample(0, i));
        }
    }
    const PitchFrame stdOutPf = verifyDet.detectFrame(
        outStd.data() + outStd.size() - verifyDet.getWindowSize(),
        verifyDet.getWindowSize());
    REQUIRE(stdOutPf.isVoiced);
    REQUIRE(std::abs(stdOutPf.midiFloat - 69.0f) * 100.0f < 25.0f);

    // Change live Project Key to G# Major (A4=69 is NOT in G# Major, G#4=68 or A#4=70 is!)
    ctx.projectKeyRootMidi = 8; // G#
    tune->setMusicalContext(ctx);
    tune->processBlock(buf, midi);
    const auto telKeyChanged = tune->getTuneTelemetry();
    REQUIRE(std::abs(telKeyChanged.targetMidi - 69.0f) > 0.5f);

    // Standard mode + Octave +1 + Formant shift
    if (auto* p = tune->getApvts().getParameter("quality_mode")) p->setValueNotifyingHost(1.0f);
    if (auto* p = tune->getApvts().getParameter("octave")) p->setValueNotifyingHost(1.0f);
    if (auto* p = tune->getApvts().getParameter("formant_st")) p->setValueNotifyingHost(0.75f);
    for (int b = 0; b < 8; ++b) {
        tune->processBlock(buf, midi);
        for (int i = 0; i < bs; ++i) {
            REQUIRE(std::isfinite(buf.getSample(0, i)));
        }
    }
    REQUIRE(tune->getTuneTelemetry().latencyMs > 15.0f);
}

void testVocalNoteAnalyzerAndBlobRenderer() {
    std::cout << "[3/4] Testing VocalNoteAnalyzer & Non-Destructive Blob Rendering...\n";
    const double sr = 48000.0;
    const int segLen = static_cast<int>(sr * 0.25); // 250 ms per note
    juce::AudioBuffer<float> src(1, segLen * 2);

    double ph = 0.0;
    for (int i = 0; i < segLen * 2; ++i) {
        const double f = (i < segLen) ? 261.63 : 329.63; // C4 then E4
        src.setSample(0, i, 0.5f * static_cast<float>(std::sin(ph)));
        ph += kTwoPi * f / sr;
    }

    auto analysis = VocalNoteAnalyzer::analyzeAudioBuffer(src, sr);
    REQUIRE(analysis.blobs.size() >= 2);
    REQUIRE(std::abs(analysis.blobs[0].detectedMidiPitch - 60.0f) < 0.5f);

    // Shift blob 0 up +2 semitones (C4 -> D4) and verify rendered pitch actually changed
    analysis.blobs[0].editedMidiPitch += 2.0f;
    analysis.blobs[0].pitchDriftAmount = 0.0f;
    analysis.blobs[0].transitionSpeedMs = 0.0f;
    auto tuned = VocalNoteAnalyzer::renderTunedClip(src, sr, analysis.blobs, 1.0f, 1.0f);
    REQUIRE(tuned.getNumSamples() == src.getNumSamples());
    for (int i = 0; i < tuned.getNumSamples(); ++i) {
        REQUIRE(std::isfinite(tuned.getSample(0, i)));
    }
    PitchDetector clipDet;
    clipDet.prepare(sr, PitchDetector::WindowMode::HighPrecision);
    const int checkOffset = std::max(0, segLen / 2);
    const PitchFrame tunedPf = clipDet.detectFrame(
        tuned.getReadPointer(0) + checkOffset,
        clipDet.getWindowSize());
    REQUIRE(tunedPf.isVoiced);
    REQUIRE(std::abs(tunedPf.midiFloat - 62.0f) * 100.0f < 25.0f);
}

void testScaleAwareKeyTranspositionAndSerialization() {
    std::cout << "[4/4] Testing Scale-Aware Key Transposition & ProjectSerializer Round-Trip...\n";
    ProjectModel proj;
    proj.projectName = "Wave4_VocalTuningTest";
    proj.projectKey = { PitchClass::C, ScaleType::Major };

    TrackModel t;
    t.id = "t_vox";
    t.name = "Lead Vocal";
    t.type = TrackType::Audio;
    t.scaleAwarenessEnabled = true;

    AudioClip ac;
    ac.id = "clip_vox";
    ac.name = "Vocal Take";
    ac.scaleAdherenceEnabled = true;
    ac.tuning.enabled = true;
    ac.tuning.globalPitchCenter = 80.0f;
    VocalNoteBlob b;
    b.id = "blob_1";
    b.startSample = 0;
    b.endSample = 12000;
    b.detectedMidiPitch = 60.0f;
    b.editedMidiPitch = 60.0f; // C4
    ac.tuning.blobs.push_back(b);
    t.audioClips.push_back(ac);
    proj.tracks.push_back(t);

    // Change global project key C Major -> D Major (+2 semitones)
    proj.setProjectKey({ PitchClass::D, ScaleType::Major }, true);
    REQUIRE(std::abs(proj.tracks[0].audioClips[0].tuning.blobs[0].editedMidiPitch - 62.0f) < 0.01f);

    // Round-trip through ProjectSerializer
    const auto tmpDir = std::filesystem::temp_directory_path() / "angeldaw_wave4_test";
    std::filesystem::create_directories(tmpDir);
    REQUIRE(ProjectSerializer::saveProject(proj, tmpDir));

    ProjectModel loaded;
    REQUIRE(ProjectSerializer::loadProject(tmpDir, loaded));
    REQUIRE(loaded.tracks.size() == 1);
    const auto& lt = loaded.tracks[0].audioClips[0].tuning;
    REQUIRE(lt.enabled == true);
    REQUIRE(std::abs(lt.globalPitchCenter - 80.0f) < 0.01f);
    REQUIRE(lt.blobs.size() == 1);
    REQUIRE(std::abs(lt.blobs[0].editedMidiPitch - 62.0f) < 0.01f);
    std::filesystem::remove_all(tmpDir);
}

float computeSpectralCentroidHz(const float* samples, int numSamples, double sampleRate) {
    constexpr int kOrder = 10;
    constexpr int kN = 1 << kOrder;
    if (!samples || numSamples < kN) return 0.0f;

    juce::dsp::FFT fft(kOrder);
    std::vector<float> buf(kN * 2, 0.0f);
    for (int i = 0; i < kN; ++i) {
        const float w = 0.5f * (1.0f - std::cos(static_cast<float>(kTwoPi * i / kN)));
        buf[static_cast<size_t>(i)] = samples[i] * w;
    }
    fft.performRealOnlyForwardTransform(buf.data(), true);

    double num = 0.0;
    double den = 0.0;
    for (int k = 1; k <= kN / 2; ++k) {
        const float re = buf[static_cast<size_t>(2 * k)];
        const float im = buf[static_cast<size_t>(2 * k + 1)];
        const double mag = std::sqrt(static_cast<double>(re) * re + static_cast<double>(im) * im);
        const double hz = static_cast<double>(k) * sampleRate / static_cast<double>(kN);
        num += hz * mag;
        den += mag;
    }
    return (den > 1.0e-12) ? static_cast<float>(num / den) : 0.0f;
}

void testCepstralFormantWarpingAndAutomation() {
    std::cout << "[5/5] Testing Standard-Mode Cepstral Formant Warping (+-12 st), 0-st Automation & Clip Formant...\n";
    const double sr = 48000.0;
    const int bs = 256;

    auto makeHarmonicVocalSignal = [&](int totalSamples) {
        std::vector<float> sig(static_cast<size_t>(totalSamples), 0.0f);
        // 220 Hz pulse/harmonic train shaped by a formant resonance at ~1000 Hz
        for (int i = 0; i < totalSamples; ++i) {
            double v = 0.0;
            for (int h = 1; h <= 16; ++h) {
                const double f = 220.0 * h;
                if (f >= sr * 0.45) break;
                const double dist = (f - 1000.0) / 280.0;
                const double env = 0.25 + 1.0 / (1.0 + dist * dist);
                v += (env / static_cast<double>(h)) * std::sin(kTwoPi * f * static_cast<double>(i) / sr);
            }
            sig[static_cast<size_t>(i)] = static_cast<float>(0.35 * v);
        }
        return sig;
    };

    const auto srcSig = makeHarmonicVocalSignal(bs * 48); // ~256 ms

    auto runWithFormant = [&](float formantSt, float& outLatencyMs, float& outCentroidHz, float& outMidi) {
        auto dev = NativeDeviceRegistry::createDevice("angeldaw.angel_tune");
        auto* tune = dynamic_cast<AngelTuneDevice*>(dev.get());
        REQUIRE(tune != nullptr);
        tune->prepareToPlay(sr, bs);

        if (auto* p = tune->getApvts().getParameter("quality_mode")) p->setValueNotifyingHost(1.0f); // Standard
        if (auto* p = tune->getApvts().getParameter("retune_ms")) p->setValueNotifyingHost(0.0f);
        if (auto* p = tune->getApvts().getParameter("flex_tune")) p->setValueNotifyingHost(0.0f);
        if (auto* p = tune->getApvts().getParameter("humanize")) p->setValueNotifyingHost(0.0f);
        if (auto* p = tune->getApvts().getParameter("smoothing")) p->setValueNotifyingHost(0.0f);
        if (auto* p = tune->getApvts().getParameter("preserve_formants")) p->setValueNotifyingHost(1.0f);
        if (auto* p = tune->getApvts().getParameter("formant_st")) {
            p->setValueNotifyingHost((formantSt + 12.0f) / 24.0f);
        }

        MusicalContext ctx{ sr, 120.0, 0.0, true, 4, 4, 9, static_cast<int>(ScaleType::Major) }; // A Major
        juce::AudioBuffer<float> buf(2, bs);
        juce::MidiBuffer midi;
        std::vector<float> rendered;
        rendered.reserve(srcSig.size());

        for (size_t offset = 0; offset + bs <= srcSig.size(); offset += bs) {
            for (int i = 0; i < bs; ++i) {
                const float s = srcSig[offset + static_cast<size_t>(i)];
                buf.setSample(0, i, s);
                buf.setSample(1, i, s);
            }
            tune->setMusicalContext(ctx);
            tune->processBlock(buf, midi);
            for (int i = 0; i < bs; ++i) {
                const float s = buf.getSample(0, i);
                REQUIRE(std::isfinite(s));
                REQUIRE(std::abs(s) <= 4.0f);
                rendered.push_back(s);
            }
        }

        outLatencyMs = tune->getTuneTelemetry().latencyMs;
        double rmsSq = 0.0;
        const size_t tailStart = rendered.size() - 2048;
        for (size_t i = tailStart; i < rendered.size(); ++i) {
            rmsSq += static_cast<double>(rendered[i]) * rendered[i];
        }
        REQUIRE(std::sqrt(rmsSq / 2048.0) > 0.02);

        PitchDetector det;
        det.prepare(sr, PitchDetector::WindowMode::HighPrecision);
        const PitchFrame pf = det.detectFrame(
            rendered.data() + rendered.size() - det.getWindowSize(),
            det.getWindowSize());
        REQUIRE(pf.isVoiced);
        outMidi = pf.midiFloat;
        REQUIRE(std::abs(outMidi - 57.0f) * 100.0f < 25.0f); // Locked near A3 (220 Hz)

        outCentroidHz = computeSpectralCentroidHz(rendered.data() + rendered.size() - 1024, 1024, sr);
    };

    float lat0 = 0.0f, latPos = 0.0f, latNeg = 0.0f;
    float cent0 = 0.0f, centPos = 0.0f, centNeg = 0.0f;
    float midi0 = 0.0f, midiPos = 0.0f, midiNeg = 0.0f;
    runWithFormant(0.0f, lat0, cent0, midi0);
    runWithFormant(12.0f, latPos, centPos, midiPos);
    runWithFormant(-12.0f, latNeg, centNeg, midiNeg);

    std::cout << "  Standard PDC latency: " << lat0 << " ms | Centroids (-12st / 0st / +12st): "
              << centNeg << " Hz / " << cent0 << " Hz / " << centPos << " Hz\n";
    REQUIRE(centPos > cent0 * 1.15f);
    REQUIRE(centNeg < cent0 * 0.85f);

    // 2. Smooth automation across 0 st (-12 -> 0 -> +12) with constant latency & no clicks
    {
        auto dev = NativeDeviceRegistry::createDevice("angeldaw.angel_tune");
        auto* tune = dynamic_cast<AngelTuneDevice*>(dev.get());
        tune->prepareToPlay(sr, bs);
        if (auto* p = tune->getApvts().getParameter("quality_mode")) p->setValueNotifyingHost(1.0f);
        const int expectedLatency = tune->getLatencySamples();

        MusicalContext ctx{ sr, 120.0, 0.0, true, 4, 4, 9, static_cast<int>(ScaleType::Major) };
        juce::AudioBuffer<float> buf(2, bs);
        juce::MidiBuffer midi;
        float prevSample = 0.0f;
        float maxStep = 0.0f;
        const int numBlocks = static_cast<int>(srcSig.size() / bs);
        for (int b = 0; b < numBlocks; ++b) {
            const float frac = static_cast<float>(b) / static_cast<float>(std::max(1, numBlocks - 1));
            if (auto* p = tune->getApvts().getParameter("formant_st")) {
                p->setValueNotifyingHost(frac); // -12 st -> 0 st -> +12 st
            }
            for (int i = 0; i < bs; ++i) {
                const float s = srcSig[static_cast<size_t>(b * bs + i)];
                buf.setSample(0, i, s);
                buf.setSample(1, i, s);
            }
            tune->setMusicalContext(ctx);
            tune->processBlock(buf, midi);
            REQUIRE(tune->getLatencySamples() == expectedLatency);
            for (int i = 0; i < bs; ++i) {
                const float s = buf.getSample(0, i);
                REQUIRE(std::isfinite(s));
                if (b > 12) {
                    maxStep = std::max(maxStep, std::abs(s - prevSample));
                }
                prevSample = s;
            }
        }
        REQUIRE(maxStep < 0.65f);
    }

    // 3. Offline clip tuning formant shift (-8 st and +8 st)
    {
        const int clipLen = static_cast<int>(sr * 0.4);
        const auto clipSrc = makeHarmonicVocalSignal(clipLen);
        juce::AudioBuffer<float> srcBuf(1, clipLen);
        for (int i = 0; i < clipLen; ++i) srcBuf.setSample(0, i, clipSrc[static_cast<size_t>(i)]);

        VocalNoteBlob blob;
        blob.id = "formant_blob";
        blob.startSample = 0;
        blob.endSample = clipLen;
        blob.detectedMidiPitch = 57.0f;
        blob.editedMidiPitch = 57.0f;
        blob.pitchDriftAmount = 0.0f;
        blob.transitionSpeedMs = 0.0f;
        blob.isVoiced = true;

        PitchDetector clipDet;
        clipDet.prepare(sr, PitchDetector::WindowMode::HighPrecision);

        for (float fShift : { -8.0f, 8.0f }) {
            blob.formantShiftSt = fShift;
            auto tuned = VocalNoteAnalyzer::renderTunedClip(srcBuf, sr, { blob }, 1.0f, 1.0f);
            REQUIRE(tuned.getNumSamples() == clipLen);
            for (int i = 0; i < clipLen; ++i) {
                REQUIRE(std::isfinite(tuned.getSample(0, i)));
            }
            const PitchFrame pf = clipDet.detectFrame(
                tuned.getReadPointer(0) + clipLen / 2,
                clipDet.getWindowSize());
            REQUIRE(pf.isVoiced);
            REQUIRE(std::abs(pf.midiFloat - 57.0f) * 100.0f < 25.0f);
        }
    }

    // 4. Hard Trap Snap (452 Hz -> 440 Hz) block-size invariance (64 vs 512 samples)
    {
        for (int testBs : { 64, 512 }) {
            auto dev = NativeDeviceRegistry::createDevice("angeldaw.angel_tune");
            auto* tune = dynamic_cast<AngelTuneDevice*>(dev.get());
            REQUIRE(tune != nullptr);
            tune->prepareToPlay(sr, testBs);
            if (auto* p = tune->getApvts().getParameter("quality_mode")) p->setValueNotifyingHost(1.0f);
            if (auto* p = tune->getApvts().getParameter("retune_ms")) p->setValueNotifyingHost(0.0f);
            if (auto* p = tune->getApvts().getParameter("flex_tune")) p->setValueNotifyingHost(0.0f);
            if (auto* p = tune->getApvts().getParameter("humanize")) p->setValueNotifyingHost(0.0f);
            if (auto* p = tune->getApvts().getParameter("smoothing")) p->setValueNotifyingHost(0.0f);

            MusicalContext ctx{ sr, 120.0, 0.0, true, 4, 4, 0, static_cast<int>(ScaleType::Major) }; // C Major
            juce::AudioBuffer<float> buf(2, testBs);
            juce::MidiBuffer midi;
            std::vector<float> out;
            const int totalSamples = 8192;
            out.reserve(static_cast<size_t>(totalSamples));
            double ph = 0.0;
            for (int pos = 0; pos < totalSamples; pos += testBs) {
                for (int i = 0; i < testBs; ++i) {
                    const float s = 0.5f * static_cast<float>(std::sin(ph));
                    ph += kTwoPi * 452.0 / sr;
                    buf.setSample(0, i, s);
                    buf.setSample(1, i, s);
                }
                tune->setMusicalContext(ctx);
                tune->processBlock(buf, midi);
                for (int i = 0; i < testBs; ++i) {
                    const float s = buf.getSample(0, i);
                    REQUIRE(std::isfinite(s));
                    out.push_back(s);
                }
            }
            PitchDetector det;
            det.prepare(sr, PitchDetector::WindowMode::HighPrecision);
            const PitchFrame pf = det.detectFrame(
                out.data() + out.size() - det.getWindowSize(),
                det.getWindowSize());
            REQUIRE(pf.isVoiced);
            REQUIRE(std::abs(pf.midiFloat - 69.0f) * 100.0f < 25.0f);
        }
    }
}

} // namespace

int main() {
    juce::ScopedJuceInitialiser_GUI juceInit;
    testPitchDetectorAccuracyAndUnvoiced();
    testAngelTuneDeviceScaleLockAndModes();
    testVocalNoteAnalyzerAndBlobRenderer();
    testScaleAwareKeyTranspositionAndSerialization();
    testCepstralFormantWarpingAndAutomation();
    std::cout << "ALL TestVocalTuningSuite CHECKS PASSED!\n";
    return 0;
}
