#include "AngelBassDevice.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

namespace {
constexpr double kTwoPi = 6.28318530717958647692;

inline float midiToHz(float midiNote) noexcept {
    return 440.0f * std::pow(2.0f, (midiNote - 69.0f) / 12.0f);
}

inline float fastTanh(float x) noexcept {
    if (x < -4.0f) return -1.0f;
    if (x > 4.0f) return 1.0f;
    return std::tanh(x);
}
} // namespace

void AngelBassDevice::LowShelfBiquad::set(double sr, float freqHz, float gainDb) noexcept {
    const float fs = static_cast<float>(std::max(8000.0, sr));
    const float fc = std::clamp(freqHz, 20.0f, 0.45f * fs);
    const float A = std::pow(10.0f, std::clamp(gainDb, -12.0f, 12.0f) / 40.0f);
    const float w0 = static_cast<float>(kTwoPi) * fc / fs;
    const float cosW = std::cos(w0);
    const float sinW = std::sin(w0);
    const float alpha = sinW * 0.5f * std::sqrt(2.0f);
    const float sqA2 = 2.0f * std::sqrt(A) * alpha;
    const float a0 = (A + 1.0f) + (A - 1.0f) * cosW + sqA2;
    b0 = (A * ((A + 1.0f) - (A - 1.0f) * cosW + sqA2)) / a0;
    b1 = (2.0f * A * ((A - 1.0f) - (A + 1.0f) * cosW)) / a0;
    b2 = (A * ((A + 1.0f) - (A - 1.0f) * cosW - sqA2)) / a0;
    a1 = (-2.0f * ((A - 1.0f) + (A + 1.0f) * cosW)) / a0;
    a2 = ((A + 1.0f) + (A - 1.0f) * cosW - sqA2) / a0;
}

juce::AudioProcessorValueTreeState::ParameterLayout AngelBassDevice::createParameterLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    auto pctRange = juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f);

    // 1..6: Core Musical Controls (surfaced in NativeDeviceStripView)
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"punch", 1}, "Punch / Knock", pctRange, 68.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"decay", 1}, "Decay",
        juce::NormalisableRange<float>(150.0f, 4000.0f, 1.0f, 0.45f), 1100.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"drive", 1}, "Drive / Grit", pctRange, 34.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"tone", 1}, "Tone",
        juce::NormalisableRange<float>(80.0f, 12000.0f, 1.0f, 0.35f), 2200.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"width", 1}, "Width / Reese", pctRange, 0.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"glide_ms", 1}, "Glide",
        juce::NormalisableRange<float>(0.0f, 400.0f, 0.5f, 0.5f), 28.0f));

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"flavor", 1}, "Flavor",
        juce::StringArray{"808", "Log Drum", "Sub / Moog", "Reese"}, 0));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"sub_boost", 1}, "Sub Boost", pctRange, 45.0f));
    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"sub_octave", 1}, "Sub Octave", false));
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"drive_mode", 1}, "Drive Mode",
        juce::StringArray{"Warm Tube", "Tape Sat", "Hard Clip", "Wavefold"}, 0));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"filter_env_amt", 1}, "Flt Env", pctRange, 25.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"reese_motion", 1}, "Reese Motion", pctRange, 0.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"output_gain", 1}, "Gain",
        juce::NormalisableRange<float>(-24.0f, 12.0f, 0.1f), 0.0f));

    // 4-Oscillator Layered Bass Engine Extensions (100% backward-compatible defaults)
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"osc1_wave", 1}, "Osc 1 Sub Wave",
        juce::StringArray{"Pure Sine", "Warm Triangle", "Warm Sub"}, 0));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"osc1_level", 1}, "Osc 1 Level", pctRange, 100.0f));

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"osc2_wave", 1}, "Osc 2 Mid Wave",
        juce::StringArray{"Analog Saw", "Pulse Square", "Warm Triangle", "Dark Organ", "Gritty Reese"}, 0));
    layout.add(std::make_unique<juce::AudioParameterInt>(
        juce::ParameterID{"osc2_semi", 1}, "Osc 2 Semi", -12, 24, 0));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"osc2_level", 1}, "Osc 2 Level", pctRange, 0.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"osc2_pwm", 1}, "Osc 2 PWM", pctRange, 0.0f));

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"osc3_mode", 1}, "Osc 3 Knock Mode",
        juce::StringArray{"Off", "FM Log Knock", "Woody Pluck", "Drill Beater Click", "Organ Donk FM"}, 0));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"osc3_level", 1}, "Osc 3 Level", pctRange, 0.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"osc3_decay_ms", 1}, "Osc 3 Decay",
        juce::NormalisableRange<float>(8.0f, 260.0f, 0.5f, 0.5f), 45.0f));

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"osc4_wave", 1}, "Osc 4 Top Wave",
        juce::StringArray{"Super Saw", "Gritty Reese", "Pulse Square", "Metallic FM"}, 1));
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"osc4_semi", 1}, "Osc 4 Semi",
        juce::StringArray{"0", "+7", "+12", "-12"}, 0));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"osc4_level", 1}, "Osc 4 Level", pctRange, 0.0f));

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"filter_mode", 1}, "Filter Mode",
        juce::StringArray{"LP12", "LP24", "Warm Ladder", "Acid 303", "BP12"}, 0));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"filter_res", 1}, "Filter Res",
        juce::NormalisableRange<float>(0.0f, 0.90f, 0.005f), 0.16f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"bass_chorus", 1}, "Bass Chorus", pctRange, 0.0f));

    // Vital/Serum-inspired Bass Mod LFO & FM Grit
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"fm_grit", 1}, "FM Grit", pctRange, 0.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"mod_lfo_rate", 1}, "Mod LFO Rate",
        juce::NormalisableRange<float>(0.05f, 16.0f, 0.01f, 0.4f), 2.0f));
    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"mod_lfo_sync", 1}, "Mod LFO Sync", false));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"mod_lfo_depth", 1}, "Mod LFO Depth", pctRange, 0.0f));
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"mod_lfo_target", 1}, "Mod LFO Target",
        juce::StringArray{"Cutoff", "FM / Grit", "Notch Sweep", "PWM / Morph", "Pitch Wobble"}, 0));
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"mod_lfo_shape", 1}, "Mod LFO Shape",
        juce::StringArray{"Sine", "Triangle", "Saw Down", "Sample & Hold"}, 0));

    // Phase 3: Split-band drive, output clipper, phase-lock toggle & MSEG wobble
    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"split_band_drive", 1}, "Split-Band Drive", false));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"clipper_ceiling_db", 1}, "Clip Ceiling",
        juce::NormalisableRange<float>(-6.0f, 0.0f, 0.1f), 0.0f));
    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"phase_lock_attack", 1}, "Phase Lock", true));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"mseg_depth", 1}, "MSEG Depth", pctRange, 0.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"mseg_rate", 1}, "MSEG Rate",
        juce::NormalisableRange<float>(0.1f, 16.0f, 0.05f, 0.45f), 2.0f));
    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"mseg_sync", 1}, "MSEG Sync", true));
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"mseg_mode", 1}, "MSEG Mode",
        juce::StringArray{"One-Shot", "Loop", "Sustain"}, 1));

    return layout;
}

