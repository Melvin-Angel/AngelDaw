#include "VocalNoteAnalyzer.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

VocalAnalysisResult VocalNoteAnalyzer::analyzeAudioBuffer(const juce::AudioBuffer<float>& buffer,
                                                          double sampleRate) {
    VocalAnalysisResult res;
    const double sr = std::max(8000.0, sampleRate);
    const int numSamples = buffer.getNumSamples();
    const int numCh = buffer.getNumChannels();
    if (numSamples <= 0 || numCh <= 0) return res;

    // Mix down to mono for pitch analysis
    std::vector<float> mono(static_cast<size_t>(numSamples), 0.0f);
    for (int i = 0; i < numSamples; ++i) {
        float s = 0.0f;
        for (int ch = 0; ch < numCh; ++ch) s += buffer.getSample(ch, i);
        mono[static_cast<size_t>(i)] = s / static_cast<float>(numCh);
    }

    PitchDetector detector;
    detector.prepare(sr, PitchDetector::WindowMode::HighPrecision);
    const int winSize = detector.getWindowSize();
    const int hop = std::max(64, static_cast<int>(sr * 0.005)); // ~5 ms hop
    res.hopSamples = hop;

    for (int pos = 0; pos + winSize <= numSamples; pos += hop) {
        res.contour.push_back(detector.detectFrame(mono.data() + pos, winSize));
    }
    if (res.contour.empty()) return res;

    // Segment voiced frames into VocalNoteBlobs
    const int nFrames = static_cast<int>(res.contour.size());
    int blobCounter = 1;
    int i = 0;
    while (i < nFrames) {
        if (!res.contour[static_cast<size_t>(i)].isVoiced) {
            ++i;
            continue;
        }

        const int startFrame = i;
        float anchorMidi = res.contour[static_cast<size_t>(i)].midiFloat;
        int endFrame = i;
        int pitchJumpRun = 0;

        for (int j = i + 1; j < nFrames; ++j) {
            const auto& f = res.contour[static_cast<size_t>(j)];
            if (!f.isVoiced) {
                // Allow tiny 1-frame voiced dip
                if (j + 1 < nFrames && res.contour[static_cast<size_t>(j + 1)].isVoiced &&
                    std::abs(res.contour[static_cast<size_t>(j + 1)].midiFloat - anchorMidi) < 0.75f) {
                    endFrame = j;
                    continue;
                }
                break;
            }
            if (std::abs(f.midiFloat - anchorMidi) > 0.70f) {
                ++pitchJumpRun;
                if (pitchJumpRun >= 3) {
                    endFrame = j - pitchJumpRun;
                    break;
                }
            } else {
                pitchJumpRun = 0;
                anchorMidi = 0.85f * anchorMidi + 0.15f * f.midiFloat;
            }
            endFrame = j;
        }

        if (endFrame - startFrame >= 4) { // >= ~20 ms voiced note
            std::vector<float> pitches;
            pitches.reserve(static_cast<size_t>(endFrame - startFrame + 1));
            double rmsSum = 0.0;
            for (int k = startFrame; k <= endFrame; ++k) {
                const auto& f = res.contour[static_cast<size_t>(k)];
                if (f.isVoiced) pitches.push_back(f.midiFloat);
                rmsSum += static_cast<double>(f.rms);
            }
            if (!pitches.empty()) {
                std::vector<float> sorted = pitches;
                std::sort(sorted.begin(), sorted.end());
                const float medianMidi = sorted[sorted.size() / 2];

                VocalNoteBlob blob;
                blob.id = "blob_" + std::to_string(blobCounter++);
                blob.startSample = static_cast<int64_t>(startFrame) * hop;
                blob.endSample = std::min<int64_t>(numSamples, static_cast<int64_t>(endFrame + 1) * hop);
                blob.detectedMidiPitch = medianMidi;
                blob.editedMidiPitch = medianMidi;
                blob.meanRms = static_cast<float>(rmsSum / static_cast<double>(endFrame - startFrame + 1));
                blob.isVoiced = true;
                blob.pitchCurveCents.reserve(static_cast<size_t>(endFrame - startFrame + 1));
                for (int k = startFrame; k <= endFrame; ++k) {
                    const auto& f = res.contour[static_cast<size_t>(k)];
                    const float cents = f.isVoiced ? ((f.midiFloat - medianMidi) * 100.0f) : 0.0f;
                    blob.pitchCurveCents.push_back(std::clamp(cents, -250.0f, 250.0f));
                }
                res.blobs.push_back(std::move(blob));
            }
        }

        i = std::max(i + 1, endFrame + 1);
    }

    return res;
}

