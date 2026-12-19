#include "ProjectModel.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <unordered_set>

namespace angeldaw {

namespace {
std::atomic<uint64_t> gNextId{1};
}

ProjectModel::ProjectModel() {
    master.id = "master";
    master.name = "Master";
    master.type = TrackType::Master;
    master.colorHex = "#4B525E";
    master.heightPx = 54;
}

std::string ProjectModel::generateId(const std::string& prefix) {
    return prefix + "_" + std::to_string(gNextId.fetch_add(1, std::memory_order_relaxed));
}

TrackModel* ProjectModel::findTrackById(const std::string& trackId) {
    for (auto& t : tracks) {
        if (t.id == trackId) return &t;
    }
    for (auto& r : returns) {
        if (r.id == trackId) return &r;
    }
    if (master.id == trackId) return &master;
    return nullptr;
}

const TrackModel* ProjectModel::findTrackById(const std::string& trackId) const {
    for (const auto& t : tracks) {
        if (t.id == trackId) return &t;
    }
    for (const auto& r : returns) {
        if (r.id == trackId) return &r;
    }
    if (master.id == trackId) return &master;
    return nullptr;
}

int ProjectModel::getTrackNestingDepth(const std::string& trackId) const {
    int depth = 0;
    std::string cur = trackId;
    std::unordered_set<std::string> visited;
    while (!cur.empty()) {
        if (!visited.insert(cur).second) break;
        const auto* t = findTrackById(cur);
        if (!t || t->parentGroupId.empty()) break;
        ++depth;
        cur = t->parentGroupId;
    }
    return depth;
}

bool ProjectModel::isTrackOrAncestorFolded(const std::string& trackId) const {
    const auto* t = findTrackById(trackId);
    if (!t) return false;
    std::string cur = t->parentGroupId;
    std::unordered_set<std::string> visited;
    while (!cur.empty()) {
        if (!visited.insert(cur).second) break;
        const auto* parent = findTrackById(cur);
        if (!parent) break;
        if (parent->folded) return true;
        cur = parent->parentGroupId;
    }
    return false;
}

AudioClip* ProjectModel::findAudioClipById(const std::string& clipId, TrackModel** outTrack) {
    for (auto& t : tracks) {
        for (auto& c : t.audioClips) {
            if (c.id == clipId) {
                if (outTrack) *outTrack = &t;
                return &c;
            }
        }
    }
    return nullptr;
}

MidiClip* ProjectModel::findMidiClipById(const std::string& clipId, TrackModel** outTrack) {
    for (auto& t : tracks) {
        for (auto& c : t.midiClips) {
            if (c.id == clipId) {
                if (outTrack) *outTrack = &t;
                return &c;
            }
        }
    }
    return nullptr;
}

TrackModel& ProjectModel::addTrack(TrackType type, const std::string& name, const std::string& colorHex) {
    TrackModel t;
    t.id = generateId("trk");
    t.name = name;
    t.type = type;
    t.colorHex = colorHex;
    t.heightPx = (type == TrackType::Group) ? 44 : 76;
    for (const auto& ret : returns) {
        t.sends.push_back({ ret.id, -60.0f, false });
    }
    tracks.push_back(std::move(t));
    return tracks.back();
}

TrackModel& ProjectModel::addReturnTrack(const std::string& name, const std::string& colorHex) {
    TrackModel ret;
    ret.id = generateId("ret");
    ret.name = name;
    ret.type = TrackType::Return;
    ret.colorHex = colorHex;
    ret.heightPx = 54;
    returns.push_back(std::move(ret));
    const std::string newRetId = returns.back().id;
    for (auto& t : tracks) {
        t.sends.push_back({ newRetId, -60.0f, false });
    }
    return returns.back();
}

TrackModel& ProjectModel::addDrumRackTrack(const std::string& name, const std::string& colorHex) {
    auto& t = addTrack(TrackType::Midi, name, colorHex);
    t.scaleAwarenessEnabled = false;
    t.drumRack = DrumRackModel::createDefault8SlotKit();
    MidiClip mc;
    mc.id = generateId("mclip");
    mc.sourceId = "src_" + mc.id;
    mc.name = t.name + " Pattern";
    mc.startBeat = 0.0;
    mc.lengthBeats = 16.0;
    mc.scaleAdherenceEnabled = false;
    mc.colorHex = t.colorHex;
    t.midiClips.push_back(std::move(mc));
    return t;
}

bool ProjectModel::enableDrumRackOnTrack(const std::string& trackId, bool enable) {
    auto* t = findTrackById(trackId);
    if (!t || t->type != TrackType::Midi) return false;
    if (enable) {
        if (!t->drumRack.enabled) {
            t->drumRack = DrumRackModel::createDefault8SlotKit();
            t->scaleAwarenessEnabled = false;
            if (t->midiClips.empty()) {
                MidiClip mc;
                mc.id = generateId("mclip");
                mc.sourceId = "src_" + mc.id;
                mc.name = t->name + " Pattern";
                mc.startBeat = 0.0;
                mc.lengthBeats = 16.0;
                mc.scaleAdherenceEnabled = false;
                mc.colorHex = t->colorHex;
                t->midiClips.push_back(std::move(mc));
            }
        }
    } else {
        t->drumRack.enabled = false;
    }
    return true;
}

std::vector<std::string> ProjectModel::deleteTrackAndChildren(const std::string& trackId) {
    std::vector<std::string> removedSlotIds;
    const auto* target = findTrackById(trackId);
    if (!target || target->type == TrackType::Master) return removedSlotIds;

    std::unordered_set<std::string> toDelete;
    toDelete.insert(trackId);
    if (target->type == TrackType::Group) {
        bool added = true;
        while (added) {
            added = false;
            for (const auto& t : tracks) {
                if (!t.parentGroupId.empty() && toDelete.count(t.parentGroupId) > 0 && toDelete.count(t.id) == 0) {
                    toDelete.insert(t.id);
                    added = true;
                }
            }
        }
    }

    auto collectSlots = [&](const TrackModel& t) {
        for (const auto& s : t.pluginSlots) removedSlotIds.push_back(s.slotId);
        for (const auto& ds : t.drumRack.slots) {
            if (!ds.instrumentSlotId.empty()) removedSlotIds.push_back(ds.instrumentSlotId);
            for (const auto& fs : ds.fxSlots) removedSlotIds.push_back(fs.slotId);
        }
        for (const auto& rs : t.drumRack.rackFxSlots) removedSlotIds.push_back(rs.slotId);
    };

    for (const auto& t : tracks) {
        if (toDelete.count(t.id) > 0) collectSlots(t);
    }
    for (const auto& r : returns) {
        if (toDelete.count(r.id) > 0) collectSlots(r);
    }

    tracks.erase(
        std::remove_if(tracks.begin(), tracks.end(), [&](const TrackModel& t) { return toDelete.count(t.id) > 0; }),
        tracks.end());
    returns.erase(
        std::remove_if(returns.begin(), returns.end(), [&](const TrackModel& r) { return toDelete.count(r.id) > 0; }),
        returns.end());
    return removedSlotIds;
}

std::string ProjectModel::groupTracks(const std::vector<std::string>& trackIds, const std::string& groupName) {
    if (trackIds.empty()) return {};

    // Determine common parent group if all share the same parent
    std::string commonParent;
    if (const auto* first = findTrackById(trackIds.front())) {
        commonParent = first->parentGroupId;
    }
    for (const auto& id : trackIds) {
        const auto* t = findTrackById(id);
        if (!t || t->parentGroupId != commonParent) {
            commonParent.clear();
            break;
        }
    }

    TrackModel grp;
    grp.id = generateId("grp");
    grp.name = groupName;
    grp.type = TrackType::Group;
    grp.colorHex = "#6C7288";
    grp.heightPx = 44;
    grp.parentGroupId = commonParent;
    for (const auto& ret : returns) {
        grp.sends.push_back({ ret.id, -60.0f, false });
    }
    const std::string grpId = grp.id;

    // Insert group right before the first selected track
    size_t insertIdx = tracks.size();
    for (size_t i = 0; i < tracks.size(); ++i) {
        if (std::find(trackIds.begin(), trackIds.end(), tracks[i].id) != trackIds.end()) {
            insertIdx = i;
            break;
        }
    }
    tracks.insert(tracks.begin() + static_cast<ptrdiff_t>(insertIdx), std::move(grp));

    for (auto& t : tracks) {
        if (std::find(trackIds.begin(), trackIds.end(), t.id) != trackIds.end()) {
            t.parentGroupId = grpId;
        }
    }

    return grpId;
}

bool ProjectModel::moveTrack(const std::string& trackId,
                             const std::string& targetTrackId,
                             bool dropIntoGroup,
                             bool insertAfter) {
    if (trackId.empty() || targetTrackId.empty() || trackId == targetTrackId) return false;

    auto isDescendantOf = [&](const std::string& candidateId, const std::string& ancestorId) -> bool {
        std::string cur = candidateId;
        int guard = 0;
        while (!cur.empty() && guard++ < 16) {
            if (cur == ancestorId) return true;
            const auto* t = findTrackById(cur);
            if (!t) break;
            cur = t->parentGroupId;
        }
        return false;
    };

    // Prevent dropping a group into itself or its own descendants
    if (isDescendantOf(targetTrackId, trackId)) return false;

    const TrackModel* srcPtr = findTrackById(trackId);
    const TrackModel* tgtPtr = findTrackById(targetTrackId);
    if (!srcPtr || !tgtPtr) return false;
    if (srcPtr->type == TrackType::Return || srcPtr->type == TrackType::Master) return false;
    if (tgtPtr->type == TrackType::Return || tgtPtr->type == TrackType::Master) return false;

    // Extract moved track + all its descendants in relative order
    std::vector<TrackModel> movedSubtree;
    std::vector<TrackModel> remaining;
    remaining.reserve(tracks.size());
    for (auto& t : tracks) {
        if (t.id == trackId || isDescendantOf(t.id, trackId)) {
            movedSubtree.push_back(std::move(t));
        } else {
            remaining.push_back(std::move(t));
        }
    }
    if (movedSubtree.empty()) return false;

    // Locate target in remaining
    size_t targetIdx = remaining.size();
    for (size_t i = 0; i < remaining.size(); ++i) {
        if (remaining[i].id == targetTrackId) {
            targetIdx = i;
            break;
        }
    }
    if (targetIdx >= remaining.size()) {
        // Restore on unexpected failure
        for (auto& m : movedSubtree) remaining.push_back(std::move(m));
        tracks = std::move(remaining);
        return false;
    }

    auto& tgt = remaining[targetIdx];
    auto& movedRoot = movedSubtree.front();
    size_t insertPos = targetIdx;

    if (dropIntoGroup && tgt.type == TrackType::Group) {
        movedRoot.parentGroupId = tgt.id;
        tgt.folded = false;
        insertPos = targetIdx + 1;
        // Append after existing descendants of target group
        while (insertPos < remaining.size()) {
            // Check if remaining[insertPos] is a descendant of tgt.id
            bool isDesc = false;
            std::string cur = remaining[insertPos].parentGroupId;
            int guard = 0;
            while (!cur.empty() && guard++ < 16) {
                if (cur == tgt.id) { isDesc = true; break; }
                const TrackModel* p = nullptr;
                for (const auto& r : remaining) {
                    if (r.id == cur) { p = &r; break; }
                }
                if (!p) break;
                cur = p->parentGroupId;
            }
            if (!isDesc) break;
            ++insertPos;
        }
    } else if (!insertAfter) {
        movedRoot.parentGroupId = tgt.parentGroupId;
        insertPos = targetIdx;
    } else {
        if (tgt.type == TrackType::Group && tgt.folded) {
            // Skip past all folded descendants and place as sibling after the group
            movedRoot.parentGroupId = tgt.parentGroupId;
            insertPos = targetIdx + 1;
            while (insertPos < remaining.size()) {
                bool isDesc = false;
                std::string cur = remaining[insertPos].parentGroupId;
                int guard = 0;
                while (!cur.empty() && guard++ < 16) {
                    if (cur == tgt.id) { isDesc = true; break; }
                    const TrackModel* p = nullptr;
                    for (const auto& r : remaining) {
                        if (r.id == cur) { p = &r; break; }
                    }
                    if (!p) break;
                    cur = p->parentGroupId;
                }
                if (!isDesc) break;
                ++insertPos;
            }
        } else if (tgt.type == TrackType::Group) {
            // Inserting directly below an unfolded group places it as first child of that group
            movedRoot.parentGroupId = tgt.id;
            insertPos = targetIdx + 1;
        } else {
            movedRoot.parentGroupId = tgt.parentGroupId;
            insertPos = targetIdx + 1;
        }
    }

    remaining.insert(remaining.begin() + static_cast<ptrdiff_t>(insertPos),
                     std::make_move_iterator(movedSubtree.begin()),
                     std::make_move_iterator(movedSubtree.end()));
    tracks = std::move(remaining);
    return true;
}

void ProjectModel::ungroupTrack(const std::string& groupId, std::vector<std::string>* outRemovedSlotIds) {
    std::string grandParent;
    if (const auto* grp = findTrackById(groupId)) {
        if (grp->type != TrackType::Group) return;
        grandParent = grp->parentGroupId;
        if (outRemovedSlotIds) {
            for (const auto& s : grp->pluginSlots) {
                outRemovedSlotIds->push_back(s.slotId);
            }
        }
    } else {
        return;
    }

    for (auto& t : tracks) {
        if (t.parentGroupId == groupId) {
            t.parentGroupId = grandParent;
        }
    }
    tracks.erase(
        std::remove_if(tracks.begin(), tracks.end(),
                       [&](const TrackModel& t) { return t.id == groupId; }),
        tracks.end());
}

void ProjectModel::setTrackScaleAwareness(const std::string& trackId, bool enabled) {
    auto* t = findTrackById(trackId);
    if (!t) return;
    t->scaleAwarenessEnabled = enabled;
    for (auto& clip : t->audioClips) {
        clip.scaleAdherenceEnabled = enabled;
    }
    for (auto& clip : t->midiClips) {
        clip.scaleAdherenceEnabled = enabled;
    }
}

void ProjectModel::applyClipEdit(const std::vector<std::string>& clipIds, const ClipEditPatch& patch, EditScope scope) {
    std::unordered_set<std::string> targetClipIds(clipIds.begin(), clipIds.end());
    std::unordered_set<std::string> targetSourceIds;

    if (scope == EditScope::AllClipsUsingSource) {
        for (const auto& cid : clipIds) {
            if (const auto* ac = findAudioClipById(cid)) {
                if (!ac->sourceId.empty()) targetSourceIds.insert(ac->sourceId);
            } else if (const auto* mc = findMidiClipById(cid)) {
                if (!mc->sourceId.empty()) targetSourceIds.insert(mc->sourceId);
            }
        }
    }

    auto matchesAudio = [&](const AudioClip& c) {
        if (targetClipIds.count(c.id)) return true;
        if (scope == EditScope::AllClipsUsingSource && !c.sourceId.empty() && targetSourceIds.count(c.sourceId)) {
            return true;
        }
        return false;
    };

    auto matchesMidi = [&](const MidiClip& c) {
        if (targetClipIds.count(c.id)) return true;
        if (scope == EditScope::AllClipsUsingSource && !c.sourceId.empty() && targetSourceIds.count(c.sourceId)) {
            return true;
        }
        return false;
    };

    for (auto& t : tracks) {
        for (auto& c : t.audioClips) {
            if (!matchesAudio(c)) continue;
            if (patch.setWarped) c.warped = patch.warped;
            if (patch.setWarpMode) c.warpMode = patch.warpMode;
            if (patch.setScaleAdherence) c.scaleAdherenceEnabled = patch.scaleAdherenceEnabled;
            if (patch.setDetectedKey) {
                c.detectedKey = patch.detectedKey;
                c.hasSourceKeyOverride = false;
                if (c.scaleAdherenceEnabled) {
                    c.pitchSemitones = ScaleEngine::shortestSemitoneDelta(
                        c.getEffectiveSourceKey().root, projectKey.root);
                }
            }
            if (patch.setSourceKeyOverride) {
                c.hasSourceKeyOverride = patch.hasSourceKeyOverride;
                c.sourceKeyOverride = patch.sourceKeyOverride;
                if (c.scaleAdherenceEnabled) {
                    c.pitchSemitones = ScaleEngine::shortestSemitoneDelta(
                        c.getEffectiveSourceKey().root, projectKey.root);
                }
            }
            if (patch.setPitchSemitones) c.pitchSemitones = patch.pitchSemitones;
            if (patch.setGainDb) c.gainDb = patch.gainDb;
            if (patch.setDetectedBpm) c.detectedBpm = std::clamp(patch.detectedBpm, 20.0, 400.0);
            if (patch.setSourceBpm) c.sourceBpm = std::clamp(patch.sourceBpm, 20.0, 400.0);
            if (patch.setSegments) c.segments = patch.segments;
            if (patch.setWarpMarkers) c.warpMarkers = patch.warpMarkers;
            if (patch.setLengthBeats) c.lengthBeats = std::max(0.25, patch.lengthBeats);
        }
        for (auto& c : t.midiClips) {
            if (!matchesMidi(c)) continue;
            if (patch.setScaleAdherence) c.scaleAdherenceEnabled = patch.scaleAdherenceEnabled;
            if (patch.setSourceKeyOverride) c.sourceKey = patch.sourceKeyOverride;
            if (patch.setPitchSemitones) {
                for (auto& n : c.notes) {
                    n.pitch = std::clamp(n.pitch + patch.pitchSemitones, 0, 127);
                }
            }
        }
    }
}

std::string KeyChangeScopeSummary::formatDisplayText() const {
    auto joinNames = [](const std::vector<std::string>& names) -> std::string {
        if (names.empty()) return "none";
        std::string out;
        const size_t limit = std::min<size_t>(names.size(), 4);
        for (size_t i = 0; i < limit; ++i) {
            if (i > 0) out += ", ";
            out += names[i];
        }
        if (names.size() > limit) {
            out += " +" + std::to_string(names.size() - limit) + " more";
        }
        return out;
    };
    return "Will shift (" + std::to_string(shiftingClips) + " clips): " + joinNames(shiftingTrackNames)
        + "\nUntouched (" + std::to_string(untouchedClips) + " clips): " + joinNames(untouchedTrackNames);
}

KeyChangeScopeSummary ProjectModel::summarizeKeyChangeScope() const {
    KeyChangeScopeSummary summary;
    for (const auto& t : tracks) {
        int trkShift = 0;
        int trkKeep = 0;
        for (const auto& ac : t.audioClips) {
            if (t.scaleAwarenessEnabled && ac.scaleAdherenceEnabled) ++trkShift;
            else ++trkKeep;
        }
        for (const auto& mc : t.midiClips) {
            if (t.scaleAwarenessEnabled && mc.scaleAdherenceEnabled) ++trkShift;
            else ++trkKeep;
        }
        if (trkShift > 0) {
            summary.shiftingClips += trkShift;
            summary.shiftingTrackNames.push_back(t.name);
        }
        if (trkKeep > 0) {
            summary.untouchedClips += trkKeep;
            summary.untouchedTrackNames.push_back(t.name);
        }
    }
    return summary;
}

void ProjectModel::setProjectKey(const KeySignature& newKey, bool transposeScaleAwareClips) {
    const KeySignature oldKey = projectKey;
    projectKey = newKey;
    if (!transposeScaleAwareClips) {
        return;
    }

    const int delta = ScaleEngine::shortestSemitoneDelta(oldKey.root, newKey.root);
    for (auto& t : tracks) {
        if (!t.scaleAwarenessEnabled) continue;

        for (auto& ac : t.audioClips) {
            if (!ac.scaleAdherenceEnabled) continue;
            if (ac.tuning.enabled && !ac.tuning.blobs.empty()) {
                for (auto& blob : ac.tuning.blobs) {
                    const int baseInt = static_cast<int>(std::round(blob.editedMidiPitch));
                    const float frac = blob.editedMidiPitch - static_cast<float>(baseInt);
                    const int transposed = ScaleEngine::transposeMidiNote(baseInt, oldKey, newKey, true);
                    blob.editedMidiPitch = static_cast<float>(transposed) + frac;
                }
                ac.tuning.analyzedKeyRootMidi = static_cast<int>(newKey.root);
                ac.tuning.analyzedScaleType = static_cast<int>(newKey.scale);
            } else {
                ac.pitchSemitones = ScaleEngine::shortestSemitoneDelta(
                    ac.getEffectiveSourceKey().root, newKey.root);
            }
        }

        for (auto& mc : t.midiClips) {
            if (!mc.scaleAdherenceEnabled) continue;
            for (auto& note : mc.notes) {
                if (delta != 0 || oldKey.scale != newKey.scale) {
                    note.pitch = ScaleEngine::transposeMidiNote(note.pitch, oldKey, newKey, true);
                }
            }
            mc.sourceKey = newKey;
        }
    }
}

void ProjectModel::executeCommand(std::unique_ptr<ProjectCommand> cmd) {
    if (!cmd) return;
    cmd->execute(*this);
    undoStack_.push_back(std::move(cmd));
    redoStack_.clear();
}

void ProjectModel::undo() {
    if (undoStack_.empty()) return;
    auto cmd = std::move(undoStack_.back());
    undoStack_.pop_back();
    cmd->undo(*this);
    redoStack_.push_back(std::move(cmd));
}

void ProjectModel::redo() {
    if (redoStack_.empty()) return;
    auto cmd = std::move(redoStack_.back());
    redoStack_.pop_back();
    cmd->execute(*this);
    undoStack_.push_back(std::move(cmd));
}

void ProjectModel::clearHistory() {
    undoStack_.clear();
    redoStack_.clear();
}

void ProjectModel::insertSilence(double startBeat, double lengthBeats) {
    if (lengthBeats <= 1e-6) return;
    startBeat = std::max(0.0, startBeat);

    auto shiftAutomation = [&](std::vector<AutomationPoint>& pts) {
        for (auto& pt : pts) {
            if (pt.beat >= startBeat - 1e-6) pt.beat += lengthBeats;
        }
    };

    for (auto& t : tracks) {
        std::vector<AudioClip> extraAudio;
        for (auto& ac : t.audioClips) {
            if (ac.startBeat >= startBeat - 1e-6) {
                ac.startBeat += lengthBeats;
            } else if (ac.startBeat + ac.lengthBeats > startBeat + 1e-6) {
                AudioClip right = ac;
                right.id = generateId("aclip");
                const double splitOffset = startBeat - ac.startBeat;
                right.startBeat = startBeat + lengthBeats;
                right.lengthBeats = ac.lengthBeats - splitOffset;
                right.offsetBeats += splitOffset;
                ac.lengthBeats = splitOffset;
                extraAudio.push_back(std::move(right));
            }
        }
        t.audioClips.insert(t.audioClips.end(), std::make_move_iterator(extraAudio.begin()), std::make_move_iterator(extraAudio.end()));

        std::vector<MidiClip> extraMidi;
        for (auto& mc : t.midiClips) {
            if (mc.startBeat >= startBeat - 1e-6) {
                mc.startBeat += lengthBeats;
            } else if (mc.startBeat + mc.lengthBeats > startBeat + 1e-6) {
                const double splitOffset = startBeat - mc.startBeat;
                MidiClip right = mc;
                right.id = generateId("mclip");
                right.startBeat = startBeat + lengthBeats;
                right.lengthBeats = mc.lengthBeats - splitOffset;
                right.notes.clear();
                for (const auto& n : mc.notes) {
                    if (n.startBeat >= splitOffset) {
                        MidiNote rn = n;
                        rn.id = generateId("n");
                        rn.startBeat -= splitOffset;
                        right.notes.push_back(std::move(rn));
                    }
                }
                mc.notes.erase(
                    std::remove_if(mc.notes.begin(), mc.notes.end(),
                                   [&](const MidiNote& n) { return n.startBeat >= splitOffset; }),
                    mc.notes.end());
                mc.lengthBeats = splitOffset;
                extraMidi.push_back(std::move(right));
            }
        }
        t.midiClips.insert(t.midiClips.end(), std::make_move_iterator(extraMidi.begin()), std::make_move_iterator(extraMidi.end()));

        shiftAutomation(t.volumeAutomation);
        shiftAutomation(t.panAutomation);
    }

    for (auto& loc : locators) {
        if (loc.beat >= startBeat - 1e-6) {
            loc.beat += lengthBeats;
        }
    }
}

void ProjectModel::deleteTimeRange(double startBeat, double lengthBeats) {
    if (lengthBeats <= 1e-6) return;
    startBeat = std::max(0.0, startBeat);
    const double endBeat = startBeat + lengthBeats;

    auto processAutomation = [&](std::vector<AutomationPoint>& pts) {
        pts.erase(
            std::remove_if(pts.begin(), pts.end(), [&](const AutomationPoint& pt) {
                return pt.beat >= startBeat - 1e-6 && pt.beat < endBeat - 1e-6;
            }),
            pts.end());
        for (auto& pt : pts) {
            if (pt.beat >= endBeat - 1e-6) pt.beat = std::max(0.0, pt.beat - lengthBeats);
        }
    };

    for (auto& t : tracks) {
        std::vector<AudioClip> updatedAudio;
        for (auto& ac : t.audioClips) {
            const double cEnd = ac.startBeat + ac.lengthBeats;
            if (cEnd <= startBeat + 1e-6) {
                updatedAudio.push_back(ac);
            } else if (ac.startBeat >= endBeat - 1e-6) {
                ac.startBeat = std::max(0.0, ac.startBeat - lengthBeats);
                updatedAudio.push_back(ac);
            } else if (ac.startBeat < startBeat && cEnd > endBeat) {
                AudioClip right = ac;
                right.id = generateId("aclip");
                const double cutFromOrig = endBeat - ac.startBeat;
                right.startBeat = startBeat;
                right.lengthBeats = cEnd - endBeat;
                right.offsetBeats += cutFromOrig;
                ac.lengthBeats = startBeat - ac.startBeat;
                updatedAudio.push_back(ac);
                updatedAudio.push_back(std::move(right));
            } else if (ac.startBeat < startBeat) {
                ac.lengthBeats = std::max(0.0625, startBeat - ac.startBeat);
                updatedAudio.push_back(ac);
            } else if (cEnd > endBeat) {
                const double trimLeft = endBeat - ac.startBeat;
                ac.offsetBeats += trimLeft;
                ac.lengthBeats = std::max(0.0625, cEnd - endBeat);
                ac.startBeat = startBeat;
                updatedAudio.push_back(ac);
            }
        }
        t.audioClips = std::move(updatedAudio);

        std::vector<MidiClip> updatedMidi;
        for (auto& mc : t.midiClips) {
            const double cEnd = mc.startBeat + mc.lengthBeats;
            if (cEnd <= startBeat + 1e-6) {
                updatedMidi.push_back(mc);
            } else if (mc.startBeat >= endBeat - 1e-6) {
                mc.startBeat = std::max(0.0, mc.startBeat - lengthBeats);
                updatedMidi.push_back(mc);
            } else if (mc.startBeat < startBeat && cEnd > endBeat) {
                MidiClip right = mc;
                right.id = generateId("mclip");
                const double cutStart = startBeat - mc.startBeat;
                const double cutEnd = endBeat - mc.startBeat;
                right.startBeat = startBeat;
                right.lengthBeats = cEnd - endBeat;
                right.notes.clear();
                for (const auto& n : mc.notes) {
                    if (n.startBeat >= cutEnd) {
                        MidiNote rn = n;
                        rn.id = generateId("n");
                        rn.startBeat -= cutEnd;
                        right.notes.push_back(std::move(rn));
                    }
                }
                mc.notes.erase(
                    std::remove_if(mc.notes.begin(), mc.notes.end(),
                                   [&](const MidiNote& n) { return n.startBeat >= cutStart; }),
                    mc.notes.end());
                mc.lengthBeats = cutStart;
                updatedMidi.push_back(mc);
                updatedMidi.push_back(std::move(right));
            } else if (mc.startBeat < startBeat) {
                const double cutStart = startBeat - mc.startBeat;
                mc.notes.erase(
                    std::remove_if(mc.notes.begin(), mc.notes.end(),
                                   [&](const MidiNote& n) { return n.startBeat >= cutStart; }),
                    mc.notes.end());
                mc.lengthBeats = std::max(0.0625, cutStart);
                updatedMidi.push_back(mc);
            } else if (cEnd > endBeat) {
                const double trimLeft = endBeat - mc.startBeat;
                mc.notes.erase(
                    std::remove_if(mc.notes.begin(), mc.notes.end(),
                                   [&](const MidiNote& n) { return n.startBeat < trimLeft; }),
                    mc.notes.end());
                for (auto& n : mc.notes) n.startBeat -= trimLeft;
                mc.lengthBeats = std::max(0.0625, cEnd - endBeat);
                mc.startBeat = startBeat;
                updatedMidi.push_back(mc);
            }
        }
        t.midiClips = std::move(updatedMidi);

        processAutomation(t.volumeAutomation);
        processAutomation(t.panAutomation);
    }

    locators.erase(
        std::remove_if(locators.begin(), locators.end(), [&](const ArrangementLocator& loc) {
            return loc.beat >= startBeat - 1e-6 && loc.beat < endBeat - 1e-6;
        }),
        locators.end());
    for (auto& loc : locators) {
        if (loc.beat >= endBeat - 1e-6) loc.beat = std::max(0.0, loc.beat - lengthBeats);
    }
}

void ProjectModel::duplicateTimeRange(double startBeat, double lengthBeats) {
    if (lengthBeats <= 1e-6) return;
    startBeat = std::max(0.0, startBeat);
    const double endBeat = startBeat + lengthBeats;

    insertSilence(endBeat, lengthBeats);

    for (auto& t : tracks) {
        std::vector<AudioClip> dupAudio;
        for (const auto& ac : t.audioClips) {
            const double cEnd = ac.startBeat + ac.lengthBeats;
            const double ovStart = std::max(startBeat, ac.startBeat);
            const double ovEnd = std::min(endBeat, cEnd);
            if (ovEnd <= ovStart + 1e-6) continue;
            AudioClip copy = ac;
            copy.id = generateId("aclip");
            copy.startBeat = ovStart + lengthBeats;
            copy.lengthBeats = ovEnd - ovStart;
            copy.offsetBeats += (ovStart - ac.startBeat);
            dupAudio.push_back(std::move(copy));
        }
        t.audioClips.insert(t.audioClips.end(), std::make_move_iterator(dupAudio.begin()), std::make_move_iterator(dupAudio.end()));

        std::vector<MidiClip> dupMidi;
        for (const auto& mc : t.midiClips) {
            const double cEnd = mc.startBeat + mc.lengthBeats;
            const double ovStart = std::max(startBeat, mc.startBeat);
            const double ovEnd = std::min(endBeat, cEnd);
            if (ovEnd <= ovStart + 1e-6) continue;
            MidiClip copy = mc;
            copy.id = generateId("mclip");
            copy.startBeat = ovStart + lengthBeats;
            copy.lengthBeats = ovEnd - ovStart;
            copy.notes.clear();
            const double relStart = ovStart - mc.startBeat;
            const double relEnd = ovEnd - mc.startBeat;
            for (const auto& n : mc.notes) {
                if (n.startBeat >= relStart - 1e-6 && n.startBeat < relEnd - 1e-6) {
                    MidiNote cn = n;
                    cn.id = generateId("n");
                    cn.startBeat -= relStart;
                    cn.lengthBeats = std::min(cn.lengthBeats, copy.lengthBeats - cn.startBeat);
                    copy.notes.push_back(std::move(cn));
                }
            }
            dupMidi.push_back(std::move(copy));
        }
        t.midiClips.insert(t.midiClips.end(), std::make_move_iterator(dupMidi.begin()), std::make_move_iterator(dupMidi.end()));
    }
}

void ProjectModel::attachDefaultNativeMasterAndReturns(ProjectModel& p) {
    auto hasPlugin = [](const TrackModel& t, const std::string& pluginId) {
        for (const auto& s : t.pluginSlots) {
            if (s.pluginId == pluginId) return true;
        }
        return false;
    };

    if (!hasPlugin(p.master, "angeldaw.true_peak_limiter")) {
        PluginSlotModel lim;
        lim.slotId = generateId("plg");
        lim.pluginId = "angeldaw.true_peak_limiter";
        lim.pluginName = "True Peak Limiter";
        lim.formatName = "Native";
        p.master.pluginSlots.push_back(std::move(lim));
    }

    if (p.returns.empty()) {
        p.addReturnTrack("A Reverb", "#8C7853");
    }
    if (p.returns.size() < 2) {
        p.addReturnTrack("B Delay", "#8C7853");
    }

    if (!hasPlugin(p.returns[0], "angeldaw.multi_reverb")) {
        PluginSlotModel rev;
        rev.slotId = generateId("plg");
        rev.pluginId = "angeldaw.multi_reverb";
        rev.pluginName = "Multi Reverb";
        rev.formatName = "Native";
        p.returns[0].pluginSlots.push_back(std::move(rev));
    }

    if (!hasPlugin(p.returns[1], "angeldaw.multi_delay")) {
        PluginSlotModel del;
        del.slotId = generateId("plg");
        del.pluginId = "angeldaw.multi_delay";
        del.pluginName = "Multi Delay";
        del.formatName = "Native";
        p.returns[1].pluginSlots.push_back(std::move(del));
    }
}

ProjectModel ProjectModel::createBlankProject() {
    ProjectModel p;
    p.projectName = "Untitled";
    p.bpm = 140.0;
    p.timeSigNumerator = 4;
    p.timeSigDenominator = 4;
    p.projectKey = { PitchClass::C, ScaleType::NaturalMinor };
    p.loopStartBeat = 0.0;
    p.loopLengthBeats = 16.0;
    p.loopEnabled = true;

    attachDefaultNativeMasterAndReturns(p);
    p.addTrack(TrackType::Midi, "MIDI 1", "#4E827F");
    p.addTrack(TrackType::Audio, "Audio 1", "#B57845");
    return p;
}

ProjectModel ProjectModel::createDefaultDemoProject() {
    ProjectModel p;
    p.projectName = "AngelDaw Demo Beat";
    p.bpm = 140.0;
    p.timeSigNumerator = 4;
    p.timeSigDenominator = 4;
    p.projectKey = { PitchClass::C, ScaleType::NaturalMinor };
    p.loopStartBeat = 0.0;
    p.loopLengthBeats = 16.0;
    p.loopEnabled = true;

    attachDefaultNativeMasterAndReturns(p);

    // DRUMS group (scale awareness OFF by default for drums)
    const std::string kickId = p.addTrack(TrackType::Midi, "808 Kick", "#7666B5").id;
    const std::string snareId = p.addTrack(TrackType::Midi, "Trap Snare", "#7666B5").id;
    const std::string hatsId = p.addTrack(TrackType::Midi, "Hi-Hat 16ths", "#7666B5").id;
    const std::string percId = p.addTrack(TrackType::Audio, "Perc Loop", "#7666B5").id;

    for (const auto& id : { kickId, snareId, hatsId, percId }) {
        if (auto* t = p.findTrackById(id)) t->scaleAwarenessEnabled = false;
    }

    p.groupTracks({ kickId, snareId, hatsId, percId }, "DRUMS");

    if (auto* k = p.findTrackById(kickId)) {
        MidiClip c;
        c.id = generateId("mclip");
        c.sourceId = "src_kick";
        c.name = "808_Pattern";
        c.startBeat = 0.0;
        c.lengthBeats = 32.0;
        c.scaleAdherenceEnabled = false;
        c.colorHex = "#7666B5";
        for (int bar = 0; bar < 8; ++bar) {
            c.notes.push_back({ generateId("n"), 36, bar * 4.0 + 0.0, 0.75, 0.95f });
            c.notes.push_back({ generateId("n"), 36, bar * 4.0 + 1.5, 0.75, 0.85f });
            c.notes.push_back({ generateId("n"), 36, bar * 4.0 + 2.75, 0.5, 0.80f });
        }
        k->midiClips.push_back(std::move(c));
        PluginSlotModel sat;
        sat.slotId = generateId("plg");
        sat.pluginId = "angeldaw.drum_buss";
        sat.pluginName = "Drum Buss";
        sat.formatName = "Native";
        k->pluginSlots.push_back(std::move(sat));
    }

    if (auto* s = p.findTrackById(snareId)) {
        MidiClip c;
        c.id = generateId("mclip");
        c.sourceId = "src_snare";
        c.name = "Snare_Pattern";
        c.startBeat = 0.0;
        c.lengthBeats = 32.0;
        c.scaleAdherenceEnabled = false;
        c.colorHex = "#7666B5";
        for (int bar = 0; bar < 8; ++bar) {
            c.notes.push_back({ generateId("n"), 38, bar * 4.0 + 2.0, 0.5, 0.9f });
        }
        s->midiClips.push_back(std::move(c));
    }

    // Sample Loop track
    auto& sampleTrack = p.addTrack(TrackType::Audio, "Sample Loop", "#B57845");
    AudioClip sampleClip;
    sampleClip.id = generateId("aclip");
    sampleClip.sourceId = "src_melody_chop";
    sampleClip.name = "Melody_Chop_140_Cmin";
    sampleClip.relativeFilePath = "./samples/Melody_Chop_140_Cmin.wav";
    sampleClip.startBeat = 0.0;
    sampleClip.lengthBeats = 32.0;
    sampleClip.sourceBpm = 140.0;
    sampleClip.detectedBpm = 140.0;
    sampleClip.warpMode = WarpMode::Complex;
    sampleClip.scaleAdherenceEnabled = true;
    sampleClip.detectedKey = { PitchClass::C, ScaleType::NaturalMinor };
    sampleClip.colorHex = "#B57845";
    for (int b = 0; b < 32; b += 4) {
        sampleClip.warpMarkers.push_back({ static_cast<int64_t>(b * 18900), static_cast<double>(b), true });
    }
    sampleTrack.audioClips.push_back(std::move(sampleClip));
    {
        PluginSlotModel eq;
        eq.slotId = generateId("plg");
        eq.pluginId = "angeldaw.dynamic_eq";
        eq.pluginName = "Dynamic EQ";
        eq.formatName = "Native";
        eq.pinnedParamIndices = { 2, 3, 4, 6 };
        sampleTrack.pluginSlots.push_back(std::move(eq));

        PluginSlotModel comp;
        comp.slotId = generateId("plg");
        comp.pluginId = "angeldaw.multi_comp";
        comp.pluginName = "Multi-Comp";
        comp.formatName = "Native";
        comp.pinnedParamIndices = { 0, 1, 2, 3, 4 };
        sampleTrack.pluginSlots.push_back(std::move(comp));
    }

    // MIDI Keys track
    auto& keysTrack = p.addTrack(TrackType::Midi, "MIDI Keys", "#4E827F");
    MidiClip chordsClip;
    chordsClip.id = generateId("mclip");
    chordsClip.sourceId = "src_chords_cmin";
    chordsClip.name = "Chords_Cmin";
    chordsClip.startBeat = 0.0;
    chordsClip.lengthBeats = 32.0;
    chordsClip.scaleAdherenceEnabled = true;
    chordsClip.sourceKey = { PitchClass::C, ScaleType::NaturalMinor };
    chordsClip.colorHex = "#4E827F";
    const std::vector<std::pair<int, double>> chordProgression = {
        { 60, 0.0 }, { 63, 0.0 }, { 67, 0.0 },
        { 58, 4.0 }, { 62, 4.0 }, { 65, 4.0 },
        { 56, 8.0 }, { 60, 8.0 }, { 63, 8.0 },
        { 55, 12.0 }, { 58, 12.0 }, { 62, 12.0 }
    };
    for (int rep = 0; rep < 2; ++rep) {
        for (const auto& [pitch, beat] : chordProgression) {
            chordsClip.notes.push_back({ generateId("n"), pitch, rep * 16.0 + beat, 3.5, 0.78f });
        }
    }
    keysTrack.midiClips.push_back(std::move(chordsClip));

    // Vocal Main track
    auto& vocalTrack = p.addTrack(TrackType::Audio, "Vocal Main", "#898E4B");
    vocalTrack.audioInputChannel = "Mono In 1 (Mic)";
    AudioClip vocalClip;
    vocalClip.id = generateId("aclip");
    vocalClip.sourceId = "src_verse_take_1";
    vocalClip.name = "Verse_Take_1";
    vocalClip.relativeFilePath = "./recordings/Verse_Take_1.wav";
    vocalClip.startBeat = 0.0;
    vocalClip.lengthBeats = 36.0;
    vocalClip.sourceBpm = 140.0;
    vocalClip.detectedBpm = 140.0;
    vocalClip.warpMode = WarpMode::Complex;
    vocalClip.scaleAdherenceEnabled = true;
    vocalClip.detectedKey = { PitchClass::C, ScaleType::NaturalMinor };
    vocalClip.colorHex = "#898E4B";
    vocalTrack.audioClips.push_back(std::move(vocalClip));

    p.locators.push_back({ generateId("loc"), 0.0, "Intro" });
    p.locators.push_back({ generateId("loc"), 16.0, "Drop" });

    // Drum Rack track
    auto& drumTrack = p.addTrack(TrackType::Midi, "Drum Rack", "#D49A45");
    drumTrack.scaleAwarenessEnabled = false;
    drumTrack.drumRack = DrumRackModel::createDefault8SlotKit();
    MidiClip drumClip;
    drumClip.id = generateId("mclip");
    drumClip.sourceId = "src_drum_rack";
    drumClip.name = "Trap_Kit_Pattern";
    drumClip.startBeat = 0.0;
    drumClip.lengthBeats = 16.0;
    drumClip.scaleAdherenceEnabled = false;
    drumClip.colorHex = "#D49A45";
    for (int bar = 0; bar < 4; ++bar) {
        const double b = bar * 4.0;
        drumClip.notes.push_back({ generateId("n"), 36, b + 0.0, 0.25, 0.95f });
        drumClip.notes.push_back({ generateId("n"), 36, b + 1.5, 0.25, 0.85f });
        drumClip.notes.push_back({ generateId("n"), 36, b + 2.75, 0.25, 0.82f });
        drumClip.notes.push_back({ generateId("n"), 37, b + 2.0, 0.25, 0.90f });
        for (int s = 0; s < 16; ++s) {
            if (s == 14) {
                DrumPatternOps::applyDrumRoll(drumClip, 39, b + s * 0.25, 0.5, 32, 0.45f, 0.90f, 0.0f, 5.0f);
            } else {
                drumClip.notes.push_back({ generateId("n"), 38, b + s * 0.25, 0.20, (s % 2 == 0) ? 0.78f : 0.55f });
            }
        }
        drumClip.notes.push_back({ generateId("n"), 40, b + 3.5, 0.25, 0.72f });
        drumClip.notes.push_back({ generateId("n"), 43, b + 0.0, 0.75, 0.88f });
    }
    drumTrack.midiClips.push_back(std::move(drumClip));

    return p;
}

double ProjectModel::getBpmAtBeat(double beat) const noexcept {
    if (tempoAutomation.empty()) return std::max(20.0, bpm);
    std::vector<AutomationPoint> sorted = tempoAutomation;
    std::sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) { return a.beat < b.beat; });
    if (beat <= sorted.front().beat) return std::clamp(static_cast<double>(sorted.front().value), 20.0, 999.0);
    if (beat >= sorted.back().beat) return std::clamp(static_cast<double>(sorted.back().value), 20.0, 999.0);
    for (size_t i = 0; i + 1 < sorted.size(); ++i) {
        if (beat >= sorted[i].beat && beat <= sorted[i + 1].beat) {
            const double span = std::max(1e-6, sorted[i + 1].beat - sorted[i].beat);
            const double t = (beat - sorted[i].beat) / span;
            const double v = sorted[i].value + t * (sorted[i + 1].value - sorted[i].value);
            return std::clamp(v, 20.0, 999.0);
        }
    }
    return std::max(20.0, bpm);
}

