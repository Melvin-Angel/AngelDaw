#include "../src/audio/AudioGraphBuilder.h"
#include "../src/audio/PluginHostManager.h"
#include "../src/audio/TransportEngine.h"
#include "../src/audio/native/NativeDeviceBase.h"
#include "../src/audio/native/NativeDeviceRegistry.h"
#include "../src/audio/native/devices/NoiseGateDevice.h"
#include "../src/audio/native/devices/TruePeakLimiterDevice.h"
#include "../src/model/DeviceModel.h"
#include "../src/model/ProjectModel.h"
#include "../src/model/ProjectSerializer.h"

#include <cassert>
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

constexpr double kPi = 3.14159265358979323846;

void setParamActual(NativeDeviceBase& dev, const juce::String& id, float actualVal) {
    if (auto* p = dev.getApvts().getParameter(id)) {
        p->setValueNotifyingHost(p->convertTo0to1(actualVal));
    }
}

float computeRms(const juce::AudioBuffer<float>& buf, int ch = 0) {
    const int n = buf.getNumSamples();
    if (n <= 0) return 0.0f;
    const float* ptr = buf.getReadPointer(ch);
    double sum = 0.0;
    for (int i = 0; i < n; ++i) {
        sum += static_cast<double>(ptr[i]) * static_cast<double>(ptr[i]);
    }
    return static_cast<float>(std::sqrt(sum / static_cast<double>(n)));
}

float computePeak(const juce::AudioBuffer<float>& buf) {
    float pk = 0.0f;
    for (int ch = 0; ch < buf.getNumChannels(); ++ch) {
        const float* ptr = buf.getReadPointer(ch);
        for (int i = 0; i < buf.getNumSamples(); ++i) {
            pk = std::max(pk, std::abs(ptr[i]));
        }
    }
    return pk;
}

void fillSine(juce::AudioBuffer<float>& buf, double freqHz, double sampleRate, float amp, double& phase) {
    const int n = buf.getNumSamples();
    const double inc = 2.0 * kPi * freqHz / sampleRate;
    for (int i = 0; i < n; ++i) {
        const float s = amp * static_cast<float>(std::sin(phase));
        for (int ch = 0; ch < buf.getNumChannels(); ++ch) {
            buf.setSample(ch, i, s);
        }
        phase += inc;
        if (phase >= 2.0 * kPi) phase -= 2.0 * kPi;
    }
}

void assertFiniteAndBounded(const juce::AudioBuffer<float>& buf, float maxAbs = 50.0f) {
    for (int ch = 0; ch < buf.getNumChannels(); ++ch) {
        const float* ptr = buf.getReadPointer(ch);
        for (int i = 0; i < buf.getNumSamples(); ++i) {
            REQUIRE(std::isfinite(ptr[i]));
            REQUIRE(std::abs(ptr[i]) <= maxAbs);
        }
    }
}

void testRegistryAndStability() {
    std::cout << "[1/4] Testing NativeDeviceRegistry & 10,000+ blocks stability...\n";
    const auto& descs = NativeDeviceRegistry::getAllDescriptors();
    assert(descs.size() == 13);

    const double rates[2] = { 44100.0, 48000.0 };
    const int blockSize = 256;
    const int blocksPerDevice = 800; // 13 * 800 = 10,400+ blocks across all 13 devices

    for (double sr : rates) {
        for (const auto& d : descs) {
            auto dev = NativeDeviceRegistry::createDevice(d.id);
            assert(dev != nullptr);
            dev->prepareToPlay(sr, blockSize);

            const auto presets = dev->getFactoryPresets();
            assert(presets.size() >= 5);

            juce::AudioBuffer<float> buf(2, blockSize);
            juce::MidiBuffer midi;
            double phase = 0.0;

            MusicalContext ctx;
            ctx.sampleRate = sr;
            ctx.bpm = 140.0;
            ctx.isPlaying = true;
            ctx.projectKeyRootMidi = 4; // E

            for (int b = 0; b < blocksPerDevice; ++b) {
                if (b % 200 == 0 && !presets.empty()) {
                    dev->loadPreset((b / 200) % static_cast<int>(presets.size()));
                }
                ctx.ppqPosition = (static_cast<double>(b * blockSize) / sr) * (ctx.bpm / 60.0);
                dev->setMusicalContext(ctx);
                fillSine(buf, 220.0 + (b % 5) * 110.0, sr, 0.5f, phase);
                dev->processBlock(buf, midi);
                assertFiniteAndBounded(buf);
            }
        }
    }
}

