#include "audio/AudioGraphBuilder.h"
#include "audio/dsp/StockDevices.h"
#include "audio/dsp/UtilityProcessor.h"
#include "model/ProjectModel.h"

#include <cassert>
#include <cmath>
#include <iostream>

using namespace angeldaw;

int main() {
    // 1. UtilityProcessor DSP tests: Gain, Phase Invert, Mono/Width, Bass Mono
    {
        UtilityProcessor util;
        util.prepare(44100.0, 256);

        UtilityParameters params;
        params.gainDb = 6.0206f; // ~2x amplitude
        params.invertPhaseL = true;
        params.invertPhaseR = false;
        params.mono = true;
        util.setParameters(params);

        juce::AudioBuffer<float> buf(2, 256);
        for (int i = 0; i < 256; ++i) {
            buf.setSample(0, i, 0.25f);
            buf.setSample(1, i, 0.25f);
        }
        // Run enough samples for SmoothedValue to settle
        for (int b = 0; b < 10; ++b) {
            for (int i = 0; i < 256; ++i) {
                buf.setSample(0, i, 0.25f);
                buf.setSample(1, i, 0.25f);
            }
            util.processBlock(buf, 256);
        }
        // Because L was inverted (-0.25) and R was +0.25, mono sum is 0.0!
        assert(std::abs(buf.getSample(0, 255)) < 0.01f);
        assert(std::abs(buf.getSample(1, 255)) < 0.01f);

        // Bass Mono test: low-frequency stereo difference (100 Hz) summed to mono below 200 Hz
        UtilityParameters bassParams;
        bassParams.bassMonoEnabled = true;
        bassParams.bassMonoFreqHz = 200.0f;
        util.setParameters(bassParams);
        util.reset();

        for (int b = 0; b < 20; ++b) {
            for (int i = 0; i < 256; ++i) {
                const float s = std::sin(2.0f * juce::MathConstants<float>::pi * 80.0f * static_cast<float>(b * 256 + i) / 44100.0f);
                buf.setSample(0, i, s);
                buf.setSample(1, i, -s); // pure side signal at 80 Hz
            }
            util.processBlock(buf, 256);
        }
        // Side energy at 80 Hz should be strongly attenuated by Bass Mono
        assert(buf.getRMSLevel(0, 0, 256) < 0.2f);
    }

    // 2. Nested Group Summing: Track -> SubGroup -> ParentGroup -> Master + Post-Fader Send/Return
    {
        ProjectModel proj;
        const std::string retAId = proj.addReturnTrack("A Reverb").id;
        const std::string trk1Id = proj.addTrack(TrackType::Audio, "Kick").id;
        const std::string trk2Id = proj.addTrack(TrackType::Audio, "Snare").id;

        // Send from trk1 to retA at 0 dB (post-fader)
        if (auto* trk1 = proj.findTrackById(trk1Id)) {
            for (auto& s : trk1->sends) {
                if (s.returnTrackId == retAId) s.levelDb = 0.0f;
            }
        }

        const std::string subGrpId = proj.groupTracks({ trk1Id }, "SubGroup");
        const std::string parentGrpId = proj.groupTracks({ subGrpId, trk2Id }, "ParentGroup");
        assert(proj.getTrackNestingDepth(trk1Id) == 2);
        assert(proj.getTrackNestingDepth(subGrpId) == 1);
        assert(proj.getTrackNestingDepth(parentGrpId) == 0);

        auto snap = AudioGraphBuilder::buildSnapshot(proj, 44100.0, 128);
        auto* n1 = snap->findNodeByTrackId(trk1Id);
        auto* n2 = snap->findNodeByTrackId(trk2Id);
        assert(n1 != nullptr && n2 != nullptr);

        n1->hasInputSource = true;
        n2->hasInputSource = true;
        for (int i = 0; i < 128; ++i) {
            n1->inputSource.setSample(0, i, 0.2f);
            n1->inputSource.setSample(1, i, 0.2f);
            n2->inputSource.setSample(0, i, 0.3f);
            n2->inputSource.setSample(1, i, 0.3f);
        }

        juce::AudioBuffer<float> out(2, 128);
        AudioGraphBuilder::renderBlock(*snap, out, 128);

        // trk1 (0.2) -> SubGroup (0.2) -> ParentGroup (+ trk2 0.3 = 0.5) -> Master
        // PLUS trk1 post-fader send (0.2) -> retA (0.2) -> Master => Total = 0.7!
        const float masterSample = out.getSample(0, 64);
        assert(std::abs(masterSample - 0.7f) < 0.02f);
    }

    // 3. Live Demo Clip Streaming + FallbackSynth non-silent output + Master safety limiter ceiling
    {
        ProjectModel demo = ProjectModel::createDefaultDemoProject();
        AudioClipCache cache;
        auto snap = AudioGraphBuilder::buildSnapshot(demo, 44100.0, 256, nullptr, &cache);
        juce::AudioBuffer<float> out(2, 256);
        AudioGraphBuilder::renderBlock(*snap, out, 256, 0, true, nullptr, nullptr);
        assert(out.getRMSLevel(0, 0, 256) > 0.01f);
        assert(out.getMagnitude(0, 0, 256) <= 1.0f);

        // Verify looped audio clip wraps cleanly past buffer end
        ProjectModel loopProj;
        auto& trk = loopProj.addTrack(TrackType::Audio, "LoopTest");
        auto shortBuf = std::make_shared<juce::AudioBuffer<float>>(2, 64);
        for (int i = 0; i < 64; ++i) {
            shortBuf->setSample(0, i, 0.5f);
            shortBuf->setSample(1, i, 0.5f);
        }
        cache.registerBuffer("./samples/short.wav", shortBuf, 44100.0);
        AudioClip ac;
        ac.id = "ac_loop";
        ac.relativeFilePath = "./samples/short.wav";
        ac.startBeat = 0.0;
        ac.lengthBeats = 4.0;
        ac.warped = false;
        ac.looped = true;
        trk.audioClips.push_back(ac);

        auto loopSnap = AudioGraphBuilder::buildSnapshot(loopProj, 44100.0, 256, nullptr, &cache);
        AudioGraphBuilder::renderBlock(*loopSnap, out, 256, 0, true, nullptr, nullptr);
        // Sample 150 is > 64 (shortBuf length), so looped playback must still output ~0.5
        assert(std::abs(out.getSample(0, 150) - 0.5f) < 0.05f);

        // Verify muted clip outputs silence
        loopProj.tracks.front().audioClips.front().muted = true;
        auto mutedSnap = AudioGraphBuilder::buildSnapshot(loopProj, 44100.0, 256, nullptr, &cache);
        AudioGraphBuilder::renderBlock(*mutedSnap, out, 256, 0, true, nullptr, nullptr);
        assert(out.getMagnitude(0, 0, 256) < 1e-5f);

        // Verify volume automation attenuates track gain at playhead
        loopProj.tracks.front().audioClips.front().muted = false;
        loopProj.tracks.front().volumeAutomation = { { 0.0, -6.0206f }, { 4.0, -6.0206f } }; // ~0.5x gain
        auto autoSnap = AudioGraphBuilder::buildSnapshot(loopProj, 44100.0, 256, nullptr, &cache);
        AudioGraphBuilder::renderBlock(*autoSnap, out, 256, 0, true, nullptr, nullptr);
        assert(std::abs(out.getSample(0, 150) - 0.25f) < 0.04f);

        // Verify pan automation routes signal to right channel when pan = +1.0
        loopProj.tracks.front().volumeAutomation.clear();
        loopProj.tracks.front().panAutomation = { { 0.0, 1.0f }, { 4.0, 1.0f } };
        auto panSnap = AudioGraphBuilder::buildSnapshot(loopProj, 44100.0, 256, nullptr, &cache);
        AudioGraphBuilder::renderBlock(*panSnap, out, 256, 0, true, nullptr, nullptr);
        assert(out.getRMSLevel(1, 0, 256) > 0.4f);
        assert(out.getRMSLevel(0, 0, 256) < 0.01f);
    }

    // 4. Stock DSP Processors (EQ-6, Compressor, Saturator) + State Save/Restore
    {
        auto eq = std::make_shared<StockEqProcessor>();
        auto comp = std::make_shared<StockCompressorProcessor>();
        auto sat = std::make_shared<StockSaturatorProcessor>();
        eq->prepareToPlay(44100.0, 256);
        comp->prepareToPlay(44100.0, 256);
        sat->prepareToPlay(44100.0, 256);

        juce::AudioBuffer<float> buf(2, 256);
        juce::MidiBuffer midi;
        for (int i = 0; i < 256; ++i) {
            const float s = 0.5f * std::sin(2.0f * 3.14159265f * 440.0f * static_cast<float>(i) / 44100.0f);
            buf.setSample(0, i, s);
            buf.setSample(1, i, s);
        }
        eq->processBlock(buf, midi);
        comp->processBlock(buf, midi);
        sat->processBlock(buf, midi);
        assert(buf.getRMSLevel(0, 0, 256) > 0.05f);

        juce::MemoryBlock state;
        eq->getHostedParameter(1)->setValue(0.8f);
        eq->getStateInformation(state);
        auto eq2 = std::make_shared<StockEqProcessor>();
        eq2->setStateInformation(state.getData(), static_cast<int>(state.getSize()));
        assert(std::abs(eq2->getHostedParameter(1)->getValue() - 0.8f) < 1e-4f);
    }

    // 5. Arrangement Time Commands (insertSilence, deleteTimeRange, duplicateTimeRange)
    {
        ProjectModel tp;
        auto& trk = tp.addTrack(TrackType::Audio, "T1");
        AudioClip c;
        c.id = "c1";
        c.startBeat = 4.0;
        c.lengthBeats = 4.0;
        trk.audioClips.push_back(c);
        tp.locators.push_back({ "loc1", 4.0, "Drop" });

        tp.insertSilence(0.0, 4.0);
        assert(std::abs(tp.tracks.front().audioClips.front().startBeat - 8.0) < 1e-6);
        assert(std::abs(tp.locators.front().beat - 8.0) < 1e-6);

        tp.duplicateTimeRange(8.0, 4.0);
        assert(tp.tracks.front().audioClips.size() == 2);

        tp.deleteTimeRange(0.0, 4.0);
        assert(std::abs(tp.tracks.front().audioClips.front().startBeat - 4.0) < 1e-6);
    }

    // 6. Track Drag-Reorder & Grouping (moveTrack: up/down, into group, out of group, folded group, cycle guard)
    {
        auto req = [](bool cond, const char* msg) {
            if (!cond) {
                std::cerr << "REQUIRE FAILED in TestRoutingAndGroups: " << msg << "\n";
                std::exit(1);
            }
        };
        ProjectModel mp;
        const std::string t1 = mp.addTrack(TrackType::Audio, "Vox").id;
        const std::string t2 = mp.addTrack(TrackType::Audio, "Kick").id;
        const std::string t3 = mp.addTrack(TrackType::Audio, "Snare").id;
        const std::string t4 = mp.addTrack(TrackType::Midi, "Lead").id;
        const std::string grpId = mp.groupTracks({ t2, t3 }, "Drums");

        // Reorder Lead before Vox
        req(mp.moveTrack(t4, t1, false, false), "move Lead before Vox");
        req(mp.tracks[0].id == t4, "Lead is now track 0");

        // Drop Vox into Drums group
        req(mp.moveTrack(t1, grpId, true, false), "drop Vox into Drums");
        req(mp.findTrackById(t1)->parentGroupId == grpId, "Vox parentGroupId == grpId");

        // Cycle guard: cannot drop Drums into its own child Vox
        req(!mp.moveTrack(grpId, t1, false, false), "cycle guard rejects dropping group onto child");

        // Fold Drums and move Lead after folded Drums -> Lead stays top-level after group subtree
        mp.findTrackById(grpId)->folded = true;
        req(mp.moveTrack(t4, grpId, false, true), "move Lead after folded Drums");
        req(mp.findTrackById(t4)->parentGroupId.empty(), "Lead remains top-level after folded group");
        req(mp.tracks.back().id == t4, "Lead placed after all children of folded Drums");

        // Move Vox out of Drums by dropping before Lead
        req(mp.moveTrack(t1, t4, false, false), "move Vox out of Drums before Lead");
        req(mp.findTrackById(t1)->parentGroupId.empty(), "Vox ungrouped cleanly");

        // Audio graph rebuilds cleanly after reorders
        auto snap = AudioGraphBuilder::buildSnapshot(mp, 48000.0, 256);
        req(snap != nullptr && !snap->evalOrder.empty(), "AudioGraphBuilder snapshot valid after reorder");
    }

    // 7. Bit-Exact Linear Master Summing & NaN/Inf Sanitization (No hidden soft clipper)
    {
        #define REQUIRE(cond)                                                               \
            do {                                                                            \
                if (!(cond)) {                                                              \
                    std::cerr << "REQUIRE FAILED in TestRoutingAndGroups: " #cond "\n";    \
                    return 1;                                                               \
                }                                                                           \
            } while (false)

        ProjectModel linProj;
        const std::string trkId = linProj.addTrack(TrackType::Audio, "UnitySine").id;
        auto* trk = linProj.findTrackById(trkId);
        REQUIRE(trk != nullptr);
        trk->volumeDb = 0.0f;
        trk->pan = 0.0f;

        constexpr int kBlockSize = 256;
        auto snap = AudioGraphBuilder::buildSnapshot(linProj, 48000.0, kBlockSize);
        auto* node = snap->findNodeByTrackId(trkId);
        REQUIRE(node != nullptr);

        node->hasInputSource = true;
        std::vector<float> expected(kBlockSize, 0.0f);
        for (int i = 0; i < kBlockSize; ++i) {
            // -3 dBFS (0.7071f) sine wave
            const float s = 0.7071f * std::sin(2.0f * juce::MathConstants<float>::pi * 440.0f * static_cast<float>(i) / 48000.0f);
            expected[static_cast<size_t>(i)] = s;
            node->inputSource.setSample(0, i, s);
            node->inputSource.setSample(1, i, s);
        }

        juce::AudioBuffer<float> out(2, kBlockSize);
        AudioGraphBuilder::renderBlock(*snap, out, kBlockSize);

        for (int i = 0; i < kBlockSize; ++i) {
            REQUIRE(std::abs(out.getSample(0, i) - expected[static_cast<size_t>(i)]) < 1e-5f);
            REQUIRE(std::abs(out.getSample(1, i) - expected[static_cast<size_t>(i)]) < 1e-5f);
        }

        // Verify > 0 dBFS linear headroom is preserved (no hidden tanh compression below +/-8.0f)
        for (int i = 0; i < kBlockSize; ++i) {
            node->inputSource.setSample(0, i, 1.5f);
            node->inputSource.setSample(1, i, -1.5f);
        }
        AudioGraphBuilder::renderBlock(*snap, out, kBlockSize);
        REQUIRE(std::abs(out.getSample(0, 64) - 1.5f) < 1e-5f);
        REQUIRE(std::abs(out.getSample(1, 64) + 1.5f) < 1e-5f);

        // Verify NaN / Inf inputs are cleanly sanitized to 0.0f without corrupting subsequent finite stereo samples
        node->inputSource.setSample(0, 0, std::numeric_limits<float>::quiet_NaN());
        node->inputSource.setSample(1, 0, std::numeric_limits<float>::infinity());
        node->inputSource.setSample(0, 1, -std::numeric_limits<float>::infinity());
        node->inputSource.setSample(1, 1, 0.5f);
        node->inputSource.setSample(0, 2, 0.5f);
        node->inputSource.setSample(1, 2, 0.5f);
        AudioGraphBuilder::renderBlock(*snap, out, kBlockSize);
        REQUIRE(std::isfinite(out.getSample(0, 0)) && out.getSample(0, 0) == 0.0f);
        REQUIRE(std::isfinite(out.getSample(1, 0)) && out.getSample(1, 0) == 0.0f);
        REQUIRE(std::isfinite(out.getSample(0, 1)) && out.getSample(0, 1) == 0.0f);
        REQUIRE(std::isfinite(out.getSample(1, 1)));
        REQUIRE(std::abs(out.getSample(0, 2) - 0.5f) < 1e-5f);
        REQUIRE(std::abs(out.getSample(1, 2) - 0.5f) < 1e-5f);

        #undef REQUIRE
    }

    std::cout << "TestRoutingAndGroups passed.\n";
    return 0;
}
