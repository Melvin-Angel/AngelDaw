#pragma once

#include <algorithm>
#include <cmath>
#include <juce_audio_processors/juce_audio_processors.h>

namespace angeldaw {

// Replaces any NaN or Inf sample with 0.0f. Allocation-free.
inline void sanitizeAudioBuffer(juce::AudioBuffer<float>& buf, int numChannels, int numSamples) noexcept {
    const int chCount = std::min(numChannels, buf.getNumChannels());
    const int smpCount = std::min(numSamples, buf.getNumSamples());
    for (int ch = 0; ch < chCount; ++ch) {
        float* data = buf.getWritePointer(ch);
        for (int i = 0; i < smpCount; ++i) {
            if (!std::isfinite(data[i])) {
                data[i] = 0.0f;
            }
        }
    }
}

// Runs a hosted plugin on a stereo audio buffer. Plugins such as ZL Equalizer / Compressor expose an
// enabled aux (sidechain) input bus; JUCE requires the processBlock buffer to contain every enabled
// bus' channels, otherwise those plugins output silence. This pads the buffer to the plugin's real
// channel count (aux input = optional sidechain source, otherwise silence) using a preallocated
// scratch buffer (>= needCh channels, >= preparedMaxBlockSize samples). Allocation-free in steady state.
inline void processHostedPlugin(juce::AudioProcessor& inst,
                                juce::AudioBuffer<float>& stereo,
                                int numSamples,
                                juce::MidiBuffer& midi,
                                juce::AudioBuffer<float>& scratch,
                                const juce::AudioBuffer<float>* sidechain = nullptr,
                                float sidechainGain = 1.0f,
                                int preparedMaxBlockSize = 0) {
    juce::ScopedNoDenormals noDenormals;

    if (numSamples <= 0 || stereo.getNumChannels() < 2) {
        return;
    }

    const int needCh = std::max({2, inst.getTotalNumInputChannels(), inst.getTotalNumOutputChannels()});
    const int scratchMaxSamples = scratch.getNumSamples();
    int maxChunk = numSamples;
    if (preparedMaxBlockSize > 0) {
        maxChunk = preparedMaxBlockSize;
    }
    if (needCh > 2 && scratch.getNumChannels() >= needCh && scratchMaxSamples > 0) {
        maxChunk = std::min(maxChunk, scratchMaxSamples);
    }
    maxChunk = std::max(1, maxChunk);

    auto processSubBlock = [&](juce::AudioBuffer<float>& subStereo,
                               int offset,
                               int chunk,
                               juce::MidiBuffer& subMidi) {
        if (needCh <= 2 || scratch.getNumChannels() < needCh || scratch.getNumSamples() < chunk) {
            inst.processBlock(subStereo, subMidi);
            sanitizeAudioBuffer(subStereo, subStereo.getNumChannels(), chunk);
            return;
        }

        for (int ch = 0; ch < 2; ++ch) {
            scratch.copyFrom(ch, 0, subStereo, ch, 0, chunk);
        }
        // Explicitly zero-clear all extra channels (2..N-1) so stale buffer contents never leak
        for (int ch = 2; ch < needCh; ++ch) {
            scratch.clear(ch, 0, chunk);
        }

        if (sidechain != nullptr && sidechain->getNumChannels() >= 2
            && sidechain->getNumSamples() >= offset + chunk
            && inst.getTotalNumInputChannels() >= 4) {
            scratch.copyFrom(2, 0, *sidechain, 0, offset, chunk);
            scratch.copyFrom(3, 0, *sidechain, 1, offset, chunk);
            if (sidechainGain != 1.0f) {
                scratch.applyGain(2, 0, chunk, sidechainGain);
                scratch.applyGain(3, 0, chunk, sidechainGain);
            }
        }

        juce::AudioBuffer<float> view(scratch.getArrayOfWritePointers(), needCh, chunk);
        inst.processBlock(view, subMidi);
        sanitizeAudioBuffer(view, needCh, chunk);

        for (int ch = 0; ch < 2; ++ch) {
            subStereo.copyFrom(ch, 0, scratch, ch, 0, chunk);
        }
    };

    if (numSamples <= maxChunk) {
        juce::AudioBuffer<float> subStereo(stereo.getArrayOfWritePointers(), 2, numSamples);
        processSubBlock(subStereo, 0, numSamples, midi);
        return;
    }

    // Sub-block chunking when numSamples > preparedMaxBlockSize
    juce::MidiBuffer chunkMidi;
    for (int offset = 0; offset < numSamples; offset += maxChunk) {
        const int chunk = std::min(maxChunk, numSamples - offset);
        float* ptrs[2] = {
            stereo.getWritePointer(0) + offset,
            stereo.getWritePointer(1) + offset
        };
        juce::AudioBuffer<float> subStereo(ptrs, 2, chunk);

        chunkMidi.clear();
        if (!midi.isEmpty()) {
            for (const auto meta : midi) {
                if (meta.samplePosition >= offset && meta.samplePosition < offset + chunk) {
                    chunkMidi.addEvent(meta.getMessage(), meta.samplePosition - offset);
                }
            }
        }
        processSubBlock(subStereo, offset, chunk, chunkMidi);
    }
}

} // namespace angeldaw
