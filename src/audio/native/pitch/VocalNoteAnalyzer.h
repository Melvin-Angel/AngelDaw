#pragma once

#include "PitchDetector.h"
#include "VocalPitchShifter.h"

#include <cstdint>
#include <string>
#include <vector>
#include <juce_audio_basics/juce_audio_basics.h>

namespace angeldaw {

struct VocalNoteBlob {
    std::string id;
    int64_t startSample = 0;
    int64_t endSample = 0;
    float detectedMidiPitch = 60.0f;
    float editedMidiPitch = 60.0f;
    float pitchDriftAmount = 1.0f;   // 0.0 = flat center, 1.0 = original drift
    float vibratoDepth = 1.0f;       // 0.0 .. 2.0 (1.0 = original)
    float transitionSpeedMs = 25.0f; // glide into next blob
    float formantShiftSt = 0.0f;     // -12 .. +12 st
    float gainDb = 0.0f;             // -24 .. +12 dB
    float meanRms = 0.1f;
    bool isVoiced = true;
    std::vector<float> pitchCurveCents; // per-hop (~5 ms) deviation from detectedMidiPitch
};

struct VocalAnalysisResult {
    std::vector<PitchFrame> contour;
    std::vector<VocalNoteBlob> blobs;
    int hopSamples = 240;
};

/**
 * Offline vocal note-blob segmentation and non-destructive pitch/formant renderer.
 * Designed to run on background worker threads off the audio thread.
 */
class VocalNoteAnalyzer {
public:
    static VocalAnalysisResult analyzeAudioBuffer(const juce::AudioBuffer<float>& buffer,
                                                    double sampleRate);

    static juce::AudioBuffer<float> renderTunedClip(const juce::AudioBuffer<float>& srcBuffer,
                                                    double sampleRate,
                                                    const std::vector<VocalNoteBlob>& blobs,
                                                    float globalPitchCenter01 = 0.0f,
                                                    float globalPitchDrift01 = 0.0f);
};

} // namespace angeldaw
