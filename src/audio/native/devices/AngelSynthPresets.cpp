#include "AngelSynthPresets.h"
#include "../synths/SynthWavetableBank.h"

namespace angeldaw {

namespace {

using WT = WavetableId;

struct PresetSpec {
    const char* name;
    SynthGenre genre;
    SynthCategory cat;
    const char* desc;
    WT waveA;
    WT waveB;
    float morph;
    int oscBSemi;
    float oscBDetune;
    int unison;
    float detune;
    float spread;
    int fmRatioIdx; // 0:0.5, 1:1.0, 2:1.414, 3:2.0, 4:2.76, 5:3.0, 6:3.5, 7:4.0, 8:5.4
    float fmDepth;
    float fmDecayMs;
    float pitchEnvSt;
    float pitchEnvMs;
    float subLvl;
    int texMode;    // 0:Vinyl, 1:Air, 2:Dust, 3:Shimmer
    float texLvl;
    int fltType;    // 0:LP12, 1:LP24, 2:HP12, 3:BP12, 4:WarmLadder, 5:Notch12, 6:Comb+, 7:Comb-
    float cutoff;
    float res;
    float fltEnv;
    float fltKeyTrack;
    float aAtk, aDec, aSus, aRel;
    float fAtk, fDec, fSus, fRel;
    float lfoRate, lfoDepth;
    int lfoTarget;  // 0:Pitch, 1:Filter, 2:Pan, 3:Morph, 4:Tremolo
    int lfoShape;   // 0:Sine, 1:Tri, 2:SawDown, 3:S&H
    float chorus, delay, reverb, warmth;
    bool mono;
    float glide;

