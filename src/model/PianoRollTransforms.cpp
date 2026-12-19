#include "PianoRollTransforms.h"
#include "ProjectModel.h"

#include <algorithm>
#include <cmath>
#include <map>

namespace angeldaw {

namespace {

bool isSelected(const MidiNote& n, const std::unordered_set<std::string>& selectedIds) {
    return selectedIds.empty() || selectedIds.count(n.id) > 0;
}

std::vector<size_t> collectTargetIndices(const std::vector<MidiNote>& notes,
                                         const std::unordered_set<std::string>& selectedIds) {
    std::vector<size_t> idx;
    idx.reserve(notes.size());
    for (size_t i = 0; i < notes.size(); ++i) {
        if (isSelected(notes[i], selectedIds)) {
            idx.push_back(i);
        }
    }
    return idx;
}

} // namespace

std::vector<int> PianoRollTransforms::getChordIntervals(ChordStampType type) {
    switch (type) {
        case ChordStampType::Major: return { 0, 4, 7 };
        case ChordStampType::Minor: return { 0, 3, 7 };
        case ChordStampType::Maj7:  return { 0, 4, 7, 11 };
        case ChordStampType::Min7:  return { 0, 3, 7, 10 };
        case ChordStampType::Dom7:  return { 0, 4, 7, 10 };
        case ChordStampType::Sus2:  return { 0, 2, 7 };
        case ChordStampType::Sus4:  return { 0, 5, 7 };
        case ChordStampType::Dim:   return { 0, 3, 6 };
        case ChordStampType::Aug:   return { 0, 4, 8 };
        case ChordStampType::Off:
        default:                    return { 0 };
    }
}

std::vector<int> PianoRollTransforms::getDiatonicChordPitches(int rootMidiPitch,
                                                               ChordStampType type,
                                                               const KeySignature& key) {
    const int snappedRoot = ScaleEngine::snapMidiNoteToScale(rootMidiPitch, key);
    if (type == ChordStampType::Off) {
        return { snappedRoot };
    }

    auto buildFromDegrees = [&](std::initializer_list<int> degrees) {
        std::vector<int> pitches;
        pitches.reserve(degrees.size());
        for (int deg : degrees) {
            pitches.push_back(ScaleEngine::stepMidiNoteByScaleDegrees(snappedRoot, deg, key));
        }
        return pitches;
    };

    switch (type) {
        case ChordStampType::Major:
        case ChordStampType::Minor:
        case ChordStampType::Dim:
        case ChordStampType::Aug:
            return buildFromDegrees({ 0, 2, 4 });
        case ChordStampType::Maj7:
        case ChordStampType::Min7:
        case ChordStampType::Dom7:
            return buildFromDegrees({ 0, 2, 4, 6 });
        case ChordStampType::Sus2:
            return buildFromDegrees({ 0, 1, 4 });
        case ChordStampType::Sus4:
            return buildFromDegrees({ 0, 3, 4 });
        case ChordStampType::Off:
        default:
            return { snappedRoot };
    }
}

void PianoRollTransforms::chopNotes(std::vector<MidiNote>& notes,
                                    const std::unordered_set<std::string>& selectedIds,
                                    double stepBeats) {
    const double step = std::max(0.03125, stepBeats);
    std::vector<MidiNote> result;
    result.reserve(notes.size() * 2);

    for (const auto& n : notes) {
        if (!isSelected(n, selectedIds) || n.lengthBeats <= step * 1.05) {
            result.push_back(n);
            continue;
        }
        double cursor = n.startBeat;
        const double endBeat = n.startBeat + n.lengthBeats;
        bool first = true;
        while (cursor < endBeat - 1e-6) {
            const double sliceLen = std::min(step, endBeat - cursor);
            MidiNote slice = n;
            slice.id = first ? n.id : ProjectModel::generateId("n");
            slice.startBeat = cursor;
            slice.lengthBeats = std::max(0.015625, sliceLen);
            result.push_back(std::move(slice));
            cursor += step;
            first = false;
        }
    }

    notes = std::move(result);
}

void PianoRollTransforms::strumNotes(std::vector<MidiNote>& notes,
                                     const std::unordered_set<std::string>& selectedIds,
                                     double offsetPerVoiceBeats,
                                     bool upward,
                                     float velocitySlope) {
    auto indices = collectTargetIndices(notes, selectedIds);
    if (indices.size() < 2) return;

    std::sort(indices.begin(), indices.end(), [&](size_t a, size_t b) {
        if (std::abs(notes[a].startBeat - notes[b].startBeat) > 0.02) {
            return notes[a].startBeat < notes[b].startBeat;
        }
        return upward ? (notes[a].pitch < notes[b].pitch) : (notes[a].pitch > notes[b].pitch);
    });

    size_t groupStart = 0;
    while (groupStart < indices.size()) {
        const double anchorBeat = notes[indices[groupStart]].startBeat;
        size_t groupEnd = groupStart + 1;
        while (groupEnd < indices.size() && std::abs(notes[indices[groupEnd]].startBeat - anchorBeat) <= 0.02) {
            ++groupEnd;
        }

        const size_t groupCount = groupEnd - groupStart;
        if (groupCount > 1) {
            std::sort(indices.begin() + static_cast<ptrdiff_t>(groupStart),
                      indices.begin() + static_cast<ptrdiff_t>(groupEnd),
                      [&](size_t a, size_t b) {
                          return upward ? (notes[a].pitch < notes[b].pitch) : (notes[a].pitch > notes[b].pitch);
                      });

            for (size_t k = 0; k < groupCount; ++k) {
                auto& n = notes[indices[groupStart + k]];
                const double origEnd = n.startBeat + n.lengthBeats;
                const double shift = static_cast<double>(k) * std::max(0.0, offsetPerVoiceBeats);
                const double newStart = std::min(origEnd - 0.03125, n.startBeat + shift);
                n.startBeat = std::max(0.0, newStart);
                n.lengthBeats = std::max(0.03125, origEnd - n.startBeat);
                if (std::abs(velocitySlope) > 1e-5f) {
                    const float norm = static_cast<float>(k) / static_cast<float>(groupCount - 1);
                    n.velocity = std::clamp(n.velocity + velocitySlope * norm, 0.05f, 1.0f);
                }
            }
        }
        groupStart = groupEnd;
    }
}

void PianoRollTransforms::arpeggiateNotes(std::vector<MidiNote>& notes,
                                          const std::unordered_set<std::string>& selectedIds,
                                          double stepBeats,
                                          ArpDirection mode,
                                          int octaves) {
    const double step = std::max(0.03125, stepBeats);
    const int numOctaves = std::clamp(octaves, 1, 3);

    std::vector<MidiNote> untouched;
    std::vector<MidiNote> targets;
    for (const auto& n : notes) {
        if (isSelected(n, selectedIds)) targets.push_back(n);
        else untouched.push_back(n);
    }
    if (targets.empty()) return;

    std::sort(targets.begin(), targets.end(), [](const MidiNote& a, const MidiNote& b) {
        if (std::abs(a.startBeat - b.startBeat) > 0.02) return a.startBeat < b.startBeat;
        return a.pitch < b.pitch;
    });

    std::vector<MidiNote> arped;
    size_t i = 0;
    while (i < targets.size()) {
        const double groupStartBeat = targets[i].startBeat;
        double groupEndBeat = targets[i].startBeat + targets[i].lengthBeats;
        size_t j = i + 1;
        while (j < targets.size() && std::abs(targets[j].startBeat - groupStartBeat) <= 0.02) {
            groupEndBeat = std::max(groupEndBeat, targets[j].startBeat + targets[j].lengthBeats);
            ++j;
        }

        // Build pitch pattern across requested octaves
        std::vector<int> basePitches;
        std::vector<float> baseVelocities;
        for (size_t k = i; k < j; ++k) {
            basePitches.push_back(targets[k].pitch);
            baseVelocities.push_back(targets[k].velocity);
        }

        std::vector<std::pair<int, float>> sequence;
        for (int oct = 0; oct < numOctaves; ++oct) {
            for (size_t idx = 0; idx < basePitches.size(); ++idx) {
                const int p = std::clamp(basePitches[idx] + oct * 12, 0, 127);
                sequence.emplace_back(p, baseVelocities[idx]);
            }
        }

        if (mode == ArpDirection::Down) {
            std::reverse(sequence.begin(), sequence.end());
        } else if (mode == ArpDirection::UpDown && sequence.size() > 2) {
            const size_t origSize = sequence.size();
            for (size_t idx = origSize - 2; idx >= 1; --idx) {
                sequence.push_back(sequence[idx]);
                if (idx == 1) break;
            }
        }

        double cursor = groupStartBeat;
        size_t seqIdx = 0;
        const MidiNote& proto = targets[i];
        while (cursor < groupEndBeat - 1e-6 && !sequence.empty()) {
            const double noteLen = std::min(step * 0.92, groupEndBeat - cursor);
            MidiNote n = proto;
            n.id = (seqIdx == 0) ? proto.id : ProjectModel::generateId("n");
            n.pitch = sequence[seqIdx % sequence.size()].first;
            n.velocity = sequence[seqIdx % sequence.size()].second;
            n.startBeat = cursor;
            n.lengthBeats = std::max(0.03125, noteLen);
            arped.push_back(std::move(n));
            cursor += step;
            ++seqIdx;
        }
        i = j;
    }

    notes = std::move(untouched);
    notes.insert(notes.end(), std::make_move_iterator(arped.begin()), std::make_move_iterator(arped.end()));
}

void PianoRollTransforms::flamNotes(std::vector<MidiNote>& notes,
                                    const std::unordered_set<std::string>& selectedIds,
                                    double preDelayBeats,
                                    float velocityRatio) {
    const double preDelay = std::clamp(preDelayBeats, 0.015625, 0.25);
    std::vector<MidiNote> graceNotes;

    for (const auto& n : notes) {
        if (!isSelected(n, selectedIds)) continue;
        MidiNote grace = n;
        grace.id = ProjectModel::generateId("n");
        grace.startBeat = std::max(0.0, n.startBeat - preDelay);
        grace.lengthBeats = std::min(preDelay, std::max(0.03125, n.lengthBeats * 0.5));
        grace.velocity = std::clamp(n.velocity * velocityRatio, 0.05f, 1.0f);
        graceNotes.push_back(std::move(grace));
    }

    notes.insert(notes.end(), std::make_move_iterator(graceNotes.begin()), std::make_move_iterator(graceNotes.end()));
}

void PianoRollTransforms::legatoNotes(std::vector<MidiNote>& notes,
                                      const std::unordered_set<std::string>& selectedIds) {
    auto indices = collectTargetIndices(notes, selectedIds);
    if (indices.size() < 2) return;

    std::sort(indices.begin(), indices.end(), [&](size_t a, size_t b) {
        if (std::abs(notes[a].startBeat - notes[b].startBeat) > 1e-6) {
            return notes[a].startBeat < notes[b].startBeat;
        }
        return notes[a].pitch < notes[b].pitch;
    });

    for (size_t i = 0; i + 1 < indices.size(); ++i) {
        auto& cur = notes[indices[i]];
        double nextStart = -1.0;
        for (size_t j = i + 1; j < indices.size(); ++j) {
            if (notes[indices[j]].startBeat > cur.startBeat + 0.01) {
                nextStart = notes[indices[j]].startBeat;
                break;
            }
        }
        if (nextStart > cur.startBeat + 0.01) {
            cur.lengthBeats = nextStart - cur.startBeat;
        }
    }
}

void PianoRollTransforms::flipHorizontal(std::vector<MidiNote>& notes,
                                         const std::unordered_set<std::string>& selectedIds) {
    auto indices = collectTargetIndices(notes, selectedIds);
    if (indices.empty()) return;

    double minStart = notes[indices[0]].startBeat;
    double maxEnd = notes[indices[0]].startBeat + notes[indices[0]].lengthBeats;
    for (size_t idx : indices) {
        minStart = std::min(minStart, notes[idx].startBeat);
        maxEnd = std::max(maxEnd, notes[idx].startBeat + notes[idx].lengthBeats);
    }

    for (size_t idx : indices) {
        auto& n = notes[idx];
        const double origEnd = n.startBeat + n.lengthBeats;
        n.startBeat = std::max(0.0, minStart + (maxEnd - origEnd));
    }
}

void PianoRollTransforms::flipVertical(std::vector<MidiNote>& notes,
                                       const std::unordered_set<std::string>& selectedIds,
                                       const KeySignature& scaleKey,
                                       bool snapToScale) {
    auto indices = collectTargetIndices(notes, selectedIds);
    if (indices.empty()) return;

    int minP = 127;
    int maxP = 0;
    for (size_t idx : indices) {
        minP = std::min(minP, notes[idx].pitch);
        maxP = std::max(maxP, notes[idx].pitch);
    }
    const int pivotSum = minP + maxP;

    for (size_t idx : indices) {
        int flipped = std::clamp(pivotSum - notes[idx].pitch, 0, 127);
        if (snapToScale) {
            flipped = ScaleEngine::snapMidiNoteToScale(flipped, scaleKey);
        }
        notes[idx].pitch = flipped;
    }
}

void PianoRollTransforms::humanizeNotes(std::vector<MidiNote>& notes,
                                        const std::unordered_set<std::string>& selectedIds,
                                        double timingRangeBeats,
                                        float velocityRange,
                                        uint32_t seed) {
    uint32_t rng = seed ? seed : 0x12345678u;
    auto nextFloatSigned = [&rng]() -> float {
        rng = rng * 1664525u + 1013904223u;
        const float u = static_cast<float>(rng >> 8) / static_cast<float>(0x00FFFFFFu);
        return u * 2.0f - 1.0f;
    };

    for (auto& n : notes) {
        if (!isSelected(n, selectedIds)) continue;
        const double dt = static_cast<double>(nextFloatSigned()) * timingRangeBeats;
        const float dv = nextFloatSigned() * velocityRange;
        n.startBeat = std::max(0.0, n.startBeat + dt);
        n.velocity = std::clamp(n.velocity + dv, 0.05f, 1.0f);
    }
}

void PianoRollTransforms::quantizeNotes(std::vector<MidiNote>& notes,
                                        const std::unordered_set<std::string>& selectedIds,
                                        double gridBeats,
                                        float strength01) {
    const double grid = std::max(0.03125, gridBeats);
    const float strength = std::clamp(strength01, 0.0f, 1.0f);

    for (auto& n : notes) {
        if (!isSelected(n, selectedIds)) continue;
        const double snapped = std::round(n.startBeat / grid) * grid;
        n.startBeat = std::max(0.0, n.startBeat + (snapped - n.startBeat) * strength);
    }
}

void PianoRollTransforms::scaleNoteTiming(std::vector<MidiNote>& notes,
                                          const std::unordered_set<std::string>& selectedIds,
                                          double factor) {
    if (factor <= 0.0) return;
    const auto indices = collectTargetIndices(notes, selectedIds);
    if (indices.empty()) return;

    double anchor = notes[indices.front()].startBeat;
    for (size_t idx : indices) {
        anchor = std::min(anchor, notes[idx].startBeat);
    }
    for (size_t idx : indices) {
        auto& n = notes[idx];
        n.startBeat = std::max(0.0, anchor + (n.startBeat - anchor) * factor);
        n.lengthBeats = std::max(0.03125, n.lengthBeats * factor);
    }
}

void PianoRollTransforms::adjustVelocity(std::vector<MidiNote>& notes,
                                         const std::unordered_set<std::string>& selectedIds,
                                         float delta) {
    for (auto& n : notes) {
        if (!isSelected(n, selectedIds)) continue;
        n.velocity = std::clamp(n.velocity + delta, 0.05f, 1.0f);
    }
}

int PianoRollTransforms::stepPitchScaleAware(int pitch, int steps, const KeySignature& scaleKey, bool scaleAware) noexcept {
    int p = std::clamp(pitch, 0, 127);
    if (!scaleAware || steps == 0) {
        return std::clamp(p + steps, 0, 127);
    }
    if (!ScaleEngine::isMidiNoteInScale(p, scaleKey)) {
        p = ScaleEngine::snapMidiNoteToScale(p, scaleKey);
    }
    const int dir = (steps > 0) ? 1 : -1;
    int remaining = std::abs(steps);
    while (remaining > 0) {
        int next = p + dir;
        while (next >= 0 && next <= 127 && !ScaleEngine::isMidiNoteInScale(next, scaleKey)) {
            next += dir;
        }
        if (next < 0 || next > 127) break;
        p = next;
        --remaining;
    }
    return p;
}

void PianoRollTransforms::generateTrapRoll(std::vector<MidiNote>& notes,
                                           const std::unordered_set<std::string>& selectedIds,
                                           int subdivisions,
                                           float startVelScale,
                                           float endVelScale,
                                           int pitchStepPerHit) {
    const int count = std::clamp(subdivisions, 2, 16);
    std::vector<MidiNote> out;
    out.reserve(notes.size() + 32);

    for (const auto& n : notes) {
        const bool isTarget = selectedIds.empty() || (selectedIds.count(n.id) > 0);
        if (!isTarget || n.lengthBeats < 0.03125) {
            out.push_back(n);
            continue;
        }
        const double step = n.lengthBeats / static_cast<double>(count);
        for (int k = 0; k < count; ++k) {
            MidiNote sub = n;
            sub.id = n.id + "_r" + std::to_string(k);
            sub.startBeat = n.startBeat + static_cast<double>(k) * step;
            sub.lengthBeats = std::max(0.015625, step * 0.92);
            const float t = (count > 1) ? (static_cast<float>(k) / static_cast<float>(count - 1)) : 1.0f;
            const float vScale = startVelScale + t * (endVelScale - startVelScale);
            sub.velocity = std::clamp(n.velocity * vScale, 0.05f, 1.0f);
            sub.pitch = std::clamp(n.pitch + k * pitchStepPerHit, 0, 127);
            out.push_back(std::move(sub));
        }
    }
    notes = std::move(out);
}

} // namespace angeldaw
