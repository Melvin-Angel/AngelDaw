#pragma once

namespace angeldaw {

/**
 * Lock-free audio-thread context populated by AudioGraphBuilder / AudioEngine
 * before each NativeDeviceBase::processBlock() call.
 * Pure POD — zero allocations, zero locks.
 */
struct MusicalContext {
    double sampleRate = 44100.0;
    double bpm = 140.0;
    double ppqPosition = 0.0;
    bool isPlaying = false;
    int timeSigNumerator = 4;
    int timeSigDenominator = 4;
    int projectKeyRootMidi = 0; // 0 = C .. 11 = B
    int projectScaleType = 0;   // Maps to ScaleType enum (0 = Natural Minor, 1 = Major, etc.)
};

} // namespace angeldaw
