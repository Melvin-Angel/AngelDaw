#pragma once

#include "ScaleEngine.h"
#include "../audio/native/pitch/VocalNoteAnalyzer.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace angeldaw {

enum class WarpMode {
    Beats = 0,
    Repitch,
    Complex
};

enum class EditScope {
    InstanceOnly = 0,
    AllClipsUsingSource
};

struct WarpMarker {
    int64_t sourceSample = 0;
    double beatPosition = 0.0;
    bool isAutoDetected = true;
};

struct MidiNote {
    std::string id;
    int pitch = 60;           // 0..127
    double startBeat = 0.0;   // Relative to clip start
    double lengthBeats = 1.0;
    float velocity = 0.8f;    // 0.0..1.0
    float pan = 0.0f;         // -1.0..+1.0
    float finePitchSemitones = 0.0f; // -12.0..+12.0
    bool muted = false;
    bool slide = false;
    bool portamento = false;

    bool isSlideNote() const noexcept { return slide; }
    void setSlideNote(bool v) noexcept { slide = v; }
};

// controller: 0..127 = standard MIDI CC (e.g. 1=ModWheel, 11=Expression, 64=Sustain),
//             128 = Pitch Bend (value in [-1.0, +1.0])
struct MidiCCPoint {
    std::string id;
    int controller = 64;
    double beat = 0.0;        // Relative to clip start
    float value = 0.0f;       // 0.0..1.0 for CC, -1.0..+1.0 for Pitch Bend (128)
};

struct AudioSegment {
    std::string id;
    double startBeat = 0.0;         // Position inside clip (beats from clip start)
    double lengthBeats = 0.0;       // Duration in beats
    double sourceOffsetBeats = 0.0; // Offset within source audio (beats)
    bool reversed = false;
    bool muted = false;
    float gainDb = 0.0f;
    int pitchSemitones = 0;
};

struct ClipTuningData {
    bool enabled = false;
    std::vector<VocalNoteBlob> blobs;
    float globalPitchCenter = 0.0f; // 0 .. 100 %
    float globalPitchDrift = 0.0f;  // 0 .. 100 %
    int analyzedKeyRootMidi = 0;
    int analyzedScaleType = 0;
};

struct AudioClip {
    std::string id;
    std::string sourceId;          // Shared source identifier for Instance vs All-Source edits
    std::string name;
    std::string relativeFilePath;  // e.g. "./samples/loop.wav" or "./recordings/take1.wav"

    double startBeat = 0.0;
    double lengthBeats = 16.0;
    double offsetBeats = 0.0;

    bool warped = true;
    bool looped = true;
    bool reversed = false;
    bool muted = false;
    double fadeInBeats = 0.0;
    double fadeOutBeats = 0.0;
    WarpMode warpMode = WarpMode::Complex;
    double sourceBpm = 120.0;
    double detectedBpm = 120.0;
    std::vector<WarpMarker> warpMarkers;

    bool scaleAdherenceEnabled = true; // Default true per spec
    KeySignature detectedKey { PitchClass::C, ScaleType::NaturalMinor };
    bool hasSourceKeyOverride = false;
    KeySignature sourceKeyOverride { PitchClass::C, ScaleType::NaturalMinor };

    int pitchSemitones = 0;        // Effective or manual semitone shift
    float gainDb = 0.0f;
    std::string colorHex;
    double loopLengthBeats = 0.0; // 0 = derive from underlying source buffer
    std::vector<AudioSegment> segments; // Empty = single full-clip segment (backward-compatible)
    ClipTuningData tuning;

    KeySignature getEffectiveSourceKey() const noexcept {
        return hasSourceKeyOverride ? sourceKeyOverride : detectedKey;
    }
};

namespace ClipLoopMath {
    inline double snapBeatToGrid(double beat,
                                 double snapBeats,
                                 bool tripletGrid,
                                 bool snapEnabled,
                                 double pixelsPerBeat = 24.0) noexcept {
        if (!snapEnabled) return std::max(0.0, beat);
        double step = tripletGrid ? (snapBeats * (2.0 / 3.0)) : snapBeats;
        step = std::max(0.015625, step);
        // When zoomed far out so grid lines are sub-pixel (< 3px), step up by 2x so snapping stays legible
        if (pixelsPerBeat > 0.0) {
            while (step * pixelsPerBeat < 3.0 && step < 4.0) {
                step *= 2.0;
            }
        }
        return std::max(0.0, std::round(beat / step) * step);
    }

    inline std::vector<double> computeLoopBoundaryOffsets(double offsetBeats,
                                                          double clipLengthBeats,
                                                          double contentLengthBeats) {
        std::vector<double> boundaries;
        if (contentLengthBeats <= 0.05 || clipLengthBeats <= 0.05) return boundaries;
        double phase = std::fmod(offsetBeats, contentLengthBeats);
        if (phase < 0.0) phase += contentLengthBeats;
        double firstNotch = (phase < 1e-4) ? contentLengthBeats : (contentLengthBeats - phase);
        for (double b = firstNotch; b < clipLengthBeats - 1e-4; b += contentLengthBeats) {
            boundaries.push_back(b);
            if (boundaries.size() >= 512) break; // safety cap
        }
        return boundaries;
    }
} // namespace ClipLoopMath

struct MidiClip {
    std::string id;
    std::string sourceId;
    std::string name;

    double startBeat = 0.0;
    double lengthBeats = 16.0;
    bool muted = false;

    bool scaleAdherenceEnabled = true; // Default true per spec
    KeySignature sourceKey { PitchClass::C, ScaleType::NaturalMinor };
    std::vector<MidiNote> notes;
    std::string colorHex;
    std::vector<MidiCCPoint> ccEvents;
    float swingPercent = -1.0f; // < 0 means inherit project global swing
    std::string grooveId;
    double offsetBeats = 0.0;
    double loopLengthBeats = 0.0; // 0 = derive from initial clip / note span
};

std::string warpModeToString(WarpMode mode);
WarpMode stringToWarpMode(const std::string& s);

} // namespace angeldaw
