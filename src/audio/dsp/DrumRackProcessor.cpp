#include "DrumRackProcessor.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace angeldaw {

namespace {
float dbToLin(float db) noexcept {
    return (db <= -60.0f) ? 0.0f : std::pow(10.0f, db / 20.0f);
}

SamplerVoiceParams makeDrumRowSamplerParams(int rootKeyMidi) noexcept {
    SamplerVoiceParams p;
    p.playbackMode = SamplerVoiceParams::PlaybackMode::OneShot;
    p.rootKeyMidi = rootKeyMidi;
    p.filterEnabled = false;
    p.fadeInSamples = 0;
    p.fadeOutSamples = 32;
    p.velToVol = 1.0f;
    p.gainLinear = juce::MathConstants<float>::sqrt2; // Compensate SamplerVoiceCore center-pan -3 dB
    p.pan = 0.0f;
    p.maxPolyphony = 16;
    return p;
}
} // namespace

DrumRackProcessor::SynthDrumKind DrumRackProcessor::inferSynthKind(const std::string& name, int index) noexcept {
    std::string lower = name;
    std::transform(lower.begin(), lower.end(), lower.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (lower.find("sub") != std::string::npos) return SynthDrumKind::Sub808;
    if (lower.find("kick") != std::string::npos || lower.find("808") != std::string::npos) return SynthDrumKind::Kick808;
    if (lower.find("snare") != std::string::npos || lower.find("clap") != std::string::npos) return SynthDrumKind::Snare;
    if (lower.find("open") != std::string::npos) return SynthDrumKind::OpenHat;
    if (lower.find("hat") != std::string::npos) return SynthDrumKind::ClosedHat;
    if (lower.find("perc") != std::string::npos || lower.find("rim") != std::string::npos) return SynthDrumKind::Perc;

    switch (index % 6) {
        case 0: return SynthDrumKind::Kick808;
        case 1: return SynthDrumKind::Snare;
        case 2: return SynthDrumKind::ClosedHat;
        case 3: return SynthDrumKind::OpenHat;
        case 4: return SynthDrumKind::Perc;
        default: return SynthDrumKind::Sub808;
    }
}

void DrumRackProcessor::prepare(const DrumRackModel& model,
                                double sampleRate,
                                int maxBlockSize,
                                const PluginLookupFn& pluginLookup,
                                AudioClipCache* audioCache) {
    sampleRate_ = std::max(8000.0, sampleRate);
    maxBlockSize_ = std::max(64, maxBlockSize);
    autoMapControllerPads_ = model.autoMapControllerPads;
    baseMidiNote_ = model.baseMidiNote;

    rows_.clear();
    rackFx_.clear();
    rackBuffer_.setSize(2, maxBlockSize_, false, true, false);
    pluginScratch_.setSize(16, maxBlockSize_, false, true, false);
    rackUtility_.prepare(sampleRate_, maxBlockSize_);
    rackUtility_.setParameters(model.rackUtility);

    int maxRowLatency = 0;
    for (size_t i = 0; i < model.slots.size(); ++i) {
        const auto& slot = model.slots[i];
        auto row = std::make_unique<RowRuntime>();
        row->slotId = slot.slotId;
        row->midiNote = std::clamp(slot.midiNote, 0, 127);
        row->synthKind = inferSynthKind(slot.name, static_cast<int>(i));
        row->sourceType.store(static_cast<int>(slot.sourceType), std::memory_order_relaxed);
        row->drumSynth.prepare(sampleRate_);
        row->synthModel.store(static_cast<int>(slot.drumSynth.model), std::memory_order_relaxed);
        row->synthTune.store(slot.drumSynth.tuneSemis, std::memory_order_relaxed);
        row->synthDecay.store(slot.drumSynth.decayMs, std::memory_order_relaxed);
        row->synthPunch.store(slot.drumSynth.punch, std::memory_order_relaxed);
        row->synthTone.store(slot.drumSynth.tone, std::memory_order_relaxed);
        row->synthGrit.store(slot.drumSynth.grit, std::memory_order_relaxed);
        row->synthGainDb.store(slot.drumSynth.gainDb, std::memory_order_relaxed);
        row->synthCharacter.store(slot.drumSynth.character, std::memory_order_relaxed);
        row->synthGritMode.store(slot.drumSynth.gritMode, std::memory_order_relaxed);
        row->synthStereoWidth.store(slot.drumSynth.stereoWidth, std::memory_order_relaxed);

        row->sampleStartNorm.store(slot.sampleStartNorm, std::memory_order_relaxed);
        row->sampleEndNorm.store(slot.sampleEndNorm, std::memory_order_relaxed);
        row->sampleAttackMs.store(slot.sampleAttackMs, std::memory_order_relaxed);
        row->sampleDecayMs.store(slot.sampleDecayMs, std::memory_order_relaxed);
        row->sampleReverse.store(slot.sampleReverse, std::memory_order_relaxed);
        row->layerBothSources.store(slot.layerBothSources, std::memory_order_relaxed);
        row->sendAGainLinear.store(slot.sendAGainDb <= -99.0f ? 0.0f : std::pow(10.0f, slot.sendAGainDb / 20.0f), std::memory_order_relaxed);
        row->sendBGainLinear.store(slot.sendBGainDb <= -99.0f ? 0.0f : std::pow(10.0f, slot.sendBGainDb / 20.0f), std::memory_order_relaxed);

        row->mute.store(slot.mute, std::memory_order_relaxed);
        row->solo.store(slot.solo, std::memory_order_relaxed);
        row->linearGain.store(dbToLin(slot.gainDb), std::memory_order_relaxed);
        row->pan.store(std::clamp(slot.pan, -1.0f, 1.0f), std::memory_order_relaxed);
        row->pitchSemitones.store(slot.pitchSemitones, std::memory_order_relaxed);
        row->chokeGroup = slot.chokeGroup;

        row->rowBuffer.setSize(2, maxBlockSize_, false, true, false);
        row->rowMidi.ensureSize(512);
        row->voiceCore.prepare(sampleRate_);

        if (audioCache && !slot.sampleFilePath.empty()) {
            double fileSr = sampleRate_;
            row->sampleBuffer = audioCache->getRawBuffer(slot.sampleFilePath, fileSr);
            row->sampleRate = (fileSr > 0.0) ? fileSr : sampleRate_;
            if (row->sampleBuffer && row->sampleBuffer->getNumSamples() > 0) {
                row->sampleAsset = SampleAsset::createFromBuffer(
                    *row->sampleBuffer,
                    row->sampleRate,
                    slot.name.empty() ? slot.sampleFilePath : slot.name,
                    row->midiNote);
            }
        }

        if (pluginLookup && !slot.instrumentSlotId.empty()) {
            row->instrument = pluginLookup(slot.instrumentSlotId);
        }

        int rowLat = 0;
        if (pluginLookup) {
            for (const auto& fx : slot.fxSlots) {
                auto inst = pluginLookup(fx.slotId);
                if (inst && !fx.bypassed) {
                    rowLat += std::max(0, inst->getLatencySamples());
                }
                auto rt = std::make_unique<FxSlotRuntime>();
                rt->instance = std::move(inst);
                rt->bypassed.store(fx.bypassed, std::memory_order_relaxed);
                row->rowFx.push_back(std::move(rt));
            }
        }
        maxRowLatency = std::max(maxRowLatency, rowLat);
        rows_.push_back(std::move(row));
    }

    int rackLat = 0;
    if (pluginLookup) {
        for (const auto& fx : model.rackFxSlots) {
            auto inst = pluginLookup(fx.slotId);
            if (inst && !fx.bypassed) {
                rackLat += std::max(0, inst->getLatencySamples());
            }
            auto rt = std::make_unique<FxSlotRuntime>();
            rt->instance = std::move(inst);
            rt->bypassed.store(fx.bypassed, std::memory_order_relaxed);
            rackFx_.push_back(std::move(rt));
        }
    }
    latencySamples_ = maxRowLatency + rackLat;
}

void DrumRackProcessor::allNotesOff() noexcept {
    for (auto& r : rows_) {
        if (!r) continue;
        r->voiceCore.allNotesOff();
        r->drumSynth.choke();
        for (auto& v : r->voices) {
            if (v.active && (v.chokeFadeRemaining <= 0 || v.chokeFadeRemaining > 32)) {
                v.chokeFadeRemaining = 32;
            }
        }
    }
}

void DrumRackProcessor::syncParameters(const DrumRackModel& model) noexcept {
    rackUtility_.setParameters(model.rackUtility);
    for (size_t i = 0; i < model.slots.size() && i < rows_.size(); ++i) {
        const auto& slot = model.slots[i];
        auto& row = *rows_[i];
        row.mute.store(slot.mute, std::memory_order_relaxed);
        row.solo.store(slot.solo, std::memory_order_relaxed);
        row.linearGain.store(dbToLin(slot.gainDb), std::memory_order_relaxed);
        row.pan.store(std::clamp(slot.pan, -1.0f, 1.0f), std::memory_order_relaxed);
        row.pitchSemitones.store(slot.pitchSemitones, std::memory_order_relaxed);
        row.chokeGroup = slot.chokeGroup;

        row.sourceType.store(static_cast<int>(slot.sourceType), std::memory_order_relaxed);
        row.synthModel.store(static_cast<int>(slot.drumSynth.model), std::memory_order_relaxed);
        row.synthTune.store(slot.drumSynth.tuneSemis, std::memory_order_relaxed);
        row.synthDecay.store(slot.drumSynth.decayMs, std::memory_order_relaxed);
        row.synthPunch.store(slot.drumSynth.punch, std::memory_order_relaxed);
        row.synthTone.store(slot.drumSynth.tone, std::memory_order_relaxed);
        row.synthGrit.store(slot.drumSynth.grit, std::memory_order_relaxed);
        row.synthGainDb.store(slot.drumSynth.gainDb, std::memory_order_relaxed);
        row.synthCharacter.store(slot.drumSynth.character, std::memory_order_relaxed);
        row.synthGritMode.store(slot.drumSynth.gritMode, std::memory_order_relaxed);
        row.synthStereoWidth.store(slot.drumSynth.stereoWidth, std::memory_order_relaxed);

        row.sampleStartNorm.store(slot.sampleStartNorm, std::memory_order_relaxed);
        row.sampleEndNorm.store(slot.sampleEndNorm, std::memory_order_relaxed);
        row.sampleAttackMs.store(slot.sampleAttackMs, std::memory_order_relaxed);
        row.sampleDecayMs.store(slot.sampleDecayMs, std::memory_order_relaxed);
        row.sampleReverse.store(slot.sampleReverse, std::memory_order_relaxed);
        row.layerBothSources.store(slot.layerBothSources, std::memory_order_relaxed);
        row.sendAGainLinear.store(slot.sendAGainDb <= -99.0f ? 0.0f : std::pow(10.0f, slot.sendAGainDb / 20.0f), std::memory_order_relaxed);
        row.sendBGainLinear.store(slot.sendBGainDb <= -99.0f ? 0.0f : std::pow(10.0f, slot.sendBGainDb / 20.0f), std::memory_order_relaxed);

        for (size_t f = 0; f < slot.fxSlots.size() && f < row.rowFx.size(); ++f) {
            if (row.rowFx[f]) {
                row.rowFx[f]->bypassed.store(slot.fxSlots[f].bypassed, std::memory_order_relaxed);
            }
        }
    }
    for (size_t f = 0; f < model.rackFxSlots.size() && f < rackFx_.size(); ++f) {
        if (rackFx_[f]) {
            rackFx_[f]->bypassed.store(model.rackFxSlots[f].bypassed, std::memory_order_relaxed);
        }
    }
}

void DrumRackProcessor::triggerRowVoice(RowRuntime& row, float velocity, float finePitchSemitones) noexcept {
    if (row.chokeGroup > 0) {
        for (auto& other : rows_) {
            if (!other || other->chokeGroup != row.chokeGroup || other.get() == &row) continue;
            other->voiceCore.chokeAll(row.chokeGroup);
            other->drumSynth.choke();
            for (auto& v : other->voices) {
                if (v.active && v.chokeFadeRemaining <= 0) {
                    v.chokeFadeRemaining = 64;
                }
            }
        }
    }

    const float totalSemi = row.pitchSemitones.load(std::memory_order_relaxed) + finePitchSemitones;
    const float clampedVel = std::clamp(velocity, 0.05f, 1.0f);
    const auto srcType = static_cast<PadSourceType>(row.sourceType.load(std::memory_order_relaxed));
    const bool layerBoth = row.layerBothSources.load(std::memory_order_relaxed);
    const bool triggerSample = (srcType == PadSourceType::Sample || layerBoth)
        && row.sampleAsset && row.sampleAsset->isValid() && !row.instrument;
    const bool triggerSynth = (srcType == PadSourceType::DrumSynth || layerBoth) && !row.instrument;

    if (triggerSample) {
        auto params = makeDrumRowSamplerParams(row.midiNote);
        const int64_t totalLen = row.sampleAsset->getNumSamples();
        const float sNorm = std::clamp(row.sampleStartNorm.load(std::memory_order_relaxed), 0.0f, 0.98f);
        const float eNorm = std::clamp(row.sampleEndNorm.load(std::memory_order_relaxed), sNorm + 0.01f, 1.0f);
        params.startSample = static_cast<int64_t>(sNorm * static_cast<float>(totalLen));
        params.endSample = static_cast<int64_t>(eNorm * static_cast<float>(totalLen));
        params.reverse = row.sampleReverse.load(std::memory_order_relaxed);
        params.fadeInSamples = static_cast<int>(std::max(0.0f, row.sampleAttackMs.load(std::memory_order_relaxed) * 0.001f * static_cast<float>(sampleRate_)));
        params.fadeOutSamples = static_cast<int>(std::max(16.0f, row.sampleDecayMs.load(std::memory_order_relaxed) * 0.001f * 0.15f * static_cast<float>(sampleRate_)));
        row.voiceCore.noteOn(row.sampleAsset.get(), row.midiNote, clampedVel, params, row.chokeGroup, false, totalSemi);
        if (!triggerSynth) return;
    }

    if (triggerSynth) {
        DrumSynthParams dsp;
        dsp.model = static_cast<DrumSynthModel>(std::clamp(row.synthModel.load(std::memory_order_relaxed), 0, static_cast<int>(DrumSynthModel::Count) - 1));
        dsp.tuneSemis = row.synthTune.load(std::memory_order_relaxed);
        dsp.decayMs = row.synthDecay.load(std::memory_order_relaxed);
        dsp.punch = row.synthPunch.load(std::memory_order_relaxed);
        dsp.tone = row.synthTone.load(std::memory_order_relaxed);
        dsp.grit = row.synthGrit.load(std::memory_order_relaxed);
        dsp.gainDb = row.synthGainDb.load(std::memory_order_relaxed);
        dsp.character = row.synthCharacter.load(std::memory_order_relaxed);
        dsp.gritMode = row.synthGritMode.load(std::memory_order_relaxed);
        dsp.stereoWidth = row.synthStereoWidth.load(std::memory_order_relaxed);
        row.drumSynth.trigger(dsp, clampedVel, totalSemi);
        return;
    }

    auto& v = row.voices[static_cast<size_t>(row.nextVoiceIdx)];
    row.nextVoiceIdx = (row.nextVoiceIdx + 1) % static_cast<int>(row.voices.size());

    v.active = true;
    v.readPos = 0.0;
    v.rateRatio = (row.sampleRate / sampleRate_) * std::pow(2.0, static_cast<double>(totalSemi) / 12.0);
    v.velocity = clampedVel;
    v.finePitchSemitones = totalSemi;
    v.ageSec = 0.0;
    v.phase = 0.0;
    v.chokeFadeRemaining = 0;
}

void DrumRackProcessor::renderRowVoices(RowRuntime& row, int numSamples) noexcept {
    if (!row.instrument) {
        if (row.voiceCore.getActiveVoiceCount() > 0 && row.sampleAsset && row.sampleAsset->isValid()) {
            const auto params = makeDrumRowSamplerParams(row.midiNote);
            MusicalContext ctx;
            ctx.sampleRate = sampleRate_;
            row.voiceCore.renderBlock(row.rowBuffer, 0, numSamples, params, ctx);
        }
        if (row.drumSynth.isActive()) {
            row.drumSynth.renderBlock(row.rowBuffer, 0, numSamples, true);
        }
        return;
    }

    float* L = row.rowBuffer.getWritePointer(0);
    float* R = row.rowBuffer.getWritePointer(1);
    const double dt = 1.0 / sampleRate_;

    // Built-in synthesized drum voices when no sample or hosted instrument is loaded
    const double pitchMult = std::pow(2.0, static_cast<double>(row.pitchSemitones.load(std::memory_order_relaxed)) / 12.0);
    for (auto& v : row.voices) {
        if (!v.active) continue;
        const double voicePitch = std::pow(2.0, static_cast<double>(v.finePitchSemitones) / 12.0);
        for (int i = 0; i < numSamples; ++i) {
            v.ageSec += dt;
            float s = 0.0f;
            float env = 0.0f;

            switch (row.synthKind) {
                case SynthDrumKind::Kick808: {
                    const double f = (52.0 * voicePitch) * (1.0 + 2.6 * std::exp(-v.ageSec * 42.0));
                    v.phase += f * dt;
                    env = static_cast<float>(std::exp(-v.ageSec * 5.2));
                    s = static_cast<float>(std::tanh(1.8 * std::sin(2.0 * juce::MathConstants<double>::pi * v.phase))) * env;
                    break;
                }
                case SynthDrumKind::Sub808: {
                    const double f = 46.0 * voicePitch;
                    v.phase += f * dt;
                    env = static_cast<float>(std::exp(-v.ageSec * 2.4));
                    s = static_cast<float>(std::tanh(1.3 * std::sin(2.0 * juce::MathConstants<double>::pi * v.phase))) * env;
                    break;
                }
                case SynthDrumKind::Snare: {
                    v.rng = v.rng * 1664525u + 1013904223u;
                    const float noise = (static_cast<float>(v.rng >> 16) / 32768.0f) - 1.0f;
                    v.phase += (185.0 * voicePitch) * dt;
                    const float body = static_cast<float>(std::sin(2.0 * juce::MathConstants<double>::pi * v.phase) * std::exp(-v.ageSec * 24.0));
                    env = static_cast<float>(std::exp(-v.ageSec * 14.0));
                    s = (0.55f * body + 0.45f * noise * env);
                    break;
                }
                case SynthDrumKind::ClosedHat: {
                    v.rng = v.rng * 1664525u + 1013904223u;
                    const float noise = (static_cast<float>(v.rng >> 16) / 32768.0f) - 1.0f;
                    env = static_cast<float>(std::exp(-v.ageSec * 42.0));
                    s = noise * env * 0.65f;
                    break;
                }
                case SynthDrumKind::OpenHat: {
                    v.rng = v.rng * 1664525u + 1013904223u;
                    const float noise = (static_cast<float>(v.rng >> 16) / 32768.0f) - 1.0f;
                    env = static_cast<float>(std::exp(-v.ageSec * 8.5));
                    s = noise * env * 0.65f;
                    break;
                }
                case SynthDrumKind::Perc: {
                    const double f = 320.0 * pitchMult * voicePitch * (1.0 + 0.8 * std::exp(-v.ageSec * 50.0));
                    v.phase += f * dt;
                    env = static_cast<float>(std::exp(-v.ageSec * 18.0));
                    s = static_cast<float>(std::sin(2.0 * juce::MathConstants<double>::pi * v.phase)) * env * 0.7f;
                    break;
                }
            }

            if (v.chokeFadeRemaining > 0) {
                s *= static_cast<float>(v.chokeFadeRemaining) / 64.0f;
                --v.chokeFadeRemaining;
                if (v.chokeFadeRemaining == 0) v.active = false;
            }
            if (env < 0.0005f) {
                v.active = false;
                break;
            }

            const float out = s * v.velocity * 0.45f;
            L[i] += out;
            R[i] += out;
        }
    }
}

int DrumRackProcessor::findRowIndexForLiveNote(int incomingMidiNote) const noexcept {
    for (size_t i = 0; i < rows_.size(); ++i) {
        if (rows_[i] && rows_[i]->midiNote == incomingMidiNote) {
            return static_cast<int>(i);
        }
    }
    if (!autoMapControllerPads_ || rows_.empty()) return -1;
    const int n = static_cast<int>(rows_.size());
    if (incomingMidiNote < baseMidiNote_) {
        return ((incomingMidiNote % n) + n) % n;
    }
    return (incomingMidiNote - baseMidiNote_) % n;
}

void DrumRackProcessor::processBlock(juce::AudioBuffer<float>& outBuffer,
                                     const juce::MidiBuffer& liveOrTrackMidi,
                                     const std::vector<DrumNoteEvent>* scheduledNotes,
                                     int64_t playheadSample,
                                     bool isPlaying,
                                     int numSamples) noexcept {
    const int n = std::min({ numSamples, maxBlockSize_, outBuffer.getNumSamples(), rackBuffer_.getNumSamples() });
    if (n <= 0 || outBuffer.getNumChannels() < 2) return;

    rackBuffer_.clear(0, n);

    bool anySolo = false;
    for (const auto& r : rows_) {
        if (r && r->solo.load(std::memory_order_relaxed)) {
            anySolo = true;
            break;
        }
    }

    const int64_t blockEnd = playheadSample + n;

    for (auto& rowPtr : rows_) {
        if (!rowPtr) continue;
        auto& row = *rowPtr;

        row.rowBuffer.clear(0, n);
        row.rowMidi.clear();

        // Trigger scheduled notes on this row
        if (isPlaying && scheduledNotes) {
            for (const auto& note : *scheduledNotes) {
                if (note.pitch == row.midiNote && note.startSample >= playheadSample && note.startSample < blockEnd) {
                    const int pos = static_cast<int>(note.startSample - playheadSample);
                    if (row.instrument) {
                        row.rowMidi.addEvent(juce::MidiMessage::noteOn(1, row.midiNote, note.velocity), pos);
                    } else {
                        triggerRowVoice(row, note.velocity, note.finePitchSemitones);
                    }
                }
            }
        }

        // Trigger live MIDI events on this row (with auto-map controller pad support)
        for (const auto meta : liveOrTrackMidi) {
            const auto msg = meta.getMessage();
            if (msg.isNoteOn() || msg.isNoteOff()) {
                const int targetIdx = findRowIndexForLiveNote(msg.getNoteNumber());
                if (targetIdx >= 0 && rows_[static_cast<size_t>(targetIdx)].get() == &row) {
                    if (msg.isNoteOn()) {
                        if (row.instrument) {
                            auto mapped = juce::MidiMessage::noteOn(msg.getChannel(), row.midiNote, msg.getVelocity());
                            row.rowMidi.addEvent(mapped, std::clamp(meta.samplePosition, 0, n - 1));
                        } else {
                            triggerRowVoice(row, msg.getFloatVelocity(), 0.0f);
                        }
                    } else if (row.instrument && msg.isNoteOff()) {
                        auto mapped = juce::MidiMessage::noteOff(msg.getChannel(), row.midiNote, msg.getVelocity());
                        row.rowMidi.addEvent(mapped, std::clamp(meta.samplePosition, 0, n - 1));
                    }
                }
            }
        }

        if (row.instrument) {
            juce::AudioBuffer<float> sub(row.rowBuffer.getArrayOfWritePointers(), 2, n);
            processHostedPlugin(*row.instrument, sub, n, row.rowMidi, pluginScratch_);
        } else {
            renderRowVoices(row, n);
        }

        // Per-row FX chain (isolated to this row's stream)
        juce::AudioBuffer<float> rowSub(row.rowBuffer.getArrayOfWritePointers(), 2, n);
        for (auto& fx : row.rowFx) {
            if (fx && fx->instance && !fx->bypassed.load(std::memory_order_relaxed)) {
                processHostedPlugin(*fx->instance, rowSub, n, row.rowMidi, pluginScratch_);
            }
        }

        const bool muted = row.mute.load(std::memory_order_relaxed) || (anySolo && !row.solo.load(std::memory_order_relaxed));
        if (!muted) {
            const float gain = row.linearGain.load(std::memory_order_relaxed);
            const float pan = std::clamp(row.pan.load(std::memory_order_relaxed), -1.0f, 1.0f);
            const float angle = (pan + 1.0f) * 0.25f * juce::MathConstants<float>::pi;
            const float gL = std::cos(angle) * juce::MathConstants<float>::sqrt2 * gain;
            const float gR = std::sin(angle) * juce::MathConstants<float>::sqrt2 * gain;

            rackBuffer_.addFrom(0, 0, row.rowBuffer, 0, 0, n, gL);
            rackBuffer_.addFrom(1, 0, row.rowBuffer, 1, 0, n, gR);
        }
    }

    // Rack-wide FX chain
    juce::AudioBuffer<float> rackSub(rackBuffer_.getArrayOfWritePointers(), 2, n);
    juce::MidiBuffer emptyMidi;
    for (auto& fx : rackFx_) {
        if (fx && fx->instance && !fx->bypassed.load(std::memory_order_relaxed)) {
            processHostedPlugin(*fx->instance, rackSub, n, emptyMidi, pluginScratch_);
        }
    }

    // Rack-wide Utility
    rackUtility_.processBlock(rackBuffer_, n);

    outBuffer.addFrom(0, 0, rackBuffer_, 0, 0, n);
    outBuffer.addFrom(1, 0, rackBuffer_, 1, 0, n);
}

} // namespace angeldaw
