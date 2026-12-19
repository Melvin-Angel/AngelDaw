#include "../src/audio/native/midi/MidiFxDevices.h"
#include "../src/model/DeviceModel.h"
#include "../src/model/FxRackModel.h"
#include "../src/model/ProjectSerializer.h"

#include <cmath>
#include <filesystem>
#include <iostream>

#define REQUIRE(cond) do { if (!(cond)) { std::cerr << "FAIL line " << __LINE__ << ": " << #cond << "\n"; return 1; } } while (0)

using namespace angeldaw;

int main() {
    const double sr = 48000.0;
    const int bs = 256;

    // 1. MidiArpeggiatorFx
    {
        MidiArpeggiatorFx arp;
        arp.prepare(sr);
        arp.mode = SynthArpeggiator::Mode::Up;
        arp.rateBeats = 0.25;
        arp.octaves = 2;

        juce::MidiBuffer midi;
        midi.addEvent(juce::MidiMessage::noteOn(1, 60, 0.9f), 0);
        midi.addEvent(juce::MidiMessage::noteOn(1, 64, 0.9f), 0);
        int noteOns = 0;
        for (int b = 0; b < 40; ++b) {
            arp.processBlock(midi, bs, 120.0);
            for (const auto m : midi) if (m.getMessage().isNoteOn()) ++noteOns;
            midi.clear();
        }
        REQUIRE(noteOns >= 2);
    }

    // 2. MidiNoteRepeatFx
    {
        MidiNoteRepeatFx rep;
        rep.prepare(sr);
        rep.rateBeats = 0.125; // 1/32
        rep.velocityRamp = -0.05f;
        juce::MidiBuffer midi;
        midi.addEvent(juce::MidiMessage::noteOn(1, 42, 0.9f), 0);
        int noteOns = 0;
        for (int b = 0; b < 30; ++b) {
            rep.processBlock(midi, bs, 120.0);
            for (const auto m : midi) if (m.getMessage().isNoteOn()) ++noteOns;
            midi.clear();
        }
        REQUIRE(noteOns >= 2);
    }

    // 3. MidiEchoFx
    {
        MidiEchoFx echo;
        echo.prepare(sr);
        echo.delayBeats = 0.125;
        echo.repeats = 3;
        echo.velocityDecay = 0.7f;
        echo.pitchStepSemis = 2;

        juce::MidiBuffer midi;
        midi.addEvent(juce::MidiMessage::noteOn(1, 60, 0.9f), 0);
        int noteOns = 0;
        for (int b = 0; b < 100; ++b) {
            echo.processBlock(midi, bs, 120.0);
            for (const auto m : midi) if (m.getMessage().isNoteOn()) ++noteOns;
            midi.clear();
        }
        REQUIRE(noteOns >= 3);
    }

    // 4. MidiChordStrumFx
    {
        MidiChordStrumFx strum;
        strum.prepare(sr);
        strum.preset = MidiChordStrumFx::ChordPreset::Min7;
        strum.strumMs = 1.0f;
        juce::MidiBuffer midi;
        midi.addEvent(juce::MidiMessage::noteOn(1, 60, 0.85f), 0);
        strum.processBlock(midi, bs);
        int noteOns = 0;
        for (const auto m : midi) if (m.getMessage().isNoteOn()) ++noteOns;
        REQUIRE(noteOns == 4);
    }

    // 5. Phase 5: Parallel Rack + Macro Snapshots + Instrument Rack serialization round-trip
    {
        DeviceGroupModel grp;
        grp.id = "grp_par";
        grp.name = "Parallel Test";
        grp.routingMode = DeviceGroupRoutingMode::MultibandSplit;
        grp.isInstrumentRack = true;
        grp.chainSelector = 42.0f;
        grp.lowMidSplitHz = 160.0f;
        grp.midHighSplitHz = 3600.0f;
        grp.visibleMacroCount = 4;
        grp.ensureDefaultMacros();
        grp.macros[0].normalizedValue = 0.25f;
        grp.captureMacroSnapshot(0, "A");
        grp.macros[0].normalizedValue = 0.85f;
        grp.captureMacroSnapshot(1, "B");
        grp.recallMacroSnapshot(0, 0.5f);
        REQUIRE(std::abs(grp.macros[0].normalizedValue - 0.55f) < 1e-4f);

        ParallelChainModel ch;
        ch.id = "ch_0";
        ch.name = "Low";
        ch.gainDb = -1.5f;
        ch.keyLow = 24;
        ch.keyHigh = 60;
        grp.parallelChains.push_back(ch);

        FxRackPreset rack;
        rack.name = "Parallel Snapshot Rack";
        rack.category = "Creative";
        rack.deviceGroups.push_back(grp);

        const auto tmp = std::filesystem::temp_directory_path() / "angeldaw_phase5_rack.angeldawrack.json";
        REQUIRE(FxRackLibrary::saveRack(rack, tmp));
        FxRackPreset loaded;
        REQUIRE(FxRackLibrary::loadRack(tmp, loaded));
        std::error_code ec;
        std::filesystem::remove(tmp, ec);

        REQUIRE(loaded.deviceGroups.size() == 1);
        const auto& lg = loaded.deviceGroups[0];
        REQUIRE(lg.routingMode == DeviceGroupRoutingMode::MultibandSplit);
        REQUIRE(lg.isInstrumentRack);
        REQUIRE(std::abs(lg.chainSelector - 42.0f) < 1e-4f);
        REQUIRE(lg.parallelChains.size() == 1);
        REQUIRE(lg.parallelChains[0].keyHigh == 60);
        REQUIRE(lg.macroSnapshots.size() == 2);
    }

    std::cout << "ALL TestMidiFxSuite CHECKS PASSED!\n";
    return 0;
}
