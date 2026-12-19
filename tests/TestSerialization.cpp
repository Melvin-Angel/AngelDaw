#include "model/FxRackModel.h"
#include "model/ProjectCommands.h"
#include "model/ProjectModel.h"
#include "model/ProjectSerializer.h"

#include <cassert>
#include <filesystem>
#include <iostream>

using namespace angeldaw;

#define REQUIRE(cond) do { if (!(cond)) { std::cerr << "FAIL line " << __LINE__ << ": " << #cond << "\n"; return 1; } } while (0)

int main() {
    const auto tmpDir = std::filesystem::temp_directory_path() / "angeldaw_test_bundle";
    std::error_code ec;
    std::filesystem::remove_all(tmpDir, ec);

    ProjectModel proj = ProjectModel::createDefaultDemoProject();
    proj.projectName = "Serialization Check";
    proj.bpm = 148.5;
    proj.projectKey = { PitchClass::FSharp, ScaleType::Dorian };

    if (!proj.tracks.empty()) {
        PluginSlotModel slot;
        slot.slotId = "slot_test";
        slot.pluginId = "vst3_test";
        slot.pluginName = "Pro-Q";
        slot.pinnedParamIndices = { 2, 7, 14 };
        proj.tracks.front().pluginSlots.push_back(slot);
        proj.tracks.front().volumeAutomation = { { 0.0, 0.0f }, { 8.0, -6.0f } };
    }

    // Verify portable relative path conversion
    const auto sampleAbs = tmpDir / "samples" / "kick_808.wav";
    const auto rel = ProjectSerializer::toPortableRelativePath(tmpDir, sampleAbs);
    assert(rel == "./samples/kick_808.wav");

    assert(ProjectSerializer::saveProject(proj, tmpDir));
    assert(std::filesystem::exists(tmpDir / "project.angeldaw.json"));
    assert(std::filesystem::is_directory(tmpDir / "samples"));
    assert(std::filesystem::is_directory(tmpDir / "recordings"));

    ProjectModel reloaded;
    assert(ProjectSerializer::loadProject(tmpDir, reloaded));
    assert(reloaded.projectName == "Serialization Check");
    assert(reloaded.bpm == 148.5);
    assert(reloaded.projectKey == (KeySignature{ PitchClass::FSharp, ScaleType::Dorian }));
    assert(reloaded.tracks.size() == proj.tracks.size());
    assert(reloaded.returns.size() == proj.returns.size());
    assert(reloaded.master.id == proj.master.id);
    assert(!reloaded.tracks.empty() && !reloaded.tracks.front().pluginSlots.empty());
    assert((reloaded.tracks.front().pluginSlots.front().pinnedParamIndices == std::vector<int>{ 2, 7, 14 }));
    assert(reloaded.tracks.front().volumeAutomation.size() == 2);
    assert(reloaded.tracks.front().volumeAutomation[1].value == -6.0f);

    // Verify nested group parentGroupId preserved
    bool foundNestedChild = false;
    for (const auto& t : reloaded.tracks) {
        if (t.name == "808 Kick" && !t.parentGroupId.empty()) {
            foundNestedChild = true;
            assert(!t.scaleAwarenessEnabled);
        }
    }
    assert(foundNestedChild);

    // Extended MidiNote, Locator, heightPx, panAutomation & FxRack round-trip
    {
        ProjectModel ext;
        auto& t = ext.addTrack(TrackType::Midi, "Lead");
        t.heightPx = 88;
        t.instrumentCollapsed = true;
        t.utility.collapsed = true;
        t.drumRack.collapsed = true;
        PluginSlotModel foldedSlot;
        foldedSlot.slotId = "ps_fold";
        foldedSlot.pluginId = "stock:eq";
        foldedSlot.pluginName = "EQ-6";
        foldedSlot.formatName = "Stock";
        foldedSlot.collapsed = true;
        foldedSlot.poppedOut = true;
        t.pluginSlots.push_back(foldedSlot);
        t.panAutomation = { { 0.0, -0.5f }, { 4.0, 0.75f } };
        MidiClip mc;
        mc.id = "mc_ext";
        mc.offsetBeats = 1.25;
        mc.loopLengthBeats = 4.0;
        mc.lengthBeats = 10.0;
        MidiNote mn;
        mn.id = "mn_ext";
        mn.pitch = 64;
        mn.pan = -0.35f;
        mn.finePitchSemitones = 0.25f;
        mn.muted = true;
        mn.slide = true;
        mc.notes.push_back(mn);
        t.midiClips.push_back(mc);
        ext.locators.push_back({ "l1", 12.0, "Bridge" });

        const auto extDir = tmpDir / "ext_proj";
        assert(ProjectSerializer::saveProject(ext, extDir));
        ProjectModel extLoaded;
        assert(ProjectSerializer::loadProject(extDir, extLoaded));
        assert(extLoaded.tracks.front().heightPx == 88);
        assert(extLoaded.tracks.front().instrumentCollapsed);
        assert(extLoaded.tracks.front().utility.collapsed);
        assert(extLoaded.tracks.front().drumRack.collapsed);
        assert(extLoaded.tracks.front().pluginSlots.size() == 1);
        assert(extLoaded.tracks.front().pluginSlots.front().collapsed);
        assert(extLoaded.tracks.front().pluginSlots.front().poppedOut);
        assert(extLoaded.tracks.front().panAutomation.size() == 2);
        assert(extLoaded.locators.size() == 1 && extLoaded.locators.front().name == "Bridge");
        const auto& lmc = extLoaded.tracks.front().midiClips.front();
        assert(std::abs(lmc.offsetBeats - 1.25) < 1e-4 && std::abs(lmc.loopLengthBeats - 4.0) < 1e-4);
        const auto& ln = lmc.notes.front();
        assert(ln.slide && ln.muted && std::abs(ln.pan - (-0.35f)) < 1e-4f && std::abs(ln.finePitchSemitones - 0.25f) < 1e-4f);

        FxRackPreset rack;
        rack.name = "Test Rack";
        rack.category = "Vocal";
        PluginSlotModel sl;
        sl.slotId = "s1";
        sl.pluginId = "stock:eq";
        sl.pluginName = "EQ-6";
        sl.formatName = "Stock";
        rack.slots.push_back(sl);
        rack.utility.widthPercent = 125.0f;
        const auto rackFile = tmpDir / "test_rack.angeldawrack.json";
        assert(FxRackLibrary::saveRack(rack, rackFile));
        FxRackPreset rackLoaded;
        assert(FxRackLibrary::loadRack(rackFile, rackLoaded));
        assert(rackLoaded.name == "Test Rack" && rackLoaded.slots.size() == 1 && std::abs(rackLoaded.utility.widthPercent - 125.0f) < 1e-4f);

        // Autosave, crash-recovery session lock & recent projects lifecycle
        ProjectModel autoProj = ProjectModel::createDefaultDemoProject();
        autoProj.projectName = "Crash Recovery Check";
        autoProj.bpm = 132.0;
        if (!autoProj.tracks.empty()) {
            autoProj.tracks[0].inputGainDb = -6.5f;
        }
        autoProj.master.inputGainDb = 3.25f;
        const auto appDataTmp = tmpDir / "AppData";
        const auto autosaveDir = appDataTmp / "Autosave";
        const auto recentFile = appDataTmp / "recent_projects.json";
        const auto fakeBundle = tmpDir / "RecoveryProject.angeldaw";
        std::filesystem::create_directories(appDataTmp, ec);
        std::filesystem::create_directories(fakeBundle, ec);
        ProjectSerializer::writeSessionLock(appDataTmp);
        if (!ProjectSerializer::saveAutosave(autoProj, autosaveDir, fakeBundle)) return 1;
        if (!ProjectSerializer::hasRecoverableAutosave(appDataTmp)) return 1;

        ProjectModel recoveredProj;
        std::filesystem::path recoveredOrigin;
        if (!ProjectSerializer::loadAutosave(autosaveDir, recoveredProj, recoveredOrigin)) return 1;
        if (recoveredProj.projectName != "Crash Recovery Check") return 1;
        if (std::abs(recoveredProj.bpm - 132.0) >= 1e-6) return 1;
        if (recoveredOrigin != fakeBundle) return 1;
        if (recoveredProj.tracks.empty() || std::abs(recoveredProj.tracks[0].inputGainDb - (-6.5f)) >= 1e-4f) return 1;
        if (std::abs(recoveredProj.master.inputGainDb - 3.25f) >= 1e-4f) return 1;

        // Gain-staging Undo/Redo checkpoint verification
        const auto beforeSnap = ProjectStateSnapshot::capture(recoveredProj);
        recoveredProj.tracks[0].inputGainDb = 9.0f;
        const auto afterSnap = ProjectStateSnapshot::capture(recoveredProj);
        recoveredProj.executeCommand(std::make_unique<ProjectSnapshotCommand>("Mixer Input Trim", beforeSnap, afterSnap));
        if (std::abs(recoveredProj.tracks[0].inputGainDb - 9.0f) >= 1e-4f) return 1;
        recoveredProj.undo();
        if (std::abs(recoveredProj.tracks[0].inputGainDb - (-6.5f)) >= 1e-4f) return 1;
        recoveredProj.redo();
        if (std::abs(recoveredProj.tracks[0].inputGainDb - 9.0f) >= 1e-4f) return 1;

        ProjectSerializer::clearSessionLockAndAutosave(appDataTmp);
        if (ProjectSerializer::hasRecoverableAutosave(appDataTmp)) return 1;

        ProjectSerializer::recordRecentProject(recentFile, "Crash Recovery Check", fakeBundle);
        const auto recents = ProjectSerializer::loadRecentProjects(recentFile);
        bool foundRecent = false;
        for (const auto& r : recents) {
            if (r.name == "Crash Recovery Check") {
                foundRecent = true;
                break;
            }
        }
        if (!foundRecent) return 1;

        // Phase 1: MacroKnobModel modulator fields round-trip in BOTH project.angeldaw.json & .angeldawrack.json
        DeviceGroupModel modGroup;
        modGroup.id = "grp_mod_rt";
        modGroup.name = "Modulated Rack";
        modGroup.visibleMacroCount = 4;
        modGroup.ensureDefaultMacros();
        modGroup.macros[0].modSource = ModulatorSource::LfoTriangle;
        modGroup.macros[0].modTempoSync = false;
        modGroup.macros[0].modRateHz = 3.75f;
        modGroup.macros[0].modSyncBeats = 2.0f;
        modGroup.macros[0].modDepth = -0.65f;

        ext.tracks.front().deviceGroups.push_back(modGroup);
        const auto modProjDir = tmpDir / "mod_proj";
        REQUIRE(ProjectSerializer::saveProject(ext, modProjDir));
        ProjectModel modProjLoaded;
        REQUIRE(ProjectSerializer::loadProject(modProjDir, modProjLoaded));
        REQUIRE(!modProjLoaded.tracks.front().deviceGroups.empty());
        const auto& lmk = modProjLoaded.tracks.front().deviceGroups.front().macros.front();
        REQUIRE(lmk.modSource == ModulatorSource::LfoTriangle);
        REQUIRE(!lmk.modTempoSync);
        REQUIRE(std::abs(lmk.modRateHz - 3.75f) < 1e-4f);
        REQUIRE(std::abs(lmk.modSyncBeats - 2.0f) < 1e-4f);
        REQUIRE(std::abs(lmk.modDepth - (-0.65f)) < 1e-4f);

        FxRackPreset modRack;
        modRack.name = "Modulated Rack Preset";
        modRack.category = "Creative";
        modRack.deviceGroups.push_back(modGroup);
        const auto modRackFile = tmpDir / "mod_rack.angeldawrack.json";
        REQUIRE(FxRackLibrary::saveRack(modRack, modRackFile));
        FxRackPreset modRackLoaded;
        REQUIRE(FxRackLibrary::loadRack(modRackFile, modRackLoaded));
        REQUIRE(!modRackLoaded.deviceGroups.empty());
        const auto& rmk = modRackLoaded.deviceGroups.front().macros.front();
        REQUIRE(rmk.modSource == ModulatorSource::LfoTriangle);
        REQUIRE(!rmk.modTempoSync);
        REQUIRE(std::abs(rmk.modRateHz - 3.75f) < 1e-4f);
        REQUIRE(std::abs(rmk.modSyncBeats - 2.0f) < 1e-4f);
        REQUIRE(std::abs(rmk.modDepth - (-0.65f)) < 1e-4f);
    }

    std::filesystem::remove_all(tmpDir, ec);
    std::cout << "TestSerialization passed.\n";
    return 0;
}
