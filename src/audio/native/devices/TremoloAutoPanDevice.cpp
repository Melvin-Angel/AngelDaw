#include "TremoloAutoPanDevice.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

namespace {
constexpr float kTwoPi = 6.28318530717958647692f;
constexpr float kPi = 3.14159265358979323846f;

inline float nextRand01(uint32_t& state) noexcept {
    state = state * 1664525u + 1013904223u;
    return static_cast<float>(state >> 8) * (1.0f / 16777216.0f);
}
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout TremoloAutoPanDevice::createParameterLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"sync", 1}, "Sync", false));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"rate", 1}, "Rate",
        juce::NormalisableRange<float>(0.05f, 20.0f, 0.01f, 0.4f), 3.0f,
        juce::AudioParameterFloatAttributes().withLabel("Hz")));

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"division", 1}, "Division",
        juce::StringArray{"1/32", "1/16T", "1/16", "1/8T", "1/8", "1/4T", "1/4", "1/2", "1 Bar", "2 Bar"},
        4));

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"waveform", 1}, "Waveform",
        juce::StringArray{"Sine", "Tri", "SawUp", "SawDown", "Square", "Random"},
        0));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"shape", 1}, "Shape",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 50.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"smooth", 1}, "Smooth",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 10.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"phase", 1}, "Phase",
        juce::NormalisableRange<float>(0.0f, 360.0f, 1.0f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("deg")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"amount", 1}, "Amount",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 65.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"offset", 1}, "Offset",
        juce::NormalisableRange<float>(-100.0f, 100.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"invert", 1}, "Invert", false));

    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"bass_mono_safe", 1}, "Bass Mono Safe", true));

    addStandardMixOutputParams(layout, 100.0f, 0.0f);
    return layout;
}

TremoloAutoPanDevice::TremoloAutoPanDevice()
    : NativeDeviceBase(createParameterLayout(), false, false) {
    rateParam_ = registerSmoothedParam("rate", 0.02);
    shapeParam_ = registerSmoothedParam("shape", 0.02);
    smoothParam_ = registerSmoothedParam("smooth", 0.02);
    phaseParam_ = registerSmoothedParam("phase", 0.02);
    amountParam_ = registerSmoothedParam("amount", 0.015);
    offsetParam_ = registerSmoothedParam("offset", 0.015);
    mixParam_ = registerSmoothedParam("mix", 0.012);
    outputGainParam_ = registerSmoothedParam("output_gain", 0.012);

    modHistL_.fill(1.0f);
    modHistR_.fill(1.0f);
}

void TremoloAutoPanDevice::LR2Crossover::prepare(double sampleRate, float cutoffHz) noexcept {
    const double clampedFc = std::clamp(static_cast<double>(cutoffHz), 20.0, sampleRate * 0.45);
    const double k = std::tan(kPi * clampedFc / sampleRate);
    const double norm = 1.0 / ((1.0 + k) * (1.0 + k));

    b0L = static_cast<float>(k * k * norm);
    b1L = static_cast<float>(2.0 * k * k * norm);
    b2L = b0L;
    a1L = static_cast<float>(2.0 * (k * k - 1.0) * norm);
    a2L = static_cast<float>((1.0 - k) * (1.0 - k) * norm);

    // Inverted HP for flat LR2 allpass sum (LP + HP_inv)
    b0H = static_cast<float>(-norm);
    b1H = static_cast<float>(2.0 * norm);
    b2H = b0H;
    reset();
}

void TremoloAutoPanDevice::LR2Crossover::reset() noexcept {
    for (int ch = 0; ch < 2; ++ch) {
        z1L[ch] = z2L[ch] = 0.0f;
        z1H[ch] = z2H[ch] = 0.0f;
    }
}

