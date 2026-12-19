# AngelSynth & AngelBass — Deep DSP & Preset Audit Dump

> **Updated Note (2026-12-19):** This legacy snapshot predates the latest upgrades. Current live codebase features **32 wavetables** + lock-free `UserWavetableSlot` (`.wav` import), **4-oscillator hybrid engines** with Osc 2–4 unison params, **138 `AngelSynth` presets**, **54 `AngelBass` presets**, shared `SynthModMatrix` (16 routes) + `SynthMseg` (16 breakpoints), built-in `SynthArpeggiator`, and `AngelBass` `split_band_drive` / `clipper_ceiling_db` / `phase_lock_attack`.

This document is a complete, verbatim, read-only DSP and factory preset audit of `SynthWavetableBank`, `SynthDspModules`, `AngelSynthDevice`, and `AngelBassDevice`. All formulas, constants, ranges, clamps, and preset parameters are transcribed directly from the C++ source.

---

## 1. Wavetable Bank (`SynthWavetableBank`)

Source:
- `src/audio/native/synths/SynthWavetableBank.h` (lines 1–65)
- `src/audio/native/synths/SynthWavetableBank.cpp` (lines 1–263)

### 1.1 Architecture & Mip-Map Parameters
- **Number of tables (`kNumTables`)**: `16` (`WavetableId::PureSine = 0` through `WavetableId::GrittyReese = 15`; `.h:8-26, 34`)
- **Table size (`kTableSize`)**: `2048` samples per cycle + `1` guard sample (`dst[2048] = dst[0]`) for branchless linear interpolation (`.h:35, 61-62`, `.cpp:224`).
- **Number of mip-map bands (`kNumMipBands`)**: `8` (`.h:36`).
- **Max harmonics per mip band (`kBandMaxHarmonics`)** (`.cpp:11-13`):
  - Band 0: `256`
  - Band 1: `128`
  - Band 2: `64`
  - Band 3: `32`
  - Band 4: `16`
  - Band 5: `8`
  - Band 6: `4`
  - Band 7: `2`
- **Mip-band frequency selection** (`SynthWavetableBank::sample`, `.cpp:228-237`):
  ```cpp
  const float nyquistSafe = std::max(1000.0f, sampleRate * 0.45f);
  const float maxHarmAllowed = nyquistSafe / std::max(20.0f, freqHz);
  int band = 0;
  while (band < kNumMipBands - 1 && static_cast<float>(kBandMaxHarmonics[band]) > maxHarmAllowed) {
      ++band;
  }
  ```
  At `sampleRate = 44100 Hz` (`nyquistSafe = 19845 Hz`), the split frequencies (`19845 / maxHarm`) are:
  - Band 0 (`256`): `<= 77.52 Hz`
  - Band 1 (`128`): `77.52 – 155.04 Hz`
  - Band 2 (`64`): `155.04 – 310.08 Hz`
  - Band 3 (`32`): `310.08 – 620.16 Hz`
  - Band 4 (`16`): `620.16 – 1240.31 Hz`
  - Band 5 (`8`): `1240.31 – 2480.63 Hz`
  - Band 6 (`4`): `2480.63 – 4961.25 Hz`
  - Band 7 (`2`): `> 4961.25 Hz`
- **Phase wrapping & linear interpolation** (`.cpp:239-246`):
  ```cpp
  float p = phase01 - std::floor(phase01);
  if (p < 0.0f) p += 1.0f;
  const float fPos = p * static_cast<float>(kTableSize);
  const int i0 = static_cast<int>(fPos) & (kTableSize - 1);
  const float frac = fPos - std::floor(fPos);
  return tbl[i0] + frac * (tbl[i0 + 1] - tbl[i0]);
  ```
- **Morphing** (`SynthWavetableBank::sampleMorphed`, `.cpp:249-261`):
  - `m = clamp(morph01, 0.0f, 1.0f)`
  - If `m <= 0.001f || idA == idB`: returns `sample(idA, ...)`
  - If `m >= 0.999f`: returns `sample(idB, ...)`
  - Otherwise: linear crossfade `a + m * (b - a)` (no equal-power curve, no RMS compensation).

### 1.2 Additive Synthesis, Gibbs Window, Phase Spread & Normalization
In `SynthWavetableBank::generateTable` (`.cpp:186-226`):
- For each `band` in `[0, 7]`, `h` in `[1, kBandMaxHarmonics[band]]`:
  - `amp = harmonicAmplitude(id, h)`; skipped if `abs(amp) < 1.0e-6f`.
  - **Gibbs window** (applied when `maxHarm > 4`, `.cpp:199-203`):
    ```cpp
    const float r = static_cast<float>(h) / static_cast<float>(maxHarm + 1);
    gibbs = 0.5f * (1.0f + std::cos(3.14159265f * r * r));
    ```
  - **Harmonic phase** (`harmonicPhase`, `.cpp:178-184`):
    - For `SuperSaw`, `LushString`, `GrittyReese`:
      ```cpp
      ph = static_cast<float>(std::fmod(static_cast<double>(h) * 1.61803398875, 1.0) * kTwoPi);
      ```
    - For all other 13 wavetables: `ph = 0.0f`.
  - **Sample accumulation** (`.cpp:207-210`):
    ```cpp
    theta = kTwoPi * h * i / 2048.0 + ph;
    dst[i] += (amp * gibbs) * sin(theta);
    ```
  - **Normalization** (`.cpp:213-224`):
    - **Peak normalization only** (no RMS scaling): finds `peak = max(|dst[i]|)` across `i in [0, 2047]`; if `peak > 1.0e-6f`, multiplies all samples by `0.95f / peak`. Sets `dst[2048] = dst[0]`.

### 1.3 Exact Harmonic Amplitude Formulas (`harmonicAmplitude`, `.cpp:49-176`)

| ID | Enum Name | Display Name | Exact Formula (`hf = float(h)`) |
|---|---|---|---|
| 0 | `PureSine` | Pure Sine | `h == 1 ? 1.0f : 0.0f` |
| 1 | `WarmTriangle` | Warm Triangle | `h % 2 == 0 ? 0.0f : (((h - 1) / 2 % 2 == 0) ? 1.0f : -1.0f) / (hf * hf)` |
| 2 | `AnalogSaw` | Analog Saw | `(1.0f / hf) * exp(-0.008f * hf)` |
| 3 | `PulseSquare` | Pulse / Square | `h % 2 == 1 ? (1.0f / pow(hf, 0.90f)) * exp(-0.003f * hf) : 0.0f` |
| 4 | `SuperSaw` | Super Saw | `(1.0f / pow(hf, 0.85f)) * (1.0f + 0.25f * sin(hf * 1.7f)) * exp(-0.004f * hf)` |
| 5 | `ElectricTine` | Electric Tine | `h=1: 1.0`, `h=2: 0.42`, `h=3: 0.18`, `h=4: 0.08`, `7<=h<=14: 0.12 * exp(-0.22 * (h - 7))`, else `0.0` |
| 6 | `GlassyBell` | Glassy Bell | `h=1: 0.78`, `h=2: 0.22`, `h=3: 0.48`, `h=5: 0.36`, `h=7: 0.30`, `h=11: 0.24`, `h=13: 0.18`, `h=17: 0.13`, else `0.0` |
| 7 | `WoodyMarimba` | Woody Marimba | `h=1: 1.0`, `h=2: 0.10`, `h=3: 0.08`, `h=4: 0.62`, `h=6: 0.10`, `h=9: 0.05`, else `0.0` |
| 8 | `VocalFormantAh` | Vocal Formant Ah | `(0.18f / hf) + 0.85f * (exp(-0.28f*(hf-5.5f)^2) + 0.78f*exp(-0.22f*(hf-8.5f)^2) + 0.28f*exp(-0.16f*(hf-15.0f)^2))` |
| 9 | `VocalFormantOo` | Vocal Formant Oo | `(0.15f / hf) + 0.85f * (exp(-0.45f*(hf-2.2f)^2) + 0.45f*exp(-0.28f*(hf-6.6f)^2))` |
| 10 | `LushString` | Lush String | `(1.0f / hf) * (h <= 12 ? (1.0f + 0.18f * cos(hf * 0.9f)) : 1.0f) * exp(-0.006f * hf)` |
| 11 | `DarkOrgan` | Dark Organ | `h=1: 1.0`, `h=2: 0.65`, `h=3: 0.45`, `h=4: 0.35`, `h=6: 0.18`, `h=8: 0.14`, else `0.0` |
| 12 | `HollowFlute` | Hollow Flute | `h=1: 1.0`, `h=2: 0.16`, `h=3: 0.28`, `h=5: 0.09`, `h=7: 0.03`, else `0.0` |
| 13 | `MetallicFM` | Metallic FM | `h=1: 0.7`, `2<=h<=24: (0.45f / sqrt(hf)) * (0.6f + 0.4f * cos(hf * 2.3f))`, `h>24: 0.05f / hf` |
| 14 | `WarmSub` | Warm Sub | `h=1: 1.0`, `h=2: 0.28`, `h=3: 0.12`, `h=4: 0.04`, else `0.0` |
| 15 | `GrittyReese` | Gritty Reese | `(1.0f / pow(hf, 0.74f)) * ((h >= 3 && h <= 24) ? 1.45f : 1.0f) * exp(-0.0035f * hf)` |

---

## 2. `AngelSynthDevice` DSP Architecture

Sources:
- `src/audio/native/devices/AngelSynthDevice.h` (lines 1–121)
- `src/audio/native/devices/AngelSynthDevice.cpp` (lines 1–598)
- `src/audio/native/synths/SynthDspModules.h` (lines 1–186)
- `src/audio/native/synths/SynthDspModules.cpp` (lines 1–560)

### 2.1 Polyphony, Voice Allocation & MIDI Handling
- **Max voices**: `kMaxVoices = 16` (`AngelSynthDevice.h:23`).
- **Note-on** (`handleNoteOn`, `.cpp:240-308`):
  - `freq = 440.0f * pow(2.0f, (midiNote - 69.0f) / 12.0f)` (`.cpp:11-13`).
  - **Mono/Legato mode** (`mono_legato >= 0.5f`): uses `voices_[0]`, deactivates `voices_[1..15]`. If `!wasActive || glideMs <= 0.5f`, snaps `currentFreqHz = freq`, resets `osc`, `subPhase`, `filterL/R`, triggers `ampEnv.noteOn()`, `fltEnv.noteOn()`, sets `pitchEnvLevel = 1.0f`, `fmEnvLevel = 1.0f`. Otherwise (legato slide) only updates `targetFreqHz = freq` without retriggering envelopes.
  - **Poly mode**: picks first `!v.active`, else steals oldest `v.age`. Sets `currentFreqHz = (glideMs > 1.0f && lastMonoFreqHz_ > 20.0) ? lastMonoFreqHz_ : freq`. Resets `osc`, `subPhase`, `filterL/R`, `lfo`, sets `pitchEnvLevel = 1.0f`, `fmEnvLevel = 1.0f`, triggers `ampEnv.noteOn()`, `fltEnv.noteOn()`.
  - `velocity = clamp(velocity, 0.05f, 1.0f)`.
