#include "AudioGraphBuilder.h"
#include "MidiSlideTranslator.h"
#include "native/NativeDeviceBase.h"
#include "../model/CompingUtils.h"
#include "../model/GroovePool.h"

#include <algorithm>
#include <cmath>
#include <queue>
#include <unordered_set>

namespace angeldaw {

namespace {

float evaluateAutomationPoints(const std::vector<RuntimeAutomationPoint>& pts, int64_t sample, float fallback) noexcept {
    if (pts.empty()) return fallback;
    if (sample <= pts.front().sample) return pts.front().linearGain;
    if (sample >= pts.back().sample) return pts.back().linearGain;
    for (size_t i = 0; i + 1 < pts.size(); ++i) {
        if (sample >= pts[i].sample && sample <= pts[i + 1].sample) {
            const double span = static_cast<double>(std::max<int64_t>(1, pts[i + 1].sample - pts[i].sample));
            const float t = static_cast<float>(static_cast<double>(sample - pts[i].sample) / span);
            return evaluateAutomationCurve(t, pts[i].linearGain, pts[i + 1].linearGain,
                                           pts[i].curveTension, pts[i].curveShape);
        }
    }
    return fallback;
}

struct FlattenedPluginSlot {
    const PluginSlotModel* slot = nullptr;
    bool effectiveBypassed = false;
};

std::vector<FlattenedPluginSlot> collectFlattenedSlots(const TrackModel& t) {
    std::vector<FlattenedPluginSlot> out;
    const size_t numSlots = t.pluginSlots.size();
    out.reserve(numSlots + t.deviceGroups.size() * 4);

    auto appendGroup = [&](const DeviceGroupModel& group) {
        for (const auto& child : group.childDevices) {
            out.push_back({&child, group.bypassed || child.bypassed});
        }
    };

    for (size_t i = 0; i < numSlots; ++i) {
        for (const auto& group : t.deviceGroups) {
            if (group.insertIndex == static_cast<int>(i)) {
                appendGroup(group);
            }
        }
        out.push_back({&t.pluginSlots[i], t.pluginSlots[i].bypassed});
    }

    for (const auto& group : t.deviceGroups) {
        if (group.insertIndex < 0 || group.insertIndex >= static_cast<int>(numSlots)) {
            appendGroup(group);
        }
    }

    return out;
}

} // namespace

uint64_t AudioGraphBuilder::hashDeviceName(const std::string& name) noexcept {
    uint64_t h = 14695981039346656037ull;
    for (unsigned char c : name) {
        h ^= static_cast<uint64_t>(c);
        h *= 1099511628211ull;
    }
    return h;
}

void AudioGraphBuilder::parseAudioInputChannels(const std::string& channelName, int& outChL, int& outChR) noexcept {
    if (channelName == "None" || channelName.empty()) {
        outChL = -1;
        outChR = -1;
        return;
    }
    if (channelName.rfind("Mono In ", 0) == 0) {
        const int chNum = std::atoi(channelName.c_str() + 8);
        if (chNum >= 1 && chNum <= 16) {
            outChL = chNum - 1;
            outChR = chNum - 1;
            return;
        }
    }
    if (channelName == "Ch 1") { outChL = 0; outChR = 0; return; }
    if (channelName == "Ch 2") { outChL = 1; outChR = 1; return; }
    if (channelName.rfind("Stereo In ", 0) == 0) {
        const int chNum = std::atoi(channelName.c_str() + 10);
        if (chNum >= 1 && chNum <= 15) {
            outChL = chNum - 1;
            outChR = chNum;
            return;
        }
    }
    outChL = 0;
    outChR = 1;
}

void AudioGraphBuilder::parseMidiInputRouting(const std::string& devName, int& outMode, uint64_t& outHash) noexcept {
    if (devName.empty() || devName == "All Ins") {
        outMode = 0;
        outHash = 0;
    } else if (devName == "QWERTY Keys" || devName == "Computer QWERTY") {
        outMode = 1;
        outHash = 0;
    } else if (devName == "None") {
        outMode = 2;
        outHash = 0;
    } else {
        outMode = 3;
        outHash = hashDeviceName(devName);
    }
}

std::shared_ptr<AudioGraphSnapshot> AudioGraphBuilder::buildSnapshot(
    const ProjectModel& project,
    double sampleRate,
    int maxBlockSize,
    const PluginLookupFn& pluginLookup,
    AudioClipCache* audioCache) {

    auto snapshot = std::make_shared<AudioGraphSnapshot>();
    snapshot->sampleRate = std::max(8000.0, sampleRate);
    snapshot->bpm = std::max(20.0, project.bpm);
    snapshot->timeSigNumerator = std::max(1, project.timeSigNumerator);
    snapshot->timeSigDenominator = std::max(1, project.timeSigDenominator);
    snapshot->projectKeyRootMidi = static_cast<int>(project.projectKey.root);
    snapshot->projectScaleType = static_cast<int>(project.projectKey.scale);
    snapshot->maxBlockSize = std::max(2048, maxBlockSize);
    snapshot->chunkOutBuffer.setSize(2, snapshot->maxBlockSize, false, true, false);
    snapshot->chunkInBuffer.setSize(16, snapshot->maxBlockSize, false, true, false);
    snapshot->chunkAllMidi.ensureSize(512);
    snapshot->chunkQwertyMidi.ensureSize(512);
    snapshot->chunkPadMidi.ensureSize(512);
    for (auto& db : snapshot->chunkDeviceMidis) db.ensureSize(256);

    std::unordered_map<std::string, int> idToIndex;

    auto addNodeFromTrack = [&](const TrackModel& t, int depth) -> int {
        auto node = std::make_unique<AudioBusNode>();
        const int idx = static_cast<int>(snapshot->nodes.size());
        node->trackId = t.id;
        node->trackIdHash = hashDeviceName(t.id);
        node->type = t.type;
        node->midiPerformance = t.midiPerformance;
        node->midiProjectKey = project.projectKey;
        node->busIndex = idx;
        node->nestingDepth = depth;
        node->mute.store(t.mute, std::memory_order_relaxed);
        node->solo.store(t.solo, std::memory_order_relaxed);
        node->recordArm.store(t.recordArm, std::memory_order_relaxed);
        node->monitorMode = t.monitorMode;
        node->monitorModeAtomic.store(static_cast<int>(t.monitorMode), std::memory_order_relaxed);
        {
            int chL = 0, chR = 1;
            parseAudioInputChannels(t.audioInputChannel, chL, chR);
            node->audioInputChL.store(chL, std::memory_order_relaxed);
            node->audioInputChR.store(chR, std::memory_order_relaxed);
        }
        {
            int mMode = 0;
            uint64_t mHash = 0;
            parseMidiInputRouting(t.midiInputDevice, mMode, mHash);
            node->midiFilterMode.store(mMode, std::memory_order_relaxed);
            node->midiDeviceHash.store(mHash, std::memory_order_relaxed);
        }
        const float inGainLin = dbToLinear(std::clamp(t.inputGainDb, -24.0f, 24.0f));
        node->inputGainLinear.store(inGainLin, std::memory_order_relaxed);
        node->currentInputGainLinear = inGainLin;
        node->linearVolume.store(dbToLinear(t.volumeDb), std::memory_order_relaxed);
        node->pan.store(std::clamp(t.pan, -1.0f, 1.0f), std::memory_order_relaxed);

        node->utility.prepare(snapshot->sampleRate, snapshot->maxBlockSize);
        node->utility.setParameters(t.utility);

        // Phase 5+: Configure pre-allocated LR4 3-band crossover when a track has a MultibandSplit rack
        for (const auto& grp : t.deviceGroups) {
            if (grp.bypassed || grp.routingMode != DeviceGroupRoutingMode::MultibandSplit) continue;
            node->multibandSplitEnabled = true;
            node->mbLowMidHz = grp.lowMidSplitHz;
            node->mbMidHighHz = grp.midHighSplitHz;
            auto bandGain = [](const std::vector<ParallelChainModel>& chains, size_t idx) -> float {
                if (idx >= chains.size()) return 1.0f;
                const auto& c = chains[idx];
                if (c.mute) return 0.0f;
                return std::pow(10.0f, c.gainDb / 20.0f);
            };
            bool anyChainSolo = false;
            for (const auto& c : grp.parallelChains) if (c.solo) anyChainSolo = true;
            auto effBandGain = [&](size_t idx) -> float {
                if (idx >= grp.parallelChains.size()) return anyChainSolo ? 0.0f : 1.0f;
                if (anyChainSolo && !grp.parallelChains[idx].solo) return 0.0f;
                return bandGain(grp.parallelChains, idx);
            };
            node->mbLowGain = effBandGain(0);
            node->mbMidGain = effBandGain(1);
            node->mbHighGain = effBandGain(2);
            node->parallelRackDsp.prepare(snapshot->sampleRate, std::max(1024, snapshot->maxBlockSize * 4));
            node->mbLowBuf.setSize(2, snapshot->maxBlockSize, false, true, false);
            node->mbMidBuf.setSize(2, snapshot->maxBlockSize, false, true, false);
            node->mbHighBuf.setSize(2, snapshot->maxBlockSize, false, true, false);
            break;
        }

        node->fallbackSynth.prepare(snapshot->sampleRate);
        node->fallbackSynth.setVoiceType(FallbackSynth::inferVoiceType(t.name));

        node->buffer.setSize(2, snapshot->maxBlockSize, false, true, false);
        node->inputSource.setSize(2, snapshot->maxBlockSize, false, true, false);
        node->trackMidi.ensureSize(65536);
        node->liveMidiScratch.ensureSize(65536);
        node->emptyLiveMidi.ensureSize(256);

        const auto flatSlots = collectFlattenedSlots(t);
        int ownLat = 0;
        if (pluginLookup) {
            for (const auto& flat : flatSlots) {
                const auto& slot = *flat.slot;
                auto inst = pluginLookup(slot.slotId);
                const bool slotIsInst = slot.isInstrument || (inst && inst->getPluginDescription().isInstrument);
                if (slotIsInst) {
                    node->hasHostedInstrument = true;
                }
                const int instLat = inst ? std::max(0, inst->getLatencySamples()) : 0;
                if (inst && !flat.effectiveBypassed) {
                    ownLat += instLat;
                }
                auto rt = std::make_unique<AudioPluginSlotRuntime>();
                rt->slotId = slot.slotId;
                rt->instance = std::move(inst);
                rt->bypassed.store(flat.effectiveBypassed, std::memory_order_relaxed);
                rt->sidechainGainLinear = dbToLinear(slot.sidechainGainDb);
                rt->lastKnownLatencySamples = instLat;
                rt->lastKnownBypassed = flat.effectiveBypassed;
                rt->isInstrument = slotIsInst;
                rt->preparedMaxBlockSize = snapshot->maxBlockSize;
                rt->fxScratchMidi.ensureSize(256);
                rt->instScratchMidi.ensureSize(2048);
                node->plugins.push_back(std::move(rt));
            }
        }

        if (t.drumRack.enabled) {
            node->drumRack = std::make_unique<DrumRackProcessor>();
            node->drumRack->prepare(t.drumRack, snapshot->sampleRate, snapshot->maxBlockSize, pluginLookup, audioCache);
            ownLat += node->drumRack->getLatencySamples();
        }
        node->ownLatencySamples = ownLat;

        // Populate runtime audio clips (skip muted; respect takeLane auditionSolo if active)
        if (audioCache && t.type == TrackType::Audio) {
            const TakeLane* soloTake = nullptr;
            for (const auto& tl : t.takeLanes) {
                if (tl.auditionSolo) { soloTake = &tl; break; }
            }
            const auto& sourceClips = soloTake ? soloTake->audioClips : t.audioClips;
            for (const auto& ac : sourceClips) {
                if (ac.muted) continue;
                auto buf = audioCache->getWarpedBufferForClip(ac, project.bpm, snapshot->sampleRate);
                if (!buf || buf->getNumSamples() <= 0) continue;
                RuntimeAudioClip rac;
                rac.buffer = std::move(buf);
                rac.startSample = project.beatToSample(ac.startBeat, snapshot->sampleRate);
                const int64_t endSample = project.beatToSample(ac.startBeat + ac.lengthBeats, snapshot->sampleRate);
                rac.lengthSamples = std::max<int64_t>(1, endSample - rac.startSample);
                rac.offsetSamples = project.beatToSample(ac.offsetBeats, snapshot->sampleRate);
                double fadeInB = std::max(0.0, ac.fadeInBeats);
                double fadeOutB = std::max(0.0, ac.fadeOutBeats);
                if (!soloTake && !t.compRegions.empty()) {
                    const double secPerBeat = 60.0 / std::max(20.0, project.bpm);
                    const double crossfadeBeats = 0.0075 / secPerBeat;
                    fadeInB = std::max(fadeInB, crossfadeBeats);
                    fadeOutB = std::max(fadeOutB, crossfadeBeats);
                }
                rac.fadeInSamples = project.beatToSample(fadeInB, snapshot->sampleRate);
                rac.fadeOutSamples = project.beatToSample(fadeOutB, snapshot->sampleRate);
                rac.linearGain = dbToLinear(ac.gainDb);
                rac.looped = ac.looped;
                node->audioClips.push_back(std::move(rac));
            }
        }

        // Populate runtime MIDI notes & CC events (skip muted)
        if (t.type == TrackType::Midi) {
            for (const auto& mc : t.midiClips) {
                if (mc.muted) continue;
                const float effSwing = (mc.swingPercent >= 0.0f)
                    ? mc.swingPercent
                    : (t.drumRack.enabled ? t.drumRack.swingPercent : project.globalSwingPercent);
                const std::string& effGroove = !mc.grooveId.empty() ? mc.grooveId : project.globalGrooveId;

                const double contentLen = (mc.loopLengthBeats > 0.05) ? mc.loopLengthBeats : mc.lengthBeats;
                double basePhase = std::fmod(mc.offsetBeats, contentLen);
                if (basePhase < 0.0) basePhase += contentLen;
                const int numReps = (contentLen > 0.05)
                    ? static_cast<int>(std::ceil((mc.lengthBeats + basePhase) / contentLen))
                    : 1;

                for (int rep = 0; rep < std::max(1, numReps); ++rep) {
                    const double repShift = static_cast<double>(rep) * contentLen - basePhase;
                    for (const auto& n : mc.notes) {
                        if (n.muted) continue;
                        const double groovedStart = GroovePool::applyGrooveToBeat(n.startBeat, effSwing, effGroove);
                        const double localStart = groovedStart + repShift;
                        const double localEnd = localStart + n.lengthBeats;
                        if (localEnd <= 0.0 || localStart >= mc.lengthBeats) continue;

                        const double clampedLocalStart = std::max(0.0, localStart);
                        const double clampedLocalEnd = std::min(mc.lengthBeats, localEnd);
                        const double absStartBeat = mc.startBeat + clampedLocalStart;
                        const double absEndBeat = mc.startBeat + clampedLocalEnd;
                        const float velScale = GroovePool::getGrooveVelocityScale(n.startBeat, effGroove);

                        RuntimeMidiNote rmn;
                        rmn.pitch = std::clamp(n.pitch, 0, 127);
                        rmn.startSample = project.beatToSample(absStartBeat, snapshot->sampleRate);
                        rmn.endSample = std::max(rmn.startSample + 1, project.beatToSample(absEndBeat, snapshot->sampleRate));
                        rmn.velocity = std::clamp(n.velocity * velScale, 0.0f, 1.0f);
                        rmn.pan = std::clamp(n.pan, -1.0f, 1.0f);
                        rmn.finePitchSemitones = n.finePitchSemitones;
                        rmn.slide = n.slide;
                        node->midiNotes.push_back(rmn);

                        if (node->drumRack) {
                            DrumNoteEvent dne;
                            dne.pitch = rmn.pitch;
                            dne.startSample = rmn.startSample;
                            dne.velocity = rmn.velocity;
                            dne.finePitchSemitones = rmn.finePitchSemitones;
                            node->drumNotes.push_back(dne);
                        }
                    }

                    for (const auto& cc : mc.ccEvents) {
                        const double localBeat = cc.beat + repShift;
                        if (localBeat < 0.0 || localBeat >= mc.lengthBeats) continue;
                        RuntimeMidiCC rcc;
                        rcc.controller = cc.controller;
                        rcc.sample = project.beatToSample(mc.startBeat + localBeat, snapshot->sampleRate);
                        rcc.value = cc.value;
                        node->midiCCs.push_back(rcc);
                    }
                }
            }
            std::sort(node->midiCCs.begin(), node->midiCCs.end(),
                      [](const RuntimeMidiCC& a, const RuntimeMidiCC& b) { return a.sample < b.sample; });
        }

        // Populate sorted volume & pan automation breakpoints
        if (!t.volumeAutomation.empty()) {
            std::vector<AutomationPoint> sorted = t.volumeAutomation;
            std::sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) { return a.beat < b.beat; });
            for (const auto& pt : sorted) {
                node->volumeAutomation.push_back({
                    project.beatToSample(std::max(0.0, pt.beat), snapshot->sampleRate),
                    dbToLinear(pt.value),
                    pt.curveTension,
                    pt.curveShape
                });
            }
        }
        if (!t.panAutomation.empty()) {
            std::vector<AutomationPoint> sorted = t.panAutomation;
            std::sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) { return a.beat < b.beat; });
            for (const auto& pt : sorted) {
                node->panAutomation.push_back({
                    project.beatToSample(std::max(0.0, pt.beat), snapshot->sampleRate),
                    std::clamp(pt.value, -1.0f, 1.0f),
                    pt.curveTension,
                    pt.curveShape
                });
            }
        }

        // Extended parameter automation lanes (SendLevel, UtilityParam, PluginParam, GroupMacro)
        for (const auto& lane : t.automationLanes) {
            if (lane.points.empty()) continue;

            if (lane.targetType == AutomationTargetType::GroupMacro) {
                const DeviceGroupModel* targetGroup = nullptr;
                for (const auto& group : t.deviceGroups) {
                    if (group.id == lane.targetSlotId) {
                        targetGroup = &group;
                        break;
                    }
                }
                if (!targetGroup || lane.paramIndex < 0 ||
                    lane.paramIndex >= static_cast<int>(targetGroup->macros.size())) {
                    continue;
                }

                const auto& macro = targetGroup->macros[static_cast<size_t>(lane.paramIndex)];
                if (macro.mappings.empty()) continue;

                std::vector<AutomationPoint> sorted = lane.points;
                std::sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) { return a.beat < b.beat; });
                const float laneSpan = std::max(1e-6f, lane.maxValue - lane.minValue);

                for (const auto& m : macro.mappings) {
                    int targetSlotIdx = -1;
                    for (size_t pi = 0; pi < flatSlots.size(); ++pi) {
                        if (flatSlots[pi].slot->slotId == m.targetDeviceId) {
                            targetSlotIdx = static_cast<int>(pi);
                            break;
                        }
                    }
                    if (targetSlotIdx < 0) continue;

                    RuntimeParamAutomation rpa;
                    rpa.targetType = AutomationTargetType::PluginParam;
                    rpa.targetIndex = targetSlotIdx;
                    rpa.paramIndex = m.paramIndex;
                    rpa.minValue = 0.0f;
                    rpa.maxValue = 1.0f;
                    rpa.points.reserve(sorted.size());
                    for (const auto& pt : sorted) {
                        const float macroNorm = std::clamp((pt.value - lane.minValue) / laneSpan, 0.0f, 1.0f);
                        const float mappedNorm = evaluateMacroMapping(macroNorm, m);
                        rpa.points.push_back({
                            project.beatToSample(std::max(0.0, pt.beat), snapshot->sampleRate),
                            mappedNorm
                        });
                    }
                    node->paramAutomations.push_back(std::move(rpa));
                }
                continue;
            }

            RuntimeParamAutomation rpa;
            rpa.targetType = lane.targetType;
            rpa.paramIndex = lane.paramIndex;
            rpa.minValue = lane.minValue;
            rpa.maxValue = lane.maxValue;

            if (lane.targetType == AutomationTargetType::SendLevel) {
                for (size_t si = 0; si < t.sends.size(); ++si) {
                    if (t.sends[si].returnTrackId == lane.targetSlotId) {
                        rpa.targetIndex = static_cast<int>(si);
                        break;
                    }
                }
            } else if (lane.targetType == AutomationTargetType::PluginParam) {
                for (size_t pi = 0; pi < flatSlots.size(); ++pi) {
                    if (flatSlots[pi].slot->slotId == lane.targetSlotId) {
                        rpa.targetIndex = static_cast<int>(pi);
                        break;
                    }
                }
            }

            std::vector<AutomationPoint> sorted = lane.points;
            std::sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) { return a.beat < b.beat; });
            for (const auto& pt : sorted) {
                rpa.points.push_back({
                    project.beatToSample(std::max(0.0, pt.beat), snapshot->sampleRate),
                    pt.value
                });
            }
            node->paramAutomations.push_back(std::move(rpa));
        }

        // Populate Bitwig-style real-time modulators from DeviceGroup macros
        for (const auto& grp : t.deviceGroups) {
            if (grp.bypassed) continue;
            for (const auto& mk : grp.macros) {
                if (mk.modSource == ModulatorSource::Manual || std::abs(mk.modDepth) < 1e-4f) continue;
                for (const auto& mp : mk.mappings) {
                    int targetSlotIdx = -1;
                    for (size_t pi = 0; pi < flatSlots.size(); ++pi) {
                        if (flatSlots[pi].slot->slotId == mp.targetDeviceId) {
                            targetSlotIdx = static_cast<int>(pi);
                            break;
                        }
                    }
                    if (targetSlotIdx < 0) continue;
                    RuntimeModulator rm;
                    rm.source = mk.modSource;
                    rm.tempoSync = mk.modTempoSync;
                    rm.rateHz = std::clamp(mk.modRateHz, 0.02f, 40.0f);
                    rm.syncBeats = std::clamp(mk.modSyncBeats, 0.0625f, 32.0f);
                    rm.depth = std::clamp(mk.modDepth, -1.0f, 1.0f);
                    rm.baseValue = std::clamp(mk.normalizedValue, 0.0f, 1.0f);
                    rm.targetSlotIndex = targetSlotIdx;
                    rm.paramIndex = mp.paramIndex;
                    rm.minNormalized = mp.minNormalized;
                    rm.maxNormalized = mp.maxNormalized;
                    node->modulators.push_back(rm);
                }
            }
        }

        if ((t.type == TrackType::Audio || t.type == TrackType::Midi) && t.solo) {
            snapshot->anyLeafSoloed.store(true, std::memory_order_relaxed);
        }

        idToIndex[t.id] = idx;
        snapshot->nodes.push_back(std::move(node));
        return idx;
    };

    for (const auto& t : project.tracks) {
        addNodeFromTrack(t, project.getTrackNestingDepth(t.id));
    }
    for (const auto& r : project.returns) {
        addNodeFromTrack(r, 0);
    }
    snapshot->masterBusIndex = addNodeFromTrack(project.master, 0);

    auto wireTrack = [&](const TrackModel& t) {
        auto it = idToIndex.find(t.id);
        if (it == idToIndex.end()) return;
        auto& node = *snapshot->nodes[static_cast<size_t>(it->second)];

        if (!t.parentGroupId.empty()) {
            auto pIt = idToIndex.find(t.parentGroupId);
            if (pIt != idToIndex.end()) {
                node.parentGroupBusIndex = pIt->second;
            }
        }

        for (const auto& s : t.sends) {
            auto rIt = idToIndex.find(s.returnTrackId);
            if (rIt != idToIndex.end()) {
                auto send = std::make_unique<AudioBusSend>();
                send->targetReturnBusIndex = rIt->second;
                send->linearGain.store(dbToLinear(s.levelDb), std::memory_order_relaxed);
                send->preFader = s.preFader;
                node.sends.push_back(std::move(send));
            }
        }

        const auto flatSlots = collectFlattenedSlots(t);
        for (size_t pi = 0; pi < flatSlots.size() && pi < node.plugins.size(); ++pi) {
            const auto& scId = flatSlots[pi].slot->sidechainSourceTrackId;
            if (!scId.empty()) {
                auto scIt = idToIndex.find(scId);
                if (scIt != idToIndex.end() && scIt->second != node.busIndex) {
                    node.plugins[pi]->sidechainSourceBusIndex = scIt->second;
                    if (auto& inst = node.plugins[pi]->instance) {
                        if (inst->getBusCount(true) >= 2) {
                            if (auto* scBus = inst->getBus(true, 1)) {
                                if (!scBus->isEnabled()) {
                                    scBus->enable(true);
                                    inst->prepareToPlay(snapshot->sampleRate, snapshot->maxBlockSize);
                                }
                            }
                        }
                    }
                }
            }
        }
    };

    for (const auto& t : project.tracks) wireTrack(t);
    for (const auto& r : project.returns) wireTrack(r);
    wireTrack(project.master);

    // Pre-allocate plugin scratch buffers to each node's true max channel count (after sidechain bus wiring)
    for (auto& n : snapshot->nodes) {
        int maxPluginCh = 2;
        for (const auto& p : n->plugins) {
            if (p && p->instance) {
                maxPluginCh = std::max({maxPluginCh,
                                        p->instance->getTotalNumInputChannels(),
                                        p->instance->getTotalNumOutputChannels()});
            }
        }
        n->pluginIoBuffer.setSize(maxPluginCh, snapshot->maxBlockSize, false, true, false);
    }

    // Build DAG edges for Kahn topological sort (including sidechain dependencies!)
    const int numNodes = static_cast<int>(snapshot->nodes.size());
    std::vector<std::vector<int>> adj(static_cast<size_t>(numNodes));
    std::vector<int> indegree(static_cast<size_t>(numNodes), 0);

    auto addEdge = [&](int src, int dst) {
        if (src < 0 || dst < 0 || src >= numNodes || dst >= numNodes || src == dst) return;
        auto& list = adj[static_cast<size_t>(src)];
        if (std::find(list.begin(), list.end(), dst) == list.end()) {
            list.push_back(dst);
            indegree[static_cast<size_t>(dst)]++;
        }
    };

    for (const auto& n : snapshot->nodes) {
        if (n->type != TrackType::Master) {
            const int destIdx = (n->parentGroupBusIndex >= 0 && n->type != TrackType::Return)
                                    ? n->parentGroupBusIndex
                                    : snapshot->masterBusIndex;
            addEdge(n->busIndex, destIdx);
        }
        for (const auto& s : n->sends) {
            if (s && s->targetReturnBusIndex >= 0) {
                addEdge(n->busIndex, s->targetReturnBusIndex);
            }
        }
        for (const auto& p : n->plugins) {
            if (p && p->sidechainSourceBusIndex >= 0) {
                addEdge(p->sidechainSourceBusIndex, n->busIndex);
            }
        }
    }

    std::queue<int> q;
    for (int i = 0; i < numNodes; ++i) {
        if (indegree[static_cast<size_t>(i)] == 0) q.push(i);
    }

    snapshot->evalOrder.reserve(static_cast<size_t>(numNodes));
    std::vector<bool> visited(static_cast<size_t>(numNodes), false);
    while (!q.empty()) {
        const int u = q.front();
        q.pop();
        visited[static_cast<size_t>(u)] = true;
        snapshot->evalOrder.push_back(u);
        for (int v : adj[static_cast<size_t>(u)]) {
            if (--indegree[static_cast<size_t>(v)] == 0) {
                q.push(v);
            }
        }
    }
    // Fallback if user created a routing cycle: append remaining nodes safely
    for (int i = 0; i < numNodes; ++i) {
        if (!visited[static_cast<size_t>(i)]) {
            snapshot->evalOrder.push_back(i);
        }
    }

    // Plugin Delay Compensation (PDC) forward pass along topological order
    for (int idx : snapshot->evalOrder) {
        const auto& src = *snapshot->nodes[static_cast<size_t>(idx)];
        const int srcTotalOutLatency = src.arrivalLatencySamples + src.ownLatencySamples;
        for (int dstIdx : adj[static_cast<size_t>(idx)]) {
            auto& dst = *snapshot->nodes[static_cast<size_t>(dstIdx)];
            dst.arrivalLatencySamples = std::max(dst.arrivalLatencySamples, srcTotalOutLatency);
        }
    }

    for (auto& n : snapshot->nodes) {
        const int myOutLat = n->arrivalLatencySamples + n->ownLatencySamples;
        if (n->type != TrackType::Master) {
            const int destIdx = (n->parentGroupBusIndex >= 0 && n->type != TrackType::Return)
                                    ? n->parentGroupBusIndex
                                    : snapshot->masterBusIndex;
            if (destIdx >= 0 && destIdx < numNodes) {
                const int targetArrival = snapshot->nodes[static_cast<size_t>(destIdx)]->arrivalLatencySamples;
                const int comp = std::max(0, targetArrival - myOutLat);
                n->mainPdcDelay.prepare(comp, snapshot->maxBlockSize);
            }
        }
        for (auto& s : n->sends) {
            if (s && s->targetReturnBusIndex >= 0 && s->targetReturnBusIndex < numNodes) {
                const int targetArrival = snapshot->nodes[static_cast<size_t>(s->targetReturnBusIndex)]->arrivalLatencySamples;
                const int comp = std::max(0, targetArrival - myOutLat);
                s->pdcDelay.prepare(comp, snapshot->maxBlockSize);
            }
        }
    }

    if (snapshot->masterBusIndex >= 0 && snapshot->masterBusIndex < numNodes) {
        const auto& m = *snapshot->nodes[static_cast<size_t>(snapshot->masterBusIndex)];
        snapshot->totalLatencySamples = m.arrivalLatencySamples + m.ownLatencySamples;
    }

    return snapshot;
}