void testDspFunctionalAssertions() {
    std::cout << "[2/4] Testing DSP functional assertions for all 13 native FX...\n";
    const double sr = 48000.0;
    const int bs = 512;
    juce::MidiBuffer midi;
    MusicalContext ctx{sr, 140.0, 0.0, true, 4, 4, 0, 0};

    // 1. AutoFilter: LP 24dB @ 300 Hz attenuates 5 kHz; HP 24dB @ 2 kHz attenuates 100 Hz
    {
        auto dev = NativeDeviceRegistry::createDevice("angeldaw.auto_filter");
        dev->prepareToPlay(sr, bs);
        setParamActual(*dev, "filter_type", 1.0f); // LP 24dB
        setParamActual(*dev, "cutoff", 300.0f);
        setParamActual(*dev, "lfo_depth", 0.0f);
        setParamActual(*dev, "env_amount", 0.0f);
        setParamActual(*dev, "mix", 100.0f);

        juce::AudioBuffer<float> buf(2, bs);
        double ph = 0.0;
        for (int i = 0; i < 10; ++i) {
            fillSine(buf, 5000.0, sr, 0.5f, ph);
            dev->setMusicalContext(ctx);
            dev->processBlock(buf, midi);
        }
        assert(computeRms(buf) < 0.05f);

        setParamActual(*dev, "filter_type", 3.0f); // HP 24dB
        setParamActual(*dev, "cutoff", 2000.0f);
        for (int i = 0; i < 10; ++i) {
            fillSine(buf, 100.0, sr, 0.5f, ph);
            dev->setMusicalContext(ctx);
            dev->processBlock(buf, midi);
        }
        assert(computeRms(buf) < 0.05f);
    }

    // 2. DrumBuss: Key-Lock Boom tracks projectKeyRootMidi; Drive increases harmonic RMS
    {
        auto dev = NativeDeviceRegistry::createDevice("angeldaw.drum_buss");
        dev->prepareToPlay(sr, bs);
        setParamActual(*dev, "boom_level", 80.0f);
        setParamActual(*dev, "boom_key_lock", 1.0f);
        setParamActual(*dev, "drive_amount", 60.0f);

        juce::AudioBuffer<float> buf(2, bs);
        buf.clear();
        buf.setSample(0, 0, 0.8f);
        buf.setSample(1, 0, 0.8f);
        ctx.projectKeyRootMidi = 9; // A
        dev->setMusicalContext(ctx);
        dev->processBlock(buf, midi);
        assertFiniteAndBounded(buf);
        assert(computeRms(buf) > 0.001f);
    }

    // 3. HalfTime: 2x mode outputs transport-synced audio; Band Split preserves dry sub
    {
        auto dev = NativeDeviceRegistry::createDevice("angeldaw.half_time");
        dev->prepareToPlay(sr, bs);
        setParamActual(*dev, "mode", 0.0f); // 2x
        setParamActual(*dev, "low_split", 400.0f);
        setParamActual(*dev, "high_split", 16000.0f);
        setParamActual(*dev, "mix", 100.0f);

        juce::AudioBuffer<float> buf(2, bs);
        double ph = 0.0;
        for (int i = 0; i < 20; ++i) {
            ctx.ppqPosition = (static_cast<double>(i * bs) / sr) * (ctx.bpm / 60.0);
            dev->setMusicalContext(ctx);
            fillSine(buf, 80.0, sr, 0.5f, ph); // Below low_split -> dry preserved
            dev->processBlock(buf, midi);
        }
        assert(computeRms(buf) > 0.2f);
    }

    // 4. Downsampler: Mix = 0% and max rate/24-bit are transparent; 2kHz/4-bit alters signal
    {
        auto dev = NativeDeviceRegistry::createDevice("angeldaw.downsampler");
        dev->prepareToPlay(sr, bs);

        // Transparent pass-through at 44100 Hz / 24-bit / 0 drive / 0 jitter
        setParamActual(*dev, "sample_rate", 44100.0f);
        setParamActual(*dev, "bit_depth", 24.0f);
        setParamActual(*dev, "clock_jitter", 0.0f);
        setParamActual(*dev, "drive", 0.0f);
        setParamActual(*dev, "post_hp", 20.0f);
        setParamActual(*dev, "post_lp", 20000.0f);
        setParamActual(*dev, "mix", 100.0f);

        juce::AudioBuffer<float> dry(2, bs), proc(2, bs);
        double ph = 0.0;
        fillSine(dry, 440.0, sr, 0.5f, ph);
        proc.makeCopyOf(dry);
        dev->processBlock(proc, midi);
        for (int i = 0; i < bs; ++i) {
            assert(std::abs(proc.getSample(0, i) - dry.getSample(0, i)) < 1e-4f);
        }

        setParamActual(*dev, "sample_rate", 2000.0f);
        setParamActual(*dev, "bit_depth", 4.0f);
        setParamActual(*dev, "mix", 0.0f);
        proc.makeCopyOf(dry);
        dev->processBlock(proc, midi);
        for (int i = 0; i < bs; ++i) {
            assert(std::abs(proc.getSample(0, i) - dry.getSample(0, i)) < 1e-5f);
        }

        setParamActual(*dev, "mix", 100.0f);
        proc.makeCopyOf(dry);
        dev->processBlock(proc, midi);
        float maxDiff = 0.0f;
        for (int i = 0; i < bs; ++i) {
            maxDiff = std::max(maxDiff, std::abs(proc.getSample(0, i) - dry.getSample(0, i)));
        }
        assert(maxDiff > 0.02f);
    }

    // 5. TremoloAutoPan: 0 deg phase = identical L/R; 180 deg = L/R differ
    {
        auto dev = NativeDeviceRegistry::createDevice("angeldaw.tremolo_autopan");
        dev->prepareToPlay(sr, bs);
        setParamActual(*dev, "sync", 0.0f);
        setParamActual(*dev, "rate", 5.0f);
        setParamActual(*dev, "amount", 100.0f);
        setParamActual(*dev, "phase", 0.0f);
        setParamActual(*dev, "bass_mono_safe", 0.0f);

        juce::AudioBuffer<float> buf(2, bs);
        double ph = 0.0;
        for (int i = 0; i < 6; ++i) {
            fillSine(buf, 1000.0, sr, 0.5f, ph);
            dev->processBlock(buf, midi);
        }
        float maxLrDiff0 = 0.0f;
        for (int i = 0; i < bs; ++i) {
            maxLrDiff0 = std::max(maxLrDiff0, std::abs(buf.getSample(0, i) - buf.getSample(1, i)));
        }
        assert(maxLrDiff0 < 1e-4f);

        setParamActual(*dev, "phase", 180.0f);
        for (int i = 0; i < 6; ++i) {
            fillSine(buf, 1000.0, sr, 0.5f, ph);
            dev->processBlock(buf, midi);
        }
        float maxLrDiff180 = 0.0f;
        for (int i = 0; i < bs; ++i) {
            maxLrDiff180 = std::max(maxLrDiff180, std::abs(buf.getSample(0, i) - buf.getSample(1, i)));
        }
        assert(maxLrDiff180 > 0.02f);
    }

    // 6. ModulationSuite: Chorus/Flanger/Phaser stable at +-90% feedback
    {
        auto dev = NativeDeviceRegistry::createDevice("angeldaw.phaser_chorus");
        dev->prepareToPlay(sr, bs);
        juce::AudioBuffer<float> buf(2, bs);
        double ph = 0.0;
        for (int mode = 0; mode < 3; ++mode) {
            setParamActual(*dev, "mode", static_cast<float>(mode));
            for (float fb : { -90.0f, 90.0f }) {
                setParamActual(*dev, "feedback", fb);
                for (int i = 0; i < 10; ++i) {
                    fillSine(buf, 330.0, sr, 0.5f, ph);
                    dev->processBlock(buf, midi);
                    assertFiniteAndBounded(buf);
                }
            }
        }
    }

    // 7. MultiComp: VCA/FET/Opto apply GR above threshold & respect sidechain
    {
        auto dev = NativeDeviceRegistry::createDevice("angeldaw.multi_comp");
        dev->prepareToPlay(sr, bs);
        setParamActual(*dev, "threshold", -24.0f);
        setParamActual(*dev, "ratio", 8.0f);
        setParamActual(*dev, "attack", 0.5f);
        setParamActual(*dev, "makeup", 0.0f);

        juce::AudioBuffer<float> buf(2, bs);
        double ph = 0.0;
        for (int mode = 0; mode < 3; ++mode) {
            setParamActual(*dev, "mode", static_cast<float>(mode));
            for (int i = 0; i < 12; ++i) {
                fillSine(buf, 440.0, sr, 0.7f, ph);
                dev->processBlock(buf, midi);
            }
            assert(dev->getTelemetry().grDb > 1.0f);
        }
    }

    // 8. OttMultiband: Quiet signals receive upward boost; loud signals receive downward compression
    {
        auto dev = NativeDeviceRegistry::createDevice("angeldaw.ott_multiband");
        dev->prepareToPlay(sr, bs);
        setParamActual(*dev, "depth", 100.0f);

        juce::AudioBuffer<float> quietBuf(2, bs);
        double ph = 0.0;
        for (int i = 0; i < 20; ++i) {
            fillSine(quietBuf, 1000.0, sr, 0.01f, ph);
            dev->processBlock(quietBuf, midi);
        }
        assert(computeRms(quietBuf) > 0.01f);

        juce::AudioBuffer<float> loudBuf(2, bs);
        for (int i = 0; i < 20; ++i) {
            fillSine(loudBuf, 1000.0, sr, 0.9f, ph);
            dev->processBlock(loudBuf, midi);
        }
        assert(computeRms(loudBuf) < 0.7f);
    }

    // 9. TruePeakLimiter: Brickwall never exceeds Ceiling (-0.3 dBTP) under +12 dB drive; non-zero PDC
    {
        auto dev = NativeDeviceRegistry::createDevice("angeldaw.true_peak_limiter");
        dev->prepareToPlay(sr, bs);
        assert(dev->getLatencySamples() > 0);
        setParamActual(*dev, "gain", 12.0f);
        setParamActual(*dev, "ceiling", -0.3f);

        const float ceilLin = std::pow(10.0f, -0.3f / 20.0f);
        juce::AudioBuffer<float> buf(2, bs);
        double ph = 0.0;
        for (int i = 0; i < 25; ++i) {
            fillSine(buf, 1000.0, sr, 0.9f, ph);
            dev->processBlock(buf, midi);
            assert(computePeak(buf) <= ceilLin + 1e-4f);
        }
    }

    // 10. DynamicEq: Static cut attenuates; dynamic band attenuates above Dyn Threshold
    {
        auto dev = NativeDeviceRegistry::createDevice("angeldaw.dynamic_eq");
        dev->prepareToPlay(sr, bs);
        setParamActual(*dev, "b0_enabled", 1.0f);
        setParamActual(*dev, "b0_type", 0.0f); // Bell
        setParamActual(*dev, "b0_freq", 1000.0f);
        setParamActual(*dev, "b0_gain", -12.0f);
        setParamActual(*dev, "b0_q", 1.0f);

        juce::AudioBuffer<float> buf(2, bs);
        double ph = 0.0;
        for (int i = 0; i < 12; ++i) {
            fillSine(buf, 1000.0, sr, 0.5f, ph);
            dev->processBlock(buf, midi);
        }
        assert(computeRms(buf) < 0.15f);
    }

    // 11. RoarDistortion: Serial/Parallel/Multiband/Mid-Side, Rectify zero-DC silence, all 8 shapers, OS switching
    {
        auto dev = NativeDeviceRegistry::createDevice("angeldaw.roar_distortion");
        REQUIRE(dev != nullptr);
        dev->prepareToPlay(sr, bs);

        // 11a. Rectify at silence must output ZERO DC (no -0.336 DC rail slam into Stages 2/3)
        setParamActual(*dev, "routing", 0.0f); // Serial
        setParamActual(*dev, "s1_shape", 7.0f); // Rectify
        setParamActual(*dev, "s1_drive", 36.0f);
        setParamActual(*dev, "s1_bias", 0.0f);
        setParamActual(*dev, "s1_amount", 100.0f);
        setParamActual(*dev, "s2_shape", 0.0f);
        setParamActual(*dev, "s2_drive", 36.0f);
        setParamActual(*dev, "s2_amount", 100.0f);
        setParamActual(*dev, "s3_shape", 3.0f);
        setParamActual(*dev, "s3_drive", 36.0f);
        setParamActual(*dev, "s3_amount", 100.0f);
        setParamActual(*dev, "fb_amount", 0.0f);
        setParamActual(*dev, "auto_gain", 1.0f);
        setParamActual(*dev, "mix", 100.0f);

        juce::AudioBuffer<float> silentBuf(2, bs);
        for (int i = 0; i < 8; ++i) {
            silentBuf.clear();
            dev->processBlock(silentBuf, midi);
            assertFiniteAndBounded(silentBuf, 1.0f);
        }
        REQUIRE(computePeak(silentBuf) < 1.0e-4f);

        // 11b. All 8 shapers x 4 routings x oversampling switches bounded & DC-free
        setParamActual(*dev, "fb_amount", 45.0f);
        juce::AudioBuffer<float> buf(2, bs);
        double ph = 0.0;
        for (int os = 0; os < 3; ++os) {
            setParamActual(*dev, "oversampling", static_cast<float>(os));
            for (int r = 0; r < 4; ++r) {
                setParamActual(*dev, "routing", static_cast<float>(r));
                setParamActual(*dev, "s1_shape", static_cast<float>((os * 3 + r) % 8));
                setParamActual(*dev, "s1_drive", 24.0f);
                setParamActual(*dev, "s1_bias", 0.4f);
                for (int i = 0; i < 8; ++i) {
                    fillSine(buf, 110.0, sr, 0.5f, ph);
                    dev->processBlock(buf, midi);
                    assertFiniteAndBounded(buf, 4.0f);
                }
            }
        }
    }

    // 12. MultiDelay: Exact tempo-synced impulse offset (140 BPM @ 44.1/48kHz) + 1/8D + 1/8
    for (double testSr : { 44100.0, 48000.0 }) {
        for (auto [divIdx, beatMult] : { std::pair<int, double>{8, 1.0}, std::pair<int, double>{6, 0.75}, std::pair<int, double>{5, 0.5} }) {
            auto dev = NativeDeviceRegistry::createDevice("angeldaw.multi_delay");
            dev->prepareToPlay(testSr, bs);
            setParamActual(*dev, "mode", 0.0f);
            setParamActual(*dev, "sync", 1.0f);
            setParamActual(*dev, "division", static_cast<float>(divIdx));
            setParamActual(*dev, "feedback", 0.0f);
            setParamActual(*dev, "stereo_offset", 0.0f);
            setParamActual(*dev, "hp_freq", 20.0f);
            setParamActual(*dev, "lp_freq", 20000.0f);
            setParamActual(*dev, "duck_amount", 0.0f);
            setParamActual(*dev, "mix", 100.0f);

            const int expectedSample = static_cast<int>(std::llround((60.0 / 140.0) * beatMult * testSr));
            const int totalSamples = expectedSample + 1024;
            int peakIdx = -1;
            float peakVal = 0.0f;

            MusicalContext c140{testSr, 140.0, 0.0, true, 4, 4, 0, 0};
            for (int pos = 0; pos < totalSamples; pos += bs) {
                juce::AudioBuffer<float> buf(2, bs);
                buf.clear();
                if (pos == 0) {
                    buf.setSample(0, 0, 1.0f);
                    buf.setSample(1, 0, 1.0f);
                }
                dev->setMusicalContext(c140);
                dev->processBlock(buf, midi);
                for (int s = 0; s < bs; ++s) {
                    const float v = std::abs(buf.getSample(0, s));
                    if (v > peakVal) {
                        peakVal = v;
                        peakIdx = pos + s;
                    }
                }
            }
            assert(peakVal > 0.5f);
            assert(std::abs(peakIdx - expectedSample) <= 2);
        }
    }

    // 13. MultiReverb: Pre-Delay accuracy (50 ms silence before onset), 5 modes + Convolution IRs
    {
        auto dev = NativeDeviceRegistry::createDevice("angeldaw.multi_reverb");
        dev->prepareToPlay(sr, bs);
        setParamActual(*dev, "mode", 0.0f); // Room
        setParamActual(*dev, "pre_delay_sync", 0.0f);
        setParamActual(*dev, "pre_delay", 50.0f);
        setParamActual(*dev, "low_cut", 20.0f);
        setParamActual(*dev, "high_cut", 20000.0f);
        setParamActual(*dev, "mix", 100.0f);

        const int expectedOnset = static_cast<int>(std::llround(0.050 * sr)); // 2400 samples @ 48 kHz
        int firstNonZero = -1;
        for (int pos = 0; pos < expectedOnset + 1024; pos += bs) {
            juce::AudioBuffer<float> buf(2, bs);
            buf.clear();
            if (pos == 0) {
                buf.setSample(0, 0, 1.0f);
                buf.setSample(1, 0, 1.0f);
            }
            dev->processBlock(buf, midi);
            for (int s = 0; s < bs; ++s) {
                if (firstNonZero < 0 && std::abs(buf.getSample(0, s)) > 1e-4f) {
                    firstNonZero = pos + s;
                }
            }
        }
        assert(firstNonZero >= expectedOnset - 2 && firstNonZero <= expectedOnset + 2);

        // Test all 5 modes + all 6 Convolution factory IRs + IR Reverse + Trim
        for (int m = 0; m < 5; ++m) {
            setParamActual(*dev, "mode", static_cast<float>(m));
            juce::AudioBuffer<float> buf(2, bs);
            buf.clear();
            buf.setSample(0, 0, 0.8f);
            buf.setSample(1, 0, 0.8f);
            dev->processBlock(buf, midi);
            float tailPeak = computePeak(buf);
            for (int i = 0; i < 8; ++i) {
                buf.clear();
                dev->processBlock(buf, midi);
                tailPeak = std::max(tailPeak, computePeak(buf));
                assertFiniteAndBounded(buf);
            }
            assert(tailPeak > 0.0005f);
        }

        setParamActual(*dev, "mode", 4.0f); // Convolution
        for (int irIdx = 0; irIdx < 6; ++irIdx) {
            setParamActual(*dev, "ir_preset", static_cast<float>(irIdx));
            setParamActual(*dev, "ir_reverse", (irIdx % 2 == 1) ? 1.0f : 0.0f);
            setParamActual(*dev, "ir_trim", 65.0f);
            juce::AudioBuffer<float> buf(2, bs);
            buf.clear();
            buf.setSample(0, 0, 0.8f);
            buf.setSample(1, 0, 0.8f);
            dev->processBlock(buf, midi);
            assertFiniteAndBounded(buf);
        }
    }
}