- **Pitch bend** (`.cpp:369-371`): `pitchBendSemis_ = ((pitchWheelValue - 8192.0f) / 8192.0f) * 2.0f` (±2 semitones).
- **Sustain pedal** (`.cpp:372-381`): holds released voices until sustain off.
- **Note**: MIDI events are processed once at the start of `processNativeBlock` (block-rate, not sample-accurate offsets, `.cpp:362-391`).

### 2.2 Complete Parameter Table (`createParameterLayout`, `.cpp:21-153` & Constructor `.cpp:155-170`)

| # | Parameter ID | Display Name | Type | Min | Max | Step | Skew | Default | Smoothing (sec) |
|---|---|---|---|---|---|---|---|---|---|
| 1 | `macro_brightness` | Brightness | Float | 0.0 | 100.0 | 0.1 | 1.0 | 50.0 | 0.012 |
| 2 | `macro_shape` | Shape | Float | 0.0 | 100.0 | 0.1 | 1.0 | 50.0 | 0.012 |
| 3 | `macro_motion` | Motion | Float | 0.0 | 100.0 | 0.1 | 1.0 | 50.0 | 0.012 |
| 4 | `macro_texture` | Texture | Float | 0.0 | 100.0 | 0.1 | 1.0 | 50.0 | 0.012 |
| 5 | `macro_space` | Space | Float | 0.0 | 100.0 | 0.1 | 1.0 | 50.0 | 0.012 |
| 6 | `macro_warmth` | Warmth | Float | 0.0 | 100.0 | 0.1 | 1.0 | 50.0 | 0.012 |
| 7 | `osc_a_wave` | Osc A Wave | Choice (0..15) | 0 | 15 | 1 | — | 5 (`ElectricTine`) | None (block) |
| 8 | `osc_b_wave` | Osc B Wave | Choice (0..15) | 0 | 15 | 1 | — | 1 (`WarmTriangle`) | None (block) |
| 9 | `osc_morph` | Morph | Float | 0.0 | 1.0 | 0.005 | 1.0 | 0.22 | None (block) |
| 10 | `osc_unison` | Unison | Int | 1 | 5 | 1 | — | 2 | None (block) |
| 11 | `osc_detune` | Detune | Float | 0.0 | 100.0 | 0.1 | 1.0 | 12.0 | None (block) |
| 12 | `osc_spread` | Spread | Float | 0.0 | 100.0 | 0.1 | 1.0 | 55.0 | None (block) |
| 13 | `osc_b_semi` | Osc B Semi | Int | -24 | 24 | 1 | — | 0 | None (block) |
| 14 | `osc_b_detune` | Osc B Detune | Float | -50.0 | 50.0 | 0.5 | 1.0 | 0.0 | None (block) |
| 15 | `fm_ratio` | FM Ratio | Choice (0..8) | 0 | 8 | 1 | — | 3 (`2x`) | None (block) |
| 16 | `fm_depth` | FM Depth | Float | 0.0 | 100.0 | 0.1 | 1.0 | 16.0 | None (block) |
| 17 | `fm_decay_ms` | FM Decay | Float | 20.0 | 2000.0 | 1.0 | 0.4 | 400.0 | None (block) |
| 18 | `pitch_env_st` | Pitch Env | Float | -24.0 | 24.0 | 0.25 | 1.0 | 0.0 | None (block) |
| 19 | `pitch_env_ms` | Pitch Env ms | Float | 5.0 | 150.0 | 0.5 | 0.5 | 20.0 | None (block) |
| 20 | `sub_level` | Sub Level | Float | 0.0 | 100.0 | 0.1 | 1.0 | 15.0 | None (block) |
| 21 | `texture_mode` | Texture Mode | Choice (0..3) | 0 | 3 | 1 | — | 0 (`Vinyl Warmth`) | None (block) |
| 22 | `texture_level` | Texture Level | Float | 0.0 | 100.0 | 0.1 | 1.0 | 12.0 | None (block) |
| 23 | `filter_type` | Filter Type | Choice (0..5) | 0 | 5 | 1 | — | 4 (`Warm Ladder`) | None (block) |
| 24 | `filter_cutoff` | Cutoff | Float | 20.0 | 20000.0 | 1.0 | 0.28 | 3800.0 | 0.012 |
| 25 | `filter_res` | Resonance | Float | 0.0 | 0.95 | 0.005 | 1.0 | 0.12 | None (block) |
| 26 | `filter_env_amt` | Filter Env | Float | -100.0 | 100.0 | 0.5 | 1.0 | 28.0 | None (block) |
| 27 | `filter_key_track` | Key Track | Float | 0.0 | 100.0 | 0.1 | 1.0 | 50.0 | None (block) |
| 28 | `amp_attack` | Amp Attack | Float | 0.001 | 5.0 | 0.001 | 0.35 | 0.004 | None (block) |
| 29 | `amp_decay` | Amp Decay | Float | 0.001 | 5.0 | 0.001 | 0.35 | 0.65 | None (block) |
| 30 | `amp_sustain` | Amp Sustain | Float | 0.0 | 1.0 | 0.005 | 1.0 | 0.55 | None (block) |
| 31 | `amp_release` | Amp Release | Float | 0.001 | 5.0 | 0.001 | 0.35 | 0.45 | None (block) |
| 32 | `flt_attack` | Flt Attack | Float | 0.001 | 5.0 | 0.001 | 0.35 | 0.004 | None (block) |
| 33 | `flt_decay` | Flt Decay | Float | 0.001 | 5.0 | 0.001 | 0.35 | 0.45 | None (block) |
| 34 | `flt_sustain` | Flt Sustain | Float | 0.0 | 1.0 | 0.005 | 1.0 | 0.25 | None (block) |
| 35 | `flt_release` | Flt Release | Float | 0.001 | 5.0 | 0.001 | 0.35 | 0.35 | None (block) |
| 36 | `lfo_rate` | LFO Rate | Float | 0.05 | 20.0 | 0.01 | 0.4 | 1.8 | None (block) |
| 37 | `lfo_depth` | LFO Depth | Float | 0.0 | 100.0 | 0.1 | 1.0 | 10.0 | None (block) |
| 38 | `lfo_target` | LFO Target | Choice (0..4) | 0 | 4 | 1 | — | 0 (`Pitch`) | None (block) |
| 39 | `lfo_shape` | LFO Shape | Choice (0..3) | 0 | 3 | 1 | — | 0 (`Sine`) | None (block) |
| 40 | `fx_chorus` | Chorus | Float | 0.0 | 100.0 | 0.1 | 1.0 | 32.0 | None (block) |
| 41 | `fx_delay` | Delay | Float | 0.0 | 100.0 | 0.1 | 1.0 | 18.0 | None (block) |
| 42 | `fx_reverb` | Reverb | Float | 0.0 | 100.0 | 0.1 | 1.0 | 32.0 | None (block) |
| 43 | `fx_warmth` | Tape Warmth | Float | 0.0 | 100.0 | 0.1 | 1.0 | 24.0 | None (block) |
| 44 | `mono_legato` | Mono / Legato | Bool | false | true | — | — | false | None (block) |
| 45 | `glide_ms` | Glide | Float | 0.0 | 400.0 | 0.5 | 0.5 | 0.0 | None (block) |
| 46 | `master_gain` | Gain | Float | -24.0 | 12.0 | 0.1 | 1.0 | 0.0 | 0.010 |

Note: Smoothed parameters are sampled once per block (`getNext()` then `skip(numSamples - 1)`, `.cpp:438-455`).

### 2.3 Perform Macro Mappings (`.cpp:438-470`)
Each macro is normalized to bipolar `[-1.0, +1.0]` around `50.0`:
```cpp
mBright = (macro_brightness - 50.0f) / 50.0f;
mShape  = (macro_shape      - 50.0f) / 50.0f;
mMotion = (macro_motion     - 50.0f) / 50.0f;
mTex    = (macro_texture    - 50.0f) / 50.0f;
mSpace  = (macro_space      - 50.0f) / 50.0f;
mWarmth = (macro_warmth     - 50.0f) / 50.0f;
```
Effective parameter formulas:
- `effMorph   = clamp(baseMorph + mBright * 0.22f, 0.0f, 1.0f)`
- `effCutoff  = clamp(baseCutoff * pow(2.0f, mBright * 2.2f), 25.0f, 19500.0f)`
- `shapeScale = pow(2.0f, mShape * 1.4f)` (multiplies `amp_attack`, `amp_decay`, `amp_release`, `flt_attack`, `flt_decay`, `flt_release`; clamped to `[0.001, 5.0]` for attack and `[0.01, 5.0]` for decay/release)
- `effDetune  = clamp(baseDetune + mMotion * 0.18f, 0.0f, 1.0f)`
- `effLfo     = clamp(baseLfoDepth + mMotion * 0.25f, 0.0f, 1.0f)`
- `effTexLvl  = clamp(baseTexLvl + mTex * 0.25f, 0.0f, 1.0f)`
- `effFmDepth = clamp(baseFmDepth + mTex * 0.25f, 0.0f, 1.0f)`
- `effChorus  = clamp(baseChorus + mMotion * 0.30f, 0.0f, 1.0f)`
- `effDelay   = clamp(baseDelay + mSpace * 0.30f, 0.0f, 1.0f)`
- `effReverb  = clamp(baseReverb + mSpace * 0.35f, 0.0f, 1.0f)`
- `effWarmth  = clamp(baseWarmth + mWarmth * 0.38f, 0.0f, 1.0f)`
- `effDrift   = clamp(0.12f + effWarmth * 0.55f, 0.0f, 1.0f)`

### 2.4 `mutatePreset(uint32_t seed)` (`.cpp:322-346`)
Uses LCG `rng = rng * 1664525u + 1013904223u` producing `nextFloat() in [-1, 1]`. Nudges normalized APVTS values (clamped to `[0.05f, 0.95f]`):
- `osc_morph`: `±0.16`
- `fm_depth`: `±0.14`
- `fm_decay_ms`: `±0.14`
- `filter_cutoff`: `±0.14`
- `filter_res`: `±0.10`
- `macro_motion`: `±0.15`
- `macro_texture`: `±0.15`
- `macro_warmth`: `±0.15`

### 2.5 Per-Sample Voice Signal Flow (`.cpp:485-579`)

1. **Envelopes (`SynthAdsr`, `SynthDspModules.cpp:22-91`)**:
   - Attack: linear ramp `level_ += 1.0f / max(1.0f, attackSec * sr)` until `>= 1.0f`.
   - Decay: exponential `level_ = sustain_ + (level_ - sustain_) * exp(-4.5f / max(8.0f, decaySec * sr))`; transitions to Sustain when `abs(level_ - sustain_) < 1.0e-4f`.
   - Sustain: holds `sustain_`.
   - Release: exponential `level_ *= exp(-5.0f / max(8.0f, releaseSec * sr))`; transitions to Idle when `level_ < 1.0e-5f`.
   - If `!v.ampEnv.isActive()`, voice is deactivated (`v.active = false; break;`).

