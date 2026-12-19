#include "SamplerVoiceCore.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

namespace {
constexpr float kPi    = 3.14159265358979323846f;
constexpr float kTwoPi = 6.28318530717958647692f;
} // namespace

void SamplerVoiceCore::prepare(double hostSampleRate) noexcept {
    sampleRate_ = std::max(8000.0, hostSampleRate);
    reset();
}

void SamplerVoiceCore::reset() noexcept {
    for (auto& v : voices_) {
        v = Voice{};
    }
    for (auto& p : playheads_) {
        p.store(-1.0f, std::memory_order_relaxed);
    }
    lfoPhase_ = 0.0;
    lfoShValue_ = 0.0f;
    lfo2Phase_ = 0.0;
    lfo2ShValue_ = 0.0f;
}

float SamplerVoiceCore::AdsrState::nextSample(double sr, float aMs, float dMs, float sus, float rMs) noexcept {
    const float s = std::clamp(sus, 0.0f, 1.0f);
    switch (stage) {
        case Stage::Idle:
            level = 0.0f;
            return 0.0f;
        case Stage::Attack: {
            const float step = 1.0f / std::max(1.0f, static_cast<float>(aMs * 0.001 * sr));
            level += step;
            if (level >= 1.0f) {
                level = 1.0f;
                stage = Stage::Decay;
            }
            return level;
        }
        case Stage::Decay: {
            const float coeff = 1.0f - std::exp(-4.6f / std::max(1.0f, static_cast<float>(dMs * 0.001 * sr)));
            level += coeff * (s - level);
            if (std::abs(level - s) < 1e-4f) {
                level = s;
                stage = Stage::Sustain;
            }
            return level;
        }
        case Stage::Sustain:
            level = s;
            return level;
        case Stage::Release: {
            const float coeff = 1.0f - std::exp(-4.6f / std::max(1.0f, static_cast<float>(rMs * 0.001 * sr)));
            level -= coeff * level;
            if (level < 1e-5f) {
                level = 0.0f;
                stage = Stage::Idle;
            }
            return level;
        }
    }
    return 0.0f;
}

void SamplerVoiceCore::ZdfSvf::process(float x, float g, float k, int type, float& out) noexcept {
    const float a1 = 1.0f / (1.0f + g * (g + k));
    const float a2 = g * a1;
    const float a3 = g * a2;
    const float v3 = x - ic2eq;
    const float v1 = a1 * ic1eq + a2 * v3;
    const float v2 = ic2eq + a2 * ic1eq + a3 * v3;
    ic1eq = 2.0f * v1 - ic1eq;
    ic2eq = 2.0f * v2 - ic2eq;

    const float lp = v2;
    const float bp = v1;
    const float hp = x - k * v1 - v2;

    switch (type) {
        case 0: // Lp12
        case 1: // Lp24 (2nd stage runs outside)
            out = lp;
            break;
        case 2: // Hp12
        case 3: // Hp24
            out = hp;
            break;
        case 4: // Bp12
            out = bp;
            break;
        case 5: // Notch
            out = lp + hp;
            break;
        default:
            out = lp;
            break;
    }
}

float SamplerVoiceCore::readHermite(const float* data, int numSamples, double pos) noexcept {
    if (!data || numSamples <= 0) return 0.0f;
    const double clamped = std::clamp(pos, 0.0, static_cast<double>(numSamples - 1));
    const int i1 = static_cast<int>(clamped);
    const float frac = static_cast<float>(clamped - static_cast<double>(i1));

    const int i0 = std::max(0, i1 - 1);
    const int i2 = std::min(numSamples - 1, i1 + 1);
    const int i3 = std::min(numSamples - 1, i1 + 2);

    const float y0 = data[i0];
    const float y1 = data[i1];
    const float y2 = data[i2];
    const float y3 = data[i3];

    const float c0 = y1;
    const float c1 = 0.5f * (y2 - y0);
    const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
    const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
    return ((c3 * frac + c2) * frac + c1) * frac + c0;
}

