#include "../src/audio/dsp/DrumRackProcessor.h"
#include "../src/audio/native/NativeDeviceRegistry.h"
#include "../src/audio/native/devices/MultiSamplerDevice.h"
#include "../src/audio/native/devices/QuickSamplerDevice.h"
#include "../src/audio/native/samplers/SampleAsset.h"
#include "../src/audio/native/samplers/SamplerVoiceCore.h"

#include <cassert>
#include <cmath>
#include <iostream>

using namespace angeldaw;

namespace {

constexpr double kPi = 3.14159265358979323846;

std::shared_ptr<const SampleAsset> makeTestToneAsset(double freqHz, double sr, double durSec, const std::string& name, int rootKey = 60) {
    const int n = static_cast<int>(sr * durSec);
    juce::AudioBuffer<float> buf(2, n);
    for (int i = 0; i < n; ++i) {
        const float s = 0.7f * static_cast<float>(std::sin(2.0 * kPi * freqHz * static_cast<double>(i) / sr));
        buf.setSample(0, i, s);
        buf.setSample(1, i, s);
    }
    return SampleAsset::createFromBuffer(buf, sr, name, rootKey);
}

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
            assert(std::abs(p[i]) <= 50.0f);
        }
    }
}

void testSampleAssetAndVoiceCore() {
    std::cout << "[1/4] Testing SampleAsset & SamplerVoiceCore...\n";
    auto asset = makeTestToneAsset(261.625565, 48000.0, 0.5, "Piano_C3.wav", 60);
    assert(asset != nullptr && asset->isValid());
    assert(asset->peakMax.size() == SampleAsset::kPeakCacheBins);
    assert(SampleAsset::parseMidiNoteFromFilename("808_F#2.wav") == 42 + 12); // F#2 = 54
    assert(asset->computePeakNormalizeGain() > 1.0f);
    const int zc = asset->findNearestZeroCrossing(100, 128);
    assert(zc >= 0 && zc < asset->getNumSamples());

    SamplerVoiceCore core;
    core.prepare(48000.0);
    SamplerVoiceParams params;
    params.playbackMode = SamplerVoiceParams::PlaybackMode::Classic;
    params.loopMode = SamplerVoiceParams::LoopMode::Forward;
    params.loopStartSample = 1000;
    params.loopEndSample = 10000;
    params.filterEnabled = true;
    params.filterCutoffHz = 4000.0f;

    core.noteOn(asset.get(), 64, 0.9f, params);
    core.noteOn(asset.get(), 67, 0.8f, params);
    assert(core.getActiveVoiceCount() == 2);

    juce::AudioBuffer<float> out(2, 512);
    out.clear();
    MusicalContext ctx{ 48000.0, 140.0, 0.0, true, 4, 4, 0, 0 };
    core.renderBlock(out, 0, 512, params, ctx);
    assertFiniteAndBounded(out);
    assert(computePeak(out) > 0.05f);

    // Mono/Legato slide test
    params.monoLegato = true;
    params.glideMs = 30.0f;
    core.noteOn(asset.get(), 72, 0.9f, params, 0, true);
    out.clear();
    core.renderBlock(out, 0, 512, params, ctx);
    assertFiniteAndBounded(out);
    assert(computePeak(out) > 0.05f);
}

void testQuickSampler() {
    std::cout << "[2/4] Testing QuickSamplerDevice (Classic, 1-Shot, Slice)...\n";
    auto inst = NativeDeviceRegistry::createDevice("angeldaw.quick_sampler");
    assert(inst != nullptr && inst->isNativeInstrument());
    auto* qs = dynamic_cast<QuickSamplerDevice*>(inst.get());
    assert(qs != nullptr);

    qs->prepareToPlay(48000.0, 256);
    auto asset = makeTestToneAsset(220.0, 48000.0, 1.0, "Loop_A2.wav", 57);
    qs->setSampleAsset(asset);

    // Classic mode
    if (auto* p = qs->getApvts().getParameter("mode")) {
        p->setValueNotifyingHost(p->convertTo0to1(0.0f));
    }
    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::noteOn(1, 60, 0.85f), 0);
    juce::AudioBuffer<float> buf(2, 256);
    buf.clear();
    qs->processBlock(buf, midi);
    assertFiniteAndBounded(buf);
    assert(computePeak(buf) > 0.02f);

    // Slice mode (Region 8 slices, C1 = 36)
    if (auto* p = qs->getApvts().getParameter("mode")) {
        p->setValueNotifyingHost(p->convertTo0to1(2.0f));
    }
    qs->reslice(2 /* Region */, 8.0f);
    assert(qs->getSliceDefinitions().size() == 8);

    midi.clear();
    midi.addEvent(juce::MidiMessage::noteOn(1, 38, 0.9f), 0);
    for (int i = 0; i < 400; ++i) {
        buf.clear();
        qs->processBlock(buf, midi);
        midi.clear();
        assertFiniteAndBounded(buf);
    }

    // State round-trip
    juce::MemoryBlock mb;
    qs->getStateInformation(mb);
    auto inst2 = NativeDeviceRegistry::createDevice("angeldaw.quick_sampler");
    inst2->prepareToPlay(48000.0, 256);
    inst2->setStateInformation(mb.getData(), static_cast<int>(mb.getSize()));
    auto* qs2 = dynamic_cast<QuickSamplerDevice*>(inst2.get());
    assert(qs2 != nullptr && qs2->getSliceMarkersNorm().size() == qs->getSliceMarkersNorm().size());
}