2. **Glide & Transient Envelopes** (`.cpp:473-477, 507-514`):
   - `glideCoeff = (glideMs > 0.5f) ? exp(-1.0f / (0.001f * glideMs * srF)) : 0.0f`
   - `currentFreqHz = targetFreqHz + (currentFreqHz - targetFreqHz) * glideCoeff`
   - `pitchEnvCoeff = exp(-4.5f / max(8.0f, 0.001f * pitchEnvMs * srF))`
   - `fmDecayCoeff  = exp(-4.5f / max(8.0f, 0.001f * fmDecayMs * srF))`
   - Per sample: `v.pitchEnvLevel *= pitchEnvCoeff; v.fmEnvLevel *= fmDecayCoeff;`

3. **LFO (`SynthLfo`, `SynthDspModules.cpp:96-138` & `AngelSynthDevice.cpp:516-571`)**:
   - Called with `tempoSync = false`, `rateHz` clamped to `[0.02, 40.0]`.
   - Shapes:
     - `0` (`Sine`): `sin(2*pi * p)`
     - `1` (`Triangle`): `1.0f - 4.0f * abs(p - 0.5f)`
     - `2` (`Saw Down`): `SynthLfo` returns `2.0f * p - 1.0f`, then `AngelSynthDevice` negates it (`lfoVal = -lfoVal`, `.cpp:517`).
     - `3` (`Sample & Hold`): updates on phase wrap using LCG `rngState_ = rngState_ * 1664525u + 1013904223u; shValue_ = int32_t(rngState_) / 2147483648.0f`.
   - Targets (`lfo_target`):
     - `0` (`Pitch`): `pitchMod = pow(2.0f, (lfoVal * effLfo * 0.45f) / 12.0f)` (up to ±0.45 semitones).
     - `1` (`Filter`): `cutoffMod *= pow(2.0f, lfoVal * effLfo * 1.5f)` (up to ±1.5 octaves).
     - `2` (`Pan`): `panMod = 0.5f * effLfo * lfoVal; fL *= (1.0f - max(0.0f, panMod)); fR *= (1.0f + min(0.0f, panMod));`
     - `3` (`Morph`): `voiceMorph = clamp(effMorph + lfoVal * effLfo * 0.50f, 0.0f, 1.0f)`.
     - `4` (`Tremolo`): `tremGain = clamp(1.0f - effLfo * 0.55f * (0.5f - 0.5f * lfoVal), 0.1f, 1.0f)`.

4. **Pitch Calculation** (`.cpp:519-532`):
   - `pitchMod *= pow(2.0f, (pitchEnvSt * v.pitchEnvLevel) / 12.0f)` (when `abs(pitchEnvSt) > 0.01f && v.pitchEnvLevel > 1.0e-4f`).
   - `freq = v.currentFreqHz * bendRatio * pitchMod`
   - `oscBPitchRatio = pow(2.0f, (oscBSemi + oscBDetune * 0.01f) / 12.0f)` (`.cpp:402`).

5. **Unison + 2-Op FM + Analog Drift Oscillator (`SynthUnisonOsc`, `SynthDspModules.cpp:271-370`)**:
   - Unison count `n = clamp(unisonVoices, 1, 5)`.
   - Initial phase spread on `reset(basePhase)`: `phases[i] = fmod(basePhase + i * 0.19f, 1.0f)`.
   - Detune offset table `kDetuneOffsets[n - 1][v]` (`.cpp:304-310`):
     - `n=1`: `{ 0.0 }`
     - `n=2`: `{ -0.5, 0.5 }`
     - `n=3`: `{ -1.0, 0.0, 1.0 }`
     - `n=4`: `{ -1.0, -0.33, 0.33, 1.0 }`
     - `n=5`: `{ -1.0, -0.5, 0.0, 0.5, 1.0 }`
   - `maxDetuneRatio = 0.032f * clamp(detune01, 0.0f, 1.0f)` (~55 cents max).
   - Analog drift (when `drift01 > 0.001f`):
     ```cpp
     driftStates_[v] = 0.9992f * driftStates_[v] + 0.0008f * noise; // LCG white [-1, 1]
     driftRatio = driftStates_[v] * drift01 * 0.008f;
     ```
   - `voiceFreq = clamp(freqHz * (1.0f + offsetNorm * maxDetuneRatio + driftRatio), 10.0f, sr * 0.45f)`.
   - **2-Op FM** (Phase Modulation using `PureSine` wavetable):
     - `fmRatio` lookup table (`AngelSynthDevice.cpp:15-18`): `{ 0.5f, 1.0f, 1.41421356f, 2.0f, 2.76f, 3.0f, 3.5f, 4.0f, 5.4f }`.
     - Effective depth passed in: `effFmDepth * v.fmEnvLevel`.
     - `modFreq = clamp(voiceFreq * fmRatio, 10.0f, sr * 0.45f)`.
     - `fmOffset = bank.sample(PureSine, mph, modFreq, sr) * fmDepth01 * 0.38f`.
   - **Osc A/B Morphing**:
     - If `abs(oscBPitchRatio - 1.0f) > 1.0e-4f && m > 0.001f`: separate phase accumulator `phB` at `freqB = clamp(voiceFreq * oscBPitchRatio, 10.0f, sr * 0.45f)`; `sampleVal = a + m * (b - a)` where both `a` and `b` receive `+ fmOffset`.
     - Else: `bank.sampleMorphed(waveA, waveB, m, ph + fmOffset, voiceFreq, sr)`.
   - **Stereo Spread (equal-power pan)**:
     - `pan = clamp(0.5f + 0.5f * offsetNorm * spread, 0.0f, 1.0f)`
     - `gainL = cos(pan * pi * 0.5f)`, `gainR = sin(pan * pi * 0.5f)`
   - **Unison normalization**: `norm = 1.0f / sqrt(float(n))`; returns `{ sumL * norm, sumR * norm }`.

6. **Sub Oscillator** (`.cpp:537-543`):
   - `subFreq = freq * 0.5f` (one octave below `freq`).
   - `subSig = sin(2*pi * v.subPhase) * subLevel * 0.45f`.

7. **Texture Generator (`SynthTextureGenerator`, `SynthDspModules.cpp:204-266`)**:
   - Xorshift32 white noise `white in [-1, 1]`.
   - Paul Kellet 3-pole pink filter:
     ```cpp
     b0_ = 0.99765f * b0_ + white * 0.0990460f;
     b1_ = 0.96300f * b1_ + white * 0.2965164f;
     b2_ = 0.57000f * b2_ + white * 1.0526913f;
     pink = (b0_ + b1_ + b2_ + white * 0.1848f) * 0.18f;
     ```
   - 1-pole HP: `hp = 0.92f * (hpOut_ + white - hpPrev_)`.
   - Modes:
     - `0` (`VinylWarmth`): if `(rng_ & 0xFFFu) < 3u`, `crackle = white * 0.45f`; `lpState_ += 0.15f * ((pink * 0.45f + crackle) - lpState_); return lpState_;`
     - `1` (`BreathyAir`): `lpState_ += 0.35f * (hp * 0.4f - lpState_); return lpState_;`
     - `2` (`PinkDust`): `return pink * 0.65f;`
     - `3` (`BellShimmer`): `shimmerPhase_ += 3180.0f / sr`; `return hp * 0.25f + sin(2*pi * shimmerPhase_) * 0.12f;`
   - Scaled in `AngelSynthDevice` by `effTexLvl * 0.28f` (`.cpp:547`).

8. **Pre-Filter Sum** (`.cpp:550-551`):
   - `sigL = oscL + subSig + texSig`
   - `sigR = oscR + subSig + texSig`

9. **Per-Voice Stereo ZDF/TPT Multimode Filter (`SynthZdfFilter`, `SynthDspModules.cpp:143-199`)**:
   - Key tracking: `keyTrackRatio = pow(2.0f, ((midiNote - 60.0f) / 12.0f) * fltKeyTrack01)` (`.cpp:553`).
   - Cutoff modulation: `cutoffMod = effCutoff * keyTrackRatio * pow(2.0f, fltEnvAmt * fEnv * 3.5f)` (plus LFO if `lfoTarget == 1`).
   - Filter drive passed in: `effWarmth * 0.35f` (`.cpp:559-560`).
   - Inside `SynthZdfFilter::process`:
     - `fc = clamp(cutoffHz, 20.0f, sr * 0.44f)`, `res = clamp(resonance01, 0.0f, 0.96f)`.
     - Input drive (if `drive01 > 0.001f || mode == WarmLadder`):
       `preGain = 1.0f + drive01 * 2.5f + (mode == WarmLadder ? 0.35f : 0.0f); x = fastTanh(x * preGain);`
     - Stage 1 TPT SVF:
       ```cpp
       g = tan(pi * fc / sr);
       k = 2.0f - 1.95f * res;
       a1 = 1.0f / (1.0f + g * (g + k));
       a2 = g * a1;
       a3 = g * a2;
       v3_1 = x - ic2eq1_;
       v1_1 = a1 * ic1eq1_ + a2 * v3_1;
       v2_1 = ic2eq1_ + a2 * ic1eq1_ + a3 * v3_1;
       ic1eq1_ = 2.0f * v1_1 - ic1eq1_;
       ic2eq1_ = 2.0f * v2_1 - ic2eq1_;
       lp1 = v2_1; bp1 = v1_1; hp1 = x - k * v1_1 - v2_1;
       ```
     - Outputs: `LP12 -> lp1`, `HP12 -> hp1`, `BP12 -> bp1`, `Notch12 -> hp1 + lp1`.
     - Stage 2 (`LP24` and `WarmLadder`):
       - `stageIn = (mode == WarmLadder) ? fastTanh(lp1 * 1.15f) : lp1;`
       - `k2 = 2.0f - 1.6f * res;`
       - Identical TPT SVF stage returning `v2_2`.

10. **Voice Gain & Summing** (`.cpp:573-575`):
    - `voiceGain = amp * v.velocity * 0.34f * tremGain;`
    - `outL[i] += fL * voiceGain; outR[i] += fR * voiceGain;`

11. **Master FX (`SynthMasterFx`, `SynthDspModules.cpp:375-558`)**:
    - **1. Warm Tape Saturation** (`drive > 0.001f`):
      - `g = 1.0f + drive * 2.2f`
      - `l = fastTanh(l * g + 0.04f * drive * l * l) / (1.0f + drive * 0.45f)` (same for `r`).
    - **2. Stereo Chorus** (`cMix > 0.001f`, buffer size `int(sr * 0.04) + 16`):
      - LFO rate: `0.45 Hz` quadrature (`sin` for L, `cos` for R).
      - Delay times: `dL = (5.0 + 8.0 * lfoL) ms`, `dR = (6.0 + 8.0 * lfoR) ms` (linear interpolation).
      - Mix: `l = l * (1.0f - 0.5f * cMix) + wetL * (0.65f * cMix)` (same for `r`).
    - **3. Tempo-Synced Stereo Ping-Pong Delay** (`dMix > 0.001f`, buffer size `int(sr * 2.1) + 16`):
      - `safeBpm = clamp(bpm, 40.0, 240.0)`, `dotted8thSec = (60.0 / safeBpm) * 0.75`.
      - `delaySamplesL = dotted8thSec * sr`, `delaySamplesR = dotted8thSec * 0.6667 * sr` (8th note on R).
      - Feedback LP: `delayLp += 0.35f * (tap - delayLp)`.
      - Cross-feedback: `delayBufL[w] = l + delayLpR * 0.42f`, `delayBufR[w] = r + delayLpL * 0.42f`.
      - Wet add: `l += delayLpL * (dMix * 0.48f)`, `r += delayLpR * (dMix * 0.48f)`.
    - **4. 4-Line Hadamard FDN Reverb** (`rMix > 0.001f`):
      - Delay lengths: `{ 29.7, 37.1, 41.1, 43.7 } ms`.
      - Pre-LP on mono sum: `reverbPreLp_ += 0.45f * (0.5f*(l+r) - reverbPreLp_)`.
      - Per-line LP: `fdnLp[k] += 0.35f * (raw - fdnLp[k])`.
      - Hadamard 4×4 feedback: `fb = 0.42f` (`0.5 * 0.84`).
      - Stereo tap: `rawRevL = (outs[0] + outs[2]) * 0.5f`, `rawRevR = (outs[1] + outs[3]) * 0.5f`.
      - Wet HP (~180 Hz): `revHpCoeff = exp(-2*pi * 180.0 / sr)`.
      - Wet add: `l += reverbHpOutL * (rMix * 0.55f)`, `r += reverbHpOutR * (rMix * 0.55f)`.
    - **5. Safety Soft Limiter** (`.cpp:549-556`):
      - If `allDry && abs(l) <= 1.0f && abs(r) <= 1.0f`: transparent pass-through.
      - Else: `1.4f * fastTanh(x / 1.4f)`.