AngelBassDevice::AngelBassDevice()
    : NativeDeviceBase(createParameterLayout(), false, false) {
    (void)SynthWavetableBank::instance();

    pPunch_    = registerSmoothedParam("punch", 0.010);
    pDecay_    = registerSmoothedParam("decay", 0.015);
    pDrive_    = registerSmoothedParam("drive", 0.010);
    pTone_     = registerSmoothedParam("tone", 0.012);
    pWidth_    = registerSmoothedParam("width", 0.012);
    pGlide_    = registerSmoothedParam("glide_ms", 0.012);
    pSubBoost_ = registerSmoothedParam("sub_boost", 0.012);
    pOutGain_  = registerSmoothedParam("output_gain", 0.010);

    loadPreset(0);
}

void AngelBassDevice::prepareNative(double sampleRate, int /*maxBlockSize*/) {
    osc2_.prepare(sampleRate);
    reeseOsc_.prepare(sampleRate, 77u);
    ampEnv_.prepare(sampleRate);
    fltEnv_.prepare(sampleRate);
    mainFilterL_.prepare(sampleRate);
    mainFilterR_.prepare(sampleRate);
    xoverLpL_.prepare(sampleRate);
    xoverLpR_.prepare(sampleRate);
    reeseLfo_.prepare(sampleRate);
    modLfo_.prepare(sampleRate);
    mseg_.prepare(sampleRate);
    driveXoverL_.prepare(sampleRate);
    driveXoverR_.prepare(sampleRate);
    reeseNotchL_.prepare(sampleRate);
    reeseNotchR_.prepare(sampleRate);

    const int chorusCap = static_cast<int>(std::max(8000.0, sampleRate) * 0.04) + 16;
    chorusBufL_.assign(static_cast<size_t>(chorusCap), 0.0f);
    chorusBufR_.assign(static_cast<size_t>(chorusCap), 0.0f);
    lastSr_ = 0.0;
    lastSubBoostDb_ = -999.0f;
    resetNative();
}

void AngelBassDevice::resetNative() {
    noteActive_ = false;
    heldNotesCount_ = 0;
    heldNoteStack_.fill(0);
    subPhase_ = 0.0;
    subOctPhase_ = 0.0;
    knockModPhase_ = 0.0;
    osc3Phase_ = 0.0;
    osc3ModPhase_ = 0.0;
    pitchEnvLevel_ = 0.0f;
    knockEnvLevel_ = 0.0f;
    osc3EnvLevel_ = 0.0f;
    pitchBendSemis_ = 0.0f;
    smoothedBendSemis_ = 0.0f;
    osc2_.reset(0.0f);
    ampEnv_.reset();
    fltEnv_.reset();
    mainFilterL_.reset();
    mainFilterR_.reset();
    subShelfL_.reset();
    subShelfR_.reset();
    modLfo_.reset(0.0f);
    mseg_.reset();
    driveXoverL_.reset();
    driveXoverR_.reset();
    xoverLpL_.reset();
    xoverLpR_.reset();
    reeseLfo_.reset(0.0f);
    reeseNotchL_.reset();
    reeseNotchR_.reset();
    std::fill(chorusBufL_.begin(), chorusBufL_.end(), 0.0f);
    std::fill(chorusBufR_.begin(), chorusBufR_.end(), 0.0f);
    chorusWrite_ = 0;
    chorusPhase_ = 0.0;
}

void AngelBassDevice::triggerPreviewNote(int midiNote, float velocity) noexcept {
    const int w = previewWriteIdx_.load(std::memory_order_relaxed);
    const int next = (w + 1) % kPreviewQueueSize;
    if (next != previewReadIdx_.load(std::memory_order_acquire)) {
        previewQueue_[static_cast<size_t>(w)] = { midiNote, std::clamp(velocity, 0.05f, 1.0f), true };
        previewWriteIdx_.store(next, std::memory_order_release);
    }
}

void AngelBassDevice::releasePreviewNote(int midiNote) noexcept {
    const int w = previewWriteIdx_.load(std::memory_order_relaxed);
    const int next = (w + 1) % kPreviewQueueSize;
    if (next != previewReadIdx_.load(std::memory_order_acquire)) {
        previewQueue_[static_cast<size_t>(w)] = { midiNote, 0.0f, false };
        previewWriteIdx_.store(next, std::memory_order_release);
    }
}

