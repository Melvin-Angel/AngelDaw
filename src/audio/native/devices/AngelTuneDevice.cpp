#include "AngelTuneDevice.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

juce::AudioProcessorValueTreeState::ParameterLayout AngelTuneDevice::createParameterLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    auto pctRange = juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f);

    // First 4 surfaced in NativeDeviceStripView
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"retune_ms", 1}, "Retune Speed",
        juce::NormalisableRange<float>(0.0f, 400.0f, 0.5f, 0.35f), 25.0f,
        juce::AudioParameterFloatAttributes().withLabel("ms")));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"flex_tune", 1}, "Flex-Tune", pctRange, 25.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"humanize", 1}, "Humanize", pctRange, 30.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"formant_st", 1}, "Formant",
        juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("st")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"smoothing", 1}, "Smoothing", pctRange, 20.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));
    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"preserve_formants", 1}, "Preserve Formants", true));

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"quality_mode", 1}, "Quality Mode",
        juce::StringArray{"Low Latency", "Standard"}, 1));

    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"follow_project_key", 1}, "Follow Project Key", true));
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"key_root", 1}, "Key",
        juce::StringArray{"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"}, 0));
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"scale_type", 1}, "Scale",
        juce::StringArray{"Chromatic", "Major", "Natural Minor", "Harmonic Minor", "Dorian", "Mixolydian", "Pentatonic Maj", "Pentatonic Min"}, 2));

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"octave", 1}, "Octave",
        juce::StringArray{"-1 Oct", "0", "+1 Oct"}, 1));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"transpose", 1}, "Transpose",
        juce::NormalisableRange<float>(-12.0f, 12.0f, 1.0f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("st")));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"detune", 1}, "Detune",
        juce::NormalisableRange<float>(-50.0f, 50.0f, 0.5f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("ct")));

    static const char* kNoteNames[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    for (int i = 0; i < 12; ++i) {
        layout.add(std::make_unique<juce::AudioParameterBool>(
            juce::ParameterID{"note_" + juce::String(i), 1},
            juce::String("Note ") + kNoteNames[i], true));
    }

    addStandardMixOutputParams(layout, 100.0f, 0.0f);
    return layout;
}

AngelTuneDevice::AngelTuneDevice()
    : NativeDeviceBase(createParameterLayout(), false, true) {
    pRetuneMs_  = registerSmoothedParam("retune_ms", 0.015);
    pFlexTune_  = registerSmoothedParam("flex_tune", 0.015);
    pHumanize_  = registerSmoothedParam("humanize", 0.015);
    pSmoothing_ = registerSmoothedParam("smoothing", 0.015);
    pFormant_   = registerSmoothedParam("formant_st", 0.015);
    pTranspose_ = registerSmoothedParam("transpose", 0.015);
    pDetune_    = registerSmoothedParam("detune", 0.015);

    loadPreset(1); // Modern R&B Smooth
}

std::vector<NativeDeviceBase::FactoryPreset> AngelTuneDevice::getFactoryPresets() const {
    return {
        { "Hard Trap Snap", {
            {"quality_mode", 1.0f}, {"retune_ms", 0.0f}, {"flex_tune", 5.0f}, {"humanize", 5.0f},
            {"smoothing", 5.0f}, {"formant_st", 0.0f}, {"preserve_formants", 1.0f}, {"octave", 1.0f}, {"mix", 100.0f}
        }},
        { "Modern R&B Smooth", {
            {"quality_mode", 1.0f}, {"retune_ms", 24.0f}, {"flex_tune", 35.0f}, {"humanize", 35.0f},
            {"smoothing", 22.0f}, {"formant_st", 0.0f}, {"preserve_formants", 1.0f}, {"octave", 1.0f}, {"mix", 100.0f}
        }},
        { "Natural Vocal Polish", {
            {"quality_mode", 1.0f}, {"retune_ms", 75.0f}, {"flex_tune", 55.0f}, {"humanize", 65.0f},
            {"smoothing", 40.0f}, {"formant_st", 0.0f}, {"preserve_formants", 1.0f}, {"octave", 1.0f}, {"mix", 100.0f}
        }},
        { "Live Tracking (Low Latency)", {
            {"quality_mode", 0.0f}, {"retune_ms", 12.0f}, {"flex_tune", 25.0f}, {"humanize", 20.0f},
            {"smoothing", 15.0f}, {"formant_st", 0.0f}, {"preserve_formants", 1.0f}, {"octave", 1.0f}, {"mix", 100.0f}
        }},
        { "Deep Formant Layer", {
            {"quality_mode", 1.0f}, {"retune_ms", 18.0f}, {"flex_tune", 20.0f}, {"humanize", 15.0f},
            {"smoothing", 20.0f}, {"formant_st", -4.5f}, {"preserve_formants", 1.0f}, {"octave", 1.0f}, {"mix", 100.0f}
        }},
        { "Octave Up Ad-Lib", {
            {"quality_mode", 1.0f}, {"retune_ms", 10.0f}, {"flex_tune", 15.0f}, {"humanize", 10.0f},
            {"smoothing", 15.0f}, {"formant_st", 2.0f}, {"preserve_formants", 1.0f}, {"octave", 2.0f}, {"mix", 100.0f}
        }}
    };
}

