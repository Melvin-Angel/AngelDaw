#pragma once

#include "ClipModel.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace angeldaw {
namespace ClipSegmentUtils {

inline std::string makeSegmentId(const AudioClip& clip) {
    uint64_t maxNum = clip.segments.size();
    for (const auto& s : clip.segments) {
        const auto pos = s.id.rfind('_');
        if (pos != std::string::npos) {
            try {
                const uint64_t v = std::stoull(s.id.substr(pos + 1));
                if (v > maxNum) maxNum = v;
            } catch (...) {}
        }
    }
    return "seg_" + std::to_string(maxNum + 1);
}

inline void sortSegments(AudioClip& clip) {
    std::sort(clip.segments.begin(), clip.segments.end(),
              [](const AudioSegment& a, const AudioSegment& b) {
                  return a.startBeat < b.startBeat;
              });
}

inline void ensureSegmentsInitialized(AudioClip& clip) {
    if (!clip.segments.empty()) return;
    AudioSegment seg;
    seg.id = "seg_1";
    seg.startBeat = 0.0;
    seg.lengthBeats = std::max(0.0625, clip.lengthBeats);
    seg.sourceOffsetBeats = clip.offsetBeats;
    seg.reversed = clip.reversed;
    seg.muted = false;
    seg.gainDb = 0.0f;
    seg.pitchSemitones = 0;
    clip.segments.push_back(std::move(seg));
    clip.reversed = false;
}

inline bool splitSegmentAtBeat(AudioClip& clip, double clipRelativeBeat) {
    ensureSegmentsInitialized(clip);
    constexpr double kEps = 1e-4;
    constexpr double kMinSegBeats = 0.015625; // 1/64 beat

    if (clipRelativeBeat <= kEps || clipRelativeBeat >= clip.lengthBeats - kEps) {
        return false;
    }

    for (size_t i = 0; i < clip.segments.size(); ++i) {
        auto& seg = clip.segments[i];
        const double segEnd = seg.startBeat + seg.lengthBeats;
        if (clipRelativeBeat > seg.startBeat + kEps && clipRelativeBeat < segEnd - kEps) {
            const double leftLen = clipRelativeBeat - seg.startBeat;
            const double rightLen = segEnd - clipRelativeBeat;
            if (leftLen < kMinSegBeats || rightLen < kMinSegBeats) {
                return false;
            }

            AudioSegment right = seg;
            right.id = makeSegmentId(clip);
            right.startBeat = clipRelativeBeat;
            right.lengthBeats = rightLen;

            if (!seg.reversed) {
                right.sourceOffsetBeats = seg.sourceOffsetBeats + leftLen;
            } else {
                // Reversed playback reads source backwards: left half plays the later source region
                const double origOffset = seg.sourceOffsetBeats;
                seg.sourceOffsetBeats = origOffset + rightLen;
                right.sourceOffsetBeats = origOffset;
            }

            seg.lengthBeats = leftLen;
            clip.segments.insert(clip.segments.begin() + static_cast<ptrdiff_t>(i + 1), std::move(right));
            sortSegments(clip);
            return true;
        }
    }
    return false;
}

inline int splitSegmentsAtBeats(AudioClip& clip, const std::vector<double>& beats) {
    int count = 0;
    for (double b : beats) {
        if (splitSegmentAtBeat(clip, b)) {
            ++count;
        }
    }
    return count;
}

inline bool reverseSegments(AudioClip& clip, const std::vector<size_t>& indices) {
    ensureSegmentsInitialized(clip);
    bool changed = false;
    for (size_t idx : indices) {
        if (idx < clip.segments.size()) {
            clip.segments[idx].reversed = !clip.segments[idx].reversed;
            changed = true;
        }
    }
    return changed;
}

inline bool toggleMuteSegments(AudioClip& clip, const std::vector<size_t>& indices) {
    ensureSegmentsInitialized(clip);
    bool changed = false;
    for (size_t idx : indices) {
        if (idx < clip.segments.size()) {
            clip.segments[idx].muted = !clip.segments[idx].muted;
            changed = true;
        }
    }
    return changed;
}

inline bool deleteSegments(AudioClip& clip, const std::vector<size_t>& indices, bool ripple) {
    ensureSegmentsInitialized(clip);
    if (indices.empty()) return false;

    std::vector<bool> toDelete(clip.segments.size(), false);
    bool any = false;
    for (size_t idx : indices) {
        if (idx < clip.segments.size()) {
            toDelete[idx] = true;
            any = true;
        }
    }
    if (!any) return false;

    if (!ripple) {
        std::vector<AudioSegment> kept;
        kept.reserve(clip.segments.size());
        for (size_t i = 0; i < clip.segments.size(); ++i) {
            if (!toDelete[i]) {
                kept.push_back(std::move(clip.segments[i]));
            }
        }
        if (kept.empty()) {
            AudioSegment silent;
            silent.id = "seg_1";
            silent.startBeat = 0.0;
            silent.lengthBeats = std::max(0.25, clip.lengthBeats);
            silent.sourceOffsetBeats = clip.offsetBeats;
            silent.muted = true;
            kept.push_back(std::move(silent));
        }
        clip.segments = std::move(kept);
        return true;
    }

    // Ripple delete: remove selected segments and close their time gaps
    double removedBeats = 0.0;
    std::vector<AudioSegment> kept;
    kept.reserve(clip.segments.size());
    for (size_t i = 0; i < clip.segments.size(); ++i) {
        if (toDelete[i]) {
            removedBeats += clip.segments[i].lengthBeats;
        } else {
            auto seg = clip.segments[i];
            seg.startBeat = std::max(0.0, seg.startBeat - removedBeats);
            kept.push_back(std::move(seg));
        }
    }
    clip.segments = std::move(kept);
    clip.lengthBeats = std::max(0.25, clip.lengthBeats - removedBeats);
    return true;
}

inline bool duplicateSegments(AudioClip& clip, const std::vector<size_t>& indices) {
    ensureSegmentsInitialized(clip);
    if (indices.empty()) return false;

    std::vector<size_t> sorted = indices;
    std::sort(sorted.begin(), sorted.end());
    sorted.erase(std::unique(sorted.begin(), sorted.end()), sorted.end());

    std::vector<AudioSegment> copies;
    double minStart = 1e9;
    double maxEnd = 0.0;
    for (size_t idx : sorted) {
        if (idx >= clip.segments.size()) continue;
        const auto& s = clip.segments[idx];
        minStart = std::min(minStart, s.startBeat);
        maxEnd = std::max(maxEnd, s.startBeat + s.lengthBeats);
        copies.push_back(s);
    }
    if (copies.empty() || maxEnd <= minStart) return false;

    const double span = maxEnd - minStart;
    // Shift existing segments that start at or after maxEnd
    for (auto& s : clip.segments) {
        if (s.startBeat >= maxEnd - 1e-4) {
            s.startBeat += span;
        }
    }

    for (auto& c : copies) {
        c.id = makeSegmentId(clip);
        c.startBeat += span;
        clip.segments.push_back(std::move(c));
    }
    sortSegments(clip);

    double newMaxEnd = clip.lengthBeats;
    for (const auto& s : clip.segments) {
        newMaxEnd = std::max(newMaxEnd, s.startBeat + s.lengthBeats);
    }
    clip.lengthBeats = newMaxEnd;
    return true;
}

} // namespace ClipSegmentUtils
} // namespace angeldaw