void AudioGraphBuilder::renderBlock(AudioGraphSnapshot& snapshot,
                                    juce::AudioBuffer<float>& output,
                                    int numSamples,
                                    int64_t playheadSample,
                                    bool isPlaying,
                                    const juce::MidiBuffer* liveMidi,
                                    const juce::AudioBuffer<float>* liveInput,
                                    bool isRecording,
                                    const LiveMidiRouting* liveMidiRouting,
                                    bool flushActiveNotes) noexcept {
    const int n = std::min(numSamples, snapshot.maxBlockSize);
    if (n <= 0) return;

    const int64_t blockEndSample = playheadSample + n;
    const bool anySolo = snapshot.anyLeafSoloed.load(std::memory_order_relaxed);

    auto resolveTrackLiveMidi = [&](const AudioBusNode& node) noexcept -> const juce::MidiBuffer* {
        const int mode = node.midiFilterMode.load(std::memory_order_relaxed);
        if (mode == 2) return nullptr; // None
        if (mode == 1) {
            return liveMidiRouting ? liveMidiRouting->qwertyMidi : liveMidi;
        }
        if (mode == 3 && liveMidiRouting) {
            const uint64_t targetHash = node.midiDeviceHash.load(std::memory_order_relaxed);
            for (int i = 0; i < liveMidiRouting->numDeviceSlots; ++i) {
                if (liveMidiRouting->deviceSlots[static_cast<size_t>(i)].deviceHash == targetHash) {
                    return liveMidiRouting->deviceSlots[static_cast<size_t>(i)].buffer;
                }
            }
            return nullptr;
        }
        return (liveMidiRouting && liveMidiRouting->allMidi) ? liveMidiRouting->allMidi : liveMidi;
    };

    // Clear all bus buffers and stream clip audio / input monitoring / MIDI
    for (auto& node : snapshot.nodes) {
        node->buffer.clear(0, n);
        node->trackMidi.clear();

        if (node->hasInputSource) {
            const int chCount = std::min(node->buffer.getNumChannels(), node->inputSource.getNumChannels());
            for (int ch = 0; ch < chCount; ++ch) {
                node->buffer.copyFrom(ch, 0, node->inputSource, ch, 0, n);
            }
        }

        if (isPlaying && node->type == TrackType::Audio) {
            for (const auto& clip : node->audioClips) {
                if (!clip.buffer || clip.buffer->getNumSamples() <= 0) continue;
                const int64_t clipEnd = clip.startSample + clip.lengthSamples;
                const int64_t ovStart = std::max(playheadSample, clip.startSample);
                const int64_t ovEnd = std::min(blockEndSample, clipEnd);
                if (ovEnd <= ovStart) continue;

                const int64_t bufLen = clip.buffer->getNumSamples();
                const int64_t ovLen = ovEnd - ovStart;
                const int dstStart = static_cast<int>(ovStart - playheadSample);
                const int srcCh = clip.buffer->getNumChannels();
                const int64_t minDeclick = std::min<int64_t>(64, clip.lengthSamples / 4);
                const int64_t effFadeIn = std::max(clip.fadeInSamples, minDeclick);
                const int64_t effFadeOut = std::max(clip.fadeOutSamples, minDeclick);

                for (int64_t k = 0; k < ovLen; ++k) {
                    const int64_t relSample = (ovStart - clip.startSample) + k;
                    int64_t srcIdx = clip.offsetSamples + relSample;
                    if (clip.looped && bufLen > 0) {
                        srcIdx = ((srcIdx % bufLen) + bufLen) % bufLen;
                    } else if (srcIdx < 0 || srcIdx >= bufLen) {
                        continue;
                    }

                    float env = clip.linearGain;
                    if (effFadeIn > 0 && relSample < effFadeIn) {
                        env *= static_cast<float>(relSample) / static_cast<float>(effFadeIn);
                    }
                    const int64_t fromEnd = clip.lengthSamples - 1 - relSample;
                    if (effFadeOut > 0 && fromEnd < effFadeOut) {
                        env *= static_cast<float>(std::max<int64_t>(0, fromEnd)) / static_cast<float>(effFadeOut);
                    }

                    const int dstIdx = dstStart + static_cast<int>(k);
                    for (int ch = 0; ch < 2; ++ch) {
                        const int useCh = std::min(ch, srcCh - 1);
                        node->buffer.addSample(ch, dstIdx, clip.buffer->getSample(useCh, static_cast<int>(srcIdx)) * env);
                    }
                }
            }
        }

        // Live audio input monitoring (In = always monitor; Auto = when armed & stopped/recording; Off = never)
        if (liveInput && node->type == TrackType::Audio && liveInput->getNumChannels() > 0) {
            const auto monMode = static_cast<MonitorMode>(node->monitorModeAtomic.load(std::memory_order_relaxed));
            const bool armed = node->recordArm.load(std::memory_order_relaxed);
            const bool shouldMon = (monMode == MonitorMode::In)
                                || (monMode == MonitorMode::Auto && armed && (!isPlaying || isRecording));
            if (shouldMon) {
                const int chL = node->audioInputChL.load(std::memory_order_relaxed);
                const int chR = node->audioInputChR.load(std::memory_order_relaxed);
                const int inN = std::min(n, liveInput->getNumSamples());
                if (inN > 0) {
                    if (chL >= 0 && chL < liveInput->getNumChannels()) {
                        node->buffer.addFrom(0, 0, *liveInput, chL, 0, inN);
                    }
                    if (chR >= 0 && chR < liveInput->getNumChannels()) {
                        node->buffer.addFrom(1, 0, *liveInput, chR, 0, inN);
                    }
                }
            }
        }

        // MIDI note & CC event generation for MIDI tracks
        if (node->type == TrackType::Midi) {
            if (flushActiveNotes) {
                node->fallbackSynth.allNotesOff();
                if (node->drumRack) {
                    node->drumRack->allNotesOff();
                }
                for (int p = 0; p < 128; ++p) {
                    if (node->activeScheduledNotes[static_cast<size_t>(p)]) {
                        node->trackMidi.addEvent(juce::MidiMessage::noteOff(1, p), 0);
                        node->activeScheduledNotes[static_cast<size_t>(p)] = false;
                    }
                }
                node->trackMidi.addEvent(juce::MidiMessage::controllerEvent(1, 64, 0), 0);
                node->trackMidi.addEvent(juce::MidiMessage::allNotesOff(1), 0);
            }
            if (isPlaying) {
                MidiSlideTranslator::translateBlock(node->midiNotes, playheadSample, blockEndSample,
                                                    node->trackMidi, &node->activeScheduledNotes,
                                                    12.0f, 1, 8);
                for (const auto& cc : node->midiCCs) {
                    if (cc.sample >= playheadSample && cc.sample < blockEndSample) {
                        const int pos = static_cast<int>(cc.sample - playheadSample);
                        if (cc.controller == 128) {
                            const int pw = std::clamp(static_cast<int>(std::llround((cc.value + 1.0f) * 8192.0f)), 0, 16383);
                            node->trackMidi.addEvent(juce::MidiMessage::pitchWheel(1, pw), pos);
                        } else {
                            const int val7 = std::clamp(static_cast<int>(std::llround(cc.value * 127.0f)), 0, 127);
                            node->trackMidi.addEvent(juce::MidiMessage::controllerEvent(1, cc.controller, val7), pos);
                        }
                    }
                }
            }
            const auto monMode = static_cast<MonitorMode>(node->monitorModeAtomic.load(std::memory_order_relaxed));
            const bool armed = node->recordArm.load(std::memory_order_relaxed);
            const bool shouldMonMidi = (monMode == MonitorMode::In) || (monMode == MonitorMode::Auto && armed);
            node->liveMidiScratch.clear();
            if (shouldMonMidi) {
                const auto* srcMidi = resolveTrackLiveMidi(*node);
                const auto& inputMidi = srcMidi ? *srcMidi : node->emptyLiveMidi;
                node->midiPerformanceProcessor.processBlock(
                    inputMidi, node->liveMidiScratch, node->midiPerformance,
                    node->midiProjectKey, snapshot.sampleRate, n, true);
                if (!node->liveMidiScratch.isEmpty())
                    node->trackMidi.addEvents(node->liveMidiScratch, 0, n, 0);
            }
            if (liveMidiRouting && liveMidiRouting->padMidi &&
                liveMidiRouting->padTrackHash == node->trackIdHash) {
                node->trackMidi.addEvents(*liveMidiRouting->padMidi, 0, n, 0);
            }
        }
    }

    for (const int idx : snapshot.evalOrder) {
        auto& node = *snapshot.nodes[static_cast<size_t>(idx)];

        // Evaluate Bitwig-style real-time LFO & Envelope Follower modulators
        if (!node.modulators.empty()) {
            const double sr = std::max(8000.0, snapshot.sampleRate);
            const double blockSec = static_cast<double>(n) / sr;
            const double bpm = std::max(20.0, snapshot.bpm);
            const float blockPeak = (node.buffer.getNumChannels() > 0 && n > 0)
                ? node.buffer.getMagnitude(0, 0, n)
                : 0.0f;

            for (auto& rm : node.modulators) {
                if (rm.targetSlotIndex < 0 || rm.targetSlotIndex >= static_cast<int>(node.plugins.size())) continue;
                auto& plug = node.plugins[static_cast<size_t>(rm.targetSlotIndex)];
                if (!plug || !plug->instance) continue;

                const double freqHz = rm.tempoSync
                    ? (bpm / 60.0) / static_cast<double>(std::max(0.0625f, rm.syncBeats))
                    : static_cast<double>(rm.rateHz);
                rm.phase += freqHz * blockSec;
                rm.envState += (blockPeak > rm.envState ? 0.35f : 0.08f) * (blockPeak - rm.envState);

                const float sig = evaluateModulatorSignal(rm.source, static_cast<float>(rm.phase), rm.envState);
                const float modMacro = std::clamp(rm.baseValue + 0.5f * rm.depth * sig, 0.0f, 1.0f);
                const float mapped = std::clamp(rm.minNormalized + modMacro * (rm.maxNormalized - rm.minNormalized), 0.0f, 1.0f);

                const auto& params = plug->instance->getParameters();
                if (rm.paramIndex >= 0 && rm.paramIndex < params.size()) {
                    if (auto* param = params[rm.paramIndex]) {
                        param->setValue(mapped);
                    }
                }
            }
        }

        // Evaluate extended automation lanes (PluginParam, UtilityParam, SendLevel)
        if (isPlaying && !node.paramAutomations.empty()) {
            for (const auto& pa : node.paramAutomations) {
                const float rawVal = evaluateAutomationPoints(pa.points, playheadSample, pa.minValue);
                const float span = std::max(1e-6f, pa.maxValue - pa.minValue);
                const float norm = std::clamp((rawVal - pa.minValue) / span, 0.0f, 1.0f);

                if (pa.targetType == AutomationTargetType::UtilityParam) {
                    node.utility.setParameterNormalized(pa.paramIndex, norm);
                } else if (pa.targetType == AutomationTargetType::SendLevel) {
                    if (pa.targetIndex >= 0 && pa.targetIndex < static_cast<int>(node.sends.size()) && node.sends[static_cast<size_t>(pa.targetIndex)]) {
                        node.sends[static_cast<size_t>(pa.targetIndex)]->linearGain.store(dbToLinear(rawVal), std::memory_order_relaxed);
                    }
                } else if (pa.targetType == AutomationTargetType::PluginParam) {
                    if (pa.targetIndex >= 0 && pa.targetIndex < static_cast<int>(node.plugins.size())) {
                        auto& plg = node.plugins[static_cast<size_t>(pa.targetIndex)];
                        if (plg && plg->instance) {
                            const auto& params = plg->instance->getParameters();
                            if (pa.paramIndex >= 0 && pa.paramIndex < params.size() && params[pa.paramIndex]) {
                                params[pa.paramIndex]->setValue(norm);
                            }
                        }
                    }
                }
            }
        }

        const bool isLeaf = (node.type == TrackType::Audio || node.type == TrackType::Midi);
        const bool soloMuted = anySolo && isLeaf && !node.solo.load(std::memory_order_relaxed);
        const bool effectivelyMuted = node.mute.load(std::memory_order_relaxed) || soloMuted;

        if (!effectivelyMuted) {
            // 1. Instrument stage: DrumRack OR FallbackSynth (when no hosted VST3 instrument)
            if (node.drumRack) {
                node.drumRack->processBlock(node.buffer, node.trackMidi, &node.drumNotes, playheadSample, isPlaying, n);
            } else if (node.type == TrackType::Midi && !node.hasHostedInstrument) {
                int cursor = 0;
                if (isPlaying) {
                    for (int s = 0; s < n; ++s) {
                        const int64_t absSample = playheadSample + s;
                        bool anyEventHere = false;
                        for (const auto& note : node.midiNotes) {
                            if (note.startSample == absSample || (!note.slide && note.endSample == absSample)) {
                                anyEventHere = true;
                                break;
                            }
                        }
                        if (!anyEventHere) {
                            for (const auto& cc : node.midiCCs) {
                                if (cc.sample == absSample) {
                                    anyEventHere = true;
                                    break;
                                }
                            }
                        }
                        const juce::MidiBuffer* procLiveMidi = node.liveMidiScratch.isEmpty() ? nullptr : &node.liveMidiScratch;
                        const juce::MidiBuffer* padMidi = (liveMidiRouting && liveMidiRouting->padMidi &&
                                                           liveMidiRouting->padTrackHash == node.trackIdHash &&
                                                           !liveMidiRouting->padMidi->isEmpty())
                                                              ? liveMidiRouting->padMidi
                                                              : nullptr;
                        if (!anyEventHere && procLiveMidi) {
                            for (const auto meta : *procLiveMidi) {
                                if (meta.samplePosition == s) {
                                    anyEventHere = true;
                                    break;
                                }
                            }
                        }
                        if (!anyEventHere && padMidi) {
                            for (const auto meta : *padMidi) {
                                if (meta.samplePosition == s) {
                                    anyEventHere = true;
                                    break;
                                }
                            }
                        }
                        if (anyEventHere) {
                            if (s > cursor) {
                                node.fallbackSynth.renderRange(node.buffer, cursor, s - cursor);
                                cursor = s;
                            }
                            for (const auto& cc : node.midiCCs) {
                                if (cc.sample == absSample) {
                                    if (cc.controller == 64) node.fallbackSynth.setSustainPedal(cc.value >= 0.5f);
                                    else if (cc.controller == 128) node.fallbackSynth.setPitchBendNorm(cc.value);
                                }
                            }
                            for (const auto& note : node.midiNotes) {
                                if (note.startSample == absSample) {
                                    if (note.slide) {
                                        const double durSec = static_cast<double>(std::max<int64_t>(1, note.endSample - note.startSample))
                                                            / std::max(8000.0, snapshot.sampleRate);
                                        node.fallbackSynth.triggerSlide(note.pitch, note.finePitchSemitones, durSec);
                                    } else {
                                        node.fallbackSynth.noteOnDetailed(note.pitch, note.velocity, note.pan, note.finePitchSemitones);
                                    }
                                }
                                if (!note.slide && note.endSample == absSample) {
                                    node.fallbackSynth.noteOff(note.pitch);
                                }
                            }
                            auto dispatchFallbackLive = [&](const juce::MidiBuffer* buf) {
                                if (!buf) return;
                                for (const auto meta : *buf) {
                                    if (meta.samplePosition == s) {
                                        const auto msg = meta.getMessage();
                                        if (msg.isNoteOn()) node.fallbackSynth.noteOnDetailed(msg.getNoteNumber(), msg.getFloatVelocity(), 0.0f, 0.0f);
                                        else if (msg.isNoteOff()) node.fallbackSynth.noteOff(msg.getNoteNumber());
                                        else if (msg.isController() && msg.getControllerNumber() == 64) node.fallbackSynth.setSustainPedal(msg.getControllerValue() >= 64);
                                        else if (msg.isPitchWheel()) node.fallbackSynth.setPitchBendNorm((static_cast<float>(msg.getPitchWheelValue()) - 8192.0f) / 8192.0f);
                                    }
                                }
                            };
                            dispatchFallbackLive(procLiveMidi);
                            dispatchFallbackLive(padMidi);
                        }
                    }
                    if (cursor < n) {
                        node.fallbackSynth.renderRange(node.buffer, cursor, n - cursor);
                    }
                } else {
                    node.fallbackSynth.processBlock(node.buffer, node.trackMidi, n);
                }
            }

            // 1b. De-zippered Input / Pre-Fader Gain Trim (before FX & pre-fader sends)
            const float targetInGain = node.inputGainLinear.load(std::memory_order_relaxed);
            if (std::abs(targetInGain - node.currentInputGainLinear) > 1e-5f) {
                node.buffer.applyGainRamp(0, 0, n, node.currentInputGainLinear, targetInGain);
                node.buffer.applyGainRamp(1, 0, n, node.currentInputGainLinear, targetInGain);
                node.currentInputGainLinear = targetInGain;
            } else if (std::abs(targetInGain - 1.0f) > 1e-5f) {
                node.buffer.applyGain(0, 0, n, targetInGain);
                node.buffer.applyGain(1, 0, n, targetInGain);
            }

            // 2. Hosted VST3/CLAP/Stock plugins (with optional sidechain bus & isolated MIDI)
            juce::AudioBuffer<float> subBlock(node.buffer.getArrayOfWritePointers(), 2, n);
            for (auto& p : node.plugins) {
                if (!p || !p->instance || p->bypassed.load(std::memory_order_relaxed)) continue;
                const int scIdx = p->sidechainSourceBusIndex;
                const juce::AudioBuffer<float>* scBuf = nullptr;
                if (scIdx >= 0 && scIdx < static_cast<int>(snapshot.nodes.size())) {
                    scBuf = &snapshot.nodes[static_cast<size_t>(scIdx)]->buffer;
                }
                juce::MidiBuffer* slotMidi = &p->fxScratchMidi;
                if (p->isInstrument) {
                    p->instScratchMidi.clear();
                    if (!node.trackMidi.isEmpty()) {
                        p->instScratchMidi.addEvents(node.trackMidi, 0, n, 0);
                    }
                    slotMidi = &p->instScratchMidi;
                } else {
                    p->fxScratchMidi.clear();
                }
                if (auto* nativeDev = dynamic_cast<NativeDeviceBase*>(p->instance.get())) {
                    MusicalContext ctx;
                    ctx.sampleRate = snapshot.sampleRate;
                    ctx.bpm = snapshot.bpm;
                    ctx.ppqPosition = (static_cast<double>(playheadSample) / std::max(8000.0, snapshot.sampleRate)) * (snapshot.bpm / 60.0);
                    ctx.isPlaying = isPlaying;
                    ctx.timeSigNumerator = snapshot.timeSigNumerator;
                    ctx.timeSigDenominator = snapshot.timeSigDenominator;
                    ctx.projectKeyRootMidi = snapshot.projectKeyRootMidi;
                    ctx.projectScaleType = snapshot.projectScaleType;
                    nativeDev->setMusicalContext(ctx);
                    nativeDev->setExternalSidechainBuffer(scBuf);
                }
                processHostedPlugin(*p->instance, subBlock, n, *slotMidi, node.pluginIoBuffer,
                                    scBuf, p->sidechainGainLinear, p->preparedMaxBlockSize);
            }

            // 3. Built-in end-of-chain Utility
            if (node.multibandSplitEnabled && node.mbLowBuf.getNumSamples() >= n) {
                node.parallelRackDsp.split3Band(
                    node.buffer, node.mbLowBuf, node.mbMidBuf, node.mbHighBuf,
                    node.mbLowMidHz, node.mbMidHighHz);
                const int chs = std::min(2, node.buffer.getNumChannels());
                for (int ch = 0; ch < chs; ++ch) {
                    float* dst = node.buffer.getWritePointer(ch);
                    const float* lo = node.mbLowBuf.getReadPointer(ch);
                    const float* mi = node.mbMidBuf.getReadPointer(ch);
                    const float* hi = node.mbHighBuf.getReadPointer(ch);
                    for (int i = 0; i < n; ++i) {
                        const float s = lo[i] * node.mbLowGain + mi[i] * node.mbMidGain + hi[i] * node.mbHighGain;
                        dst[i] = std::isfinite(s) ? s : 0.0f;
                    }
                }
            }
            node.utility.processBlock(node.buffer, n);

            // 3b. Sanitize per-track output for NaN/Inf before sends, metering & bus summing
            for (int ch = 0; ch < std::min(2, node.buffer.getNumChannels()); ++ch) {
                float* ptr = node.buffer.getWritePointer(ch);
                for (int i = 0; i < n; ++i) {
                    if (!std::isfinite(ptr[i])) ptr[i] = 0.0f;
                }
            }
        } else {
            node.buffer.clear(0, n);
        }

        // 4. Pre-fader sends (with per-send PDC alignment)
        for (const auto& s : node.sends) {
            if (!s || !s->preFader || s->targetReturnBusIndex < 0) continue;
            const float gain = s->linearGain.load(std::memory_order_relaxed);
            if (gain <= 0.0f) {
                s->pdcDelay.writeSilenceAndAdvance(n);
                continue;
            }
            auto& retBus = snapshot.nodes[static_cast<size_t>(s->targetReturnBusIndex)]->buffer;
            s->pdcDelay.writeAndReadDelayed(node.buffer, retBus, n, gain);
        }

        // 4b. Pre-fader peak metering
        node.prePeakL.store(node.buffer.getMagnitude(0, 0, n), std::memory_order_relaxed);
        node.prePeakR.store(node.buffer.getMagnitude(1, 0, n), std::memory_order_relaxed);

        // 5. Fader volume (or Volume Automation) + pan
        float vol = node.linearVolume.load(std::memory_order_relaxed);
        if (isPlaying && !node.volumeAutomation.empty()) {
            vol = evaluateAutomationPoints(node.volumeAutomation, playheadSample, vol);
        }
        float pan = node.pan.load(std::memory_order_relaxed);
        if (isPlaying && !node.panAutomation.empty()) {
            pan = evaluateAutomationPoints(node.panAutomation, playheadSample, pan);
        }
        pan = std::clamp(pan, -1.0f, 1.0f);
        const float angle = (pan + 1.0f) * 0.25f * juce::MathConstants<float>::pi;
        const float panL = std::cos(angle) * juce::MathConstants<float>::sqrt2 * vol;
        const float panR = std::sin(angle) * juce::MathConstants<float>::sqrt2 * vol;
        node.buffer.applyGain(0, 0, n, panL);
        node.buffer.applyGain(1, 0, n, panR);

        // 6. Post-fader sends (with per-send PDC alignment)
        for (const auto& s : node.sends) {
            if (!s || s->preFader || s->targetReturnBusIndex < 0) continue;
            const float gain = s->linearGain.load(std::memory_order_relaxed);
            if (gain <= 0.0f) {
                s->pdcDelay.writeSilenceAndAdvance(n);
                continue;
            }
            auto& retBus = snapshot.nodes[static_cast<size_t>(s->targetReturnBusIndex)]->buffer;
            s->pdcDelay.writeAndReadDelayed(node.buffer, retBus, n, gain);
        }

        // 7. Atomic peak metering & clip latching
        const float pL = node.buffer.getMagnitude(0, 0, n);
        const float pR = node.buffer.getMagnitude(1, 0, n);
        node.peakL.store(pL, std::memory_order_relaxed);
        node.peakR.store(pR, std::memory_order_relaxed);
        if (pL > 1.0f) node.clippedL.store(true, std::memory_order_relaxed);
        if (pR > 1.0f) node.clippedR.store(true, std::memory_order_relaxed);

        // 8. PDC delay + Route to parent group or Master
        if (node.type != TrackType::Master) {
            const int destIdx = (node.parentGroupBusIndex >= 0 && node.type != TrackType::Return)
                                    ? node.parentGroupBusIndex
                                    : snapshot.masterBusIndex;
            if (destIdx >= 0 && destIdx < static_cast<int>(snapshot.nodes.size())) {
                auto& destBuf = snapshot.nodes[static_cast<size_t>(destIdx)]->buffer;
                node.mainPdcDelay.writeAndReadDelayed(node.buffer, destBuf, n, 1.0f);
            }
        }
    }

    // Copy Master to output with bit-exact linear summing, NaN/Inf sanitization, and +/-8.0f (+18 dBFS) emergency fuse
    output.clear(0, n);
    if (snapshot.masterBusIndex >= 0 && snapshot.masterBusIndex < static_cast<int>(snapshot.nodes.size())) {
        const auto& masterBuf = snapshot.nodes[static_cast<size_t>(snapshot.masterBusIndex)]->buffer;
        const int outCh = std::min(output.getNumChannels(), masterBuf.getNumChannels());
        for (int ch = 0; ch < outCh; ++ch) {
            const float* src = masterBuf.getReadPointer(ch);
            float* dst = output.getWritePointer(ch);
            for (int i = 0; i < n; ++i) {
                float s = src[i];
                if (!std::isfinite(s)) s = 0.0f;
                dst[i] = std::clamp(s, -8.0f, 8.0f);
            }
        }
    }
}

