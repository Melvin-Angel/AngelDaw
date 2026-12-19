#include "AngelSynthDevice.h"

#include <algorithm>
#include <cmath>

namespace angeldaw {

namespace {
constexpr double kTwoPi = 6.28318530717958647692;

inline float midiToHz(float midiNote) noexcept {
    return 440.0f * std::pow(2.0f, (midiNote - 69.0f) / 12.0f);
}

inline float fmRatioFromIndex(int idx) noexcept {
    static constexpr float kRatios[9] = { 0.5f, 1.0f, 1.41421356f, 2.0f, 2.76f, 3.0f, 3.5f, 4.0f, 5.4f };
    return kRatios[std::clamp(idx, 0, 8)];
}
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout AngelSynthDevice::createParameterLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    auto pctRange = juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f);

    // 1..6: Perform Macros (surfaced first in NativeDeviceStripView)
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"macro_brightness", 1}, "Brightness", pctRange, 50.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"macro_shape", 1}, "Shape", pctRange, 50.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"macro_motion", 1}, "Motion", pctRange, 50.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"macro_texture", 1}, "Texture", pctRange, 50.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"macro_space", 1}, "Space", pctRange, 50.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"macro_warmth", 1}, "Warmth", pctRange, 50.0f));

    // Wavetable Choices
    juce::StringArray waveChoices;
    for (int i = 0; i < SynthWavetableBank::kNumTables; ++i) {
        waveChoices.add(SynthWavetableBank::getName(static_cast<WavetableId>(i)));
    }
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"osc_a_wave", 1}, "Osc A Wave", waveChoices, static_cast<int>(WavetableId::ElectricTine)));
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"osc_b_wave", 1}, "Osc B Wave", waveChoices, static_cast<int>(WavetableId::WarmTriangle)));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"osc_morph", 1}, "Morph", juce::NormalisableRange<float>(0.0f, 1.0f, 0.005f), 0.22f));
    layout.add(std::make_unique<juce::AudioParameterInt>(
        juce::ParameterID{"osc_unison", 1}, "Unison", 1, 5, 2));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"osc_detune", 1}, "Detune", pctRange, 12.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"osc_spread", 1}, "Spread", pctRange, 55.0f));
    layout.add(std::make_unique<juce::AudioParameterInt>(
        juce::ParameterID{"osc_b_semi", 1}, "Osc B Semi", -24, 24, 0));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"osc_b_detune", 1}, "Osc B Detune",
        juce::NormalisableRange<float>(-50.0f, 50.0f, 0.5f), 0.0f));

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"fm_ratio", 1}, "FM Ratio",
        juce::StringArray{"0.5x", "1x", "1.414x", "2x", "2.76x", "3x", "3.5x", "4x", "5.4x"}, 3));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"fm_depth", 1}, "FM Depth", pctRange, 16.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"fm_decay_ms", 1}, "FM Decay",
        juce::NormalisableRange<float>(20.0f, 2000.0f, 1.0f, 0.4f), 400.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"pitch_env_st", 1}, "Pitch Env",
        juce::NormalisableRange<float>(-24.0f, 24.0f, 0.25f), 0.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"pitch_env_ms", 1}, "Pitch Env ms",
        juce::NormalisableRange<float>(5.0f, 150.0f, 0.5f, 0.5f), 20.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"sub_level", 1}, "Sub Level", pctRange, 15.0f));

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"texture_mode", 1}, "Texture Mode",
        juce::StringArray{"Vinyl Warmth", "Breathy Air", "Pink Dust", "Bell Shimmer"}, 0));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"texture_level", 1}, "Texture Level", pctRange, 12.0f));

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"filter_type", 1}, "Filter Type",
        juce::StringArray{"LP 12dB", "LP 24dB", "HP 12dB", "BP 12dB", "Warm Ladder", "Notch 12dB", "Comb +", "Comb -"}, 4));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"filter_cutoff", 1}, "Cutoff",
        juce::NormalisableRange<float>(20.0f, 20000.0f, 1.0f, 0.28f), 3800.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"filter_res", 1}, "Resonance",
        juce::NormalisableRange<float>(0.0f, 0.95f, 0.005f), 0.12f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"filter_env_amt", 1}, "Filter Env",
        juce::NormalisableRange<float>(-100.0f, 100.0f, 0.5f), 28.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"filter_key_track", 1}, "Key Track", pctRange, 50.0f));

    auto envTimeRange = juce::NormalisableRange<float>(0.001f, 5.0f, 0.001f, 0.35f);
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"amp_attack", 1}, "Amp Attack", envTimeRange, 0.004f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"amp_decay", 1}, "Amp Decay", envTimeRange, 0.65f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"amp_sustain", 1}, "Amp Sustain",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.005f), 0.55f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"amp_release", 1}, "Amp Release", envTimeRange, 0.45f));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"flt_attack", 1}, "Flt Attack", envTimeRange, 0.004f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"flt_decay", 1}, "Flt Decay", envTimeRange, 0.45f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"flt_sustain", 1}, "Flt Sustain",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.005f), 0.25f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"flt_release", 1}, "Flt Release", envTimeRange, 0.35f));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"lfo_rate", 1}, "LFO Rate",
        juce::NormalisableRange<float>(0.05f, 20.0f, 0.01f, 0.4f), 1.8f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"lfo_depth", 1}, "LFO Depth", pctRange, 10.0f));
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"lfo_target", 1}, "LFO Target",
        juce::StringArray{"Pitch", "Filter", "Pan", "Morph", "Tremolo", "Warp", "FM Depth", "Resonance"}, 0));
    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"lfo_sync", 1}, "LFO Sync", false));
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"lfo_shape", 1}, "LFO Shape",
        juce::StringArray{"Sine", "Triangle", "Saw Down", "Sample & Hold"}, 0));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"fx_chorus", 1}, "Chorus", pctRange, 32.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"fx_delay", 1}, "Delay", pctRange, 18.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"fx_reverb", 1}, "Reverb", pctRange, 32.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"fx_warmth", 1}, "Tape Warmth", pctRange, 24.0f));

    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"mono_legato", 1}, "Mono / Legato", false));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"glide_ms", 1}, "Glide",
        juce::NormalisableRange<float>(0.0f, 400.0f, 0.5f, 0.5f), 0.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"master_gain", 1}, "Gain",
        juce::NormalisableRange<float>(-24.0f, 12.0f, 0.1f), 0.0f));

    // 4-Oscillator Hybrid Engine Extensions (100% backward-compatible defaults)
    auto panRange = juce::NormalisableRange<float>(-100.0f, 100.0f, 0.5f);
    auto detuneCtRange = juce::NormalisableRange<float>(-50.0f, 50.0f, 0.5f);

    // Osc 1 Warp & Level
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"osc1_warp_mode", 1}, "Osc 1 Warp Mode",
        juce::StringArray{"None", "PWM", "Wavefold", "Hard Sync", "Asym Bend"}, 0));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"osc1_warp_amt", 1}, "Osc 1 Warp", pctRange, 0.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"osc1_level", 1}, "Osc 1 Level", pctRange, 100.0f));

    // Osc 2 Mode (Mix/Morph, Cross-FM -> Osc 1, Ring Mod x Osc 1), Level & Pan
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"osc2_mode", 1}, "Osc 2 Mode",
        juce::StringArray{"Mix/Morph", "Cross-FM -> Osc 1", "Ring Mod x Osc 1"}, 0));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"osc2_level", 1}, "Osc 2 Level", pctRange, 0.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"osc2_pan", 1}, "Osc 2 Pan", panRange, 0.0f));

    // Osc 3 (Transient / Pluck / Chord Layer)
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"osc3_wave", 1}, "Osc 3 Wave", waveChoices, static_cast<int>(WavetableId::WoodyMarimba)));
    layout.add(std::make_unique<juce::AudioParameterInt>(
        juce::ParameterID{"osc3_semi", 1}, "Osc 3 Semi", -24, 24, 0));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"osc3_detune", 1}, "Osc 3 Detune", detuneCtRange, 0.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"osc3_level", 1}, "Osc 3 Level", pctRange, 0.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"osc3_pan", 1}, "Osc 3 Pan", panRange, 0.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"osc3_decay_ms", 1}, "Osc 3 Decay",
        juce::NormalisableRange<float>(0.0f, 1000.0f, 1.0f, 0.45f), 0.0f));

    // Osc 4 (Air / Sub / Shimmer / Chord 4th Voice)
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"osc4_wave", 1}, "Osc 4 Wave", waveChoices, static_cast<int>(WavetableId::PureSine)));
    layout.add(std::make_unique<juce::AudioParameterInt>(
        juce::ParameterID{"osc4_semi", 1}, "Osc 4 Semi", -24, 24, 12));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"osc4_detune", 1}, "Osc 4 Detune", detuneCtRange, 0.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"osc4_level", 1}, "Osc 4 Level", pctRange, 0.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"osc4_pan", 1}, "Osc 4 Pan", panRange, 0.0f));
    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"osc4_filter_bypass", 1}, "Osc 4 Filter Bypass", false));

    // LFO 2 (Secondary Evolution Modulator)
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"lfo2_rate", 1}, "LFO 2 Rate",
        juce::NormalisableRange<float>(0.05f, 20.0f, 0.01f, 0.4f), 0.45f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"lfo2_depth", 1}, "LFO 2 Depth", pctRange, 0.0f));
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"lfo2_target", 1}, "LFO 2 Target",
        juce::StringArray{"Pitch", "Filter", "Pan", "Morph", "Tremolo", "Warp", "FM Depth", "Resonance"}, 1));
    layout.add(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"lfo2_sync", 1}, "LFO 2 Sync", false));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"env_to_warp", 1}, "Env -> Warp",
        juce::NormalisableRange<float>(-100.0f, 100.0f, 0.5f), 0.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"filter_drive", 1}, "Filter Drive",
        juce::NormalisableRange<float>(0.0f, 24.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("dB")));
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"lfo2_shape", 1}, "LFO 2 Shape",
        juce::StringArray{"Sine", "Triangle", "Saw Down", "Sample & Hold"}, 0));

    // New Character FX
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"fx_phaser", 1}, "Phaser", pctRange, 0.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"fx_lofi", 1}, "Lo-Fi", pctRange, 0.0f));

    // Phase 3: Built-in Arpeggiator & MSEG
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"arp_mode", 1}, "Arp Mode",
        juce::StringArray{"Off", "Up", "Down", "Up/Down", "Random", "Chord"}, 0));
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"arp_rate", 1}, "Arp Rate",
        juce::StringArray{"1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32"}, 3));
    layout.add(std::make_unique<juce::AudioParameterInt>(
        juce::ParameterID{"arp_octaves", 1}, "Arp Octaves", 1, 4, 1));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"arp_gate", 1}, "Arp Gate",
        juce::NormalisableRange<float>(10.0f, 95.0f, 1.0f), 65.0f));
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

    // Per-oscillator unison controls for Osc 2-4 (default 1 for 100% preset compatibility)
    layout.add(std::make_unique<juce::AudioParameterInt>(
        juce::ParameterID{"osc2_unison", 1}, "Osc 2 Unison", 1, 5, 1));
    layout.add(std::make_unique<juce::AudioParameterInt>(
        juce::ParameterID{"osc3_unison", 1}, "Osc 3 Unison", 1, 5, 1));
    layout.add(std::make_unique<juce::AudioParameterInt>(
        juce::ParameterID{"osc4_unison", 1}, "Osc 4 Unison", 1, 5, 1));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"osc_wt_pos", 1}, "WT Position",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.005f), 0.0f));

    return layout;
}

