# AngelDaw Deep DSP & Preset Audit — `DynamicEqDevice`, `DrumBussDevice` & `TruePeakLimiterDevice`

This document is a **read-only, verbatim technical audit** of three native AngelDaw DSP devices:
1. **`DynamicEqDevice`** (`angeldaw.dynamic_eq`) — 8-Band ZDF/TPT Dynamic Equalizer
2. **`DrumBussDevice`** (`angeldaw.drum_buss`) — 2x Oversampled Analog Drum Buss Processor
3. **`TruePeakLimiterDevice`** (`angeldaw.true_peak_limiter`) — 4x Oversampled True-Peak Brickwall Limiter

Source files audited:
- `src/audio/native/devices/DynamicEqDevice.h` (lines 1–160) & `DynamicEqDevice.cpp` (lines 1–632)
- `src/audio/native/devices/DrumBussDevice.h` (lines 1–87) & `DrumBussDevice.cpp` (lines 1–330)
- `src/audio/native/devices/TruePeakLimiterDevice.h` (lines 1–96) & `TruePeakLimiterDevice.cpp` (lines 1–306)

---

## PART 1 — `DynamicEqDevice` (`angeldaw.dynamic_eq`)

### 1.1 Architecture, Base Class & Parameter Inventory
- **Constructor** (`DynamicEqDevice.cpp:144-164`):
  `NativeDeviceBase(createParameterLayout(), /*hasSidechainBus=*/true, /*useBaseMixAndOutput=*/true)`
  - Oversampling: **Off** (`OversamplingMode::Off`).
  - Reported PDC latency: **`0` samples** (`extraLatencySamples_ = 0`).
  - Total parameters: **106** (`8 bands × 13 per-band params` + `mix` + `output_gain`).

#### Per-Band Parameters (`b{0..7}_*`, `DynamicEqDevice.cpp:47-138`)

| Suffix | Display Name | Type | Range / Choices | Step | Skew | Default | Smoothing |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| `enabled` | Band N Enabled | Bool | `false` / `true` | — | — | `true` (`b0..b3`), `false` (`b4..b7`) | None (block-rate) |
| `type` | Band N Type | Choice | `0: Bell`, `1: Low Shelf`, `2: High Shelf`, `3: Low Cut 12`, `4: Low Cut 24`, `5: Low Cut 48`, `6: High Cut 12`, `7: High Cut 24`, `8: High Cut 48`, `9: Notch`, `10: Band Pass` | — | — | `0` (Bell) | None (block-rate) |
| `freq` | Band N Freq | Float (Hz) | `20.0 .. 20000.0` | `0.1` | centre `1000.0` | `{60, 160, 400, 1000, 2500, 6000, 10000, 16000}` | `15 ms` linear (`bp.freq`) |
| `gain` | Band N Gain | Float (dB) | `-24.0 .. 24.0` | `0.05` | `1.0` | `0.0` | `15 ms` linear (`bp.gain`) |
| `q` | Band N Q | Float | `0.1 .. 18.0` | `0.01` | centre `1.0` | `1.0` | `15 ms` linear (`bp.q`) |
| `dyn_enable` | Band N Dyn Enable | Bool | `false` / `true` | — | — | `false` | None (block-rate) |
| `dyn_thresh` | Band N Dyn Thresh | Float (dB) | `-60.0 .. 0.0` | `0.1` | `1.0` | `-18.0` | None (block-rate) |
| `dyn_range` | Band N Dyn Range | Float (dB) | `-24.0 .. 24.0` | `0.1` | `1.0` | `-6.0` | None (block-rate) |
| `attack` | Band N Attack | Float (ms) | `0.5 .. 100.0` | `0.1` | centre `10.0` | `10.0` | None (block-rate) |
| `release` | Band N Release | Float (ms) | `10.0 .. 500.0` | `0.5` | centre `80.0` | `100.0` | None (block-rate) |
| `ch_mode` | Band N Channel | Choice | `0: Stereo`, `1: Mid`, `2: Side`, `3: Left`, `4: Right` | — | — | `0` (Stereo) | None (block-rate) |
| `solo` | Band N Solo | Bool | `false` / `true` | — | — | `false` | None (block-rate) |
| `ext_sc` | Band N Ext Sidechain | Bool | `false` / `true` | — | — | `false` | None (block-rate) |