    // 4-Oscillator Hybrid Engine Extensions (backward-compatible defaults for legacy 60 presets)
    int osc1WarpMode = 0;       // 0:None, 1:PWM, 2:Wavefold, 3:HardSync, 4:AsymBend
    float osc1WarpAmt = 0.0f;   // 0..100
    float osc1Level = 100.0f;   // 0..100
    int osc2Mode = 0;           // 0:Mix/Morph, 1:Cross-FM->Osc1, 2:RingMod*Osc1
    float osc2Level = 0.0f;     // 0..100
    float osc2Pan = 0.0f;       // -100..100
    WT osc3Wave = WT::WoodyMarimba;
    int osc3Semi = 0;           // -24..24
    float osc3Detune = 0.0f;    // -50..50
    float osc3Level = 0.0f;     // 0..100
    float osc3Pan = 0.0f;       // -100..100
    float osc3DecayMs = 0.0f;   // 0..1000 (0 = full amp env)
    WT osc4Wave = WT::PureSine;
    int osc4Semi = 12;          // -24..24
    float osc4Detune = 0.0f;    // -50..50
    float osc4Level = 0.0f;     // 0..100
    float osc4Pan = 0.0f;       // -100..100
    bool osc4FilterBypass = false;
    float lfo2Rate = 0.45f;     // 0.05..20
    float lfo2Depth = 0.0f;     // 0..100
    int lfo2Target = 1;         // 0:Pitch, 1:Filter, 2:Pan, 3:Morph, 4:Tremolo
    int lfo2Shape = 0;          // 0:Sine, 1:Tri, 2:SawDown, 3:S&H
    float fxPhaser = 0.0f;      // 0..100
    float fxLofi = 0.0f;        // 0..100
};

SynthPreset buildPreset(const PresetSpec& s) {
    SynthPreset p;
    p.name = s.name;
    p.genre = s.genre;
    p.category = s.cat;
    p.description = s.desc;
    p.params = {
        { "macro_brightness", 50.0f },
        { "macro_shape",      50.0f },
        { "macro_motion",     50.0f },
        { "macro_texture",    50.0f },
        { "macro_space",      50.0f },
        { "macro_warmth",     50.0f },

        { "osc_a_wave",       static_cast<float>(static_cast<int>(s.waveA)) },
        { "osc_b_wave",       static_cast<float>(static_cast<int>(s.waveB)) },
        { "osc_morph",        s.morph },
        { "osc_b_semi",       static_cast<float>(s.oscBSemi) },
        { "osc_b_detune",     s.oscBDetune },
        { "osc_unison",       static_cast<float>(s.unison) },
        { "osc_detune",       s.detune },
        { "osc_spread",       s.spread },
        { "fm_ratio",         static_cast<float>(s.fmRatioIdx) },
        { "fm_depth",         s.fmDepth },
        { "fm_decay_ms",      s.fmDecayMs },
        { "pitch_env_st",     s.pitchEnvSt },
        { "pitch_env_ms",     s.pitchEnvMs },
        { "sub_level",        s.subLvl },
        { "texture_mode",     static_cast<float>(s.texMode) },
        { "texture_level",    s.texLvl },
        { "filter_type",      static_cast<float>(s.fltType) },
        { "filter_cutoff",    s.cutoff },
        { "filter_res",       s.res },
        { "filter_env_amt",   s.fltEnv },
        { "filter_key_track", s.fltKeyTrack },
        { "amp_attack",       s.aAtk },
        { "amp_decay",        s.aDec },
        { "amp_sustain",      s.aSus },
        { "amp_release",      s.aRel },
        { "flt_attack",       s.fAtk },
        { "flt_decay",        s.fDec },
        { "flt_sustain",      s.fSus },
        { "flt_release",      s.fRel },
        { "lfo_rate",         s.lfoRate },
        { "lfo_depth",        s.lfoDepth },
        { "lfo_target",       static_cast<float>(s.lfoTarget) },
        { "lfo_shape",        static_cast<float>(s.lfoShape) },
        { "fx_chorus",        s.chorus },
        { "fx_delay",         s.delay },
        { "fx_reverb",        s.reverb },
        { "fx_warmth",        s.warmth },
        { "mono_legato",        s.mono ? 1.0f : 0.0f },
        { "glide_ms",           s.glide },
        { "master_gain",        0.0f },

        // 4-Oscillator Hybrid Engine Extensions (always emitted to prevent stale state)
        { "osc1_warp_mode",     static_cast<float>(s.osc1WarpMode) },
        { "osc1_warp_amt",      s.osc1WarpAmt },
        { "osc1_level",         s.osc1Level },
        { "osc2_mode",          static_cast<float>(s.osc2Mode) },
        { "osc2_level",         s.osc2Level },
        { "osc2_pan",           s.osc2Pan },
        { "osc3_wave",          static_cast<float>(static_cast<int>(s.osc3Wave)) },
        { "osc3_semi",          static_cast<float>(s.osc3Semi) },
        { "osc3_detune",        s.osc3Detune },
        { "osc3_level",         s.osc3Level },
        { "osc3_pan",           s.osc3Pan },
        { "osc3_decay_ms",      s.osc3DecayMs },
        { "osc4_wave",          static_cast<float>(static_cast<int>(s.osc4Wave)) },
        { "osc4_semi",          static_cast<float>(s.osc4Semi) },
        { "osc4_detune",        s.osc4Detune },
        { "osc4_level",         s.osc4Level },
        { "osc4_pan",           s.osc4Pan },
        { "osc4_filter_bypass", s.osc4FilterBypass ? 1.0f : 0.0f },
        { "lfo2_rate",          s.lfo2Rate },
        { "lfo2_depth",         s.lfo2Depth },
        { "lfo2_target",        static_cast<float>(s.lfo2Target) },
        { "lfo2_shape",         static_cast<float>(s.lfo2Shape) },
        { "fx_phaser",          s.fxPhaser },
        { "fx_lofi",            s.fxLofi }
    };
    return p;
}

} // namespace

const std::vector<SynthPreset>& getAngelSynthPresets() {
    static const std::vector<SynthPreset> presets = []() {
        const PresetSpec specs[] = {
            // =================================================================
            // AFROBEATS (20 Presets)
            // =================================================================
            // Keys (4)
            { "Lagos Sunset Keys",   SynthGenre::Afrobeats, SynthCategory::Keys, "Dry suitcase Rhodes with classic 4.8 Hz amp tremolo",
              WT::ElectricTine, WT::PureSine, 0.18f, 0, 0.0f, 1, 0.0f, 20.0f, 3, 12.0f, 220.0f, 0.0f, 15.0f, 14.0f, 0, 6.0f, 0, 3600.0f, 0.10f, 24.0f, 55.0f,
              0.003f, 0.65f, 0.52f, 0.35f, 0.003f, 0.35f, 0.20f, 0.28f, 4.8f, 48.0f, 4, 0, 6.0f, 4.0f, 8.0f, 26.0f, false, 0.0f },
            { "Warm Afro Rhodes",    SynthGenre::Afrobeats, SynthCategory::Keys, "Punchy FM-tine bark with tight Ladder snap, near-dry",
              WT::WarmTriangle, WT::ElectricTine, 0.42f, 0, 4.0f, 2, 6.0f, 35.0f, 3, 32.0f, 140.0f, 0.5f, 14.0f, 18.0f, 0, 4.0f, 4, 2400.0f, 0.22f, 46.0f, 70.0f,
              0.002f, 0.48f, 0.44f, 0.26f, 0.002f, 0.24f, 0.15f, 0.22f, 1.5f, 0.0f, 0, 0, 4.0f, 2.0f, 6.0f, 48.0f, false, 0.0f },
            { "Palm Wine EP",        SynthGenre::Afrobeats, SynthCategory::Keys, "Lo-fi bandpass organ-tine hybrid with tape wow",
              WT::DarkOrgan, WT::WarmTriangle, 0.38f, 12, -8.0f, 2, 12.0f, 45.0f, 1, 8.0f, 300.0f, 0.0f, 20.0f, 0.0f, 0, 22.0f, 3, 1400.0f, 0.38f, 18.0f, 60.0f,
              0.008f, 0.72f, 0.50f, 0.42f, 0.006f, 0.45f, 0.30f, 0.35f, 1.2f, 26.0f, 0, 0, 0.0f, 8.0f, 14.0f, 62.0f, false, 0.0f },
            { "Soft Glass Tines",    SynthGenre::Afrobeats, SynthCategory::Keys, "Crystalline octave-up FM bell keys with stereo delay",
              WT::GlassyBell, WT::ElectricTine, 0.32f, 12, 6.0f, 2, 8.0f, 65.0f, 4, 58.0f, 320.0f, 0.0f, 15.0f, 0.0f, 3, 10.0f, 2, 240.0f, 0.12f, 10.0f, 40.0f,
              0.002f, 0.85f, 0.36f, 0.52f, 0.002f, 0.42f, 0.20f, 0.38f, 1.6f, 8.0f, 2, 0, 0.0f, 38.0f, 14.0f, 8.0f, false, 0.0f },

            // Pads (4)
            { "Island Breeze Pad",   SynthGenre::Afrobeats, SynthCategory::Pads, "Slow-morphing string-to-vocal pad with lush space",
              WT::LushString, WT::VocalFormantOo, 0.45f, 0, 5.0f, 4, 24.0f, 84.0f, 1, 4.0f, 600.0f, 0.0f, 20.0f, 18.0f, 1, 14.0f, 0, 3200.0f, 0.14f, 18.0f, 45.0f,
              0.38f, 1.20f, 0.82f, 1.40f, 0.40f, 1.00f, 0.50f, 1.20f, 0.45f, 52.0f, 3, 0, 46.0f, 20.0f, 52.0f, 18.0f, false, 0.0f },
            { "Midnight Breeze Swell",SynthGenre::Afrobeats, SynthCategory::Pads, "Dark 24dB sub-warmed swell with heavy warmth, zero delay",
              WT::WarmSub, WT::PulseSquare, 0.36f, 0, 0.0f, 3, 18.0f, 70.0f, 0, 6.0f, 500.0f, 0.0f, 20.0f, 28.0f, 0, 12.0f, 1, 900.0f, 0.24f, 32.0f, 35.0f,
              0.85f, 1.50f, 0.85f, 1.60f, 0.90f, 1.20f, 0.40f, 1.40f, 0.35f, 18.0f, 1, 1, 22.0f, 0.0f, 36.0f, 54.0f, false, 0.0f },
            { "Golden Hour Wash",    SynthGenre::Afrobeats, SynthCategory::Pads, "Airy high-passed shimmer bed with octave bell layer",
              WT::SuperSaw, WT::GlassyBell, 0.40f, 12, 8.0f, 5, 28.0f, 88.0f, 3, 10.0f, 700.0f, 0.0f, 20.0f, 0.0f, 1, 26.0f, 2, 420.0f, 0.16f, 14.0f, 50.0f,
              0.30f, 1.10f, 0.80f, 1.35f, 0.32f, 0.90f, 0.55f, 1.10f, 0.65f, 20.0f, 2, 0, 42.0f, 28.0f, 58.0f, 10.0f, false, 0.0f },
            { "Velvet Afro Cloud",   SynthGenre::Afrobeats, SynthCategory::Pads, "Phasing notch-swept vocal-flute cloud",
              WT::VocalFormantAh, WT::HollowFlute, 0.48f, 0, -4.0f, 4, 20.0f, 76.0f, 1, 4.0f, 450.0f, 0.0f, 20.0f, 14.0f, 1, 12.0f, 5, 1100.0f, 0.52f, 10.0f, 65.0f,
              0.42f, 1.30f, 0.84f, 1.50f, 0.45f, 1.10f, 0.48f, 1.30f, 0.55f, 64.0f, 1, 0, 38.0f, 24.0f, 48.0f, 22.0f, false, 0.0f },

            // Plucks (4)
            { "Afro Wood Marimba",   SynthGenre::Afrobeats, SynthCategory::Plucks, "Ultra-dry woody marimba knock with transient pitch snap",
              WT::WoodyMarimba, WT::PureSine, 0.12f, 0, 0.0f, 1, 0.0f, 15.0f, 3, 48.0f, 45.0f, 10.0f, 16.0f, 0.0f, 0, 4.0f, 0, 3800.0f, 0.16f, 44.0f, 75.0f,
              0.001f, 0.22f, 0.0f, 0.14f, 0.001f, 0.12f, 0.0f, 0.10f, 0.5f, 0.0f, 0, 0, 0.0f, 4.0f, 6.0f, 18.0f, false, 0.0f },
            { "Kalimba Bounce Pluck",SynthGenre::Afrobeats, SynthCategory::Plucks, "Metallic octave-ping thumb piano with dotted delay",
              WT::PureSine, WT::GlassyBell, 0.36f, 12, 4.0f, 2, 6.0f, 48.0f, 4, 65.0f, 80.0f, 4.0f, 12.0f, 0.0f, 3, 8.0f, 0, 6400.0f, 0.14f, 36.0f, 80.0f,
              0.001f, 0.28f, 0.0f, 0.20f, 0.001f, 0.16f, 0.0f, 0.14f, 1.2f, 4.0f, 2, 0, 0.0f, 36.0f, 12.0f, 8.0f, false, 0.0f },
            { "Muted Guitar Synth",  SynthGenre::Afrobeats, SynthCategory::Plucks, "Dry palm-muted resonant Ladder pluck for tight bounce",
              WT::AnalogSaw, WT::PulseSquare, 0.44f, 0, 0.0f, 1, 0.0f, 20.0f, 1, 8.0f, 70.0f, 0.0f, 12.0f, 12.0f, 0, 4.0f, 4, 1200.0f, 0.45f, 75.0f, 85.0f,
              0.002f, 0.14f, 0.02f, 0.12f, 0.001f, 0.11f, 0.0f, 0.10f, 2.0f, 0.0f, 0, 0, 0.0f, 6.0f, 5.0f, 28.0f, false, 0.0f },
            { "Tropical Mallet",     SynthGenre::Afrobeats, SynthCategory::Plucks, "Hollow bandpass steel-pan mallet with fifth overtone",
              WT::MetallicFM, WT::WoodyMarimba, 0.48f, 7, 3.0f, 2, 10.0f, 55.0f, 3, 28.0f, 110.0f, 2.0f, 14.0f, 0.0f, 3, 8.0f, 3, 2200.0f, 0.35f, 40.0f, 75.0f,
              0.002f, 0.30f, 0.04f, 0.22f, 0.002f, 0.18f, 0.0f, 0.15f, 1.0f, 6.0f, 2, 0, 6.0f, 34.0f, 14.0f, 12.0f, false, 0.0f },

            // Leads (4)
            { "Airy Flute Lead",     SynthGenre::Afrobeats, SynthCategory::Leads, "Breathy solo flute with octave air harmonic and vibrato",
              WT::HollowFlute, WT::PureSine, 0.24f, 12, 4.0f, 2, 6.0f, 30.0f, 1, 6.0f, 350.0f, 0.0f, 20.0f, 0.0f, 1, 42.0f, 0, 4800.0f, 0.12f, 16.0f, 60.0f,
              0.038f, 0.30f, 0.85f, 0.28f, 0.025f, 0.25f, 0.70f, 0.25f, 4.8f, 18.0f, 0, 0, 8.0f, 22.0f, 30.0f, 14.0f, true, 55.0f },
            { "Soft Whistle Glide",  SynthGenre::Afrobeats, SynthCategory::Leads, "Pure mono whistle with pitch scoop-in and zero chorus",
              WT::PureSine, WT::HollowFlute, 0.18f, 0, 0.0f, 1, 0.0f, 10.0f, 3, 4.0f, 250.0f, -2.0f, 45.0f, 0.0f, 1, 14.0f, 0, 6200.0f, 0.08f, 8.0f, 50.0f,
              0.022f, 0.25f, 0.90f, 0.22f, 0.020f, 0.20f, 0.80f, 0.20f, 5.2f, 16.0f, 0, 0, 0.0f, 28.0f, 24.0f, 10.0f, true, 95.0f },
            { "Sweet Afro Vox Lead", SynthGenre::Afrobeats, SynthCategory::Leads, "Nasal bandpass formant vocal chop lead with LFO morph",
              WT::VocalFormantAh, WT::VocalFormantOo, 0.42f, 0, 0.0f, 3, 14.0f, 52.0f, 1, 8.0f, 300.0f, 0.0f, 20.0f, 0.0f, 1, 10.0f, 3, 1600.0f, 0.42f, 24.0f, 75.0f,
              0.015f, 0.35f, 0.82f, 0.28f, 0.015f, 0.28f, 0.65f, 0.24f, 3.2f, 42.0f, 3, 0, 8.0f, 32.0f, 18.0f, 18.0f, true, 60.0f },
            { "Warm Sine Glide",     SynthGenre::Afrobeats, SynthCategory::Leads, "Fat dry analog mono lead with sub-octave saw weight",
              WT::WarmTriangle, WT::AnalogSaw, 0.32f, -12, 0.0f, 1, 0.0f, 15.0f, 1, 8.0f, 250.0f, 0.0f, 20.0f, 22.0f, 0, 6.0f, 4, 1600.0f, 0.28f, 32.0f, 65.0f,
              0.010f, 0.30f, 0.88f, 0.22f, 0.010f, 0.25f, 0.70f, 0.20f, 4.2f, 10.0f, 0, 0, 0.0f, 6.0f, 6.0f, 50.0f, true, 85.0f },

            // Strings (4)
            { "Warm Highlife Strings",SynthGenre::Afrobeats, SynthCategory::Strings, "Vintage dry-ish West-African horn/string synth",
              WT::AnalogSaw, WT::PulseSquare, 0.28f, 0, 5.0f, 3, 18.0f, 62.0f, 1, 4.0f, 400.0f, 0.0f, 20.0f, 16.0f, 0, 8.0f, 4, 2800.0f, 0.16f, 20.0f, 55.0f,
              0.070f, 0.75f, 0.86f, 0.55f, 0.080f, 0.65f, 0.65f, 0.55f, 3.2f, 8.0f, 0, 0, 12.0f, 6.0f, 16.0f, 45.0f, false, 0.0f },
            { "Silky Afro Ensemble", SynthGenre::Afrobeats, SynthCategory::Strings, "Wide 5-voice lush octave string ensemble",
              WT::LushString, WT::SuperSaw, 0.35f, 12, 8.0f, 5, 26.0f, 88.0f, 1, 4.0f, 500.0f, 0.0f, 20.0f, 12.0f, 1, 10.0f, 0, 4600.0f, 0.10f, 16.0f, 50.0f,
              0.24f, 0.90f, 0.84f, 0.90f, 0.26f, 0.80f, 0.60f, 0.85f, 0.9f, 36.0f, 3, 0, 48.0f, 18.0f, 54.0f, 14.0f, false, 0.0f },
            { "Soft Tape Violins",   SynthGenre::Afrobeats, SynthCategory::Strings, "Lo-fi bandpass vinyl strings with slow pitch wobble",
              WT::LushString, WT::HollowFlute, 0.38f, 0, -4.0f, 4, 22.0f, 70.0f, 0, 6.0f, 450.0f, 0.0f, 20.0f, 0.0f, 0, 38.0f, 3, 1500.0f, 0.36f, 16.0f, 65.0f,
              0.18f, 0.75f, 0.82f, 0.70f, 0.20f, 0.65f, 0.55f, 0.65f, 1.6f, 28.0f, 0, 0, 14.0f, 10.0f, 26.0f, 48.0f, false, 0.0f },
            { "Breezy Chamber Pad",  SynthGenre::Afrobeats, SynthCategory::Strings, "Airy high-passed chamber strings, zero low-end mud",
              WT::HollowFlute, WT::LushString, 0.42f, 0, 4.0f, 4, 18.0f, 78.0f, 1, 4.0f, 500.0f, 0.0f, 20.0f, 0.0f, 1, 16.0f, 2, 350.0f, 0.12f, 12.0f, 45.0f,
              0.45f, 1.10f, 0.85f, 1.00f, 0.45f, 0.85f, 0.65f, 0.85f, 1.2f, 12.0f, 2, 0, 38.0f, 24.0f, 52.0f, 10.0f, false, 0.0f },

            // =================================================================
            // R&B (20 Presets)
            // =================================================================
            // Keys (4)
            { "Toronto Late Night Keys",SynthGenre::RnB, SynthCategory::Keys, "Dark submerged 24dB LP Rhodes with deep sub warmth",
              WT::ElectricTine, WT::WarmSub, 0.36f, 0, 0.0f, 3, 14.0f, 60.0f, 1, 10.0f, 300.0f, 0.0f, 20.0f, 32.0f, 0, 14.0f, 1, 750.0f, 0.26f, 34.0f, 50.0f,
              0.008f, 0.75f, 0.55f, 0.60f, 0.008f, 0.45f, 0.22f, 0.45f, 1.0f, 10.0f, 0, 0, 36.0f, 20.0f, 44.0f, 34.0f, false, 0.0f },
            { "Underwater Rhodes",   SynthGenre::RnB, SynthCategory::Keys, "Dry suitcase electric piano with 5.2 Hz stereo tremolo",
              WT::ElectricTine, WT::PureSine, 0.20f, 0, 0.0f, 1, 0.0f, 25.0f, 3, 18.0f, 220.0f, 0.0f, 15.0f, 16.0f, 0, 6.0f, 4, 2200.0f, 0.14f, 26.0f, 60.0f,
              0.004f, 0.80f, 0.58f, 0.45f, 0.004f, 0.42f, 0.25f, 0.38f, 5.2f, 54.0f, 4, 0, 4.0f, 4.0f, 8.0f, 28.0f, false, 0.0f },
            { "Velvet Bell Keys",    SynthGenre::RnB, SynthCategory::Keys, "Glassy high-FM bell EP with octave shimmer and delay",
              WT::GlassyBell, WT::ElectricTine, 0.34f, 12, 5.0f, 2, 10.0f, 62.0f, 4, 68.0f, 380.0f, 0.0f, 15.0f, 0.0f, 3, 10.0f, 0, 5800.0f, 0.12f, 28.0f, 65.0f,
              0.003f, 0.85f, 0.42f, 0.55f, 0.003f, 0.45f, 0.20f, 0.40f, 1.4f, 8.0f, 2, 0, 0.0f, 34.0f, 20.0f, 10.0f, false, 0.0f },
            { "Neo-Soul Tape EP",    SynthGenre::RnB, SynthCategory::Keys, "Bandpass lo-fi cassette EP with heavy tape flutter",
              WT::WarmTriangle, WT::DarkOrgan, 0.40f, 0, -6.0f, 3, 16.0f, 55.0f, 1, 10.0f, 260.0f, 0.0f, 20.0f, 0.0f, 0, 30.0f, 3, 1100.0f, 0.40f, 22.0f, 60.0f,
              0.006f, 0.70f, 0.52f, 0.45f, 0.006f, 0.45f, 0.25f, 0.40f, 1.9f, 32.0f, 0, 0, 8.0f, 6.0f, 14.0f, 68.0f, false, 0.0f },

            // Pads (4)
            { "6AM Underwater Pad",  SynthGenre::RnB, SynthCategory::Pads, "Deep 24dB LP 6AM sub-pad with dark cavernous space",
              WT::VocalFormantOo, WT::WarmSub, 0.44f, 0, 0.0f, 5, 24.0f, 82.0f, 1, 4.0f, 600.0f, 0.0f, 20.0f, 34.0f, 0, 14.0f, 1, 620.0f, 0.28f, 24.0f, 35.0f,
              0.45f, 1.50f, 0.86f, 1.80f, 0.45f, 1.20f, 0.40f, 1.50f, 0.4f, 16.0f, 1, 0, 48.0f, 26.0f, 62.0f, 28.0f, false, 0.0f },
            { "Intimate Vocal Cloud",SynthGenre::RnB, SynthCategory::Pads, "Airy high-passed choir formant cloud with LFO morph",
              WT::VocalFormantAh, WT::VocalFormantOo, 0.50f, 0, 4.0f, 4, 22.0f, 82.0f, 1, 4.0f, 500.0f, 0.0f, 20.0f, 0.0f, 1, 22.0f, 2, 320.0f, 0.16f, 12.0f, 45.0f,
              0.38f, 1.30f, 0.85f, 1.60f, 0.40f, 1.10f, 0.50f, 1.40f, 0.5f, 55.0f, 3, 0, 44.0f, 22.0f, 58.0f, 12.0f, false, 0.0f },
            { "Purple Haze Swell",   SynthGenre::RnB, SynthCategory::Pads, "Sweeping resonant Notch swell on detuned SuperSaw",
              WT::SuperSaw, WT::LushString, 0.36f, 0, -6.0f, 5, 28.0f, 88.0f, 0, 6.0f, 600.0f, 0.0f, 20.0f, 20.0f, 2, 12.0f, 5, 1250.0f, 0.46f, 14.0f, 60.0f,
              0.50f, 1.60f, 0.84f, 1.70f, 0.55f, 1.30f, 0.45f, 1.50f, 0.45f, 68.0f, 1, 0, 52.0f, 24.0f, 54.0f, 26.0f, false, 0.0f },
            { "Warm Analog Blanket", SynthGenre::RnB, SynthCategory::Pads, "Rhythmic saw-LFO pumping analog chord bed",
              WT::AnalogSaw, WT::PulseSquare, 0.38f, 0, 0.0f, 4, 20.0f, 74.0f, 1, 4.0f, 450.0f, 0.0f, 20.0f, 24.0f, 0, 10.0f, 4, 1900.0f, 0.24f, 22.0f, 50.0f,
              0.15f, 1.20f, 0.88f, 1.20f, 0.20f, 1.00f, 0.50f, 1.10f, 2.0f, 48.0f, 1, 2, 18.0f, 12.0f, 28.0f, 52.0f, false, 0.0f },

            // Plucks (4)
            { "Glass Harp Pluck",    SynthGenre::RnB, SynthCategory::Plucks, "Dry resonant silky mute chord stab with fast Ladder snap",
              WT::PulseSquare, WT::ElectricTine, 0.42f, 0, 0.0f, 2, 10.0f, 44.0f, 1, 10.0f, 120.0f, 0.0f, 15.0f, 14.0f, 0, 4.0f, 4, 1100.0f, 0.48f, 80.0f, 80.0f,
              0.002f, 0.22f, 0.04f, 0.16f, 0.002f, 0.16f, 0.0f, 0.14f, 1.4f, 0.0f, 0, 0, 0.0f, 6.0f, 6.0f, 24.0f, false, 0.0f },
            { "Silky Mute Pluck",    SynthGenre::RnB, SynthCategory::Plucks, "Reverse-feel suction pluck with negative filter env & pan LFO",
              WT::WarmTriangle, WT::VocalFormantOo, 0.46f, 0, 4.0f, 3, 14.0f, 64.0f, 1, 8.0f, 200.0f, 0.0f, 15.0f, 16.0f, 0, 6.0f, 0, 3200.0f, 0.36f, -65.0f, 65.0f,
              0.060f, 0.28f, 0.04f, 0.24f, 0.015f, 0.22f, 0.20f, 0.20f, 2.4f, 45.0f, 2, 0, 12.0f, 28.0f, 22.0f, 22.0f, false, 0.0f },
            { "Dreamy Music Box",    SynthGenre::RnB, SynthCategory::Plucks, "Crystalline +24 st chime music box with metallic FM & delay",
              WT::GlassyBell, WT::PureSine, 0.26f, 24, 3.0f, 2, 8.0f, 55.0f, 8, 72.0f, 240.0f, 0.0f, 15.0f, 0.0f, 3, 10.0f, 0, 6800.0f, 0.12f, 28.0f, 75.0f,
              0.001f, 0.45f, 0.0f, 0.40f, 0.001f, 0.28f, 0.0f, 0.25f, 0.8f, 8.0f, 2, 0, 0.0f, 44.0f, 28.0f, 8.0f, false, 0.0f },
            { "Soft Nylon Synth",    SynthGenre::RnB, SynthCategory::Plucks, "Crisp dry acoustic-style nylon pluck with pitch transient",
              WT::WoodyMarimba, WT::WarmTriangle, 0.48f, 0, 0.0f, 1, 0.0f, 25.0f, 1, 14.0f, 90.0f, 8.0f, 14.0f, 0.0f, 1, 6.0f, 0, 3400.0f, 0.16f, 40.0f, 70.0f,
              0.002f, 0.34f, 0.03f, 0.24f, 0.002f, 0.20f, 0.0f, 0.16f, 1.2f, 4.0f, 0, 0, 0.0f, 6.0f, 10.0f, 20.0f, false, 0.0f },

            // Leads (4)
            { "Creamy Moog Lead",    SynthGenre::RnB, SynthCategory::Leads, "Fat dry mono Moog lead with sub-octave punch & resonance",
              WT::AnalogSaw, WT::PulseSquare, 0.30f, -12, 0.0f, 1, 0.0f, 15.0f, 1, 6.0f, 250.0f, 0.0f, 20.0f, 24.0f, 0, 4.0f, 4, 1900.0f, 0.42f, 36.0f, 75.0f,
              0.012f, 0.35f, 0.88f, 0.24f, 0.012f, 0.28f, 0.60f, 0.22f, 4.6f, 12.0f, 0, 0, 0.0f, 6.0f, 8.0f, 44.0f, true, 90.0f },
            { "Breathy Glide Lead",  SynthGenre::RnB, SynthCategory::Leads, "Airy octaved flute-vox lead with lush space",
              WT::HollowFlute, WT::VocalFormantOo, 0.34f, 12, 4.0f, 3, 12.0f, 52.0f, 1, 6.0f, 300.0f, 0.0f, 20.0f, 0.0f, 1, 45.0f, 0, 4200.0f, 0.14f, 16.0f, 55.0f,
              0.030f, 0.35f, 0.85f, 0.32f, 0.025f, 0.30f, 0.70f, 0.28f, 4.4f, 16.0f, 0, 0, 22.0f, 28.0f, 46.0f, 14.0f, true, 80.0f },
            { "Vintage Portamento",  SynthGenre::RnB, SynthCategory::Leads, "Classic hollow square portamento solo",
              WT::PulseSquare, WT::WarmTriangle, 0.15f, 0, 0.0f, 1, 0.0f, 20.0f, 1, 4.0f, 250.0f, 0.0f, 20.0f, 18.0f, 0, 6.0f, 4, 1400.0f, 0.24f, 24.0f, 65.0f,
              0.010f, 0.30f, 0.90f, 0.22f, 0.010f, 0.25f, 0.65f, 0.20f, 5.2f, 18.0f, 0, 0, 6.0f, 24.0f, 20.0f, 32.0f, true, 130.0f },
            { "Silky Ribbon Lead",   SynthGenre::RnB, SynthCategory::Leads, "Glassy FM ribbon lead with LFO wavetable morph",
              WT::MetallicFM, WT::PureSine, 0.42f, 0, 3.0f, 2, 10.0f, 48.0f, 3, 50.0f, 380.0f, 0.0f, 20.0f, 0.0f, 1, 8.0f, 0, 4600.0f, 0.16f, 22.0f, 70.0f,
              0.018f, 0.40f, 0.86f, 0.32f, 0.018f, 0.35f, 0.68f, 0.28f, 2.8f, 46.0f, 3, 0, 12.0f, 30.0f, 28.0f, 16.0f, true, 70.0f },

            // Strings (4)
            { "90s R&B Lush Strings",SynthGenre::RnB, SynthCategory::Strings, "Huge wide 90s octave string section",
              WT::LushString, WT::SuperSaw, 0.34f, 12, 7.0f, 5, 28.0f, 90.0f, 1, 4.0f, 500.0f, 0.0f, 20.0f, 16.0f, 0, 8.0f, 0, 4500.0f, 0.12f, 16.0f, 50.0f,
              0.24f, 1.00f, 0.88f, 0.95f, 0.26f, 0.85f, 0.65f, 0.85f, 2.8f, 10.0f, 0, 0, 52.0f, 18.0f, 52.0f, 20.0f, false, 0.0f },
            { "Slow Tape Solina",    SynthGenre::RnB, SynthCategory::Strings, "Phasing Notch-filtered Solina string machine on tape",
              WT::LushString, WT::DarkOrgan, 0.28f, 0, -5.0f, 4, 24.0f, 76.0f, 1, 5.0f, 450.0f, 0.0f, 20.0f, 12.0f, 0, 16.0f, 5, 1300.0f, 0.45f, 12.0f, 60.0f,
              0.32f, 1.10f, 0.86f, 1.10f, 0.34f, 0.90f, 0.58f, 0.90f, 0.8f, 60.0f, 1, 0, 56.0f, 12.0f, 38.0f, 55.0f, false, 0.0f },
            { "Midnight Cellos",     SynthGenre::RnB, SynthCategory::Strings, "Dark dry-ish low-register cellos with 24dB LP",
              WT::WarmSub, WT::AnalogSaw, 0.44f, -12, 0.0f, 3, 16.0f, 60.0f, 0, 4.0f, 400.0f, 0.0f, 20.0f, 26.0f, 0, 8.0f, 1, 950.0f, 0.20f, 22.0f, 45.0f,
              0.22f, 1.00f, 0.85f, 0.85f, 0.24f, 0.85f, 0.50f, 0.80f, 1.8f, 8.0f, 0, 0, 12.0f, 4.0f, 18.0f, 38.0f, false, 0.0f },
            { "Warm Detuned Strings",SynthGenre::RnB, SynthCategory::Strings, "High airy silk violins with HP filter and zero sub mud",
              WT::LushString, WT::VocalFormantOo, 0.32f, 0, 5.0f, 5, 26.0f, 84.0f, 1, 4.0f, 500.0f, 0.0f, 20.0f, 0.0f, 1, 14.0f, 2, 400.0f, 0.12f, 14.0f, 45.0f,
              0.42f, 1.05f, 0.86f, 1.05f, 0.44f, 0.85f, 0.60f, 0.85f, 2.2f, 12.0f, 2, 0, 42.0f, 22.0f, 52.0f, 14.0f, false, 0.0f },

            // =================================================================
            // TRAP (20 Presets)
            // =================================================================
            // Keys (4)
            { "Dark Haunted Keys",   SynthGenre::Trap, SynthCategory::Keys, "Eerie dry-ish haunted FM music-box keys (1.414x)",
              WT::MetallicFM, WT::ElectricTine, 0.32f, 0, 0.0f, 2, 12.0f, 55.0f, 2, 64.0f, 180.0f, 0.0f, 15.0f, 0.0f, 0, 10.0f, 4, 2800.0f, 0.22f, 36.0f, 70.0f,
              0.002f, 0.78f, 0.38f, 0.55f, 0.002f, 0.42f, 0.20f, 0.38f, 1.2f, 8.0f, 0, 0, 0.0f, 26.0f, 16.0f, 28.0f, false, 0.0f },
            { "Detuned Ghost Piano", SynthGenre::Trap, SynthCategory::Keys, "Sickly detuned bandpass ghost piano with pitch drift",
              WT::DarkOrgan, WT::ElectricTine, 0.38f, 0, 14.0f, 4, 42.0f, 70.0f, 5, 16.0f, 250.0f, 0.0f, 20.0f, 12.0f, 0, 20.0f, 3, 1200.0f, 0.38f, 24.0f, 65.0f,
              0.005f, 0.85f, 0.40f, 0.60f, 0.005f, 0.50f, 0.22f, 0.45f, 1.3f, 35.0f, 0, 0, 12.0f, 24.0f, 34.0f, 40.0f, false, 0.0f },
            { "Cold Glass Keys",     SynthGenre::Trap, SynthCategory::Keys, "Icy razor-sharp HP glass keys with rhythmic delay",
              WT::GlassyBell, WT::PulseSquare, 0.36f, 12, 4.0f, 3, 16.0f, 72.0f, 7, 70.0f, 240.0f, 0.0f, 15.0f, 0.0f, 3, 16.0f, 2, 280.0f, 0.16f, 16.0f, 55.0f,
              0.002f, 0.75f, 0.36f, 0.52f, 0.002f, 0.42f, 0.18f, 0.40f, 1.4f, 10.0f, 2, 0, 0.0f, 42.0f, 18.0f, 12.0f, false, 0.0f },
            { "Lo-Fi Attic Keys",    SynthGenre::Trap, SynthCategory::Keys, "Gritty overdriven attic piano, vinyl-soaked and dry",
              WT::ElectricTine, WT::GrittyReese, 0.34f, 0, 0.0f, 2, 14.0f, 45.0f, 2, 22.0f, 160.0f, 0.0f, 20.0f, 18.0f, 0, 45.0f, 4, 1100.0f, 0.26f, 28.0f, 60.0f,
              0.005f, 0.65f, 0.46f, 0.42f, 0.005f, 0.38f, 0.22f, 0.35f, 1.1f, 24.0f, 0, 0, 0.0f, 6.0f, 8.0f, 78.0f, false, 0.0f },

            // Pads (4)
            { "Ominous Dark Pad",    SynthGenre::Trap, SynthCategory::Pads, "Menacing sub-heavy 24dB Reese drone with slow filter LFO",
              WT::GrittyReese, WT::DarkOrgan, 0.38f, 0, -5.0f, 5, 28.0f, 84.0f, 0, 12.0f, 600.0f, 0.0f, 20.0f, 34.0f, 2, 16.0f, 1, 650.0f, 0.44f, 26.0f, 40.0f,
              0.45f, 1.60f, 0.85f, 1.80f, 0.50f, 1.30f, 0.35f, 1.50f, 0.35f, 42.0f, 1, 0, 38.0f, 18.0f, 52.0f, 42.0f, false, 0.0f },
            { "Deep Space Choir",    SynthGenre::Trap, SynthCategory::Pads, "Gothic fifth-stacked cathedral choir in huge space",
              WT::VocalFormantOo, WT::VocalFormantAh, 0.44f, 7, 4.0f, 5, 24.0f, 88.0f, 1, 6.0f, 600.0f, 0.0f, 20.0f, 20.0f, 1, 18.0f, 0, 2600.0f, 0.16f, 18.0f, 50.0f,
              0.40f, 1.40f, 0.86f, 1.70f, 0.45f, 1.20f, 0.45f, 1.40f, 0.45f, 14.0f, 2, 0, 48.0f, 28.0f, 72.0f, 20.0f, false, 0.0f },
            { "Frozen Mist Swell",   SynthGenre::Trap, SynthCategory::Pads, "Frozen +24 st HP metallic shimmer with LFO morph",
              WT::GlassyBell, WT::MetallicFM, 0.50f, 24, 6.0f, 4, 22.0f, 86.0f, 4, 18.0f, 700.0f, 0.0f, 20.0f, 0.0f, 3, 20.0f, 2, 450.0f, 0.18f, 16.0f, 50.0f,
              0.48f, 1.50f, 0.82f, 1.80f, 0.50f, 1.20f, 0.48f, 1.50f, 0.55f, 56.0f, 3, 0, 40.0f, 34.0f, 64.0f, 10.0f, false, 0.0f },
            { "Shadow Drone Pad",    SynthGenre::Trap, SynthCategory::Pads, "Sweeping high-res Notch industrial drone with grit",
              WT::MetallicFM, WT::GrittyReese, 0.42f, 0, 0.0f, 4, 26.0f, 78.0f, 8, 22.0f, 800.0f, 0.0f, 20.0f, 28.0f, 2, 18.0f, 5, 800.0f, 0.60f, 20.0f, 55.0f,
              0.50f, 1.70f, 0.88f, 1.90f, 0.55f, 1.40f, 0.38f, 1.60f, 0.28f, 72.0f, 1, 0, 26.0f, 16.0f, 48.0f, 65.0f, false, 0.0f },

            // Plucks (4)
            { "Dark Trap Bell",      SynthGenre::Trap, SynthCategory::Plucks, "Iconic Metro-style 1.414x dark FM bell, clean & haunting",
              WT::PureSine, WT::MetallicFM, 0.28f, 12, 4.0f, 2, 10.0f, 55.0f, 2, 78.0f, 260.0f, 0.0f, 15.0f, 0.0f, 3, 8.0f, 0, 5200.0f, 0.16f, 38.0f, 75.0f,
              0.001f, 0.58f, 0.0f, 0.48f, 0.001f, 0.30f, 0.0f, 0.28f, 1.0f, 6.0f, 0, 0, 0.0f, 32.0f, 34.0f, 16.0f, false, 0.0f },
            { "Eerie Plucked Harp",  SynthGenre::Trap, SynthCategory::Plucks, "Eerie bandpass harp with subtle pitch drift",
              WT::WoodyMarimba, WT::GlassyBell, 0.46f, 0, 6.0f, 3, 14.0f, 62.0f, 4, 22.0f, 200.0f, 0.0f, 15.0f, 0.0f, 0, 8.0f, 3, 1800.0f, 0.40f, 36.0f, 75.0f,
              0.002f, 0.42f, 0.02f, 0.36f, 0.002f, 0.26f, 0.0f, 0.24f, 1.2f, 18.0f, 0, 0, 8.0f, 34.0f, 24.0f, 24.0f, false, 0.0f },
            { "Ice Crystal Pluck",   SynthGenre::Trap, SynthCategory::Plucks, "Razor +24 st high-passed ice crystal with ping-pong delay",
              WT::GlassyBell, WT::PulseSquare, 0.32f, 24, -4.0f, 3, 16.0f, 68.0f, 8, 82.0f, 190.0f, 0.0f, 15.0f, 0.0f, 3, 14.0f, 2, 500.0f, 0.18f, 22.0f, 65.0f,
              0.001f, 0.36f, 0.0f, 0.32f, 0.001f, 0.22f, 0.0f, 0.20f, 1.4f, 6.0f, 2, 0, 0.0f, 48.0f, 16.0f, 8.0f, false, 0.0f },
            { "Sinister Koto Synth", SynthGenre::Trap, SynthCategory::Plucks, "Dry sinister koto with +14 st pitch snap & resonant bite",
              WT::MetallicFM, WT::WoodyMarimba, 0.44f, 0, 0.0f, 1, 0.0f, 25.0f, 5, 36.0f, 75.0f, 14.0f, 15.0f, 0.0f, 2, 6.0f, 4, 2400.0f, 0.52f, 64.0f, 85.0f,
              0.001f, 0.28f, 0.0f, 0.20f, 0.001f, 0.16f, 0.0f, 0.14f, 1.8f, 0.0f, 0, 0, 0.0f, 6.0f, 8.0f, 32.0f, false, 0.0f },

            // Leads (4)
            { "Piercing Trap Glide", SynthGenre::Trap, SynthCategory::Leads, "Dry cutting fifth-stacked (+7 st) mono trap glide lead",
              WT::SuperSaw, WT::MetallicFM, 0.32f, 7, 4.0f, 2, 14.0f, 40.0f, 3, 18.0f, 220.0f, 0.0f, 20.0f, 0.0f, 2, 6.0f, 4, 4800.0f, 0.26f, 32.0f, 75.0f,
              0.006f, 0.30f, 0.88f, 0.20f, 0.006f, 0.25f, 0.70f, 0.20f, 5.0f, 8.0f, 0, 0, 0.0f, 6.0f, 6.0f, 55.0f, true, 90.0f },
            { "Rage Detuned Lead",   SynthGenre::Trap, SynthCategory::Leads, "Massive wide hyper-trap 5-voice rage saw lead",
              WT::SuperSaw, WT::GrittyReese, 0.42f, 0, 12.0f, 5, 48.0f, 94.0f, 3, 10.0f, 300.0f, 0.0f, 20.0f, 24.0f, 2, 8.0f, 0, 12000.0f, 0.16f, 22.0f, 60.0f,
              0.004f, 0.35f, 0.90f, 0.24f, 0.004f, 0.30f, 0.75f, 0.22f, 3.5f, 8.0f, 1, 0, 24.0f, 10.0f, 12.0f, 72.0f, false, 0.0f },
            { "Dark Whistle Lead",   SynthGenre::Trap, SynthCategory::Leads, "Eerie sliding mono trap whistle in dark cavern space",
              WT::HollowFlute, WT::PureSine, 0.20f, 0, 0.0f, 1, 0.0f, 15.0f, 3, 6.0f, 250.0f, -1.5f, 35.0f, 0.0f, 1, 22.0f, 0, 4400.0f, 0.12f, 12.0f, 55.0f,
              0.020f, 0.30f, 0.88f, 0.26f, 0.018f, 0.25f, 0.75f, 0.24f, 5.5f, 20.0f, 0, 0, 0.0f, 34.0f, 48.0f, 14.0f, true, 120.0f },
            { "Buzzing Acid Lead",   SynthGenre::Trap, SynthCategory::Leads, "Screaming 303-style resonant Ladder acid lead",
              WT::PulseSquare, WT::AnalogSaw, 0.45f, 0, 0.0f, 1, 0.0f, 15.0f, 1, 14.0f, 180.0f, 0.0f, 20.0f, 18.0f, 2, 6.0f, 4, 900.0f, 0.74f, 92.0f, 85.0f,
              0.003f, 0.24f, 0.76f, 0.16f, 0.003f, 0.20f, 0.35f, 0.16f, 6.0f, 10.0f, 1, 2, 0.0f, 8.0f, 6.0f, 80.0f, true, 65.0f },

            // Strings (4)
            { "Cinematic Trap Strings",SynthGenre::Trap, SynthCategory::Strings, "Epic dark octave brass-strings with warm weight",
              WT::LushString, WT::GrittyReese, 0.30f, -12, 5.0f, 5, 24.0f, 86.0f, 1, 6.0f, 400.0f, 0.0f, 20.0f, 24.0f, 2, 10.0f, 4, 2600.0f, 0.18f, 22.0f, 55.0f,
              0.16f, 0.90f, 0.86f, 0.80f, 0.18f, 0.80f, 0.60f, 0.75f, 2.2f, 10.0f, 0, 0, 42.0f, 14.0f, 46.0f, 52.0f, false, 0.0f },
            { "Dark Tension Violins",SynthGenre::Trap, SynthCategory::Strings, "Tense high-passed 7.5 Hz tremolo thriller violins",
              WT::LushString, WT::MetallicFM, 0.24f, 0, 6.0f, 4, 22.0f, 78.0f, 5, 10.0f, 350.0f, 0.0f, 20.0f, 0.0f, 1, 12.0f, 2, 350.0f, 0.22f, 20.0f, 55.0f,
              0.09f, 0.80f, 0.82f, 0.65f, 0.10f, 0.70f, 0.55f, 0.60f, 7.5f, 52.0f, 4, 1, 16.0f, 14.0f, 36.0f, 26.0f, false, 0.0f },
            { "Gothic Choir Strings",SynthGenre::Trap, SynthCategory::Strings, "Dark cathedral octave choir + strings in huge reverb",
              WT::VocalFormantOo, WT::LushString, 0.46f, 12, 4.0f, 5, 26.0f, 88.0f, 1, 6.0f, 500.0f, 0.0f, 20.0f, 22.0f, 1, 14.0f, 0, 2600.0f, 0.14f, 16.0f, 50.0f,
              0.28f, 1.10f, 0.88f, 1.15f, 0.30f, 0.95f, 0.58f, 0.95f, 1.8f, 12.0f, 2, 0, 48.0f, 24.0f, 70.0f, 22.0f, false, 0.0f },
            { "Cold Staccato Strings",SynthGenre::Trap, SynthCategory::Strings, "Razor-dry punchy staccato spiccato hit",
              WT::AnalogSaw, WT::LushString, 0.38f, 0, 0.0f, 3, 18.0f, 68.0f, 1, 8.0f, 140.0f, 3.0f, 12.0f, 14.0f, 2, 6.0f, 4, 3800.0f, 0.24f, 48.0f, 80.0f,
              0.003f, 0.16f, 0.0f, 0.14f, 0.003f, 0.14f, 0.0f, 0.12f, 1.0f, 0.0f, 0, 0, 0.0f, 6.0f, 10.0f, 30.0f, false, 0.0f },

            // =================================================================
            // 4-OSCILLATOR HYBRID EXPANSION (36 High-Contrast Presets -> 96 Total)
            // =================================================================

            // Hybrid Attack+Body Keys (8)
            { "Wurlitzer Bark Keys", SynthGenre::RnB, SynthCategory::Keys, "Asym-bent reed bark with snappy Osc 3 hammer click & 5.6 Hz tremolo",
              WT::ElectricTine, WT::WarmTriangle, 0.28f, 0, 2.0f, 1, 0.0f, 20.0f, 3, 24.0f, 140.0f, 0.0f, 12.0f, 16.0f, 0, 6.0f, 4, 2400.0f, 0.24f, 46.0f, 70.0f,
              0.002f, 0.62f, 0.48f, 0.28f, 0.002f, 0.26f, 0.16f, 0.22f, 5.6f, 52.0f, 4, 0, 4.0f, 6.0f, 8.0f, 54.0f, false, 0.0f,
              4, 42.0f, 100.0f, 0, 20.0f, 0.0f, WT::WoodyMarimba, 12, 0.0f, 48.0f, 0.0f, 45.0f, WT::PureSine, 0, 0.0f, 0.0f, 0.0f, false, 0.4f, 0.0f, 1, 0, 0.0f, 8.0f },
            { "Toy Piano Celesta",   SynthGenre::RnB, SynthCategory::Keys, "Crystalline +12/+24 tine-bell hybrid with filter-bypassed air chime",
              WT::GlassyBell, WT::ElectricTine, 0.30f, 12, 5.0f, 2, 8.0f, 56.0f, 4, 62.0f, 220.0f, 0.0f, 12.0f, 0.0f, 3, 10.0f, 0, 5600.0f, 0.14f, 30.0f, 75.0f,
              0.001f, 0.72f, 0.22f, 0.45f, 0.001f, 0.36f, 0.12f, 0.32f, 1.4f, 8.0f, 2, 0, 6.0f, 36.0f, 22.0f, 8.0f, false, 0.0f,
              0, 0.0f, 95.0f, 0, 35.0f, -25.0f, WT::MetallicFM, 24, 6.0f, 55.0f, 25.0f, 85.0f, WT::GlassyBell, 24, -4.0f, 38.0f, 0.0f, true, 0.8f, 10.0f, 2, 0, 0.0f, 0.0f },
            { "Gospel 4-Drawbar Organ", SynthGenre::RnB, SynthCategory::Keys, "4-oscillator tonewheel drawbars (16', 8', 5-1/3', 4') with rotary phaser",
              WT::DarkOrgan, WT::PureSine, 0.22f, 7, 2.0f, 2, 8.0f, 48.0f, 1, 4.0f, 300.0f, 0.0f, 15.0f, 24.0f, 0, 6.0f, 4, 3400.0f, 0.14f, 12.0f, 65.0f,
              0.004f, 0.40f, 0.92f, 0.18f, 0.004f, 0.30f, 0.80f, 0.18f, 6.2f, 22.0f, 4, 0, 26.0f, 8.0f, 20.0f, 42.0f, false, 0.0f,
              0, 0.0f, 100.0f, 0, 65.0f, -20.0f, WT::PureSine, -12, 0.0f, 72.0f, 0.0f, 0.0f, WT::PureSine, 12, 3.0f, 58.0f, 20.0f, false, 0.7f, 14.0f, 2, 0, 48.0f, 0.0f },
            { "Cassette Lo-Fi Rhodes", SynthGenre::RnB, SynthCategory::Keys, "Warped tape Rhodes with Lo-Fi bitcrush, wow LFO & woody key knock",
              WT::ElectricTine, WT::WarmTriangle, 0.34f, 0, -5.0f, 2, 12.0f, 50.0f, 3, 14.0f, 200.0f, 0.0f, 15.0f, 18.0f, 0, 28.0f, 1, 1450.0f, 0.22f, 28.0f, 60.0f,
              0.005f, 0.78f, 0.50f, 0.42f, 0.005f, 0.42f, 0.22f, 0.38f, 1.3f, 26.0f, 0, 0, 14.0f, 10.0f, 18.0f, 64.0f, false, 0.0f,
              0, 0.0f, 100.0f, 0, 28.0f, -15.0f, WT::WoodyMarimba, 0, 0.0f, 42.0f, 15.0f, 60.0f, WT::WarmSub, -12, 0.0f, 26.0f, 0.0f, false, 0.35f, 18.0f, 1, 1, 0.0f, 58.0f },
            { "Phased Neo-Soul Clav", SynthGenre::RnB, SynthCategory::Keys, "Funky PWM clavinet with heavy stereo phaser & snappy transient bite",
              WT::PulseSquare, WT::AnalogSaw, 0.35f, 0, 0.0f, 1, 0.0f, 25.0f, 1, 10.0f, 90.0f, 0.0f, 12.0f, 10.0f, 0, 4.0f, 4, 1500.0f, 0.42f, 72.0f, 80.0f,
              0.001f, 0.28f, 0.14f, 0.14f, 0.001f, 0.16f, 0.04f, 0.12f, 1.8f, 0.0f, 0, 0, 8.0f, 8.0f, 8.0f, 34.0f, false, 0.0f,
              1, 68.0f, 100.0f, 0, 32.0f, 0.0f, WT::ElectricTine, 12, 0.0f, 52.0f, 0.0f, 38.0f, WT::PureSine, 0, 0.0f, 0.0f, 0.0f, false, 0.6f, 22.0f, 1, 0, 74.0f, 0.0f },
            { "Detuned Drill Piano", SynthGenre::Trap, SynthCategory::Keys, "Dark UK/NY drill piano with detuned chorus stack & gritty Lo-Fi edge",
              WT::ElectricTine, WT::DarkOrgan, 0.36f, 0, 14.0f, 3, 28.0f, 64.0f, 2, 22.0f, 180.0f, 0.0f, 15.0f, 20.0f, 0, 18.0f, 4, 1800.0f, 0.24f, 42.0f, 70.0f,
              0.002f, 0.85f, 0.32f, 0.55f, 0.002f, 0.44f, 0.16f, 0.40f, 1.1f, 20.0f, 0, 0, 12.0f, 18.0f, 28.0f, 46.0f, false, 0.0f,
              4, 24.0f, 100.0f, 0, 48.0f, -30.0f, WT::WoodyMarimba, 0, -10.0f, 56.0f, 30.0f, 75.0f, WT::WarmSub, -12, 0.0f, 32.0f, 0.0f, false, 0.5f, 12.0f, 0, 0, 0.0f, 36.0f },
            { "Amapiano Soft E-Piano", SynthGenre::Afrobeats, SynthCategory::Keys, "Lush Joburg private-school EP with silky air chime & warm phaser",
              WT::ElectricTine, WT::PureSine, 0.24f, 0, 3.0f, 2, 8.0f, 48.0f, 3, 18.0f, 220.0f, 0.0f, 15.0f, 18.0f, 1, 10.0f, 0, 3200.0f, 0.12f, 26.0f, 60.0f,
              0.004f, 0.82f, 0.56f, 0.48f, 0.004f, 0.42f, 0.24f, 0.38f, 4.2f, 34.0f, 4, 0, 20.0f, 16.0f, 26.0f, 24.0f, false, 0.0f,
              0, 0.0f, 100.0f, 0, 36.0f, -22.0f, WT::WoodyMarimba, 12, 0.0f, 34.0f, 22.0f, 55.0f, WT::GlassyBell, 12, 4.0f, 24.0f, 0.0f, true, 0.4f, 14.0f, 2, 0, 28.0f, 0.0f },
            { "Ice Box FM Keys",     SynthGenre::Trap, SynthCategory::Keys, "Glassy Cross-FM crystal keys with cold bypassed +24 st shimmer",
              WT::PureSine, WT::MetallicFM, 0.25f, 12, 4.0f, 2, 10.0f, 62.0f, 4, 54.0f, 260.0f, 0.0f, 15.0f, 0.0f, 3, 14.0f, 0, 5800.0f, 0.14f, 32.0f, 75.0f,
              0.002f, 0.78f, 0.30f, 0.52f, 0.002f, 0.38f, 0.16f, 0.36f, 1.5f, 10.0f, 2, 0, 8.0f, 40.0f, 26.0f, 10.0f, false, 0.0f,
              0, 0.0f, 100.0f, 1, 56.0f, 0.0f, WT::GlassyBell, 12, -5.0f, 44.0f, -28.0f, 120.0f, WT::GlassyBell, 24, 5.0f, 36.0f, 28.0f, true, 0.6f, 16.0f, 2, 0, 0.0f, 0.0f },

            // Comb-Resonated Organic & World Plucks (8)
            { "Kora Harp Cascade",   SynthGenre::Afrobeats, SynthCategory::Plucks, "West-African Kora harp using Comb+ string resonance & crisp nail pick",
              WT::WoodyMarimba, WT::PureSine, 0.20f, 12, 3.0f, 1, 0.0f, 35.0f, 3, 22.0f, 70.0f, 4.0f, 12.0f, 0.0f, 1, 8.0f, 6, 3600.0f, 0.72f, 22.0f, 100.0f,
              0.001f, 0.42f, 0.0f, 0.34f, 0.001f, 0.18f, 0.0f, 0.16f, 1.2f, 6.0f, 2, 0, 4.0f, 32.0f, 22.0f, 14.0f, false, 0.0f,
              0, 0.0f, 100.0f, 0, 26.0f, -20.0f, WT::GlassyBell, 12, 0.0f, 58.0f, 20.0f, 42.0f, WT::PureSine, 12, 0.0f, 22.0f, 0.0f, true, 0.7f, 10.0f, 2, 0, 0.0f, 0.0f },
            { "Afro Palm-Muted Strat", SynthGenre::Afrobeats, SynthCategory::Plucks, "Dry tight Comb- palm-muted Afro-pop guitar with pick transient",
              WT::AnalogSaw, WT::PulseSquare, 0.38f, 0, 0.0f, 1, 0.0f, 18.0f, 1, 10.0f, 60.0f, 0.0f, 10.0f, 8.0f, 0, 4.0f, 7, 2200.0f, 0.56f, 36.0f, 95.0f,
              0.001f, 0.16f, 0.0f, 0.12f, 0.001f, 0.11f, 0.0f, 0.10f, 1.5f, 0.0f, 0, 0, 0.0f, 8.0f, 6.0f, 28.0f, false, 0.0f,
              1, 38.0f, 100.0f, 0, 20.0f, 0.0f, WT::WoodyMarimba, 12, 0.0f, 62.0f, 0.0f, 28.0f, WT::PureSine, 0, 0.0f, 0.0f, 0.0f, false, 0.5f, 0.0f, 1, 0, 0.0f, 0.0f },
            { "Amapiano Whistle-Mallet", SynthGenre::Afrobeats, SynthCategory::Plucks, "Bouncy Amapiano wood-mallet attack over hollow flute body",
              WT::HollowFlute, WT::WoodyMarimba, 0.32f, 12, 2.0f, 1, 0.0f, 32.0f, 3, 28.0f, 65.0f, 6.0f, 14.0f, 0.0f, 1, 16.0f, 6, 4200.0f, 0.52f, 26.0f, 90.0f,
              0.001f, 0.28f, 0.02f, 0.20f, 0.001f, 0.16f, 0.0f, 0.14f, 4.8f, 10.0f, 0, 0, 4.0f, 28.0f, 16.0f, 16.0f, false, 0.0f,
              0, 0.0f, 100.0f, 0, 30.0f, -15.0f, WT::WoodyMarimba, 0, 0.0f, 74.0f, 15.0f, 38.0f, WT::PureSine, 12, 0.0f, 24.0f, 0.0f, true, 0.9f, 8.0f, 2, 0, 0.0f, 0.0f },
            { "Steel Pan Island Pluck", SynthGenre::Afrobeats, SynthCategory::Plucks, "Caribbean Comb+ steel drum with Ring-Mod metallic overtone & fifth",
              WT::MetallicFM, WT::WoodyMarimba, 0.40f, 7, 4.0f, 2, 8.0f, 52.0f, 3, 36.0f, 95.0f, 3.0f, 12.0f, 0.0f, 3, 8.0f, 6, 3800.0f, 0.66f, 30.0f, 100.0f,
              0.001f, 0.34f, 0.02f, 0.24f, 0.001f, 0.20f, 0.0f, 0.16f, 1.2f, 8.0f, 2, 0, 8.0f, 34.0f, 18.0f, 12.0f, false, 0.0f,
              0, 0.0f, 100.0f, 2, 34.0f, 0.0f, WT::GlassyBell, 12, 3.0f, 52.0f, -22.0f, 65.0f, WT::PureSine, 0, 0.0f, 0.0f, 0.0f, false, 0.6f, 12.0f, 2, 0, 0.0f, 0.0f },
            { "Plucked Sitar Drone", SynthGenre::Trap, SynthCategory::Plucks, "Buzzing Comb- sitar twang with Wavefold jawari & fifth drone",
              WT::AnalogSaw, WT::MetallicFM, 0.34f, 7, 6.0f, 2, 10.0f, 44.0f, 2, 30.0f, 120.0f, 5.0f, 18.0f, 0.0f, 2, 8.0f, 7, 2900.0f, 0.78f, 28.0f, 100.0f,
              0.002f, 0.48f, 0.08f, 0.38f, 0.002f, 0.26f, 0.04f, 0.22f, 2.2f, 12.0f, 0, 0, 6.0f, 30.0f, 28.0f, 32.0f, false, 0.0f,
              2, 46.0f, 100.0f, 0, 38.0f, -20.0f, WT::MetallicFM, 12, 0.0f, 48.0f, 20.0f, 55.0f, WT::PureSine, -12, 0.0f, 24.0f, 0.0f, false, 0.4f, 18.0f, 1, 0, 20.0f, 0.0f },
            { "UKG Organ Pluck",     SynthGenre::Afrobeats, SynthCategory::Plucks, "Punchy dry 2-step UKG organ-bass stab with fast +12 st click",
              WT::DarkOrgan, WT::PulseSquare, 0.26f, 12, 0.0f, 1, 0.0f, 16.0f, 3, 22.0f, 55.0f, 0.0f, 10.0f, 28.0f, 0, 4.0f, 4, 1600.0f, 0.34f, 68.0f, 80.0f,
              0.001f, 0.18f, 0.0f, 0.12f, 0.001f, 0.12f, 0.0f, 0.10f, 1.0f, 0.0f, 0, 0, 0.0f, 6.0f, 6.0f, 36.0f, false, 0.0f,
              0, 0.0f, 100.0f, 0, 44.0f, 0.0f, WT::PureSine, 19, 0.0f, 54.0f, 0.0f, 35.0f, WT::WarmSub, -12, 0.0f, 40.0f, 0.0f, false, 0.5f, 0.0f, 1, 0, 0.0f, 0.0f },
            { "Lagos Nylon Pick",    SynthGenre::Afrobeats, SynthCategory::Plucks, "Warm acoustic Comb+ nylon guitar with finger-pluck transient",
              WT::WarmTriangle, WT::WoodyMarimba, 0.42f, 0, 0.0f, 1, 0.0f, 22.0f, 1, 14.0f, 75.0f, 6.0f, 12.0f, 0.0f, 1, 6.0f, 6, 3000.0f, 0.62f, 32.0f, 95.0f,
              0.001f, 0.36f, 0.0f, 0.26f, 0.001f, 0.18f, 0.0f, 0.16f, 1.0f, 0.0f, 0, 0, 0.0f, 10.0f, 12.0f, 20.0f, false, 0.0f,
              0, 0.0f, 100.0f, 0, 22.0f, 0.0f, WT::WoodyMarimba, 12, 0.0f, 58.0f, 0.0f, 30.0f, WT::PureSine, 0, 0.0f, 0.0f, 0.0f, false, 0.5f, 0.0f, 1, 0, 0.0f, 0.0f },
            { "Trap Metallic Kalimba", SynthGenre::Trap, SynthCategory::Plucks, "Dark metallic Comb+ thumb piano with Cross-FM ping & Lo-Fi grit",
              WT::PureSine, WT::MetallicFM, 0.30f, 12, 5.0f, 2, 8.0f, 54.0f, 2, 68.0f, 140.0f, 4.0f, 12.0f, 0.0f, 3, 10.0f, 6, 4400.0f, 0.68f, 34.0f, 95.0f,
              0.001f, 0.44f, 0.0f, 0.36f, 0.001f, 0.22f, 0.0f, 0.20f, 1.2f, 8.0f, 2, 0, 0.0f, 38.0f, 26.0f, 22.0f, false, 0.0f,
              0, 0.0f, 100.0f, 1, 48.0f, 0.0f, WT::GlassyBell, 24, -4.0f, 50.0f, 24.0f, 70.0f, WT::PureSine, 0, 0.0f, 0.0f, 0.0f, false, 0.6f, 12.0f, 2, 0, 0.0f, 32.0f },

            // One-Finger Chord, Tape & Shimmer Pads (8)
            { "Minor-9th Chord Drone", SynthGenre::RnB, SynthCategory::Pads, "Instant 4-oscillator minor-9th chord (0, +3, +7, +14 st) with slow phaser",
              WT::LushString, WT::WarmTriangle, 0.34f, 3, 4.0f, 3, 18.0f, 78.0f, 1, 4.0f, 500.0f, 0.0f, 20.0f, 20.0f, 1, 14.0f, 0, 2600.0f, 0.16f, 20.0f, 50.0f,
              0.42f, 1.40f, 0.86f, 1.60f, 0.45f, 1.20f, 0.48f, 1.40f, 0.35f, 26.0f, 1, 0, 38.0f, 22.0f, 56.0f, 24.0f, false, 0.0f,
              0, 0.0f, 90.0f, 0, 78.0f, -45.0f, WT::LushString, 7, -4.0f, 76.0f, 45.0f, 0.0f, WT::ElectricTine, 14, 5.0f, 64.0f, 0.0f, false, 0.25f, 24.0f, 3, 0, 44.0f, 0.0f },
            { "Major-7th Sunset Pad", SynthGenre::Afrobeats, SynthCategory::Pads, "Lush one-finger major-7th chord (0, +4, +7, +11 st) with air shimmer",
              WT::WarmTriangle, WT::VocalFormantOo, 0.40f, 4, 3.0f, 3, 16.0f, 80.0f, 1, 4.0f, 500.0f, 0.0f, 20.0f, 14.0f, 1, 16.0f, 0, 3200.0f, 0.14f, 18.0f, 50.0f,
              0.36f, 1.30f, 0.84f, 1.50f, 0.38f, 1.10f, 0.50f, 1.30f, 0.45f, 30.0f, 3, 0, 42.0f, 24.0f, 54.0f, 16.0f, false, 0.0f,
              0, 0.0f, 90.0f, 0, 75.0f, -40.0f, WT::LushString, 7, -3.0f, 74.0f, 40.0f, 0.0f, WT::GlassyBell, 11, 4.0f, 54.0f, 0.0f, true, 0.30f, 22.0f, 2, 0, 30.0f, 0.0f },
            { "Cassette Tape Choir", SynthGenre::RnB, SynthCategory::Pads, "Nostalgic Lo-Fi Mellotron vocal choir with pitch drift & vinyl warmth",
              WT::VocalFormantAh, WT::VocalFormantOo, 0.46f, 0, -6.0f, 4, 22.0f, 74.0f, 1, 4.0f, 500.0f, 0.0f, 20.0f, 12.0f, 0, 34.0f, 3, 1400.0f, 0.32f, 14.0f, 55.0f,
              0.40f, 1.40f, 0.85f, 1.50f, 0.42f, 1.10f, 0.50f, 1.30f, 1.1f, 28.0f, 0, 0, 22.0f, 18.0f, 48.0f, 56.0f, false, 0.0f,
              0, 0.0f, 100.0f, 0, 52.0f, -30.0f, WT::VocalFormantOo, 12, 6.0f, 44.0f, 30.0f, 0.0f, WT::HollowFlute, 0, -4.0f, 32.0f, 0.0f, false, 0.40f, 28.0f, 3, 0, 0.0f, 62.0f },
            { "Shimmering Glass Horizon", SynthGenre::RnB, SynthCategory::Pads, "Wide evolving pad with filter-bypassed +24 st glass octave shimmer",
              WT::LushString, WT::SuperSaw, 0.36f, 12, 6.0f, 4, 24.0f, 88.0f, 3, 8.0f, 600.0f, 0.0f, 20.0f, 12.0f, 3, 20.0f, 0, 2800.0f, 0.14f, 16.0f, 45.0f,
              0.50f, 1.50f, 0.84f, 1.80f, 0.52f, 1.20f, 0.48f, 1.50f, 0.40f, 24.0f, 2, 0, 48.0f, 32.0f, 64.0f, 12.0f, false, 0.0f,
              0, 0.0f, 95.0f, 0, 50.0f, -35.0f, WT::GlassyBell, 12, -5.0f, 48.0f, 35.0f, 0.0f, WT::GlassyBell, 24, 5.0f, 52.0f, 0.0f, true, 0.25f, 34.0f, 1, 0, 24.0f, 0.0f },
            { "Phased Nebula Swell", SynthGenre::Trap, SynthCategory::Pads, "Swirling 6-stage phaser Reese-pad with dual-LFO filter & morph sweep",
              WT::GrittyReese, WT::SuperSaw, 0.42f, 0, -7.0f, 5, 28.0f, 86.0f, 0, 8.0f, 600.0f, 0.0f, 20.0f, 26.0f, 2, 16.0f, 1, 1200.0f, 0.34f, 28.0f, 45.0f,
              0.55f, 1.60f, 0.86f, 1.80f, 0.60f, 1.30f, 0.42f, 1.60f, 0.30f, 46.0f, 1, 0, 42.0f, 26.0f, 60.0f, 36.0f, false, 0.0f,
              1, 52.0f, 100.0f, 0, 56.0f, -40.0f, WT::DarkOrgan, -12, 0.0f, 46.0f, 40.0f, 0.0f, WT::MetallicFM, 12, 8.0f, 28.0f, 0.0f, false, 0.55f, 42.0f, 3, 1, 82.0f, 0.0f },
            { "Amapiano Warm Cloud", SynthGenre::Afrobeats, SynthCategory::Pads, "Velvety warm sub-layered Amapiano chord bed with gentle stereo motion",
              WT::WarmTriangle, WT::LushString, 0.38f, 0, 4.0f, 4, 18.0f, 76.0f, 1, 4.0f, 500.0f, 0.0f, 20.0f, 24.0f, 1, 14.0f, 4, 1800.0f, 0.16f, 20.0f, 45.0f,
              0.32f, 1.30f, 0.86f, 1.40f, 0.36f, 1.10f, 0.52f, 1.20f, 0.50f, 22.0f, 2, 0, 38.0f, 16.0f, 48.0f, 34.0f, false, 0.0f,
              0, 0.0f, 100.0f, 0, 52.0f, -28.0f, WT::ElectricTine, 12, -3.0f, 38.0f, 28.0f, 0.0f, WT::WarmSub, -12, 0.0f, 36.0f, 0.0f, false, 0.30f, 18.0f, 1, 0, 32.0f, 0.0f },
            { "Dark Cathedral Organ Pad", SynthGenre::Trap, SynthCategory::Pads, "Gothic fifth-stacked cathedral pipe organ in cavernous reverb",
              WT::DarkOrgan, WT::VocalFormantOo, 0.42f, 7, 4.0f, 4, 22.0f, 84.0f, 0, 6.0f, 600.0f, 0.0f, 20.0f, 30.0f, 1, 14.0f, 1, 1500.0f, 0.22f, 18.0f, 50.0f,
              0.42f, 1.50f, 0.88f, 1.80f, 0.45f, 1.20f, 0.48f, 1.50f, 0.28f, 16.0f, 1, 0, 44.0f, 24.0f, 76.0f, 32.0f, false, 0.0f,
              0, 0.0f, 100.0f, 0, 62.0f, -35.0f, WT::DarkOrgan, -12, 0.0f, 64.0f, 0.0f, 0.0f, WT::DarkOrgan, 12, 5.0f, 46.0f, 35.0f, false, 0.20f, 14.0f, 2, 0, 22.0f, 0.0f },
            { "Submerged Lo-Fi Blanket", SynthGenre::RnB, SynthCategory::Pads, "Deep underwater 24dB pad with heavy Lo-Fi crunch & slow tape drift",
              WT::WarmSub, WT::WarmTriangle, 0.36f, 0, -5.0f, 4, 20.0f, 72.0f, 0, 4.0f, 500.0f, 0.0f, 20.0f, 34.0f, 0, 30.0f, 1, 680.0f, 0.26f, 22.0f, 35.0f,
              0.55f, 1.60f, 0.86f, 1.70f, 0.58f, 1.30f, 0.38f, 1.50f, 0.90f, 24.0f, 0, 0, 32.0f, 14.0f, 48.0f, 58.0f, false, 0.0f,
              0, 0.0f, 100.0f, 0, 44.0f, -25.0f, WT::LushString, 7, 4.0f, 34.0f, 25.0f, 0.0f, WT::PureSine, -12, 0.0f, 32.0f, 0.0f, false, 0.35f, 16.0f, 1, 0, 0.0f, 68.0f },

            // Distinctive Cutting Leads (8)
            { "Hard-Sync Screamer",  SynthGenre::Trap, SynthCategory::Leads, "Aggressive Hard-Sync mono lead with tearing upper harmonics & glide",
              WT::AnalogSaw, WT::PulseSquare, 0.20f, 0, 0.0f, 2, 12.0f, 34.0f, 3, 12.0f, 200.0f, 0.0f, 18.0f, 16.0f, 2, 6.0f, 4, 4200.0f, 0.34f, 44.0f, 75.0f,
              0.005f, 0.32f, 0.88f, 0.20f, 0.005f, 0.24f, 0.65f, 0.20f, 5.2f, 12.0f, 0, 0, 0.0f, 12.0f, 10.0f, 62.0f, true, 75.0f,
              3, 76.0f, 100.0f, 0, 28.0f, 0.0f, WT::AnalogSaw, -12, 0.0f, 36.0f, 0.0f, 0.0f, WT::PureSine, 0, 0.0f, 0.0f, 0.0f, false, 1.4f, 20.0f, 1, 0, 0.0f, 0.0f },
            { "Neo-Soul Talkbox Lead", SynthGenre::RnB, SynthCategory::Leads, "Expressive vocal-formant talkbox lead with phaser & expressive glide",
              WT::VocalFormantAh, WT::VocalFormantOo, 0.44f, 0, 0.0f, 2, 10.0f, 38.0f, 1, 10.0f, 280.0f, 0.0f, 20.0f, 14.0f, 1, 10.0f, 3, 1750.0f, 0.46f, 30.0f, 80.0f,
              0.012f, 0.35f, 0.86f, 0.24f, 0.012f, 0.28f, 0.68f, 0.22f, 4.8f, 16.0f, 0, 0, 8.0f, 20.0f, 18.0f, 36.0f, true, 85.0f,
              4, 34.0f, 100.0f, 0, 42.0f, 0.0f, WT::AnalogSaw, 0, 4.0f, 34.0f, 0.0f, 0.0f, WT::PureSine, 0, 0.0f, 0.0f, 0.0f, false, 2.4f, 38.0f, 3, 0, 56.0f, 0.0f },
            { "Lo-Fi Gameboy Blip",  SynthGenre::Trap, SynthCategory::Leads, "8-bit PWM chiptune pulse lead with heavy Lo-Fi sample-rate crush",
              WT::PulseSquare, WT::PureSine, 0.10f, 12, 0.0f, 1, 0.0f, 12.0f, 3, 8.0f, 120.0f, 0.0f, 12.0f, 0.0f, 0, 0.0f, 0, 6800.0f, 0.12f, 18.0f, 70.0f,
              0.002f, 0.20f, 0.78f, 0.12f, 0.002f, 0.16f, 0.60f, 0.12f, 7.5f, 14.0f, 0, 0, 0.0f, 24.0f, 8.0f, 18.0f, true, 30.0f,
              1, 78.0f, 100.0f, 0, 18.0f, 0.0f, WT::PulseSquare, 12, 0.0f, 42.0f, 0.0f, 65.0f, WT::PureSine, 0, 0.0f, 0.0f, 0.0f, false, 4.0f, 0.0f, 1, 3, 0.0f, 84.0f },
            { "Wavefold Acid Lead",  SynthGenre::Trap, SynthCategory::Leads, "West-coast Wavefold acid screamer with resonant Ladder bite",
              WT::WarmTriangle, WT::AnalogSaw, 0.28f, 0, 0.0f, 1, 0.0f, 18.0f, 1, 14.0f, 180.0f, 0.0f, 15.0f, 20.0f, 2, 6.0f, 4, 1250.0f, 0.68f, 84.0f, 85.0f,
              0.003f, 0.26f, 0.78f, 0.18f, 0.003f, 0.22f, 0.36f, 0.18f, 5.5f, 12.0f, 1, 2, 0.0f, 10.0f, 8.0f, 72.0f, true, 60.0f,
              2, 82.0f, 100.0f, 0, 26.0f, 0.0f, WT::WarmSub, -12, 0.0f, 44.0f, 0.0f, 0.0f, WT::PureSine, 0, 0.0f, 0.0f, 0.0f, false, 1.8f, 24.0f, 1, 0, 24.0f, 0.0f },
            { "Afro Brass Synth Lead", SynthGenre::Afrobeats, SynthCategory::Leads, "Punchy Afrobeats synth-horn lead with crisp brass attack & warmth",
              WT::AnalogSaw, WT::PulseSquare, 0.36f, 0, 4.0f, 3, 14.0f, 48.0f, 1, 12.0f, 160.0f, 1.5f, 24.0f, 16.0f, 0, 6.0f, 4, 2600.0f, 0.24f, 48.0f, 75.0f,
              0.018f, 0.36f, 0.86f, 0.24f, 0.022f, 0.28f, 0.56f, 0.22f, 4.6f, 10.0f, 0, 0, 12.0f, 14.0f, 18.0f, 44.0f, true, 45.0f,
              4, 28.0f, 100.0f, 0, 46.0f, -18.0f, WT::AnalogSaw, 12, -4.0f, 36.0f, 18.0f, 0.0f, WT::PureSine, 0, 0.0f, 0.0f, 0.0f, false, 0.8f, 0.0f, 1, 0, 0.0f, 0.0f },
            { "G-Funk High Sine Whistle", SynthGenre::RnB, SynthCategory::Leads, "Iconic West-Coast G-Funk high mono sine portamento whistle",
              WT::PureSine, WT::WarmTriangle, 0.14f, 12, 0.0f, 1, 0.0f, 10.0f, 3, 4.0f, 200.0f, 0.0f, 20.0f, 0.0f, 1, 8.0f, 0, 8200.0f, 0.08f, 10.0f, 60.0f,
              0.016f, 0.28f, 0.92f, 0.22f, 0.016f, 0.22f, 0.82f, 0.20f, 5.8f, 22.0f, 0, 0, 0.0f, 22.0f, 20.0f, 18.0f, true, 140.0f,
              0, 0.0f, 100.0f, 0, 24.0f, 0.0f, WT::PureSine, 12, 0.0f, 30.0f, 0.0f, 0.0f, WT::PureSine, 0, 0.0f, 0.0f, 0.0f, false, 0.5f, 0.0f, 1, 0, 0.0f, 0.0f },
            { "Ring-Mod Cyber Lead", SynthGenre::Trap, SynthCategory::Leads, "Futuristic metallic Ring-Mod sci-fi lead with fifth ratio & delay",
              WT::AnalogSaw, WT::MetallicFM, 0.30f, 7, 0.0f, 2, 10.0f, 44.0f, 4, 24.0f, 240.0f, 0.0f, 18.0f, 12.0f, 2, 8.0f, 4, 4600.0f, 0.32f, 38.0f, 75.0f,
              0.005f, 0.30f, 0.86f, 0.22f, 0.005f, 0.24f, 0.65f, 0.20f, 4.2f, 14.0f, 0, 0, 8.0f, 32.0f, 18.0f, 46.0f, true, 65.0f,
              0, 0.0f, 100.0f, 2, 72.0f, 0.0f, WT::PulseSquare, -12, 0.0f, 34.0f, 0.0f, 0.0f, WT::PureSine, 0, 0.0f, 0.0f, 0.0f, false, 1.6f, 26.0f, 1, 0, 32.0f, 0.0f },
            { "Amapiano Squeaky Glide", SynthGenre::Afrobeats, SynthCategory::Leads, "Signature slippery Amapiano resonant whistle-sq lead with fast glide",
              WT::PulseSquare, WT::HollowFlute, 0.34f, 12, 0.0f, 1, 0.0f, 16.0f, 3, 12.0f, 180.0f, -2.5f, 32.0f, 0.0f, 1, 12.0f, 4, 2100.0f, 0.54f, 42.0f, 80.0f,
              0.010f, 0.26f, 0.86f, 0.18f, 0.010f, 0.22f, 0.62f, 0.18f, 5.4f, 16.0f, 0, 0, 4.0f, 24.0f, 16.0f, 22.0f, true, 110.0f,
              1, 58.0f, 100.0f, 0, 26.0f, 0.0f, WT::PureSine, 12, 0.0f, 32.0f, 0.0f, 0.0f, WT::PureSine, 0, 0.0f, 0.0f, 0.0f, false, 0.8f, 0.0f, 1, 0, 0.0f, 0.0f },

            // Expressive Synth Strings & Brass (4)
            { "Orchestral 4-Octave Swell", SynthGenre::RnB, SynthCategory::Strings, "Massive 4-oscillator -12/0/+12/+24 cinematic string section",
              WT::LushString, WT::SuperSaw, 0.34f, 12, 6.0f, 4, 24.0f, 88.0f, 1, 4.0f, 500.0f, 0.0f, 20.0f, 18.0f, 1, 12.0f, 0, 4400.0f, 0.12f, 18.0f, 50.0f,
              0.38f, 1.20f, 0.88f, 1.20f, 0.42f, 1.00f, 0.62f, 1.05f, 2.2f, 10.0f, 0, 0, 48.0f, 20.0f, 58.0f, 18.0f, false, 0.0f,
              0, 0.0f, 95.0f, 0, 68.0f, -40.0f, WT::LushString, -12, -4.0f, 64.0f, 40.0f, 0.0f, WT::LushString, 24, 5.0f, 38.0f, 0.0f, true, 0.35f, 18.0f, 2, 0, 18.0f, 0.0f },
            { "Analog Juno Brass",   SynthGenre::Afrobeats, SynthCategory::Strings, "Classic 80s PWM poly-brass with rich chorus & warm filter swell",
              WT::AnalogSaw, WT::PulseSquare, 0.40f, 0, 6.0f, 3, 18.0f, 70.0f, 1, 4.0f, 400.0f, 0.0f, 20.0f, 20.0f, 0, 8.0f, 4, 1850.0f, 0.24f, 56.0f, 65.0f,
              0.045f, 0.72f, 0.82f, 0.42f, 0.065f, 0.52f, 0.46f, 0.38f, 2.6f, 8.0f, 0, 0, 56.0f, 12.0f, 26.0f, 44.0f, false, 0.0f,
              1, 56.0f, 100.0f, 0, 52.0f, -26.0f, WT::AnalogSaw, -12, 0.0f, 42.0f, 26.0f, 0.0f, WT::PureSine, 0, 0.0f, 0.0f, 0.0f, false, 0.75f, 16.0f, 1, 0, 0.0f, 0.0f },
            { "Lo-Fi Mellotron Strings", SynthGenre::Trap, SynthCategory::Strings, "Vintage tape-warbled Mellotron strings with Lo-Fi grit & vinyl hiss",
              WT::LushString, WT::HollowFlute, 0.36f, 0, -6.0f, 3, 20.0f, 64.0f, 0, 6.0f, 450.0f, 0.0f, 20.0f, 10.0f, 0, 38.0f, 3, 1550.0f, 0.34f, 14.0f, 60.0f,
              0.22f, 0.90f, 0.84f, 0.75f, 0.24f, 0.75f, 0.56f, 0.70f, 1.4f, 30.0f, 0, 0, 16.0f, 14.0f, 32.0f, 58.0f, false, 0.0f,
              0, 0.0f, 100.0f, 0, 48.0f, -24.0f, WT::LushString, 12, 8.0f, 34.0f, 24.0f, 0.0f, WT::PureSine, 0, 0.0f, 0.0f, 0.0f, false, 0.45f, 18.0f, 1, 0, 0.0f, 64.0f },
            { "Dark Drill Pizzicato", SynthGenre::Trap, SynthCategory::Strings, "Dry menacing Comb+ pizzicato string pluck with woody bow-snap",
              WT::LushString, WT::AnalogSaw, 0.34f, 0, 0.0f, 2, 12.0f, 44.0f, 1, 14.0f, 90.0f, 4.0f, 12.0f, 14.0f, 2, 6.0f, 6, 3200.0f, 0.62f, 42.0f, 90.0f,
              0.001f, 0.22f, 0.0f, 0.16f, 0.001f, 0.14f, 0.0f, 0.12f, 1.0f, 0.0f, 0, 0, 0.0f, 12.0f, 14.0f, 30.0f, false, 0.0f,
              0, 0.0f, 100.0f, 0, 36.0f, -18.0f, WT::WoodyMarimba, 0, 0.0f, 64.0f, 18.0f, 34.0f, WT::WarmSub, -12, 0.0f, 30.0f, 0.0f, false, 0.5f, 0.0f, 1, 0, 0.0f, 18.0f }
        };

        std::vector<SynthPreset> out;
        out.reserve(std::size(specs) / 3 + 42);
        // Curate original bank to keep only the most distinct 1/3rd (32 classics) and eliminate same-y filler
        for (size_t i = 0; i < std::size(specs); i += 3) {
            if (std::string(specs[i].name) == "Piercing Trap Glide") continue;
            out.push_back(buildPreset(specs[i]));
        }

        auto addModernPreset = [&](const PresetSpec& spec,
                                   float lfoSync, float lfo2Sync,
                                   float envToWarp, float filterDriveDb) {
            auto p = buildPreset(spec);
            p.params["lfo_sync"] = lfoSync;
            p.params["lfo2_sync"] = lfo2Sync;
            p.params["env_to_warp"] = envToWarp;
            p.params["filter_drive"] = filterDriveDb;
            out.push_back(std::move(p));
        };

        // Vital / Serum-inspired high-movement & timbre-morphing showcase presets
        addModernPreset(
            { "Serum Wobble Arp", SynthGenre::Trap, SynthCategory::Leads,
              "Tempo-synced Saw-Down filter pump with LFO2 Hard Sync warp sweep & drive",
              WT::AnalogSaw, WT::PulseSquare, 0.35f, 0, 8.0f, 4, 26.0f, 75.0f, 3, 28.0f, 220.0f, 0.0f, 20.0f, 35.0f, 2, 10.0f, 4, 900.0f, 0.52f, 55.0f, 70.0f,
              0.002f, 0.45f, 0.85f, 0.22f, 0.002f, 0.28f, 0.35f, 0.20f, 4.0f, 72.0f, 1, 2, 24.0f, 26.0f, 18.0f, 55.0f, false, 0.0f,
              3, 55.0f, 100.0f, 0, 48.0f, -20.0f, WT::SuperSaw, 12, 0.0f, 32.0f, 20.0f, 0.0f, WT::PureSine, -12, 0.0f, 35.0f, 0.0f, false, 2.0f, 68.0f, 5, 0, 22.0f, 0.0f },
            1.0f, 1.0f, 42.0f, 9.5f);

        addModernPreset(
            { "Vital Wavefold Lead", SynthGenre::Trap, SynthCategory::Leads,
              "Aggressive Env->Wavefold + Cross-FM metallic bite with LFO2 Resonance motion",
              WT::WarmTriangle, WT::MetallicFM, 0.42f, 7, 0.0f, 3, 18.0f, 65.0f, 4, 48.0f, 180.0f, 2.0f, 18.0f, 20.0f, 2, 8.0f, 4, 1800.0f, 0.44f, 68.0f, 80.0f,
              0.003f, 0.35f, 0.82f, 0.24f, 0.003f, 0.24f, 0.30f, 0.20f, 3.2f, 45.0f, 6, 0, 18.0f, 30.0f, 22.0f, 64.0f, true, 55.0f,
              2, 62.0f, 100.0f, 1, 65.0f, 0.0f, WT::PulseSquare, -12, 0.0f, 38.0f, 0.0f, 0.0f, WT::PureSine, 0, 0.0f, 0.0f, 0.0f, false, 1.5f, 52.0f, 7, 1, 35.0f, 0.0f },
            0.0f, 1.0f, 78.0f, 12.0f);

        addModernPreset(
            { "Cyber Comb Pluck", SynthGenre::Afrobeats, SynthCategory::Plucks,
              "Resonant Comb+ sci-fi pluck with Ring Mod, fast pitch snap & LFO Warp shimmer",
              WT::ElectricTine, WT::MetallicFM, 0.50f, 12, 0.0f, 2, 14.0f, 58.0f, 5, 36.0f, 95.0f, 7.0f, 14.0f, 12.0f, 3, 18.0f, 6, 2600.0f, 0.68f, 52.0f, 90.0f,
              0.001f, 0.28f, 0.0f, 0.24f, 0.001f, 0.18f, 0.0f, 0.18f, 6.0f, 58.0f, 5, 1, 20.0f, 36.0f, 28.0f, 32.0f, false, 0.0f,
              4, 48.0f, 100.0f, 2, 58.0f, 0.0f, WT::WoodyMarimba, 0, 0.0f, 46.0f, 0.0f, 42.0f, WT::PureSine, 12, 0.0f, 28.0f, 0.0f, true, 2.0f, 45.0f, 3, 0, 18.0f, 0.0f },
            1.0f, 0.0f, 65.0f, 6.0f);

        addModernPreset(
            { "Neuro Morph Pad", SynthGenre::RnB, SynthCategory::Pads,
              "Evolving dual-LFO Asym Bend & Filter morphing pad with phaser & wide space",
              WT::SuperSaw, WT::LushString, 0.45f, 0, 10.0f, 5, 34.0f, 92.0f, 2, 18.0f, 900.0f, 0.0f, 20.0f, 18.0f, 1, 24.0f, 4, 1400.0f, 0.42f, 38.0f, 60.0f,
              0.42f, 1.40f, 0.86f, 1.35f, 0.55f, 1.20f, 0.50f, 1.15f, 0.35f, 65.0f, 5, 0, 52.0f, 34.0f, 62.0f, 40.0f, false, 0.0f,
              4, 52.0f, 95.0f, 0, 62.0f, -35.0f, WT::HollowFlute, 12, 6.0f, 44.0f, 35.0f, 0.0f, WT::LushString, -12, -5.0f, 38.0f, 0.0f, false, 0.22f, 62.0f, 1, 1, 58.0f, 0.0f },
            0.0f, 0.0f, 35.0f, 5.0f);

        addModernPreset(
            { "Acid Sync Screamer", SynthGenre::Trap, SynthCategory::Leads,
              "Monophonic Hard-Sync screaming lead with heavy Filter Drive & resonant squelch",
              WT::AnalogSaw, WT::AnalogSaw, 0.20f, 12, 0.0f, 2, 12.0f, 40.0f, 1, 20.0f, 140.0f, 0.0f, 15.0f, 28.0f, 2, 6.0f, 4, 850.0f, 0.78f, 88.0f, 85.0f,
              0.002f, 0.30f, 0.78f, 0.16f, 0.002f, 0.20f, 0.25f, 0.16f, 4.0f, 55.0f, 5, 2, 10.0f, 22.0f, 14.0f, 75.0f, true, 75.0f,
              3, 68.0f, 100.0f, 0, 35.0f, 0.0f, WT::WarmSub, -12, 0.0f, 52.0f, 0.0f, 0.0f, WT::PureSine, 0, 0.0f, 0.0f, 0.0f, false, 2.0f, 40.0f, 7, 0, 28.0f, 0.0f },
            1.0f, 1.0f, 82.0f, 15.0f);

        addModernPreset(
            { "Hyper PWM Brass", SynthGenre::Afrobeats, SynthCategory::Strings,
              "Massive 5-voice Unison PWM synth brass with Env->Warp punch & bright Ladder",
              WT::PulseSquare, WT::SuperSaw, 0.38f, 0, 7.0f, 5, 28.0f, 84.0f, 1, 10.0f, 320.0f, 1.0f, 22.0f, 24.0f, 0, 8.0f, 4, 2100.0f, 0.28f, 62.0f, 70.0f,
              0.025f, 0.55f, 0.86f, 0.38f, 0.032f, 0.42f, 0.48f, 0.32f, 2.0f, 42.0f, 5, 0, 48.0f, 18.0f, 32.0f, 48.0f, false, 0.0f,
              1, 58.0f, 100.0f, 0, 56.0f, -28.0f, WT::AnalogSaw, -12, 0.0f, 48.0f, 28.0f, 0.0f, WT::SuperSaw, 12, 4.0f, 32.0f, 0.0f, false, 0.65f, 24.0f, 1, 0, 14.0f, 0.0f },
            0.0f, 0.0f, 55.0f, 7.5f);

        // =================================================================
        // EXPANDED SIGNATURE BANK (20 Distinct New Timbres using 32 Wavetables)
        // =================================================================
        const PresetSpec expandedSpecs[] = {
            // Acoustic & World Plucks
            { "Golden Celtic Harp",   SynthGenre::RnB, SynthCategory::Plucks, "Crisp plucked concert harp with shimmering delay",
              WT::HarpPluck, WT::CrystalGlass, 0.26f, 12, 3.0f, 2, 8.0f, 58.0f, 1, 12.0f, 140.0f, 0.0f, 15.0f, 0.0f, 0, 6.0f, 0, 4800.0f, 0.14f, 34.0f, 75.0f,
              0.001f, 0.62f, 0.0f, 0.58f, 0.001f, 0.32f, 0.0f, 0.32f, 1.2f, 6.0f, 0, 0, 14.0f, 32.0f, 44.0f, 12.0f, false, 0.0f },
            { "Lagos Kalimba",        SynthGenre::Afrobeats, SynthCategory::Plucks, "Authentic hollow thumb-piano tine with woody knock",
              WT::KalimbaTine, WT::WoodyMarimba, 0.32f, 0, 0.0f, 1, 4.0f, 30.0f, 2, 18.0f, 80.0f, 0.0f, 12.0f, 0.0f, 0, 8.0f, 0, 4200.0f, 0.18f, 30.0f, 70.0f,
              0.001f, 0.38f, 0.0f, 0.34f, 0.001f, 0.20f, 0.0f, 0.20f, 1.0f, 4.0f, 0, 0, 6.0f, 24.0f, 26.0f, 18.0f, false, 0.0f },
            { "Nylon Guitar Pluck",   SynthGenre::Afrobeats, SynthCategory::Plucks, "Warm fingerpicked nylon acoustic guitar",
              WT::AcousticPluck, WT::WarmTriangle, 0.24f, 0, 0.0f, 2, 6.0f, 42.0f, 0, 8.0f, 90.0f, 0.0f, 15.0f, 0.0f, 0, 5.0f, 0, 3400.0f, 0.15f, 36.0f, 65.0f,
              0.002f, 0.52f, 0.04f, 0.40f, 0.002f, 0.26f, 0.05f, 0.25f, 0.8f, 4.0f, 0, 0, 10.0f, 18.0f, 28.0f, 22.0f, false, 0.0f },
            { "Mumbai Sitar Lead",    SynthGenre::Trap, SynthCategory::Leads, "Hypnotic buzzing sitar with expressive mono glide",
              WT::SitarTwang, WT::MetallicFM, 0.28f, 0, 4.0f, 2, 10.0f, 48.0f, 2, 22.0f, 180.0f, 0.0f, 15.0f, 0.0f, 0, 10.0f, 3, 2400.0f, 0.34f, 32.0f, 70.0f,
              0.003f, 0.55f, 0.48f, 0.35f, 0.003f, 0.35f, 0.22f, 0.30f, 4.5f, 14.0f, 0, 0, 8.0f, 36.0f, 32.0f, 28.0f, true, 65.0f },

            // Keys & Organs
            { "DX7 Crystal Rhodes",   SynthGenre::RnB, SynthCategory::Keys, "Iconic 80s FM tine electric piano with glassy bell attack",
              WT::FmRhodes, WT::ElectricTine, 0.30f, 0, 3.0f, 2, 8.0f, 52.0f, 2, 28.0f, 140.0f, 0.0f, 15.0f, 0.0f, 0, 4.0f, 0, 5400.0f, 0.10f, 24.0f, 70.0f,
              0.002f, 1.15f, 0.35f, 0.55f, 0.002f, 0.45f, 0.20f, 0.40f, 3.2f, 10.0f, 0, 0, 44.0f, 18.0f, 32.0f, 14.0f, false, 0.0f },
            { "Funky D6 Clavinet",    SynthGenre::Afrobeats, SynthCategory::Keys, "Snappy nasal funk clavinet with punchy filter bite",
              WT::Clavinet, WT::PulseSquare, 0.22f, 0, 0.0f, 1, 0.0f, 20.0f, 1, 14.0f, 70.0f, 0.0f, 10.0f, 0.0f, 0, 4.0f, 0, 2600.0f, 0.32f, 52.0f, 80.0f,
              0.001f, 0.26f, 0.12f, 0.14f, 0.001f, 0.16f, 0.08f, 0.12f, 1.0f, 4.0f, 0, 0, 8.0f, 10.0f, 12.0f, 38.0f, false, 0.0f },
            { "Cathedral Pipe Organ", SynthGenre::Trap, SynthCategory::Keys, "Massive Gothic pipe organ with full harmonic mixtures",
              WT::PipeOrgan, WT::DarkOrgan, 0.36f, 12, 4.0f, 3, 12.0f, 72.0f, 0, 4.0f, 400.0f, 0.0f, 20.0f, 28.0f, 1, 10.0f, 0, 4200.0f, 0.12f, 10.0f, 55.0f,
              0.020f, 0.40f, 0.94f, 0.55f, 0.020f, 0.30f, 0.85f, 0.45f, 0.6f, 6.0f, 0, 0, 24.0f, 12.0f, 68.0f, 24.0f, false, 0.0f },
            { "Juno Tape Poly",       SynthGenre::RnB, SynthCategory::Keys, "Nostalgic warm analog tape poly synth with lush chorus",
              WT::TapeSynth, WT::AnalogSaw, 0.28f, 0, 5.0f, 3, 14.0f, 68.0f, 0, 4.0f, 300.0f, 0.0f, 20.0f, 14.0f, 0, 14.0f, 0, 2400.0f, 0.20f, 32.0f, 60.0f,
              0.008f, 0.65f, 0.58f, 0.48f, 0.008f, 0.42f, 0.30f, 0.40f, 1.4f, 12.0f, 0, 0, 58.0f, 16.0f, 34.0f, 42.0f, false, 0.0f },

            // Choirs & Vocal Pads
            { "Angel Choir Ah-Ee",    SynthGenre::RnB, SynthCategory::Pads, "LFO-morphing Ah-to-Ee ethereal vocal choir ensemble",
              WT::ChoirEnsemble, WT::VocalFormantEe, 0.48f, 0, 4.0f, 5, 22.0f, 88.0f, 0, 4.0f, 600.0f, 0.0f, 20.0f, 10.0f, 1, 14.0f, 0, 3600.0f, 0.14f, 16.0f, 50.0f,
              0.38f, 1.20f, 0.90f, 1.40f, 0.42f, 1.00f, 0.65f, 1.20f, 0.45f, 52.0f, 3, 0, 46.0f, 24.0f, 74.0f, 16.0f, false, 0.0f },
            { "Heavenly Sopranos",    SynthGenre::Trap, SynthCategory::Pads, "High-register shimmering soprano choir for dark melodies",
              WT::VocalFormantEe, WT::ChoirEnsemble, 0.40f, 12, 5.0f, 4, 20.0f, 84.0f, 1, 8.0f, 500.0f, 0.0f, 20.0f, 0.0f, 1, 18.0f, 2, 320.0f, 0.16f, 14.0f, 50.0f,
              0.32f, 1.10f, 0.86f, 1.30f, 0.35f, 0.90f, 0.55f, 1.10f, 0.65f, 36.0f, 3, 0, 38.0f, 32.0f, 72.0f, 12.0f, false, 0.0f },
            { "Velvet Tape Pad",      SynthGenre::Afrobeats, SynthCategory::Pads, "Warm lo-fi tape synth pad with gentle flutter",
              WT::TapeSynth, WT::WarmTriangle, 0.36f, 0, 6.0f, 4, 18.0f, 78.0f, 0, 4.0f, 450.0f, 0.0f, 20.0f, 16.0f, 0, 22.0f, 0, 1500.0f, 0.16f, 20.0f, 50.0f,
              0.34f, 1.15f, 0.84f, 1.25f, 0.38f, 0.95f, 0.52f, 1.10f, 0.85f, 18.0f, 0, 0, 52.0f, 22.0f, 54.0f, 48.0f, false, 0.0f },

            // Strings & Brass
            { "Solo Bowed Cello",     SynthGenre::RnB, SynthCategory::Strings, "Expressive warm bowed cello with natural vibrato",
              WT::BowedCello, WT::LushString, 0.24f, 0, 0.0f, 2, 10.0f, 45.0f, 0, 4.0f, 400.0f, 0.0f, 20.0f, 18.0f, 0, 8.0f, 0, 2200.0f, 0.18f, 22.0f, 55.0f,
              0.14f, 0.85f, 0.86f, 0.52f, 0.16f, 0.65f, 0.58f, 0.45f, 5.2f, 12.0f, 0, 0, 18.0f, 12.0f, 42.0f, 26.0f, true, 40.0f },
            { "Cinematic Cello Ens",  SynthGenre::Trap, SynthCategory::Strings, "Wide dramatic low-string ensemble for movie-score trap",
              WT::BowedCello, WT::BowedCello, 0.42f, -12, 6.0f, 5, 24.0f, 86.0f, 0, 6.0f, 500.0f, 0.0f, 20.0f, 24.0f, 0, 10.0f, 1, 1800.0f, 0.20f, 24.0f, 50.0f,
              0.24f, 1.00f, 0.88f, 0.95f, 0.28f, 0.85f, 0.60f, 0.85f, 1.8f, 10.0f, 0, 0, 36.0f, 14.0f, 56.0f, 30.0f, false, 0.0f },
            { "Stadium Brass Stab",   SynthGenre::Trap, SynthCategory::Strings, "Punchy blaring orchestral brass hit with fast swell",
              WT::BrassHorn, WT::AnalogSaw, 0.34f, -12, 4.0f, 4, 22.0f, 78.0f, 0, 8.0f, 200.0f, 0.0f, 15.0f, 26.0f, 0, 6.0f, 0, 2800.0f, 0.24f, 56.0f, 70.0f,
              0.028f, 0.42f, 0.78f, 0.32f, 0.035f, 0.34f, 0.48f, 0.28f, 1.2f, 6.0f, 0, 0, 24.0f, 14.0f, 38.0f, 46.0f, false, 0.0f },
            { "Warm Horn Section",    SynthGenre::Afrobeats, SynthCategory::Strings, "Smooth soulful horn stabs for Afrobeats & R&B hooks",
              WT::BrassHorn, WT::TapeSynth, 0.30f, 0, 4.0f, 3, 16.0f, 68.0f, 0, 6.0f, 250.0f, 0.0f, 15.0f, 14.0f, 0, 8.0f, 0, 2200.0f, 0.20f, 42.0f, 65.0f,
              0.035f, 0.48f, 0.76f, 0.34f, 0.045f, 0.38f, 0.44f, 0.30f, 3.8f, 10.0f, 0, 0, 28.0f, 16.0f, 36.0f, 34.0f, false, 0.0f },

            // Bells, Crystals & Experimental
            { "Frozen Crystal Bell",  SynthGenre::Trap, SynthCategory::Plucks, "Sparkling prime-harmonic crystal glass bell with long tail",
              WT::CrystalGlass, WT::GlassyBell, 0.40f, 12, 4.0f, 3, 12.0f, 74.0f, 4, 34.0f, 220.0f, 0.0f, 15.0f, 0.0f, 3, 12.0f, 0, 6800.0f, 0.14f, 28.0f, 75.0f,
              0.001f, 0.85f, 0.0f, 0.95f, 0.001f, 0.42f, 0.0f, 0.55f, 1.4f, 10.0f, 0, 0, 22.0f, 42.0f, 62.0f, 8.0f, false, 0.0f },
            { "Temple Metallic Gong", SynthGenre::Trap, SynthCategory::Pads, "Dark resonant metallic gong swell for intros & drops",
              WT::MetallicGong, WT::MetallicFM, 0.46f, -12, 8.0f, 4, 24.0f, 88.0f, 2, 48.0f, 650.0f, 0.0f, 20.0f, 18.0f, 2, 16.0f, 3, 1600.0f, 0.38f, 30.0f, 60.0f,
              0.015f, 1.80f, 0.18f, 2.20f, 0.020f, 1.20f, 0.25f, 1.60f, 0.35f, 34.0f, 1, 0, 32.0f, 38.0f, 78.0f, 32.0f, false, 0.0f },

            // Acid, Growl & Leads
            { "303 Acid Squelch",     SynthGenre::Trap, SynthCategory::Leads, "Classic resonant 303 acid lead with snappy filter envelope",
              WT::AcidSquelch, WT::AnalogSaw, 0.22f, 0, 0.0f, 1, 0.0f, 15.0f, 0, 10.0f, 120.0f, 0.0f, 12.0f, 22.0f, 0, 4.0f, 1, 780.0f, 0.72f, 78.0f, 85.0f,
              0.001f, 0.28f, 0.35f, 0.12f, 0.001f, 0.18f, 0.10f, 0.12f, 2.0f, 10.0f, 1, 0, 0.0f, 24.0f, 14.0f, 62.0f, true, 55.0f },
            { "Neuro Sub Growl",      SynthGenre::Trap, SynthCategory::Leads, "Heavy vocal-growl bass lead with sub weight & grit",
              WT::SubGrowl, WT::GrittyReese, 0.38f, 0, 6.0f, 3, 18.0f, 62.0f, 1, 24.0f, 220.0f, 0.0f, 15.0f, 45.0f, 2, 10.0f, 1, 920.0f, 0.52f, 64.0f, 70.0f,
              0.004f, 0.45f, 0.76f, 0.20f, 0.004f, 0.32f, 0.35f, 0.18f, 1.6f, 42.0f, 1, 0, 18.0f, 12.0f, 14.0f, 72.0f, true, 48.0f },
            { "Silky Brass Lead",     SynthGenre::RnB, SynthCategory::Leads, "Smooth mono horn-synth lead with expressive portamento",
              WT::BrassHorn, WT::HollowFlute, 0.32f, 0, 4.0f, 2, 10.0f, 52.0f, 0, 6.0f, 240.0f, 0.0f, 15.0f, 0.0f, 0, 6.0f, 0, 2900.0f, 0.22f, 36.0f, 65.0f,
              0.012f, 0.50f, 0.80f, 0.32f, 0.016f, 0.38f, 0.45f, 0.28f, 4.8f, 14.0f, 0, 0, 24.0f, 26.0f, 34.0f, 24.0f, true, 52.0f },

            // =================================================================
            // DYSTOPIAN CINEMATIC TRAP / R&B (Yeat / Don Toliver / James Blake / 2077 / Astroworld)
            // =================================================================
            { "2077 Dystopia Brass",  SynthGenre::Trap, SynthCategory::Strings, "Massive Blade Runner / Cyberpunk detuned brass swell with sub weight",
              WT::BrassHorn, WT::GrittyReese, 0.42f, -12, 8.0f, 5, 34.0f, 92.0f, 1, 14.0f, 420.0f, 0.0f, 20.0f, 42.0f, 2, 14.0f, 1, 1450.0f, 0.34f, 68.0f, 60.0f,
              0.18f, 0.90f, 0.86f, 1.10f, 0.24f, 0.75f, 0.52f, 0.95f, 0.45f, 28.0f, 1, 0, 42.0f, 26.0f, 76.0f, 58.0f, false, 0.0f },
            { "Astroworld Cave Pad",  SynthGenre::Trap, SynthCategory::Pads, "Cavernous dark psychedelic Travis Scott pad with swirling phaser & reverb",
              WT::TapeSynth, WT::ChoirEnsemble, 0.48f, -12, 7.0f, 5, 30.0f, 95.0f, 0, 8.0f, 650.0f, 0.0f, 20.0f, 24.0f, 0, 22.0f, 0, 1250.0f, 0.26f, 26.0f, 50.0f,
              0.42f, 1.50f, 0.88f, 1.85f, 0.48f, 1.25f, 0.55f, 1.60f, 0.32f, 46.0f, 1, 0, 56.0f, 38.0f, 84.0f, 46.0f, false, 0.0f },
            { "Yeat Rage Bell",       SynthGenre::Trap, SynthCategory::Plucks, "Aggressive metallic FM + Comb-resonated dystopian rage bell",
              WT::MetallicGong, WT::CrystalGlass, 0.44f, 12, 6.0f, 3, 18.0f, 72.0f, 2, 68.0f, 220.0f, 0.0f, 15.0f, 16.0f, 3, 14.0f, 6, 2200.0f, 0.72f, 42.0f, 95.0f,
              0.001f, 0.68f, 0.02f, 0.72f, 0.001f, 0.36f, 0.0f, 0.48f, 1.8f, 12.0f, 0, 0, 18.0f, 36.0f, 54.0f, 42.0f, false, 0.0f },
            { "James Blake Choir",    SynthGenre::RnB, SynthCategory::Pads, "Haunting fragile pitch-drifting vocal choir with deep sub resonance",
              WT::VocalFormantOo, WT::VocalFormantEe, 0.46f, 0, 5.0f, 5, 24.0f, 88.0f, 0, 4.0f, 550.0f, 0.0f, 20.0f, 32.0f, 1, 16.0f, 0, 2100.0f, 0.16f, 18.0f, 50.0f,
              0.28f, 1.20f, 0.90f, 1.45f, 0.34f, 1.00f, 0.62f, 1.25f, 0.62f, 44.0f, 3, 0, 48.0f, 22.0f, 78.0f, 26.0f, false, 0.0f },
            { "Don Toliver Drift",    SynthGenre::RnB, SynthCategory::Keys, "Wavy detuned lo-fi tape keys drenched in space & chorus",
              WT::TapeSynth, WT::FmRhodes, 0.36f, 0, 11.0f, 4, 26.0f, 82.0f, 1, 14.0f, 280.0f, 0.0f, 18.0f, 18.0f, 0, 28.0f, 0, 1850.0f, 0.22f, 30.0f, 60.0f,
              0.010f, 0.95f, 0.44f, 0.78f, 0.012f, 0.55f, 0.24f, 0.60f, 1.15f, 26.0f, 0, 0, 62.0f, 34.0f, 68.0f, 54.0f, false, 0.0f },
            { "Future Toxic Arp",     SynthGenre::Trap, SynthCategory::Plucks, "Dark hypnotic comb-resonated plucked string for Future-style loops",
              WT::AcousticPluck, WT::SitarTwang, 0.38f, 0, 5.0f, 2, 12.0f, 60.0f, 2, 24.0f, 140.0f, 0.0f, 14.0f, 10.0f, 2, 12.0f, 6, 1950.0f, 0.64f, 48.0f, 92.0f,
              0.001f, 0.34f, 0.0f, 0.32f, 0.001f, 0.20f, 0.0f, 0.22f, 1.4f, 10.0f, 0, 0, 14.0f, 40.0f, 42.0f, 36.0f, false, 0.0f },
            { "Cyberpunk Sub Swell",  SynthGenre::Trap, SynthCategory::Leads, "Gargantuan dystopian growling reese-sub with slow filter opening",
              WT::SubGrowl, WT::AcidSquelch, 0.44f, -12, 9.0f, 4, 28.0f, 76.0f, 1, 18.0f, 320.0f, 0.0f, 18.0f, 58.0f, 2, 14.0f, 1, 680.0f, 0.54f, 62.0f, 65.0f,
              0.12f, 0.80f, 0.88f, 0.48f, 0.18f, 0.65f, 0.42f, 0.40f, 0.55f, 38.0f, 1, 0, 28.0f, 14.0f, 36.0f, 74.0f, true, 85.0f },
            { "Physical Glass Harp",  SynthGenre::RnB, SynthCategory::Plucks, "Physically-modeled waveguide glass harp with airy transient exciter",
              WT::HarpPluck, WT::CrystalGlass, 0.42f, 12, 3.0f, 2, 10.0f, 68.0f, 4, 20.0f, 160.0f, 0.0f, 12.0f, 0.0f, 1, 24.0f, 6, 3200.0f, 0.78f, 34.0f, 98.0f,
              0.001f, 0.78f, 0.0f, 0.88f, 0.001f, 0.42f, 0.0f, 0.52f, 1.2f, 8.0f, 0, 0, 22.0f, 38.0f, 68.0f, 14.0f, false, 0.0f },
            { "Dystopian Cello Drone",SynthGenre::Trap, SynthCategory::Strings, "Dark bowed cello + pipe organ cinematic drone for intros & bridges",
              WT::BowedCello, WT::PipeOrgan, 0.44f, -12, 6.0f, 5, 26.0f, 90.0f, 0, 6.0f, 550.0f, 0.0f, 20.0f, 30.0f, 2, 16.0f, 1, 1350.0f, 0.24f, 22.0f, 55.0f,
              0.38f, 1.40f, 0.90f, 1.65f, 0.44f, 1.20f, 0.58f, 1.45f, 0.42f, 24.0f, 1, 0, 44.0f, 24.0f, 80.0f, 40.0f, false, 0.0f },
            { "Neon Siren Lead",      SynthGenre::Trap, SynthCategory::Leads, "Wailing cyberpunk mono siren lead with glide, vibrato & huge delay",
              WT::AcidSquelch, WT::VocalFormantEe, 0.38f, 0, 5.0f, 3, 18.0f, 70.0f, 2, 26.0f, 220.0f, 0.0f, 15.0f, 12.0f, 3, 12.0f, 3, 1850.0f, 0.48f, 44.0f, 75.0f,
              0.025f, 0.55f, 0.86f, 0.48f, 0.030f, 0.42f, 0.52f, 0.40f, 5.4f, 18.0f, 0, 0, 28.0f, 48.0f, 66.0f, 44.0f, true, 110.0f },

            // =================================================================
            // WAVETABLE SCANNING & PHYSICAL MODELING SHOWCASE (+6)
            // =================================================================
            { "WT Morphing Prism",    SynthGenre::RnB, SynthCategory::Pads, "Continuous multi-frame wavetable scan from Glass -> Choir -> Brass",
              WT::CrystalGlass, WT::BrassHorn, 0.50f, 0, 6.0f, 5, 24.0f, 92.0f, 1, 14.0f, 500.0f, 0.0f, 20.0f, 14.0f, 1, 18.0f, 0, 3400.0f, 0.24f, 28.0f, 60.0f,
              0.28f, 1.30f, 0.88f, 1.50f, 0.32f, 1.10f, 0.60f, 1.35f, 0.42f, 82.0f, 3, 0, 48.0f, 32.0f, 74.0f, 22.0f, false, 0.0f },
            { "WT Alien Vowel Bass",  SynthGenre::Trap, SynthCategory::Leads, "Talking wavetable scan from SubGrowl -> FormantEe with heavy bite",
              WT::SubGrowl, WT::VocalFormantEe, 0.48f, -12, 4.0f, 3, 16.0f, 62.0f, 2, 28.0f, 200.0f, 0.0f, 16.0f, 46.0f, 2, 10.0f, 1, 1100.0f, 0.56f, 64.0f, 75.0f,
              0.004f, 0.45f, 0.80f, 0.22f, 0.004f, 0.30f, 0.35f, 0.20f, 2.2f, 76.0f, 3, 0, 22.0f, 14.0f, 24.0f, 68.0f, true, 60.0f },
            { "Phys Plucked Koto",    SynthGenre::Afrobeats, SynthCategory::Plucks, "Karplus-Strong physical waveguide koto string with organic pluck exciter",
              WT::SitarTwang, WT::HarpPluck, 0.40f, 0, 2.0f, 2, 8.0f, 56.0f, 1, 16.0f, 100.0f, 0.0f, 12.0f, 0.0f, 1, 22.0f, 6, 2600.0f, 0.80f, 38.0f, 96.0f,
              0.001f, 0.56f, 0.0f, 0.64f, 0.001f, 0.28f, 0.0f, 0.36f, 1.2f, 8.0f, 0, 0, 14.0f, 28.0f, 48.0f, 16.0f, false, 0.0f },
            { "Phys Bowed Glass Tube",SynthGenre::RnB, SynthCategory::Strings, "Hollow negative-comb physical glass tube resonance with airy bow breath",
              WT::HollowFlute, WT::CrystalGlass, 0.45f, 0, 4.0f, 3, 14.0f, 76.0f, 0, 10.0f, 420.0f, 0.0f, 18.0f, 0.0f, 1, 32.0f, 7, 2200.0f, 0.76f, 24.0f, 96.0f,
              0.18f, 1.10f, 0.84f, 1.15f, 0.22f, 0.85f, 0.58f, 0.95f, 3.8f, 14.0f, 0, 0, 32.0f, 28.0f, 72.0f, 12.0f, false, 0.0f },
            { "Phys Steel Marimba",   SynthGenre::Afrobeats, SynthCategory::Plucks, "Physical waveguide mallet percussion with woody knock & metallic ring",
              WT::WoodyMarimba, WT::KalimbaTine, 0.36f, 0, 0.0f, 1, 4.0f, 40.0f, 2, 24.0f, 75.0f, 0.0f, 10.0f, 0.0f, 1, 28.0f, 6, 3100.0f, 0.74f, 42.0f, 96.0f,
              0.001f, 0.34f, 0.0f, 0.32f, 0.001f, 0.18f, 0.0f, 0.20f, 1.0f, 6.0f, 0, 0, 8.0f, 24.0f, 34.0f, 14.0f, false, 0.0f },
            { "WT Cyber Riser Sweep", SynthGenre::Trap, SynthCategory::Pads, "Dramatic scanning wavetable tension sweep from AnalogSaw -> MetallicGong",
              WT::AnalogSaw, WT::MetallicGong, 0.50f, 12, 12.0f, 5, 38.0f, 96.0f, 2, 42.0f, 900.0f, 0.0f, 20.0f, 22.0f, 2, 24.0f, 3, 1800.0f, 0.52f, 48.0f, 70.0f,
              0.65f, 1.80f, 0.92f, 1.90f, 0.75f, 1.50f, 0.68f, 1.65f, 0.25f, 90.0f, 3, 0, 44.0f, 42.0f, 82.0f, 48.0f, false, 0.0f }
        };

        for (const auto& spec : expandedSpecs) {
            out.push_back(buildPreset(spec));
        }

        return out;
    }();
    return presets;
}

} // namespace angeldaw