void AngelTuneDevice::prepareNative(double sampleRate, int maxBlockSize) {
    detectorLow_.prepare(sampleRate, PitchDetector::WindowMode::LowLatency);
    detectorStd_.prepare(sampleRate, PitchDetector::WindowMode::HighPrecision);
    shifter_.prepare(sampleRate, maxBlockSize);

    const int qMode = static_cast<int>(getParamValue("quality_mode", 1.0f));
    shifter_.setQualityMode(qMode == 0 ? VocalPitchShifter::QualityMode::LowLatency
                                       : VocalPitchShifter::QualityMode::Standard);
    setExtraLatencySamples(shifter_.getLatencySamples());
    telLatencyMs_.store(static_cast<float>(shifter_.getLatencySamples() * 1000.0 / std::max(8000.0, sampleRate)),
                        std::memory_order_relaxed);
    resetNative();
}

void AngelTuneDevice::resetNative() {
    detectorLow_.reset();
    detectorStd_.reset();
    shifter_.reset();
    anaRing_.fill(0.0f);
    anaLinear_.fill(0.0f);
    anaWritePos_ = 0;
    samplesSinceLastDetect_ = 0;
    lastF0Hz_ = 220.0f;
    lastRawMidi_ = 60.0f;
    smoothedTargetMidi_ = 60.0f;
    appliedMidi_ = 60.0f;
    sustainedSec_ = 0.0f;
    prevTargetBaseMidi_ = 60.0f;
    lastVoiced_ = false;
    lastSibilant_ = false;
}

bool AngelTuneDevice::isNoteInScaleIdx(int pc, int rootMidi, int scaleIdx) noexcept {
    if (scaleIdx == 0) return true; // Chromatic
    const int rel = ((pc - rootMidi) % 12 + 12) % 12;
    switch (scaleIdx) {
        case 1: // Major
            return rel == 0 || rel == 2 || rel == 4 || rel == 5 || rel == 7 || rel == 9 || rel == 11;
        case 2: // Natural Minor
            return rel == 0 || rel == 2 || rel == 3 || rel == 5 || rel == 7 || rel == 8 || rel == 10;
        case 3: // Harmonic Minor
            return rel == 0 || rel == 2 || rel == 3 || rel == 5 || rel == 7 || rel == 8 || rel == 11;
        case 4: // Dorian
            return rel == 0 || rel == 2 || rel == 3 || rel == 5 || rel == 7 || rel == 9 || rel == 10;
        case 5: // Mixolydian
            return rel == 0 || rel == 2 || rel == 4 || rel == 5 || rel == 7 || rel == 9 || rel == 10;
        case 6: // Pentatonic Maj
            return rel == 0 || rel == 2 || rel == 4 || rel == 7 || rel == 9;
        case 7: // Pentatonic Min
            return rel == 0 || rel == 3 || rel == 5 || rel == 7 || rel == 10;
        default:
            return true;
    }
}