#### Global Parameters (`DynamicEqDevice.cpp:140`)
- `mix`: `0.0 .. 100.0 %` (step `0.1`, default `100.0`, 12 ms 1-pole IIR in `NativeDeviceBase`).
- `output_gain`: `-24.0 .. 12.0 dB` (step `0.1`, default `0.0`, 12 ms 1-pole IIR in `NativeDeviceBase`).

### 1.2 8-Band ZDF/TPT Filter Engine (`DynamicEqDevice.h:82-108`, `DynamicEqDevice.cpp:181-274`)
- **State-Variable Filter Topology (Cytomic / Andrew Simper TPT SVF):**
  ```cpp
  v3 = v0 - ic2eq;
  v1 = c.a1 * ic1eq + c.a2 * v3;
  v2 = ic2eq + c.a2 * ic1eq + c.a3 * v3;
  ic1eq = 2.0f * v1 - ic1eq;
  ic2eq = 2.0f * v2 - ic2eq;
  out = c.m0 * v0 + c.m1 * v1 + c.m2 * v2;
  ```
- **Pre-warping & Nyquist Clamping** (`DynamicEqDevice.cpp:187-190`):
  - `fs = max(8000.0, sampleRate)`
  - `fc = clamp(freqHz, 10.0f, 0.48f * fs)`
  - `safeQ = clamp(q, 0.1f, 18.0f)`
  - `g0 = tan(kPi * fc / fs)` (bilinear pre-warped; cramping occurs near Nyquist since no oversampling is used).
- **Exact Coefficient Formulas for All 11 Band Types** (`A = pow(10, clamp(gainDb, -36, 36) / 40)`):
  - **`Bell` (0):** `k = 1 / (safeQ * A)`, `a1 = 1 / (1 + g0*(g0+k))`, `a2 = g0*a1`, `a3 = g0*a2`, `m0 = 1`, `m1 = k*(A*A - 1)`, `m2 = 0`.
  - **`LowShelf` (1):** `g = g0 / sqrt(A)`, `k = 1 / safeQ`, `a1..a3` from `(g, k)`, `m0 = 1`, `m1 = k*(A - 1)`, `m2 = A*A - 1`.
  - **`HighShelf` (2):** `g = g0 * sqrt(A)`, `k = 1 / safeQ`, `a1..a3` from `(g, k)`, `m0 = A*A`, `m1 = k*(1 - A)*A`, `m2 = 1 - A*A`.
  - **`LowCut12/24/48` (3, 4, 5):** `k = 1 / safeQ`, `m0 = 1`, `m1 = -k`, `m2 = -1`. Cascaded `numStages = 1` (12 dB/oct), `2` (24 dB/oct), or `4` (48 dB/oct) identical stages using `safeQ` on every stage.
  - **`HighCut12/24/48` (6, 7, 8):** `k = 1 / safeQ`, `m0 = 0`, `m1 = 0`, `m2 = 1`. Cascaded `1`, `2`, or `4` stages.
  - **`Notch` (9):** `k = 1 / safeQ`, `m0 = 1`, `m1 = -k`, `m2 = 0`.
  - **`BandPass` (10):** `k = 1 / safeQ`, `m0 = 0`, `m1 = k` (normalized 0 dB peak), `m2 = 0`.
- **Update Cadence:** `freq`, `gain`, and `q` are smoothed **per-sample** via `getNext()`, and `computeCoeffs()` is recomputed **per-sample** (`DynamicEqDevice.cpp:439-441, 488`).

### 1.3 Per-Band Dynamic Engine (`DynamicEqDevice.cpp:424-488`)
- **Sidechain Routing:** If `ext_sc == true` and external sidechain buffer is present with `>= numSamples`, reads `scL[i]`/`scR[i]`; otherwise reads current band's input `inL`/`inR` (post previous bands!).
  - Channel collapse: `Stereo`/`Mid` -> `0.5*(L+R)`, `Side` -> `0.5*(L-R)`, `Left` -> `L`, `Right` -> `R`.