12. **Master Output Gain & NaN Guard** (`AngelSynthDevice.cpp:585-595`):
    - Multiplies by `masterGain = decibelsToGain(masterGainDb)`. Replaces non-finite samples with `0.0f`.

---

## 3. `AngelBassDevice` DSP Architecture

Sources:
- `src/audio/native/devices/AngelBassDevice.h` (lines 1–122)
- `src/audio/native/devices/AngelBassDevice.cpp` (lines 1–468)

### 3.1 Complete Parameter Table (`createParameterLayout`, `.cpp:22-63` & Constructor `.cpp:65-79`)

| # | Parameter ID | Display Name | Type | Min | Max | Step | Skew | Default | Smoothing (sec) |
|---|---|---|---|---|---|---|---|---|---|
| 1 | `punch` | Punch / Knock | Float | 0.0 | 100.0 | 0.1 | 1.0 | 68.0 | 0.010 |
| 2 | `decay` | Decay | Float | 150.0 | 4000.0 | 1.0 | 0.45 | 1100.0 | 0.015 |
| 3 | `drive` | Drive / Grit | Float | 0.0 | 100.0 | 0.1 | 1.0 | 34.0 | 0.010 |
| 4 | `tone` | Tone | Float | 80.0 | 12000.0 | 1.0 | 0.35 | 2200.0 | 0.012 |
| 5 | `width` | Width / Reese | Float | 0.0 | 100.0 | 0.1 | 1.0 | 0.0 | 0.012 |
| 6 | `glide_ms` | Glide | Float | 0.0 | 400.0 | 0.5 | 0.5 | 28.0 | 0.012 |
| 7 | `flavor` | Flavor | Choice (0..3) | 0 | 3 | 1 | — | 0 (`808`) | None (block) |
| 8 | `sub_boost` | Sub Boost | Float | 0.0 | 100.0 | 0.1 | 1.0 | 45.0 | 0.012 |
| 9 | `sub_octave` | Sub Octave | Bool | false | true | — | — | false | None (block) |
| 10 | `drive_mode` | Drive Mode | Choice (0..3) | 0 | 3 | 1 | — | 0 (`Warm Tube`) | None (block) |
| 11 | `filter_env_amt` | Flt Env | Float | 0.0 | 100.0 | 0.1 | 1.0 | 25.0 | None (block) |
| 12 | `reese_motion` | Reese Motion | Float | 0.0 | 100.0 | 0.1 | 1.0 | 0.0 | None (block) |
| 13 | `output_gain` | Gain | Float | -24.0 | 12.0 | 0.1 | 1.0 | 0.0 | 0.010 |

### 3.2 Mono/Legato Note Stack, Pitch Bend & Envelopes
- **Note stack** (`handleNoteOn` / `handleNoteOff`, `.cpp:151-197`):
  - 16-slot LIFO held-note stack (`heldNoteStack_`).
  - `legato = (heldNotesCount_ > 0) && noteActive_ && ampEnv_.isActive()`.
  - On fresh note (`!legato`): `currentFreqHz_ = (glideMs > 1.0f && noteActive_) ? currentFreqHz_ : freq`; resets `subPhase_`, `subOctPhase_`, `knockModPhase_`, `reeseOsc_`; sets `pitchEnvLevel_ = 1.0f`, `knockEnvLevel_ = 1.0f`; triggers `ampEnv_.noteOn()`, `fltEnv_.noteOn()`.
  - On note-off: removes note from stack; if `heldNotesCount_ > 0`, glides back to top of stack; else triggers `ampEnv_.noteOff()` and `fltEnv_.noteOff()`.
- **Pitch bend** (`.cpp:240-242, 315-316`):
  - `pitchBendSemis_ = norm * 12.0f` (±12 semitones).
  - Smoothed per sample: `smoothedBendSemis_ += 0.02f * (pitchBendSemis_ - smoothedBendSemis_)`.
- **Glide** (`.cpp:283-285, 309-313`):
  - `glideCoeff = (glideMs > 0.5f) ? exp(-1.0f / (0.001f * glideMs * srF)) : 0.0f`.
  - `currentFreqHz_ = targetFreqHz_ + (currentFreqHz_ - targetFreqHz_) * glideCoeff`.
- **Envelopes per flavor** (`.cpp:271-278`):
  - `Bass808` & `LogDrum`:
    - `ampEnv_`: Attack `0.002 s`, Decay `decaySec`, Sustain `0.05`, Release `min(0.18f, decaySec * 0.35f)`.
    - `fltEnv_`: Attack `0.001 s`, Decay `0.06 s`, Sustain `0.0`, Release `0.05 s`.
  - `SubMoog` & `Reese`:
    - `ampEnv_`: Attack `0.004 s`, Decay `decaySec`, Sustain `0.85`, Release `0.16 s`.
    - `fltEnv_`: Attack `0.003 s`, Decay `0.28 s`, Sustain `0.25`, Release `0.18 s`.
- **Transient pitch-drop & knock decay** (`.cpp:288-291, 318-319`):
  - `pitchDropSec = 0.012f + 0.055f * (1.0f - 0.5f * punch01)`
  - `pitchEnvCoeff = exp(-4.5f / max(8.0f, pitchDropSec * srF))`
  - `knockDecaySec = 0.035f + 0.055f * punch01`
  - `knockEnvCoeff = exp(-4.5f / max(8.0f, knockDecaySec * srF))`

### 3.3 The 4 Bass Flavors (`.cpp:324-368`)

1. **Flavor 0 — `Bass808`**:
   - `punchSemis = (12.0f + 24.0f * punch01) * pitchEnvLevel_` (12 to 36 semitones transient drop).
   - `freq = currentFreqHz_ * bendRatio * pow(2.0f, punchSemis / 12.0f)`.
   - `core = bank.sampleMorphed(PureSine, WarmSub, 0.25f + 0.5f * drive01, subPhase_, freq, srF)`.
   - `sigL = sigR = core`.

2. **Flavor 1 — `LogDrum`**:
   - `pitchBump = (14.0f * punch01) * pitchEnvLevel_`.
   - `freq = currentFreqHz_ * bendRatio * pow(2.0f, pitchBump / 12.0f)`.
   - FM knock modulator at `2.5x` carrier: `fmMod = sin(2*pi * knockModPhase_) * (0.28f * punch01 * knockEnvLevel_)`.
   - `knockWave = bank.sample(WoodyMarimba, subPhase_ + fmMod, freq, srF)`.
   - `subBody = sin(2*pi * subPhase_)`.
   - `knockMix = 0.65f * knockEnvLevel_ * (0.4f + 0.6f * punch01)`.
   - `sigL = sigR = subBody * (1.0f - 0.35f * knockMix) + knockWave * knockMix`.

3. **Flavor 2 — `SubMoog`**:
   - `freq = currentFreqHz_ * bendRatio`.
   - `raw = bank.sampleMorphed(WarmSub, AnalogSaw, 0.45f + 0.35f * drive01, subPhase_, freq, srF)`.
   - `sigL = sigR = raw`.

4. **Flavor 3 — `Reese`**:
   - `freq = currentFreqHz_ * bendRatio`.
   - 5-voice stereo unison via `reeseOsc_.process(GrittyReese, SuperSaw, 0.35f, freq, 5, 0.25f + 0.55f * width01, width01, 1.0f, 0.0f, 0.15f)`.

### 3.4 Post-Oscillator Processing (`.cpp:370-465`)
1. **Sub Octave** (`sub_octave == true`):
   - `subFreq = (currentFreqHz_ * bendRatio) * 0.5f`.
   - `oct = sin(2*pi * subOctPhase_) * (0.35f + 0.35f * subBoost01)`; added to both `sigL` and `sigR`.
2. **Drive Modes** (`drive01 > 0.001f`, `.cpp:381-407`):
   - `0` (`Warm Tube`): `g = 1.0f + drive01 * 3.8f`; `fastTanh(x * g + 0.12f * drive01 * x * x) / (1.0f + drive01 * 0.55f)`.
   - `1` (`Tape Sat`): `g = 1.0f + drive01 * 3.2f`; `fastTanh(x * g * 1.15f) / (1.0f + drive01 * 0.45f)`.
   - `2` (`Hard Clip`): `g = 1.0f + drive01 * 5.0f`; `clamp(x * g, -0.92f, 0.92f) / (1.0f + drive01 * 0.45f)`.
   - `3` (`Wavefold`): `g = 1.0f + drive01 * 4.5f`; `(0.65f * sin(x * g * 1.25f) + 0.35f * fastTanh(x * g * 1.4f)) / (1.0f + drive01 * 0.35f)`.
3. **Tone Filter** (`.cpp:409-413`):
   - `effTone = clamp(toneHz * (1.0f + fEnv * (0.4f + 2.8f * fltEnvAmt01)), 60.0f, 16000.0f)`.
   - Mode: `WarmLadder` for `SubMoog`, `LP12` for `Bass808`, `LogDrum`, `Reese`.
   - Fixed resonance `0.16f`, drive `drive01 * 0.25f`.
4. **Sub Boost** (`.cpp:416-420`):
   - For `Bass808`, `LogDrum`, `SubMoog` when `subBoost01 > 0.01f`: `sigL *= (1.0f + subBoost01 * 0.35f); sigR *= (1.0f + subBoost01 * 0.35f);`. (Note: broadband gain multiplier, not a resonant sub EQ.)
5. **Reese `< 120 Hz` Mono-Safe Crossover & Notch Motion** (`.cpp:423-444`):
   - `lowL = xoverLpL_.process(sigL, LP12, 120.0f, 0.0f, 0.0f)` (and `lowR`).
   - `highL = sigL - lowL`, `highR = sigR - lowR`.
   - If `reeseMotion01 > 0.01f`:
     - `lfo = reeseLfo_.process(Sine, 0.22f + reeseMotion01 * 0.85f, false, 120.0)`.
     - `notchHz = 850.0f * pow(2.0f, lfo * (0.8f + 1.4f * reeseMotion01))`.
     - `res = 0.25f + 0.55f * reeseMotion01`.
     - `nL = reeseNotchL_.process(highL, Notch12, notchHz, res, 0.0f)`.
     - `nR = reeseNotchR_.process(highR, Notch12, notchHz * 1.12f, res, 0.0f)`.
     - `highL = highL + reeseMotion01 * (nL - highL)` (same for `highR`).
   - `lowMono = 0.5f * (lowL + lowR)`; `sigL = lowMono + highL`; `sigR = lowMono + highR`.