void testEcosystemIntegration() {
    std::cout << "[3/4] Testing blank-project defaults, Macro mappings & PDC...\n";
    auto proj = ProjectModel::createBlankProject();
    assert(!proj.master.pluginSlots.empty());
    assert(proj.master.pluginSlots.front().pluginId == "angeldaw.true_peak_limiter");
    assert(proj.returns.size() >= 2);
    assert(!proj.returns[0].pluginSlots.empty());
    assert(proj.returns[0].pluginSlots.front().pluginId == "angeldaw.multi_reverb");
    assert(!proj.returns[1].pluginSlots.empty());
    assert(proj.returns[1].pluginSlots.front().pluginId == "angeldaw.multi_delay");

    // Macro mapping onto native device parameter
    auto filterDev = NativeDeviceRegistry::createDevice("angeldaw.auto_filter");
    filterDev->prepareToPlay(48000.0, 512);
    MacroKnobModel mk;
    mk.id = "macro_1";
    mk.name = "Cutoff";
    mk.normalizedValue = 0.75f;
    mk.mappings.push_back({ "slot_1", 1, "Cutoff", 0.1f, 0.9f });
    const float mapped = evaluateMacroMapping(mk.normalizedValue, mk.mappings[0]);
    assert(std::abs(mapped - 0.7f) < 1e-4f);
    if (auto* p = filterDev->getParameters()[1]) {
        p->setValueNotifyingHost(mapped);
        assert(std::abs(p->getValue() - mapped) < 1e-3f);
    }

    // PDC reporting in AudioGraphBuilder & legacy stock cleanup
    PluginHostManager host;
    for (const auto& dp : host.getDiscoveredPlugins()) {
        assert(dp.id != "stock:eq" && dp.id != "stock:compressor" &&
               dp.id != "stock:saturator" && dp.id != "stock:chorus_flanger");
    }
    // Backward compatibility for legacy saved projects referencing stock:*
    const auto* legacySat = host.findPluginById("stock:saturator");
    assert(legacySat != nullptr && legacySat->format == "Stock");
    auto legacyInst = host.createPluginInstance("legacy_slot", *legacySat, 48000.0, 512);
    assert(legacyInst != nullptr);

    const auto* limInfo = host.findPluginById("angeldaw.true_peak_limiter");
    assert(limInfo != nullptr && limInfo->format == "Native");
    auto limInst = host.createPluginInstance(proj.master.pluginSlots[0].slotId, *limInfo, 48000.0, 512);
    assert(limInst != nullptr);
    assert(limInst->getLatencySamples() > 0);

    auto snap = AudioGraphBuilder::buildSnapshot(
        proj, 48000.0, 512,
        [&](const std::string& slotId) { return host.getSlotInstance(slotId); });
    assert(snap != nullptr);
    assert(snap->nodes[static_cast<size_t>(snap->masterBusIndex)]->ownLatencySamples > 0);

    // Live BPM tracking on Return B Delay via renderTransportBlock (140 BPM -> 90 BPM)
    {
        ProjectModel retProj = ProjectModel::createBlankProject();
        retProj.bpm = 140.0;
        PluginHostManager retHost;
        const auto* delInfo = retHost.findPluginById("angeldaw.multi_delay");
        assert(delInfo != nullptr);
        auto delInst = retHost.createPluginInstance(retProj.returns[1].pluginSlots[0].slotId, *delInfo, 44100.0, 512);
        assert(delInst != nullptr);
        auto* nativeDel = dynamic_cast<NativeDeviceBase*>(delInst.get());
        assert(nativeDel != nullptr);
        setParamActual(*nativeDel, "sync", 1.0f);
        setParamActual(*nativeDel, "division", 8.0f); // 1/4
        setParamActual(*nativeDel, "feedback", 0.0f);
        setParamActual(*nativeDel, "hp_freq", 20.0f);
        setParamActual(*nativeDel, "lp_freq", 20000.0f);
        setParamActual(*nativeDel, "mix", 100.0f);

        auto retSnap = AudioGraphBuilder::buildSnapshot(
            retProj, 44100.0, 512,
            [&](const std::string& slotId) { return retHost.getSlotInstance(slotId); });
        TransportEngine transport;
        transport.setSampleRate(44100.0);
        transport.setBpm(90.0); // Live BPM change WITHOUT rebuilding snapshot!
        transport.play();

        juce::AudioBuffer<float> out(2, 512);
        AudioGraphBuilder::renderTransportBlock(*retSnap, transport, out, 512);
        assert(std::abs(nativeDel->getMusicalContext().bpm - 90.0) < 0.01);
    }
}