void TremoloAutoPanDevice::LR2Crossover::process(int ch, float in, float& outLow, float& outHigh) noexcept {
    const float low = b0L * in + z1L[ch];
    z1L[ch] = b1L * in - a1L * low + z2L[ch];
    z2L[ch] = b2L * in - a2L * low;

    const float high = b0H * in + z1H[ch];
    z1H[ch] = b1H * in - a1L * high + z2H[ch];
    z2H[ch] = b2H * in - a2L * high;

    outLow = low;
    outHigh = high;
}

double TremoloAutoPanDevice::divisionIndexToBeats(int idx, const MusicalContext& ctx) noexcept {
    const double barBeats = (ctx.timeSigNumerator > 0 && ctx.timeSigDenominator > 0)
                                ? (static_cast<double>(ctx.timeSigNumerator) * 4.0 / static_cast<double>(ctx.timeSigDenominator))
                                : 4.0;
    switch (idx) {
        case 0: return 0.125;        // 1/32
        case 1: return 1.0 / 6.0;    // 1/16T
        case 2: return 0.25;         // 1/16
        case 3: return 1.0 / 3.0;    // 1/8T
        case 4: return 0.5;          // 1/8
        case 5: return 2.0 / 3.0;    // 1/4T
        case 6: return 1.0;          // 1/4
        case 7: return 2.0;          // 1/2
        case 8: return barBeats;     // 1 Bar
        case 9: return barBeats * 2.0; // 2 Bar
        default: return 0.5;
    }
}

float TremoloAutoPanDevice::evaluateWaveform(int waveformIdx, float phase01, float shape01,
                                             float randCurrent, float randPrev) noexcept {
    const float p = phase01 - std::floor(phase01);
    const float s = std::clamp(shape01, 0.0f, 1.0f);

    switch (waveformIdx) {
        case 0: { // Sine with curvature warp
            const float raw = 0.5f * (1.0f + std::sin(kTwoPi * p - 0.5f * kPi));
            const float expVal = std::pow(2.0f, (0.5f - s) * 2.2f);
            return std::pow(std::clamp(raw, 0.0f, 1.0f), expVal);
        }
        case 1: { // Triangle with symmetry/curvature warp
            const float duty = 0.15f + 0.70f * s;
            if (p < duty) {
                return p / duty;
            }
            return 1.0f - (p - duty) / (1.0f - duty);
        }
        case 2: { // SawUp with exponential curve
            const float expVal = std::pow(2.0f, (0.5f - s) * 2.5f);
            return std::pow(p, expVal);
        }
        case 3: { // SawDown with exponential curve
            const float expVal = std::pow(2.0f, (0.5f - s) * 2.5f);
            return std::pow(1.0f - p, expVal);
        }
        case 4: { // Square with pulse-width shape
            const float pw = 0.10f + 0.80f * s;
            return (p < pw) ? 1.0f : 0.0f;
        }
        case 5: { // Random S&H (shape blends stepped -> smooth)
            const float glide = std::clamp((s - 0.25f) / 0.75f, 0.0f, 1.0f);
            const float t = (glide > 0.001f) ? std::min(1.0f, p / glide) : 1.0f;
            return randPrev + (randCurrent - randPrev) * t;
        }
        default:
            return 0.5f * (1.0f + std::sin(kTwoPi * p));
    }
}

void TremoloAutoPanDevice::prepareNative(double sampleRate, int /*maxBlockSize*/) {
    sampleRate_ = std::max(8000.0, sampleRate);
    bassCrossover_.prepare(sampleRate_, 120.0f);
}

void TremoloAutoPanDevice::resetNative() {
    lfoPhase_ = 0.0;
    prevPhaseL_ = 0.0;
    prevPhaseR_ = 0.0;
    smoothedLfoL_ = 1.0f;
    smoothedLfoR_ = 1.0f;
    wasPlaying_ = false;
    jumpSlewSamples_ = 0;
    bassCrossover_.reset();
    modHistL_.fill(1.0f);
    modHistR_.fill(1.0f);
    telemetryDecimCounter_ = 0;
}

