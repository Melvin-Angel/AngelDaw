#pragma once

#include "AudioGraphBuilder.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>
#include <juce_audio_basics/juce_audio_basics.h>

namespace angeldaw {

/**
 * Header-only, zero-allocation translator that converts FL-style slide notes
 * in a track's RuntimeMidiNote list into sample-accurate MIDI pitch-bend
 * messages for VST3 / external instruments.
 */
struct MidiSlideTranslator {
    static int semitonesToPitchWheel(double semitones, float bendRangeSemitones) noexcept {
        const double range = std::max(1.0, static_cast<double>(bendRangeSemitones));
        const double norm = std::clamp(semitones / range, -1.0, 1.0);
        const double scale = (norm >= 0.0) ? 8191.0 : 8192.0;
        return std::clamp(static_cast<int>(std::llround(8192.0 + norm * scale)), 0, 16383);
    }

    static const RuntimeMidiNote* findParentNote(const std::vector<RuntimeMidiNote>& notes,
                                                 const RuntimeMidiNote& slideNote) noexcept {
        const RuntimeMidiNote* best = nullptr;
        for (const auto& candidate : notes) {
            if (candidate.slide) continue;
            if (candidate.startSample <= slideNote.startSample && candidate.endSample > slideNote.startSample) {
                if (!best || candidate.startSample >= best->startSample) {
                    best = &candidate;
                }
            }
        }
        return best;
    }

    static bool hasOverlappingSlide(const std::vector<RuntimeMidiNote>& notes,
                                    const RuntimeMidiNote& parentNote) noexcept {
        for (const auto& n : notes) {
            if (n.slide && n.startSample >= parentNote.startSample && n.startSample < parentNote.endSample) {
                return true;
            }
        }
        return false;
    }

    static double computeStartOffsetSemitones(const std::vector<RuntimeMidiNote>& notes,
                                              const RuntimeMidiNote& parentNote,
                                              const RuntimeMidiNote& targetSlide) noexcept {
        const double parentPitch = static_cast<double>(parentNote.pitch) + static_cast<double>(parentNote.finePitchSemitones);
        double curOffset = 0.0;
        int64_t curStart = parentNote.startSample - 1;
        const RuntimeMidiNote* curSlide = nullptr;

        // Walk any preceding slide notes on this parent in chronological order (zero-alloc)
        for (int guard = 0; guard < 64; ++guard) {
            const RuntimeMidiNote* nextSlide = nullptr;
            for (const auto& n : notes) {
                if (!n.slide || &n == &targetSlide) continue;
                if (n.startSample < parentNote.startSample || n.startSample >= parentNote.endSample) continue;
                if (n.startSample > targetSlide.startSample) continue;
                if (n.startSample > curStart || (n.startSample == curStart && curSlide != nullptr && &n > curSlide)) {
                    if (n.startSample == targetSlide.startSample && &n >= &targetSlide) continue;
                    if (!nextSlide || n.startSample < nextSlide->startSample ||
                        (n.startSample == nextSlide->startSample && &n < nextSlide)) {
                        nextSlide = &n;
                    }
                }
            }
            if (!nextSlide) break;

            const double nextTarget = (static_cast<double>(nextSlide->pitch) + static_cast<double>(nextSlide->finePitchSemitones)) - parentPitch;
            const int64_t evalSample = targetSlide.startSample;
            const int64_t dur = std::max<int64_t>(1, nextSlide->endSample - nextSlide->startSample);
            const double t = std::clamp(static_cast<double>(evalSample - nextSlide->startSample) / static_cast<double>(dur), 0.0, 1.0);
            curOffset = curOffset + (nextTarget - curOffset) * t;
            curStart = nextSlide->startSample;
            curSlide = nextSlide;
        }
        return curOffset;
    }

    static void translateBlock(const std::vector<RuntimeMidiNote>& notes,
                               int64_t blockStartSample,
                               int64_t blockEndSample,
                               juce::MidiBuffer& outMidi,
                               std::array<bool, 128>* activeScheduledNotes = nullptr,
                               float bendRangeSemitones = 12.0f,
                               int midiChannel = 1,
                               int pitchBendStepSamples = 8) noexcept {
        if (blockEndSample <= blockStartSample) return;
        const int step = std::max(1, pitchBendStepSamples);

        for (const auto& note : notes) {
            if (!note.slide) {
                const int pitch = std::clamp(note.pitch, 0, 127);
                if (note.startSample >= blockStartSample && note.startSample < blockEndSample) {
                    const int pos = static_cast<int>(note.startSample - blockStartSample);
                    outMidi.addEvent(juce::MidiMessage::noteOn(midiChannel, pitch, note.velocity), pos);
                    if (activeScheduledNotes) {
                        (*activeScheduledNotes)[static_cast<size_t>(pitch)] = true;
                    }
                }
                if (note.endSample >= blockStartSample && note.endSample < blockEndSample) {
                    const int pos = static_cast<int>(note.endSample - blockStartSample);
                    if (hasOverlappingSlide(notes, note)) {
                        outMidi.addEvent(juce::MidiMessage::pitchWheel(midiChannel, 8192), pos);
                    }
                    outMidi.addEvent(juce::MidiMessage::noteOff(midiChannel, pitch), pos);
                    if (activeScheduledNotes) {
                        (*activeScheduledNotes)[static_cast<size_t>(pitch)] = false;
                    }
                }
                continue;
            }

            // Slide note: emit pitchWheel glide across [slideStart, slideEnd)
            if (note.endSample <= blockStartSample || note.startSample >= blockEndSample) {
                continue;
            }
            const RuntimeMidiNote* parent = findParentNote(notes, note);
            if (!parent) continue;

            const double parentPitch = static_cast<double>(parent->pitch) + static_cast<double>(parent->finePitchSemitones);
            const double targetOffset = (static_cast<double>(note.pitch) + static_cast<double>(note.finePitchSemitones)) - parentPitch;
            const double startOffset = computeStartOffsetSemitones(notes, *parent, note);
            const int64_t dur = std::max<int64_t>(1, note.endSample - note.startSample);

            const int64_t overlapStart = std::max(blockStartSample, note.startSample);
            const int64_t overlapEnd = std::min(blockEndSample, note.endSample);

            int lastWheel = -1;
            for (int64_t s = overlapStart; s < overlapEnd; s += step) {
                const double t = std::clamp(static_cast<double>(s - note.startSample) / static_cast<double>(dur), 0.0, 1.0);
                const double curSemi = startOffset + (targetOffset - startOffset) * t;
                const int wheelVal = semitonesToPitchWheel(curSemi, bendRangeSemitones);
                if (wheelVal != lastWheel) {
                    const int pos = static_cast<int>(s - blockStartSample);
                    outMidi.addEvent(juce::MidiMessage::pitchWheel(midiChannel, wheelVal), pos);
                    lastWheel = wheelVal;
                }
            }

            if (note.endSample >= blockStartSample && note.endSample < blockEndSample) {
                const int finalWheel = semitonesToPitchWheel(targetOffset, bendRangeSemitones);
                if (finalWheel != lastWheel) {
                    const int pos = static_cast<int>(note.endSample - blockStartSample);
                    outMidi.addEvent(juce::MidiMessage::pitchWheel(midiChannel, finalWheel), pos);
                }
            }
        }
    }
};

} // namespace angeldaw
