#include "../src/audio/AudioGraphBuilder.h"
#include "../src/audio/MasteringMeter.h"
#include "../src/audio/dsp/StockDevices.h"
#include "../src/model/ProjectModel.h"

#include <cassert>
#include <cmath>
#include <iostream>
#include <memory>
#include <unordered_map>

using namespace angeldaw;

namespace {

class FixedLatencyDummyPlugin final : public StockPluginBase {
public:
    explicit FixedLatencyDummyPlugin(int latencySamples)
        : StockPluginBase("test:latency", "LatencyDummy") {
        setLatencySamples(latencySamples);
    }
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override {}
};

void testPdcParallelAlignment() {
    ProjectModel proj;
    const std::string dryId = proj.addTrack(TrackType::Audio, "DryParallel").id;
    const std::string wetId = proj.addTrack(TrackType::Audio, "LatentParallel").id;
    auto* wetTrack = proj.findTrackById(wetId);

    PluginSlotModel latSlot;
    latSlot.slotId = "slot_lat_128";
    latSlot.pluginId = "test:latency";
    latSlot.pluginName = "LatencyDummy";
    wetTrack->pluginSlots.push_back(latSlot);

    auto latPlugin = std::make_shared<FixedLatencyDummyPlugin>(128);
    latPlugin->prepareToPlay(44100.0, 256);

    auto snap = AudioGraphBuilder::buildSnapshot(
        proj, 44100.0, 256,
        [&](const std::string& id) -> std::shared_ptr<juce::AudioPluginInstance> {
            return (id == "slot_lat_128") ? latPlugin : nullptr;
        },
        nullptr);

    assert(snap->totalLatencySamples == 128);
    auto* dryNode = snap->findNodeByTrackId(dryId);
    assert(dryNode != nullptr);
    assert(dryNode->mainPdcDelay.getDelaySamples() == 128);

    // Feed an impulse at sample 0 to dryTrack only -> must emerge at sample 128 on Master!
    dryNode->hasInputSource = true;
    dryNode->inputSource.clear();
    dryNode->inputSource.setSample(0, 0, 1.0f);
    dryNode->inputSource.setSample(1, 0, 1.0f);

    juce::AudioBuffer<float> out(2, 256);
    AudioGraphBuilder::renderBlock(*snap, out, 256);

    // Sample 0 must be 0.0 (delayed by 128 samples to match latent parallel bus)
    assert(std::abs(out.getSample(0, 0)) < 1e-5f);
    assert(std::abs(out.getSample(0, 128)) > 0.8f);
    std::cout << "[PASS] PDC parallel bus alignment (128 samples)" << std::endl;
}

void testSidechainDucking() {
    auto runScenario = [](bool enableSidechain) -> float {
        ProjectModel proj;
        const std::string kickId = proj.addTrack(TrackType::Audio, "Kick").id;
        const std::string bassId = proj.addTrack(TrackType::Audio, "Bass808").id;
        auto* bassTrack = proj.findTrackById(bassId);

        PluginSlotModel compSlot;
        compSlot.slotId = "slot_sc_comp";
        compSlot.pluginId = "stock:compressor";
        compSlot.pluginName = "Compressor";
        if (enableSidechain) {
            compSlot.sidechainSourceTrackId = kickId;
        }
        bassTrack->pluginSlots.push_back(compSlot);

        auto comp = createStockPluginInstance("stock:compressor");
        // Threshold -12dB (norm 0.75), Ratio 10:1, Attack 0.5ms, Mix 100%
        comp->getParameters()[0]->setValue(0.75f);
        comp->getParameters()[1]->setValue(0.5f);
        comp->getParameters()[2]->setValue(0.0f);
        comp->getParameters()[5]->setValue(1.0f);
        comp->prepareToPlay(44100.0, 512);

        auto snap = AudioGraphBuilder::buildSnapshot(
            proj, 44100.0, 512,
            [&](const std::string& id) { return (id == "slot_sc_comp") ? comp : nullptr; },
            nullptr);

        auto* kickNode = snap->findNodeByTrackId(kickId);
        auto* bassNode = snap->findNodeByTrackId(bassId);
        assert(kickNode && bassNode);

        // Kick has loud 0.9 signal
        kickNode->hasInputSource = true;
        for (int i = 0; i < 512; ++i) {
            kickNode->inputSource.setSample(0, i, 0.9f);
            kickNode->inputSource.setSample(1, i, 0.9f);
        }

        // Bass has quiet 0.05 (-26dB) signal: below -12dB threshold unless sidechained by Kick (0.9)
        bassNode->hasInputSource = true;
        for (int i = 0; i < 512; ++i) {
            bassNode->inputSource.setSample(0, i, 0.05f);
            bassNode->inputSource.setSample(1, i, 0.05f);
        }

        juce::AudioBuffer<float> out(2, 512);
        AudioGraphBuilder::renderBlock(*snap, out, 512);
        return bassNode->buffer.getRMSLevel(0, 256, 256);
    };

    const float rmsNoSc = runScenario(false);
    const float rmsWithSc = runScenario(true);
    assert(rmsWithSc < rmsNoSc * 0.6f);
    std::cout << "[PASS] Sidechain ducking (no-SC RMS=" << rmsNoSc << ", SC RMS=" << rmsWithSc << ")" << std::endl;
}

void testGainStagingAndMasteringMeter() {
    // 1. Gain-staging trim + pre/post peak metering
    ProjectModel proj;
    auto& trk = proj.addTrack(TrackType::Audio, "Vocal");
    trk.inputGainDb = 6.0206f; // ~2.0x pre-fader
    trk.volumeDb = -6.0206f;   // ~0.5x post-fader

    auto snap = AudioGraphBuilder::buildSnapshot(proj, 44100.0, 512);
    auto* node = snap->findNodeByTrackId(trk.id);
    assert(node != nullptr);
    node->hasInputSource = true;
    for (int i = 0; i < 512; ++i) {
        node->inputSource.setSample(0, i, 0.25f);
        node->inputSource.setSample(1, i, 0.25f);
    }
    juce::AudioBuffer<float> out(2, 512);
    AudioGraphBuilder::renderBlock(*snap, out, 512);
    const float pre = node->prePeakL.load(std::memory_order_relaxed);
    const float post = node->peakL.load(std::memory_order_relaxed);
    assert(pre > 0.48f && pre < 0.52f);
    assert(post > 0.23f && post < 0.27f);

    // 2. MasteringMeter LUFS + FFT spectrum
    MasteringMeter meter;
    meter.prepare(48000.0);
    meter.setSlopeMode(MasteringMeter::SlopeMode::Flat);
    // Feed 1.0s of 1 kHz sine at -18 dBFS (amp ~ 0.12589)
    const float amp = std::pow(10.0f, -18.0f / 20.0f);
    std::vector<float> l(4800, 0.0f), r(4800, 0.0f);
    for (int block = 0; block < 10; ++block) {
        for (int i = 0; i < 4800; ++i) {
            const double phase = 2.0 * 3.14159265358979323846 * 1000.0 * static_cast<double>(block * 4800 + i) / 48000.0;
            const float s = amp * static_cast<float>(std::sin(phase));
            l[static_cast<size_t>(i)] = s;
            r[static_cast<size_t>(i)] = s;
        }
        meter.pushSamples(l.data(), r.data(), 4800);
        meter.processAvailableSamples();
    }
    const auto loud = meter.getLoudness();
    assert(loud.momentaryLufs > -22.0f && loud.momentaryLufs < -14.0f);
    assert(loud.integratedLufs > -22.0f && loud.integratedLufs < -14.0f);
    assert(loud.truePeakHoldDb > -19.0f && loud.truePeakHoldDb < -17.0f);

    // Verify 1 kHz FFT band is stronger than 100 Hz band
    const auto& spec = meter.getSpectrumDb();
    int band100 = 0, band1k = 0;
    float best100 = 1e9f, best1k = 1e9f;
    for (int b = 0; b < MasteringMeter::kNumSpectrumBands; ++b) {
        const float hz = MasteringMeter::bandIndexToFreqHz(b);
        if (std::abs(hz - 100.0f) < best100) { best100 = std::abs(hz - 100.0f); band100 = b; }
        if (std::abs(hz - 1000.0f) < best1k) { best1k = std::abs(hz - 1000.0f); band1k = b; }
    }
    assert(spec[static_cast<size_t>(band1k)] > spec[static_cast<size_t>(band100)] + 20.0f);

    meter.resetIntegrated();
    assert(meter.getLoudness().integratedLufs <= -69.5f);
    std::cout << "[PASS] Gain-staging & MasteringMeter LUFS/FFT (M=" << loud.momentaryLufs
              << " LUFS, I=" << loud.integratedLufs << " LUFS)" << std::endl;
}

} // namespace

int main() {
    testPdcParallelAlignment();
    testSidechainDucking();
    testGainStagingAndMasteringMeter();
    return 0;
}