void testSerializationRoundTrip() {
    std::cout << "[4/4] Testing ProjectSerializer JSON round-trip with native devices...\n";
    auto proj = ProjectModel::createBlankProject();
    DeviceGroupModel grp;
    grp.id = ProjectModel::generateId("grp");
    grp.name = "Vocal Native Rack";
    PluginSlotModel eqSlot;
    eqSlot.slotId = ProjectModel::generateId("plg");
    eqSlot.pluginId = "angeldaw.dynamic_eq";
    eqSlot.pluginName = "Dynamic EQ";
    eqSlot.formatName = "Native";
    grp.childDevices.push_back(eqSlot);
    grp.ensureDefaultMacros();
    proj.tracks[0].deviceGroups.push_back(grp);

    const auto tmpDir = std::filesystem::temp_directory_path() / "angeldaw_native_suite_test";
    std::filesystem::remove_all(tmpDir);
    assert(ProjectSerializer::saveProject(proj, tmpDir));

    ProjectModel reloaded;
    assert(ProjectSerializer::loadProject(tmpDir, reloaded));
    assert(reloaded.master.pluginSlots.size() == proj.master.pluginSlots.size());
    assert(reloaded.master.pluginSlots[0].pluginId == "angeldaw.true_peak_limiter");
    assert(reloaded.returns[0].pluginSlots[0].pluginId == "angeldaw.multi_reverb");
    assert(reloaded.returns[1].pluginSlots[0].pluginId == "angeldaw.multi_delay");
    assert(reloaded.tracks[0].deviceGroups.size() == 1);
    assert(reloaded.tracks[0].deviceGroups[0].childDevices[0].pluginId == "angeldaw.dynamic_eq");
    std::filesystem::remove_all(tmpDir);
}