void AngelBassDevice::flushPreviewQueue() noexcept {
    const float glideMs = getParamValue("glide_ms", 28.0f);
    int r = previewReadIdx_.load(std::memory_order_relaxed);
    const int w = previewWriteIdx_.load(std::memory_order_acquire);
    while (r != w) {
        const auto& ev = previewQueue_[static_cast<size_t>(r)];
        if (ev.isNoteOn) {
            handleNoteOn(ev.midiNote, ev.velocity, glideMs);
        } else {
            handleNoteOff(ev.midiNote);
        }
        r = (r + 1) % kPreviewQueueSize;
    }
    previewReadIdx_.store(r, std::memory_order_release);
}

void AngelBassDevice::handleNoteOn(int midiNote, float velocity, float glideMs) noexcept {
    const float freq = midiToHz(static_cast<float>(midiNote));
    const bool legato = (heldNotesCount_ > 0) && noteActive_ && ampEnv_.isActive();

    if (heldNotesCount_ < static_cast<int>(heldNoteStack_.size())) {
        heldNoteStack_[static_cast<size_t>(heldNotesCount_++)] = midiNote;
    } else {
        heldNoteStack_[heldNoteStack_.size() - 1] = midiNote;
    }

    targetFreqHz_ = freq;
    velocity_ = std::clamp(velocity, 0.05f, 1.0f);

    if (!legato) {
        // Fresh note attack: trigger phase-locked sub & punch/knock envelopes (optional phase-lock)
        currentFreqHz_ = (glideMs > 1.0f && noteActive_) ? currentFreqHz_ : freq;
        noteActive_ = true;
        if (getParamValue("phase_lock_attack", 1.0f) >= 0.5f) {
            subPhase_ = 0.0;
            subOctPhase_ = 0.0;
            knockModPhase_ = 0.0;
            osc3Phase_ = 0.0;
            osc3ModPhase_ = 0.0;
            osc2_.reset(0.0f);
            reeseOsc_.reset(0.0f);
        }
        pitchEnvLevel_ = 1.0f;
        knockEnvLevel_ = 1.0f;
        osc3EnvLevel_ = 1.0f;
        mseg_.trigger();
        ampEnv_.noteOn();
        fltEnv_.noteOn();
    }
}

void AngelBassDevice::handleNoteOff(int midiNote) noexcept {
    for (int i = 0; i < heldNotesCount_; ++i) {
        if (heldNoteStack_[static_cast<size_t>(i)] == midiNote) {
            for (int j = i; j < heldNotesCount_ - 1; ++j) {
                heldNoteStack_[static_cast<size_t>(j)] = heldNoteStack_[static_cast<size_t>(j + 1)];
            }
            --heldNotesCount_;
            break;
        }
    }

    if (heldNotesCount_ > 0) {
        // Legato return to previous held note
        targetFreqHz_ = midiToHz(static_cast<float>(heldNoteStack_[static_cast<size_t>(heldNotesCount_ - 1)]));
    } else {
        ampEnv_.noteOff();
        fltEnv_.noteOff();
    }
}

void AngelBassDevice::mutatePreset(uint32_t seed) {
    uint32_t rng = (seed != 0u) ? seed : (mutateCounter_++ * 747796405u + 2891336453u);
    auto nextFloat = [&rng]() -> float {
        rng = rng * 1664525u + 1013904223u;
        return (static_cast<float>(rng & 0x00FFFFFFu) / 8388608.0f) - 1.0f;
    };

    auto nudgeParam = [&](const juce::String& id, float pctSpan) {
        if (auto* p = getApvts().getParameter(id)) {
            const float curNorm = p->getValue();
            const float nextNorm = std::clamp(curNorm + nextFloat() * pctSpan, 0.06f, 0.94f);
            p->setValueNotifyingHost(nextNorm);
        }
    };

    nudgeParam("punch", 0.14f);
    nudgeParam("drive", 0.14f);
    nudgeParam("tone", 0.14f);
    nudgeParam("decay", 0.12f);
}