juce::AudioBuffer<float> VocalNoteAnalyzer::renderTunedClip(const juce::AudioBuffer<float>& srcBuffer,
                                                            double sampleRate,
                                                            const std::vector<VocalNoteBlob>& blobs,
                                                            float globalPitchCenter01,
                                                            float globalPitchDrift01) {
    const int numSamples = srcBuffer.getNumSamples();
    const int numCh = srcBuffer.getNumChannels();
    juce::AudioBuffer<float> out(srcBuffer);
    if (numSamples <= 0 || numCh <= 0 || blobs.empty()) return out;

    const double sr = std::max(8000.0, sampleRate);
    VocalPitchShifter shifter;
    shifter.prepare(sr, 256);
    shifter.setQualityMode(VocalPitchShifter::QualityMode::Standard);
    const int latency = shifter.getLatencySamples();

    // Render with latency pre-roll/post-roll compensation
    const int blkSize = 128;
    juce::AudioBuffer<float> work(numCh, blkSize);
    juce::AudioBuffer<float> paddedOut(numCh, numSamples + latency);
    paddedOut.clear();

    const float centerBlend = std::clamp(globalPitchCenter01, 0.0f, 1.0f);
    const float driftReduce = std::clamp(globalPitchDrift01, 0.0f, 1.0f);

    size_t blobIdx = 0;
    float currentRatio = 1.0f;

    for (int pos = 0; pos < numSamples + latency; pos += blkSize) {
        const int n = std::min(blkSize, (numSamples + latency) - pos);
        work.clear();
        for (int ch = 0; ch < numCh; ++ch) {
            const int avail = std::max(0, std::min(n, numSamples - pos));
            if (avail > 0) {
                work.copyFrom(ch, 0, srcBuffer, ch, pos, avail);
            }
        }

        // Advance blob pointer
        while (blobIdx < blobs.size() && blobs[blobIdx].endSample <= pos) {
            ++blobIdx;
        }

        bool voiced = false;
        float f0Hz = 220.0f;
        float targetRatio = 1.0f;
        float formantSt = 0.0f;
        float gainLin = 1.0f;
        float glideMs = 25.0f;

        if (blobIdx < blobs.size()) {
            const auto& b = blobs[blobIdx];
            if (pos >= b.startSample && pos < b.endSample && b.isVoiced) {
                voiced = true;
                f0Hz = PitchDetector::midiToHz(b.detectedMidiPitch);

                const float snappedTarget = std::round(b.editedMidiPitch);
                const float effEditedMidi = b.editedMidiPitch + centerBlend * (snappedTarget - b.editedMidiPitch);

                // Base shift from detected pitch to edited pitch
                float deltaSemis = effEditedMidi - b.detectedMidiPitch;

                // Apply drift/vibrato straightening if pitchCurveCents is present
                if (!b.pitchCurveCents.empty()) {
                    const float progress = static_cast<float>(pos - b.startSample) /
                                           static_cast<float>(std::max<int64_t>(1, b.endSample - b.startSample));
                    const size_t cIdx = std::min(b.pitchCurveCents.size() - 1,
                                                 static_cast<size_t>(progress * static_cast<float>(b.pitchCurveCents.size())));
                    const float origDevSemis = b.pitchCurveCents[cIdx] * 0.01f;
                    const float effDrift = std::clamp(b.pitchDriftAmount * (1.0f - driftReduce) * b.vibratoDepth, 0.0f, 2.0f);
                    deltaSemis += origDevSemis * (effDrift - 1.0f);
                }

                targetRatio = std::pow(2.0f, std::clamp(deltaSemis, -24.0f, 24.0f) / 12.0f);
                formantSt = b.formantShiftSt;
                gainLin = juce::Decibels::decibelsToGain(std::clamp(b.gainDb, -24.0f, 12.0f));
                glideMs = b.transitionSpeedMs;
            }
        }

        const float blockAlpha = 1.0f - std::exp(-static_cast<float>(n) / std::max(8.0f, glideMs * 0.001f * static_cast<float>(sr)));
        currentRatio += blockAlpha * (targetRatio - currentRatio);

        shifter.processBlock(work, n, f0Hz, currentRatio, formantSt, true, voiced, !voiced);

        if (std::abs(gainLin - 1.0f) > 1.0e-4f) {
            work.applyGain(0, n, gainLin);
        }

        for (int ch = 0; ch < numCh; ++ch) {
            paddedOut.copyFrom(ch, pos, work, ch, 0, n);
        }
    }

    // Copy latency-aligned output back
    for (int ch = 0; ch < numCh; ++ch) {
        out.copyFrom(ch, 0, paddedOut, ch, latency, numSamples);
    }
    return out;
}

} // namespace angeldaw