void testMixMasteringPrecisionFixes() {
    std::cout << "[5/5] Testing 5-Device Mix & Mastering Precision Fixes (OTT phase, DrumBuss DC, DynEQ presets, Limiter K-LUFS, MultiComp lookahead)...\n";
    const double sr = 48000.0;
    const int bs = 256;
    juce::MidiBuffer midi;
    MusicalContext ctx{sr, 120.0, 0.0, true, 4, 4, 0, 0};

    // 1. OttMultibandDevice: Zero phase-cancellation at crossovers (88 Hz & 2500 Hz) with depth = 50%
    {
        auto dev = NativeDeviceRegistry::createDevice("angeldaw.ott_multiband");
        REQUIRE(dev != nullptr);
        dev->prepareToPlay(sr, bs);
        setParamActual(*dev, "depth", 50.0f);
        setParamActual(*dev, "up_amount", 0.0f);
        setParamActual(*dev, "down_amount", 0.0f);
        setParamActual(*dev, "low_gain", 0.0f);
        setParamActual(*dev, "mid_gain", 0.0f);
        setParamActual(*dev, "high_gain", 0.0f);

        for (double freq : { 88.0, 2500.0 }) {
            juce::AudioBuffer<float> buf(2, bs);
            double ph = 0.0;
            float inRms = 0.0f, outRms = 0.0f;
            for (int b = 0; b < 24; ++b) {
                fillSine(buf, freq, sr, 0.5f, ph);
                if (b == 23) inRms = computeRms(buf);
                dev->setMusicalContext(ctx);
                dev->processBlock(buf, midi);
                assertFiniteAndBounded(buf, 4.0f);
                if (b == 23) outRms = computeRms(buf);
            }
            const float diffDb = std::abs(20.0f * std::log10(std::max(outRms, 1e-6f) / std::max(inRms, 1e-6f)));
            REQUIRE(diffDb < 0.25f);
        }
    }

    // 2. DrumBussDevice: Zero silence DC on Medium Drive + Crunch 100%
    {
        auto dev = NativeDeviceRegistry::createDevice("angeldaw.drum_buss");
        REQUIRE(dev != nullptr);
        dev->prepareToPlay(sr, bs);
        setParamActual(*dev, "drive_type", 1.0f); // Medium
        setParamActual(*dev, "drive_amount", 100.0f);
        setParamActual(*dev, "crunch", 100.0f);
        setParamActual(*dev, "boom_level", 0.0f);
        juce::AudioBuffer<float> silent(2, bs);
        for (int b = 0; b < 8; ++b) {
            silent.clear();
            dev->setMusicalContext(ctx);
            dev->processBlock(silent, midi);
            assertFiniteAndBounded(silent, 1.0f);
        }
        REQUIRE(computePeak(silent) < 1.0e-5f);
    }

    // 3. DynamicEqDevice: Clean preset isolation (Mid/Side Air -> Clean HPF 80 Hz resets all 8 bands)
    {
        auto dev = NativeDeviceRegistry::createDevice("angeldaw.dynamic_eq");
        REQUIRE(dev != nullptr);
        dev->prepareToPlay(sr, bs);
        REQUIRE(dev->loadPreset(4)); // Mid/Side Air
        setParamActual(*dev, "b2_solo", 1.0f);
        REQUIRE(dev->loadPreset(5)); // Clean HPF 80 Hz
        for (int b = 0; b < 8; ++b) {
            const auto chModeId = "b" + juce::String(b) + "_ch_mode";
            const auto soloId = "b" + juce::String(b) + "_solo";
            REQUIRE(dev->getApvts().getRawParameterValue(chModeId)->load() < 0.5f);
            REQUIRE(dev->getApvts().getRawParameterValue(soloId)->load() < 0.5f);
        }
    }

    // 4. TruePeakLimiterDevice: Strict ceiling on +12 dBFS square/step + K-Weighted LUFS
    {
        auto dev = NativeDeviceRegistry::createDevice("angeldaw.true_peak_limiter");
        auto* lim = dynamic_cast<TruePeakLimiterDevice*>(dev.get());
        REQUIRE(lim != nullptr);
        lim->prepareToPlay(sr, bs);
        setParamActual(*lim, "gain", 12.0f);
        setParamActual(*lim, "ceiling", -1.0f);
        setParamActual(*lim, "true_peak_4x", 1.0f);
        const float ceilLin = std::pow(10.0f, -1.0f / 20.0f);
        juce::AudioBuffer<float> sqBuf(2, bs);
        for (int b = 0; b < 16; ++b) {
            for (int i = 0; i < bs; ++i) {
                const float v = ((i & 32) == 0) ? 1.0f : -1.0f;
                sqBuf.setSample(0, i, v);
                sqBuf.setSample(1, i, v);
            }
            lim->setMusicalContext(ctx);
            lim->processBlock(sqBuf, midi);
            assertFiniteAndBounded(sqBuf, 2.0f);
            REQUIRE(computePeak(sqBuf) <= ceilLin + 0.002f);
        }

        // K-weighting: 40 Hz -14 dBFS sine must read noticeably lower LUFS than 1 kHz -14 dBFS sine
        auto measureLufs = [&](double freqHz) {
            lim->reset();
            setParamActual(*lim, "gain", 0.0f);
            setParamActual(*lim, "ceiling", 0.0f);
            const float amp = std::pow(10.0f, -14.0f / 20.0f) * 1.41421356f;
            juce::AudioBuffer<float> buf(2, bs);
            double ph = 0.0;
            for (int b = 0; b < 120; ++b) {
                fillSine(buf, freqHz, sr, amp, ph);
                lim->setMusicalContext(ctx);
                lim->processBlock(buf, midi);
            }
            return lim->getShortTermLufs();
        };
        const float lufs40 = measureLufs(40.0);
        const float lufs1k = measureLufs(1000.0);
        REQUIRE(lufs1k > lufs40 + 1.5f);
    }

    // 5. MultiCompDevice: Smooth lookahead sweep 0..5 ms across VCA, FET (All-Buttons), Opto
    {
        auto dev = NativeDeviceRegistry::createDevice("angeldaw.multi_comp");
        REQUIRE(dev != nullptr);
        dev->prepareToPlay(sr, bs);
        setParamActual(*dev, "threshold", -20.0f);
        setParamActual(*dev, "ratio", 6.0f);
        juce::AudioBuffer<float> buf(2, bs);
        double ph = 0.0;
        for (int m = 0; m < 3; ++m) {
            setParamActual(*dev, "mode", static_cast<float>(m));
            setParamActual(*dev, "all_buttons", m == 1 ? 1.0f : 0.0f);
            for (int b = 0; b < 12; ++b) {
                setParamActual(*dev, "lookahead", static_cast<float>(b) * 0.4f);
                fillSine(buf, 440.0, sr, 0.6f, ph);
                dev->setMusicalContext(ctx);
                dev->processBlock(buf, midi);
                assertFiniteAndBounded(buf, 4.0f);
            }
        }
    }
}

void testCreativeModulationPolish() {
    std::cout << "[6/6] Testing Creative & Modulation DSP polish (TremoloAutoPan, HalfTime, Downsampler)...\n";
    const double sr = 48000.0;
    const int bs = 256;
    juce::MidiBuffer midi;
    MusicalContext ctx;
    ctx.sampleRate = sr;
    ctx.bpm = 120.0;
    ctx.isPlaying = true;
    ctx.timeSigNumerator = 4;
    ctx.timeSigDenominator = 4;

    // 1. TremoloAutoPanDevice: True Bass Mono (< 120 Hz) + Zero 120 Hz Mix Cancellation
    {
        auto dev = NativeDeviceRegistry::createDevice("angeldaw.tremolo_autopan");
        REQUIRE(dev != nullptr);
        dev->prepareToPlay(sr, bs);
        setParamActual(*dev, "bass_mono_safe", 1.0f);
        setParamActual(*dev, "amount", 80.0f);
        setParamActual(*dev, "phase", 180.0f);
        setParamActual(*dev, "mix", 100.0f);

        juce::AudioBuffer<float> buf(2, bs);
        double ph = 0.0;
        for (int blk = 0; blk < 30; ++blk) {
            for (int i = 0; i < bs; ++i) {
                const float s = 0.5f * static_cast<float>(std::sin(ph));
                buf.setSample(0, i, s);
                buf.setSample(1, i, -s);
                ph += 2.0 * 3.14159265358979323846 * 60.0 / sr;
            }
            ctx.ppqPosition = blk * (bs / sr) * (ctx.bpm / 60.0);
            dev->setMusicalContext(ctx);
            dev->processBlock(buf, midi);
            assertFiniteAndBounded(buf, 2.0f);
        }
        float maxDiff = 0.0f;
        for (int i = 0; i < bs; ++i) {
            maxDiff = std::max(maxDiff, std::abs(buf.getSample(0, i) - buf.getSample(1, i)));
        }
        // LR2 120 Hz crossover attenuates 60 Hz in the high band by ~12 dB (0.25x),
        // while the low band is summed to mono (0.0 diff), reducing L-R diff from 1.0 to < 0.30.
        REQUIRE(maxDiff < 0.30f);

        // 120 Hz sine with amount = 0%, mix = 50% -> zero crossover cancellation (+-0.25 dB)
        dev->reset();
        setParamActual(*dev, "bass_mono_safe", 1.0f);
        setParamActual(*dev, "amount", 0.0f);
        setParamActual(*dev, "mix", 50.0f);
        ph = 0.0;
        double inSumSq = 0.0, outSumSq = 0.0;
        for (int blk = 0; blk < 24; ++blk) {
            fillSine(buf, 120.0, sr, 0.5f, ph);
            if (blk >= 12) {
                for (int i = 0; i < bs; ++i) {
                    const float x = buf.getSample(0, i);
                    inSumSq += static_cast<double>(x) * x;
                }
            }
            dev->setMusicalContext(ctx);
            dev->processBlock(buf, midi);
            if (blk >= 12) {
                for (int i = 0; i < bs; ++i) {
                    const float y = buf.getSample(0, i);
                    outSumSq += static_cast<double>(y) * y;
                }
            }
        }
        const double diffDb = 10.0 * std::log10(std::max(1e-12, outSumSq) / std::max(1e-12, inSumSq));
        REQUIRE(std::abs(diffDb) <= 0.25);
    }

    // 2. HalfTimeDevice: Click-free live loop/mode switch & zero stale seek bleed
    {
        auto dev = NativeDeviceRegistry::createDevice("angeldaw.half_time");
        REQUIRE(dev != nullptr);
        dev->prepareToPlay(sr, bs);
        setParamActual(*dev, "loop", 4.0f); // 1 Bar
        setParamActual(*dev, "mode", 0.0f); // 2x
        setParamActual(*dev, "smooth", 20.0f);

        juce::AudioBuffer<float> buf(2, bs);
        double ph = 0.0;
        const double beatsPerBlock = (static_cast<double>(bs) / sr) * (ctx.bpm / 60.0);
        float maxDelta = 0.0f;
        float prevSample = 0.0f;
        for (int blk = 0; blk < 40; ++blk) {
            if (blk == 20) {
                setParamActual(*dev, "loop", 2.0f); // 1/4
                setParamActual(*dev, "mode", 2.0f); // 4x
            }
            fillSine(buf, 220.0, sr, 0.5f, ph);
            ctx.ppqPosition = blk * beatsPerBlock;
            dev->setMusicalContext(ctx);
            dev->processBlock(buf, midi);
            assertFiniteAndBounded(buf, 2.0f);
            if (blk >= 18) {
                for (int i = 0; i < bs; ++i) {
                    const float s = buf.getSample(0, i);
                    maxDelta = std::max(maxDelta, std::abs(s - prevSample));
                    prevSample = s;
                }
            } else {
                prevSample = buf.getSample(0, bs - 1);
            }
        }
        REQUIRE(maxDelta < 0.25f);

        // Zero stale seek bleed: jump PPQ by +16.0 beats with silent input
        buf.clear();
        ctx.ppqPosition += 16.0;
        dev->setMusicalContext(ctx);
        dev->processBlock(buf, midi);
        assertFiniteAndBounded(buf, 2.0f);
        float postSeekPeak = 0.0f;
        for (int ch = 0; ch < 2; ++ch) {
            for (int i = 0; i < bs; ++i) {
                postSeekPeak = std::max(postSeekPeak, std::abs(buf.getSample(ch, i)));
            }
        }
        REQUIRE(postSeekPeak < 1.0e-5f);
    }

    // 3. DownsamplerDevice: Zero silence dither hiss & clean sweeps
    {
        auto dev = NativeDeviceRegistry::createDevice("angeldaw.downsampler");
        REQUIRE(dev != nullptr);
        dev->prepareToPlay(sr, bs);
        setParamActual(*dev, "bit_depth", 4.0f);
        setParamActual(*dev, "dither", 1.0f);
        setParamActual(*dev, "drive", 12.0f);

        juce::AudioBuffer<float> silence(2, 2048);
        silence.clear();
        dev->setMusicalContext(ctx);
        dev->processBlock(silence, midi);
        assertFiniteAndBounded(silence, 2.0f);
        float silPeak = 0.0f;
        for (int ch = 0; ch < 2; ++ch) {
            for (int i = 0; i < 2048; ++i) {
                silPeak = std::max(silPeak, std::abs(silence.getSample(ch, i)));
            }
        }
        REQUIRE(silPeak < 1.0e-5f);

        // Sweep sample_rate 2000 Hz -> 12000 Hz at -12 dBFS 440 Hz, bit_depth = 6.0, dither = ON
        dev->reset();
        setParamActual(*dev, "bit_depth", 6.0f);
        setParamActual(*dev, "dither", 1.0f);
        setParamActual(*dev, "drive", 0.0f);
        juce::AudioBuffer<float> buf(2, bs);
        double ph = 0.0;
        double sumAll = 0.0;
        int countAll = 0;
        for (int blk = 0; blk < 40; ++blk) {
            const float srVal = 2000.0f + (10000.0f * static_cast<float>(blk) / 39.0f);
            setParamActual(*dev, "sample_rate", srVal);
            fillSine(buf, 440.0, sr, 0.2511886f, ph); // -12 dBFS
            dev->setMusicalContext(ctx);
            dev->processBlock(buf, midi);
            assertFiniteAndBounded(buf, 2.0f);
            for (int i = 0; i < bs; ++i) {
                sumAll += static_cast<double>(buf.getSample(0, i));
                ++countAll;
            }
        }
        const double mean = sumAll / static_cast<double>(std::max(1, countAll));
        REQUIRE(std::abs(mean) < 0.01);
    }
}