void SamplerVoiceCore::noteOn(const SampleAsset* asset,
                              int midiNote,
                              float velocity,
                              const SamplerVoiceParams& params,
                              int chokeGroup,
                              bool isSlideNote,
                              float finePitchSemitones) noexcept {
    if (!asset || !asset->isValid()) return;

    // Mono / Legato glide or Slide note handling
    if ((params.monoLegato || isSlideNote)) {
        for (auto& v : voices_) {
            if (v.active && !v.choking && v.ampEnv.stage != AdsrState::Stage::Idle) {
                v.targetPitchMidi = static_cast<double>(midiNote) + static_cast<double>(finePitchSemitones);
                const float gMs = isSlideNote ? std::max(25.0f, params.glideMs) : params.glideMs;
                v.glideCoeff = (gMs > 0.5f)
                    ? (1.0 - std::exp(-1.0 / (gMs * 0.001 * sampleRate_)))
                    : 1.0;
                if (!isSlideNote) {
                    v.midiNote = midiNote;
                    v.velocity = std::clamp(velocity, 0.01f, 1.0f);
                }
                return;
            }
        }
    }

    if (chokeGroup > 0) {
        chokeAll(chokeGroup);
    }

    // Find free or oldest voice within maxPolyphony
    const int limit = std::clamp(params.maxPolyphony, 1, kMaxVoices);
    int chosenIdx = -1;
    uint64_t oldestAge = UINT64_MAX;
    int oldestIdx = 0;

    for (int i = 0; i < limit; ++i) {
        if (!voices_[static_cast<size_t>(i)].active) {
            chosenIdx = i;
            break;
        }
        if (voices_[static_cast<size_t>(i)].age < oldestAge) {
            oldestAge = voices_[static_cast<size_t>(i)].age;
            oldestIdx = i;
        }
    }
    if (chosenIdx < 0) chosenIdx = oldestIdx;

    auto& v = voices_[static_cast<size_t>(chosenIdx)];
    v = Voice{};
    v.active = true;
    v.asset = asset;
    v.midiNote = midiNote;
    v.chokeGroup = chokeGroup;
    v.velocity = std::clamp(velocity, 0.01f, 1.0f);
    v.currentPitchMidi = static_cast<double>(midiNote) + static_cast<double>(finePitchSemitones);
    v.targetPitchMidi = v.currentPitchMidi;
    v.glideCoeff = 1.0;
    v.age = ++voiceCounter_;

    const int n = asset->getNumSamples();
    int s0 = std::clamp(params.startSample, 0, n - 1);
    int s1 = (params.endSample > s0 && params.endSample <= n) ? params.endSample : n;
    if (params.velToStart > 0.001f && s1 - s0 > 64) {
        const int offset = static_cast<int>((1.0f - v.velocity) * params.velToStart * 0.25f * static_cast<float>(s1 - s0));
        s0 = std::clamp(s0 + offset, 0, s1 - 2);
    }

    v.startBound = s0;
    v.endBound = s1;
    v.reverse = params.reverse;
    v.fixedPitch = params.fixedPitch;
    v.mode = params.playbackMode;
    v.loopMode = params.loopMode;
    v.loopStart = std::clamp(params.loopStartSample, s0, s1 - 2);
    v.loopEnd = (params.loopEndSample > v.loopStart && params.loopEndSample <= s1) ? params.loopEndSample : s1;
    v.loopXfade = std::clamp(params.loopCrossfadeSamples, 0, std::max(0, (v.loopEnd - v.loopStart) / 3));

    v.readPos = v.reverse ? static_cast<double>(v.endBound - 1) : static_cast<double>(v.startBound);
    v.grainPhase = 0.0;
    v.grainBasePos0 = v.readPos;
    v.grainBasePos1 = v.readPos;
    v.pingPongBack = false;

    v.ampEnv.trigger();
    v.filtEnv.trigger();
    v.pitchEnvLevel = 1.0f;
    v.pitchEnvCoeff = std::exp(-4.6f / std::max(1.0f, static_cast<float>(params.pitchEnvDecayMs * 0.001 * sampleRate_)));
}