float AngelTuneDevice::findNearestAllowedMidi(float rawMidi, int rootMidi, int scaleIdx,
                                              const std::array<bool, 12>& noteMask,
                                              float prevAllowedMidi, bool useHysteresis) const noexcept {
    const int center = static_cast<int>(std::round(rawMidi));
    float bestDist = 1000.0f;
    int bestNote = center;

    for (int cand = center - 12; cand <= center + 12; ++cand) {
        const int pc = ((cand % 12) + 12) % 12;
        if (!noteMask[static_cast<size_t>(pc)]) continue;
        if (!isNoteInScaleIdx(pc, rootMidi, scaleIdx)) continue;
        const float d = std::abs(static_cast<float>(cand) - rawMidi);
        if (d < bestDist) {
            bestDist = d;
            bestNote = cand;
        }
    }

    // 15-cent hysteresis around the 50-cent midpoint to prevent note chatter
    if (useHysteresis) {
        const int prevNote = static_cast<int>(std::round(prevAllowedMidi));
        const int prevPc = ((prevNote % 12) + 12) % 12;
        if (noteMask[static_cast<size_t>(prevPc)] && isNoteInScaleIdx(prevPc, rootMidi, scaleIdx)) {
            const float prevDist = std::abs(static_cast<float>(prevNote) - rawMidi);
            if (bestNote != prevNote && prevDist <= bestDist + 0.15f) {
                return static_cast<float>(prevNote);
            }
        }
    }

    return static_cast<float>(bestNote);
}

AngelTuneDevice::TuneTelemetry AngelTuneDevice::getTuneTelemetry() const noexcept {
    return {
        telDetectedMidi_.load(std::memory_order_relaxed),
        telTargetMidi_.load(std::memory_order_relaxed),
        telAppliedMidi_.load(std::memory_order_relaxed),
        telCorrCents_.load(std::memory_order_relaxed),
        telLatencyMs_.load(std::memory_order_relaxed),
        telVoiced_.load(std::memory_order_relaxed),
        telKeyRoot_.load(std::memory_order_relaxed),
        telScaleType_.load(std::memory_order_relaxed)
    };
}

int AngelTuneDevice::copyPitchTrace(PitchTraceSample* dst, int maxCount) const noexcept {
    if (!dst || maxCount <= 0) return 0;
    const int n = std::min(maxCount, kTraceSize);
    const int w = traceWritePos_.load(std::memory_order_acquire);
    for (int i = 0; i < n; ++i) {
        const int idx = (w - n + i + kTraceSize) % kTraceSize;
        dst[i] = traceRing_[static_cast<size_t>(idx)];
    }
    return n;
}