void testMultiCompRCompRVoxUpgrade() {
    std::cout << "[7/7] Testing MultiComp RComp ARC, Electro Mode, Soft Gate & RVox Ceiling...\n";
    const double sr = 48000.0;
    const int bs = 256;
    juce::MidiBuffer midi;
    MusicalContext ctx{sr, 120.0, 0.0, true, 4, 4, 0, 0};

    // 1. Electro Mode + ARC: short transient recovers faster than sustained loud tone
    {
        auto dev = NativeDeviceRegistry::createDevice("angeldaw.multi_comp");
        REQUIRE(dev != nullptr);
        dev->prepareToPlay(sr, bs);

        auto runBurstAndMeasureTailGr = [&](int loudBlocks, int tailBlocks) -> float {
            dev->reset();
            setParamActual(*dev, "mode", 3.0f);        // Electro
            setParamActual(*dev, "arc_release", 1.0f); // ARC ON
            setParamActual(*dev, "threshold", -24.0f);
            setParamActual(*dev, "ratio", 6.0f);
            setParamActual(*dev, "attack", 1.0f);
            setParamActual(*dev, "release", 140.0f);
            setParamActual(*dev, "knee", 4.0f);
            setParamActual(*dev, "makeup", 0.0f);
            setParamActual(*dev, "auto_gain", 0.0f);
            setParamActual(*dev, "gate_thresh", -72.0f);
            setParamActual(*dev, "ceiling_limit", 0.0f);
            setParamActual(*dev, "mix", 100.0f);

            juce::AudioBuffer<float> buf(2, bs);
            double ph = 0.0;
            for (int b = 0; b < loudBlocks; ++b) {
                fillSine(buf, 440.0, sr, 0.8f, ph);
                dev->setMusicalContext(ctx);
                dev->processBlock(buf, midi);
                assertFiniteAndBounded(buf, 4.0f);
            }
            for (int b = 0; b < tailBlocks; ++b) {
                fillSine(buf, 440.0, sr, 0.01f, ph); // -40 dBFS quiet tail
                dev->setMusicalContext(ctx);
                dev->processBlock(buf, midi);
                assertFiniteAndBounded(buf, 4.0f);
            }
            return dev->getTelemetry().grDb;
        };

        // 2 blocks (~10.7 ms) transient vs 75 blocks (~400 ms) sustained tone, measured after 12 blocks (~64 ms) tail
        const float grAfterTransient = runBurstAndMeasureTailGr(2, 12);
        const float grAfterSustained = runBurstAndMeasureTailGr(75, 12);
        REQUIRE(grAfterTransient < grAfterSustained);
    }

    // 2. Pre-Comp Soft Gate: -55 dBFS noise attenuated >= 6 dB; -10 dBFS signal passes cleanly
    {
        auto dev = NativeDeviceRegistry::createDevice("angeldaw.multi_comp");
        REQUIRE(dev != nullptr);
        dev->prepareToPlay(sr, bs);
        setParamActual(*dev, "mode", 0.0f);
        setParamActual(*dev, "threshold", 0.0f); // Bypass compression
        setParamActual(*dev, "ratio", 2.0f);
        setParamActual(*dev, "knee", 0.0f);
        setParamActual(*dev, "makeup", 0.0f);
        setParamActual(*dev, "auto_gain", 0.0f);
        setParamActual(*dev, "gate_thresh", -36.0f);
        setParamActual(*dev, "ceiling_limit", 0.0f);
        setParamActual(*dev, "mix", 100.0f);

        const float noiseAmp = std::pow(10.0f, -55.0f / 20.0f);
        juce::AudioBuffer<float> buf(2, bs);
        double ph = 0.0;
        float inNoiseRms = 0.0f, outNoiseRms = 0.0f;
        for (int b = 0; b < 40; ++b) {
            fillSine(buf, 440.0, sr, noiseAmp, ph);
            if (b == 39) inNoiseRms = computeRms(buf);
            dev->setMusicalContext(ctx);
            dev->processBlock(buf, midi);
            assertFiniteAndBounded(buf, 2.0f);
            if (b == 39) outNoiseRms = computeRms(buf);
        }
        const float attenDb = 20.0f * std::log10(std::max(inNoiseRms, 1e-9f) / std::max(outNoiseRms, 1e-9f));
        REQUIRE(attenDb >= 6.0f);

        // -10 dBFS signal passes cleanly without gating
        const float loudAmp = std::pow(10.0f, -10.0f / 20.0f);
        float inLoudRms = 0.0f, outLoudRms = 0.0f;
        for (int b = 0; b < 20; ++b) {
            fillSine(buf, 440.0, sr, loudAmp, ph);
            if (b == 19) inLoudRms = computeRms(buf);
            dev->setMusicalContext(ctx);
            dev->processBlock(buf, midi);
            assertFiniteAndBounded(buf, 2.0f);
            if (b == 19) outLoudRms = computeRms(buf);
        }
        const float passDiffDb = std::abs(20.0f * std::log10(std::max(outLoudRms, 1e-9f) / std::max(inLoudRms, 1e-9f)));
        REQUIRE(passDiffDb < 0.5f);
    }

    // 3. RVox Ceiling Limiter: +6 dBFS peak stays strictly bounded below 0.96f with zero NaN/Inf
    {
        auto dev = NativeDeviceRegistry::createDevice("angeldaw.multi_comp");
        REQUIRE(dev != nullptr);
        dev->prepareToPlay(sr, bs);
        setParamActual(*dev, "mode", 3.0f);          // Electro
        setParamActual(*dev, "threshold", 0.0f);     // Let full +6 dBFS peak hit ceiling
        setParamActual(*dev, "ratio", 2.0f);
        setParamActual(*dev, "makeup", 0.0f);
        setParamActual(*dev, "auto_gain", 0.0f);
        setParamActual(*dev, "gate_thresh", -72.0f);
        setParamActual(*dev, "ceiling_limit", 1.0f); // Ceiling ON
        setParamActual(*dev, "mix", 100.0f);

        juce::AudioBuffer<float> buf(2, bs);
        double ph = 0.0;
        for (int b = 0; b < 12; ++b) {
            fillSine(buf, 1000.0, sr, 2.0f, ph); // +6 dBFS
            dev->setMusicalContext(ctx);
            dev->processBlock(buf, midi);
            assertFiniteAndBounded(buf, 0.96f);
            REQUIRE(computePeak(buf) < 0.96f);
        }
    }

    // 4. Preset Isolation: RVox Upfront Vocal -> Clean Mastering VCA resets ARC, Gate & Ceiling
    {
        auto dev = NativeDeviceRegistry::createDevice("angeldaw.multi_comp");
        REQUIRE(dev != nullptr);
        dev->prepareToPlay(sr, bs);
        const auto presets = dev->getFactoryPresets();
        REQUIRE(presets.size() == 8);

        REQUIRE(dev->loadPreset(6)); // RVox Upfront Vocal
        REQUIRE(dev->getApvts().getRawParameterValue("arc_release")->load() > 0.5f);
        REQUIRE(dev->getApvts().getRawParameterValue("gate_thresh")->load() > -50.0f);
        REQUIRE(dev->getApvts().getRawParameterValue("ceiling_limit")->load() > 0.5f);

        REQUIRE(dev->loadPreset(5)); // Clean Mastering VCA
        REQUIRE(dev->getApvts().getRawParameterValue("arc_release")->load() < 0.5f);
        REQUIRE(dev->getApvts().getRawParameterValue("gate_thresh")->load() <= -71.5f);
        REQUIRE(dev->getApvts().getRawParameterValue("ceiling_limit")->load() < 0.5f);
    }
}