- **Sidechain Extraction Filter (`dsp.scFilter`):**
  - `LowCut12/24/48` -> `BandType::LowCut12`; `HighCut12/24/48` -> `BandType::HighCut12`; all others -> `BandType::BandPass` at `(freq, 0 dB, q)`.
  - `filteredDet = abs(dsp.scFilter.process(detSig, scCoeffs))` (**Peak** rectifier).
- **Ballistics & Gain Law:**
  - `attCoeff = exp(-1 / (max(0.5, attMs) * 0.001 * sr))`, `relCoeff = exp(-1 / (max(5.0, relMs) * 0.001 * sr))`.
  - `dsp.envelope = (filteredDet > dsp.envelope ? attCoeff : relCoeff) * dsp.envelope + (1 - coeff) * filteredDet`.
  - `envDb = 20 * log10(max(dsp.envelope, 1e-7f))`.
  - Hard-knee linear ramp over a fixed **24 dB window** above `threshDb`:
    ```cpp
    if (envDb > threshDb) {
        const float over = clamp((envDb - threshDb) / 24.0f, 0.0f, 1.0f);
        dynOffsetDb = over * rangeDb; // negative = cut, positive = upward boost
    }
    dsp.smoothedDynGainDb = 0.92f * dsp.smoothedDynGainDb + 0.08f * dynOffsetDb;
    ```
  - `effectiveGain = clamp(staticGain + lastDynOffsetDb, -36.0f, 36.0f)` applied **per-sample** to `computeCoeffs()`.

### 1.4 Channel Modes & Band Solo (`DynamicEqDevice.cpp:490-555`)
- **Stereo:** Filters `inL` through `stagesL`, `inR` through `stagesR`.
- **Mid:** `mid = 0.5*(inL + inR)`, `side = 0.5*(inL - inR)`, filters `mid` through `stagesL`, outputs `L = mid + side`, `R = mid - side`.
- **Side:** Filters `side` through `stagesR`, outputs `L = mid + side`, `R = mid - side`.
- **Left / Right:** Filters only `inL` (`stagesL`) or `inR` (`stagesR`).
- **Band Solo:** When any enabled band has `solo == true`, all normal EQ processing is skipped (`continue`), and each soloed band runs `inL`/`inR` through a `BandPass` SVF (`soloFilterL_[b]`/`soloFilterR_[b]`) at `(freq, 0 dB, q)` and sums into `soloAccumL_`/`soloAccumR_` with no gain compensation or click-free crossfade.

### 1.5 Complete Factory Preset Dump (`DynamicEqDevice.cpp:565-630` — 6 Presets)
*(Omitted keys on all presets: `*_solo`, `*_ext_sc`, `*_ch_mode` on non-M/S presets, and `*_attack`/`*_release`/`*_dyn_thresh`/`*_dyn_range` on static bands.)*