AngelSynthDevice::AngelSynthDevice()
    : NativeDeviceBase(createParameterLayout(), false, false) {
    // Ensure wavetable bank is initialized off audio thread
    (void)SynthWavetableBank::instance();

    pBrightness_ = registerSmoothedParam("macro_brightness", 0.012);
    pShape_      = registerSmoothedParam("macro_shape", 0.012);
    pMotion_     = registerSmoothedParam("macro_motion", 0.012);
    pTexture_    = registerSmoothedParam("macro_texture", 0.012);
    pSpace_      = registerSmoothedParam("macro_space", 0.012);
    pWarmth_     = registerSmoothedParam("macro_warmth", 0.012);
    pCutoff_     = registerSmoothedParam("filter_cutoff", 0.012);
    pMasterGain_ = registerSmoothedParam("master_gain", 0.010);

    loadPreset(0);
}

void AngelSynthDevice::prepareNative(double sampleRate, int maxBlockSize) {
    for (int i = 0; i < kMaxVoices; ++i) {
        auto& v = voices_[static_cast<size_t>(i)];
        v.active = false;
        v.held = false;
        v.osc.prepare(sampleRate, static_cast<uint32_t>(i + 1));
        v.osc2Single.prepare(sampleRate);
        v.osc3.prepare(sampleRate);
        v.osc4.prepare(sampleRate);
        v.texture.prepare(sampleRate, static_cast<uint32_t>(0x10203040u + i * 97u));
        v.filterL.prepare(sampleRate);
        v.filterR.prepare(sampleRate);
        v.combL.prepare(sampleRate);
        v.combR.prepare(sampleRate);
        v.ampEnv.prepare(sampleRate);
        v.fltEnv.prepare(sampleRate);
        v.lfo.prepare(sampleRate);
        v.lfo2.prepare(sampleRate);
    }
    masterFx_.prepare(sampleRate, maxBlockSize);
    mseg_.prepare(sampleRate);
    arp_.prepare(sampleRate);
    activeVoices_.store(0, std::memory_order_relaxed);
}

void AngelSynthDevice::resetNative() {
    for (auto& v : voices_) {
        v.active = false;
        v.held = false;
        v.ampEnv.reset();
        v.fltEnv.reset();
        v.filterL.reset();
        v.filterR.reset();
        v.combL.reset();
        v.combR.reset();
        v.osc2Single.reset(0.0f);
        v.osc3.reset(0.0f);
        v.osc4.reset(0.0f);
        v.osc3EnvLevel = 0.0f;
    }
    masterFx_.reset();
    mseg_.reset();
    arp_.reset();
    pitchBendSemis_ = 0.0f;
    monoHeldCount_ = 0;
    sustainPedal_ = false;
    activeVoices_.store(0, std::memory_order_relaxed);
}

void AngelSynthDevice::triggerPreviewNote(int midiNote, float velocity) noexcept {
    const int w = previewWriteIdx_.load(std::memory_order_relaxed);
    const int next = (w + 1) % kPreviewQueueSize;
    if (next != previewReadIdx_.load(std::memory_order_acquire)) {
        previewQueue_[static_cast<size_t>(w)] = { midiNote, std::clamp(velocity, 0.05f, 1.0f), true };
        previewWriteIdx_.store(next, std::memory_order_release);
    }
}

void AngelSynthDevice::releasePreviewNote(int midiNote) noexcept {
    const int w = previewWriteIdx_.load(std::memory_order_relaxed);
    const int next = (w + 1) % kPreviewQueueSize;
    if (next != previewReadIdx_.load(std::memory_order_acquire)) {
        previewQueue_[static_cast<size_t>(w)] = { midiNote, 0.0f, false };
        previewWriteIdx_.store(next, std::memory_order_release);
    }
}

void AngelSynthDevice::flushPreviewQueue() noexcept {
    const bool mono = getParamValue("mono_legato", 0.0f) >= 0.5f;
    const float glideMs = getParamValue("glide_ms", 0.0f);

    int r = previewReadIdx_.load(std::memory_order_relaxed);
    const int w = previewWriteIdx_.load(std::memory_order_acquire);
    while (r != w) {
        const auto& ev = previewQueue_[static_cast<size_t>(r)];
        if (ev.isNoteOn) {
            handleNoteOn(ev.midiNote, ev.velocity, mono, glideMs);
        } else {
            handleNoteOff(ev.midiNote);
        }
        r = (r + 1) % kPreviewQueueSize;
    }
    previewReadIdx_.store(r, std::memory_order_release);
}