void SamplerVoiceCore::noteOff(int midiNote, const SamplerVoiceParams& params) noexcept {
    for (auto& v : voices_) {
        if (!v.active) continue;
        if (v.midiNote == midiNote && v.mode != SamplerVoiceParams::PlaybackMode::OneShot) {
            v.ampEnv.release();
            v.filtEnv.release();
        }
    }
    juce::ignoreUnused(params);
}

void SamplerVoiceCore::chokeAll(int chokeGroup) noexcept {
    for (auto& v : voices_) {
        if (!v.active) continue;
        if (chokeGroup < 0 || v.chokeGroup == chokeGroup) {
            v.choking = true;
        }
    }
}

void SamplerVoiceCore::allNotesOff() noexcept {
    for (auto& v : voices_) {
        if (v.active) {
            v.ampEnv.release();
            v.filtEnv.release();
        }
    }
}

int SamplerVoiceCore::getActiveVoiceCount() const noexcept {
    int count = 0;
    for (const auto& v : voices_) {
        if (v.active) ++count;
    }
    return count;
}

void SamplerVoiceCore::copyPlayheads(std::array<float, kMaxPlayheadTelemetry>& dst) const noexcept {
    for (int i = 0; i < kMaxPlayheadTelemetry; ++i) {
        dst[static_cast<size_t>(i)] = playheads_[static_cast<size_t>(i)].load(std::memory_order_relaxed);
    }
}

