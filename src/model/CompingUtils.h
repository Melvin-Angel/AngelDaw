#pragma once

#include "TrackModel.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <string>
#include <vector>

namespace angeldaw {

namespace CompingUtils {

inline double equalPowerFadeIn(double t) noexcept {
    const double clamped = std::clamp(t, 0.0, 1.0);
    return std::sin(clamped * 1.5707963267948966);
}

inline double equalPowerFadeOut(double t) noexcept {
    const double clamped = std::clamp(t, 0.0, 1.0);
    return std::cos(clamped * 1.5707963267948966);
}

inline std::string nextCompId(const char* prefix) {
    static std::atomic<uint64_t> counter{1};
    const uint64_t n = counter.fetch_add(1, std::memory_order_relaxed);
    return std::string(prefix) + "_" + std::to_string(n);
}

inline const TakeLane* findTakeLane(const TrackModel& track, const std::string& takeLaneId) noexcept {
    for (const auto& tl : track.takeLanes) {
        if (tl.id == takeLaneId) return &tl;
    }
    return nullptr;
}

inline void syncAudioClipsFromCompRegions(TrackModel& track) {
    if (track.compRegions.empty()) return;

    std::vector<AudioClip> newClips;
    newClips.reserve(track.compRegions.size());

    for (const auto& cr : track.compRegions) {
        const auto* tl = findTakeLane(track, cr.takeLaneId);
        if (!tl) continue;

        for (const auto& src : tl->audioClips) {
            const double srcEnd = src.startBeat + src.lengthBeats;
            const double s0 = std::max(cr.startBeat, src.startBeat);
            const double s1 = std::min(cr.endBeat, srcEnd);
            if (s1 <= s0 + 1e-4) continue;

            AudioClip slice = src;
            slice.id = nextCompId("cmpclip");
            slice.startBeat = s0;
            slice.lengthBeats = s1 - s0;
            slice.offsetBeats = src.offsetBeats + (s0 - src.startBeat);
            slice.looped = false;
            newClips.push_back(std::move(slice));
        }
    }

    track.audioClips = std::move(newClips);
}

inline void applySwipeToCompRegions(TrackModel& track,
                                      const std::string& takeLaneId,
                                      double startBeat,
                                      double endBeat,
                                      double crossfadeMs = 7.5) {
    if (endBeat < startBeat) std::swap(startBeat, endBeat);
    startBeat = std::max(0.0, startBeat);
    if (endBeat - startBeat < 1e-4) return;
    if (!findTakeLane(track, takeLaneId)) return;

    std::vector<CompRegion> updated;
    updated.reserve(track.compRegions.size() + 2);

    for (const auto& existing : track.compRegions) {
        if (existing.endBeat <= startBeat + 1e-6 || existing.startBeat >= endBeat - 1e-6) {
            updated.push_back(existing);
        } else if (existing.startBeat < startBeat - 1e-6 && existing.endBeat > endBeat + 1e-6) {
            CompRegion left = existing;
            left.endBeat = startBeat;
            updated.push_back(std::move(left));

            CompRegion right = existing;
            right.id = nextCompId("cmp");
            right.startBeat = endBeat;
            updated.push_back(std::move(right));
        } else if (existing.startBeat < startBeat - 1e-6) {
            CompRegion left = existing;
            left.endBeat = startBeat;
            updated.push_back(std::move(left));
        } else if (existing.endBeat > endBeat + 1e-6) {
            CompRegion right = existing;
            right.startBeat = endBeat;
            updated.push_back(std::move(right));
        }
    }

    CompRegion inserted;
    inserted.id = nextCompId("cmp");
    inserted.takeLaneId = takeLaneId;
    inserted.startBeat = startBeat;
    inserted.endBeat = endBeat;
    inserted.crossfadeMs = std::clamp(crossfadeMs, 1.0, 25.0);
    updated.push_back(std::move(inserted));

    std::sort(updated.begin(), updated.end(), [](const CompRegion& a, const CompRegion& b) {
        return a.startBeat < b.startBeat;
    });

    // Merge touching regions from the same take lane
    std::vector<CompRegion> merged;
    merged.reserve(updated.size());
    for (auto& r : updated) {
        if (!merged.empty()
            && merged.back().takeLaneId == r.takeLaneId
            && std::abs(merged.back().endBeat - r.startBeat) < 1e-4) {
            merged.back().endBeat = std::max(merged.back().endBeat, r.endBeat);
        } else {
            merged.push_back(std::move(r));
        }
    }

    track.compRegions = std::move(merged);
    syncAudioClipsFromCompRegions(track);
}

inline void promoteFullTake(TrackModel& track, const std::string& takeLaneId) {
    const auto* tl = findTakeLane(track, takeLaneId);
    if (!tl) return;

    track.compRegions.clear();
    for (const auto& ac : tl->audioClips) {
        CompRegion r;
        r.id = nextCompId("cmp");
        r.takeLaneId = takeLaneId;
        r.startBeat = ac.startBeat;
        r.endBeat = ac.startBeat + ac.lengthBeats;
        r.crossfadeMs = 7.5;
        track.compRegions.push_back(std::move(r));
    }

    std::sort(track.compRegions.begin(), track.compRegions.end(), [](const CompRegion& a, const CompRegion& b) {
        return a.startBeat < b.startBeat;
    });

    track.audioClips = tl->audioClips;
    if (!tl->midiClips.empty()) {
        track.midiClips = tl->midiClips;
    }
}

} // namespace CompingUtils

} // namespace angeldaw