void TremoloAutoPanDevice::processNativeBlock(juce::AudioBuffer<float>& buffer,
                                              juce::MidiBuffer& /*midiMessages*/,
                                              const MusicalContext& ctx) {
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    const int numCh = std::min(2, buffer.getNumChannels());
    if (numSamples <= 0 || numCh <= 0) return;

    const bool sync = getParamValue("sync", 0.0f) >= 0.5f;
    const int divIdx = static_cast<int>(std::lround(getParamValue("division", 4.0f)));
    const int waveIdx = static_cast<int>(std::lround(getParamValue("waveform", 0.0f)));
    const bool invert = getParamValue("invert", 0.0f) >= 0.5f;
    const bool bassMonoSafe = getParamValue("bass_mono_safe", 1.0f) >= 0.5f;

    const double bpm = std::clamp(ctx.bpm, 20.0, 400.0);
    const double beatsPerCycle = divisionIndexToBeats(divIdx, ctx);
    const double syncedHz = (bpm / 60.0) / std::max(0.03125, beatsPerCycle);

    // Anchor LFO phase to transport PPQ when playing & synced
    if (sync && ctx.isPlaying) {
        const double rawCycles = ctx.ppqPosition / std::max(0.03125, beatsPerCycle);
        const double wrappedPpqPhase = rawCycles - std::floor(rawCycles);
        double phaseDiff = std::abs(wrappedPpqPhase - lfoPhase_);
        if (phaseDiff > 0.5) phaseDiff = 1.0 - phaseDiff;
        if (phaseDiff > 0.04 || wasPlaying_ != ctx.isPlaying) {
            jumpSlewSamples_ = std::max(jumpSlewSamples_, static_cast<int>(std::ceil(0.006 * sampleRate_)));
        }
        lfoPhase_ = wrappedPpqPhase;
    }
    wasPlaying_ = ctx.isPlaying;

    float* chL = buffer.getWritePointer(0);
    float* chR = (numCh > 1) ? buffer.getWritePointer(1) : nullptr;

    const int decimStep = std::max(1, static_cast<int>(sampleRate_ / 400.0));

    float lastGainL = 1.0f;
    float lastGainR = 1.0f;

    for (int i = 0; i < numSamples; ++i) {
        const float rawInL = chL[i];
        const float rawInR = (chR != nullptr) ? chR[i] : rawInL;
        const float inL = std::isfinite(rawInL) ? rawInL : 0.0f;
        const float inR = std::isfinite(rawInR) ? rawInR : 0.0f;

        const double freeHz = static_cast<double>(rateParam_->getNext());
        const double hz = sync ? syncedHz : freeHz;
        const float shape01 = shapeParam_->getNext() * 0.01f;
        const float smooth01 = std::clamp(smoothParam_->getNext() * 0.01f, 0.0f, 1.0f);
        const float phaseOffset01 = std::clamp(phaseParam_->getNext() / 360.0f, 0.0f, 1.0f);
        const float amount01 = std::clamp(amountParam_->getNext() * 0.01f, 0.0f, 1.0f);
        const float offset = std::clamp(offsetParam_->getNext() * 0.01f, -1.0f, 1.0f);
        const float mix01 = std::clamp(mixParam_->getNext() * 0.01f, 0.0f, 1.0f);
        const float outGain = std::pow(10.0f, std::clamp(outputGainParam_->getNext(), -24.0f, 24.0f) / 20.0f);

        const double phaseL = lfoPhase_;
        double phaseR = lfoPhase_ + static_cast<double>(phaseOffset01);
        phaseR -= std::floor(phaseR);

        // Trigger new random S&H values on phase wrap
        if (phaseL < prevPhaseL_) {
            randPrevL_ = randCurrentL_;
            randCurrentL_ = nextRand01(rngState_);
        }
        if (phaseR < prevPhaseR_) {
            randPrevR_ = randCurrentR_;
            randCurrentR_ = nextRand01(rngState_);
            if (phaseOffset01 < 0.005f) {
                randCurrentR_ = randCurrentL_;
                randPrevR_ = randPrevL_;
            }
        }
        prevPhaseL_ = phaseL;
        prevPhaseR_ = phaseR;

        float rawL = evaluateWaveform(waveIdx, static_cast<float>(phaseL), shape01, randCurrentL_, randPrevL_);
        float rawR = evaluateWaveform(waveIdx, static_cast<float>(phaseR), shape01, randCurrentR_, randPrevR_);

        if (invert) {
            rawL = 1.0f - rawL;
            rawR = 1.0f - rawR;
        }

        // Anti-click 1-pole smoother on LFO output (with 6 ms anti-click slew on PPQ seek/start-stop)
        const float smoothCutoff = 400.0f * std::pow(0.01f, smooth01); // 400 Hz -> 4 Hz
        float effectiveCutoff = smoothCutoff;
        if (jumpSlewSamples_ > 0) {
            effectiveCutoff = std::min(smoothCutoff, 80.0f);
            --jumpSlewSamples_;
        }
        const float alpha = 1.0f - std::exp(-kTwoPi * effectiveCutoff / static_cast<float>(sampleRate_));
        smoothedLfoL_ += alpha * (rawL - smoothedLfoL_);
        smoothedLfoR_ += alpha * (rawR - smoothedLfoR_);

        // Smooth constant-power pan compensation near 180 deg (0 at 0/360 deg, 1 at 180 deg)
        const float panFactor = std::sin(kPi * phaseOffset01);
        const float baseGainL = std::clamp(1.0f - amount01 * (1.0f - smoothedLfoL_), 0.0f, 1.0f);
        const float baseGainR = std::clamp(1.0f - amount01 * (1.0f - smoothedLfoR_), 0.0f, 1.0f);
        const float modGainL = std::pow(baseGainL, 1.0f - 0.45f * panFactor);
        const float modGainR = std::pow(baseGainR, 1.0f - 0.45f * panFactor);

        const float gainL = std::clamp(modGainL + offset * 0.5f, 0.0f, 1.5f);
        const float gainR = std::clamp(modGainR + offset * 0.5f, 0.0f, 1.5f);

        float outL = 0.0f;
        float outR = 0.0f;
        if (bassMonoSafe) {
            float lowL = 0.0f, highL = 0.0f;
            float lowR = 0.0f, highR = 0.0f;
            bassCrossover_.process(0, inL, lowL, highL);
            if (chR != nullptr) {
                bassCrossover_.process(1, inR, lowR, highR);
            } else {
                lowR = lowL;
                highR = highL;
            }
            const float lowMono = 0.5f * (lowL + lowR);
            const float wetL = lowMono + highL * gainL;
            const float wetR = lowMono + highR * gainR;

            // Phase-aligned dry blend eliminates 120 Hz LR2 cancellation at parallel Mix
            const float dryAlignedL = lowL + highL;
            const float dryAlignedR = lowR + highR;
            outL = (dryAlignedL * (1.0f - mix01) + wetL * mix01) * outGain;
            outR = (dryAlignedR * (1.0f - mix01) + wetR * mix01) * outGain;
        } else {
            const float wetL = inL * gainL;
            const float wetR = inR * gainR;
            outL = (inL * (1.0f - mix01) + wetL * mix01) * outGain;
            outR = (inR * (1.0f - mix01) + wetR * mix01) * outGain;
        }

        chL[i] = std::isfinite(outL) ? outL : 0.0f;
        if (chR != nullptr) {
            chR[i] = std::isfinite(outR) ? outR : 0.0f;
        }

        lastGainL = gainL;
        lastGainR = gainR;

        if (++telemetryDecimCounter_ >= decimStep) {
            telemetryDecimCounter_ = 0;
            const int w = modHistWritePos_.load(std::memory_order_relaxed);
            modHistL_[static_cast<size_t>(w)] = gainL;
            modHistR_[static_cast<size_t>(w)] = gainR;
            modHistWritePos_.store((w + 1) & (kModHistorySize - 1), std::memory_order_release);
            pushScopeSample(gainL - gainR);
        }

        lfoPhase_ += hz / sampleRate_;
        if (lfoPhase_ >= 1.0) {
            lfoPhase_ -= std::floor(lfoPhase_);
        }
    }

    currentGainL_.store(lastGainL, std::memory_order_relaxed);
    currentGainR_.store(lastGainR, std::memory_order_relaxed);
}

