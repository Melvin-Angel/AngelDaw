#include "audio/AudioGraphBuilder.h"
#include "audio/dsp/ParallelRackProcessor.h"
#include "audio/TrackMeterState.h"
#include "model/DeviceModel.h"
#include "model/FxRackModel.h"
#include "model/ProjectModel.h"
#include "model/ProjectSerializer.h"

#include <cassert>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <memory>

using namespace angeldaw;

#define CHECK(cond)                                                                                   \
    do {                                                                                              \
        if (!(cond)) {                                                                                \
            std::cerr << "FAILED: " << #cond << " at line " << __LINE__ << "\n";                      \
            std::exit(1);                                                                             \
        }                                                                                              \
    } while (0)

namespace {

class DummyParamPlugin : public juce::AudioPluginInstance {
public:
    explicit DummyParamPlugin(int latency = 0) : latency_(latency) {
        juce::AudioProcessor::addParameter(param0 = new juce::AudioParameterFloat(juce::ParameterID{"p0", 1}, "Cutoff", 0.0f, 1.0f, 0.5f));
        juce::AudioProcessor::addParameter(param1 = new juce::AudioParameterFloat(juce::ParameterID{"p1", 1}, "Resonance", 0.0f, 1.0f, 0.25f));
        setLatencySamples(latency_);
    }