void SamplerVoiceCore::renderBlock(juce::AudioBuffer<float>& outBuffer,
                                   int startSample,
                                   int numSamples,
                                   const SamplerVoiceParams& params,
                                   const MusicalContext& ctx) noexcept {
    if (numSamples <= 0 || outBuffer.getNumChannels() <= 0) return;

    float* outL = outBuffer.getWritePointer(0) + startSample;
    float* outR = (outBuffer.getNumChannels() > 1) ? (outBuffer.getWritePointer(1) + startSample) : outL;

    const double sr = sampleRate_;
    const double bpm = std::clamp(ctx.bpm, 20.0, 300.0);
    const double lfoHz = params.lfoSync
        ? ((bpm / 60.0) / std::max(0.0625, static_cast<double>(params.lfoBeats)))
        : std::clamp(static_cast<double>(params.lfoRateHz), 0.05, 40.0);
    const double lfoInc = lfoHz / sr;

    const double lfo2Hz = params.lfo2Sync
        ? ((bpm / 60.0) / std::max(0.0625, static_cast<double>(params.lfo2Beats)))
        : std::clamp(static_cast<double>(params.lfo2RateHz), 0.05, 40.0);
    const double lfo2Inc = lfo2Hz / sr;

    auto evalLfo = [](SamplerVoiceParams::LfoShape shape, double phase, float shVal) noexcept -> float {
        switch (shape) {
            case SamplerVoiceParams::LfoShape::Sine:
                return std::sin(static_cast<float>(phase) * kTwoPi);
            case SamplerVoiceParams::LfoShape::Tri:
                return 1.0f - 4.0f * std::abs(static_cast<float>(phase) - 0.5f);
            case SamplerVoiceParams::LfoShape::Saw:
                return 2.0f * static_cast<float>(phase) - 1.0f;
            case SamplerVoiceParams::LfoShape::Square:
                return (phase < 0.5) ? 1.0f : -1.0f;
            case SamplerVoiceParams::LfoShape::SampleHold:
                return shVal;
        }
        return 0.0f;
    };

    const float panAngle = (std::clamp(params.pan, -1.0f, 1.0f) + 1.0f) * 0.25f * kPi;
    const float panGainL = std::cos(panAngle);
    const float panGainR = std::sin(panAngle);

    for (int s = 0; s < numSamples; ++s) {
        // Compute global LFO 1 & LFO 2 samples
        const float lfoVal = evalLfo(params.lfoShape, lfoPhase_, lfoShValue_);
        lfoPhase_ += lfoInc;
        if (lfoPhase_ >= 1.0) {
            lfoPhase_ -= 1.0;
            rngState_ ^= rngState_ << 13;
            rngState_ ^= rngState_ >> 17;
            rngState_ ^= rngState_ << 5;
            lfoShValue_ = static_cast<float>(static_cast<int32_t>(rngState_)) * 4.6566128730773926e-10f;
        }

        const float lfo2Val = evalLfo(params.lfo2Shape, lfo2Phase_, lfo2ShValue_);
        lfo2Phase_ += lfo2Inc;
        if (lfo2Phase_ >= 1.0) {
            lfo2Phase_ -= 1.0;
            rngState_ ^= rngState_ << 13;
            rngState_ ^= rngState_ >> 17;
            rngState_ ^= rngState_ << 5;
            lfo2ShValue_ = static_cast<float>(static_cast<int32_t>(rngState_)) * 4.6566128730773926e-10f;
        }

        const float lfoMod = lfoVal * params.lfoDepth;
        const float lfo2Mod = lfo2Val * params.lfo2Depth;
        const float lfoPitch = (params.lfoTarget == SamplerVoiceParams::LfoTarget::Pitch ? lfoMod : 0.0f)
                             + (params.lfo2Target == SamplerVoiceParams::LfoTarget::Pitch ? lfo2Mod : 0.0f);
        const float lfoFilter = (params.lfoTarget == SamplerVoiceParams::LfoTarget::Filter ? lfoMod : 0.0f)
                              + (params.lfo2Target == SamplerVoiceParams::LfoTarget::Filter ? lfo2Mod : 0.0f);
        const float lfoVol = (params.lfoTarget == SamplerVoiceParams::LfoTarget::Volume ? lfoMod : 0.0f)
                           + (params.lfo2Target == SamplerVoiceParams::LfoTarget::Volume ? lfo2Mod : 0.0f);
        const float lfoPan = (params.lfoTarget == SamplerVoiceParams::LfoTarget::Pan ? lfoMod : 0.0f)
                           + (params.lfo2Target == SamplerVoiceParams::LfoTarget::Pan ? lfo2Mod : 0.0f);
        float mixL = 0.0f;
        float mixR = 0.0f;

        for (auto& v : voices_) {
            if (!v.active || !v.asset || !v.asset->isValid()) continue;

            if (v.choking) {
                v.chokeFadeGain -= 0.008f;
                if (v.chokeFadeGain <= 0.0f) {
                    v.active = false;
                    continue;
                }
            }

            // Glide
            v.currentPitchMidi += v.glideCoeff * (v.targetPitchMidi - v.currentPitchMidi);
            v.pitchEnvLevel *= v.pitchEnvCoeff;

            double semitones = (v.fixedPitch ? 0.0 : (v.currentPitchMidi - static_cast<double>(params.rootKeyMidi)))
                             + static_cast<double>(params.transposeSemitones)
                             + static_cast<double>(params.detuneCents * 0.01f)
                             + static_cast<double>(params.pitchBendSemitones)
                             + static_cast<double>(params.pitchEnvAmtSt * v.pitchEnvLevel);
            semitones += static_cast<double>(lfoPitch * 12.0f);
            semitones = std::clamp(semitones, -48.0, 48.0);
            const double srRatio = v.asset->sampleRate / sr;
            const double pitchRatio = std::pow(2.0, semitones / 12.0);
            const bool warping = (params.warpMode != SamplerVoiceParams::WarpMode::Repitch);
            const double tempoRatio = warping ? std::clamp(bpm / std::max(20.0, static_cast<double>(params.sourceBpm)), 0.25, 4.0) : 1.0;
            const double rateRatio = warping ? (srRatio * tempoRatio) : (srRatio * pitchRatio);

            const int assetLen = v.asset->getNumSamples();
            const float* srcL = v.asset->buffer.getReadPointer(0);
            const float* srcR = v.asset->buffer.getNumChannels() > 1 ? v.asset->buffer.getReadPointer(1) : srcL;

            float sampL = 0.0f;
            float sampR = 0.0f;
            if (!warping) {
                sampL = readHermite(srcL, assetLen, v.readPos);
                sampR = readHermite(srcR, assetLen, v.readPos);
            } else {
                // Zero-allocation dual-grain Hann-windowed pitch-independent warp engine
                const double grainSamples = (params.warpMode == SamplerVoiceParams::WarpMode::Beats)
                    ? std::max(256.0, sr * 0.045)
                    : std::max(512.0, sr * 0.080);
                const double grainInc = 1.0 / grainSamples;
                const double p0 = v.grainPhase;
                const double p1 = (p0 + 0.5 >= 1.0) ? (p0 - 0.5) : (p0 + 0.5);
                if (p0 < grainInc * 1.001) {
                    v.grainBasePos0 = v.readPos;
                }
                if (p1 < grainInc * 1.001) {
                    v.grainBasePos1 = v.readPos;
                }
                const float w0 = 0.5f - 0.5f * std::cos(static_cast<float>(p0) * kTwoPi);
                const float w1 = 0.5f - 0.5f * std::cos(static_cast<float>(p1) * kTwoPi);
                const double readShift = (v.reverse ? -1.0 : 1.0) * srRatio * pitchRatio;
                const double pos0 = v.grainBasePos0 + p0 * grainSamples * readShift;
                const double pos1 = v.grainBasePos1 + p1 * grainSamples * readShift;
                sampL = w0 * readHermite(srcL, assetLen, pos0) + w1 * readHermite(srcL, assetLen, pos1);
                sampR = w0 * readHermite(srcR, assetLen, pos0) + w1 * readHermite(srcR, assetLen, pos1);
                v.grainPhase += grainInc;
                if (v.grainPhase >= 1.0) v.grainPhase -= 1.0;
            }

            // Equal-power loop crossfade near loop end
            if (v.loopMode == SamplerVoiceParams::LoopMode::Forward && v.loopXfade > 4 &&
                v.readPos >= static_cast<double>(v.loopEnd - v.loopXfade)) {
                const float t = static_cast<float>((v.readPos - static_cast<double>(v.loopEnd - v.loopXfade)) / static_cast<double>(v.loopXfade));
                const float gOut = std::cos(t * 0.5f * kPi);
                const float gIn  = std::sin(t * 0.5f * kPi);
                const double wrapPos = static_cast<double>(v.loopStart) + (v.readPos - static_cast<double>(v.loopEnd - v.loopXfade));
                sampL = sampL * gOut + readHermite(srcL, assetLen, wrapPos) * gIn;
                sampR = sampR * gOut + readHermite(srcR, assetLen, wrapPos) * gIn;
            }

            // Envelopes
            float env = 1.0f;
            if (v.mode == SamplerVoiceParams::PlaybackMode::OneShot) {
                // Smooth fade-in / fade-out on bounds
                const double distStart = v.reverse ? (static_cast<double>(v.endBound - 1) - v.readPos) : (v.readPos - static_cast<double>(v.startBound));
                const double distEnd   = v.reverse ? (v.readPos - static_cast<double>(v.startBound)) : (static_cast<double>(v.endBound - 1) - v.readPos);
                if (params.fadeInSamples > 1 && distStart < params.fadeInSamples) {
                    env *= static_cast<float>(std::clamp(distStart / params.fadeInSamples, 0.0, 1.0));
                }
                if (params.fadeOutSamples > 1 && distEnd < params.fadeOutSamples) {
                    env *= static_cast<float>(std::clamp(distEnd / params.fadeOutSamples, 0.0, 1.0));
                }
            } else {
                env = v.ampEnv.nextSample(sr, params.ampAttackMs, params.ampDecayMs, params.ampSustain, params.ampReleaseMs);
                if (v.ampEnv.stage == AdsrState::Stage::Idle) {
                    v.active = false;
                    continue;
                }
            }

            const float fEnv = v.filtEnv.nextSample(sr, params.filtAttackMs, params.filtDecayMs, params.filtSustain, params.filtReleaseMs);

            // Per-voice ZDF Filter
            if (params.filterEnabled) {
                if (params.filterDriveDb > 0.05f) {
                    const float dg = std::pow(10.0f, params.filterDriveDb / 20.0f);
                    sampL = std::tanh(sampL * dg);
                    sampR = std::tanh(sampR * dg);
                }
                float cut = params.filterCutoffHz;
                cut *= std::pow(2.0f, (params.filtEnvAmt * fEnv * 5.0f));
                cut *= std::pow(2.0f, (params.velToFilter * v.velocity * 3.0f));
                if (params.filterKeyTrack > 0.01f) {
                    cut *= std::pow(2.0f, params.filterKeyTrack * static_cast<float>(v.midiNote - 60) / 12.0f);
                }
                cut *= std::pow(2.0f, lfoFilter * 3.0f);
                cut = std::clamp(cut, 20.0f, static_cast<float>(sr * 0.45));
                const float g = std::tan(kPi * cut / static_cast<float>(sr));
                const float k = std::clamp(2.0f - 1.85f * params.filterRes, 0.1f, 2.0f);
                const int ft = static_cast<int>(params.filterType);

                v.svf1L.process(sampL, g, k, ft, sampL);
                v.svf1R.process(sampR, g, k, ft, sampR);
                if (ft == 1 || ft == 3) { // 24 dB
                    v.svf2L.process(sampL, g, k, ft, sampL);
                    v.svf2R.process(sampR, g, k, ft, sampR);
                }
            }

            const float velGain = 1.0f - params.velToVol + params.velToVol * v.velocity;
            float amp = env * velGain * params.gainLinear * v.chokeFadeGain;
            if (std::abs(lfoVol) > 1e-5f) {
                amp *= std::max(0.0f, 1.0f + lfoVol * 0.5f);
            }

            float vPanL = panGainL;
            float vPanR = panGainR;
            if (std::abs(lfoPan) > 1e-5f) {
                const float p = std::clamp(params.pan + lfoPan, -1.0f, 1.0f);
                const float a = (p + 1.0f) * 0.25f * kPi;
                vPanL = std::cos(a);
                vPanR = std::sin(a);
            }

            mixL += sampL * amp * vPanL;
            mixR += sampR * amp * vPanR;

            // Advance readPos
            if (v.loopMode == SamplerVoiceParams::LoopMode::Off) {
                v.readPos += v.reverse ? -rateRatio : rateRatio;
                if ((!v.reverse && v.readPos >= static_cast<double>(v.endBound)) ||
                    (v.reverse && v.readPos < static_cast<double>(v.startBound))) {
                    v.active = false;
                }
            } else if (v.loopMode == SamplerVoiceParams::LoopMode::Forward) {
                v.readPos += v.reverse ? -rateRatio : rateRatio;
                const double loopLen = std::max(2.0, static_cast<double>(v.loopEnd - v.loopStart));
                if (!v.reverse && v.readPos >= static_cast<double>(v.loopEnd)) {
                    v.readPos = static_cast<double>(v.loopStart) + std::fmod(v.readPos - static_cast<double>(v.loopStart), loopLen);
                } else if (v.reverse && v.readPos < static_cast<double>(v.loopStart)) {
                    v.readPos = static_cast<double>(v.loopEnd - 1);
                }
            } else { // PingPong
                v.readPos += (v.pingPongBack ? -rateRatio : rateRatio);
                if (!v.pingPongBack && v.readPos >= static_cast<double>(v.loopEnd - 1)) {
                    v.readPos = static_cast<double>(v.loopEnd - 1);
                    v.pingPongBack = true;
                } else if (v.pingPongBack && v.readPos <= static_cast<double>(v.loopStart)) {
                    v.readPos = static_cast<double>(v.loopStart);
                    v.pingPongBack = false;
                }
            }
        }

        outL[s] += std::isfinite(mixL) ? mixL : 0.0f;
        if (outBuffer.getNumChannels() > 1) {
            outR[s] += std::isfinite(mixR) ? mixR : 0.0f;
        }
    }

    // Update lock-free playhead telemetry
    int phIdx = 0;
    for (const auto& v : voices_) {
        if (phIdx >= kMaxPlayheadTelemetry) break;
        if (v.active && v.asset && v.asset->getNumSamples() > 0) {
            const float norm = static_cast<float>(v.readPos / static_cast<double>(v.asset->getNumSamples()));
            playheads_[static_cast<size_t>(phIdx++)].store(std::clamp(norm, 0.0f, 1.0f), std::memory_order_relaxed);
        }
    }
    while (phIdx < kMaxPlayheadTelemetry) {
        playheads_[static_cast<size_t>(phIdx++)].store(-1.0f, std::memory_order_relaxed);
    }
}

} // namespace angeldaw
