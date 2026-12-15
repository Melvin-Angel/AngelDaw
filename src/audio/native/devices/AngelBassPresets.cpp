#include "AngelBassPresets.h"

namespace angeldaw {

namespace {

struct BassPresetSpec {
    const char* name;
    SynthGenre genre;
    SynthCategory cat;
    const char* desc;
    int flavor;     // 0:808, 1:Log Drum, 2:Sub/Moog, 3:Reese
    float punch;
    float decayMs;
    float drive;
    int driveMode;  // 0:Warm Tube, 1:Tape Sat, 2:Hard Clip, 3:Wavefold
    float toneHz;
    float fltEnvAmt;
    float width;
    float reeseMotion;
    float glideMs;
    float subBoost;
    bool subOctave;

    // 4-Oscillator & Filter parameters
    int osc1Wave = 0;         // 0..2
    float osc1Level = 100.0f; // 0..100
    int osc2Wave = 0;         // 0..4
    float osc2Semi = 0.0f;    // -12..24
    float osc2Level = 0.0f;   // 0..100
    float osc2Pwm = 50.0f;    // 0..100
    int osc3Mode = 0;         // 0..4
    float osc3Level = 0.0f;   // 0..100
    float osc3DecayMs = 40.0f;// 8..260
    int osc4Wave = 0;         // 0..3
    int osc4Semi = 0;         // 0..3 -> 0/+7/+12/-12
    float osc4Level = 0.0f;   // 0..100
    int filterMode = 1;       // 0..4 -> LP12/LP24/WarmLadder/Acid303/BP12
    float filterRes = 0.12f;  // 0.0..0.90
    float bassChorus = 0.0f;  // 0..100
};

SynthPreset buildBassPreset(const BassPresetSpec& s) {
    SynthPreset p;
    p.name = s.name;
    p.genre = s.genre;
    p.category = s.cat;
    p.description = s.desc;
    p.params = {
        { "punch",          s.punch },
        { "decay",          s.decayMs },
        { "drive",          s.drive },
        { "drive_mode",     static_cast<float>(s.driveMode) },
        { "tone",           s.toneHz },
        { "filter_env_amt", s.fltEnvAmt },
        { "width",          s.width },
        { "reese_motion",   s.reeseMotion },
        { "glide_ms",       s.glideMs },
        { "flavor",         static_cast<float>(s.flavor) },
        { "sub_boost",      s.subBoost },
        { "sub_octave",     s.subOctave ? 1.0f : 0.0f },
        { "osc1_wave",      static_cast<float>(s.osc1Wave) },
        { "osc1_level",     s.osc1Level },
        { "osc2_wave",      static_cast<float>(s.osc2Wave) },
        { "osc2_semi",      s.osc2Semi },
        { "osc2_level",     s.osc2Level },
        { "osc2_pwm",       s.osc2Pwm },
        { "osc3_mode",      static_cast<float>(s.osc3Mode) },
        { "osc3_level",     s.osc3Level },
        { "osc3_decay_ms",  s.osc3DecayMs },
        { "osc4_wave",      static_cast<float>(s.osc4Wave) },
        { "osc4_semi",      static_cast<float>(s.osc4Semi) },
        { "osc4_level",     s.osc4Level },
        { "filter_mode",    static_cast<float>(s.filterMode) },
        { "filter_res",     s.filterRes },
        { "bass_chorus",    s.bassChorus },
        { "output_gain",    0.0f }
    };
    return p;
}

} // namespace

const std::vector<SynthPreset>& getAngelBassPresets() {
    static const std::vector<SynthPreset> presets = []() {
        const BassPresetSpec specs[] = {
            // =================================================================
            // 808 (14 Presets: 8 Classic + 6 Hybrid 808s)
            // =================================================================
            { "Spinzy Punch 808",    SynthGenre::Trap, SynthCategory::Bass808, "Hard-hitting trap 808 with crisp pitch punch & tube bite",
              0, 76.0f, 1050.0f, 38.0f, 0, 2400.0f, 35.0f, 0.0f, 0.0f, 26.0f, 48.0f, false,
              0, 100.0f, 0, 0.0f, 12.0f, 50.0f, 0, 18.0f, 22.0f, 0, 0, 0.0f, 1, 0.10f, 0.0f },
            { "Zay Clean 808",       SynthGenre::Trap, SynthCategory::Bass808, "Ultra-clean pure sine sub 808 that sits in any mix",
              0, 36.0f, 900.0f, 4.0f, 0, 720.0f, 10.0f, 0.0f, 0.0f, 18.0f, 68.0f, false,
              0, 100.0f, 0, 0.0f, 0.0f, 50.0f, 0, 8.0f, 14.0f, 0, 0, 0.0f, 1, 0.05f, 0.0f },
            { "Distorted Rage 808",  SynthGenre::Trap, SynthCategory::Bass808, "Blown-out wavefolded rage 808 with aggressive fuzz harmonics",
              0, 84.0f, 1350.0f, 88.0f, 3, 7500.0f, 60.0f, 10.0f, 0.0f, 35.0f, 45.0f, false,
              1, 100.0f, 1, 0.0f, 35.0f, 50.0f, 1, 25.0f, 28.0f, 2, 2, 18.0f, 1, 0.22f, 0.0f },
            { "Long Glide Sub 808",  SynthGenre::Trap, SynthCategory::Bass808, "3.2-second sustaining sub 808 tailored for FL-style slides",
              0, 42.0f, 3200.0f, 22.0f, 1, 1300.0f, 15.0f, 0.0f, 0.0f, 115.0f, 75.0f, false,
              0, 100.0f, 0, 0.0f, 10.0f, 50.0f, 0, 10.0f, 18.0f, 0, 0, 0.0f, 2, 0.08f, 0.0f },
            { "Warm Tape 808",       SynthGenre::RnB,  SynthCategory::Bass808, "Warm tape-saturated 808 with smooth rounded low-pass tail",
              0, 30.0f, 1450.0f, 48.0f, 1, 950.0f, 20.0f, 0.0f, 0.0f, 32.0f, 58.0f, false,
              2, 100.0f, 0, 0.0f, 14.0f, 50.0f, 0, 0.0f, 20.0f, 0, 0, 0.0f, 2, 0.14f, 0.0f },
            { "Short Bouncy 808",    SynthGenre::Trap, SynthCategory::Bass808, "Ultra-tight 220 ms punchy 808 for fast bouncy grooves",
              0, 92.0f, 220.0f, 32.0f, 2, 2800.0f, 45.0f, 0.0f, 0.0f, 12.0f, 35.0f, false,
              0, 100.0f, 0, 0.0f, 15.0f, 50.0f, 0, 28.0f, 16.0f, 0, 0, 0.0f, 1, 0.12f, 0.0f },
            { "Dark Saturated 808",  SynthGenre::Trap, SynthCategory::Bass808, "Heavy hard-clipped club 808 with midrange presence",
              0, 66.0f, 1700.0f, 72.0f, 2, 3200.0f, 40.0f, 6.0f, 0.0f, 40.0f, 60.0f, false,
              1, 100.0f, 2, 0.0f, 24.0f, 42.0f, 0, 16.0f, 20.0f, 0, 0, 0.0f, 1, 0.18f, 0.0f },
            { "Soft R&B 808",        SynthGenre::RnB,  SynthCategory::Bass808, "Gentle pillowy sub 808 with minimal click for late-night R&B",
              0, 12.0f, 1300.0f, 8.0f, 0, 560.0f, 5.0f, 0.0f, 0.0f, 48.0f, 82.0f, false,
              0, 100.0f, 0, 0.0f, 0.0f, 50.0f, 0, 0.0f, 18.0f, 0, 0, 0.0f, 2, 0.06f, 0.0f },

            // Hybrid 808s (+6)
            { "Click-Top Drill 808", SynthGenre::Trap, SynthCategory::Bass808, "Razor-sharp UK drill 808 with snappy transient click & long slide",
              0, 86.0f, 1600.0f, 52.0f, 2, 4200.0f, 48.0f, 8.0f, 0.0f, 92.0f, 58.0f, false,
              0, 100.0f, 1, 12.0f, 18.0f, 50.0f, 1, 68.0f, 14.0f, 1, 0, 12.0f, 1, 0.16f, 0.0f },
            { "Fifth-Stack Rage 808", SynthGenre::Trap, SynthCategory::Bass808, "Massive power-chord 808 with +7 fifth harmonic stack & wavefold grit",
              0, 80.0f, 1400.0f, 82.0f, 3, 6400.0f, 55.0f, 18.0f, 0.0f, 38.0f, 52.0f, false,
              1, 100.0f, 1, 7.0f, 48.0f, 50.0f, 2, 32.0f, 26.0f, 2, 1, 55.0f, 1, 0.24f, 12.0f },
            { "Pluck-Knock Trap 808", SynthGenre::Trap, SynthCategory::Bass808, "Hybrid woody-pluck transient layered over a booming trap sub",
              0, 88.0f, 980.0f, 34.0f, 0, 3100.0f, 65.0f, 4.0f, 0.0f, 24.0f, 62.0f, false,
              0, 100.0f, 3, 12.0f, 22.0f, 50.0f, 2, 74.0f, 48.0f, 0, 0, 0.0f, 2, 0.20f, 0.0f },
            { "Sub-Octave Earthquake 808", SynthGenre::Trap, SynthCategory::Bass808, "Seismic dual-octave 808 with -12 sub weight and warm tube bloom",
              0, 62.0f, 2400.0f, 44.0f, 0, 1450.0f, 28.0f, 0.0f, 0.0f, 45.0f, 88.0f, true,
              2, 100.0f, 0, -12.0f, 42.0f, 50.0f, 0, 22.0f, 24.0f, 0, 3, 64.0f, 2, 0.12f, 0.0f },
            { "Hard-Clip Phonk Cowbell 808", SynthGenre::Trap, SynthCategory::Bass808, "Memphis phonk 808 with metallic FM transient bite & hard clipping",
              0, 78.0f, 1150.0f, 90.0f, 2, 5800.0f, 52.0f, 12.0f, 0.0f, 22.0f, 46.0f, false,
              1, 100.0f, 2, 7.0f, 32.0f, 32.0f, 3, 72.0f, 68.0f, 2, 1, 28.0f, 0, 0.28f, 0.0f },
            { "Clean Afrobeats Round 808", SynthGenre::Afrobeats, SynthCategory::Bass808, "Bouncy melodic Afrobeats 808 with soft woody attack and round sub",
              0, 44.0f, 860.0f, 16.0f, 1, 1150.0f, 25.0f, 0.0f, 0.0f, 30.0f, 72.0f, false,
              0, 100.0f, 0, 0.0f, 18.0f, 50.0f, 2, 26.0f, 34.0f, 0, 0, 0.0f, 2, 0.10f, 0.0f },

            // =================================================================
            // LOG DRUM (12 Presets: 6 Classic + 6 Amapiano & Afro Log Drums)
            // =================================================================
            { "Classic Amapiano Log",SynthGenre::Afrobeats, SynthCategory::LogDrum, "Authentic Amapiano woody FM knock + sub tail",
              1, 66.0f, 520.0f, 24.0f, 0, 2400.0f, 60.0f, 0.0f, 0.0f, 18.0f, 55.0f, false,
              0, 100.0f, 0, 0.0f, 16.0f, 50.0f, 2, 48.0f, 58.0f, 0, 0, 0.0f, 1, 0.16f, 0.0f },
            { "Deep Woody Log Drum", SynthGenre::Afrobeats, SynthCategory::LogDrum, "Hollow dry short knock with resonant midrange bite",
              1, 58.0f, 240.0f, 8.0f, 0, 1200.0f, 85.0f, 0.0f, 0.0f, 12.0f, 65.0f, false,
              0, 100.0f, 0, 0.0f, 10.0f, 50.0f, 2, 62.0f, 44.0f, 0, 0, 0.0f, 2, 0.24f, 0.0f },
            { "Bouncy Lagos Log",    SynthGenre::Afrobeats, SynthCategory::LogDrum, "Bright snappy Afrobeats bounce log drum",
              1, 95.0f, 410.0f, 42.0f, 1, 5600.0f, 95.0f, 6.0f, 0.0f, 20.0f, 25.0f, false,
              0, 100.0f, 3, 12.0f, 24.0f, 50.0f, 1, 54.0f, 36.0f, 1, 2, 18.0f, 0, 0.20f, 0.0f },
            { "Punchy Afro Knock",   SynthGenre::Afrobeats, SynthCategory::LogDrum, "Hard transient knock with tight clipped midrange",
              1, 88.0f, 320.0f, 46.0f, 2, 3400.0f, 75.0f, 0.0f, 0.0f, 10.0f, 45.0f, false,
              0, 100.0f, 1, 0.0f, 20.0f, 50.0f, 1, 66.0f, 28.0f, 0, 0, 0.0f, 1, 0.18f, 0.0f },
            { "Soft Muted Log",      SynthGenre::Afrobeats, SynthCategory::LogDrum, "Warm muted sub-log for laid-back grooves",
              1, 34.0f, 480.0f, 12.0f, 1, 900.0f, 30.0f, 0.0f, 0.0f, 25.0f, 70.0f, false,
              2, 100.0f, 0, 0.0f, 12.0f, 50.0f, 2, 30.0f, 64.0f, 0, 0, 0.0f, 2, 0.12f, 0.0f },
            { "Heavy Club Log",      SynthGenre::Afrobeats, SynthCategory::LogDrum, "Club-ready hard-clipped log drum with sub-octave weight",
              1, 74.0f, 820.0f, 76.0f, 2, 3800.0f, 75.0f, 10.0f, 0.0f, 20.0f, 82.0f, true,
              1, 100.0f, 1, 0.0f, 30.0f, 50.0f, 2, 58.0f, 52.0f, 0, 3, 45.0f, 1, 0.22f, 0.0f },

            // Amapiano & Afro Log Drums (+6)
            { "Layered Amapiano Log-Sub", SynthGenre::Afrobeats, SynthCategory::LogDrum, "Stacked woody log knock over a deep sustaining sub-octave bed",
              1, 72.0f, 760.0f, 30.0f, 0, 2600.0f, 68.0f, 4.0f, 0.0f, 16.0f, 78.0f, true,
              0, 100.0f, 0, 0.0f, 28.0f, 50.0f, 2, 70.0f, 62.0f, 0, 3, 52.0f, 2, 0.18f, 0.0f },
            { "Afro Rubber Finger Bass", SynthGenre::Afrobeats, SynthCategory::LogDrum, "Rubbery melodic finger-bass pluck with warm ladder filter snap",
              1, 52.0f, 460.0f, 18.0f, 1, 1650.0f, 72.0f, 6.0f, 0.0f, 28.0f, 58.0f, false,
              2, 100.0f, 3, 0.0f, 44.0f, 45.0f, 0, 36.0f, 38.0f, 1, 0, 22.0f, 2, 0.26f, 10.0f },
            { "Private School Soft Log", SynthGenre::Afrobeats, SynthCategory::LogDrum, "Silky Private School Amapiano log with gentle jazz-club warmth",
              1, 42.0f, 620.0f, 14.0f, 1, 1150.0f, 42.0f, 8.0f, 0.0f, 22.0f, 68.0f, false,
              0, 100.0f, 0, 12.0f, 16.0f, 50.0f, 2, 42.0f, 78.0f, 0, 0, 12.0f, 2, 0.14f, 14.0f },
            { "Sgija Hard Overdrive Log", SynthGenre::Afrobeats, SynthCategory::LogDrum, "Aggressive Sgija-style overdriven log drum with fierce midrange bark",
              1, 92.0f, 580.0f, 86.0f, 2, 4600.0f, 88.0f, 12.0f, 0.0f, 14.0f, 64.0f, false,
              1, 100.0f, 1, 7.0f, 42.0f, 50.0f, 3, 76.0f, 46.0f, 2, 2, 34.0f, 1, 0.28f, 0.0f },
            { "Double-Knock Perc Log", SynthGenre::Afrobeats, SynthCategory::LogDrum, "Dual-transient percussive log drum built for syncopated rolls",
              1, 96.0f, 290.0f, 36.0f, 0, 3900.0f, 92.0f, 6.0f, 0.0f, 8.0f, 42.0f, false,
              0, 100.0f, 4, 12.0f, 30.0f, 50.0f, 4, 82.0f, 26.0f, 1, 2, 24.0f, 0, 0.22f, 0.0f },
            { "Deep Sub-Heavy Piano Log", SynthGenre::Afrobeats, SynthCategory::LogDrum, "Ultra-deep sub-focused Amapiano log that shakes club systems",
              1, 56.0f, 940.0f, 26.0f, 0, 1050.0f, 48.0f, 0.0f, 0.0f, 20.0f, 90.0f, true,
              0, 100.0f, 0, -12.0f, 34.0f, 50.0f, 2, 46.0f, 56.0f, 0, 3, 58.0f, 2, 0.15f, 0.0f },

            // =================================================================
            // SUB / MOOG (11 Presets: 5 Classic + 6 Sub / Moog / UKG / Acid)
            // =================================================================
            { "Toronto Warm Moog",   SynthGenre::RnB,       SynthCategory::SubMoog, "Snappy funk/R&B Moog pluck with expressive filter envelope",
              2, 65.0f, 1600.0f, 38.0f, 0, 420.0f, 90.0f, 8.0f, 0.0f, 45.0f, 55.0f, true,
              2, 100.0f, 1, 0.0f, 52.0f, 50.0f, 0, 14.0f, 24.0f, 1, 3, 35.0f, 2, 0.30f, 12.0f },
            { "Silky R&B Sub",       SynthGenre::RnB,       SynthCategory::SubMoog, "Smooth warm analog sub foundation",
              2, 20.0f, 2200.0f, 14.0f, 1, 620.0f, 20.0f, 0.0f, 0.0f, 65.0f, 70.0f, false,
              0, 100.0f, 0, 0.0f, 24.0f, 50.0f, 0, 0.0f, 20.0f, 0, 0, 0.0f, 2, 0.10f, 8.0f },
            { "Afro Round Sub",      SynthGenre::Afrobeats, SynthCategory::SubMoog, "Round melodic Afro bassline sub",
              2, 32.0f, 1400.0f, 22.0f, 0, 840.0f, 40.0f, 0.0f, 0.0f, 36.0f, 64.0f, false,
              0, 100.0f, 3, 0.0f, 28.0f, 50.0f, 0, 12.0f, 28.0f, 0, 0, 0.0f, 2, 0.14f, 0.0f },
            { "Creamy Glide Bass",   SynthGenre::RnB,       SynthCategory::SubMoog, "Bright growling tape-saturated legato saw-bass",
              2, 48.0f, 1900.0f, 62.0f, 1, 2400.0f, 55.0f, 14.0f, 0.0f, 120.0f, 52.0f, true,
              2, 100.0f, 1, 0.0f, 68.0f, 50.0f, 0, 10.0f, 22.0f, 1, 0, 32.0f, 2, 0.26f, 18.0f },
            { "Deep Sine Foundation",SynthGenre::RnB,       SynthCategory::SubMoog, "Pure 320 Hz clean sub weight with zero grit",
              2, 10.0f, 2400.0f, 0.0f, 0, 320.0f, 0.0f, 0.0f, 0.0f, 35.0f, 85.0f, false,
              0, 100.0f, 0, 0.0f, 0.0f, 50.0f, 0, 0.0f, 18.0f, 0, 0, 0.0f, 1, 0.04f, 0.0f },

            // Sub / Moog / UKG / Acid (+6)
            { "UKG Organ Donk Bass", SynthGenre::Trap,      SynthCategory::SubMoog, "Classic 2-step UK Garage FM organ bass with snappy percussive donk",
              2, 74.0f, 540.0f, 32.0f, 0, 2600.0f, 78.0f, 10.0f, 0.0f, 16.0f, 48.0f, false,
              0, 90.0f, 3, 12.0f, 64.0f, 50.0f, 3, 62.0f, 54.0f, 2, 1, 38.0f, 0, 0.28f, 16.0f },
            { "Acid 303 Squelch",    SynthGenre::Trap,      SynthCategory::SubMoog, "Resonant 303 acid bassline with liquid squelch & snappy glide",
              2, 68.0f, 780.0f, 64.0f, 2, 520.0f, 98.0f, 12.0f, 0.0f, 48.0f, 40.0f, false,
              1, 88.0f, 1, 0.0f, 78.0f, 50.0f, 1, 24.0f, 18.0f, 2, 0, 25.0f, 3, 0.78f, 0.0f },
            { "Juno Chorus R&B Bass", SynthGenre::RnB,      SynthCategory::SubMoog, "Lush 80s Juno-style PWM sub-bass bathed in wide analog chorus",
              2, 28.0f, 1850.0f, 20.0f, 1, 1350.0f, 38.0f, 36.0f, 0.0f, 42.0f, 62.0f, true,
              2, 100.0f, 2, 0.0f, 62.0f, 34.0f, 0, 0.0f, 24.0f, 1, 2, 28.0f, 2, 0.18f, 74.0f },
            { "Funky Envelope Slap Bass", SynthGenre::RnB,  SynthCategory::SubMoog, "Bouncy envelope-filtered funk bass with resonant slap pop",
              2, 82.0f, 680.0f, 36.0f, 0, 380.0f, 96.0f, 8.0f, 0.0f, 20.0f, 50.0f, false,
              2, 95.0f, 2, 0.0f, 70.0f, 28.0f, 1, 46.0f, 22.0f, 1, 2, 30.0f, 2, 0.56f, 14.0f },
            { "80s Synthwave Octave Bass", SynthGenre::RnB, SynthCategory::SubMoog, "Driving retro-wave saw & octave-stacked bass with warm tape sheen",
              2, 46.0f, 1100.0f, 44.0f, 1, 1950.0f, 62.0f, 26.0f, 0.0f, 18.0f, 58.0f, true,
              1, 100.0f, 1, 12.0f, 66.0f, 50.0f, 0, 18.0f, 20.0f, 1, 2, 54.0f, 2, 0.24f, 42.0f },
            { "Hollow Square Garage Bass", SynthGenre::Trap, SynthCategory::SubMoog, "Woody hollow-square UKG sub with tight pulse width & clean low end",
              2, 54.0f, 920.0f, 26.0f, 0, 1280.0f, 52.0f, 14.0f, 0.0f, 28.0f, 66.0f, false,
              0, 100.0f, 2, 0.0f, 74.0f, 50.0f, 2, 28.0f, 32.0f, 2, 0, 20.0f, 1, 0.22f, 22.0f },

            // =================================================================
            // REESE (11 Presets: 5 Classic + 6 Cinematic / Neuro Reeses)
            // =================================================================
            { "Dark Trap Reese",     SynthGenre::Trap, SynthCategory::Reese, "Sweeping resonant notch Reese with mono-safe sub",
              3, 28.0f, 2400.0f, 45.0f, 0, 2200.0f, 25.0f, 88.0f, 95.0f, 65.0f, 60.0f, true,
              1, 100.0f, 1, 0.0f, 64.0f, 50.0f, 0, 0.0f, 30.0f, 1, 0, 48.0f, 1, 0.28f, 32.0f },
            { "Wide Midnight Reese", SynthGenre::RnB,  SynthCategory::Reese, "Lush wide R&B Reese with gentle notch motion",
              3, 18.0f, 2600.0f, 26.0f, 1, 1250.0f, 15.0f, 84.0f, 45.0f, 80.0f, 58.0f, true,
              2, 100.0f, 1, 0.0f, 52.0f, 50.0f, 0, 0.0f, 30.0f, 1, 0, 42.0f, 2, 0.18f, 48.0f },
            { "Filtered R&B Reese",  SynthGenre::RnB,  SynthCategory::Reese, "Dark submerged slow-beating Reese",
              3, 16.0f, 2500.0f, 15.0f, 0, 420.0f, 10.0f, 55.0f, 20.0f, 70.0f, 66.0f, false,
              0, 100.0f, 1, 0.0f, 44.0f, 50.0f, 0, 0.0f, 30.0f, 0, 0, 28.0f, 2, 0.14f, 26.0f },
            { "Gritty Saw Reese",    SynthGenre::Trap, SynthCategory::Reese, "Aggressive wavefolded DnB/Trap Reese with intense stereo motion",
              3, 40.0f, 2200.0f, 84.0f, 3, 5200.0f, 45.0f, 96.0f, 75.0f, 55.0f, 52.0f, true,
              1, 100.0f, 1, 0.0f, 78.0f, 50.0f, 1, 18.0f, 28.0f, 2, 0, 62.0f, 1, 0.34f, 24.0f },
            { "Underwater Reese",    SynthGenre::RnB,  SynthCategory::Reese, "Moody low-passed Reese with subtle sweeping notch",
              3, 14.0f, 2800.0f, 22.0f, 1, 680.0f, 15.0f, 74.0f, 55.0f, 90.0f, 66.0f, false,
              0, 100.0f, 2, 0.0f, 48.0f, 42.0f, 0, 0.0f, 30.0f, 1, 0, 36.0f, 2, 0.20f, 38.0f },

            // Cinematic / Neuro Reeses (+6)
            { "Talking Formant Reese", SynthGenre::Trap, SynthCategory::Reese, "Vocal band-pass formant Reese with resonant neuro movement",
              3, 34.0f, 2400.0f, 68.0f, 3, 1650.0f, 62.0f, 82.0f, 88.0f, 60.0f, 56.0f, true,
              1, 95.0f, 4, 0.0f, 76.0f, 36.0f, 3, 22.0f, 45.0f, 2, 1, 46.0f, 4, 0.64f, 36.0f },
            { "Octave-Split Horror Reese", SynthGenre::Trap, SynthCategory::Reese, "Ominous cinematic Reese splitting sub-octave weight and +12 detuned screech",
              3, 22.0f, 3000.0f, 58.0f, 1, 2800.0f, 32.0f, 94.0f, 68.0f, 95.0f, 74.0f, true,
              2, 100.0f, 1, 12.0f, 72.0f, 50.0f, 0, 0.0f, 40.0f, 2, 2, 66.0f, 1, 0.30f, 52.0f },
            { "Wavefold Neuro Growl", SynthGenre::Trap, SynthCategory::Reese, "Heavy wavefolded neurofunk growl with snarling Acid303 resonance",
              3, 48.0f, 2100.0f, 94.0f, 3, 3800.0f, 72.0f, 86.0f, 92.0f, 48.0f, 50.0f, true,
              1, 100.0f, 4, 0.0f, 84.0f, 26.0f, 3, 34.0f, 38.0f, 3, 0, 68.0f, 3, 0.62f, 22.0f },
            { "Silky Chorus R&B Reese", SynthGenre::RnB, SynthCategory::Reese, "Velvety stereo-chorused R&B Reese that wraps gently around vocals",
              3, 14.0f, 2700.0f, 18.0f, 1, 1100.0f, 18.0f, 78.0f, 34.0f, 85.0f, 64.0f, false,
              0, 100.0f, 2, 0.0f, 54.0f, 38.0f, 0, 0.0f, 28.0f, 1, 0, 44.0f, 2, 0.16f, 82.0f },
            { "Hard-Sync Trap Reese", SynthGenre::Trap, SynthCategory::Reese, "Cutting hard-sync trap Reese with aggressive upper-mid bite",
              3, 52.0f, 2000.0f, 74.0f, 2, 4400.0f, 58.0f, 76.0f, 64.0f, 52.0f, 54.0f, true,
              1, 100.0f, 4, 7.0f, 74.0f, 40.0f, 1, 28.0f, 26.0f, 2, 1, 52.0f, 1, 0.38f, 18.0f },
            { "Minimal Mono-Punch Reese", SynthGenre::Trap, SynthCategory::Reese, "Tight club-focused mono Reese with punchy attack and zero phase wash",
              3, 64.0f, 1800.0f, 42.0f, 0, 1650.0f, 44.0f, 14.0f, 38.0f, 40.0f, 72.0f, false,
              2, 100.0f, 1, 0.0f, 58.0f, 50.0f, 0, 26.0f, 22.0f, 1, 0, 32.0f, 2, 0.22f, 0.0f }
        };

        std::vector<SynthPreset> out;
        out.reserve(std::size(specs) + 6);
        for (const auto& s : specs) {
            out.push_back(buildBassPreset(s));
        }

        auto addModernBass = [&](const BassPresetSpec& spec,
                                 float fmGrit, float lfoRate, float lfoSync,
                                 float lfoDepth, float lfoTarget, float lfoShape) {
            auto p = buildBassPreset(spec);
            p.params["fm_grit"] = fmGrit;
            p.params["mod_lfo_rate"] = lfoRate;
            p.params["mod_lfo_sync"] = lfoSync;
            p.params["mod_lfo_depth"] = lfoDepth;
            p.params["mod_lfo_target"] = lfoTarget;
            p.params["mod_lfo_shape"] = lfoShape;
            out.push_back(std::move(p));
        };

        // Vital / Serum-inspired modulated bass showcase presets
        addModernBass(
            { "Serum Wobble Sub", SynthGenre::Trap, SynthCategory::SubMoog,
              "Tempo-synced Saw-Down wobble filter bass with Acid 303 bite & sub octave",
              2, 42.0f, 1800.0f, 52.0f, 1, 780.0f, 38.0f, 35.0f, 0.0f, 32.0f, 68.0f, true,
              1, 100.0f, 1, 0.0f, 75.0f, 45.0f, 0, 0.0f, 30.0f, 1, 0, 55.0f, 3, 0.58f, 24.0f },
            28.0f, 4.0f, 1.0f, 82.0f, 0.0f, 2.0f);

        addModernBass(
            { "Neuro Reese Morph", SynthGenre::Trap, SynthCategory::Reese,
              "Aggressive FM Grit + LFO Notch Sweep neurofunk Reese with mono-safe sub",
              3, 38.0f, 2400.0f, 76.0f, 3, 3200.0f, 55.0f, 92.0f, 65.0f, 55.0f, 58.0f, true,
              1, 100.0f, 4, 0.0f, 82.0f, 35.0f, 3, 24.0f, 32.0f, 3, 0, 74.0f, 1, 0.44f, 28.0f },
            68.0f, 1.5f, 1.0f, 86.0f, 2.0f, 0.0f);

        addModernBass(
            { "FM Growl Bass", SynthGenre::Trap, SynthCategory::Reese,
              "Snarling LFO-modulated FM Grit & Wavefold growl bass with talking midrange",
              3, 45.0f, 2100.0f, 88.0f, 3, 2400.0f, 68.0f, 74.0f, 52.0f, 42.0f, 52.0f, true,
              1, 95.0f, 4, 0.0f, 86.0f, 28.0f, 1, 20.0f, 28.0f, 3, 0, 82.0f, 4, 0.62f, 20.0f },
            55.0f, 3.0f, 1.0f, 90.0f, 1.0f, 1.0f);

        addModernBass(
            { "Acid 303 Squelch", SynthGenre::Trap, SynthCategory::SubMoog,
              "Classic screaming 303 acid bass with LFO PWM morph & resonant filter snap",
              2, 56.0f, 950.0f, 64.0f, 2, 620.0f, 88.0f, 22.0f, 0.0f, 48.0f, 58.0f, false,
              1, 90.0f, 1, 0.0f, 88.0f, 42.0f, 0, 0.0f, 24.0f, 0, 0, 30.0f, 3, 0.78f, 16.0f },
            18.0f, 2.0f, 1.0f, 76.0f, 3.0f, 0.0f);

        addModernBass(
            { "Cyber Donk 808", SynthGenre::Afrobeats, SynthCategory::Bass808,
              "Punchy Organ-Donk FM knock 808 with Wavefold grit & tight club decay",
              0, 82.0f, 1050.0f, 68.0f, 3, 2800.0f, 44.0f, 18.0f, 0.0f, 30.0f, 74.0f, false,
              0, 100.0f, 3, 12.0f, 48.0f, 0.0f, 4, 78.0f, 42.0f, 3, 2, 34.0f, 2, 0.28f, 12.0f },
            42.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f);

        addModernBass(
            { "Liquid Pitch Wobble", SynthGenre::RnB, SynthCategory::SubMoog,
              "Warm Ladder sub with subtle LFO pitch wobble & silky >120 Hz stereo chorus",
              2, 26.0f, 1900.0f, 32.0f, 1, 1350.0f, 28.0f, 68.0f, 20.0f, 65.0f, 66.0f, false,
              2, 100.0f, 2, 0.0f, 62.0f, 35.0f, 0, 0.0f, 30.0f, 1, 0, 44.0f, 2, 0.24f, 68.0f },
            12.0f, 3.5f, 0.0f, 22.0f, 4.0f, 0.0f);

        return out;
    }();
    return presets;
}

} // namespace angeldaw