void AngelSynthDevice::handleNoteOn(int midiNote, float velocity, bool monoLegato, float glideMs) noexcept {
    const float freq = midiToHz(static_cast<float>(midiNote));

    if (monoLegato) {
        auto& v = voices_[0];
        // True legato ONLY when a previous key is still held down (NOT when retriggering during release!)
        const bool wasHeld = (monoHeldCount_ > 0) && v.active && v.held && v.ampEnv.isActive();
        const bool wasSounding = v.active && v.ampEnv.isActive();

        // Maintain mono note stack (remove duplicate if present, push on top)
        for (int k = 0; k < monoHeldCount_; ++k) {
            if (monoHeldNotes_[static_cast<size_t>(k)] == midiNote) {
                for (int j = k; j + 1 < monoHeldCount_; ++j) {
                    monoHeldNotes_[static_cast<size_t>(j)] = monoHeldNotes_[static_cast<size_t>(j + 1)];
                }
                --monoHeldCount_;
                break;
            }
        }
        if (monoHeldCount_ < static_cast<int>(monoHeldNotes_.size())) {
            monoHeldNotes_[static_cast<size_t>(monoHeldCount_++)] = midiNote;
        } else {
            monoHeldNotes_.back() = midiNote;
        }

        for (int i = 1; i < kMaxVoices; ++i) {
            voices_[static_cast<size_t>(i)].active = false;
            voices_[static_cast<size_t>(i)].held = false;
        }
        v.active = true;
        v.held = true;
        v.midiNote = midiNote;
        v.velocity = std::clamp(velocity, 0.05f, 1.0f);
        v.targetFreqHz = freq;

        if (!wasSounding || glideMs <= 0.5f) {
            v.currentFreqHz = freq;
        }

        // Only reset oscillator/filter state from full silence (prevents clicks on fast retrigger)
        if (!wasSounding) {
            v.osc.reset(0.0f);
            v.osc2Single.reset(0.0f);
            v.osc3.reset(0.0f);
            v.osc4.reset(0.0f);
            v.subPhase = 0.0;
            v.filterL.reset();
            v.filterR.reset();
            v.combL.reset();
            v.combR.reset();
        }

        // Always retrigger envelopes unless this is true overlapping legato with glide
        if (!wasHeld || glideMs <= 0.5f) {
            v.ampEnv.noteOn();
            v.fltEnv.noteOn();
            v.pitchEnvLevel = 1.0f;
            v.fmEnvLevel = 1.0f;
            v.osc3EnvLevel = 1.0f;
        }

        lastMonoFreqHz_ = freq;
        v.age = ++voiceAgeCounter_;
        return;
    }

    // Find idle voice or steal oldest/quietest
    int chosen = -1;
    for (int i = 0; i < kMaxVoices; ++i) {
        if (!voices_[static_cast<size_t>(i)].active) {
            chosen = i;
            break;
        }
    }
    if (chosen < 0) {
        uint64_t oldestAge = UINT64_MAX;
        for (int i = 0; i < kMaxVoices; ++i) {
            if (voices_[static_cast<size_t>(i)].age < oldestAge) {
                oldestAge = voices_[static_cast<size_t>(i)].age;
                chosen = i;
            }
        }
        if (chosen < 0) chosen = 0;
    }

    auto& v = voices_[static_cast<size_t>(chosen)];
    v.active = true;
    v.held = true;
    v.midiNote = midiNote;
    v.velocity = std::clamp(velocity, 0.05f, 1.0f);
    v.targetFreqHz = freq;
    v.currentFreqHz = (glideMs > 1.0f && lastMonoFreqHz_ > 20.0) ? static_cast<float>(lastMonoFreqHz_) : freq;
    lastMonoFreqHz_ = freq;
    v.age = ++voiceAgeCounter_;
    v.osc.reset(0.0f);
    v.osc2Single.reset(0.0f);
    v.osc3.reset(0.0f);
    v.osc4.reset(0.0f);
    v.subPhase = 0.0;
    v.filterL.reset();
    v.filterR.reset();
    v.combL.reset();
    v.combR.reset();
    v.lfo.reset(0.0f);
    v.lfo2.reset(0.25f);
    v.pitchEnvLevel = 1.0f;
    v.fmEnvLevel = 1.0f;
    v.osc3EnvLevel = 1.0f;
    v.ampEnv.noteOn();
    v.fltEnv.noteOn();
}

void AngelSynthDevice::handleNoteOff(int midiNote) noexcept {
    // Update mono note stack so releasing a note while another is held glides smoothly back
    for (int k = 0; k < monoHeldCount_; ++k) {
        if (monoHeldNotes_[static_cast<size_t>(k)] == midiNote) {
            for (int j = k; j + 1 < monoHeldCount_; ++j) {
                monoHeldNotes_[static_cast<size_t>(j)] = monoHeldNotes_[static_cast<size_t>(j + 1)];
            }
            --monoHeldCount_;
            break;
        }
    }

    const bool mono = getParamValue("mono_legato", 0.0f) >= 0.5f;
    if (mono && monoHeldCount_ > 0 && voices_[0].active) {
        const int fallbackNote = monoHeldNotes_[static_cast<size_t>(monoHeldCount_ - 1)];
        voices_[0].midiNote = fallbackNote;
        voices_[0].targetFreqHz = midiToHz(static_cast<float>(fallbackNote));
        voices_[0].held = true;
        lastMonoFreqHz_ = voices_[0].targetFreqHz;
        return;
    }

    for (auto& v : voices_) {
        if (v.active && v.midiNote == midiNote) {
            v.held = false;
            if (!sustainPedal_) {
                v.ampEnv.noteOff();
                v.fltEnv.noteOff();
            }
        }
    }
}

void AngelSynthDevice::mutatePreset(uint32_t seed) {
    uint32_t rng = (seed != 0u) ? seed : (mutateCounter_++ * 747796405u + 2891336453u);
    auto nextFloat = [&rng]() -> float {
        rng = rng * 1664525u + 1013904223u;
        return (static_cast<float>(rng & 0x00FFFFFFu) / 8388608.0f) - 1.0f; // [-1, 1]
    };

    auto nudgeParam = [&](const juce::String& id, float pctSpan) {
        if (auto* p = getApvts().getParameter(id)) {
            const float curNorm = p->getValue();
            const float delta = nextFloat() * pctSpan;
            const float nextNorm = std::clamp(curNorm + delta, 0.05f, 0.95f);
            p->setValueNotifyingHost(nextNorm);
        }
    };

    nudgeParam("osc_morph", 0.16f);
    nudgeParam("fm_depth", 0.14f);
    nudgeParam("fm_decay_ms", 0.14f);
    nudgeParam("filter_cutoff", 0.14f);
    nudgeParam("filter_res", 0.10f);
    nudgeParam("macro_motion", 0.15f);
    nudgeParam("macro_texture", 0.15f);
    nudgeParam("macro_warmth", 0.15f);
}