std::string AngelBassDevice::inspirePreset(uint32_t seed) {
    uint32_t rng = (seed != 0u) ? seed : (mutateCounter_++ * 2654435761u + 1013904223u);
    auto next01 = [&rng]() -> float {
        rng = rng * 1664525u + 1013904223u;
        return static_cast<float>(rng & 0x00FFFFFFu) / 16777216.0f;
    };
    auto randRange = [&](float lo, float hi) -> float {
        return lo + next01() * (hi - lo);
    };
    auto randInt = [&](int lo, int hi) -> int {
        return lo + static_cast<int>(next01() * static_cast<float>(hi - lo + 1)) % (hi - lo + 1);
    };
    auto setRaw = [&](const juce::String& id, float val) {
        if (auto* p = getApvts().getParameter(id)) {
            p->setValueNotifyingHost(p->convertTo0to1(val));
        }
    };

    const int archetype = randInt(0, 5);
    std::string label = "Inspire: Bass";

    setRaw("sub_octave", randInt(0, 1) ? 1.0f : 0.0f);
    setRaw("sub_boost", randRange(35.0f, 75.0f));
    setRaw("glide", randRange(12.0f, 85.0f));
    setRaw("drive_mode", static_cast<float>(randInt(0, 3)));
    setRaw("filter_mode", static_cast<float>(randInt(0, 3)));
    setRaw("filter_res", randRange(0.12f, 0.55f));
    setRaw("flt_env", randRange(20.0f, 78.0f));
    setRaw("bass_chorus", randRange(0.0f, 45.0f));
    setRaw("osc2_level", randRange(15.0f, 75.0f));
    setRaw("osc3_level", randRange(0.0f, 45.0f));
    setRaw("osc4_level", randRange(0.0f, 55.0f));

    switch (archetype) {
        case 0: { // Hard / Yeat / Trap 808
            setRaw("flavor", 0.0f);
            setRaw("punch", randRange(60.0f, 96.0f));
            setRaw("decay", randRange(900.0f, 2600.0f));
            setRaw("drive", randRange(35.0f, 92.0f));
            setRaw("tone", randRange(650.0f, 3800.0f));
            setRaw("width", randRange(0.0f, 18.0f));
            setRaw("reese_motion", 0.0f);
            label = "Inspire: Dystopian 808";
            break;
        }
        case 1: { // Amapiano / Afrobeats Log Drum
            setRaw("flavor", 1.0f);
            setRaw("punch", randRange(72.0f, 98.0f));
            setRaw("decay", randRange(320.0f, 950.0f));
            setRaw("drive", randRange(25.0f, 68.0f));
            setRaw("tone", randRange(900.0f, 3200.0f));
            setRaw("width", randRange(5.0f, 30.0f));
            setRaw("reese_motion", 0.0f);
            label = "Inspire: Log Drum";
            break;
        }
        case 2: { // James Blake / Moog Sub
            setRaw("flavor", 2.0f);
            setRaw("punch", randRange(15.0f, 52.0f));
            setRaw("decay", randRange(1200.0f, 2800.0f));
            setRaw("drive", randRange(14.0f, 48.0f));
            setRaw("tone", randRange(320.0f, 1400.0f));
            setRaw("width", randRange(0.0f, 25.0f));
            setRaw("reese_motion", randRange(10.0f, 40.0f));
            label = "Inspire: Analog Sub";
            break;
        }
        case 3: { // 2077 / Astroworld Dark Reese
            setRaw("flavor", 3.0f);
            setRaw("punch", randRange(18.0f, 45.0f));
            setRaw("decay", randRange(1800.0f, 3200.0f));
            setRaw("drive", randRange(42.0f, 88.0f));
            setRaw("tone", randRange(950.0f, 3600.0f));
            setRaw("width", randRange(65.0f, 96.0f));
            setRaw("reese_motion", randRange(45.0f, 92.0f));
            setRaw("bass_chorus", randRange(25.0f, 70.0f));
            label = "Inspire: 2077 Reese";
            break;
        }
        case 4: { // Acid 303 Squelch Bass
            setRaw("flavor", 2.0f);
            setRaw("punch", randRange(45.0f, 80.0f));
            setRaw("decay", randRange(550.0f, 1400.0f));
            setRaw("drive", randRange(45.0f, 85.0f));
            setRaw("tone", randRange(800.0f, 2800.0f));
            setRaw("filter_mode", 3.0f);
            setRaw("filter_res", randRange(0.55f, 0.78f));
            setRaw("flt_env", randRange(62.0f, 92.0f));
            setRaw("width", randRange(0.0f, 20.0f));
            label = "Inspire: Acid Bass";
            break;
        }
        default: { // Neuro Growl Reese
            setRaw("flavor", 3.0f);
            setRaw("punch", randRange(35.0f, 70.0f));
            setRaw("decay", randRange(1600.0f, 2800.0f));
            setRaw("drive", randRange(68.0f, 96.0f));
            setRaw("drive_mode", 3.0f);
            setRaw("tone", randRange(1400.0f, 4800.0f));
            setRaw("width", randRange(70.0f, 95.0f));
            setRaw("reese_motion", randRange(65.0f, 96.0f));
            label = "Inspire: Neuro Growl";
            break;
        }
    }

    return label;
}