1. **Vocal Clarity:** `b0`: ON, LC24, 95 Hz, 0 dB, Q 0.71, dyn OFF | `b1`: ON, Bell, 240 Hz, -2.5 dB, Q 1.4, dyn ON (thresh -22, range -4) | `b2`: ON, Bell, 3200 Hz, +2.5 dB, Q 1.1, dyn OFF | `b3`: ON, HighShelf, 10500 Hz, +3.0 dB, Q 0.71, dyn OFF | `b4..b7`: OFF | `mix`: 100, `output_gain`: 0.
2. **Vocal De-Esser 6.5 kHz:** `b0`: ON, LC24, 80 Hz, 0 dB, Q 0.71, dyn OFF | `b1`: ON, Bell, 6500 Hz, 0 dB, Q 2.5, dyn ON (thresh -26, range -10, att 1.5 ms, rel 45 ms) | `b2`: ON, Bell, 9200 Hz, 0 dB, Q 2.0, dyn ON (thresh -28, range -6, att 2.0 ms, rel 55 ms) | `b3..b7`: OFF | `mix`: 100, `output_gain`: 0.
3. **808 Mud Tamer:** `b0`: ON, LC12, 28 Hz, 0 dB, Q 0.71, dyn OFF | `b1`: ON, Bell, 58 Hz, +2.0 dB, Q 1.2, dyn OFF | `b2`: ON, Bell, 180 Hz, -1.5 dB, Q 1.6, dyn ON (thresh -20, range -7.5, att 5 ms, rel 90 ms) | `b3`: ON, Bell, 850 Hz, +2.0 dB, Q 1.0, dyn OFF | `b4..b7`: OFF | `mix`: 100, `output_gain`: 0.
4. **Harsh Hat Tamer:** `b0`: ON, LC24, 350 Hz, 0 dB, Q 0.71, dyn OFF | `b1`: ON, Bell, 4500 Hz, -1.0 dB, Q 2.2, dyn ON (thresh -24, range -8, att 1.0 ms, rel 40 ms) | `b2`: ON, Bell, 8200 Hz, -1.5 dB, Q 2.8, dyn ON (thresh -22, range -9, att 0.8 ms, rel 35 ms) | `b3..b7`: OFF | `mix`: 100, `output_gain`: 0.
5. **Mid/Side Air:** `b0`: ON, LC24, 120 Hz, 0 dB, Q 0.71, Side, dyn OFF | `b1`: ON, Bell, 280 Hz, -1.5 dB, Q 1.1, Mid, dyn OFF | `b2`: ON, HighShelf, 9000 Hz, +3.5 dB, Q 0.71, Side, dyn OFF | `b3`: ON, Bell, 2500 Hz, +1.2 dB, Q 0.9, Mid, dyn OFF | `b4..b7`: OFF | `mix`: 100, `output_gain`: 0.
6. **Clean HPF 80 Hz:** `b0`: ON, LC24, 80 Hz, 0 dB, Q 0.71, Stereo, dyn OFF | `b1..b7`: OFF | `mix`: 100, `output_gain`: 0.

---

## PART 2 — `DrumBussDevice` (`angeldaw.drum_buss`)

### 2.1 Architecture & Parameter Inventory
- **Constructor** (`DrumBussDevice.cpp:40-48`):
  `NativeDeviceBase(createParameterLayout(), /*hasSidechainBus=*/false, /*useBaseMixAndOutput=*/true)`
  - Oversampling: **Always `2x`** (`setOversamplingMode(OversamplingMode::x2)` in constructor & `prepareNative()`).
  - Smoothed params are reset to `getEffectiveProcessingSampleRate()` (`2x` SR) by `NativeDeviceBase::prepareToPlay()`.
  - Built-in compressor: **None** (only Transient Shaper + Drive + Crunch + Damp + Boom).

| Parameter ID | Display Name | Type | Range / Choices | Step | Skew | Default | Smoothing |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| `drive_amount` | Drive | Float (%) | `0.0 .. 100.0` | `0.1` | `1.0` | `20.0` | `15 ms` linear |
| `drive_type` | Drive Type | Choice | `0: Soft`, `1: Medium`, `2: Hard` | — | — | `1` (Medium) | None (block-rate) |
| `crunch` | Crunch | Float (%) | `0.0 .. 100.0` | `0.1` | `1.0` | `15.0` | `15 ms` linear |
| `damp_hz` | Damp | Float (Hz) | `500.0 .. 20000.0` | `1.0` | centre `4500.0` | `14000.0` | `15 ms` linear |
| `transients` | Transients | Float (%) | `-100.0 .. 100.0` | `0.1` | `1.0` | `0.0` | `15 ms` linear |
| `trans_attack` | Attack | Float (ms) | `1.0 .. 50.0` | `0.1` | centre `10.0` | `8.0` | None (block-rate) |
| `trans_sustain` | Sustain | Float (ms) | `30.0 .. 500.0` | `1.0` | centre `150.0` | `150.0` | None (block-rate) |
| `boom_level` | Boom | Float (%) | `0.0 .. 100.0` | `0.1` | `1.0` | `0.0` | `15 ms` linear |
| `boom_decay` | Decay | Float (ms) | `50.0 .. 1500.0` | `1.0` | centre `350.0` | `350.0` | None (block-rate) |
| `boom_freq` | Freq | Float (Hz) | `28.0 .. 90.0` | `0.1` | centre `50.0` | `50.0` | None (block-rate) |
| `boom_key_lock` | Lock to Key | Bool | `false` / `true` | — | — | `false` | None (block-rate) |
| `boom_octave` | Boom Octave | Choice | `0: Sub (30-60 Hz)`, `1: Low (60-120 Hz)` | — | — | `0` (Sub) | None (block-rate) |
| `mix` | Mix | Float (%) | `0.0 .. 100.0` | `0.1` | `1.0` | `100.0` | `12 ms` 1-pole IIR (`NativeDeviceBase`) |
| `output_gain` | Output | Float (dB) | `-24.0 .. 12.0` | `0.1` | `1.0` | `0.0` | `12 ms` 1-pole IIR (`NativeDeviceBase`) |