void testMultiSampler() {
    std::cout << "[3/4] Testing MultiSamplerDevice (Zones, Round-Robin, Auto-Map)...\n";
    auto inst = NativeDeviceRegistry::createDevice("angeldaw.multi_sampler");
    assert(inst != nullptr && inst->isNativeInstrument());
    auto* ms = dynamic_cast<MultiSamplerDevice*>(inst.get());
    assert(ms != nullptr);

    ms->prepareToPlay(48000.0, 256);

    MultiSamplerDevice::SampleZone z1;
    z1.id = 1;
    z1.asset = makeTestToneAsset(130.81, 48000.0, 0.4, "Bass_C2.wav", 48);
    z1.displayName = "Bass_C2";
    z1.rootKey = 48;
    z1.lowKey = 0;
    z1.highKey = 59;
    z1.lowVel = 1;
    z1.highVel = 127;

    MultiSamplerDevice::SampleZone z2;
    z2.id = 2;
    z2.asset = makeTestToneAsset(523.25, 48000.0, 0.4, "Lead_C4.wav", 72);
    z2.displayName = "Lead_C4";
    z2.rootKey = 72;
    z2.lowKey = 60;
    z2.highKey = 127;
    z2.lowVel = 1;
    z2.highVel = 127;

    ms->addZone(z1);
    ms->addZone(z2);
    assert(ms->getZoneCount() == 2);

    ms->autoMapByPitch();
    const auto zones = ms->getZonesSnapshot();
    assert(zones.size() == 2);
    assert(zones[0].highKey < zones[1].lowKey);

    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::noteOn(1, 48, 0.9f), 0);
    midi.addEvent(juce::MidiMessage::noteOn(1, 72, 0.9f), 10);
    juce::AudioBuffer<float> buf(2, 256);
    buf.clear();
    ms->processBlock(buf, midi);
    assertFiniteAndBounded(buf);
    assert(computePeak(buf) > 0.05f);

    // State round-trip
    juce::MemoryBlock mb;
    ms->getStateInformation(mb);
    auto inst2 = NativeDeviceRegistry::createDevice("angeldaw.multi_sampler");
    inst2->prepareToPlay(48000.0, 256);
    inst2->setStateInformation(mb.getData(), static_cast<int>(mb.getSize()));
    auto* ms2 = dynamic_cast<MultiSamplerDevice*>(inst2.get());
    assert(ms2 != nullptr && ms2->getZoneCount() == 2);
}

void testDrumRackUpgrade() {
    std::cout << "[4/4] Testing DrumRackProcessor upgraded SamplerVoiceCore pads...\n";
    DrumRackModel model;
    model.enabled = true;
    DrumSlotModel pad;
    pad.slotId = "pad_0";
    pad.name = "Kick";
    pad.midiNote = 36;
    pad.chokeGroup = 1;
    model.slots.push_back(pad);

    DrumRackProcessor proc;
    proc.prepare(model, 48000.0, 256, nullptr, nullptr);
    assert(proc.getRowCount() == 1);

    juce::AudioBuffer<float> out(2, 256);
    out.clear();
    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::noteOn(1, 36, 0.95f), 0);
    proc.processBlock(out, midi, nullptr, 0, true, 256);
    assertFiniteAndBounded(out);
    assert(computePeak(out) > 0.05f);
}

} // namespace

int main() {
    juce::ScopedJuceInitialiser_GUI juceInit;
    testSampleAssetAndVoiceCore();
    testQuickSampler();
    testMultiSampler();
    testDrumRackUpgrade();
    std::cout << "ALL TestNativeSamplersSuite CHECKS PASSED!\n";
    return 0;
}
