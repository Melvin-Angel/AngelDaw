#include "FallbackSynth.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace angeldaw {

namespace {

double midiPitchToFreq(int note, float finePitchSemitones) noexcept {
    const double semi = static_cast<double>(note) + static_cast<double>(finePitchSemitones);
    return 440.0 * std::pow(2.0, (semi - 69.0) / 12.0);
}

} // namespace

FallbackVoiceType FallbackSynth::inferVoiceType(const std::string& trackName) {
    std::string lower = trackName;
    std::transform(lower.begin(), lower.end(), lower.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (lower.find("808") != std::string::npos || lower.find("kick") != std::string::npos || lower.find("bass") != std::string::npos) {
        return FallbackVoiceType::Bass808;
    }
    if (lower.find("snare") != std::string::npos || lower.find("clap") != std::string::npos) {
        return FallbackVoiceType::Snare;
    }
    if (lower.find("hat") != std::string::npos || lower.find("perc") != std::string::npos) {
        return FallbackVoiceType::HiHat;
    }
    return FallbackVoiceType::PolyKeys;
}

void FallbackSynth::prepare(double sampleRate) noexcept {
    sampleRate_ = std::max(8000.0, sampleRate);
    reset();
}

void FallbackSynth::reset() noexcept {
    sustainDown_ = false;
    pitchBendSemitones_ = 0.0f;
    for (auto& v : voices_) {
        v.active = false;
        v.env = 0.0f;
        v.sliding = false;
        v.sustained = false;
    }
}

void FallbackSynth::allNotesOff() noexcept {
    sustainDown_ = false;
    for (auto& v : voices_) {
        if (v.active) {
            v.releasing = true;
            v.sustained = false;
        }
    }
}

void FallbackSynth::noteOn(int note, float velocity) noexcept {
    noteOnDetailed(note, velocity, 0.0f, 0.0f);
}

void FallbackSynth::noteOnDetailed(int note, float velocity, float pan, float finePitchSemitones) noexcept {
    if (voiceType_ == FallbackVoiceType::Bass808) {
        for (auto& v : voices_) {
            v.active = false;
            v.env = 0.0f;
            v.sliding = false;
            v.sustained = false;
        }
    }

    Voice* target = nullptr;
    for (auto& v : voices_) {
        if (!v.active) {
            target = &v;
            break;
        }
    }
    if (!target) target = &voices_[0];

    const double f = midiPitchToFreq(note, finePitchSemitones);
    target->active = true;
    target->midiNote = note;
    target->velocity = std::clamp(velocity, 0.0f, 1.0f);
    target->pan = std::clamp(pan, -1.0f, 1.0f);
    target->phase = 0.0;
    target->freq = f;
    target->startFreq = f;
    target->targetFreq = f;
    target->slideDurationSec = 0.0;
    target->slideElapsedSec = 0.0;
    target->sliding = false;
    target->ageSec = 0.0;
    target->releasing = false;
    target->sustained = false;
    target->env = 0.0f;
}

void FallbackSynth::triggerSlide(int targetPitch, float finePitchSemitones, double durationSec) noexcept {
    const double dstFreq = midiPitchToFreq(targetPitch, finePitchSemitones);
    const double dur = std::max(0.005, durationSec);
    for (auto& v : voices_) {
        if (v.active && !v.releasing) {
            v.startFreq = std::max(20.0, v.freq);
            v.targetFreq = std::max(20.0, dstFreq);
            v.slideDurationSec = dur;
            v.slideElapsedSec = 0.0;
            v.sliding = true;
        }
    }
}

void FallbackSynth::noteOff(int note) noexcept {
    for (auto& v : voices_) {
        if (v.active && v.midiNote == note && !v.releasing) {
            if (sustainDown_) {
                v.sustained = true;
            } else {
                v.releasing = true;
            }
        }
    }
}

void FallbackSynth::setSustainPedal(bool down) noexcept {
    sustainDown_ = down;
    if (!down) {
        for (auto& v : voices_) {
            if (v.active && v.sustained) {
                v.sustained = false;
                v.releasing = true;
            }
        }
    }
}

void FallbackSynth::setPitchBendNorm(float bendMinusOneToPlusOne) noexcept {
    pitchBendSemitones_ = std::clamp(bendMinusOneToPlusOne, -1.0f, 1.0f) * 2.0f;
}

void FallbackSynth::renderRange(juce::AudioBuffer<float>& buffer, int startSample, int numSamples) noexcept {
    const int endSample = std::min(startSample + numSamples, buffer.getNumSamples());
    if (startSample >= endSample || buffer.getNumChannels() == 0) return;

    float* left = buffer.getWritePointer(0);
    float* right = (buffer.getNumChannels() > 1) ? buffer.getWritePointer(1) : nullptr;
    const double dt = 1.0 / sampleRate_;

    for (int i = startSample; i < endSample; ++i) {
        float mixL = 0.0f;
        float mixR = 0.0f;

        for (auto& v : voices_) {
            if (!v.active) continue;
            v.ageSec += dt;

            if (v.sliding && v.slideDurationSec > 0.0) {
                v.slideElapsedSec += dt;
                const double t = std::clamp(v.slideElapsedSec / v.slideDurationSec, 0.0, 1.0);
                // Exponential pitch glide feels musically linear in semitones
                v.freq = v.startFreq * std::pow(v.targetFreq / std::max(10.0, v.startFreq), t);
                if (t >= 1.0) {
                    v.freq = v.targetFreq;
                    v.sliding = false;
                }
            }

            float sample = 0.0f;
            if (voiceType_ == FallbackVoiceType::Bass808) {
                const double pitchDrop = 1.0 + 2.2 * std::exp(-v.ageSec * 45.0);
                const double bendFactor = std::pow(2.0, static_cast<double>(pitchBendSemitones_) / 12.0);
                const double instFreq = std::max(20.0, v.freq * bendFactor) * pitchDrop;
                v.phase += instFreq * dt;
                if (v.phase >= 1.0) v.phase -= std::floor(v.phase);
                sample = static_cast<float>(std::tanh(1.6 * std::sin(2.0 * juce::MathConstants<double>::pi * v.phase)));
                if (!v.releasing) {
                    const float bodyEnv = 0.72f + 0.28f * static_cast<float>(std::exp(-v.ageSec * 8.0));
                    v.env = std::min(bodyEnv, v.env + static_cast<float>(dt * 500.0));
                } else {
                    v.env *= static_cast<float>(std::exp(-dt / 0.045));
                    if (v.env < 0.0005f) v.active = false;
                }
            } else if (voiceType_ == FallbackVoiceType::Snare) {
                v.rng = v.rng * 1664525u + 1013904223u;
                const float noise = (static_cast<float>(v.rng >> 16) / 32768.0f) - 1.0f;
                v.phase += 185.0 * dt;
                const float body = static_cast<float>(std::sin(2.0 * juce::MathConstants<double>::pi * v.phase) * std::exp(-v.ageSec * 22.0));
                sample = 0.55f * body + 0.45f * noise * static_cast<float>(std::exp(-v.ageSec * 16.0));
                v.env = static_cast<float>(std::exp(-v.ageSec * 14.0));
                if (v.env < 0.0005f) v.active = false;
            } else if (voiceType_ == FallbackVoiceType::HiHat) {
                v.rng = v.rng * 1664525u + 1013904223u;
                const float noise = (static_cast<float>(v.rng >> 16) / 32768.0f) - 1.0f;
                sample = noise;
                v.env = static_cast<float>(std::exp(-v.ageSec * 38.0));
                if (v.env < 0.0005f) v.active = false;
            } else {
                v.phase += v.freq * std::pow(2.0, static_cast<double>(pitchBendSemitones_) / 12.0) * dt;
                if (v.phase >= 1.0) v.phase -= 1.0;
                const float fundamental = static_cast<float>(std::sin(2.0 * juce::MathConstants<double>::pi * v.phase));
                const float tri = static_cast<float>(2.0 * std::abs(2.0 * v.phase - 1.0) - 1.0);
                sample = 0.65f * fundamental + 0.25f * tri;
                if (!v.releasing) {
                    v.env = std::min(1.0f, v.env + static_cast<float>(dt * 120.0));
                } else {
                    v.env *= 0.996f;
                    if (v.env < 0.0005f) v.active = false;
                }
            }

            const float monoVal = sample * v.env * v.velocity * 0.25f;
            const float angle = (v.pan + 1.0f) * 0.25f * juce::MathConstants<float>::pi;
            const float gL = std::cos(angle) * juce::MathConstants<float>::sqrt2;
            const float gR = std::sin(angle) * juce::MathConstants<float>::sqrt2;
            mixL += monoVal * gL;
            mixR += monoVal * gR;
        }

        left[i] += mixL;
        if (right) right[i] += mixR;
    }
}

void FallbackSynth::processBlock(juce::AudioBuffer<float>& buffer, const juce::MidiBuffer& midi, int numSamples) noexcept {
    const int n = std::min(numSamples, buffer.getNumSamples());
    if (n <= 0 || buffer.getNumChannels() == 0) return;

    int cursor = 0;
    for (const auto meta : midi) {
        const int eventSample = std::clamp(meta.samplePosition, 0, n);
        if (eventSample > cursor) {
            renderRange(buffer, cursor, eventSample - cursor);
            cursor = eventSample;
        }
        const auto msg = meta.getMessage();
        if (msg.isNoteOn()) noteOn(msg.getNoteNumber(), msg.getFloatVelocity());
        else if (msg.isNoteOff()) noteOff(msg.getNoteNumber());
        else if (msg.isController() && msg.getControllerNumber() == 64) {
            setSustainPedal(msg.getControllerValue() >= 64);
        } else if (msg.isPitchWheel()) {
            const float norm = (static_cast<float>(msg.getPitchWheelValue()) - 8192.0f) / 8192.0f;
            setPitchBendNorm(norm);
        } else if (msg.isAllNotesOff() || msg.isAllSoundOff()) reset();
    }
    if (cursor < n) {
        renderRange(buffer, cursor, n - cursor);
    }
}

} // namespace angeldaw