    void fillInPluginDescription(juce::PluginDescription& d) const override {
        d.name = "DummyParamPlugin";
        d.pluginFormatName = "VST3";
    }
    const juce::String getName() const override { return "DummyParamPlugin"; }
    void prepareToPlay(double, int) override {}
    void releaseResources() override {}
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override { ++processCalls; }
    double getTailLengthSeconds() const override { return 0.0; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override {}
    void setStateInformation(const void*, int) override {}

    juce::AudioParameterFloat* param0 = nullptr;
    juce::AudioParameterFloat* param1 = nullptr;
    int processCalls = 0;

private:
    int latency_ = 0;
};

void testTrackMeterAtomicsAndClipLatch() {
    TrackMeterAtomics atomics;
    atomics.updateFromAudioThread(0.5f, 0.8f, 0.4f, 0.6f);
    auto r = atomics.read();
    CHECK(std::abs(r.peakL - 0.5f) < 1e-6f);
    CHECK(std::abs(r.peakR - 0.8f) < 1e-6f);
    CHECK(!r.clippedL && !r.clippedR);

    // > 0.0 dBFS latches clip
    atomics.updateFromAudioThread(1.05f, 0.9f, 1.0f, 0.9f);
    atomics.updateFromAudioThread(0.2f, 0.2f, 0.2f, 0.2f); // Subsequent quiet block keeps latch
    r = atomics.read();
    CHECK(r.clippedL && !r.clippedR);

    atomics.resetClip();
    r = atomics.read();
    CHECK(!r.clippedL && !r.clippedR);

    // Graph-level clip latch check
    ProjectModel proj;
    auto& trk = proj.addTrack(TrackType::Audio, "Hot Vocal");
    auto snap = AudioGraphBuilder::buildSnapshot(proj, 44100.0, 64, nullptr, nullptr);
    AudioBusNode* node = nullptr;
    for (auto& n : snap->nodes) {
        if (n->trackId == trk.id) { node = n.get(); break; }
    }
    CHECK(node != nullptr);
    node->hasInputSource = true;
    node->inputSource.setSize(2, 64);
    for (int i = 0; i < 64; ++i) {
        node->inputSource.setSample(0, i, 1.25f);
        node->inputSource.setSample(1, i, 0.5f);
    }
    juce::AudioBuffer<float> out(2, 64);
    AudioGraphBuilder::renderBlock(*snap, out, 64, 0, false, nullptr, nullptr, false, nullptr, false);
    CHECK(node->clippedL.load(std::memory_order_relaxed));
    CHECK(!node->clippedR.load(std::memory_order_relaxed));
    node->clippedL.store(false, std::memory_order_relaxed);
    CHECK(!node->clippedL.load(std::memory_order_relaxed));
    std::cout << "[PASS] Lock-free track peak & latching clip detection (> 0.0 dBFS latch & reset)\n";
}

void testDeviceGroupFlatteningBypassAndMacroAutomation() {
    ProjectModel proj;
    auto& trk = proj.addTrack(TrackType::Audio, "Grouped FX Track");

    auto plugA = std::make_shared<DummyParamPlugin>(12);
    auto plugB = std::make_shared<DummyParamPlugin>(20);

    PluginSlotModel slotA;
    slotA.slotId = "slot_a";
    slotA.pluginId = "vst3_a";
    slotA.pluginName = "Plugin A";

    PluginSlotModel slotB;
    slotB.slotId = "slot_b";
    slotB.pluginId = "vst3_b";
    slotB.pluginName = "Plugin B";

    DeviceGroupModel grp;
    grp.id = "grp_1";
    grp.name = "Tone & Air";
    grp.bypassed = false;
    grp.devicesCollapsed = true;
    grp.visibleMacroCount = 8;
    grp.ensureDefaultMacros();
    grp.childDevices = { slotA, slotB };

    // Macro 0 maps to slot_a param 0 [0.2 .. 0.8] and slot_b param 1 inverted [0.9 .. 0.1]
    grp.macros[0].name = "Color";
    grp.macros[0].normalizedValue = 0.75f;
    grp.macros[0].mappings = {
        { "slot_a", 0, "Cutoff", 0.2f, 0.8f },
        { "slot_b", 1, "Resonance", 0.9f, 0.1f }
    };
    trk.deviceGroups.push_back(grp);

    // Check evaluateMacroMapping math (normal + inverted)
    CHECK(std::abs(evaluateMacroMapping(0.75f, grp.macros[0].mappings[0]) - 0.65f) < 1e-5f);
    CHECK(std::abs(evaluateMacroMapping(0.75f, grp.macros[0].mappings[1]) - 0.30f) < 1e-5f);

    // GroupMacro automation lane fanning out to both child plugins
    AutomationLaneModel macroLane;
    macroLane.id = "auto_m0";
    macroLane.targetType = AutomationTargetType::GroupMacro;
    macroLane.targetSlotId = "grp_1";
    macroLane.paramIndex = 0;
    macroLane.points = { { 0.0, 1.0f } };
    trk.automationLanes.push_back(macroLane);

    auto lookup = [&](const std::string& sid) -> std::shared_ptr<juce::AudioPluginInstance> {
        if (sid == "slot_a") return plugA;
        if (sid == "slot_b") return plugB;
        return nullptr;
    };

    auto snap = AudioGraphBuilder::buildSnapshot(proj, 44100.0, 64, lookup, nullptr);
    AudioBusNode* node = nullptr;
    for (auto& n : snap->nodes) {
        if (n->trackId == trk.id) { node = n.get(); break; }
    }
    CHECK(node != nullptr);
    CHECK(node->plugins.size() == 2);
    CHECK(node->ownLatencySamples == 32); // 12 + 20 flattened PDC

    juce::AudioBuffer<float> out(2, 64);
    AudioGraphBuilder::renderBlock(*snap, out, 64, 0, true, nullptr, nullptr, false, nullptr, false);
    CHECK(plugA->processCalls == 1 && plugB->processCalls == 1);
    // At macroVal = 1.0: slot_a p0 -> 0.8, slot_b p1 -> 0.1
    CHECK(std::abs(plugA->param0->get() - 0.8f) < 1e-4f);
    CHECK(std::abs(plugB->param1->get() - 0.1f) < 1e-4f);

    // Group bypass propagates to flattened children
    trk.deviceGroups[0].bypassed = true;
    auto snapBypassed = AudioGraphBuilder::buildSnapshot(proj, 44100.0, 64, lookup, nullptr);
    AudioBusNode* nodeByp = nullptr;
    for (auto& n : snapBypassed->nodes) {
        if (n->trackId == trk.id) { nodeByp = n.get(); break; }
    }
    CHECK(nodeByp != nullptr);
    CHECK(nodeByp->plugins.size() == 2);
    CHECK(nodeByp->plugins[0]->bypassed.load() && nodeByp->plugins[1]->bypassed.load());
    std::cout << "[PASS] DeviceGroupModel flattening, group bypass, and multi-device Macro fan-out (normal + inverted)\n";
}

void testGroupAndMacroSerializationRoundTrip() {
    ProjectModel proj;
    auto& trk = proj.addTrack(TrackType::Midi, "Synth Rack");

    DeviceGroupModel grp;
    grp.id = "grp_ser";
    grp.name = "Warmth Rack";
    grp.devicesCollapsed = true;
    grp.stripFolded = false;
    grp.macrosVisible = true;
    grp.visibleMacroCount = 8;
    grp.insertIndex = 0;
    grp.ensureDefaultMacros();

    PluginSlotModel child;
    child.slotId = "c1";
    child.pluginId = "stock:saturator";
    child.pluginName = "Saturator";
    child.formatName = "Stock";
    grp.childDevices.push_back(child);

    grp.macros[0].name = "Drive";
    grp.macros[0].normalizedValue = 0.82f;
    grp.macros[0].mappings.push_back({ "c1", 0, "Drive", 0.1f, 0.95f });
    grp.macros[1].name = "InvertMix";
    grp.macros[1].normalizedValue = 0.4f;
    grp.macros[1].mappings.push_back({ "c1", 2, "Mix", 1.0f, 0.0f });
    trk.deviceGroups.push_back(grp);

    const auto tmpDir = std::filesystem::temp_directory_path() / "angeldaw_test_macro_racks";
    std::error_code ec;
    std::filesystem::remove_all(tmpDir, ec);
    CHECK(ProjectSerializer::saveProject(proj, tmpDir));

    ProjectModel loaded;
    CHECK(ProjectSerializer::loadProject(tmpDir, loaded));
    CHECK(loaded.tracks.size() == 1);
    CHECK(loaded.tracks[0].deviceGroups.size() == 1);
    const auto& lg = loaded.tracks[0].deviceGroups[0];
    CHECK(lg.name == "Warmth Rack");
    CHECK(lg.devicesCollapsed == true);
    CHECK(lg.childDevices.size() == 1 && lg.childDevices[0].slotId == "c1");
    CHECK(lg.macros.size() >= 8);
    CHECK(lg.macros[0].name == "Drive" && std::abs(lg.macros[0].normalizedValue - 0.82f) < 1e-4f);
    CHECK(lg.macros[0].mappings.size() == 1 && std::abs(lg.macros[0].mappings[0].maxNormalized - 0.95f) < 1e-4f);
    CHECK(lg.macros[1].mappings.size() == 1 && lg.macros[1].mappings[0].minNormalized > lg.macros[1].mappings[0].maxNormalized);

    // Rack preset round-trip
    FxRackPreset rack;
    rack.name = "Warmth Preset";
    rack.category = "FX";
    rack.deviceGroups.push_back(grp);
    const auto rackFile = tmpDir / "warmth.angeldawrack.json";
    CHECK(FxRackLibrary::saveRack(rack, rackFile));

    FxRackPreset loadedRack;
    CHECK(FxRackLibrary::loadRack(rackFile, loadedRack));
    CHECK(loadedRack.deviceGroups.size() == 1);
    CHECK(loadedRack.deviceGroups[0].devicesCollapsed == true);
    CHECK(loadedRack.deviceGroups[0].macros[0].mappings.size() == 1);

    std::filesystem::remove_all(tmpDir, ec);
    std::cout << "[PASS] DeviceGroupModel, collapsed state, Macro Knobs & Mappings serialization (project + rack)\n";
}

void testParallelRackProcessorLr4AndPdc() {
    ParallelRackProcessor prp;
    prp.prepare(48000.0, 1024);

    // 1. Branch PDC delay alignment check
    juce::AudioBuffer<float> imp(2, 64);
    imp.clear();
    imp.setSample(0, 0, 1.0f);
    imp.setSample(1, 0, 1.0f);
    prp.applyBranchDelay(0, imp, 17);
    CHECK(std::abs(imp.getSample(0, 17) - 1.0f) < 1e-4f);
    CHECK(std::abs(imp.getSample(0, 0)) < 1e-6f);

    // 2. 3-band LR4 split energy preservation
    juce::AudioBuffer<float> src(2, 512), lo(2, 512), mid(2, 512), hi(2, 512);
    for (int i = 0; i < 512; ++i) {
        const float s = 0.5f * std::sin(2.0f * 3.14159265f * 80.0f * i / 48000.0f)
                      + 0.5f * std::sin(2.0f * 3.14159265f * 8000.0f * i / 48000.0f);
        src.setSample(0, i, s);
        src.setSample(1, i, s);
    }
    prp.reset();
    prp.split3Band(src, lo, mid, hi, 180.0f, 3200.0f);
    CHECK(lo.getRMSLevel(0, 128, 384) > 0.1f);
    CHECK(hi.getRMSLevel(0, 128, 384) > 0.1f);
    std::cout << "[PASS] ParallelRackProcessor LR4 3-band split & PDC branch delay\n";
}

} // namespace

int main() {
    juce::ScopedJuceInitialiser_GUI juceInit;
    testTrackMeterAtomicsAndClipLatch();
    testDeviceGroupFlatteningBypassAndMacroAutomation();
    testGroupAndMacroSerializationRoundTrip();
    testParallelRackProcessorLr4AndPdc();
    std::cout << "TestMixerAndMacroRacks passed.\n";
    return 0;
}
