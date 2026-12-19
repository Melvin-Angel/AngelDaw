#pragma once

#include <algorithm>
#include <array>
#include <cstdint>

namespace angeldaw {

/**
 * Zero-allocation real-time MIDI Arpeggiator shared by AngelSynth and MidiArpeggiator.
 */
class SynthArpeggiator {
public:
    enum class Mode : int {
        Off = 0,
        Up,
        Down,
        UpDown,
        Random,
        Chord
    };

    static constexpr int kMaxHeldNotes = 16;

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(8000.0, sampleRate);
        reset();
    }

    void reset() noexcept {
        heldCount_ = 0;
        stepIdx_ = 0;
        ascending_ = true;
        sampleCounter_ = 0.0;
        gateRemaining_ = 0.0;
        lastOutputNote_ = -1;
    }

    void noteOn(int midiNote, float velocity) noexcept {
        const int n = std::clamp(midiNote, 0, 127);
        for (int i = 0; i < heldCount_; ++i) {
            if (heldNotes_[static_cast<size_t>(i)] == n) return;
        }
        if (heldCount_ < kMaxHeldNotes) {
            heldNotes_[static_cast<size_t>(heldCount_)] = n;
            heldVels_[static_cast<size_t>(heldCount_)] = std::clamp(velocity, 0.05f, 1.0f);
            ++heldCount_;
            // Keep sorted ascending for predictable Up/Down/UpDown order
            for (int i = heldCount_ - 1; i > 0; --i) {
                if (heldNotes_[static_cast<size_t>(i)] < heldNotes_[static_cast<size_t>(i - 1)]) {
                    std::swap(heldNotes_[static_cast<size_t>(i)], heldNotes_[static_cast<size_t>(i - 1)]);
                    std::swap(heldVels_[static_cast<size_t>(i)], heldVels_[static_cast<size_t>(i - 1)]);
                }
            }
        }
    }

    void noteOff(int midiNote) noexcept {
        const int n = std::clamp(midiNote, 0, 127);
        for (int i = 0; i < heldCount_; ++i) {
            if (heldNotes_[static_cast<size_t>(i)] == n) {
                for (int j = i; j < heldCount_ - 1; ++j) {
                    heldNotes_[static_cast<size_t>(j)] = heldNotes_[static_cast<size_t>(j + 1)];
                    heldVels_[static_cast<size_t>(j)] = heldVels_[static_cast<size_t>(j + 1)];
                }
                --heldCount_;
                break;
            }
        }
        if (heldCount_ == 0) {
            stepIdx_ = 0;
            ascending_ = true;
            sampleCounter_ = 0.0;
        }
    }

    int getHeldCount() const noexcept { return heldCount_; }

    struct StepEvent {
        bool emitNoteOff = false;
        int offNote = -1;
        bool emitNoteOn = false;
        int onNote = -1;
        float onVel = 0.85f;
    };

    StepEvent advance(int numSamples,
                      Mode mode,
                      double bpm,
                      double rateBeats,
                      int octaves,
                      float gate01) noexcept {
        StepEvent ev;
        if (mode == Mode::Off || numSamples <= 0) return ev;

        const double stepSec = std::max(0.01, (60.0 / std::clamp(bpm, 20.0, 300.0)) * std::max(0.0625, rateBeats));
        const double stepSamples = stepSec * sampleRate_;
        const double gateSamples = stepSamples * std::clamp(static_cast<double>(gate01), 0.1, 0.98);

        if (lastOutputNote_ >= 0 && gateRemaining_ > 0.0) {
            gateRemaining_ -= static_cast<double>(numSamples);
            if (gateRemaining_ <= 0.0) {
                ev.emitNoteOff = true;
                ev.offNote = lastOutputNote_;
                lastOutputNote_ = -1;
            }
        }

        if (heldCount_ <= 0) return ev;

        sampleCounter_ -= static_cast<double>(numSamples);
        if (sampleCounter_ <= 0.0) {
            sampleCounter_ += stepSamples;
            const int totalNotes = heldCount_ * std::clamp(octaves, 1, 4);
            int pickIdx = 0;
            if (mode == Mode::Up || mode == Mode::Chord) {
                pickIdx = stepIdx_ % totalNotes;
                stepIdx_ = (stepIdx_ + 1) % totalNotes;
            } else if (mode == Mode::Down) {
                pickIdx = (totalNotes - 1) - (stepIdx_ % totalNotes);
                stepIdx_ = (stepIdx_ + 1) % totalNotes;
            } else if (mode == Mode::UpDown) {
                if (totalNotes == 1) {
                    pickIdx = 0;
                } else {
                    pickIdx = std::clamp(stepIdx_, 0, totalNotes - 1);
                    if (ascending_) {
                        ++stepIdx_;
                        if (stepIdx_ >= totalNotes - 1) ascending_ = false;
                    } else {
                        --stepIdx_;
                        if (stepIdx_ <= 0) ascending_ = true;
                    }
                }
            } else if (mode == Mode::Random) {
                rng_ = rng_ * 1664525u + 1013904223u;
                pickIdx = static_cast<int>(rng_ % static_cast<uint32_t>(totalNotes));
            }

            const int baseIdx = pickIdx % heldCount_;
            const int oct = pickIdx / heldCount_;
            const int note = std::clamp(heldNotes_[static_cast<size_t>(baseIdx)] + oct * 12, 0, 127);

            if (lastOutputNote_ >= 0 && !ev.emitNoteOff) {
                ev.emitNoteOff = true;
                ev.offNote = lastOutputNote_;
            }
            ev.emitNoteOn = true;
            ev.onNote = note;
            ev.onVel = heldVels_[static_cast<size_t>(baseIdx)];
            lastOutputNote_ = note;
            gateRemaining_ = gateSamples;
        }
        return ev;
    }

private:
    double sampleRate_ = 44100.0;
    std::array<int, kMaxHeldNotes> heldNotes_{};
    std::array<float, kMaxHeldNotes> heldVels_{};
    int heldCount_ = 0;
    int stepIdx_ = 0;
    bool ascending_ = true;
    double sampleCounter_ = 0.0;
    double gateRemaining_ = 0.0;
    int lastOutputNote_ = -1;
    uint32_t rng_ = 0x517cc1b7u;
};

} // namespace angeldaw