6. **Output Gain Staging & Soft Limiter** (`.cpp:451-458`):
   - `envGain = amp * velocity_ * 0.78f * outGain`.
   - `finalL = 1.25f * fastTanh((sigL * envGain) / 1.25f)` (same for `finalR`), with `std::isfinite` guard.
7. **`mutatePreset(uint32_t seed)`** (`.cpp:199-218`):
   - Nudges `punch` (`±0.14`), `drive` (`±0.14`), `tone` (`±0.14`), `decay` (`±0.12`), clamped to `[0.06f, 0.94f]`.

---

## 4. Complete Factory Preset Dumps (Zero Omissions)

### 4.1 `AngelSynth` Factory Presets (60 Presets)

Source: `src/audio/native/devices/AngelSynthPresets.cpp` (lines 52–327).
All 60 presets also set: `macro_brightness = 50.0`, `macro_shape = 50.0`, `macro_motion = 50.0`, `macro_texture = 50.0`, `macro_space = 50.0`, `macro_warmth = 50.0`, `master_gain = 0.0`.

Legend for integer indices:
- `fmRatioIdx`: `0=0.5x, 1=1x, 2=1.414x, 3=2x, 4=2.76x, 5=3x, 6=3.5x, 7=4x, 8=5.4x`
- `texMode`: `0=Vinyl, 1=Air, 2=Dust, 3=Shimmer`
- `fltType`: `0=LP12, 1=LP24, 2=HP12, 3=BP12, 4=WarmLadder, 5=Notch12`
- `lfoTarget`: `0=Pitch, 1=Filter, 2=Pan, 3=Morph, 4=Tremolo`
- `lfoShape`: `0=Sine, 1=Tri, 2=SawDown, 3=S&H`