### 2.2 Signal Flow & Exact DSP Math (`DrumBussDevice.cpp:12-38, 185-328`)
All stages run inside the **2x oversampled** block (`fs = ctx.sampleRate`):
1. **Dual-Envelope `Transients` Shaper** (`DrumBussDevice.cpp:198-201, 274-293`):
   - `fastAtkCoeff = exp(-1 / (0.001 * transAtkMs * fs))`, `fastRelCoeff = exp(-1 / (0.025 * fs))` (fixed 25 ms).
   - `slowAtkCoeff = exp(-1 / (0.001 * transSusMs * 0.5 * fs))`, `slowRelCoeff = exp(-1 / (0.001 * transSusMs * fs))`.
   - Per channel: `diff = max(0.0f, fastEnv - slowEnv)`, `ratio = clamp(diff / (slowEnv + 1e-4f), 0.0f, 2.5f)`.
   - Positive (`transAmt > 0`): `tGain = 1.0f + transAmt * 1.8f * ratio` (max `5.5x` = `+14.8 dB`).
   - Negative (`transAmt < 0`): `tGain = 1.0f / (1.0f + (-transAmt) * 2.2f * ratio)` (min `0.154x` = `-16.3 dB`).
2. **Main `Drive` Waveshaper** (`DrumBussDevice.cpp:12-37`, no ADAA, no DC blocker):
   - **`Soft` (0):** `g = 1 + drive01 * 4.5f; y = tanh(x * g) / tanh(g);`
   - **`Medium` (1):** `g = 1 + drive01 * 6.5f; xd = x * g; asym = tanh(xd + 0.14f * xd * xd) - 0.08f * drive01; y = clamp(asym / max(0.5f, tanh(g)), -1.25f, 1.25f);`
     - **Note:** At silence (`x = 0`), `Medium` outputs a constant DC offset of **`-0.08f * drive01 / max(0.5f, tanh(g))`**!
   - **`Hard` (2):** `g = 1 + drive01 * 10.0f; xd = x * g; y = (0.55f * clamp(xd, -1, 1) + 0.45f * (2/pi)*atan(xd * 1.4f)) / (1 + 0.4f*(g - 1));`
3. **`Crunch` Stage (Mid-High 600 Hz – 8 kHz)** (`DrumBussDevice.cpp:204-205, 299-306`):
   - 1-pole HP at `600 Hz` (`crunchHpCoeff = exp(-2*pi*600/fs)`) followed by 1-pole LP at `8 kHz` (`crunchLpCoeff = exp(-2*pi*8000/fs)`).
   - `crunched = tanh(band * (1.0f + crunch01 * 7.5f))`, summed in parallel: `x += (crunched - band) * crunch01 * 0.65f;` (no DC blocker, no phase alignment).
4. **`Damp` Filter (Post-Saturation)** (`DrumBussDevice.cpp:242-247, 309-316`):
   - 12 dB/oct Butterworth (`dampK = sqrt(2)`) TPT SVF Low-Pass (`v2` output), `dampHz` clamped `500 .. min(20000, 0.47 * fs)`, recomputed per-sample.