std::pair<int, int> ProjectModel::getTimeSigAtBeat(double beat) const noexcept {
    int num = std::max(1, timeSigNumerator);
    int den = std::max(1, timeSigDenominator);
    double latestBeat = -1.0;
    for (const auto& ts : timeSignatureChanges) {
        if (ts.beat <= beat + 1e-6 && ts.beat >= latestBeat) {
            latestBeat = ts.beat;
            num = std::max(1, ts.numerator);
            den = std::max(1, ts.denominator);
        }
    }
    return { num, den };
}

int64_t ProjectModel::beatToSample(double beat, double sampleRate) const noexcept {
    const double sr = std::max(8000.0, sampleRate);
    if (beat <= 0.0) return 0;
    if (tempoAutomation.empty()) {
        return static_cast<int64_t>(std::llround(beat * (sr * 60.0) / std::max(20.0, bpm)));
    }
    // Piecewise integration in 0.25-beat steps for accurate tempo ramp integration
    constexpr double kStep = 0.25;
    double seconds = 0.0;
    double b = 0.0;
    while (b + kStep <= beat) {
        const double bMid = b + 0.5 * kStep;
        seconds += kStep * 60.0 / getBpmAtBeat(bMid);
        b += kStep;
    }
    if (b < beat) {
        const double rem = beat - b;
        seconds += rem * 60.0 / getBpmAtBeat(b + 0.5 * rem);
    }
    return static_cast<int64_t>(std::llround(seconds * sr));
}