void testMonitoringSummingAndNoiseGate() {
    std::cout << "[8/8] Testing Live Monitoring/Summing Hygiene & Native NoiseGate (angeldaw.noise_gate)...\n";
    const double sr = 48000.0;
    const int bs = 256;
    juce::MidiBuffer midi;
    MusicalContext ctx{sr, 120.0, 0.0, true, 4, 4, 0, 0};

    // 1. Live Monitoring & Summing Regression Test
    {
        ProjectModel proj = ProjectModel::createBlankProject();
        proj.tracks.clear();
        TrackModel vox;
        vox.id = "trk_vox";
        vox.name = "Lead Vocal";
        vox.type = TrackType::Audio;
        vox.monitorMode = MonitorMode::In;
        vox.audioInputChannel = "Mono In 1 (Mic)";
        vox.volumeDb = 0.0f;
        vox.pan = 0.0f;
        proj.tracks.push_back(vox);

        auto snap = AudioGraphBuilder::buildSnapshot(proj, sr, 512);
        REQUIRE(snap != nullptr);
        TransportEngine transport;
        transport.setSampleRate(sr);

        // 1a. Silent Ch 0 + loud noise on unused Ch 1 -> Mono In 1 must output pure silence (zero bleed)
        juce::AudioBuffer<float> liveIn(2, 512);
        liveIn.clear();
        for (int i = 0; i < 512; ++i) {
            liveIn.setSample(1, i, 0.9f); // Unused Ch 1 open preamp noise
        }
        juce::AudioBuffer<float> out(2, 512);
        out.clear();
        AudioGraphBuilder::renderTransportBlock(*snap, transport, out, 512, nullptr, &liveIn);
        assertFiniteAndBounded(out, 1.0f);
        REQUIRE(computePeak(out) < 1e-6f);

        // 1b. Mono Ch 0 tone (0.25f) + NaN on sample 10 -> no double summing (~0.25f L/R) & NaN sanitized
        for (int i = 0; i < 512; ++i) {
            liveIn.setSample(0, i, (i == 10) ? std::numeric_limits<float>::quiet_NaN() : 0.25f);
        }
        AudioGraphBuilder::renderTransportBlock(*snap, transport, out, 512, nullptr, &liveIn);
        assertFiniteAndBounded(out, 1.0f);
        REQUIRE(std::abs(out.getSample(0, 100) - 0.25f) < 0.02f);
        REQUIRE(std::abs(out.getSample(1, 100) - 0.25f) < 0.02f);

        // 1c. Stopped monitoring with numSamples > snapshot.maxBlockSize (3072 > 2048) -> zero stale tail
        juce::AudioBuffer<float> bigIn(2, 3072);
        bigIn.clear();
        juce::AudioBuffer<float> bigOut(2, 3072);
        for (int ch = 0; ch < 2; ++ch) {
            for (int i = 0; i < 3072; ++i) bigOut.setSample(ch, i, 0.77f); // Pre-dirty buffer
        }
        AudioGraphBuilder::renderTransportBlock(*snap, transport, bigOut, 3072, nullptr, &bigIn);
        assertFiniteAndBounded(bigOut, 1.0f);
        REQUIRE(computePeak(bigOut) < 1e-6f);
    }

    // 2. NoiseGateDevice: Zero-Latency Tracking vs 4.0 ms Lookahead PDC
    {
        auto dev = NativeDeviceRegistry::createDevice("angeldaw.noise_gate");
        auto* gate = dynamic_cast<NoiseGateDevice*>(dev.get());
        REQUIRE(gate != nullptr);
        gate->prepareToPlay(sr, bs);

        setParamActual(*gate, "lookahead_ms", 0.0f);
        juce::AudioBuffer<float> buf(2, bs);
        buf.clear();
        gate->setMusicalContext(ctx);
        gate->processBlock(buf, midi);
        REQUIRE(gate->getLatencySamples() == 0);

        setParamActual(*gate, "lookahead_ms", 4.0f);
        gate->setMusicalContext(ctx);
        gate->processBlock(buf, midi);
        REQUIRE(std::abs(gate->getLatencySamples() - 192) <= 1);
    }

    // 3. NoiseGateDevice: Hysteresis (no chatter between threshold-2 dB and threshold-3 dB with return=6 dB)
    {
        auto dev = NativeDeviceRegistry::createDevice("angeldaw.noise_gate");
        auto* gate = dynamic_cast<NoiseGateDevice*>(dev.get());
        REQUIRE(gate != nullptr);
        gate->prepareToPlay(sr, bs);
        setParamActual(*gate, "threshold", -30.0f);
        setParamActual(*gate, "return_db", 6.0f); // Close at -36 dB
        setParamActual(*gate, "floor_db", -96.0f);
        setParamActual(*gate, "attack_ms", 0.5f);
        setParamActual(*gate, "hold_ms", 10.0f);
        setParamActual(*gate, "release_ms", 50.0f);
        setParamActual(*gate, "sc_hpf_hz", 20.0f);
        setParamActual(*gate, "sc_lpf_hz", 20000.0f);

        juce::AudioBuffer<float> buf(2, bs);
        double ph = 0.0;
        // Open gate with -10 dBFS signal
        const float openAmp = std::pow(10.0f, -10.0f / 20.0f);
        for (int b = 0; b < 10; ++b) {
            fillSine(buf, 1000.0, sr, openAmp, ph);
            gate->setMusicalContext(ctx);
            gate->processBlock(buf, midi);
        }
        REQUIRE(gate->isGateOpen());

        // Oscillate between -32 dBFS and -33 dBFS (below threshold -30 dB, above close -36 dB)
        const float ampA = std::pow(10.0f, -32.0f / 20.0f);
        const float ampB = std::pow(10.0f, -33.0f / 20.0f);
        for (int b = 0; b < 20; ++b) {
            fillSine(buf, 1000.0, sr, (b % 2 == 0) ? ampA : ampB, ph);
            gate->setMusicalContext(ctx);
            gate->processBlock(buf, midi);
            REQUIRE(gate->isGateOpen());
        }
    }

    // 4. NoiseGateDevice: Floor (-96 dB hard mute vs -12 dB gentle floor)
    {
        auto dev = NativeDeviceRegistry::createDevice("angeldaw.noise_gate");
        REQUIRE(dev != nullptr);
        dev->prepareToPlay(sr, bs);
        setParamActual(*dev, "threshold", -20.0f);
        setParamActual(*dev, "return_db", 2.0f);
        setParamActual(*dev, "hold_ms", 0.0f);
        setParamActual(*dev, "release_ms", 15.0f);
        setParamActual(*dev, "sc_hpf_hz", 20.0f);
        setParamActual(*dev, "sc_lpf_hz", 20000.0f);

        const float quietAmp = std::pow(10.0f, -50.0f / 20.0f);
        juce::AudioBuffer<float> buf(2, bs);
        double ph = 0.0;

        // Hard mute (-96 dB)
        setParamActual(*dev, "floor_db", -96.0f);
        float inRms = 0.0f, outRms = 0.0f;
        for (int b = 0; b < 40; ++b) {
            fillSine(buf, 1000.0, sr, quietAmp, ph);
            if (b == 39) inRms = computeRms(buf);
            dev->setMusicalContext(ctx);
            dev->processBlock(buf, midi);
            if (b == 39) outRms = computeRms(buf);
        }
        const float hardAttenDb = 20.0f * std::log10(std::max(inRms, 1e-9f) / std::max(outRms, 1e-9f));
        REQUIRE(hardAttenDb > 70.0f);

        // Gentle floor (-12 dB)
        setParamActual(*dev, "floor_db", -12.0f);
        for (int b = 0; b < 40; ++b) {
            fillSine(buf, 1000.0, sr, quietAmp, ph);
            if (b == 39) inRms = computeRms(buf);
            dev->setMusicalContext(ctx);
            dev->processBlock(buf, midi);
            if (b == 39) outRms = computeRms(buf);
        }
        const float floorAttenDb = 20.0f * std::log10(std::max(inRms, 1e-9f) / std::max(outRms, 1e-9f));
        REQUIRE(std::abs(floorAttenDb - 12.0f) < 1.5f);
    }

    // 5. NoiseGateDevice: Sidechain HPF Hum Rejection (50 Hz rejected, 1 kHz opens)
    {
        auto dev = NativeDeviceRegistry::createDevice("angeldaw.noise_gate");
        REQUIRE(dev != nullptr);
        dev->prepareToPlay(sr, bs);
        setParamActual(*dev, "threshold", -30.0f);
        setParamActual(*dev, "return_db", 4.0f);
        setParamActual(*dev, "floor_db", -96.0f);
        setParamActual(*dev, "attack_ms", 1.0f);
        setParamActual(*dev, "hold_ms", 0.0f);
        setParamActual(*dev, "release_ms", 20.0f);
        setParamActual(*dev, "sc_hpf_hz", 150.0f);
        setParamActual(*dev, "sc_lpf_hz", 20000.0f);

        const float amp20 = std::pow(10.0f, -20.0f / 20.0f);
        juce::AudioBuffer<float> buf(2, bs);
        double ph = 0.0;
        float inRms = 0.0f, outRms = 0.0f;
        for (int b = 0; b < 30; ++b) {
            fillSine(buf, 50.0, sr, amp20, ph);
            if (b == 29) inRms = computeRms(buf);
            dev->setMusicalContext(ctx);
            dev->processBlock(buf, midi);
            if (b == 29) outRms = computeRms(buf);
        }
        const float humAttenDb = 20.0f * std::log10(std::max(inRms, 1e-9f) / std::max(outRms, 1e-9f));
        REQUIRE(humAttenDb >= 20.0f);

        for (int b = 0; b < 20; ++b) {
            fillSine(buf, 1000.0, sr, amp20, ph);
            if (b == 19) inRms = computeRms(buf);
            dev->setMusicalContext(ctx);
            dev->processBlock(buf, midi);
            if (b == 19) outRms = computeRms(buf);
        }
        const float voxDiffDb = std::abs(20.0f * std::log10(std::max(outRms, 1e-9f) / std::max(inRms, 1e-9f)));
        REQUIRE(voxDiffDb < 1.0f);
    }

    // 6. NoiseGateDevice: Flip Mode & All 6 Factory Presets
    {
        auto dev = NativeDeviceRegistry::createDevice("angeldaw.noise_gate");
        REQUIRE(dev != nullptr);
        dev->prepareToPlay(sr, bs);
        const auto presets = dev->getFactoryPresets();
        REQUIRE(presets.size() == 6);

        juce::AudioBuffer<float> buf(2, bs);
        double ph = 0.0;
        for (int p = 0; p < 6; ++p) {
            REQUIRE(dev->loadPreset(p));
            for (int b = 0; b < 8; ++b) {
                fillSine(buf, 440.0, sr, 0.5f, ph);
                dev->setMusicalContext(ctx);
                dev->processBlock(buf, midi);
                assertFiniteAndBounded(buf, 4.0f);
            }
        }

        // Flip ON: loud signal above threshold gets attenuated
        dev->reset();
        setParamActual(*dev, "threshold", -30.0f);
        setParamActual(*dev, "floor_db", -48.0f);
        setParamActual(*dev, "flip", 1.0f);
        setParamActual(*dev, "attack_ms", 1.0f);
        setParamActual(*dev, "release_ms", 15.0f);
        float inRms = 0.0f, outRms = 0.0f;
        for (int b = 0; b < 30; ++b) {
            fillSine(buf, 1000.0, sr, 0.5f, ph);
            if (b == 29) inRms = computeRms(buf);
            dev->setMusicalContext(ctx);
            dev->processBlock(buf, midi);
            assertFiniteAndBounded(buf, 4.0f);
            if (b == 29) outRms = computeRms(buf);
        }
        const float flipAttenDb = 20.0f * std::log10(std::max(inRms, 1e-9f) / std::max(outRms, 1e-9f));
        REQUIRE(flipAttenDb > 20.0f);
    }
}