| # | Name | Genre | Cat | waveA | waveB | morph | oscBSemi | oscBDet | uni | det | spr | fmR | fmD | fmDec | pEnvSt | pEnvMs | sub | texM | texL | fltT | cutoff | res | fltEnv | keyTrk | aAtk | aDec | aSus | aRel | fAtk | fDec | fSus | fRel | lfoR | lfoD | lfoT | lfoS | cho | dly | rev | wrm | mono | glide |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 1 | Lagos Sunset Keys | Afrobeats | Keys | ElectricTine | PureSine | 0.18 | 0 | 0.0 | 1 | 0.0 | 20.0 | 3 | 12.0 | 220.0 | 0.0 | 15.0 | 14.0 | 0 | 6.0 | 0 | 3600.0 | 0.10 | 24.0 | 55.0 | 0.003 | 0.65 | 0.52 | 0.35 | 0.003 | 0.35 | 0.20 | 0.28 | 4.8 | 48.0 | 4 | 0 | 6.0 | 4.0 | 8.0 | 26.0 | false | 0.0 |
| 2 | Warm Afro Rhodes | Afrobeats | Keys | WarmTriangle | ElectricTine | 0.42 | 0 | 4.0 | 2 | 6.0 | 35.0 | 3 | 32.0 | 140.0 | 0.5 | 14.0 | 18.0 | 0 | 4.0 | 4 | 2400.0 | 0.22 | 46.0 | 70.0 | 0.002 | 0.48 | 0.44 | 0.26 | 0.002 | 0.24 | 0.15 | 0.22 | 1.5 | 0.0 | 0 | 0 | 4.0 | 2.0 | 6.0 | 48.0 | false | 0.0 |
| 3 | Palm Wine EP | Afrobeats | Keys | DarkOrgan | WarmTriangle | 0.38 | 12 | -8.0 | 2 | 12.0 | 45.0 | 1 | 8.0 | 300.0 | 0.0 | 20.0 | 0.0 | 0 | 22.0 | 3 | 1400.0 | 0.38 | 18.0 | 60.0 | 0.008 | 0.72 | 0.50 | 0.42 | 0.006 | 0.45 | 0.30 | 0.35 | 1.2 | 26.0 | 0 | 0 | 0.0 | 8.0 | 14.0 | 62.0 | false | 0.0 |
| 4 | Soft Glass Tines | Afrobeats | Keys | GlassyBell | ElectricTine | 0.32 | 12 | 6.0 | 2 | 8.0 | 65.0 | 4 | 58.0 | 320.0 | 0.0 | 15.0 | 0.0 | 3 | 10.0 | 2 | 240.0 | 0.12 | 10.0 | 40.0 | 0.002 | 0.85 | 0.36 | 0.52 | 0.002 | 0.42 | 0.20 | 0.38 | 1.6 | 8.0 | 2 | 0 | 0.0 | 38.0 | 14.0 | 8.0 | false | 0.0 |
| 5 | Island Breeze Pad | Afrobeats | Pads | LushString | VocalFormantOo | 0.45 | 0 | 5.0 | 4 | 24.0 | 84.0 | 1 | 4.0 | 600.0 | 0.0 | 20.0 | 18.0 | 1 | 14.0 | 0 | 3200.0 | 0.14 | 18.0 | 45.0 | 0.38 | 1.20 | 0.82 | 1.40 | 0.40 | 1.00 | 0.50 | 1.20 | 0.45 | 52.0 | 3 | 0 | 46.0 | 20.0 | 52.0 | 18.0 | false | 0.0 |
| 6 | Midnight Breeze Swell | Afrobeats | Pads | WarmSub | PulseSquare | 0.36 | 0 | 0.0 | 3 | 18.0 | 70.0 | 0 | 6.0 | 500.0 | 0.0 | 20.0 | 28.0 | 0 | 12.0 | 1 | 900.0 | 0.24 | 32.0 | 35.0 | 0.85 | 1.50 | 0.85 | 1.60 | 0.90 | 1.20 | 0.40 | 1.40 | 0.35 | 18.0 | 1 | 1 | 22.0 | 0.0 | 36.0 | 54.0 | false | 0.0 |
| 7 | Golden Hour Wash | Afrobeats | Pads | SuperSaw | GlassyBell | 0.40 | 12 | 8.0 | 5 | 28.0 | 88.0 | 3 | 10.0 | 700.0 | 0.0 | 20.0 | 0.0 | 1 | 26.0 | 2 | 420.0 | 0.16 | 14.0 | 50.0 | 0.30 | 1.10 | 0.80 | 1.35 | 0.32 | 0.90 | 0.55 | 1.10 | 0.65 | 20.0 | 2 | 0 | 42.0 | 28.0 | 58.0 | 10.0 | false | 0.0 |
| 8 | Velvet Afro Cloud | Afrobeats | Pads | VocalFormantAh | HollowFlute | 0.48 | 0 | -4.0 | 4 | 20.0 | 76.0 | 1 | 4.0 | 450.0 | 0.0 | 20.0 | 14.0 | 1 | 12.0 | 5 | 1100.0 | 0.52 | 10.0 | 65.0 | 0.42 | 1.30 | 0.84 | 1.50 | 0.45 | 1.10 | 0.48 | 1.30 | 0.55 | 64.0 | 1 | 0 | 38.0 | 24.0 | 48.0 | 22.0 | false | 0.0 |
| 9 | Afro Wood Marimba | Afrobeats | Plucks | WoodyMarimba | PureSine | 0.12 | 0 | 0.0 | 1 | 0.0 | 15.0 | 3 | 48.0 | 45.0 | 10.0 | 16.0 | 0.0 | 0 | 4.0 | 0 | 3800.0 | 0.16 | 44.0 | 75.0 | 0.001 | 0.22 | 0.0 | 0.14 | 0.001 | 0.12 | 0.0 | 0.10 | 0.5 | 0.0 | 0 | 0 | 0.0 | 4.0 | 6.0 | 18.0 | false | 0.0 |
| 10 | Kalimba Bounce Pluck | Afrobeats | Plucks | PureSine | GlassyBell | 0.36 | 12 | 4.0 | 2 | 6.0 | 48.0 | 4 | 65.0 | 80.0 | 4.0 | 12.0 | 0.0 | 3 | 8.0 | 0 | 6400.0 | 0.14 | 36.0 | 80.0 | 0.001 | 0.28 | 0.0 | 0.20 | 0.001 | 0.16 | 0.0 | 0.14 | 1.2 | 4.0 | 2 | 0 | 0.0 | 36.0 | 12.0 | 8.0 | false | 0.0 |
| 11 | Muted Guitar Synth | Afrobeats | Plucks | AnalogSaw | PulseSquare | 0.44 | 0 | 0.0 | 1 | 0.0 | 20.0 | 1 | 8.0 | 70.0 | 0.0 | 12.0 | 12.0 | 0 | 4.0 | 4 | 1200.0 | 0.45 | 75.0 | 85.0 | 0.002 | 0.14 | 0.02 | 0.12 | 0.001 | 0.11 | 0.0 | 0.10 | 2.0 | 0.0 | 0 | 0 | 0.0 | 6.0 | 5.0 | 28.0 | false | 0.0 |
| 12 | Tropical Mallet | Afrobeats | Plucks | MetallicFM | WoodyMarimba | 0.48 | 7 | 3.0 | 2 | 10.0 | 55.0 | 3 | 28.0 | 110.0 | 2.0 | 14.0 | 0.0 | 3 | 8.0 | 3 | 2200.0 | 0.35 | 40.0 | 75.0 | 0.002 | 0.30 | 0.04 | 0.22 | 0.002 | 0.18 | 0.0 | 0.15 | 1.0 | 6.0 | 2 | 0 | 6.0 | 34.0 | 14.0 | 12.0 | false | 0.0 |
| 13 | Airy Flute Lead | Afrobeats | Leads | HollowFlute | PureSine | 0.24 | 12 | 4.0 | 2 | 6.0 | 30.0 | 1 | 6.0 | 350.0 | 0.0 | 20.0 | 0.0 | 1 | 42.0 | 0 | 4800.0 | 0.12 | 16.0 | 60.0 | 0.038 | 0.30 | 0.85 | 0.28 | 0.025 | 0.25 | 0.70 | 0.25 | 4.8 | 18.0 | 0 | 0 | 8.0 | 22.0 | 30.0 | 14.0 | true | 55.0 |
| 14 | Soft Whistle Glide | Afrobeats | Leads | PureSine | HollowFlute | 0.18 | 0 | 0.0 | 1 | 0.0 | 10.0 | 3 | 4.0 | 250.0 | -2.0 | 45.0 | 0.0 | 1 | 14.0 | 0 | 6200.0 | 0.08 | 8.0 | 50.0 | 0.022 | 0.25 | 0.90 | 0.22 | 0.020 | 0.20 | 0.80 | 0.20 | 5.2 | 16.0 | 0 | 0 | 0.0 | 28.0 | 24.0 | 10.0 | true | 95.0 |
| 15 | Sweet Afro Vox Lead | Afrobeats | Leads | VocalFormantAh | VocalFormantOo | 0.42 | 0 | 0.0 | 3 | 14.0 | 52.0 | 1 | 8.0 | 300.0 | 0.0 | 20.0 | 0.0 | 1 | 10.0 | 3 | 1600.0 | 0.42 | 24.0 | 75.0 | 0.015 | 0.35 | 0.82 | 0.28 | 0.015 | 0.28 | 0.65 | 0.24 | 3.2 | 42.0 | 3 | 0 | 8.0 | 32.0 | 18.0 | 18.0 | true | 60.0 |
| 16 | Warm Sine Glide | Afrobeats | Leads | WarmTriangle | AnalogSaw | 0.32 | -12 | 0.0 | 1 | 0.0 | 15.0 | 1 | 8.0 | 250.0 | 0.0 | 20.0 | 22.0 | 0 | 6.0 | 4 | 1600.0 | 0.28 | 32.0 | 65.0 | 0.010 | 0.30 | 0.88 | 0.22 | 0.010 | 0.25 | 0.70 | 0.20 | 4.2 | 10.0 | 0 | 0 | 0.0 | 6.0 | 6.0 | 50.0 | true | 85.0 |
| 17 | Warm Highlife Strings | Afrobeats | Strings | AnalogSaw | PulseSquare | 0.28 | 0 | 5.0 | 3 | 18.0 | 62.0 | 1 | 4.0 | 400.0 | 0.0 | 20.0 | 16.0 | 0 | 8.0 | 4 | 2800.0 | 0.16 | 20.0 | 55.0 | 0.070 | 0.75 | 0.86 | 0.55 | 0.080 | 0.65 | 0.65 | 0.55 | 3.2 | 8.0 | 0 | 0 | 12.0 | 6.0 | 16.0 | 45.0 | false | 0.0 |
| 18 | Silky Afro Ensemble | Afrobeats | Strings | LushString | SuperSaw | 0.35 | 12 | 8.0 | 5 | 26.0 | 88.0 | 1 | 4.0 | 500.0 | 0.0 | 20.0 | 12.0 | 1 | 10.0 | 0 | 4600.0 | 0.10 | 16.0 | 50.0 | 0.24 | 0.90 | 0.84 | 0.90 | 0.26 | 0.80 | 0.60 | 0.85 | 0.9 | 36.0 | 3 | 0 | 48.0 | 18.0 | 54.0 | 14.0 | false | 0.0 |
| 19 | Soft Tape Violins | Afrobeats | Strings | LushString | HollowFlute | 0.38 | 0 | -4.0 | 4 | 22.0 | 70.0 | 0 | 6.0 | 450.0 | 0.0 | 20.0 | 0.0 | 0 | 38.0 | 3 | 1500.0 | 0.36 | 16.0 | 65.0 | 0.18 | 0.75 | 0.82 | 0.70 | 0.20 | 0.65 | 0.55 | 0.65 | 1.6 | 28.0 | 0 | 0 | 14.0 | 10.0 | 26.0 | 48.0 | false | 0.0 |
| 20 | Breezy Chamber Pad | Afrobeats | Strings | HollowFlute | LushString | 0.42 | 0 | 4.0 | 4 | 18.0 | 78.0 | 1 | 4.0 | 500.0 | 0.0 | 20.0 | 0.0 | 1 | 16.0 | 2 | 350.0 | 0.12 | 12.0 | 45.0 | 0.45 | 1.10 | 0.85 | 1.00 | 0.45 | 0.85 | 0.65 | 0.85 | 1.2 | 12.0 | 2 | 0 | 38.0 | 24.0 | 52.0 | 10.0 | false | 0.0 |
| 21 | Toronto Late Night Keys | R&B | Keys | ElectricTine | WarmSub | 0.36 | 0 | 0.0 | 3 | 14.0 | 60.0 | 1 | 10.0 | 300.0 | 0.0 | 20.0 | 32.0 | 0 | 14.0 | 1 | 750.0 | 0.26 | 34.0 | 50.0 | 0.008 | 0.75 | 0.55 | 0.60 | 0.008 | 0.45 | 0.22 | 0.45 | 1.0 | 10.0 | 0 | 0 | 36.0 | 20.0 | 44.0 | 34.0 | false | 0.0 |
| 22 | Underwater Rhodes | R&B | Keys | ElectricTine | PureSine | 0.20 | 0 | 0.0 | 1 | 0.0 | 25.0 | 3 | 18.0 | 220.0 | 0.0 | 15.0 | 16.0 | 0 | 6.0 | 4 | 2200.0 | 0.14 | 26.0 | 60.0 | 0.004 | 0.80 | 0.58 | 0.45 | 0.004 | 0.42 | 0.25 | 0.38 | 5.2 | 54.0 | 4 | 0 | 4.0 | 4.0 | 8.0 | 28.0 | false | 0.0 |
| 23 | Velvet Bell Keys | R&B | Keys | GlassyBell | ElectricTine | 0.34 | 12 | 5.0 | 2 | 10.0 | 62.0 | 4 | 68.0 | 380.0 | 0.0 | 15.0 | 0.0 | 3 | 10.0 | 0 | 5800.0 | 0.12 | 28.0 | 65.0 | 0.003 | 0.85 | 0.42 | 0.55 | 0.003 | 0.45 | 0.20 | 0.40 | 1.4 | 8.0 | 2 | 0 | 0.0 | 34.0 | 20.0 | 10.0 | false | 0.0 |
| 24 | Neo-Soul Tape EP | R&B | Keys | WarmTriangle | DarkOrgan | 0.40 | 0 | -6.0 | 3 | 16.0 | 55.0 | 1 | 10.0 | 260.0 | 0.0 | 20.0 | 0.0 | 0 | 30.0 | 3 | 1100.0 | 0.40 | 22.0 | 60.0 | 0.006 | 0.70 | 0.52 | 0.45 | 0.006 | 0.45 | 0.25 | 0.40 | 1.9 | 32.0 | 0 | 0 | 8.0 | 6.0 | 14.0 | 68.0 | false | 0.0 |
| 25 | 6AM Underwater Pad | R&B | Pads | VocalFormantOo | WarmSub | 0.44 | 0 | 0.0 | 5 | 24.0 | 82.0 | 1 | 4.0 | 600.0 | 0.0 | 20.0 | 34.0 | 0 | 14.0 | 1 | 620.0 | 0.28 | 24.0 | 35.0 | 0.45 | 1.50 | 0.86 | 1.80 | 0.45 | 1.20 | 0.40 | 1.50 | 0.4 | 16.0 | 1 | 0 | 48.0 | 26.0 | 62.0 | 28.0 | false | 0.0 |
| 26 | Intimate Vocal Cloud | R&B | Pads | VocalFormantAh | VocalFormantOo | 0.50 | 0 | 4.0 | 4 | 22.0 | 82.0 | 1 | 4.0 | 500.0 | 0.0 | 20.0 | 0.0 | 1 | 22.0 | 2 | 320.0 | 0.16 | 12.0 | 45.0 | 0.38 | 1.30 | 0.85 | 1.60 | 0.40 | 1.10 | 0.50 | 1.40 | 0.5 | 55.0 | 3 | 0 | 44.0 | 22.0 | 58.0 | 12.0 | false | 0.0 |
| 27 | Purple Haze Swell | R&B | Pads | SuperSaw | LushString | 0.36 | 0 | -6.0 | 5 | 28.0 | 88.0 | 0 | 6.0 | 600.0 | 0.0 | 20.0 | 20.0 | 2 | 12.0 | 5 | 1250.0 | 0.46 | 14.0 | 60.0 | 0.50 | 1.60 | 0.84 | 1.70 | 0.55 | 1.30 | 0.45 | 1.50 | 0.45 | 68.0 | 1 | 0 | 52.0 | 24.0 | 54.0 | 26.0 | false | 0.0 |
| 28 | Warm Analog Blanket | R&B | Pads | AnalogSaw | PulseSquare | 0.38 | 0 | 0.0 | 4 | 20.0 | 74.0 | 1 | 4.0 | 450.0 | 0.0 | 20.0 | 24.0 | 0 | 10.0 | 4 | 1900.0 | 0.24 | 22.0 | 50.0 | 0.15 | 1.20 | 0.88 | 1.20 | 0.20 | 1.00 | 0.50 | 1.10 | 2.0 | 48.0 | 1 | 2 | 18.0 | 12.0 | 28.0 | 52.0 | false | 0.0 |
| 29 | Glass Harp Pluck | R&B | Plucks | PulseSquare | ElectricTine | 0.42 | 0 | 0.0 | 2 | 10.0 | 44.0 | 1 | 10.0 | 120.0 | 0.0 | 15.0 | 14.0 | 0 | 4.0 | 4 | 1100.0 | 0.48 | 80.0 | 80.0 | 0.002 | 0.22 | 0.04 | 0.16 | 0.002 | 0.16 | 0.0 | 0.14 | 1.4 | 0.0 | 0 | 0 | 0.0 | 6.0 | 6.0 | 24.0 | false | 0.0 |
| 30 | Silky Mute Pluck | R&B | Plucks | WarmTriangle | VocalFormantOo | 0.46 | 0 | 4.0 | 3 | 14.0 | 64.0 | 1 | 8.0 | 200.0 | 0.0 | 15.0 | 16.0 | 0 | 6.0 | 0 | 3200.0 | 0.36 | -65.0 | 65.0 | 0.060 | 0.28 | 0.04 | 0.24 | 0.015 | 0.22 | 0.20 | 0.20 | 2.4 | 45.0 | 2 | 0 | 12.0 | 28.0 | 22.0 | 22.0 | false | 0.0 |
| 31 | Dreamy Music Box | R&B | Plucks | GlassyBell | PureSine | 0.26 | 24 | 3.0 | 2 | 8.0 | 55.0 | 8 | 72.0 | 240.0 | 0.0 | 15.0 | 0.0 | 3 | 10.0 | 0 | 6800.0 | 0.12 | 28.0 | 75.0 | 0.001 | 0.45 | 0.0 | 0.40 | 0.001 | 0.28 | 0.0 | 0.25 | 0.8 | 8.0 | 2 | 0 | 0.0 | 44.0 | 28.0 | 8.0 | false | 0.0 |
| 32 | Soft Nylon Synth | R&B | Plucks | WoodyMarimba | WarmTriangle | 0.48 | 0 | 0.0 | 1 | 0.0 | 25.0 | 1 | 14.0 | 90.0 | 8.0 | 14.0 | 0.0 | 1 | 6.0 | 0 | 3400.0 | 0.16 | 40.0 | 70.0 | 0.002 | 0.34 | 0.03 | 0.24 | 0.002 | 0.20 | 0.0 | 0.16 | 1.2 | 4.0 | 0 | 0 | 0.0 | 6.0 | 10.0 | 20.0 | false | 0.0 |
| 33 | Creamy Moog Lead | R&B | Leads | AnalogSaw | PulseSquare | 0.30 | -12 | 0.0 | 1 | 0.0 | 15.0 | 1 | 6.0 | 250.0 | 0.0 | 20.0 | 24.0 | 0 | 4.0 | 4 | 1900.0 | 0.42 | 36.0 | 75.0 | 0.012 | 0.35 | 0.88 | 0.24 | 0.012 | 0.28 | 0.60 | 0.22 | 4.6 | 12.0 | 0 | 0 | 0.0 | 6.0 | 8.0 | 44.0 | true | 90.0 |
| 34 | Breathy Glide Lead | R&B | Leads | HollowFlute | VocalFormantOo | 0.34 | 12 | 4.0 | 3 | 12.0 | 52.0 | 1 | 6.0 | 300.0 | 0.0 | 20.0 | 0.0 | 1 | 45.0 | 0 | 4200.0 | 0.14 | 16.0 | 55.0 | 0.030 | 0.35 | 0.85 | 0.32 | 0.025 | 0.30 | 0.70 | 0.28 | 4.4 | 16.0 | 0 | 0 | 22.0 | 28.0 | 46.0 | 14.0 | true | 80.0 |
| 35 | Vintage Portamento | R&B | Leads | PulseSquare | WarmTriangle | 0.15 | 0 | 0.0 | 1 | 0.0 | 20.0 | 1 | 4.0 | 250.0 | 0.0 | 20.0 | 18.0 | 0 | 6.0 | 4 | 1400.0 | 0.24 | 24.0 | 65.0 | 0.010 | 0.30 | 0.90 | 0.22 | 0.010 | 0.25 | 0.65 | 0.20 | 5.2 | 18.0 | 0 | 0 | 6.0 | 24.0 | 20.0 | 32.0 | true | 130.0 |
| 36 | Silky Ribbon Lead | R&B | Leads | MetallicFM | PureSine | 0.42 | 0 | 3.0 | 2 | 10.0 | 48.0 | 3 | 50.0 | 380.0 | 0.0 | 20.0 | 0.0 | 1 | 8.0 | 0 | 4600.0 | 0.16 | 22.0 | 70.0 | 0.018 | 0.40 | 0.86 | 0.32 | 0.018 | 0.35 | 0.68 | 0.28 | 2.8 | 46.0 | 3 | 0 | 12.0 | 30.0 | 28.0 | 16.0 | true | 70.0 |
| 37 | 90s R&B Lush Strings | R&B | Strings | LushString | SuperSaw | 0.34 | 12 | 7.0 | 5 | 28.0 | 90.0 | 1 | 4.0 | 500.0 | 0.0 | 20.0 | 16.0 | 0 | 8.0 | 0 | 4500.0 | 0.12 | 16.0 | 50.0 | 0.24 | 1.00 | 0.88 | 0.95 | 0.26 | 0.85 | 0.65 | 0.85 | 2.8 | 10.0 | 0 | 0 | 52.0 | 18.0 | 52.0 | 20.0 | false | 0.0 |
| 38 | Slow Tape Solina | R&B | Strings | LushString | DarkOrgan | 0.28 | 0 | -5.0 | 4 | 24.0 | 76.0 | 1 | 5.0 | 450.0 | 0.0 | 20.0 | 12.0 | 0 | 16.0 | 5 | 1300.0 | 0.45 | 12.0 | 60.0 | 0.32 | 1.10 | 0.86 | 1.10 | 0.34 | 0.90 | 0.58 | 0.90 | 0.8 | 60.0 | 1 | 0 | 56.0 | 12.0 | 38.0 | 55.0 | false | 0.0 |
| 39 | Midnight Cellos | R&B | Strings | WarmSub | AnalogSaw | 0.44 | -12 | 0.0 | 3 | 16.0 | 60.0 | 0 | 4.0 | 400.0 | 0.0 | 20.0 | 26.0 | 0 | 8.0 | 1 | 950.0 | 0.20 | 22.0 | 45.0 | 0.22 | 1.00 | 0.85 | 0.85 | 0.24 | 0.85 | 0.50 | 0.80 | 1.8 | 8.0 | 0 | 0 | 12.0 | 4.0 | 18.0 | 38.0 | false | 0.0 |
| 40 | Warm Detuned Strings | R&B | Strings | LushString | VocalFormantOo | 0.32 | 0 | 5.0 | 5 | 26.0 | 84.0 | 1 | 4.0 | 500.0 | 0.0 | 20.0 | 0.0 | 1 | 14.0 | 2 | 400.0 | 0.12 | 14.0 | 45.0 | 0.42 | 1.05 | 0.86 | 1.05 | 0.44 | 0.85 | 0.60 | 0.85 | 2.2 | 12.0 | 2 | 0 | 42.0 | 22.0 | 52.0 | 14.0 | false | 0.0 |
| 41 | Dark Haunted Keys | Trap | Keys | MetallicFM | ElectricTine | 0.32 | 0 | 0.0 | 2 | 12.0 | 55.0 | 2 | 64.0 | 180.0 | 0.0 | 15.0 | 0.0 | 0 | 10.0 | 4 | 2800.0 | 0.22 | 36.0 | 70.0 | 0.002 | 0.78 | 0.38 | 0.55 | 0.002 | 0.42 | 0.20 | 0.38 | 1.2 | 8.0 | 0 | 0 | 0.0 | 26.0 | 16.0 | 28.0 | false | 0.0 |
| 42 | Detuned Ghost Piano | Trap | Keys | DarkOrgan | ElectricTine | 0.38 | 0 | 14.0 | 4 | 42.0 | 70.0 | 5 | 16.0 | 250.0 | 0.0 | 20.0 | 12.0 | 0 | 20.0 | 3 | 1200.0 | 0.38 | 24.0 | 65.0 | 0.005 | 0.85 | 0.40 | 0.60 | 0.005 | 0.50 | 0.22 | 0.45 | 1.3 | 35.0 | 0 | 0 | 12.0 | 24.0 | 34.0 | 40.0 | false | 0.0 |
| 43 | Cold Glass Keys | Trap | Keys | GlassyBell | PulseSquare | 0.36 | 12 | 4.0 | 3 | 16.0 | 72.0 | 7 | 70.0 | 240.0 | 0.0 | 15.0 | 0.0 | 3 | 16.0 | 2 | 280.0 | 0.16 | 16.0 | 55.0 | 0.002 | 0.75 | 0.36 | 0.52 | 0.002 | 0.42 | 0.18 | 0.40 | 1.4 | 10.0 | 2 | 0 | 0.0 | 42.0 | 18.0 | 12.0 | false | 0.0 |
| 44 | Lo-Fi Attic Keys | Trap | Keys | ElectricTine | GrittyReese | 0.34 | 0 | 0.0 | 2 | 14.0 | 45.0 | 2 | 22.0 | 160.0 | 0.0 | 20.0 | 18.0 | 0 | 45.0 | 4 | 1100.0 | 0.26 | 28.0 | 60.0 | 0.005 | 0.65 | 0.46 | 0.42 | 0.005 | 0.38 | 0.22 | 0.35 | 1.1 | 24.0 | 0 | 0 | 0.0 | 6.0 | 8.0 | 78.0 | false | 0.0 |
| 45 | Ominous Dark Pad | Trap | Pads | GrittyReese | DarkOrgan | 0.38 | 0 | -5.0 | 5 | 28.0 | 84.0 | 0 | 12.0 | 600.0 | 0.0 | 20.0 | 34.0 | 2 | 16.0 | 1 | 650.0 | 0.44 | 26.0 | 40.0 | 0.45 | 1.60 | 0.85 | 1.80 | 0.50 | 1.30 | 0.35 | 1.50 | 0.35 | 42.0 | 1 | 0 | 38.0 | 18.0 | 52.0 | 42.0 | false | 0.0 |
| 46 | Deep Space Choir | Trap | Pads | VocalFormantOo | VocalFormantAh | 0.44 | 7 | 4.0 | 5 | 24.0 | 88.0 | 1 | 6.0 | 600.0 | 0.0 | 20.0 | 20.0 | 1 | 18.0 | 0 | 2600.0 | 0.16 | 18.0 | 50.0 | 0.40 | 1.40 | 0.86 | 1.70 | 0.45 | 1.20 | 0.45 | 1.40 | 0.45 | 14.0 | 2 | 0 | 48.0 | 28.0 | 72.0 | 20.0 | false | 0.0 |
| 47 | Frozen Mist Swell | Trap | Pads | GlassyBell | MetallicFM | 0.50 | 24 | 6.0 | 4 | 22.0 | 86.0 | 4 | 18.0 | 700.0 | 0.0 | 20.0 | 0.0 | 3 | 20.0 | 2 | 450.0 | 0.18 | 16.0 | 50.0 | 0.48 | 1.50 | 0.82 | 1.80 | 0.50 | 1.20 | 0.48 | 1.50 | 0.55 | 56.0 | 3 | 0 | 40.0 | 34.0 | 64.0 | 10.0 | false | 0.0 |
| 48 | Shadow Drone Pad | Trap | Pads | MetallicFM | GrittyReese | 0.42 | 0 | 0.0 | 4 | 26.0 | 78.0 | 8 | 22.0 | 800.0 | 0.0 | 20.0 | 28.0 | 2 | 18.0 | 5 | 800.0 | 0.60 | 20.0 | 55.0 | 0.50 | 1.70 | 0.88 | 1.90 | 0.55 | 1.40 | 0.38 | 1.60 | 0.28 | 72.0 | 1 | 0 | 26.0 | 16.0 | 48.0 | 65.0 | false | 0.0 |
| 49 | Dark Trap Bell | Trap | Plucks | PureSine | MetallicFM | 0.28 | 12 | 4.0 | 2 | 10.0 | 55.0 | 2 | 78.0 | 260.0 | 0.0 | 15.0 | 0.0 | 3 | 8.0 | 0 | 5200.0 | 0.16 | 38.0 | 75.0 | 0.001 | 0.58 | 0.0 | 0.48 | 0.001 | 0.30 | 0.0 | 0.28 | 1.0 | 6.0 | 0 | 0 | 0.0 | 32.0 | 34.0 | 16.0 | false | 0.0 |
| 50 | Eerie Plucked Harp | Trap | Plucks | WoodyMarimba | GlassyBell | 0.46 | 0 | 6.0 | 3 | 14.0 | 62.0 | 4 | 22.0 | 200.0 | 0.0 | 15.0 | 0.0 | 0 | 8.0 | 3 | 1800.0 | 0.40 | 36.0 | 75.0 | 0.002 | 0.42 | 0.02 | 0.36 | 0.002 | 0.26 | 0.0 | 0.24 | 1.2 | 18.0 | 0 | 0 | 8.0 | 34.0 | 24.0 | 24.0 | false | 0.0 |
| 51 | Ice Crystal Pluck | Trap | Plucks | GlassyBell | PulseSquare | 0.32 | 24 | -4.0 | 3 | 16.0 | 68.0 | 8 | 82.0 | 190.0 | 0.0 | 15.0 | 0.0 | 3 | 14.0 | 2 | 500.0 | 0.18 | 22.0 | 65.0 | 0.001 | 0.36 | 0.0 | 0.32 | 0.001 | 0.22 | 0.0 | 0.20 | 1.4 | 6.0 | 2 | 0 | 0.0 | 48.0 | 16.0 | 8.0 | false | 0.0 |
| 52 | Sinister Koto Synth | Trap | Plucks | MetallicFM | WoodyMarimba | 0.44 | 0 | 0.0 | 1 | 0.0 | 25.0 | 5 | 36.0 | 75.0 | 14.0 | 15.0 | 0.0 | 2 | 6.0 | 4 | 2400.0 | 0.52 | 64.0 | 85.0 | 0.001 | 0.28 | 0.0 | 0.20 | 0.001 | 0.16 | 0.0 | 0.14 | 1.8 | 0.0 | 0 | 0 | 0.0 | 6.0 | 8.0 | 32.0 | false | 0.0 |
| 53 | Piercing Trap Glide | Trap | Leads | SuperSaw | MetallicFM | 0.32 | 7 | 4.0 | 2 | 14.0 | 40.0 | 3 | 18.0 | 220.0 | 0.0 | 20.0 | 0.0 | 2 | 6.0 | 4 | 4800.0 | 0.26 | 32.0 | 75.0 | 0.006 | 0.30 | 0.88 | 0.20 | 0.006 | 0.25 | 0.70 | 0.20 | 5.0 | 8.0 | 0 | 0 | 0.0 | 6.0 | 6.0 | 55.0 | true | 90.0 |
| 54 | Rage Detuned Lead | Trap | Leads | SuperSaw | GrittyReese | 0.42 | 0 | 12.0 | 5 | 48.0 | 94.0 | 3 | 10.0 | 300.0 | 0.0 | 20.0 | 24.0 | 2 | 8.0 | 0 | 12000.0 | 0.16 | 22.0 | 60.0 | 0.004 | 0.35 | 0.90 | 0.24 | 0.004 | 0.30 | 0.75 | 0.22 | 3.5 | 8.0 | 1 | 0 | 24.0 | 10.0 | 12.0 | 72.0 | false | 0.0 |
| 55 | Dark Whistle Lead | Trap | Leads | HollowFlute | PureSine | 0.20 | 0 | 0.0 | 1 | 0.0 | 15.0 | 3 | 6.0 | 250.0 | -1.5 | 35.0 | 0.0 | 1 | 22.0 | 0 | 4400.0 | 0.12 | 12.0 | 55.0 | 0.020 | 0.30 | 0.88 | 0.26 | 0.018 | 0.25 | 0.75 | 0.24 | 5.5 | 20.0 | 0 | 0 | 0.0 | 34.0 | 48.0 | 14.0 | true | 120.0 |
| 56 | Buzzing Acid Lead | Trap | Leads | PulseSquare | AnalogSaw | 0.45 | 0 | 0.0 | 1 | 0.0 | 15.0 | 1 | 14.0 | 180.0 | 0.0 | 20.0 | 18.0 | 2 | 6.0 | 4 | 900.0 | 0.74 | 92.0 | 85.0 | 0.003 | 0.24 | 0.76 | 0.16 | 0.003 | 0.20 | 0.35 | 0.16 | 6.0 | 10.0 | 1 | 2 | 0.0 | 8.0 | 6.0 | 80.0 | true | 65.0 |
| 57 | Cinematic Trap Strings | Trap | Strings | LushString | GrittyReese | 0.30 | -12 | 5.0 | 5 | 24.0 | 86.0 | 1 | 6.0 | 400.0 | 0.0 | 20.0 | 24.0 | 2 | 10.0 | 4 | 2600.0 | 0.18 | 22.0 | 55.0 | 0.16 | 0.90 | 0.86 | 0.80 | 0.18 | 0.80 | 0.60 | 0.75 | 2.2 | 10.0 | 0 | 0 | 42.0 | 14.0 | 46.0 | 52.0 | false | 0.0 |
| 58 | Dark Tension Violins | Trap | Strings | LushString | MetallicFM | 0.24 | 0 | 6.0 | 4 | 22.0 | 78.0 | 5 | 10.0 | 350.0 | 0.0 | 20.0 | 0.0 | 1 | 12.0 | 2 | 350.0 | 0.22 | 20.0 | 55.0 | 0.09 | 0.80 | 0.82 | 0.65 | 0.10 | 0.70 | 0.55 | 0.60 | 7.5 | 52.0 | 4 | 1 | 16.0 | 14.0 | 36.0 | 26.0 | false | 0.0 |
| 59 | Gothic Choir Strings | Trap | Strings | VocalFormantOo | LushString | 0.46 | 12 | 4.0 | 5 | 26.0 | 88.0 | 1 | 6.0 | 500.0 | 0.0 | 20.0 | 22.0 | 1 | 14.0 | 0 | 2600.0 | 0.14 | 16.0 | 50.0 | 0.28 | 1.10 | 0.88 | 1.15 | 0.30 | 0.95 | 0.58 | 0.95 | 1.8 | 12.0 | 2 | 0 | 48.0 | 24.0 | 70.0 | 22.0 | false | 0.0 |
| 60 | Cold Staccato Strings | Trap | Strings | AnalogSaw | LushString | 0.38 | 0 | 0.0 | 3 | 18.0 | 68.0 | 1 | 8.0 | 140.0 | 3.0 | 12.0 | 14.0 | 2 | 6.0 | 4 | 3800.0 | 0.24 | 48.0 | 80.0 | 0.003 | 0.16 | 0.0 | 0.14 | 0.003 | 0.14 | 0.0 | 0.12 | 1.0 | 0.0 | 0 | 0 | 0.0 | 6.0 | 10.0 | 30.0 | false | 0.0 |

