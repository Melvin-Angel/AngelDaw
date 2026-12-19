#pragma once

#include "../synths/SynthArpeggiator.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <juce_audio_basics/juce_audio_basics.h>

namespace angeldaw {

// =============================================================================
// 1. Live MIDI Arpeggiator FX
// =============================================================================
class MidiArpeggiatorFx {
public:
    SynthArpeggiator::Mode mode = SynthArpeggiator::Mode::Up;
    double rateBeats = 0.25; // 1/16
    int octaves = 1;
    float gate01 = 0.65f;

    void prepare(double sampleRate) noexcept { arp_.prepare(sampleRate); }
    void reset() noexcept { arp_.reset(); }

    void processBlock(juce::MidiBuffer& midi, int numSamples, double bpm) noexcept {
        if (mode == SynthArpeggiator::Mode::Off || numSamples <= 0) return;

        for (const auto meta : midi) {
            const auto msg = meta.getMessage();
            if (msg.isNoteOn()) arp_.noteOn(msg.getNoteNumber(), msg.getFloatVelocity());
            else if (msg.isNoteOff()) arp_.noteOff(msg.getNoteNumber());
            else if (msg.isAllNotesOff() || msg.isAllSoundOff()) arp_.reset();
        }
        midi.clear();

        const auto ev = arp_.advance(numSamples, mode, bpm, rateBeats, octaves, gate01);
        if (ev.emitNoteOff && ev.offNote >= 0) {
            midi.addEvent(juce::MidiMessage::noteOff(1, ev.offNote), 0);
        }
        if (ev.emitNoteOn && ev.onNote >= 0) {
            midi.addEvent(juce::MidiMessage::noteOn(1, ev.onNote, ev.onVel), std::min(1, numSamples - 1));
        }
    }

private:
    SynthArpeggiator arp_;
};

// =============================================================================
// 2. Live MIDI Note Repeat FX (Trap Hi-Hat Roll / Pad Repeat)
// =============================================================================
class MidiNoteRepeatFx {
public:
    bool enabled = true;
    double rateBeats = 0.25;     // 1/16 default (use 1/6 for 1/24T, 0.125 for 1/32)
    float gate01 = 0.55f;
    float velocityRamp = 0.0f;   // per-hit delta -0.25..+0.25

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(8000.0, sampleRate);
        reset();
    }

    void reset() noexcept {
        activeNote_ = -1;
        curVel_ = 0.8f;
        sampleCounter_ = 0.0;
        gateRemaining_ = 0.0;
        noteSounding_ = false;
    }

    void processBlock(juce::MidiBuffer& midi, int numSamples, double bpm) noexcept {
        if (!enabled || numSamples <= 0) return;
        const double stepSamples = std::max(64.0, (60.0 / std::clamp(bpm, 20.0, 300.0)) * std::max(0.0625, rateBeats) * sampleRate_);
        const double gateSamples = stepSamples * std::clamp(static_cast<double>(gate01), 0.1, 0.95);

        for (const auto meta : midi) {
            const auto msg = meta.getMessage();
            if (msg.isNoteOn()) {
                activeNote_ = msg.getNoteNumber();
                curVel_ = std::clamp(msg.getFloatVelocity(), 0.05f, 1.0f);
                sampleCounter_ = 0.0; // fire immediately on next advance
            } else if (msg.isNoteOff() && msg.getNoteNumber() == activeNote_) {
                activeNote_ = -1;
            }
        }
        midi.clear();

        if (noteSounding_ && gateRemaining_ > 0.0) {
            gateRemaining_ -= static_cast<double>(numSamples);
            if (gateRemaining_ <= 0.0) {
                midi.addEvent(juce::MidiMessage::noteOff(1, activeNote_ >= 0 ? activeNote_ : lastNote_), 0);
                noteSounding_ = false;
            }
        }

        if (activeNote_ >= 0) {
            sampleCounter_ -= static_cast<double>(numSamples);
            if (sampleCounter_ <= 0.0) {
                sampleCounter_ += stepSamples;
                if (noteSounding_) {
                    midi.addEvent(juce::MidiMessage::noteOff(1, lastNote_), 0);
                }
                midi.addEvent(juce::MidiMessage::noteOn(1, activeNote_, curVel_), 0);
                lastNote_ = activeNote_;
                noteSounding_ = true;
                gateRemaining_ = gateSamples;
                curVel_ = std::clamp(curVel_ + velocityRamp, 0.05f, 1.0f);
            }
        }
    }

private:
    double sampleRate_ = 44100.0;
    int activeNote_ = -1;
    int lastNote_ = 60;
    float curVel_ = 0.8f;
    double sampleCounter_ = 0.0;
    double gateRemaining_ = 0.0;
    bool noteSounding_ = false;
};

// =============================================================================
// 3. Live MIDI Echo FX (Tempo-Synced Note Delays w/ Pitch & Velocity Decay)
// =============================================================================
class MidiEchoFx {
public:
    static constexpr int kMaxScheduled = 128;