5. **Project-Key-Locked `Sub Boom`** (`DrumBussDevice.cpp:157-167, 208-227, 253-269, 317`):
   - Key lock: `root = ((projectKeyRootMidi % 12) + 12) % 12; midi = 36 + root; freq = 440 * 2^((midi - 69)/12);` octave-folded into `[30, 60] Hz` (`Sub`) or `[60, 120] Hz` (`Low`).
   - Generator: Mono sum `0.5*(inL + inR)` -> 1-pole pre-LP at `150 Hz` -> `exciterIn = tanh(boomPreLpState_ * 1.5f)` -> self-resonating TPT SVF bandpass (`v1`) with `boomQ = clamp(0.001 * boomDecayMs * boomFreqHz * 0.45f, 3.0f, 45.0f)` and `tanh` state limiting on `boomResIc1_`/`boomResIc2_`.
   - Output: `boomOut = v1 * boomLevel01 * 0.75f`, summed mono into both channels after `Damp`: `y = v2 + boomOut`.

### 2.3 Complete Factory Preset Dump (`DrumBussDevice.cpp:122-155` — 6 Presets)
*(Omitted keys per preset: `trans_attack`, `trans_sustain`, `boom_decay`, `boom_freq`, `boom_key_lock`, `boom_octave` are omitted on several presets.)*

| Preset | `drive_amount` | `drive_type` | `crunch` | `damp_hz` | `transients` | `trans_attack` | `trans_sustain` | `boom_level` | `boom_decay` | `boom_freq` | `boom_key_lock` | `boom_octave` | `mix` | `output_gain` |
| :--- | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: |
| Init Punch | `20` | `1` | `15` | `14000` | `0` | *(omit)* | *(omit)* | `0` | *(omit)* | *(omit)* | `0` | *(omit)* | `100` | `0.0` |
| 808 Key-Locked Sub | `28` | `0` | `10` | `12000` | `15` | *(omit)* | *(omit)* | `45` | `550` | *(omit)* | `1` | `0` | `100` | `-1.0` |
| Punchy Drum Kit | `35` | `1` | `25` | `15000` | `35` | `6.0` | `140` | `18` | `260` | `52` | `0` | *(omit)* | `100` | `-1.5` |
| Aggressive Breakbeat | `65` | `2` | `55` | `9500` | `50` | `4.0` | `110` | `12` | `180` | *(omit)* | *(omit)* | *(omit)* | `90` | `-2.5` |
| Tight Techno Kick | `40` | `0` | `18` | `11000` | `25` | *(omit)* | *(omit)* | `55` | `220` | *(omit)* | `1` | `0` | `100` | `-2.0` |
| Lo-Fi Tape Crunch | `50` | `0` | `40` | `4200` | `-30` | *(omit)* | *(omit)* | `0` | *(omit)* | *(omit)* | *(omit)* | *(omit)* | `100` | `0.0` |

---

## PART 3 — `TruePeakLimiterDevice` (`angeldaw.true_peak_limiter`)

### 3.1 Architecture & Parameter Inventory
- **Constructor** (`TruePeakLimiterDevice.cpp:52-59`):
  `NativeDeviceBase(createLayout(), /*hasSidechainBus=*/false, /*useBaseMixAndOutput=*/false)`
  - Oversampling: `OversamplingMode::x4` when `true_peak_4x == true`, `Off` when `false`.
  - Reported PDC latency: `oversampler4x_->getLatencyInSamples() + lookaheadBaseSamples` (`setExtraLatencySamples(lookaheadBaseSamples)`).

