#include "../src/audio/AudioEngine.h"
#include "../src/audio/MidiLearnManager.h"
#include "../src/audio/PluginHostManager.h"
#include "../src/audio/clap/ClapPluginInstance.h"
#include "../src/model/ProjectSerializer.h"

#include <cassert>
#include <cmath>
#include <filesystem>
#include <iostream>

using namespace angeldaw;

namespace {

void testMidiLearnAndRoundTrip() {
    std::cout << "[1/5] Testing Hardware MIDI Learn, Invert, Soft Pickup & JSON Round-Trip...\n";
    MidiLearnManager ml;
    ml.setLearnModeActive(true);
    ml.armTarget({ MidiTargetType::TrackVolume, "trk_1", "", "vol", "Track 1 Vol" });
    assert(ml.isArmed());

    // Incoming CC 74 on Ch 2 binds immediately
    ml.evaluateSingleCcOnAudioThread(2, 74, 0.5f);
    assert(!ml.isArmed());

    int ch = 0, cc = 0;
    MidiLearnArmedTarget learned;
    assert(ml.consumeLearnedCc(ch, cc, learned));
    assert(ch == 2 && cc == 74 && learned.trackId == "trk_1");

    // Inverted range (min=0.8 > max=0.2)
    assert(std::abs(MidiLearnManager::mapCcValue(0.0f, 0.8f, 0.2f) - 0.8f) < 1.0e-5f);
    assert(std::abs(MidiLearnManager::mapCcValue(1.0f, 0.8f, 0.2f) - 0.2f) < 1.0e-5f);

    // Soft Pickup
    assert(!MidiLearnManager::checkSoftPickup(0.1f, 0.05f, 0.7f, false));
    assert(MidiLearnManager::checkSoftPickup(0.71f, 0.1f, 0.7f, false)); // crossed target
    assert(MidiLearnManager::checkSoftPickup(0.2f, 0.71f, 0.7f, true));   // already picked up

    // Sync & dispatch
    MidiCcMapping m;
    m.id = "mcc_1";
    m.midiChannel = 0; // Omni
    m.ccNumber = 74;
    m.targetType = MidiTargetType::TrackPan;
    m.trackId = "trk_1";
    m.minNormalized = 0.2f;
    m.maxNormalized = 0.8f;
    m.pickupMode = MidiPickupMode::Immediate;
    ml.syncMappings({ m });

    std::vector<MidiCcDispatchEvent> out;
    assert(ml.evaluateSingleCcOnAudioThread(5, 74, 1.0f, &out));
    assert(out.size() == 1 && std::abs(out[0].normalizedValue - 0.8f) < 1.0e-5f);

    // ProjectSerializer round-trip
    ProjectModel proj;
    proj.projectName = "V1_MidiLearnTest";
    proj.midiMappings.push_back(m);
    const auto tmpDir = std::filesystem::temp_directory_path() / "angeldaw_v1_midilearn";
    std::filesystem::create_directories(tmpDir);
    assert(ProjectSerializer::saveProject(proj, tmpDir));

    ProjectModel loaded;
    assert(ProjectSerializer::loadProject(tmpDir, loaded));
    assert(loaded.midiMappings.size() == 1);
    assert(loaded.midiMappings[0].ccNumber == 74);
    assert(std::abs(loaded.midiMappings[0].minNormalized - 0.2f) < 1.0e-5f);
    assert(std::abs(loaded.midiMappings[0].maxNormalized - 0.8f) < 1.0e-5f);
    std::filesystem::remove_all(tmpDir);
}

void testCurvedAutomationAndRoundTrip() {
    std::cout << "[2/5] Testing Curved Automation Math (Standard, SCurve, Step) & Round-Trip...\n";
    const float lin = evaluateAutomationCurve(0.5f, 0.0f, 1.0f, 0.0f, CurveShape::Standard);
    const float expLow = evaluateAutomationCurve(0.5f, 0.0f, 1.0f, -0.8f, CurveShape::Standard);
    const float logHigh = evaluateAutomationCurve(0.5f, 0.0f, 1.0f, 0.8f, CurveShape::Standard);
    assert(std::abs(lin - 0.5f) < 1.0e-4f);
    assert(expLow < 0.25f);
    assert(logHigh > 0.75f);

    const float sLow = evaluateAutomationCurve(0.25f, 0.0f, 1.0f, 0.0f, CurveShape::SCurve);
    const float sMid = evaluateAutomationCurve(0.50f, 0.0f, 1.0f, 0.0f, CurveShape::SCurve);
    assert(sLow < 0.25f);
    assert(std::abs(sMid - 0.5f) < 1.0e-4f);

    assert(std::abs(evaluateAutomationCurve(0.99f, 0.2f, 0.9f, 0.0f, CurveShape::Step) - 0.2f) < 1.0e-5f);
    assert(std::abs(evaluateAutomationCurve(1.00f, 0.2f, 0.9f, 0.0f, CurveShape::Step) - 0.9f) < 1.0e-5f);

    ProjectModel proj;
    proj.projectName = "V1_AutoCurveTest";
    TrackModel t;
    t.id = "t1";
    t.name = "Audio 1";
    t.volumeAutomation.push_back({ 0.0, -12.0f, -0.65f, CurveShape::Standard });
    t.volumeAutomation.push_back({ 4.0, 0.0f, 0.0f, CurveShape::SCurve });
    t.volumeAutomation.push_back({ 8.0, -6.0f, 0.0f, CurveShape::Step });
    proj.tracks.push_back(t);

    const auto tmpDir = std::filesystem::temp_directory_path() / "angeldaw_v1_autocurve";
    std::filesystem::create_directories(tmpDir);
    assert(ProjectSerializer::saveProject(proj, tmpDir));

    ProjectModel loaded;
    assert(ProjectSerializer::loadProject(tmpDir, loaded));
    assert(loaded.tracks.size() == 1 && loaded.tracks[0].volumeAutomation.size() == 3);
    assert(std::abs(loaded.tracks[0].volumeAutomation[0].curveTension - (-0.65f)) < 1.0e-4f);
    assert(loaded.tracks[0].volumeAutomation[1].curveShape == CurveShape::SCurve);
    assert(loaded.tracks[0].volumeAutomation[2].curveShape == CurveShape::Step);
    std::filesystem::remove_all(tmpDir);
}

void testClapBridgeAndResilience() {
    std::cout << "[3/5] Testing ClapPluginFormat, Scan Paths, MIDI->CLAP Events & Invalid File Resilience...\n";
    ClapPluginFormat fmt;
    assert(fmt.getName() == "CLAP");
    assert(fmt.fileMightContainThisPluginType("test.clap"));
    assert(!fmt.fileMightContainThisPluginType("test.vst3"));
    assert(fmt.getDefaultLocationsToSearch().getNumPaths() >= 1);

    const auto paths = PluginHostManager::getDefaultSearchPaths();
    bool hasClapPath = false;
    for (const auto& p : paths) {
        if (p.find("CLAP") != std::string::npos || p.find("clap") != std::string::npos) {
            hasClapPath = true;
            break;
        }
    }
    assert(hasClapPath);

    // Invalid .clap resilience
    auto invalid = ClapPluginInstance::createFromFile("nonexistent_plugin_12345.clap", "");
    assert(invalid == nullptr);

    // MIDI -> CLAP event translation
    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::noteOn(1, 60, 0.85f), 10);
    midi.addEvent(juce::MidiMessage::controllerEvent(1, 74, 100), 20);
    midi.addEvent(juce::MidiMessage::noteOff(1, 60), 40);