    bool enabled = true;
    double delayBeats = 0.5;   // 1/8
    int repeats = 3;
    float velocityDecay = 0.68f;
    int pitchStepSemis = 0;

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(8000.0, sampleRate);
        reset();
    }

    void reset() noexcept {
        for (auto& e : queue_) e.active = false;
    }

    void processBlock(juce::MidiBuffer& midi, int numSamples, double bpm) noexcept {
        if (!enabled || numSamples <= 0) return;
        const int64_t delaySamples = std::max<int64_t>(64, static_cast<int64_t>(
            (60.0 / std::clamp(bpm, 20.0, 300.0)) * std::max(0.0625, delayBeats) * sampleRate_));

        for (const auto meta : midi) {
            const auto msg = meta.getMessage();
            if (msg.isNoteOn()) {
                float vel = msg.getFloatVelocity();
                int pitch = msg.getNoteNumber();
                for (int r = 1; r <= std::clamp(repeats, 0, 8); ++r) {
                    vel *= std::clamp(velocityDecay, 0.1f, 0.99f);
                    pitch = std::clamp(pitch + pitchStepSemis, 0, 127);
                    schedule(pitch, vel, true, delaySamples * r + meta.samplePosition);
                    schedule(pitch, 0.0f, false, delaySamples * r + meta.samplePosition + std::max<int64_t>(64, delaySamples / 2));
                }
            }
        }

        for (auto& e : queue_) {
            if (!e.active) continue;
            if (e.samplesRemaining < numSamples) {
                const int pos = static_cast<int>(std::clamp<int64_t>(e.samplesRemaining, 0, numSamples - 1));
                if (e.isNoteOn) midi.addEvent(juce::MidiMessage::noteOn(1, e.note, e.velocity), pos);
                else midi.addEvent(juce::MidiMessage::noteOff(1, e.note), pos);
                e.active = false;
            } else {
                e.samplesRemaining -= numSamples;
            }
        }
    }

private:
    struct ScheduledEvent {
        bool active = false;
        bool isNoteOn = false;
        int note = 60;
        float velocity = 0.8f;
        int64_t samplesRemaining = 0;
    };

    void schedule(int note, float vel, bool isOn, int64_t samples) noexcept {
        for (auto& e : queue_) {
            if (!e.active) {
                e = { true, isOn, note, vel, samples };
                return;
            }
        }
    }

    double sampleRate_ = 44100.0;
    std::array<ScheduledEvent, kMaxScheduled> queue_{};
};

// =============================================================================
// 4. Live MIDI Chord + Strum FX
// =============================================================================
class MidiChordStrumFx {
public:
    enum class ChordPreset : int { Off = 0, Major, Minor, Maj7, Min7, Sus2 };

    ChordPreset preset = ChordPreset::Min7;
    float strumMs = 12.0f;      // 0..120 ms offset per voice
    float velocitySlope = -0.05f;

    void prepare(double sampleRate) noexcept { sampleRate_ = std::max(8000.0, sampleRate); }

    void processBlock(juce::MidiBuffer& midi, int numSamples) noexcept {
        if (preset == ChordPreset::Off || numSamples <= 0) return;

        std::array<int, 4> intervals{ 0, 0, 0, 0 };
        int count = 1;
        switch (preset) {
            case ChordPreset::Major: intervals = { 0, 4, 7, 0 }; count = 3; break;
            case ChordPreset::Minor: intervals = { 0, 3, 7, 0 }; count = 3; break;
            case ChordPreset::Maj7:  intervals = { 0, 4, 7, 11 }; count = 4; break;
            case ChordPreset::Min7:  intervals = { 0, 3, 7, 10 }; count = 4; break;
            case ChordPreset::Sus2:  intervals = { 0, 2, 7, 0 }; count = 3; break;
            default: break;
        }

        const int strumSamples = static_cast<int>(std::max(0.0f, strumMs) * 0.001 * sampleRate_);
        juce::MidiBuffer out;
        for (const auto meta : midi) {
            const auto msg = meta.getMessage();
            if (msg.isNoteOn() || msg.isNoteOff()) {
                for (int i = 0; i < count; ++i) {
                    const int p = std::clamp(msg.getNoteNumber() + intervals[static_cast<size_t>(i)], 0, 127);
                    const int pos = std::clamp(meta.samplePosition + i * strumSamples, 0, numSamples - 1);
                    if (msg.isNoteOn()) {
                        const float v = std::clamp(msg.getFloatVelocity() + static_cast<float>(i) * velocitySlope, 0.05f, 1.0f);
                        out.addEvent(juce::MidiMessage::noteOn(msg.getChannel(), p, v), pos);
                    } else {
                        out.addEvent(juce::MidiMessage::noteOff(msg.getChannel(), p), pos);
                    }
                }
            } else {
                out.addEvent(msg, meta.samplePosition);
            }
        }
        midi.swapWith(out);
    }

private:
    double sampleRate_ = 44100.0;
};

} // namespace angeldaw