double ProjectModel::sampleToBeat(int64_t sample, double sampleRate) const noexcept {
    const double sr = std::max(8000.0, sampleRate);
    if (sample <= 0) return 0.0;
    if (tempoAutomation.empty()) {
        return static_cast<double>(sample) / ((sr * 60.0) / std::max(20.0, bpm));
    }
    const double targetSec = static_cast<double>(sample) / sr;
    constexpr double kStep = 0.25;
    double sec = 0.0;
    double beat = 0.0;
    while (beat < 100000.0) {
        const double stepSec = kStep * 60.0 / getBpmAtBeat(beat + 0.5 * kStep);
        if (sec + stepSec >= targetSec) {
            const double remSec = targetSec - sec;
            return beat + (remSec / stepSec) * kStep;
        }
        sec += stepSec;
        beat += kStep;
    }
    return beat;
}

void ProjectModel::resolveTrackClipOverlaps(TrackModel& track, const std::string& priorityClipId) {
    constexpr double kEps = 1e-4;
    constexpr double kMinLen = 0.0625;

    auto resolveList = [&](auto& clipVec) {
        double pStart = 0.0, pEnd = 0.0;
        bool found = false;
        for (const auto& c : clipVec) {
            if (c.id == priorityClipId) {
                pStart = c.startBeat;
                pEnd = c.startBeat + c.lengthBeats;
                found = true;
                break;
            }
        }
        if (!found || pEnd <= pStart + kEps) return;

        using ClipT = typename std::decay_t<decltype(clipVec)>::value_type;
        std::vector<ClipT> next;
        next.reserve(clipVec.size() + 2);

        for (auto& c : clipVec) {
            if (c.id == priorityClipId) {
                next.push_back(std::move(c));
                continue;
            }
            const double cStart = c.startBeat;
            const double cEnd = c.startBeat + c.lengthBeats;

            // Disjoint -> keep unchanged
            if (cEnd <= pStart + kEps || cStart >= pEnd - kEps) {
                next.push_back(std::move(c));
                continue;
            }

            // Completely covered -> drop
            if (cStart >= pStart - kEps && cEnd <= pEnd + kEps) {
                continue;
            }

            // Straddling -> split into left and right halves around [pStart, pEnd]
            if (cStart < pStart - kEps && cEnd > pEnd + kEps) {
                ClipT left = c;
                left.lengthBeats = pStart - cStart;

                ClipT right = std::move(c);
                right.id = generateId("clip");
                const double rightShift = pEnd - cStart;
                right.startBeat = pEnd;
                right.lengthBeats = cEnd - pEnd;
                right.offsetBeats += rightShift;

                if (left.lengthBeats >= kMinLen) next.push_back(std::move(left));
                if (right.lengthBeats >= kMinLen) next.push_back(std::move(right));
                continue;
            }

            // Overlaps left side of priority clip -> trim right edge
            if (cStart < pStart - kEps) {
                c.lengthBeats = pStart - cStart;
                if (c.lengthBeats >= kMinLen) next.push_back(std::move(c));
                continue;
            }

            // Overlaps right side of priority clip -> trim left edge & advance offset
            const double trimAmount = pEnd - cStart;
            c.startBeat = pEnd;
            c.lengthBeats = cEnd - pEnd;
            c.offsetBeats += trimAmount;
            if (c.lengthBeats >= kMinLen) next.push_back(std::move(c));
        }

        clipVec = std::move(next);
    };

    resolveList(track.audioClips);
    resolveList(track.midiClips);
}

} // namespace angeldaw