int TremoloAutoPanDevice::copyModHistory(float* dstL, float* dstR, int maxCount) const noexcept {
    if (!dstL || !dstR || maxCount <= 0) return 0;
    const int count = std::min(maxCount, kModHistorySize);
    const int w = modHistWritePos_.load(std::memory_order_acquire);
    const int start = (w - count + kModHistorySize) & (kModHistorySize - 1);
    for (int i = 0; i < count; ++i) {
        const size_t idx = static_cast<size_t>((start + i) & (kModHistorySize - 1));
        dstL[i] = modHistL_[idx];
        dstR[i] = modHistR_[idx];
    }
    return count;
}

std::vector<NativeDeviceBase::FactoryPreset> TremoloAutoPanDevice::getFactoryPresets() const {
    return {
        {"Classic Amp Tremolo", {
            {"sync", 0.0f}, {"rate", 4.2f}, {"division", 4.0f}, {"waveform", 0.0f}, {"shape", 50.0f},
            {"smooth", 15.0f}, {"phase", 0.0f}, {"amount", 65.0f}, {"offset", 0.0f},
            {"invert", 0.0f}, {"bass_mono_safe", 0.0f}, {"mix", 100.0f}, {"output_gain", 0.0f}
        }},
        {"Wide Auto-Pan", {
            {"sync", 1.0f}, {"rate", 2.0f}, {"division", 6.0f}, {"waveform", 0.0f}, {"shape", 50.0f},
            {"smooth", 12.0f}, {"phase", 180.0f}, {"amount", 85.0f}, {"offset", 0.0f},
            {"invert", 0.0f}, {"bass_mono_safe", 1.0f}, {"mix", 100.0f}, {"output_gain", 0.0f}
        }},
        {"16th Chopper", {
            {"sync", 1.0f}, {"rate", 8.0f}, {"division", 2.0f}, {"waveform", 4.0f}, {"shape", 45.0f},
            {"smooth", 8.0f}, {"phase", 0.0f}, {"amount", 95.0f}, {"offset", 0.0f},
            {"invert", 0.0f}, {"bass_mono_safe", 1.0f}, {"mix", 100.0f}, {"output_gain", 0.0f}
        }},
        {"Pumping Sidechain Sim", {
            {"sync", 1.0f}, {"rate", 2.0f}, {"division", 6.0f}, {"waveform", 2.0f}, {"shape", 65.0f},
            {"smooth", 12.0f}, {"phase", 0.0f}, {"amount", 80.0f}, {"offset", 0.0f},
            {"invert", 0.0f}, {"bass_mono_safe", 0.0f}, {"mix", 100.0f}, {"output_gain", 0.0f}
        }},
        {"Random S&H Pan", {
            {"sync", 1.0f}, {"rate", 4.0f}, {"division", 4.0f}, {"waveform", 5.0f}, {"shape", 35.0f},
            {"smooth", 25.0f}, {"phase", 180.0f}, {"amount", 75.0f}, {"offset", 0.0f},
            {"invert", 0.0f}, {"bass_mono_safe", 1.0f}, {"mix", 100.0f}, {"output_gain", 0.0f}
        }},
        {"Slow Stereo Swell", {
            {"sync", 0.0f}, {"rate", 0.35f}, {"division", 8.0f}, {"waveform", 1.0f}, {"shape", 50.0f},
            {"smooth", 30.0f}, {"phase", 90.0f}, {"amount", 60.0f}, {"offset", 0.0f},
            {"invert", 0.0f}, {"bass_mono_safe", 1.0f}, {"mix", 100.0f}, {"output_gain", 0.0f}
        }}
    };
}

} // namespace angeldaw