### 4.2 `AngelBass` Factory Presets (24 Presets)

Source: `src/audio/native/devices/AngelBassPresets.cpp` (lines 26–118).
All 24 presets also set: `output_gain = 0.0`.

Legend for integer indices:
- `flavor`: `0=808, 1=Log Drum, 2=Sub/Moog, 3=Reese`
- `driveMode`: `0=Warm Tube, 1=Tape Sat, 2=Hard Clip, 3=Wavefold`

| # | Name | Genre | Cat | flavor | punch | decayMs | drive | driveMode | toneHz | fltEnvAmt | width | reeseMotion | glideMs | subBoost | subOctave |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 1 | Spinzy Punch 808 | Trap | Bass808 | 0 | 76.0 | 1050.0 | 38.0 | 0 | 2400.0 | 35.0 | 0.0 | 0.0 | 26.0 | 48.0 | false |
| 2 | Zay Clean 808 | Trap | Bass808 | 0 | 36.0 | 900.0 | 4.0 | 0 | 720.0 | 10.0 | 0.0 | 0.0 | 18.0 | 68.0 | false |
| 3 | Distorted Rage 808 | Trap | Bass808 | 0 | 84.0 | 1350.0 | 88.0 | 3 | 7500.0 | 60.0 | 10.0 | 0.0 | 35.0 | 45.0 | false |
| 4 | Long Glide Sub 808 | Trap | Bass808 | 0 | 42.0 | 3200.0 | 22.0 | 1 | 1300.0 | 15.0 | 0.0 | 0.0 | 115.0 | 75.0 | false |
| 5 | Warm Tape 808 | R&B | Bass808 | 0 | 30.0 | 1450.0 | 48.0 | 1 | 950.0 | 20.0 | 0.0 | 0.0 | 32.0 | 58.0 | false |
| 6 | Short Bouncy 808 | Trap | Bass808 | 0 | 92.0 | 220.0 | 32.0 | 2 | 2800.0 | 45.0 | 0.0 | 0.0 | 12.0 | 35.0 | false |
| 7 | Dark Saturated 808 | Trap | Bass808 | 0 | 66.0 | 1700.0 | 72.0 | 2 | 3200.0 | 40.0 | 6.0 | 0.0 | 40.0 | 60.0 | false |
| 8 | Soft R&B 808 | R&B | Bass808 | 0 | 12.0 | 1300.0 | 8.0 | 0 | 560.0 | 5.0 | 0.0 | 0.0 | 48.0 | 82.0 | false |
| 9 | Classic Amapiano Log | Afrobeats | LogDrum | 1 | 66.0 | 520.0 | 24.0 | 0 | 2400.0 | 60.0 | 0.0 | 0.0 | 18.0 | 55.0 | false |
| 10 | Deep Woody Log Drum | Afrobeats | LogDrum | 1 | 58.0 | 240.0 | 8.0 | 0 | 1200.0 | 85.0 | 0.0 | 0.0 | 12.0 | 65.0 | false |
| 11 | Bouncy Lagos Log | Afrobeats | LogDrum | 1 | 95.0 | 410.0 | 42.0 | 1 | 5600.0 | 95.0 | 6.0 | 0.0 | 20.0 | 25.0 | false |
| 12 | Punchy Afro Knock | Afrobeats | LogDrum | 1 | 88.0 | 320.0 | 46.0 | 2 | 3400.0 | 75.0 | 0.0 | 0.0 | 10.0 | 45.0 | false |
| 13 | Soft Muted Log | Afrobeats | LogDrum | 1 | 34.0 | 480.0 | 12.0 | 1 | 900.0 | 30.0 | 0.0 | 0.0 | 25.0 | 70.0 | false |
| 14 | Heavy Club Log | Afrobeats | LogDrum | 1 | 74.0 | 820.0 | 76.0 | 2 | 3800.0 | 75.0 | 10.0 | 0.0 | 20.0 | 82.0 | true |
| 15 | Toronto Warm Moog | R&B | SubMoog | 2 | 65.0 | 1600.0 | 38.0 | 0 | 420.0 | 90.0 | 8.0 | 0.0 | 45.0 | 55.0 | true |
| 16 | Silky R&B Sub | R&B | SubMoog | 2 | 20.0 | 2200.0 | 14.0 | 1 | 620.0 | 20.0 | 0.0 | 0.0 | 65.0 | 70.0 | false |
| 17 | Afro Round Sub | Afrobeats | SubMoog | 2 | 32.0 | 1400.0 | 22.0 | 0 | 840.0 | 40.0 | 0.0 | 0.0 | 36.0 | 64.0 | false |
| 18 | Creamy Glide Bass | R&B | SubMoog | 2 | 48.0 | 1900.0 | 62.0 | 1 | 2400.0 | 55.0 | 14.0 | 0.0 | 120.0 | 52.0 | true |
| 19 | Deep Sine Foundation | R&B | SubMoog | 2 | 10.0 | 2400.0 | 0.0 | 0 | 320.0 | 0.0 | 0.0 | 0.0 | 35.0 | 85.0 | false |
| 20 | Dark Trap Reese | Trap | Reese | 3 | 28.0 | 2400.0 | 45.0 | 0 | 2200.0 | 25.0 | 88.0 | 95.0 | 65.0 | 60.0 | true |
| 21 | Wide Midnight Reese | R&B | Reese | 3 | 18.0 | 2600.0 | 26.0 | 1 | 1250.0 | 15.0 | 84.0 | 45.0 | 80.0 | 58.0 | true |
| 22 | Filtered R&B Reese | R&B | Reese | 3 | 16.0 | 2500.0 | 15.0 | 0 | 420.0 | 10.0 | 55.0 | 20.0 | 70.0 | 66.0 | false |
| 23 | Gritty Saw Reese | Trap | Reese | 3 | 40.0 | 2200.0 | 84.0 | 3 | 5200.0 | 45.0 | 96.0 | 75.0 | 55.0 | 52.0 | true |
| 24 | Underwater Reese | R&B | Reese | 3 | 14.0 | 2800.0 | 22.0 | 1 | 680.0 | 15.0 | 74.0 | 55.0 | 90.0 | 66.0 | false |