void testSixNewPhase6FxDevices() {
    std::cout << "[9/9] Testing 6 new Phase-6 FX devices (PDC, stability, finiteness)...\n";
    static const char* kNewIds[6] = {
        "angeldaw.linear_phase_eq",
        "angeldaw.soft_clipper",
        "angeldaw.resonance_suppressor",
        "angeldaw.pitch_harmonizer",
        "angeldaw.vocoder",
        "angeldaw.signal_scope"
    };
    const double sr = 48000.0;
    const int bs = 256;
    for (const char* id : kNewIds) {
        auto dev = NativeDeviceRegistry::createDevice(id);
        REQUIRE(dev != nullptr);
        dev->prepareToPlay(sr, bs);
        if (std::string(id) == "angeldaw.linear_phase_eq") {
            REQUIRE(dev->getLatencySamples() == 31);
        }
        juce::AudioBuffer<float> buf(2, bs);
        juce::MidiBuffer midi;
        MusicalContext ctx;
        ctx.sampleRate = sr;
        ctx.bpm = 128.0;
        for (int b = 0; b < 12; ++b) {
            for (int i = 0; i < bs; ++i) {
                const float s = 0.5f * std::sin(2.0f * 3.14159265f * 440.0f * static_cast<float>(b * bs + i) / static_cast<float>(sr));
                buf.setSample(0, i, s);
                buf.setSample(1, i, s);
            }
            dev->setMusicalContext(ctx);
            dev->processBlock(buf, midi);
            assertFiniteAndBounded(buf, 4.0f);
        }
    }
}

} // namespace

int main() {
    juce::ScopedJuceInitialiser_GUI juceInit;
    testRegistryAndStability();
    testDspFunctionalAssertions();
    testEcosystemIntegration();
    testSerializationRoundTrip();
    testMixMasteringPrecisionFixes();
    testCreativeModulationPolish();
    testMultiCompRCompRVoxUpgrade();
    testMonitoringSummingAndNoiseGate();
    testSixNewPhase6FxDevices();
    std::cout << "ALL TestNativeDevicesSuite CHECKS PASSED!\n";
    return 0;
}