std::string AngelSynthDevice::inspirePreset(uint32_t seed) {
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

    const int archetype = randInt(0, 7);
    std::string label = "Inspire: Custom";

    // Pick complementary wavetables per archetype
    int wA = randInt(0, SynthWavetableBank::kNumTables - 1);
    int wB = randInt(0, SynthWavetableBank::kNumTables - 1);
    if (wB == wA) wB = (wA + 5) % SynthWavetableBank::kNumTables;

    // Reset macros to balanced center before shaping
    setRaw("macro_brightness", randRange(0.35f, 0.72f));
    setRaw("macro_shape", randRange(0.25f, 0.75f));
    setRaw("macro_motion", randRange(0.15f, 0.65f));
    setRaw("macro_texture", randRange(0.08f, 0.45f));
    setRaw("macro_space", randRange(0.22f, 0.68f));
    setRaw("macro_warmth", randRange(0.18f, 0.58f));
    setRaw("mono_legato", 0.0f);
    setRaw("glide_ms", 0.0f);
    setRaw("osc_b_semi", 0.0f);
    setRaw("osc_b_detune", randRange(-12.0f, 12.0f));
    setRaw("osc1_warp_mode", static_cast<float>(randInt(0, 3)));
    setRaw("osc1_warp_amt", randRange(0.0f, 0.45f));
    setRaw("osc2_mode", 0.0f);
    setRaw("osc2_level", randRange(0.0f, 0.35f));
    setRaw("osc3_level", randRange(0.0f, 0.30f));
    setRaw("osc3_decay_ms", randRange(25.0f, 180.0f));
    setRaw("osc4_level", 0.0f);
    setRaw("osc4_bypass_flt", 0.0f);
    setRaw("pitch_env_st", 0.0f);
    setRaw("pitch_env_ms", 35.0f);
    setRaw("sub_level", randRange(0.0f, 0.25f));
    setRaw("tex_mode", static_cast<float>(randInt(0, 3)));
    setRaw("tex_level", randRange(0.0f, 0.22f));
    setRaw("filter_type", 0.0f);
    setRaw("filter_keytrack", randRange(0.25f, 0.75f));
    setRaw("lfo_shape", static_cast<float>(randInt(0, 2)));
    setRaw("lfo_target", static_cast<float>(randInt(0, 3)));
    setRaw("lfo_rate", randRange(0.2f, 4.5f));
    setRaw("lfo_depth", randRange(0.05f, 0.32f));
    setRaw("fx_chorus", randRange(0.10f, 0.45f));
    setRaw("fx_delay", randRange(0.12f, 0.42f));
    setRaw("fx_reverb", randRange(0.18f, 0.58f));
    setRaw("fx_warmth", randRange(0.10f, 0.42f));
    setRaw("fx_phaser", randRange(0.0f, 0.28f));
    setRaw("fx_lofi", randRange(0.0f, 0.22f));

    switch (archetype) {
        case 0: { // Glassy / Acoustic Pluck
            const int pool[] = { static_cast<int>(WavetableId::HarpPluck), static_cast<int>(WavetableId::KalimbaTine),
                                 static_cast<int>(WavetableId::AcousticPluck), static_cast<int>(WavetableId::WoodyMarimba),
                                 static_cast<int>(WavetableId::CrystalGlass), static_cast<int>(WavetableId::SitarTwang) };
            wA = pool[randInt(0, 5)];
            wB = pool[randInt(0, 5)];
            setRaw("amp_attack", randRange(1.0f, 8.0f));
            setRaw("amp_decay", randRange(180.0f, 650.0f));
            setRaw("amp_sustain", randRange(0.0f, 0.18f));
            setRaw("amp_release", randRange(160.0f, 600.0f));
            setRaw("flt_attack", 1.0f);
            setRaw("flt_decay", randRange(90.0f, 380.0f));
            setRaw("flt_sustain", randRange(0.05f, 0.25f));
            setRaw("flt_release", randRange(120.0f, 400.0f));
            setRaw("filter_cutoff", randRange(900.0f, 3600.0f));
            setRaw("filter_env_amt", randRange(0.35f, 0.78f));
            setRaw("filter_res", randRange(0.10f, 0.35f));
            setRaw("fm_depth", randRange(0.08f, 0.42f));
            setRaw("fm_decay_ms", randRange(30.0f, 160.0f));
            setRaw("osc_unison", static_cast<float>(randInt(1, 3)));
            setRaw("osc_detune", randRange(4.0f, 16.0f));
            setRaw("fx_delay", randRange(0.22f, 0.52f));
            setRaw("fx_reverb", randRange(0.25f, 0.55f));
            label = "Inspire: Crystal Pluck";
            break;
        }
        case 1: { // Lush Atmospheric Pad
            const int pool[] = { static_cast<int>(WavetableId::ChoirEnsemble), static_cast<int>(WavetableId::LushString),
                                 static_cast<int>(WavetableId::BowedCello), static_cast<int>(WavetableId::TapeSynth),
                                 static_cast<int>(WavetableId::VocalFormantAh), static_cast<int>(WavetableId::VocalFormantEe) };
            wA = pool[randInt(0, 5)];
            wB = pool[randInt(0, 5)];
            setRaw("amp_attack", randRange(220.0f, 950.0f));
            setRaw("amp_decay", randRange(500.0f, 1400.0f));
            setRaw("amp_sustain", randRange(0.72f, 0.96f));
            setRaw("amp_release", randRange(700.0f, 2200.0f));
            setRaw("flt_attack", randRange(250.0f, 1100.0f));
            setRaw("flt_decay", randRange(600.0f, 1600.0f));
            setRaw("flt_sustain", randRange(0.45f, 0.85f));
            setRaw("flt_release", randRange(600.0f, 1800.0f));
            setRaw("filter_cutoff", randRange(700.0f, 2800.0f));
            setRaw("filter_env_amt", randRange(0.15f, 0.48f));
            setRaw("osc_unison", static_cast<float>(randInt(3, 5)));
            setRaw("osc_detune", randRange(12.0f, 28.0f));
            setRaw("osc_spread", randRange(65.0f, 100.0f));
            setRaw("fx_chorus", randRange(0.28f, 0.65f));
            setRaw("fx_reverb", randRange(0.48f, 0.82f));
            setRaw("fx_phaser", randRange(0.10f, 0.42f));
            label = "Inspire: Lush Pad";
            break;
        }
        case 2: { // Dreamy Keys / FM EP
            const int pool[] = { static_cast<int>(WavetableId::FmRhodes), static_cast<int>(WavetableId::ElectricTine),
                                 static_cast<int>(WavetableId::Clavinet), static_cast<int>(WavetableId::PipeOrgan),
                                 static_cast<int>(WavetableId::TapeSynth), static_cast<int>(WavetableId::WarmTriangle) };
            wA = pool[randInt(0, 5)];
            wB = pool[randInt(0, 5)];
            setRaw("amp_attack", randRange(2.0f, 16.0f));
            setRaw("amp_decay", randRange(450.0f, 1300.0f));
            setRaw("amp_sustain", randRange(0.25f, 0.62f));
            setRaw("amp_release", randRange(260.0f, 850.0f));
            setRaw("filter_cutoff", randRange(1400.0f, 5200.0f));
            setRaw("filter_env_amt", randRange(0.22f, 0.55f));
            setRaw("fm_depth", randRange(0.12f, 0.45f));
            setRaw("fm_decay_ms", randRange(80.0f, 320.0f));
            setRaw("osc_unison", static_cast<float>(randInt(1, 3)));
            setRaw("osc_detune", randRange(4.0f, 14.0f));
            setRaw("fx_chorus", randRange(0.22f, 0.55f));
            setRaw("fx_lofi", randRange(0.05f, 0.35f));
            label = "Inspire: Dream Keys";
            break;
        }
        case 3: { // Expressive Lead
            const int pool[] = { static_cast<int>(WavetableId::AcidSquelch), static_cast<int>(WavetableId::BrassHorn),
                                 static_cast<int>(WavetableId::SuperSaw), static_cast<int>(WavetableId::AnalogSaw),
                                 static_cast<int>(WavetableId::HollowFlute), static_cast<int>(WavetableId::SitarTwang) };
            wA = pool[randInt(0, 5)];
            wB = pool[randInt(0, 5)];
            setRaw("mono_legato", 1.0f);
            setRaw("glide_ms", randRange(25.0f, 110.0f));
            setRaw("amp_attack", randRange(3.0f, 22.0f));
            setRaw("amp_decay", randRange(220.0f, 650.0f));
            setRaw("amp_sustain", randRange(0.65f, 0.95f));
            setRaw("amp_release", randRange(120.0f, 380.0f));
            setRaw("filter_cutoff", randRange(1600.0f, 6500.0f));
            setRaw("filter_res", randRange(0.18f, 0.52f));
            setRaw("filter_env_amt", randRange(0.25f, 0.65f));
            setRaw("osc_unison", static_cast<float>(randInt(2, 4)));
            setRaw("osc_detune", randRange(8.0f, 22.0f));
            setRaw("fx_delay", randRange(0.20f, 0.48f));
            label = "Inspire: Synth Lead";
            break;
        }
        case 4: { // Bell / Mallet / Chime
            const int pool[] = { static_cast<int>(WavetableId::GlassyBell), static_cast<int>(WavetableId::CrystalGlass),
                                 static_cast<int>(WavetableId::MetallicGong), static_cast<int>(WavetableId::KalimbaTine),
                                 static_cast<int>(WavetableId::MetallicFM) };
            wA = pool[randInt(0, 4)];
            wB = pool[randInt(0, 4)];
            setRaw("osc_b_semi", static_cast<float>(randInt(0, 1) ? 12 : 7));
            setRaw("amp_attack", randRange(1.0f, 6.0f));
            setRaw("amp_decay", randRange(450.0f, 1500.0f));
            setRaw("amp_sustain", randRange(0.0f, 0.15f));
            setRaw("amp_release", randRange(500.0f, 1600.0f));
            setRaw("filter_cutoff", randRange(2400.0f, 8500.0f));
            setRaw("fm_depth", randRange(0.25f, 0.68f));
            setRaw("fm_decay_ms", randRange(60.0f, 280.0f));
            setRaw("fx_reverb", randRange(0.45f, 0.78f));
            setRaw("fx_delay", randRange(0.25f, 0.55f));
            label = "Inspire: Glass Bell";
            break;
        }
        case 5: { // Vocal / Choir / Formant
            const int pool[] = { static_cast<int>(WavetableId::VocalFormantAh), static_cast<int>(WavetableId::VocalFormantOo),
                                 static_cast<int>(WavetableId::VocalFormantEe), static_cast<int>(WavetableId::ChoirEnsemble) };
            wA = pool[randInt(0, 3)];
            wB = pool[(wA + 1) % 4];
            setRaw("amp_attack", randRange(90.0f, 450.0f));
            setRaw("amp_decay", randRange(400.0f, 1000.0f));
            setRaw("amp_sustain", randRange(0.75f, 0.95f));
            setRaw("amp_release", randRange(450.0f, 1300.0f));
            setRaw("lfo_target", 0.0f); // Morph vowel
            setRaw("lfo_rate", randRange(0.25f, 1.8f));
            setRaw("lfo_depth", randRange(0.25f, 0.65f));
            setRaw("osc_unison", static_cast<float>(randInt(3, 5)));
            setRaw("osc_detune", randRange(10.0f, 24.0f));
            setRaw("fx_reverb", randRange(0.45f, 0.80f));
            label = "Inspire: Vocal Choir";
            break;
        }
        case 6: { // Gritty Bass / Brass Stab
            const int pool[] = { static_cast<int>(WavetableId::SubGrowl), static_cast<int>(WavetableId::GrittyReese),
                                 static_cast<int>(WavetableId::AcidSquelch), static_cast<int>(WavetableId::BrassHorn),
                                 static_cast<int>(WavetableId::Clavinet) };
            wA = pool[randInt(0, 4)];
            wB = pool[randInt(0, 4)];
            setRaw("amp_attack", randRange(2.0f, 14.0f));
            setRaw("amp_decay", randRange(180.0f, 520.0f));
            setRaw("amp_sustain", randRange(0.35f, 0.75f));
            setRaw("amp_release", randRange(90.0f, 280.0f));
            setRaw("filter_cutoff", randRange(650.0f, 2600.0f));
            setRaw("filter_res", randRange(0.22f, 0.58f));
            setRaw("filter_env_amt", randRange(0.42f, 0.85f));
            setRaw("sub_level", randRange(0.25f, 0.65f));
            setRaw("fx_warmth", randRange(0.35f, 0.78f));
            setRaw("fx_reverb", randRange(0.05f, 0.25f));
            label = "Inspire: Gritty Stab";
            break;
        }
        default: { // Experimental FM / Texture
            setRaw("osc_b_semi", static_cast<float>(randInt(-12, 12)));
            setRaw("amp_attack", randRange(12.0f, 380.0f));
            setRaw("amp_decay", randRange(300.0f, 1100.0f));
            setRaw("amp_sustain", randRange(0.30f, 0.80f));
            setRaw("amp_release", randRange(350.0f, 1400.0f));
            setRaw("fm_depth", randRange(0.30f, 0.82f));
            setRaw("fm_decay_ms", randRange(80.0f, 500.0f));
            setRaw("osc1_warp_amt", randRange(0.30f, 0.80f));
            setRaw("fx_phaser", randRange(0.20f, 0.65f));
            setRaw("fx_delay", randRange(0.28f, 0.62f));
            setRaw("fx_reverb", randRange(0.38f, 0.76f));
            label = "Inspire: FM Texture";
            break;
        }
    }

    setRaw("osc_a_wave", static_cast<float>(wA));
    setRaw("osc_b_wave", static_cast<float>(wB));
    setRaw("osc_morph", randRange(0.15f, 0.85f));
    return label;
}