void AngelTuneDevice::processNativeBlock(juce::AudioBuffer<float>& buffer,
                                           juce::MidiBuffer&,
                                           const MusicalContext& ctx) {
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    if (numSamples <= 0 || buffer.getNumChannels() <= 0) return;

    const double sr = std::max(8000.0, getEffectiveProcessingSampleRate());
    const int qMode = static_cast<int>(getParamValue("quality_mode", 1.0f));
    const auto targetMode = (qMode == 0) ? VocalPitchShifter::QualityMode::LowLatency
                                         : VocalPitchShifter::QualityMode::Standard;
    if (shifter_.getQualityMode() != targetMode) {
        shifter_.setQualityMode(targetMode);
        setExtraLatencySamples(shifter_.getLatencySamples());
    }
    telLatencyMs_.store(static_cast<float>(shifter_.getLatencySamples() * 1000.0 / sr), std::memory_order_relaxed);

    const bool followProjKey = getParamValue("follow_project_key", 1.0f) >= 0.5f;
    int activeRoot = std::clamp(static_cast<int>(getParamValue("key_root", 0.0f)), 0, 11);
    int activeScale = std::clamp(static_cast<int>(getParamValue("scale_type", 2.0f)), 0, 7);

    if (followProjKey) {
        activeRoot = std::clamp(ctx.projectKeyRootMidi, 0, 11);
        // Map ScaleEngine::ScaleType -> AngelTune scale index
        switch (static_cast<ScaleType>(ctx.projectScaleType)) {
            case ScaleType::Major:           activeScale = 1; break;
            case ScaleType::NaturalMinor:    activeScale = 2; break;
            case ScaleType::HarmonicMinor:   activeScale = 3; break;
            case ScaleType::Dorian:          activeScale = 4; break;
            case ScaleType::Mixolydian:      activeScale = 5; break;
            case ScaleType::PentatonicMajor: activeScale = 6; break;
            case ScaleType::PentatonicMinor: activeScale = 7; break;
            default:                         activeScale = 2; break;
        }
    }
    telKeyRoot_.store(activeRoot, std::memory_order_relaxed);
    telScaleType_.store(activeScale, std::memory_order_relaxed);

    std::array<bool, 12> noteMask{};
    for (int i = 0; i < 12; ++i) {
        noteMask[static_cast<size_t>(i)] = getParamValue("note_" + juce::String(i), 1.0f) >= 0.5f;
    }

    const bool preserveFormants = getParamValue("preserve_formants", 1.0f) >= 0.5f;
    const int octIdx = std::clamp(static_cast<int>(getParamValue("octave", 1.0f)), 0, 2);
    const float octaveSemis = static_cast<float>(octIdx - 1) * 12.0f;

    auto& det = (targetMode == VocalPitchShifter::QualityMode::LowLatency) ? detectorLow_ : detectorStd_;
    const int winSize = det.getWindowSize();
    const int hop = (targetMode == VocalPitchShifter::QualityMode::LowLatency) ? 128 : 256;

    const int nCh = std::min(2, buffer.getNumChannels());
    constexpr int kSubBlock = 64;

    for (int offset = 0; offset < numSamples; offset += kSubBlock) {
        const int subN = std::min(kSubBlock, numSamples - offset);

        const float retuneMs = pRetuneMs_->getNext();
        const float flex01 = pFlexTune_->getNext() * 0.01f;
        const float humanize01 = pHumanize_->getNext() * 0.01f;
        const float smooth01 = pSmoothing_->getNext() * 0.01f;
        const float formantSt = pFormant_->getNext();
        const float transposeSt = pTranspose_->getNext();
        const float detuneCt = pDetune_->getNext();
        if (subN > 1) {
            pRetuneMs_->skip(subN - 1);
            pFlexTune_->skip(subN - 1);
            pHumanize_->skip(subN - 1);
            pSmoothing_->skip(subN - 1);
            pFormant_->skip(subN - 1);
            pTranspose_->skip(subN - 1);
            pDetune_->skip(subN - 1);
        }

        // Feed mono analysis ring
        const float* ch0 = buffer.getReadPointer(0) + offset;
        const float* ch1 = (nCh > 1) ? (buffer.getReadPointer(1) + offset) : ch0;
        for (int i = 0; i < subN; ++i) {
            anaRing_[static_cast<size_t>(anaWritePos_)] = 0.5f * (ch0[i] + ch1[i]);
            anaWritePos_ = (anaWritePos_ + 1) & kAnaRingMask;
        }

        const bool wasVoiced = lastVoiced_;
        samplesSinceLastDetect_ += subN;
        while (samplesSinceLastDetect_ >= hop) {
            samplesSinceLastDetect_ -= hop;
            const int start = (anaWritePos_ - winSize + kAnaRingSize) & kAnaRingMask;
            for (int k = 0; k < winSize; ++k) {
                anaLinear_[static_cast<size_t>(k)] = anaRing_[static_cast<size_t>((start + k) & kAnaRingMask)];
            }
            const PitchFrame pf = det.detectFrame(anaLinear_.data(), winSize);
            lastVoiced_ = pf.isVoiced;
            lastSibilant_ = pf.isSibilant;
            if (pf.isVoiced) {
                lastF0Hz_ = pf.f0Hz;
                lastRawMidi_ = pf.midiFloat;
            }
        }

        float pitchRatio = 1.0f;
        if (lastVoiced_) {
            const float nearestScaleMidi = findNearestAllowedMidi(
                lastRawMidi_, activeRoot, activeScale, noteMask, prevTargetBaseMidi_, wasVoiced);

            if (!wasVoiced) {
                smoothedTargetMidi_ = nearestScaleMidi;
                appliedMidi_ = lastRawMidi_;
                prevTargetBaseMidi_ = nearestScaleMidi;
                sustainedSec_ = 0.0f;
            }

            // Track sustained note duration for Humanize
            if (std::abs(nearestScaleMidi - prevTargetBaseMidi_) < 0.25f) {
                sustainedSec_ += static_cast<float>(subN) / static_cast<float>(sr);
            } else {
                sustainedSec_ = 0.0f;
                prevTargetBaseMidi_ = nearestScaleMidi;
            }

            // Smoothing on target transition (no hidden 2 ms lag when smooth01 < 0.01f)
            const float smoothAlpha = (smooth01 < 0.01f)
                ? 1.0f
                : (1.0f - std::exp(-static_cast<float>(subN) /
                    std::max(8.0f, (0.002f + smooth01 * 0.080f) * static_cast<float>(sr))));
            smoothedTargetMidi_ += smoothAlpha * (nearestScaleMidi - smoothedTargetMidi_);

            // Flex-Tune: pull strongly near center, relax on larger bends/scoops
            const float errSemis = std::abs(smoothedTargetMidi_ - lastRawMidi_);
            const float flexStrength = 1.0f - flex01 * std::clamp((errSemis - 0.15f) * 0.65f, 0.0f, 0.85f);

            // Humanize: progressively relax retune speed on sustained notes
            const float humanizeScale = 1.0f + humanize01 * std::clamp(sustainedSec_ * 4.5f, 0.0f, 3.5f);
            const float effRetuneSec = std::max(0.0005f, retuneMs * 0.001f * humanizeScale);
            const float retuneAlpha = (retuneMs < 0.5f)
                ? 1.0f
                : (1.0f - std::exp(-static_cast<float>(subN) / (effRetuneSec * static_cast<float>(sr))));

            const float desiredMidi = lastRawMidi_ + flexStrength * (smoothedTargetMidi_ - lastRawMidi_);
            if (!wasVoiced && retuneMs < 2.0f) {
                appliedMidi_ = desiredMidi;
            } else {
                appliedMidi_ += retuneAlpha * (desiredMidi - appliedMidi_);
            }

            const float finalMidi = appliedMidi_ + octaveSemis + transposeSt + (detuneCt * 0.01f);
            const float shiftSemis = std::clamp(finalMidi - lastRawMidi_, -24.0f, 24.0f);
            pitchRatio = std::pow(2.0f, shiftSemis / 12.0f);

            telDetectedMidi_.store(lastRawMidi_, std::memory_order_relaxed);
            telTargetMidi_.store(nearestScaleMidi, std::memory_order_relaxed);
            telAppliedMidi_.store(finalMidi, std::memory_order_relaxed);
            telCorrCents_.store(std::clamp((appliedMidi_ - lastRawMidi_) * 100.0f, -100.0f, 100.0f), std::memory_order_relaxed);

            const int tw = traceWritePos_.load(std::memory_order_relaxed);
            traceRing_[static_cast<size_t>(tw)] = { lastRawMidi_, appliedMidi_, true };
            traceWritePos_.store((tw + 1) % kTraceSize, std::memory_order_release);
        } else {
            appliedMidi_ = lastRawMidi_;
            const float shiftSemis = std::clamp(octaveSemis + transposeSt + (detuneCt * 0.01f), -24.0f, 24.0f);
            pitchRatio = std::pow(2.0f, shiftSemis / 12.0f);
            telCorrCents_.store(0.0f, std::memory_order_relaxed);

            const int tw = traceWritePos_.load(std::memory_order_relaxed);
            traceRing_[static_cast<size_t>(tw)] = { 0.0f, 0.0f, false };
            traceWritePos_.store((tw + 1) % kTraceSize, std::memory_order_release);
        }
        telVoiced_.store(lastVoiced_, std::memory_order_relaxed);

        float* subPtrs[2] = {
            buffer.getWritePointer(0) + offset,
            (nCh > 1) ? (buffer.getWritePointer(1) + offset) : (buffer.getWritePointer(0) + offset)
        };
        juce::AudioBuffer<float> subBuf(subPtrs, nCh, subN);
        const float ratioSmoothMs = (retuneMs < 5.0f) ? 0.0f : 2.5f;
        shifter_.processBlock(subBuf, subN, lastF0Hz_, pitchRatio, formantSt, preserveFormants, lastVoiced_, lastSibilant_, ratioSmoothMs);
    }
}

} // namespace angeldaw
