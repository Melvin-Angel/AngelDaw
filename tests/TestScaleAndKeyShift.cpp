#include "audio/WarpEngine.h"
#include "audio/dsp/FallbackSynth.h"
#include "model/PianoRollTransforms.h"
#include "model/ProjectCommands.h"
#include "model/ProjectModel.h"
#include "model/ScaleEngine.h"

#include <cassert>
#include <cmath>
#include <iostream>
#include <random>

using namespace angeldaw;

int main() {
    // 1. Shortest-interval transposition in [-6, +6]
    assert(ScaleEngine::shortestSemitoneDelta(PitchClass::C, PitchClass::D) == 2);
    assert(ScaleEngine::shortestSemitoneDelta(PitchClass::C, PitchClass::B) == -1);
    assert(ScaleEngine::shortestSemitoneDelta(PitchClass::C, PitchClass::G) == -5);
    assert(ScaleEngine::shortestSemitoneDelta(PitchClass::A, PitchClass::C) == 3);

    // 2. Scale membership & snapping
    KeySignature cMin { PitchClass::C, ScaleType::NaturalMinor };
    assert(ScaleEngine::isMidiNoteInScale(60, cMin));  // C4
    assert(ScaleEngine::isMidiNoteInScale(63, cMin));  // Eb4
    assert(!ScaleEngine::isMidiNoteInScale(64, cMin)); // E4 not in C minor
    assert(ScaleEngine::isMidiNoteInScale(ScaleEngine::snapMidiNoteToScale(64, cMin), cMin));

    // 3. Project key change: shift scale-aware vs keep non-scale-aware (e.g. drums)
    ProjectModel proj;
    proj.projectKey = cMin;

    auto& drums = proj.addTrack(TrackType::Midi, "Drums");
    drums.midiClips.push_back({ "mc_drums", "src_drums", "Drums", 0.0, 4.0, false, true, cMin, { { "n1", 36, 0.0, 1.0, 0.9f } }, "" });
    proj.setTrackScaleAwareness(drums.id, false);
    assert(!drums.scaleAwarenessEnabled);
    assert(!drums.midiClips[0].scaleAdherenceEnabled);

    auto& lead = proj.addTrack(TrackType::Audio, "Lead Sample");
    AudioClip ac1;
    ac1.id = "ac1";
    ac1.sourceId = "src_loop";
    ac1.detectedKey = cMin;
    ac1.scaleAdherenceEnabled = true;

    AudioClip ac2;
    ac2.id = "ac2";
    ac2.sourceId = "src_loop";
    ac2.detectedKey = cMin;
    ac2.scaleAdherenceEnabled = true;

    AudioClip ac3;
    ac3.id = "ac3";
    ac3.sourceId = "src_other";
    ac3.detectedKey = cMin;
    ac3.scaleAdherenceEnabled = true;

    lead.audioClips.push_back(ac1);
    lead.audioClips.push_back(ac2);
    lead.audioClips.push_back(ac3);

    // Instance-only edit on ac1 does not affect ac2
    ClipEditPatch instancePatch;
    instancePatch.setSourceKeyOverride = true;
    instancePatch.hasSourceKeyOverride = true;
    instancePatch.sourceKeyOverride = { PitchClass::D, ScaleType::NaturalMinor };
    proj.applyClipEdit({ "ac1" }, instancePatch, EditScope::InstanceOnly);
    assert(proj.findAudioClipById("ac1")->hasSourceKeyOverride);
    assert(!proj.findAudioClipById("ac2")->hasSourceKeyOverride);

    // Shared-source edit on ac1 propagates to ac2 (same sourceId), not ac3
    ClipEditPatch sharedPatch;
    sharedPatch.setWarpMode = true;
    sharedPatch.warpMode = WarpMode::Beats;
    proj.applyClipEdit({ "ac1" }, sharedPatch, EditScope::AllClipsUsingSource);
    assert(proj.findAudioClipById("ac1")->warpMode == WarpMode::Beats);
    assert(proj.findAudioClipById("ac2")->warpMode == WarpMode::Beats);
    assert(proj.findAudioClipById("ac3")->warpMode == WarpMode::Complex);

    // Global key change with transpose=true shifts scale-aware clips, leaves drums untouched
    KeySignature dMin { PitchClass::D, ScaleType::NaturalMinor };
    proj.setProjectKey(dMin, true);
    assert(proj.findMidiClipById("mc_drums")->notes[0].pitch == 36);
    assert(proj.findAudioClipById("ac3")->pitchSemitones == 2); // C -> D = +2

    // 4. PianoRollTransforms (Chop, Strum, Arpeggiate, Flam, Legato, Flip, Humanize) + FallbackSynth Slide & Pan
    {
        std::vector<MidiNote> notes = {
            { "n1", 60, 0.0, 1.0, 0.8f },
            { "n2", 64, 0.0, 1.0, 0.8f },
            { "n3", 67, 0.0, 1.0, 0.8f }
        };
        PianoRollTransforms::strumNotes(notes, {}, 0.0625, true, 0.1f);
        assert(notes[0].startBeat < notes[1].startBeat && notes[1].startBeat < notes[2].startBeat);

        PianoRollTransforms::arpeggiateNotes(notes, {}, 0.25, ArpDirection::Up, 1);
        assert(notes.size() == 3 || notes.size() == 4);

        std::vector<MidiNote> chopTarget = { { "c1", 72, 0.0, 1.0, 0.9f } };
        PianoRollTransforms::chopNotes(chopTarget, {}, 0.25);
        assert(chopTarget.size() == 4);

        PianoRollTransforms::flamNotes(chopTarget, { chopTarget.front().id }, 0.0625, 0.5f);
        assert(chopTarget.size() == 5);

        PianoRollTransforms::legatoNotes(chopTarget, {});
        PianoRollTransforms::flipHorizontal(chopTarget, {});
        PianoRollTransforms::flipVertical(chopTarget, {}, { PitchClass::C, ScaleType::NaturalMinor }, true);
        PianoRollTransforms::humanizeNotes(chopTarget, {}, 0.02, 0.05f, 42);

        FallbackSynth synth;
        synth.prepare(44100.0);
        synth.setVoiceType(FallbackVoiceType::PolyKeys);
        synth.noteOnDetailed(60, 0.9f, 1.0f, 0.0f); // hard right pan
        synth.triggerSlide(72, 0.0f, 0.05);
        juce::AudioBuffer<float> buf(2, 512);
        buf.clear();
        synth.renderRange(buf, 0, 512);
        assert(buf.getRMSLevel(1, 0, 512) > 0.01f);
        assert(buf.getRMSLevel(0, 0, 512) < 1e-4f);
    }

    // 5. Filename BPM & Key/Scale extraction
    {
        auto b1 = WarpEngine::parseBpmFromFilename("Trap_Loop_140bpm_C#m.wav");
        assert(b1.has_value() && std::abs(*b1 - 140.0) < 0.01);
        auto b2 = WarpEngine::parseBpmFromFilename("808_92.5 BPM_F# minor.wav");
        assert(b2.has_value() && std::abs(*b2 - 92.5) < 0.01);
        auto b3 = WarpEngine::parseBpmFromFilename("Synth_128_Gmaj.aiff");
        assert(b3.has_value() && std::abs(*b3 - 128.0) < 0.01);
        auto b4 = WarpEngine::parseBpmFromFilename("Kick_140-bpm.wav");
        assert(b4.has_value() && std::abs(*b4 - 140.0) < 0.01);
        assert(!WarpEngine::parseBpmFromFilename("808_Kick_24bit.wav").has_value());

        auto k1 = ScaleEngine::parseKeyFromFilename("Loop_C#m_140bpm.wav");
        assert(k1.has_value() && k1->root == PitchClass::CSharp && k1->scale == ScaleType::NaturalMinor);
        auto k2 = ScaleEngine::parseKeyFromFilename("Bass_F# minor.wav");
        assert(k2.has_value() && k2->root == PitchClass::FSharp && k2->scale == ScaleType::NaturalMinor);
        auto k3 = ScaleEngine::parseKeyFromFilename("Flute_D Dorian_120.wav");
        assert(k3.has_value() && k3->root == PitchClass::D && k3->scale == ScaleType::Dorian);
        auto k4 = ScaleEngine::parseKeyFromFilename("Pad_Bb maj.wav");
        assert(k4.has_value() && k4->root == PitchClass::ASharp && k4->scale == ScaleType::Major);
        auto k5 = ScaleEngine::parseKeyFromFilename("Vocal_A#m7.wav");
        assert(k5.has_value() && k5->root == PitchClass::ASharp && k5->scale == ScaleType::NaturalMinor);
        assert(!ScaleEngine::parseKeyFromFilename("Jam_Session_Amazing_Beat.wav").has_value());
    }

    // 6. DSP BPM estimation & 2x / /2 Undo/Redo
    {
        constexpr double sr = 44100.0;
        const int totalSamples = static_cast<int>(sr * 4.0);
        juce::AudioBuffer<float> pulseLoop(1, totalSamples);
        pulseLoop.clear();
        // 120 BPM = 0.5s per beat -> 8 impulses
        const int beatSamples = static_cast<int>(sr * 0.5);
        for (int beat = 0; beat < 8; ++beat) {
            const int start = beat * beatSamples;
            for (int n = 0; n < 400 && start + n < totalSamples; ++n) {
                const float env = std::exp(-static_cast<float>(n) / 80.0f);
                pulseLoop.setSample(0, start + n, env * std::sin(2.0f * 3.14159265f * 180.0f * static_cast<float>(n) / static_cast<float>(sr)));
            }
        }
        const double est = WarpEngine::estimateBpm(pulseLoop, sr);
        assert(std::abs(est - 120.0) <= 1.0);
        const double hinted = WarpEngine::estimateBpm(pulseLoop, sr, 140.0);
        assert(std::abs(hinted - 140.0) < 0.01);

        // 2x / /2 via ClipEditPatch + ProjectStateSnapshot Undo
        ProjectModel bpmProj;
        auto& trk = bpmProj.addTrack(TrackType::Audio, "Loop");
        AudioClip ac;
        ac.id = "ac_bpm";
        ac.sourceBpm = 70.0;
        ac.detectedBpm = 70.0;
        trk.audioClips.push_back(ac);

        const auto snapBefore = ProjectStateSnapshot::capture(bpmProj);
        ClipEditPatch dblPatch;
        dblPatch.setSourceBpm = true;
        dblPatch.sourceBpm = trk.audioClips[0].sourceBpm * 2.0;
        bpmProj.applyClipEdit({ "ac_bpm" }, dblPatch, EditScope::InstanceOnly);
        assert(std::abs(bpmProj.findAudioClipById("ac_bpm")->sourceBpm - 140.0) < 0.01);
        snapBefore.applyTo(bpmProj);
        assert(std::abs(bpmProj.findAudioClipById("ac_bpm")->sourceBpm - 70.0) < 0.01);
    }

    // 7. Sub-bass C1 key detection & low-confidence auto-bypass
    {
        constexpr double sr = 44100.0;
        const int len = static_cast<int>(sr * 2.0);
        juce::AudioBuffer<float> bass808(1, len);
        // C1 (32.703 Hz) + G1 (49.0 Hz) + Eb2 (77.78 Hz) -> C Minor
        for (int n = 0; n < len; ++n) {
            const double t = static_cast<double>(n) / sr;
            const float s = static_cast<float>(
                0.60 * std::sin(2.0 * 3.14159265 * 32.703 * t) +
                0.35 * std::sin(2.0 * 3.14159265 * 49.000 * t) +
                0.25 * std::sin(2.0 * 3.14159265 * 77.782 * t));
            bass808.setSample(0, n, s * 0.5f);
        }
        const auto bassRes = ScaleEngine::detectKeyFromAudioWithConfidence(bass808, sr);
        assert(bassRes.isTonal);
        assert(bassRes.key.root == PitchClass::C);

        // White noise -> low confidence -> isTonal == false (auto-bypass)
        juce::AudioBuffer<float> noise(1, len);
        std::mt19937 rng(12345);
        std::uniform_real_distribution<float> dist(-0.5f, 0.5f);
        for (int n = 0; n < len; ++n) {
            noise.setSample(0, n, dist(rng));
        }
        const auto noiseRes = ScaleEngine::detectKeyFromAudioWithConfidence(noise, sr);
        assert(!noiseRes.isTonal);
    }

    // 8. KeyChangeModal scope summary
    {
        const auto summary = proj.summarizeKeyChangeScope();
        assert(summary.shiftingClips == 3);
        assert(summary.untouchedClips == 1);
        const std::string text = summary.formatDisplayText();
        assert(text.find("3 clips") != std::string::npos);
        assert(text.find("1 clips") != std::string::npos);
    }

    std::cout << "TestScaleAndKeyShift passed.\n";
    return 0;
}