    std::vector<clap_event_note_t> notes;
    std::vector<clap_event_midi_t> ccs;
    std::vector<const clap_event_header_t*> sorted;
    notes.reserve(16);
    ccs.reserve(16);
    sorted.reserve(32);

    ClapPluginInstance::translateMidiToClapEvents(midi, notes, ccs, sorted);
    assert(notes.size() == 2);
    assert(ccs.size() == 1);
    assert(sorted.size() == 3);
    assert(sorted[0]->time == 10 && sorted[0]->type == CLAP_EVENT_NOTE_ON);
    assert(sorted[1]->time == 20 && sorted[1]->type == CLAP_EVENT_MIDI);
    assert(sorted[2]->time == 40 && sorted[2]->type == CLAP_EVENT_NOTE_OFF);
}

void testExportTailAndDither() {
    std::cout << "[4/5] Testing Export Auto-Detect Silence Tail & TPDF/Shaped/32-bit Dither...\n";
    // 1. 32-bit float bypass must be bit-exact
    juce::AudioBuffer<float> buf32(2, 128);
    for (int i = 0; i < 128; ++i) {
        const float v = 0.25f * std::sin(0.1f * static_cast<float>(i));
        buf32.setSample(0, i, v);
        buf32.setSample(1, i, v);
    }
    juce::AudioBuffer<float> ref32(buf32);
    std::array<float, 2> err{ 0.0f, 0.0f };
    uint32_t rng = 12345u;
    AudioEngine::applyDitherToBuffer(buf32, 128, 32, AudioEngine::DitherMode::TPDF, err, rng);
    for (int i = 0; i < 128; ++i) {
        assert(buf32.getSample(0, i) == ref32.getSample(0, i));
    }

    // 2. 16-bit TPDF and Shaped dither bounds (<= 2 LSB)
    juce::AudioBuffer<float> buf16(2, 128);
    buf16.clear();
    AudioEngine::applyDitherToBuffer(buf16, 128, 16, AudioEngine::DitherMode::TPDF, err, rng);
    const float lsb16 = 1.0f / 32768.0f;
    for (int i = 0; i < 128; ++i) {
        assert(std::isfinite(buf16.getSample(0, i)));
        assert(std::abs(buf16.getSample(0, i)) <= lsb16 * 1.1f);
    }

    err = { 0.0f, 0.0f };
    buf16.clear();
    AudioEngine::applyDitherToBuffer(buf16, 128, 16, AudioEngine::DitherMode::Shaped, err, rng);
    for (int i = 0; i < 128; ++i) {
        assert(std::isfinite(buf16.getSample(0, i)));
        assert(std::abs(buf16.getSample(0, i)) <= lsb16 * 4.0f);
    }

    // 3. AutoDetectSilence tail export
    ProjectModel proj = ProjectModel::createBlankProject();
    AudioEngine engine;
    AudioEngine::ExportOptions opts;
    opts.format = AudioEngine::ExportOptions::Format::WAV;
    opts.sampleRate = 44100.0;
    opts.bitDepth = 16;
    opts.startBeat = 0.0;
    opts.lengthBeats = 4.0;
    opts.tailMode = AudioEngine::ExportTailMode::AutoDetectSilence;
    opts.ditherMode = AudioEngine::DitherMode::TPDF;

    const auto outWav = std::filesystem::temp_directory_path() / "angeldaw_v1_tail_test.wav";
    std::string errStr;
    assert(engine.exportAudio(proj, outWav, opts, &errStr));
    assert(std::filesystem::exists(outWav));
    std::filesystem::remove(outWav);
}