void AudioGraphBuilder::releaseAllActiveNotes(AudioGraphSnapshot& snapshot) noexcept {
    for (auto& node : snapshot.nodes) {
        if (node && node->type == TrackType::Midi) {
            node->fallbackSynth.allNotesOff();
            if (node->drumRack) {
                node->drumRack->allNotesOff();
            }
            node->activeScheduledNotes.fill(false);
        }
    }
}

void AudioGraphBuilder::renderTransportBlock(AudioGraphSnapshot& snapshot,
                                             TransportEngine& transport,
                                             juce::AudioBuffer<float>& output,
                                             int numSamples,
                                             const juce::MidiBuffer* liveMidi,
                                             const juce::AudioBuffer<float>* liveInput,
                                             bool metronomeEnabled,
                                             int timeSigNum,
                                             const LiveMidiRouting* liveMidiRouting) noexcept {
    if (numSamples <= 0) return;

    const bool playing = transport.isPlaying();
    const bool recording = transport.isRecording();
    snapshot.bpm = std::max(20.0, transport.getBpm());
    const uint64_t curFlushEpoch = transport.getAllNotesOffEpoch();
    bool needFlush = snapshot.pendingLoopFlush
                  || (curFlushEpoch != snapshot.lastAllNotesOffEpoch)
                  || (snapshot.wasPlaying && !playing);
    snapshot.lastAllNotesOffEpoch = curFlushEpoch;
    snapshot.wasPlaying = playing;
    snapshot.pendingLoopFlush = false;

    if (!playing) {
        if (numSamples <= snapshot.maxBlockSize) {
            renderBlock(snapshot, output, numSamples, transport.getPlayheadSample(), false,
                        liveMidi, liveInput, recording, liveMidiRouting, needFlush);
            return;
        }
        output.clear(0, numSamples);
        int offset = 0;
        int remaining = numSamples;
        while (remaining > 0) {
            const int chunk = std::min(remaining, snapshot.maxBlockSize);
            const juce::AudioBuffer<float>* chunkInPtr = liveInput;
            if (liveInput && liveInput->getNumChannels() > 0) {
                const int inCh = std::min(liveInput->getNumChannels(), snapshot.chunkInBuffer.getNumChannels());
                const int copyN = std::max(0, std::min(chunk, liveInput->getNumSamples() - offset));
                snapshot.chunkInBuffer.clear(0, chunk);
                if (copyN > 0) {
                    for (int ch = 0; ch < inCh; ++ch) {
                        snapshot.chunkInBuffer.copyFrom(ch, 0, *liveInput, ch, offset, copyN);
                    }
                }
                chunkInPtr = &snapshot.chunkInBuffer;
            }
            juce::AudioBuffer<float> chunkOut(snapshot.chunkOutBuffer.getArrayOfWritePointers(), 2, chunk);
            renderBlock(snapshot, chunkOut, chunk, transport.getPlayheadSample(), false,
                        (offset == 0) ? liveMidi : nullptr, chunkInPtr, recording,
                        (offset == 0) ? liveMidiRouting : nullptr, needFlush);
            needFlush = false;
            const int outCh = std::min(output.getNumChannels(), chunkOut.getNumChannels());
            for (int ch = 0; ch < outCh; ++ch) {
                output.copyFrom(ch, offset, chunkOut, ch, 0, chunk);
            }
            offset += chunk;
            remaining -= chunk;
        }
        return;
    }

    const double sr = std::max(8000.0, transport.getSampleRate());
    const double bpm = std::max(20.0, transport.getBpm());
    const double samplesPerBeat = (sr * 60.0) / bpm;
    const bool loopEnabled = transport.isLoopEnabled();
    const int64_t loopStart = static_cast<int64_t>(std::llround(transport.getLoopStartBeat() * samplesPerBeat));
    const int64_t loopEnd = static_cast<int64_t>(std::llround((transport.getLoopStartBeat() + transport.getLoopLengthBeats()) * samplesPerBeat));

    auto copySliceMidi = [](const juce::MidiBuffer* src, juce::MidiBuffer& dst, int offset, int chunk) {
        dst.clear();
        if (!src || src->isEmpty()) return;
        for (const auto meta : *src) {
            if (meta.samplePosition >= offset && meta.samplePosition < offset + chunk) {
                dst.addEvent(meta.getMessage(), meta.samplePosition - offset);
            }
        }
    };

    int offset = 0;
    int remaining = numSamples;
    while (remaining > 0) {
        const uint64_t preChunkSeekEpoch = transport.getSeekEpoch();
        const int64_t pos = transport.getPlayheadSample();

        int chunk = std::min(remaining, snapshot.maxBlockSize);
        bool hitsLoopEnd = false;
        if (loopEnabled && loopEnd > loopStart && pos < loopEnd && (pos + chunk) >= loopEnd) {
            chunk = static_cast<int>(loopEnd - pos);
            hitsLoopEnd = true;
        }
        if (chunk <= 0) break;

        const bool isSlice = (offset > 0 || chunk < numSamples);
        const juce::AudioBuffer<float>* chunkInPtr = liveInput;
        if (isSlice && liveInput && liveInput->getNumChannels() > 0) {
            const int inCh = std::min(liveInput->getNumChannels(), snapshot.chunkInBuffer.getNumChannels());
            snapshot.chunkInBuffer.clear(0, chunk);
            for (int ch = 0; ch < inCh; ++ch) {
                snapshot.chunkInBuffer.copyFrom(ch, 0, *liveInput, ch, offset, chunk);
            }
            chunkInPtr = &snapshot.chunkInBuffer;
        }

        const juce::MidiBuffer* chunkLiveMidi = liveMidi;
        LiveMidiRouting chunkRouting;
        const LiveMidiRouting* chunkRoutingPtr = liveMidiRouting;
        if (isSlice) {
            copySliceMidi(liveMidi, snapshot.chunkAllMidi, offset, chunk);
            chunkLiveMidi = &snapshot.chunkAllMidi;
            if (liveMidiRouting) {
                if (liveMidiRouting->allMidi) {
                    copySliceMidi(liveMidiRouting->allMidi, snapshot.chunkAllMidi, offset, chunk);
                    chunkRouting.allMidi = &snapshot.chunkAllMidi;
                }
                if (liveMidiRouting->qwertyMidi) {
                    copySliceMidi(liveMidiRouting->qwertyMidi, snapshot.chunkQwertyMidi, offset, chunk);
                    chunkRouting.qwertyMidi = &snapshot.chunkQwertyMidi;
                }
                if (liveMidiRouting->padMidi) {
                    copySliceMidi(liveMidiRouting->padMidi, snapshot.chunkPadMidi, offset, chunk);
                    chunkRouting.padMidi = &snapshot.chunkPadMidi;
                    chunkRouting.padTrackHash = liveMidiRouting->padTrackHash;
                }
                chunkRouting.numDeviceSlots = std::min(liveMidiRouting->numDeviceSlots, static_cast<int>(snapshot.chunkDeviceMidis.size()));
                for (int i = 0; i < chunkRouting.numDeviceSlots; ++i) {
                    copySliceMidi(liveMidiRouting->deviceSlots[static_cast<size_t>(i)].buffer,
                                  snapshot.chunkDeviceMidis[static_cast<size_t>(i)], offset, chunk);
                    chunkRouting.deviceSlots[static_cast<size_t>(i)] = {
                        liveMidiRouting->deviceSlots[static_cast<size_t>(i)].deviceHash,
                        &snapshot.chunkDeviceMidis[static_cast<size_t>(i)]
                    };
                }
                chunkRoutingPtr = &chunkRouting;
            }
        }

        juce::AudioBuffer<float> chunkOut(snapshot.chunkOutBuffer.getArrayOfWritePointers(), 2, chunk);
        renderBlock(snapshot, chunkOut, chunk, pos, true, chunkLiveMidi, chunkInPtr, recording, chunkRoutingPtr, needFlush);
        needFlush = false;

        // Sample-accurate audible metronome click
        if (metronomeEnabled && sr > 0.0) {
            const auto metro = transport.getMetronomeSettings();
            const int sigNum = std::max(1, timeSigNum);
            const int clickLen = static_cast<int>(sr * 0.025);
            for (int i = 0; i < chunk; ++i) {
                const int64_t samplePos = pos + i;
                const double beatPos = static_cast<double>(samplePos) / samplesPerBeat;
                const int64_t beatIdx = static_cast<int64_t>(std::floor(beatPos));
                const int64_t beatStartSample = static_cast<int64_t>(std::llround(static_cast<double>(beatIdx) * samplesPerBeat));
                const int64_t offsetInBeat = samplePos - beatStartSample;
                if (offsetInBeat >= 0 && offsetInBeat < clickLen) {
                    const bool isDownbeat = metro.accentDownbeat && ((beatIdx % sigNum) == 0);
                    float freq = isDownbeat ? 1280.0f : 840.0f;
                    float decayDenom = 0.28f;
                    if (metro.tone == MetronomeTone::Woodblock) {
                        freq = isDownbeat ? 980.0f : 720.0f;
                        decayDenom = 0.16f;
                    } else if (metro.tone == MetronomeTone::SoftClick) {
                        freq = isDownbeat ? 760.0f : 560.0f;
                        decayDenom = 0.22f;
                    }
                    const float env = std::exp(-static_cast<float>(offsetInBeat) / (static_cast<float>(clickLen) * decayDenom));
                    const float click = std::sin(2.0f * juce::MathConstants<float>::pi * freq * static_cast<float>(offsetInBeat) / static_cast<float>(sr))
                                        * env * (isDownbeat ? 0.35f : 0.22f) * std::clamp(metro.volume, 0.0f, 1.5f);
                    chunkOut.addSample(0, i, click);
                    chunkOut.addSample(1, i, click);
                }
            }
        }

        const int outCh = std::min(output.getNumChannels(), chunkOut.getNumChannels());
        for (int ch = 0; ch < outCh; ++ch) {
            output.copyFrom(ch, offset, chunkOut, ch, 0, chunk);
        }

        if (transport.getSeekEpoch() == preChunkSeekEpoch) {
            transport.advancePlayhead(chunk);
        }
        if (hitsLoopEnd) {
            releaseAllActiveNotes(snapshot);
            if (remaining > chunk) {
                needFlush = true;
            } else {
                snapshot.pendingLoopFlush = true;
            }
        }
        offset += chunk;
        remaining -= chunk;
    }
}

} // namespace angeldaw