void AngelSynthDevice::processNativeBlock(juce::AudioBuffer<float>& buffer,
                                            juce::MidiBuffer& midiMessages,
                                            const MusicalContext& ctx) {
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    if (numSamples <= 0 || buffer.getNumChannels() < 2) return;

    buffer.clear();
    flushPreviewQueue();

    const bool monoLegato = getParamValue("mono_legato", 0.0f) >= 0.5f;
    const float glideMs = getParamValue("glide_ms", 0.0f);
    const auto arpMode = static_cast<SynthArpeggiator::Mode>(
        std::clamp(static_cast<int>(std::lround(getParamValue("arp_mode", 0.0f))), 0, 5));

    // Parse MIDI events with optional built-in Arpeggiator routing
    for (const auto meta : midiMessages) {
        const auto msg = meta.getMessage();
        if (msg.isNoteOn()) {
            if (arpMode != SynthArpeggiator::Mode::Off) {
                arp_.noteOn(msg.getNoteNumber(), msg.getFloatVelocity());
            } else {
                handleNoteOn(msg.getNoteNumber(), msg.getFloatVelocity(), monoLegato, glideMs);
            }
        } else if (msg.isNoteOff()) {
            if (arpMode != SynthArpeggiator::Mode::Off) {
                arp_.noteOff(msg.getNoteNumber());
            } else {
                handleNoteOff(msg.getNoteNumber());
            }
        } else if (msg.isPitchWheel()) {
            const float norm = (static_cast<float>(msg.getPitchWheelValue()) - 8192.0f) / 8192.0f;
            pitchBendSemis_ = norm * 2.0f;
        } else if (msg.isSustainPedalOn()) {
            sustainPedal_ = true;
        } else if (msg.isSustainPedalOff()) {
            sustainPedal_ = false;
            for (auto& v : voices_) {
                if (v.active && !v.held) {
                    v.ampEnv.noteOff();
                    v.fltEnv.noteOff();
                }
            }
        } else if (msg.isAllNotesOff() || msg.isAllSoundOff()) {
            arp_.reset();
            for (auto& v : voices_) {
                if (v.active) {
                    v.held = false;
                    v.ampEnv.noteOff();
                    v.fltEnv.noteOff();
                }
            }
        }
    }

    if (arpMode != SynthArpeggiator::Mode::Off) {
        static constexpr double kArpRates[6] = { 1.0, 0.5, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125 };
        const int rIdx = std::clamp(static_cast<int>(std::lround(getParamValue("arp_rate", 3.0f))), 0, 5);
        const int octs = std::clamp(static_cast<int>(std::lround(getParamValue("arp_octaves", 1.0f))), 1, 4);
        const float gate01 = std::clamp(getParamValue("arp_gate", 65.0f) * 0.01f, 0.1f, 0.95f);
        const auto ev = arp_.advance(numSamples, arpMode, ctx.bpm > 20.0 ? ctx.bpm : 120.0, kArpRates[rIdx], octs, gate01);
        if (ev.emitNoteOff && ev.offNote >= 0) handleNoteOff(ev.offNote);
        if (ev.emitNoteOn && ev.onNote >= 0) handleNoteOn(ev.onNote, ev.onVel, monoLegato, glideMs);
    }

    // Read discrete / slow params once per block
    const auto waveA = static_cast<WavetableId>(std::clamp(static_cast<int>(getParamValue("osc_a_wave", 5.0f)), 0, SynthWavetableBank::kNumTables - 1));
    const auto waveB = static_cast<WavetableId>(std::clamp(static_cast<int>(getParamValue("osc_b_wave", 1.0f)), 0, SynthWavetableBank::kNumTables - 1));
    const float baseMorph = getParamValue("osc_morph", 0.22f);
    const int unison = std::clamp(static_cast<int>(getParamValue("osc_unison", 2.0f)), 1, 5);
    const float baseDetune = getParamValue("osc_detune", 12.0f) * 0.01f;
    const float spread = getParamValue("osc_spread", 55.0f) * 0.01f;
    const int oscBSemi = std::clamp(static_cast<int>(std::llround(getParamValue("osc_b_semi", 0.0f))), -24, 24);
    const float oscBDetune = getParamValue("osc_b_detune", 0.0f);
    const float oscBPitchRatio = std::pow(2.0f, (static_cast<float>(oscBSemi) + oscBDetune * 0.01f) / 12.0f);

    const float fmRatio = fmRatioFromIndex(static_cast<int>(getParamValue("fm_ratio", 3.0f)));
    const float baseFmDepth = getParamValue("fm_depth", 16.0f) * 0.01f;
    const float fmDecayMs = std::clamp(getParamValue("fm_decay_ms", 400.0f), 20.0f, 2000.0f);
    const float pitchEnvSt = getParamValue("pitch_env_st", 0.0f);
    const float pitchEnvMs = std::clamp(getParamValue("pitch_env_ms", 20.0f), 5.0f, 150.0f);
    const float subLevel = getParamValue("sub_level", 15.0f) * 0.01f;
    const auto texMode = static_cast<SynthTextureGenerator::Mode>(std::clamp(static_cast<int>(getParamValue("texture_mode", 0.0f)), 0, 3));
    const float baseTexLvl = getParamValue("texture_level", 12.0f) * 0.01f;
    const auto fltMode = static_cast<SynthZdfFilter::Mode>(std::clamp(static_cast<int>(getParamValue("filter_type", 4.0f)), 0, 7));
    const float fltRes = getParamValue("filter_res", 0.12f);
    const float fltEnvAmt = getParamValue("filter_env_amt", 28.0f) * 0.01f;
    const float fltKeyTrack01 = getParamValue("filter_key_track", 50.0f) * 0.01f;

    const float aAtk = getParamValue("amp_attack", 0.004f);
    const float aDec = getParamValue("amp_decay", 0.65f);
    const float aSus = getParamValue("amp_sustain", 0.55f);
    const float aRel = getParamValue("amp_release", 0.45f);
    const float fAtk = getParamValue("flt_attack", 0.004f);
    const float fDec = getParamValue("flt_decay", 0.45f);
    const float fSus = getParamValue("flt_sustain", 0.25f);
    const float fRel = getParamValue("flt_release", 0.35f);

    const float lfoRate = getParamValue("lfo_rate", 1.8f);
    const float baseLfoDepth = getParamValue("lfo_depth", 10.0f) * 0.01f;
    const int lfoTarget = std::clamp(static_cast<int>(getParamValue("lfo_target", 0.0f)), 0, 7);
    const int lfoShapeIdx = std::clamp(static_cast<int>(getParamValue("lfo_shape", 0.0f)), 0, 3);
    const auto lfoShape = static_cast<SynthLfo::Shape>(lfoShapeIdx);

    const float baseChorus = getParamValue("fx_chorus", 32.0f) * 0.01f;
    const float baseDelay  = getParamValue("fx_delay", 18.0f) * 0.01f;
    const float baseReverb = getParamValue("fx_reverb", 32.0f) * 0.01f;
    const float baseWarmth = getParamValue("fx_warmth", 24.0f) * 0.01f;
    const float basePhaser = getParamValue("fx_phaser", 0.0f) * 0.01f;
    const float baseLofi   = getParamValue("fx_lofi", 0.0f) * 0.01f;

    // 4-Oscillator & LFO 2 parameters
    const auto osc1WarpMode = static_cast<OscWarpMode>(std::clamp(static_cast<int>(getParamValue("osc1_warp_mode", 0.0f)), 0, 4));
    const float baseWarpAmt = getParamValue("osc1_warp_amt", 0.0f) * 0.01f;
    const float osc1Level = getParamValue("osc1_level", 100.0f) * 0.01f;

    const int osc2Mode = std::clamp(static_cast<int>(getParamValue("osc2_mode", 0.0f)), 0, 2);
    const float osc2Level = getParamValue("osc2_level", 0.0f) * 0.01f;
    const float osc2Pan01 = std::clamp(0.5f + 0.5f * (getParamValue("osc2_pan", 0.0f) * 0.01f), 0.0f, 1.0f);
    const float osc2GainL = std::cos(osc2Pan01 * 1.57079632679f);
    const float osc2GainR = std::sin(osc2Pan01 * 1.57079632679f);

    const auto wave3 = static_cast<WavetableId>(std::clamp(static_cast<int>(getParamValue("osc3_wave", 6.0f)), 0, SynthWavetableBank::kNumTables - 1));
    const int osc3Semi = std::clamp(static_cast<int>(std::llround(getParamValue("osc3_semi", 0.0f))), -24, 24);
    const float osc3Detune = getParamValue("osc3_detune", 0.0f);
    const float osc3PitchRatio = std::pow(2.0f, (static_cast<float>(osc3Semi) + osc3Detune * 0.01f) / 12.0f);
    const float osc3Level = getParamValue("osc3_level", 0.0f) * 0.01f;
    const float osc3Pan01 = std::clamp(0.5f + 0.5f * (getParamValue("osc3_pan", 0.0f) * 0.01f), 0.0f, 1.0f);
    const float osc3GainL = std::cos(osc3Pan01 * 1.57079632679f);
    const float osc3GainR = std::sin(osc3Pan01 * 1.57079632679f);
    const float osc3DecayMs = std::clamp(getParamValue("osc3_decay_ms", 0.0f), 0.0f, 1000.0f);

    const auto wave4 = static_cast<WavetableId>(std::clamp(static_cast<int>(getParamValue("osc4_wave", 0.0f)), 0, SynthWavetableBank::kNumTables - 1));
    const int osc4Semi = std::clamp(static_cast<int>(std::llround(getParamValue("osc4_semi", 12.0f))), -24, 24);
    const float osc4Detune = getParamValue("osc4_detune", 0.0f);
    const float osc4PitchRatio = std::pow(2.0f, (static_cast<float>(osc4Semi) + osc4Detune * 0.01f) / 12.0f);
    const float osc4Level = getParamValue("osc4_level", 0.0f) * 0.01f;
    const float osc4Pan01 = std::clamp(0.5f + 0.5f * (getParamValue("osc4_pan", 0.0f) * 0.01f), 0.0f, 1.0f);
    const float osc4GainL = std::cos(osc4Pan01 * 1.57079632679f);
    const float osc4GainR = std::sin(osc4Pan01 * 1.57079632679f);
    const bool osc4FilterBypass = getParamValue("osc4_filter_bypass", 0.0f) >= 0.5f;

    const float lfo2Rate = getParamValue("lfo2_rate", 0.45f);
    const float lfo2Depth = getParamValue("lfo2_depth", 0.0f) * 0.01f;
    const int lfo2Target = std::clamp(static_cast<int>(getParamValue("lfo2_target", 1.0f)), 0, 7);
    const int lfo2ShapeIdx = std::clamp(static_cast<int>(getParamValue("lfo2_shape", 0.0f)), 0, 3);
    const auto lfo2Shape = static_cast<SynthLfo::Shape>(lfo2ShapeIdx);
    const bool lfoSync = getParamValue("lfo_sync", 0.0f) >= 0.5f;
    const bool lfo2Sync = getParamValue("lfo2_sync", 0.0f) >= 0.5f;
    const float envToWarp = getParamValue("env_to_warp", 0.0f) * 0.01f;
    const float filterDriveGain = std::pow(10.0f, std::clamp(getParamValue("filter_drive", 0.0f), 0.0f, 24.0f) / 20.0f);

    // Smooth macros for block
    const float mBright = (pBrightness_->getNext() - 50.0f) / 50.0f;
    const float mShape  = (pShape_->getNext() - 50.0f) / 50.0f;
    const float mMotion = (pMotion_->getNext() - 50.0f) / 50.0f;
    const float mTex    = (pTexture_->getNext() - 50.0f) / 50.0f;
    const float mSpace  = (pSpace_->getNext() - 50.0f) / 50.0f;
    const float mWarmth = (pWarmth_->getNext() - 50.0f) / 50.0f;
    pBrightness_->skip(numSamples - 1);
    pShape_->skip(numSamples - 1);
    pMotion_->skip(numSamples - 1);
    pTexture_->skip(numSamples - 1);
    pSpace_->skip(numSamples - 1);
    pWarmth_->skip(numSamples - 1);

    const float baseCutoff = pCutoff_->getNext();
    pCutoff_->skip(numSamples - 1);
    const float masterGainDb = pMasterGain_->getNext();
    pMasterGain_->skip(numSamples - 1);
    const float masterGain = juce::Decibels::decibelsToGain(masterGainDb);

    // Apply macro scaling cleanly
    const float effMorph   = std::clamp(baseMorph + mBright * 0.22f, 0.0f, 1.0f);
    const float effCutoff  = std::clamp(baseCutoff * std::pow(2.0f, mBright * 2.2f), 25.0f, 19500.0f);
    const float shapeScale = std::pow(2.0f, mShape * 1.4f);
    const float effDetune  = std::clamp(baseDetune + mMotion * 0.18f, 0.0f, 1.0f);
    const float effLfo     = std::clamp(baseLfoDepth + mMotion * 0.25f, 0.0f, 1.0f);
    const float effTexLvl  = std::clamp(baseTexLvl + mTex * 0.25f, 0.0f, 1.0f);
    const float effFmDepth = std::clamp(baseFmDepth + mTex * 0.25f, 0.0f, 1.0f);
    const float effChorus  = std::clamp(baseChorus + mMotion * 0.30f, 0.0f, 1.0f);
    const float effDelay   = std::clamp(baseDelay + mSpace * 0.30f, 0.0f, 1.0f);
    const float effReverb  = std::clamp(baseReverb + mSpace * 0.35f, 0.0f, 1.0f);
    const float effWarmth  = std::clamp(baseWarmth + mWarmth * 0.38f, 0.0f, 1.0f);
    const float effDrift   = std::clamp(0.12f + effWarmth * 0.55f, 0.0f, 1.0f);
    const float effWarpAmt = (baseWarpAmt > 0.001f) ? std::clamp(baseWarpAmt + mBright * 0.20f, 0.0f, 1.0f) : 0.0f;
    const float effPhaser  = (basePhaser > 0.001f) ? std::clamp(basePhaser + mMotion * 0.25f, 0.0f, 1.0f) : 0.0f;

    const double sr = std::max(8000.0, getEffectiveProcessingSampleRate());
    const float srF = static_cast<float>(sr);
    const float glideCoeff = (glideMs > 0.5f)
        ? std::exp(-1.0f / (0.001f * glideMs * srF))
        : 0.0f;
    const float pitchEnvCoeff = std::exp(-4.5f / std::max(8.0f, 0.001f * pitchEnvMs * srF));
    const float fmDecayCoeff = std::exp(-4.5f / std::max(8.0f, 0.001f * fmDecayMs * srF));
    const float osc3DecayCoeff = (osc3DecayMs > 0.5f)
        ? std::exp(-4.5f / std::max(8.0f, 0.001f * osc3DecayMs * srF))
        : 1.0f;

    float* outL = buffer.getWritePointer(0);
    float* outR = buffer.getWritePointer(1);

    const float bendRatio = std::pow(2.0f, pitchBendSemis_ / 12.0f);

    int activeCount = 0;
    for (auto& v : voices_) {
        if (!v.active) continue;

        v.ampEnv.setParameters(
            std::clamp(aAtk * shapeScale, 0.001f, 5.0f),
            std::clamp(aDec * shapeScale, 0.01f, 5.0f),
            aSus,
            std::clamp(aRel * shapeScale, 0.01f, 5.0f));
        v.fltEnv.setParameters(
            std::clamp(fAtk * shapeScale, 0.001f, 5.0f),
            std::clamp(fDec * shapeScale, 0.01f, 5.0f),
            fSus,
            std::clamp(fRel * shapeScale, 0.01f, 5.0f));

        for (int i = 0; i < numSamples; ++i) {
            const float amp = v.ampEnv.process();
            if (!v.ampEnv.isActive()) {
                v.active = false;
                break;
            }
            const float fEnv = v.fltEnv.process();

            if (glideCoeff > 0.0f) {
                v.currentFreqHz = v.targetFreqHz + (v.currentFreqHz - v.targetFreqHz) * glideCoeff;
            } else {
                v.currentFreqHz = v.targetFreqHz;
            }

            v.pitchEnvLevel *= pitchEnvCoeff;
            v.fmEnvLevel *= fmDecayCoeff;
            if (osc3DecayMs > 0.5f) {
                v.osc3EnvLevel *= osc3DecayCoeff;
            }

            float lfoVal = v.lfo.process(lfoShape, lfoRate, lfoSync, ctx.bpm);
            if (lfoShapeIdx == 2) lfoVal = -lfoVal; // Saw Down (Rhythmic Pump)

            float lfo2Val = 0.0f;
            if (lfo2Depth > 0.001f) {
                lfo2Val = v.lfo2.process(lfo2Shape, lfo2Rate, lfo2Sync, ctx.bpm);
                if (lfo2ShapeIdx == 2) lfo2Val = -lfo2Val;
            }

            float pitchMod = 1.0f;
            if (lfoTarget == 0 && effLfo > 0.001f) {
                pitchMod *= std::pow(2.0f, (lfoVal * effLfo * 0.45f) / 12.0f);
            }
            if (lfo2Target == 0 && lfo2Depth > 0.001f) {
                pitchMod *= std::pow(2.0f, (lfo2Val * lfo2Depth * 0.45f) / 12.0f);
            }
            if (std::abs(pitchEnvSt) > 0.01f && v.pitchEnvLevel > 1.0e-4f) {
                pitchMod *= std::pow(2.0f, (pitchEnvSt * v.pitchEnvLevel) / 12.0f);
            }

            float voiceMorph = effMorph;
            float voiceWarp = std::clamp(effWarpAmt + envToWarp * fEnv * 0.85f, 0.0f, 1.0f);
            float voiceFmDepth = effFmDepth * v.fmEnvLevel;
            if (lfoTarget == 3 && effLfo > 0.001f) {
                voiceMorph = std::clamp(voiceMorph + lfoVal * effLfo * 0.50f, 0.0f, 1.0f);
            }
            if (lfo2Target == 3 && lfo2Depth > 0.001f) {
                voiceMorph = std::clamp(voiceMorph + lfo2Val * lfo2Depth * 0.45f, 0.0f, 1.0f);
            }
            if (lfoTarget == 5 && effLfo > 0.001f) {
                voiceWarp = std::clamp(voiceWarp + lfoVal * effLfo * 0.65f, 0.0f, 1.0f);
            }
            if (lfo2Target == 5 && lfo2Depth > 0.001f) {
                voiceWarp = std::clamp(voiceWarp + lfo2Val * lfo2Depth * 0.65f, 0.0f, 1.0f);
            }
            if (lfoTarget == 6 && effLfo > 0.001f) {
                voiceFmDepth = std::clamp(voiceFmDepth + lfoVal * effLfo * 0.60f, 0.0f, 1.0f);
            }
            if (lfo2Target == 6 && lfo2Depth > 0.001f) {
                voiceFmDepth = std::clamp(voiceFmDepth + lfo2Val * lfo2Depth * 0.60f, 0.0f, 1.0f);
            }

            const float freq = v.currentFreqHz * bendRatio * pitchMod;

            // Osc 2 independent / Cross-FM / Ring Mod evaluation
            const bool useOsc2Independent = (osc2Mode != 0 || osc2Level > 0.001f);
            float osc2Val = 0.0f;
            float extFmMod = 0.0f;
            if (useOsc2Independent) {
                const float freq2 = freq * oscBPitchRatio;
                osc2Val = v.osc2Single.process(waveB, freq2);
                if (osc2Mode == 1) {
                    extFmMod = osc2Val * voiceFmDepth * 0.55f;
                }
            }

            // Osc 1 (Core Body; legacy A/B morph preserved when osc2_mode == 0 && osc2_level == 0)
            const float osc1Morph = useOsc2Independent ? 0.0f : voiceMorph;
            const auto [rawOsc1L, rawOsc1R] = v.osc.process(
                waveA, waveB, osc1Morph, freq, unison, effDetune, spread,
                fmRatio, (osc2Mode == 1 ? 0.0f : voiceFmDepth), effDrift, oscBPitchRatio,
                osc1WarpMode, voiceWarp, extFmMod);

            float oscL = rawOsc1L * osc1Level;
            float oscR = rawOsc1R * osc1Level;

            if (osc2Mode == 2 && osc2Level > 0.001f) {
                // Ring Mod x Osc 1
                oscL += (rawOsc1L * osc2Val) * osc2Level * osc2GainL;
                oscR += (rawOsc1R * osc2Val) * osc2Level * osc2GainR;
            } else if (useOsc2Independent && osc2Level > 0.001f) {
                oscL += osc2Val * osc2Level * osc2GainL;
                oscR += osc2Val * osc2Level * osc2GainR;
            }

            // Osc 3 (Transient / Pluck / Chord Layer)
            if (osc3Level > 0.001f) {
                const float osc3Env = (osc3DecayMs > 0.5f) ? v.osc3EnvLevel : 1.0f;
                if (osc3Env > 1.0e-4f) {
                    const float s3 = v.osc3.process(wave3, freq * osc3PitchRatio) * osc3Level * osc3Env;
                    oscL += s3 * osc3GainL;
                    oscR += s3 * osc3GainR;
                }
            }

            // Osc 4 (Air / Sub / Shimmer / Chord 4th Voice; optional post-filter bypass)
            float osc4PreL = 0.0f, osc4PreR = 0.0f;
            float osc4PostL = 0.0f, osc4PostR = 0.0f;
            if (osc4Level > 0.001f) {
                const float s4 = v.osc4.process(wave4, freq * osc4PitchRatio) * osc4Level;
                if (osc4FilterBypass) {
                    osc4PostL = s4 * osc4GainL;
                    osc4PostR = s4 * osc4GainR;
                } else {
                    osc4PreL = s4 * osc4GainL;
                    osc4PreR = s4 * osc4GainR;
                }
            }

            float subSig = 0.0f;
            if (subLevel > 0.001f) {
                const float subFreq = freq * 0.5f;
                v.subPhase += static_cast<double>(subFreq) / sr;
                if (v.subPhase >= 1.0) v.subPhase -= 1.0;
                subSig = std::sin(static_cast<float>(kTwoPi * v.subPhase)) * subLevel * 0.45f;
            }

            float texSig = 0.0f;
            if (effTexLvl > 0.001f) {
                texSig = v.texture.process(texMode) * effTexLvl * 0.28f;
            }

            float sigL = oscL + osc4PreL + subSig + texSig;
            float sigR = oscR + osc4PreR + subSig + texSig;
            if (filterDriveGain > 1.01f) {
                sigL = std::tanh(sigL * filterDriveGain);
                sigR = std::tanh(sigR * filterDriveGain);
            }

            const float keyTrackRatio = std::pow(2.0f, ((static_cast<float>(v.midiNote) - 60.0f) / 12.0f) * fltKeyTrack01);
            float cutoffMod = effCutoff * keyTrackRatio * std::pow(2.0f, fltEnvAmt * fEnv * 3.5f);
            if (lfoTarget == 1 && effLfo > 0.001f) {
                cutoffMod *= std::pow(2.0f, lfoVal * effLfo * 2.0f);
            }
            if (lfo2Target == 1 && lfo2Depth > 0.001f) {
                cutoffMod *= std::pow(2.0f, lfo2Val * lfo2Depth * 2.0f);
            }

            float voiceRes = fltRes;
            if (lfoTarget == 7 && effLfo > 0.001f) {
                voiceRes = std::clamp(voiceRes + lfoVal * effLfo * 0.40f, 0.0f, 0.94f);
            }
            if (lfo2Target == 7 && lfo2Depth > 0.001f) {
                voiceRes = std::clamp(voiceRes + lfo2Val * lfo2Depth * 0.40f, 0.0f, 0.94f);
            }

            float fL = 0.0f;
            float fR = 0.0f;
            if (fltMode == SynthZdfFilter::Mode::CombPos || fltMode == SynthZdfFilter::Mode::CombNeg) {
                const bool negComb = (fltMode == SynthZdfFilter::Mode::CombNeg);
                // When key-tracking is >= 90%, lock comb waveguide to exact note pitch (Karplus-Strong physical resonator)
                // and inject a brief organic mallet/pluck exciter burst on note-on for realistic physical attack.
                const bool isPhysical = (fltKeyTrack01 >= 0.90f);
                const float combFreq = isPhysical
                    ? std::clamp(v.currentFreqHz * (negComb ? 2.0f : 1.0f), 40.0f, 12000.0f)
                    : cutoffMod;
                if (isPhysical && v.osc3EnvLevel > 0.02f) {
                    const float burst = (v.texture.process(static_cast<SynthTextureGenerator::Mode>(1)) * 0.25f) * v.osc3EnvLevel;
                    sigL += burst;
                    sigR -= burst * 0.85f;
                }
                fL = v.combL.process(sigL, combFreq, voiceRes, negComb);
                fR = v.combR.process(sigR, combFreq, voiceRes, negComb);
            } else {
                fL = v.filterL.process(sigL, fltMode, cutoffMod, voiceRes, effWarmth * 0.35f);
                fR = v.filterR.process(sigR, fltMode, cutoffMod, voiceRes, effWarmth * 0.35f);
            }

            fL += osc4PostL;
            fR += osc4PostR;

            float panMod = 0.0f;
            if (lfoTarget == 2 && effLfo > 0.001f) panMod += 0.5f * effLfo * lfoVal;
            if (lfo2Target == 2 && lfo2Depth > 0.001f) panMod += 0.5f * lfo2Depth * lfo2Val;
            if (std::abs(panMod) > 1.0e-4f) {
                panMod = std::clamp(panMod, -0.95f, 0.95f);
                fL *= (1.0f - std::max(0.0f, panMod));
                fR *= (1.0f + std::min(0.0f, panMod));
            }

            float tremGain = 1.0f;
            if (lfoTarget == 4 && effLfo > 0.001f) {
                tremGain *= std::clamp(1.0f - effLfo * 0.55f * (0.5f - 0.5f * lfoVal), 0.1f, 1.0f);
            }
            if (lfo2Target == 4 && lfo2Depth > 0.001f) {
                tremGain *= std::clamp(1.0f - lfo2Depth * 0.55f * (0.5f - 0.5f * lfo2Val), 0.1f, 1.0f);
            }

            const float voiceGain = amp * v.velocity * 0.34f * tremGain;
            outL[i] += fL * voiceGain;
            outR[i] += fR * voiceGain;
        }

        if (v.active) ++activeCount;
    }

    activeVoices_.store(activeCount, std::memory_order_relaxed);

    masterFx_.processBlock(buffer, effChorus, effDelay, effReverb, effWarmth, ctx.bpm, effPhaser, baseLofi);

    for (int i = 0; i < numSamples; ++i) {
        float l = outL[i] * masterGain;
        float r = outR[i] * masterGain;
        if (!std::isfinite(l)) l = 0.0f;
        if (!std::isfinite(r)) r = 0.0f;
        outL[i] = l;
        outR[i] = r;
        if ((i & 1) == 0) {
            pushScopeSample(0.5f * (l + r));
        }
    }
}

} // namespace angeldaw