void AngelBassDevice::processNativeBlock(juce::AudioBuffer<float>& buffer,
                                           juce::MidiBuffer& midiMessages,
                                           const MusicalContext& ctx) {
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    if (numSamples <= 0 || buffer.getNumChannels() < 2) return;

    buffer.clear();
    flushPreviewQueue();

    const float glideMs = pGlide_->getNext();
    pGlide_->skip(numSamples - 1);

    for (const auto meta : midiMessages) {
        const auto msg = meta.getMessage();
        if (msg.isNoteOn()) {
            handleNoteOn(msg.getNoteNumber(), msg.getFloatVelocity(), glideMs);
        } else if (msg.isNoteOff()) {
            handleNoteOff(msg.getNoteNumber());
        } else if (msg.isPitchWheel()) {
            const float norm = (static_cast<float>(msg.getPitchWheelValue()) - 8192.0f) / 8192.0f;
            pitchBendSemis_ = norm * 12.0f;
        } else if (msg.isAllNotesOff() || msg.isAllSoundOff()) {
            heldNotesCount_ = 0;
            ampEnv_.noteOff();
            fltEnv_.noteOff();
        }
    }

    const auto flavor = static_cast<Flavor>(std::clamp(static_cast<int>(getParamValue("flavor", 0.0f)), 0, 3));
    const float punch01 = pPunch_->getNext() * 0.01f;
    const float decaySec = pDecay_->getNext() * 0.001f;
    const float drive01 = pDrive_->getNext() * 0.01f;
    const float toneHz = pTone_->getNext();
    const float width01 = pWidth_->getNext() * 0.01f;
    const float subBoost01 = pSubBoost_->getNext() * 0.01f;
    const float outGain = juce::Decibels::decibelsToGain(pOutGain_->getNext());
    const bool subOctave = getParamValue("sub_octave", 0.0f) >= 0.5f;
    const int driveMode = std::clamp(static_cast<int>(getParamValue("drive_mode", 0.0f)), 0, 3);
    const float fltEnvAmt01 = getParamValue("filter_env_amt", 25.0f) * 0.01f;
    const float reeseMotion01 = getParamValue("reese_motion", 0.0f) * 0.01f;

    // 4-Oscillator & Filter/Chorus extensions
    const int osc1WaveIdx = std::clamp(static_cast<int>(getParamValue("osc1_wave", 0.0f)), 0, 2);
    const float osc1Level = getParamValue("osc1_level", 100.0f) * 0.01f;

    const int osc2WaveIdx = std::clamp(static_cast<int>(getParamValue("osc2_wave", 0.0f)), 0, 4);
    const int osc2Semi = std::clamp(static_cast<int>(std::llround(getParamValue("osc2_semi", 0.0f))), -12, 24);
    const float osc2PitchRatio = std::pow(2.0f, static_cast<float>(osc2Semi) / 12.0f);
    const float osc2Level = getParamValue("osc2_level", 0.0f) * 0.01f;
    const float osc2Pwm01 = getParamValue("osc2_pwm", 0.0f) * 0.01f;

    const int osc3Mode = std::clamp(static_cast<int>(getParamValue("osc3_mode", 0.0f)), 0, 4);
    const float osc3Level = getParamValue("osc3_level", 0.0f) * 0.01f;
    const float osc3DecayMs = std::clamp(getParamValue("osc3_decay_ms", 45.0f), 8.0f, 260.0f);

    const int osc4WaveIdx = std::clamp(static_cast<int>(getParamValue("osc4_wave", 1.0f)), 0, 3);
    static constexpr float kOsc4SemiTable[4] = { 0.0f, 7.0f, 12.0f, -12.0f };
    const int osc4SemiIdx = std::clamp(static_cast<int>(getParamValue("osc4_semi", 0.0f)), 0, 3);
    const float osc4PitchRatio = std::pow(2.0f, kOsc4SemiTable[osc4SemiIdx] / 12.0f);
    const float osc4Level = getParamValue("osc4_level", 0.0f) * 0.01f;

    const int filterModeIdx = std::clamp(static_cast<int>(getParamValue("filter_mode", 0.0f)), 0, 4);
    const float filterRes = std::clamp(getParamValue("filter_res", 0.16f), 0.0f, 0.90f);
    const float bassChorus01 = getParamValue("bass_chorus", 0.0f) * 0.01f;
    const float fmGrit01 = getParamValue("fm_grit", 0.0f) * 0.01f;
    const float modLfoRate = getParamValue("mod_lfo_rate", 2.0f);
    const bool modLfoSync = getParamValue("mod_lfo_sync", 0.0f) >= 0.5f;
    const float modLfoDepth = getParamValue("mod_lfo_depth", 0.0f) * 0.01f;
    const int modLfoTarget = std::clamp(static_cast<int>(getParamValue("mod_lfo_target", 0.0f)), 0, 4);
    const int modLfoShapeIdx = std::clamp(static_cast<int>(getParamValue("mod_lfo_shape", 0.0f)), 0, 3);
    const auto modLfoShape = static_cast<SynthLfo::Shape>(modLfoShapeIdx);

    static constexpr WavetableId kOsc1Waves[3] = { WavetableId::PureSine, WavetableId::WarmTriangle, WavetableId::WarmSub };
    static constexpr WavetableId kOsc2Waves[5] = { WavetableId::AnalogSaw, WavetableId::PulseSquare, WavetableId::WarmTriangle, WavetableId::DarkOrgan, WavetableId::GrittyReese };
    static constexpr WavetableId kOsc4Waves[4] = { WavetableId::SuperSaw, WavetableId::GrittyReese, WavetableId::PulseSquare, WavetableId::MetallicFM };
    const WavetableId osc1Wt = kOsc1Waves[osc1WaveIdx];
    const WavetableId osc2Wt = kOsc2Waves[osc2WaveIdx];
    const WavetableId osc4Wt = kOsc4Waves[osc4WaveIdx];

    pPunch_->skip(numSamples - 1);
    pDecay_->skip(numSamples - 1);
    pDrive_->skip(numSamples - 1);
    pTone_->skip(numSamples - 1);
    pWidth_->skip(numSamples - 1);
    pSubBoost_->skip(numSamples - 1);
    pOutGain_->skip(numSamples - 1);

    // Configure envelopes per flavor
    if (flavor == Flavor::Bass808 || flavor == Flavor::LogDrum) {
        ampEnv_.setParameters(0.002f, decaySec, 0.05f, std::min(0.18f, decaySec * 0.35f));
        fltEnv_.setParameters(0.001f, 0.06f, 0.0f, 0.05f);
    } else {
        ampEnv_.setParameters(0.004f, decaySec, 0.85f, 0.16f);
        fltEnv_.setParameters(0.003f, 0.28f, 0.25f, 0.18f);
    }

    const double sr = std::max(8000.0, getEffectiveProcessingSampleRate());
    const float srF = static_cast<float>(sr);

    // Update 65 Hz RBJ Low-Shelf EQ when sub_boost or sample rate changes
    const float subBoostDb = subBoost01 * 9.0f;
    if (std::abs(sr - lastSr_) > 1.0 || std::abs(subBoostDb - lastSubBoostDb_) > 0.05f) {
        lastSr_ = sr;
        lastSubBoostDb_ = subBoostDb;
        subShelfL_.set(sr, 65.0f, subBoostDb);
        subShelfR_.set(sr, 65.0f, subBoostDb);
    }

    const float glideCoeff = (glideMs > 0.5f)
        ? std::exp(-1.0f / (0.001f * glideMs * srF))
        : 0.0f;

    // Fast pitch-drop & knock decay coefficients
    const float pitchDropSec = 0.012f + 0.055f * (1.0f - 0.5f * punch01);
    const float pitchEnvCoeff = std::exp(-4.5f / std::max(8.0f, pitchDropSec * srF));
    const float knockDecaySec = 0.035f + 0.055f * punch01;
    const float knockEnvCoeff = std::exp(-4.5f / std::max(8.0f, knockDecaySec * srF));
    const float osc3EnvCoeff = std::exp(-4.5f / std::max(8.0f, 0.001f * osc3DecayMs * srF));
    const int chorusSize = static_cast<int>(chorusBufL_.size());
    const double chorusInc = 0.42 / sr;

    const auto& bank = SynthWavetableBank::instance();
    float* outL = buffer.getWritePointer(0);
    float* outR = buffer.getWritePointer(1);

    float corrNum = 0.0f;
    float corrDenL = 0.0f;
    float corrDenR = 0.0f;

    for (int i = 0; i < numSamples; ++i) {
        const float amp = ampEnv_.process();
        if (!ampEnv_.isActive()) {
            noteActive_ = false;
            break;
        }
        const float fEnv = fltEnv_.process();

        if (glideCoeff > 0.0f) {
            currentFreqHz_ = targetFreqHz_ + (currentFreqHz_ - targetFreqHz_) * glideCoeff;
        } else {
            currentFreqHz_ = targetFreqHz_;
        }

        smoothedBendSemis_ += 0.02f * (pitchBendSemis_ - smoothedBendSemis_);
        const float bendRatio = std::pow(2.0f, smoothedBendSemis_ / 12.0f);

        pitchEnvLevel_ *= pitchEnvCoeff;
        knockEnvLevel_ *= knockEnvCoeff;
        osc3EnvLevel_ *= osc3EnvCoeff;

        float modLfoVal = 0.0f;
        if (modLfoDepth > 0.001f) {
            modLfoVal = modLfo_.process(modLfoShape, modLfoRate, modLfoSync, ctx.bpm);
            if (modLfoShapeIdx == 2) modLfoVal = -modLfoVal;
        }

        const float pitchWobbleRatio = (modLfoTarget == 4 && modLfoDepth > 0.001f)
            ? std::pow(2.0f, (modLfoVal * modLfoDepth * 2.0f) / 12.0f)
            : 1.0f;
        const float effFmGrit = std::clamp(
            fmGrit01 + ((modLfoTarget == 1) ? modLfoVal * modLfoDepth * 0.65f : 0.0f),
            0.0f, 1.0f);
        const float effOsc2Pwm = std::clamp(
            osc2Pwm01 + ((modLfoTarget == 3) ? modLfoVal * modLfoDepth * 0.65f : 0.0f),
            0.0f, 1.0f);

        float sigL = 0.0f;
        float sigR = 0.0f;
        const float baseFreq = currentFreqHz_ * bendRatio * pitchWobbleRatio;

        if (flavor == Flavor::Bass808) {
            const float punchSemis = (12.0f + 24.0f * punch01) * pitchEnvLevel_;
            const float freq = baseFreq * std::pow(2.0f, punchSemis / 12.0f);
            subPhase_ += static_cast<double>(freq) / sr;
            if (subPhase_ >= 1.0) subPhase_ -= 1.0;

            const float core = bank.sampleMorphed(
                osc1Wt, WavetableId::WarmSub, 0.20f + 0.45f * drive01,
                static_cast<float>(subPhase_), freq, srF);

            sigL = sigR = core * osc1Level;
        } else if (flavor == Flavor::LogDrum) {
            const float pitchBump = (14.0f * punch01) * pitchEnvLevel_;
            const float freq = baseFreq * std::pow(2.0f, pitchBump / 12.0f);

            knockModPhase_ += static_cast<double>(freq * 2.5f) / sr;
            if (knockModPhase_ >= 1.0) knockModPhase_ -= 1.0;
            const float fmMod = std::sin(static_cast<float>(kTwoPi * knockModPhase_)) * (0.28f * punch01 * knockEnvLevel_);

            subPhase_ += static_cast<double>(freq) / sr;
            if (subPhase_ >= 1.0) subPhase_ -= 1.0;

            const float knockWave = bank.sample(WavetableId::WoodyMarimba, static_cast<float>(subPhase_) + fmMod, freq, srF);
            const float subBody = bank.sample(osc1Wt, static_cast<float>(subPhase_), freq, srF);
            const float knockMix = 0.65f * knockEnvLevel_ * (0.4f + 0.6f * punch01);

            sigL = sigR = (subBody * (1.0f - 0.35f * knockMix) + knockWave * knockMix) * osc1Level;
        } else if (flavor == Flavor::SubMoog) {
            subPhase_ += static_cast<double>(baseFreq) / sr;
            if (subPhase_ >= 1.0) subPhase_ -= 1.0;

            const float raw = bank.sampleMorphed(
                osc1Wt, WavetableId::AnalogSaw, 0.35f + 0.35f * drive01,
                static_cast<float>(subPhase_), baseFreq, srF);
            sigL = sigR = raw * osc1Level;
        } else { // Flavor::Reese
            subPhase_ += static_cast<double>(baseFreq) / sr;
            if (subPhase_ >= 1.0) subPhase_ -= 1.0;
            const float subCore = bank.sample(osc1Wt, static_cast<float>(subPhase_), baseFreq, srF) * (osc1Level * 0.45f);
            const auto [rL, rR] = reeseOsc_.process(
                osc4Wt, WavetableId::SuperSaw, 0.35f,
                baseFreq * osc4PitchRatio, 5, 0.25f + 0.55f * width01, width01, 2.0f, effFmGrit * 0.65f, 0.15f);
            sigL = subCore + rL * (0.70f + 0.30f * osc4Level);
            sigR = subCore + rR * (0.70f + 0.30f * osc4Level);
        }

        // Osc 2: Mid-Bass Character Oscillator with optional PWM & FM Grit
        if (osc2Level > 0.001f) {
            const float s2 = osc2_.process(
                osc2Wt, baseFreq * osc2PitchRatio,
                (effOsc2Pwm > 0.001f ? OscWarpMode::Pwm : OscWarpMode::None), effOsc2Pwm) * osc2Level * 0.65f;
            sigL += s2;
            sigR += s2;
        }

        // Osc 3: Dedicated Percussive Attack / Knock Layer
        if (osc3Mode > 0 && osc3Level > 0.001f && osc3EnvLevel_ > 1.0e-4f) {
            float kSig = 0.0f;
            const float kFreq = baseFreq * (1.0f + 2.5f * osc3EnvLevel_);
            osc3Phase_ += static_cast<double>(kFreq) / sr;
            if (osc3Phase_ >= 1.0) osc3Phase_ -= 1.0;
            if (osc3Mode == 1) { // FM Log Knock
                osc3ModPhase_ += static_cast<double>(kFreq * 2.76f) / sr;
                if (osc3ModPhase_ >= 1.0) osc3ModPhase_ -= 1.0;
                const float mod = std::sin(static_cast<float>(kTwoPi * osc3ModPhase_)) * 0.45f * osc3EnvLevel_;
                kSig = std::sin(static_cast<float>(kTwoPi * (osc3Phase_ + mod)));
            } else if (osc3Mode == 2) { // Woody Pluck
                kSig = bank.sample(WavetableId::WoodyMarimba, static_cast<float>(osc3Phase_), kFreq, srF);
            } else if (osc3Mode == 3) { // Drill Beater Click
                osc3ModPhase_ += static_cast<double>(kFreq * 5.4f) / sr;
                if (osc3ModPhase_ >= 1.0) osc3ModPhase_ -= 1.0;
                kSig = std::sin(static_cast<float>(kTwoPi * osc3ModPhase_)) * osc3EnvLevel_;
            } else { // Organ Donk FM
                osc3ModPhase_ += static_cast<double>(baseFreq * 3.0f) / sr;
                if (osc3ModPhase_ >= 1.0) osc3ModPhase_ -= 1.0;
                const float mod = std::sin(static_cast<float>(kTwoPi * osc3ModPhase_)) * 0.38f;
                kSig = bank.sample(WavetableId::DarkOrgan, static_cast<float>(osc3Phase_) + mod, baseFreq * 2.0f, srF);
            }
            const float kOut = kSig * osc3EnvLevel_ * osc3Level * 0.70f;
            sigL += kOut;
            sigR += kOut;
        }

        // Osc 4: Stereo Top-End / Grit Layer (in non-Reese flavors when osc4_level > 0)
        if (flavor != Flavor::Reese && osc4Level > 0.001f) {
            const auto [tL, tR] = reeseOsc_.process(
                osc4Wt, WavetableId::SuperSaw, 0.25f,
                baseFreq * osc4PitchRatio, 3, 0.18f + 0.45f * width01, width01, 2.0f, effFmGrit * 0.65f, 0.10f);
            sigL += tL * osc4Level * 0.50f;
            sigR += tR * osc4Level * 0.50f;
        }

        // Optional Sub Octave
        if (subOctave) {
            const float subFreq = (currentFreqHz_ * bendRatio) * 0.5f;
            subOctPhase_ += static_cast<double>(subFreq) / sr;
            if (subOctPhase_ >= 1.0) subOctPhase_ -= 1.0;
            const float oct = std::sin(static_cast<float>(kTwoPi * subOctPhase_)) * (0.35f + 0.35f * subBoost01);
            sigL += oct;
            sigR += oct;
        }

        // Selectable Drive Topology (with optional Split-Band < 120 Hz Clean Sub preservation)
        const bool splitBandDrive = getParamValue("split_band_drive", 0.0f) >= 0.5f;
        if (drive01 > 0.001f) {
            auto shapeSample = [&](float x) -> float {
                switch (driveMode) {
                    case 1: { // Tape Sat
                        const float g = 1.0f + drive01 * 3.2f;
                        return fastTanh(x * g * 1.15f) / (1.0f + drive01 * 0.45f);
                    }
                    case 2: { // Hard Clip
                        const float g = 1.0f + drive01 * 5.0f;
                        return std::clamp(x * g, -0.92f, 0.92f) / (1.0f + drive01 * 0.45f);
                    }
                    case 3: { // Wavefold / Fuzz
                        const float g = 1.0f + drive01 * 4.5f;
                        const float folded = std::sin(x * g * 1.25f);
                        const float sat = fastTanh(x * g * 1.4f);
                        return (0.65f * folded + 0.35f * sat) / (1.0f + drive01 * 0.35f);
                    }
                    case 0: // Warm Tube
                    default: {
                        const float g = 1.0f + drive01 * 3.8f;
                        return fastTanh(x * g + 0.12f * drive01 * x * x) / (1.0f + drive01 * 0.55f);
                    }
                }
            };
            if (splitBandDrive) {
                const float cleanLowL = driveXoverL_.process(sigL, SynthZdfFilter::Mode::LP12, 120.0f, 0.0f, 0.0f);
                const float cleanLowR = driveXoverR_.process(sigR, SynthZdfFilter::Mode::LP12, 120.0f, 0.0f, 0.0f);
                const float cleanMono = 0.5f * (cleanLowL + cleanLowR);
                const float topL = shapeSample(sigL - cleanLowL);
                const float topR = shapeSample(sigR - cleanLowR);
                sigL = cleanMono + topL;
                sigR = cleanMono + topR;
            } else {
                sigL = shapeSample(sigL);
                sigR = shapeSample(sigR);
            }
        }

        // MSEG wobble modulation
        const float msegDepth = getParamValue("mseg_depth", 0.0f) * 0.01f;
        float msegCutoffRatio = 1.0f;
        if (msegDepth > 0.001f) {
            const auto msegMode = static_cast<SynthMseg::Mode>(
                std::clamp(static_cast<int>(getParamValue("mseg_mode", 1.0f)), 0, 2));
            const float msegRate = getParamValue("mseg_rate", 2.0f);
            const bool msegSync = getParamValue("mseg_sync", 1.0f) >= 0.5f;
            const float mVal = mseg_.process(msegMode, msegRate, msegSync, ctx.bpm, 1.0f);
            msegCutoffRatio = std::pow(2.0f, (mVal * 2.0f - 1.0f) * msegDepth * 2.5f);
        }

        // Tone filter with unlocked resonance, topologies (LP12, LP24, WarmLadder, Acid303, BP12) & Filter Env + Mod LFO + MSEG
        const float lfoCutoffRatio = (modLfoTarget == 0 && modLfoDepth > 0.001f)
            ? std::pow(2.0f, modLfoVal * modLfoDepth * 2.5f)
            : 1.0f;
        const float effTone = std::clamp(toneHz * (1.0f + fEnv * (0.4f + 2.8f * fltEnvAmt01)) * lfoCutoffRatio * msegCutoffRatio, 60.0f, 16000.0f);
        static constexpr SynthZdfFilter::Mode kBassFltModes[5] = {
            SynthZdfFilter::Mode::LP12,
            SynthZdfFilter::Mode::LP24,
            SynthZdfFilter::Mode::WarmLadder,
            SynthZdfFilter::Mode::Acid303,
            SynthZdfFilter::Mode::BP12
        };
        const auto fltMode = kBassFltModes[filterModeIdx];
        sigL = mainFilterL_.process(sigL, fltMode, effTone, filterRes, drive01 * 0.25f);
        sigR = mainFilterR_.process(sigR, fltMode, effTone, filterRes, drive01 * 0.25f);

        // True 65 Hz RBJ Low-Shelf EQ for club sub_boost (0 .. +9 dB)
        if (subBoost01 > 0.005f) {
            sigL = subShelfL_.process(sigL);
            sigR = subShelfR_.process(sigR);
        }

        // Mono-Safe Sub Crossover (< 120 Hz strictly mono) + Reese Motion + >120 Hz Bass Chorus
        const bool modNotchActive = (modLfoTarget == 2 && modLfoDepth > 0.001f);
        const bool needStereoSplit = (flavor == Flavor::Reese || osc4Level > 0.001f || bassChorus01 > 0.001f || reeseMotion01 > 0.01f || modNotchActive);
        if (needStereoSplit) {
            const float lowL = xoverLpL_.process(sigL, SynthZdfFilter::Mode::LP12, 120.0f, 0.0f, 0.0f);
            const float lowR = xoverLpR_.process(sigR, SynthZdfFilter::Mode::LP12, 120.0f, 0.0f, 0.0f);
            float highL = sigL - lowL;
            float highR = sigR - lowR;

            const float effNotchAmt = std::max(reeseMotion01, modNotchActive ? modLfoDepth : 0.0f);
            if (effNotchAmt > 0.01f) {
                const float lfo = modNotchActive
                    ? modLfoVal
                    : reeseLfo_.process(SynthLfo::Shape::Sine, 0.22f + reeseMotion01 * 0.85f, false, 120.0);
                const float notchHz = 850.0f * std::pow(2.0f, lfo * (0.8f + 1.6f * effNotchAmt));
                const float res = 0.25f + 0.55f * effNotchAmt;
                const float nL = reeseNotchL_.process(highL, SynthZdfFilter::Mode::Notch12, notchHz, res, 0.0f);
                const float nR = reeseNotchR_.process(highR, SynthZdfFilter::Mode::Notch12, notchHz * 1.12f, res, 0.0f);
                highL = highL + effNotchAmt * (nL - highL);
                highR = highR + effNotchAmt * (nR - highR);
            }

            if (bassChorus01 > 0.001f && chorusSize > 4) {
                chorusBufL_[static_cast<size_t>(chorusWrite_)] = highL;
                chorusBufR_[static_cast<size_t>(chorusWrite_)] = highR;
                chorusPhase_ += chorusInc;
                if (chorusPhase_ >= 1.0) chorusPhase_ -= 1.0;
                const float lfoL = 0.5f + 0.5f * std::sin(static_cast<float>(kTwoPi * chorusPhase_));
                const float lfoR = 0.5f + 0.5f * std::cos(static_cast<float>(kTwoPi * chorusPhase_));
                const float dL = (0.005f + 0.007f * lfoL) * srF;
                const float dR = (0.006f + 0.007f * lfoR) * srF;
                auto readC = [&](const std::vector<float>& b, float d) -> float {
                    float rp = static_cast<float>(chorusWrite_) - d;
                    if (rp < 0.0f) rp += static_cast<float>(chorusSize);
                    const int i0 = static_cast<int>(rp) % chorusSize;
                    const int i1 = (i0 + 1) % chorusSize;
                    const float f = rp - std::floor(rp);
                    return b[static_cast<size_t>(i0)] + f * (b[static_cast<size_t>(i1)] - b[static_cast<size_t>(i0)]);
                };
                highL = highL * (1.0f - 0.45f * bassChorus01) + readC(chorusBufL_, dL) * (0.65f * bassChorus01);
                highR = highR * (1.0f - 0.45f * bassChorus01) + readC(chorusBufR_, dR) * (0.65f * bassChorus01);
                chorusWrite_ = (chorusWrite_ + 1) % chorusSize;
            }

            const float lowMono = 0.5f * (lowL + lowR);
            sigL = lowMono + highL;
            sigR = lowMono + highR;
            corrNum += lowMono * lowMono;
            corrDenL += lowMono * lowMono;
            corrDenR += lowMono * lowMono;
        } else {
            corrNum += sigL * sigR;
            corrDenL += sigL * sigL;
            corrDenR += sigR * sigR;
        }

        const float envGain = amp * velocity_ * 0.78f * outGain;
        const float ceilDb = std::clamp(getParamValue("clipper_ceiling_db", 0.0f), -6.0f, 0.0f);
        const float ceilLin = std::pow(10.0f, ceilDb / 20.0f);
        float finalL = ceilLin * fastTanh((sigL * envGain) / std::max(0.1f, ceilLin));
        float finalR = ceilLin * fastTanh((sigR * envGain) / std::max(0.1f, ceilLin));
        if (!std::isfinite(finalL)) finalL = 0.0f;
        if (!std::isfinite(finalR)) finalR = 0.0f;

        outL[i] = finalL;
        outR[i] = finalR;
        if ((i & 1) == 0) {
            pushScopeSample(0.5f * (finalL + finalR));
        }
    }

    const float denom = std::sqrt(std::max(1.0e-12f, corrDenL * corrDenR));
    subMonoCorrelation_.store(std::clamp(corrNum / denom, -1.0f, 1.0f), std::memory_order_relaxed);
}

} // namespace angeldaw