| Parameter ID | Display Name | Type | Range / Choices | Step | Skew | Default | Smoothing |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| `gain` | Gain | Float (dB) | `0.0 .. 24.0` | `0.1` | `1.0` | `0.0` | `15 ms` linear |
| `ceiling` | Ceiling | Float (dBTP) | `-6.0 .. 0.0` | `0.05` | `1.0` | `-0.3` | `15 ms` linear |
| `release` | Release | Float (ms) | `10.0 .. 500.0` | `1.0` | `0.5` | `100.0` | `15 ms` linear |
| `auto_release` | Auto Release | Bool | `false` / `true` | — | — | `true` | None (block-rate) |
| `mode` | Mode | Choice | `0: Transparent`, `1: Punchy`, `2: Clip-Limit` | — | — | `0` | None (block-rate) |
| `true_peak_4x` | True Peak 4x | Bool | `false` / `true` | — | — | `true` | None (block-rate) |
| `lookahead` | Lookahead | Float (ms) | `1.0 .. 10.0` | `0.1` | `1.0` | `4.0` | None (integer sample jump) |
| `stereo_link` | Stereo Link | Float (%) | `0.0 .. 100.0` | `1.0` | `1.0` | `100.0` | `15 ms` linear |
| `delta` | Delta | Bool | `false` / `true` | — | — | `false` | None (block-rate) |

### 3.2 True-Peak Detection, Lookahead & Brickwall Math (`TruePeakLimiterDevice.cpp:108-274`)
- **4x Oversampling Pipeline:** Entire `processNativeBlock()` runs inside the `4x` oversampled block (`sr = 4 * baseSr`) when `true_peak_4x == true`.
  - Downsampling polyphase ripple guard: `safeCeiling = ceilingLin * 0.998f` (`~-0.017 dB` margin), followed by a hard clamp `clamp(lim, -ceilingLin, ceilingLin)` **inside** the 4x block (before downsampling).
- **Lookahead & Monotonic-Deque Peak Tracker:**
  - Buffer capacity: `delayCap_ = max(256, ceil(sampleRate * 4.0 * 0.012) + 32)`.
  - `lookaheadSamples = clamp(lround(lookaheadMs * 0.001 * sr), 1, delayCap_ - 2)`.
  - `pushDeque()` maintains an $O(1)$-amortized sliding-window maximum over `[sampleCounter_ - lookaheadSamples, sampleCounter_]` for L and R.
- **Stereo Link:**
  - `maxPeak = max(winPeakL, winPeakR)`
  - `detPeakL = winPeakL + link * (maxPeak - winPeakL)`, `detPeakR = winPeakR + link * (maxPeak - winPeakR)`.
  - `reqGain = (detPeak > safeCeiling) ? (safeCeiling / detPeak) : 1.0f`.
- **Dual-Stage Envelope & Auto Release:**
  - Attack: `attCoeff = 1.0f - exp(-4.0f / max(1, lookaheadSamples))` (~98% within lookahead).
  - Stage-1 Fast Release: `6.0 ms` (`Punchy`) or `14.0 ms` (`Transparent` / `Clip-Limit`).
  - Stage-2 Slow Release + Auto-Release:
    ```cpp
    autoHoldCoeff = 1.0f - exp(-1.0f / (0.15 * sr));
    autoRelHold_ += autoHoldCoeff * ((1.0f - min(reqGainL, reqGainR)) - autoRelHold_);
    effRelMs = autoRel ? clamp(releaseMs * (0.45f + 1.4f * autoRelHold_), 10.0f, 650.0f) : releaseMs;
    slowRelCoeff = 1.0f - exp(-1.0f / (effRelMs * 0.001 * sr));
    ```
  - `g = min(envFast, envSlow)`.
- **Mode Differences:**
  - **`Transparent` (0):** `stage1RelMs = 14.0 ms`, no pre-clipping.
  - **`Punchy` (1):** `stage1RelMs = 6.0 ms`, no pre-clipping.
  - **`Clip-Limit` (2):** Pre-lookahead soft clipper `in = safeCeiling * tanh(in / safeCeiling)` + `stage1RelMs = 14.0 ms`.