void testCrossPlatformPathHygiene() {
    std::cout << "[5/5] Testing Cross-Platform Relative Path Hygiene & Bundled VST3 Removal Fallback...\n";
    const auto base = std::filesystem::path("C:/AngelDaw/TestProject");
    const auto sample = std::filesystem::path("C:/AngelDaw/TestProject/samples/kick.wav");
    const std::string rel = ProjectSerializer::toPortableRelativePath(base, sample);
    assert(rel.find('\\') == std::string::npos);
    assert(rel == "./samples/kick.wav");

    // Verify bundled third-party VST3s are gone and legacy IDs map cleanly to AngelDaw Native
    assert(!std::filesystem::exists("plugins/bundled"));
    PluginHostManager host;
    assert(host.getBundledDefaultPlugins().empty());
    const auto* eqFallback = host.findPluginById("VST3-ZL Equalizer 2-12345");
    assert(eqFallback != nullptr && eqFallback->id == "angeldaw.dynamic_eq");
    const auto* sampFallback = host.findPluginById("VST3-Just a Sample-9999");
    assert(sampFallback != nullptr && sampFallback->id == "angeldaw.quick_sampler");
}

} // namespace

int main() {
    juce::ScopedJuceInitialiser_GUI juceInit;
    testMidiLearnAndRoundTrip();
    testCurvedAutomationAndRoundTrip();
    testClapBridgeAndResilience();
    testExportTailAndDither();
    testCrossPlatformPathHygiene();
    std::cout << "ALL TestV1ReleaseBlockersSuite CHECKS PASSED!\n";
    return 0;
}