### 3.3 `Delta` Audition & Loudness Metering (`TruePeakLimiterDevice.cpp:250-273`)
- **`Delta`:** Computes `clamp(delL - limL, -1.0f, 1.0f)` **inside** the 4x block using `delL` (the lookahead-delayed, gain-driven input) minus `limL` (the limited output) — so `delL` and `limL` are **exact sample-aligned** at both lookahead and 4x oversampling!
- **Short-Term LUFS:** 3-second exponential RMS (`lufsAlpha = 1 - exp(-1 / (3.0 * sr))`), **unweighted** (no K-weighting filter): `lufs = clamp(-0.691f + 10 * log10(max(lufsMeanSq_, 1e-9f)), -70.0f, 0.0f)`.
- **True-Peak Telemetry:** `dbtp = clamp(20 * log10(max(blockMaxOutPeak, 1e-6f)), -90.0f, 3.0f)` measured at 4x rate before downsampling.

### 3.4 Complete Factory Preset Dump (`TruePeakLimiterDevice.cpp:276-304` — 5 Presets)
*(All 9 parameters explicitly authored in every preset.)*

| Preset | `gain` | `ceiling` | `release` | `auto_release` | `mode` | `true_peak_4x` | `lookahead` | `stereo_link` | `delta` |
| :--- | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: |
| Master Bus Safety | `2.0` | `-0.3` | `120` | `1` | `0` (Transparent) | `1` | `4.0` | `100` | `0` |
| Trap Loud -1.0 dBTP | `7.5` | `-1.0` | `60` | `1` | `1` (Punchy) | `1` | `3.0` | `90` | `0` |
| Streaming Clean -1.0 dBTP | `3.5` | `-1.0` | `140` | `1` | `0` (Transparent) | `1` | `5.0` | `100` | `0` |
| Drum Bus Clipper | `6.0` | `-0.5` | `45` | `0` | `2` (Clip-Limit) | `1` | `2.0` | `75` | `0` |
| Broadcast Brickwall | `1.5` | `-1.0` | `180` | `1` | `0` (Transparent) | `1` | `6.0` | `100` | `0` |

---

## PART 4 — KEY ENGINEERING FINDINGS

1. **`DrumBussDevice` `Medium` Drive Constant DC Offset at Silence (`DrumBussDevice.cpp:22`):**
   - `asym = tanh(xd + 0.14f * xd * xd) - 0.08f * drive01;` outputs `-0.08f * drive01 / max(0.5f, tanh(g))` when `x = 0` with **no DC blocker** anywhere in `DrumBussDevice`.
2. **`DrumBussDevice` Stale Preset State (`DrumBussDevice.cpp:122-155`):**
   - Several presets omit `boom_key_lock`, `boom_octave`, `boom_decay`, `boom_freq`, `trans_attack`, and `trans_sustain`, leaking previous preset values across switches.
3. **`DynamicEqDevice` Sample-Rate-Dependent Dynamic Gain Smoother & Stale Preset State (`DynamicEqDevice.cpp:480, 565-630`):**
   - `dsp.smoothedDynGainDb = 0.92f * dsp.smoothedDynGainDb + 0.08f * dynOffsetDb;` uses a hardcoded sample-rate-dependent IIR (~0.25 ms at 48 kHz, ~0.12 ms at 96 kHz).
   - Presets omit `*_ch_mode`, `*_solo`, `*_ext_sc`, and `*_attack`/`*_release` on non-M/S or static bands, leaking stale state when switching away from `Mid/Side Air` or soloed bands.
   - `Band Solo` has no click-free crossfade and skips normal EQ processing abruptly.
4. **`TruePeakLimiterDevice` Downsampling Ripple & Unweighted LUFS (`TruePeakLimiterDevice.cpp:178, 245-246, 251-263`):**
   - The `0.998f` (`-0.017 dB`) margin before the 4x polyphase IIR downsampler can still allow minor (`~0.05–0.15 dB`) inter-sample overshoot on extreme square-wave/hard-clipped transients; a post-downsample safety clamp or `-0.05 dB` margin guarantees strict `<= Ceiling`.
   - `shortTermLufs_` lacks ITU-R BS.1770-4 K-weighting (pre-filter high-shelf + RLB high-pass), so sub-heavy tracks read louder in LUFS than standard K-weighted meters.
