# AngelDaw Deep DSP & Preset Audit — Compressors (`MultiCompDevice` & `OttMultibandDevice`)

This document is a **read-only, verbatim technical audit** of AngelDaw's two dynamics compressors:
1. **`MultiCompDevice`** (`angeldaw.multi_comp`) — Multi-topology broadband compressor (`VCA` / `FET` / `Opto`)
2. **`OttMultibandDevice`** (`angeldaw.ott_multiband`) — 3-Band Upward/Downward OTT-style multiband dynamics processor

Source files audited:
- `src/audio/native/devices/MultiCompDevice.h` (lines 1–109)
- `src/audio/native/devices/MultiCompDevice.cpp` (lines 1–329)
- `src/audio/native/devices/OttMultibandDevice.h` (lines 1–127)
- `src/audio/native/devices/OttMultibandDevice.cpp` (lines 1–348)
- `src/audio/native/NativeDeviceBase.h/.cpp` (base Mix, Output Gain, Auto-Gain, PDC)

---

## PART 1 — `MultiCompDevice` (`angeldaw.multi_comp`)

### 1.1 Architecture & Base-Class Configuration
- **Constructor** (`MultiCompDevice.cpp:68-76`):
  `NativeDeviceBase(createLayout(), /*hasSidechainBus=*/true, /*useBaseMixAndOutput=*/true)`
  - Supports external stereo/mono sidechain bus (`getExternalSidechainBuffer()`).
  - Delegates `mix`, `output_gain`, `auto_gain` (wet-only, per-sample 12 ms smoothed in `NativeDeviceBase`), and latency-compensated dry delay to `NativeDeviceBase`.
  - Oversampling: **None** (`OversamplingMode::Off`).

### 1.2 Complete Parameter Inventory (`MultiCompDevice.cpp:8-66`)

| Parameter ID | Display Name | Type | Range / Choices | Step | Skew | Default | Smoothing |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| `mode` | Mode | Choice | `0: VCA`, `1: FET`, `2: Opto` | — | — | `0` (VCA) | None (block-rate) |
| `threshold` | Threshold | Float (dB) | `-48.0 .. 0.0` | `0.1` | `1.0` | `-18.0` | `15 ms` linear (`threshParam_`) |
| `ratio` | Ratio | Float (:1) | `1.2 .. 20.0` | `0.05` | `0.5` | `4.0` | `15 ms` linear (`ratioParam_`) |
| `attack` | Attack | Float (ms) | `0.02 .. 100.0` | `0.01` | `0.35` | `10.0` | `15 ms` linear (`attackParam_`) |
| `release` | Release | Float (ms) | `10.0 .. 1000.0` | `0.5` | `0.4` | `120.0` | `15 ms` linear (`releaseParam_`) |
| `knee` | Knee | Float (dB) | `0.0 .. 12.0` | `0.1` | `1.0` | `3.0` | `15 ms` linear (`kneeParam_`) |
| `makeup` | Makeup | Float (dB) | `-12.0 .. 24.0` | `0.1` | `1.0` | `0.0` | `15 ms` linear (`makeupParam_`) |
| `auto_gain` | Auto-Gain | Bool | `false` / `true` | — | — | `false` | Handled in `NativeDeviceBase` |
| `sc_hpf` | SC HPF | Float (Hz) | `20.0 .. 500.0` | `0.5` | `0.4` | `20.0` | None (updated if `|delta| > 0.25 Hz`) |
| `ext_sc` | Ext Sidechain | Bool | `false` / `true` | — | — | `false` | None (block-rate) |
| `lookahead` | Lookahead | Float (ms) | `0.0 .. 5.0` | `0.05` | `1.0` | `0.0` | None (integer sample jump) |
| `all_buttons` | All-Buttons | Bool | `false` / `true` | — | — | `false` | None (block-rate, FET only) |
| `mix` | Mix | Float (%) | `0.0 .. 100.0` | `0.1` | `1.0` | `100.0` | `12 ms` 1-pole IIR (`NativeDeviceBase`) |
| `output_gain` | Output | Float (dB) | `-24.0 .. 12.0` | `0.1` | `1.0` | `0.0` | `12 ms` 1-pole IIR (`NativeDeviceBase`) |

### 1.3 Sidechain HPF & Lookahead Buffer
- **Sidechain HPF** (`MultiCompDevice.h:52-75`, `MultiCompDevice.cpp:139-144, 200-203`):
  - 2nd-order Butterworth HPF (`Q = 0.7071067811865476`), Direct Form II Transposed:
    ```cpp
    w0 = 2.0 * pi * clamp(freqHz, 15.0, fs * 0.45) / fs;
    alpha = sin(w0) / (2.0 * 0.7071067811865476);
    invA0 = 1.0 / (1.0 + alpha);
    b0 = ((1.0 + cos(w0)) * 0.5) * invA0;
    b1 = -(1.0 + cos(w0)) * invA0;
    b2 = b0;
    a1 = (-2.0 * cos(w0)) * invA0;
    a2 = (1.0 - alpha) * invA0;
    ```
  - Bypassed when `scHpfHz <= 20.5f`.
- **Lookahead Delay & PDC** (`MultiCompDevice.cpp:78-86, 146-155, 253-261`):
  - Pre-allocated ring buffer: `lookaheadCap_ = max(64, ceil(sampleRate * 0.006) + 8)`.
  - `lookaheadSamples = clamp(lround(lookaheadMs * 0.001 * sr), 0, max(0, lookaheadCap_ - 2))`.
  - Reports exact PDC via `setExtraLatencySamples(lookaheadSamples)` whenever `lookaheadSamples != lastLookaheadSamples_`.
  - Applied **only to the main audio path** (`xL`, `xR`); sidechain detector reads the un-delayed input.

### 1.4 Per-Sample DSP Signal Flow & Topology Math (`MultiCompDevice.cpp:167-286`)

1. **Topology-Specific Parameter Overrides** (`MultiCompDevice.cpp:182-192`):
   - **VCA (`0`):** Uses user `attack`, `release`, `ratio`, `knee` directly.
   - **FET (`1`):**
     - `attackMs = clamp(attackMs * 0.15f, 0.02f, 5.0f)`
     - If `all_buttons == true`: `ratio = max(ratio, 14.0f)`, `kneeDb = min(kneeDb, 1.5f)`.
   - **Opto (`2`):**
     - `attackMs = max(attackMs, 8.0f)`
     - `kneeDb = max(kneeDb, 6.0f)`

2. **Ballistics Coefficients** (`MultiCompDevice.cpp:168-169, 194-195`):
   ```cpp
   rmsAlpha         = 1.0f - exp(-1.0f / (0.008 * sr)); // ~8 ms RMS window
   optoSlowRelCoeff = 1.0f - exp(-1.0f / (0.650 * sr)); // 650 ms Opto slow tail
   attCoeff         = 1.0f - exp(-1.0f / (max(0.00002, attackMs * 0.001) * sr));
   relCoeff         = 1.0f - exp(-1.0f / (max(0.005, releaseMs * 0.001) * sr));
   ```

3. **Stereo-Linked Detection** (`MultiCompDevice.cpp:205-217`):
   - `peakDet = max(|sL|, |sR|)`
   - **VCA:** Hybrid Peak/RMS:
     ```cpp
     sq = 0.5f * (sL * sL + sR * sR);
     vcaRmsSq_ += rmsAlpha * (sq - vcaRmsSq_);
     detLin = 0.55f * peakDet + 0.45f * sqrt(max(0.0f, vcaRmsSq_));
     ```
   - **FET:** Pure peak: `detLin = peakDet`.
   - **Opto:** Slower RMS (~16 ms):
     ```cpp
     sq = 0.5f * (sL * sL + sR * sR);
     vcaRmsSq_ += (rmsAlpha * 0.5f) * (sq - vcaRmsSq_);
     detLin = sqrt(max(0.0f, vcaRmsSq_)) * 1.15f;
     ```

4. **Envelope Follower** (`MultiCompDevice.cpp:220-240`):
   - **Fast envelope (`envFast_`):**
     - Attack (`detLin > envFast_`): `envFast_ += attCoeff * (detLin - envFast_)`.
     - Release (`detLin <= envFast_`):
       - For **FET**: `crestBoost = (detLin < envFast_ * 0.25f) ? 1.8f : 0.75f; effRel = min(0.99f, relCoeff * crestBoost);`
       - For **VCA/Opto**: `effRel = relCoeff;`
       - `envFast_ += effRel * (detLin - envFast_)`.
   - **Opto Dual-Stage Release (`envSlow_`):**
     - Attack: `envSlow_ += (attCoeff * 0.5f) * (detLin - envSlow_)`.
     - Release: `envSlow_ += optoSlowRelCoeff * (detLin - envSlow_)`.
     - `activeEnv = 0.45f * envFast_ + 0.55f * envSlow_`.
   - For VCA/FET: `activeEnv = envFast_`.

5. **Soft-Knee Gain Computer** (`MultiCompDevice.cpp:102-120, 242-247`):
   - `envDb = 20.0f * log10(max(activeEnv, 1e-6f))` (floor `-120 dBFS`).
   - `slope = 1.0f - (1.0f / max(1.01f, ratio))`, `halfKnee = max(0.0f, kneeDb) * 0.5f`, `diff = envDb - threshDb`.
   - Hard knee (`halfKnee <= 0.001f`): `grDb = (diff > 0.0f) ? (diff * slope) : 0.0f`.
   - Soft knee:
     - `diff <= -halfKnee`: `0.0f`
     - `diff >= halfKnee`: `diff * slope`
     - Inside knee: `x = diff + halfKnee; grDb = slope * (x * x) / (4.0f * halfKnee)`.
   - Linear gain: `compGain = pow(10.0f, (makeupDb - grDb) / 20.0f)`.

6. **Topology Harmonic Character & Gain Application** (`MultiCompDevice.cpp:264-280`):
   - **FET (pre-gain):** `drive = allButtons ? 1.35f : 1.12f; x = tanh(x * drive) / drive;`
   - **Gain:** `xL *= compGain; xR *= compGain;`
   - **Opto (post-gain):** `x = tanh(x * 1.06f) / 1.06f;`

### 1.5 Complete Factory Preset Dump (`MultiCompDevice.cpp:288-327` — 6 Presets)

| Preset | `mode` | `threshold` | `ratio` | `attack` | `release` | `knee` | `makeup` | `auto_gain` | `sc_hpf` | `ext_sc` | `lookahead` | `all_buttons` | `mix` | `output_gain` |
| :--- | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: |
| Lead Vocal FET | `1` (FET) | `-20.0` | `4.5` | `0.8` | `65.0` | `2.0` | `4.0` | `0` | `90.0` | `0` | `0.5` | `0` | `100.0` | `0.0` |
| Smooth Opto Vox | `2` (Opto) | `-22.0` | `3.0` | `12.0` | `240.0` | `8.0` | `3.5` | `0` | `80.0` | `0` | `0.0` | `0` | `100.0` | `0.0` |
| Drum Bus VCA Glue | `0` (VCA) | `-16.0` | `4.0` | `15.0` | `90.0` | `3.0` | `2.5` | `0` | `75.0` | `0` | `0.0` | `0` | `85.0` | `0.0` |
| 808 Sidechain Pump | `0` (VCA) | `-28.0` | `8.0` | `1.5` | `160.0` | `1.5` | `0.0` | `0` | `30.0` | `1` | `1.5` | `0` | `100.0` | `0.0` |
| Parallel Smash | `1` (FET) | `-28.0` | `12.0` | `0.3` | `80.0` | `1.0` | `6.0` | `0` | `60.0` | `0` | `0.0` | `1` | `45.0` | `0.0` |
| Clean Mastering VCA | `0` (VCA) | `-12.0` | `1.8` | `25.0` | `180.0` | `6.0` | `1.0` | `1` | `40.0` | `0` | `1.0` | `0` | `100.0` | `0.0` |

---

## PART 2 — `OttMultibandDevice` (`angeldaw.ott_multiband`)

### 2.1 Architecture & Base-Class Configuration
- **Constructor** (`OttMultibandDevice.cpp:135-140`):
  `NativeDeviceBase(createLayout(), /*hasSidechainBus=*/false, /*useBaseMixAndOutput=*/false)`
  - Handles its own `in_gain`, `depth` (dry/wet), and `out_gain` internally.
  - Zero lookahead, zero oversampling, zero reported PDC latency (`0` samples).

### 2.2 Complete Parameter Inventory (`OttMultibandDevice.cpp:58-133` — 23 Parameters)

| Parameter ID | Display Name | Type | Range | Step | Skew | Default | Smoothing |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| `depth` | Depth | Float (%) | `0.0 .. 100.0` | `0.5` | `1.0` | `45.0` | `15 ms` linear (`depthParam_`) |
| `time` | Time | Float (%) | `10.0 .. 1000.0` | `1.0` | `0.4` | `100.0` | None (block-rate) |
| `up_amount` | Upward Amt | Float (%) | `0.0 .. 200.0` | `1.0` | `1.0` | `100.0` | None (block-rate) |
| `down_amount` | Downward Amt | Float (%) | `0.0 .. 200.0` | `1.0` | `1.0` | `100.0` | None (block-rate) |
| `in_gain` | In Gain | Float (dB) | `-18.0 .. 18.0` | `0.1` | `1.0` | `0.0` | `15 ms` linear (`inGainParam_`) |
| `out_gain` | Out Gain | Float (dB) | `-18.0 .. 18.0` | `0.1` | `1.0` | `0.0` | `15 ms` linear (`outGainParam_`) |
| `xover_low_mid` | Low/Mid | Float (Hz) | `30.0 .. 500.0` | `1.0` | `0.45` | `88.0` | None (recalc if `|delta| > 0.5 Hz`) |
| `xover_mid_high` | Mid/High | Float (Hz) | `800.0 .. 10000.0` | `10.0` | `0.45` | `2500.0` | None (recalc if `|delta| > 1.0 Hz`) |
| `low_up_thresh` | Low Up Thresh | Float (dB) | `-60.0 .. -12.0` | `0.2` | `1.0` | `-40.0` | None (block-rate) |
| `low_down_thresh` | Low Down Thresh | Float (dB) | `-40.0 .. 0.0` | `0.2` | `1.0` | `-12.0` | None (block-rate) |
| `low_gain` | Low Gain | Float (dB) | `-18.0 .. 18.0` | `0.1` | `1.0` | `0.0` | None (block-rate) |
| `low_solo` | Low Solo | Bool | `false` / `true` | — | — | `false` | None (block-rate) |
| `low_mute` | Low Mute | Bool | `false` / `true` | — | — | `false` | None (block-rate) |
| `mid_up_thresh` | Mid Up Thresh | Float (dB) | `-60.0 .. -12.0` | `0.2` | `1.0` | `-38.0` | None (block-rate) |
| `mid_down_thresh` | Mid Down Thresh | Float (dB) | `-40.0 .. 0.0` | `0.2` | `1.0` | `-10.0` | None (block-rate) |
| `mid_gain` | Mid Gain | Float (dB) | `-18.0 .. 18.0` | `0.1` | `1.0` | `0.0` | None (block-rate) |
| `mid_solo` | Mid Solo | Bool | `false` / `true` | — | — | `false` | None (block-rate) |
| `mid_mute` | Mid Mute | Bool | `false` / `true` | — | — | `false` | None (block-rate) |
| `high_up_thresh` | High Up Thresh | Float (dB) | `-60.0 .. -12.0` | `0.2` | `1.0` | `-36.0` | None (block-rate) |
| `high_down_thresh` | High Down Thresh | Float (dB) | `-40.0 .. 0.0` | `0.2` | `1.0` | `-10.0` | None (block-rate) |
| `high_gain` | High Gain | Float (dB) | `-18.0 .. 18.0` | `0.1` | `1.0` | `0.0` | None (block-rate) |
| `high_solo` | High Solo | Bool | `false` / `true` | — | — | `false` | None (block-rate) |
| `high_mute` | High Mute | Bool | `false` / `true` | — | — | `false` | None (block-rate) |

### 2.3 Phase-Coherent 3-Band LR4 Crossover (`OttMultibandDevice.h:74-108`, `OttMultibandDevice.cpp:13-56`)
- Per channel (`xover_[0]`, `xover_[1]`):
  - **Split 1 (`lowMidHz`, clamped `30..500 Hz`):**
    - `lowRaw = lp1b(lp1a(in))` (2 cascaded 2nd-order Butterworth LPFs, `Q = 0.70710678`)
    - `midHigh = hp1b(hp1a(in))` (2 cascaded 2nd-order Butterworth HPFs, `Q = 0.70710678`)
  - **Phase Alignment All-Pass (`midHighHz`):**
    - `outLow = ap2(lowRaw)` (2nd-order all-pass at `midHighHz`, `Q = 0.70710678`)
  - **Split 2 (`midHighHz`, enforced `>= lowMidHz + 100 Hz`):**
    - `outMid = lp2b(lp2a(midHigh))`
    - `outHigh = hp2b(hp2a(midHigh))`
- When summed directly (`outLow + outMid + outHigh`), magnitude response is flat (`0 dB` ripple) with an all-pass phase response.

### 2.4 Per-Band Upward/Downward Dynamics Math (`OttMultibandDevice.cpp:224-295`)
1. **Per-Band Ballistics** (`OttMultibandDevice.cpp:224-232`):
   - `timeScale = clamp(time * 0.01f, 0.1f, 10.0f)`
   - Base Attack: Low `18.0 ms`, Mid `8.0 ms`, High `3.0 ms` (all `* timeScale`, floor `0.5 ms`)
   - Base Release: Low `160.0 ms`, Mid `90.0 ms`, High `55.0 ms` (all `* timeScale`, floor `5.0 ms`)
   - `coeff = 1.0f - exp(-1.0f / (sec * sr))`
2. **Envelope Detector** (`OttMultibandDevice.cpp:259-263`):
   - Stereo-linked **Peak** detector per band: `det = max(|bandL[b]|, |bandR[b]|)`.
   - `bandEnv_[b] += ((det > bandEnv_[b]) ? attCoeff[b] : relCoeff[b]) * (det - bandEnv_[b])`.
   - `envDb = 20.0f * log10(max(bandEnv_[b], 1e-6f))`.
3. **Downward Compression** (`OttMultibandDevice.cpp:267-271`):
   - Fixed `4:1` base ratio (`slope = 0.75`), scaled by `downAmt` (`0.0 .. 2.0`), hard knee:
     ```cpp
     if (envDb > downThresh)
         downCutDb = clamp((envDb - downThresh) * 0.75f * downAmt, 0.0f, 36.0f);
     ```
4. **Upward Compression** (`OttMultibandDevice.cpp:274-279`):
   - Fixed `~3.45:1` base ratio (`slope = 0.71`), scaled by `upAmt` (`0.0 .. 2.0`), hard knee, soft noise-floor gate from `-72 dB` to `-64 dB`:
     ```cpp
     if (envDb < upThresh && envDb > -72.0f) {
         gate = clamp((envDb + 72.0f) / 8.0f, 0.0f, 1.0f);
         upBoostDb = clamp((upThresh - envDb) * 0.71f * upAmt * gate, 0.0f, 24.0f);
     }
     ```
5. **Band Summing & Depth Mix** (`OttMultibandDevice.cpp:284-294`):
   - If `bandActive[b]` (`!mute && (!anySolo || solo)`):
     ```cpp
     totalBandGain = pow(10.0f, (upBoostDb - downCutDb) / 20.0f) * bandOutGainLin;
     wetL += bandL[b] * totalBandGain;
     wetR += bandR[b] * totalBandGain;
     ```
   - Final output:
     ```cpp
     chL[i] = (dryL * (1.0f - depth) + wetL * depth) * outGainLin;
     chR[i] = (dryR * (1.0f - depth) + wetR * depth) * outGainLin;
     ```

### 2.5 Complete Factory Preset Dump (`OttMultibandDevice.cpp:308-346` — 5 Presets)
*(Note: `*_solo` and `*_mute` are omitted from all 5 presets.)*

| Preset | `depth` | `time` | `up_amount` | `down_amount` | `in_gain` | `out_gain` | `xover_low_mid` | `xover_mid_high` | `low` (Up/Dn/Gain) | `mid` (Up/Dn/Gain) | `high` (Up/Dn/Gain) |
| :--- | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: |
| Classic OTT 40% | `40` | `100` | `100` | `100` | `0.0` | `0.0` | `88` | `2500` | `-40 / -12 / 0.0` | `-38 / -10 / 0.0` | `-36 / -10 / 0.0` |
| Drum Parallel Pop | `55` | `60` | `130` | `120` | `1.5` | `-1.5` | `100` | `3200` | `-38 / -14 / 1.5` | `-40 / -12 / 0.0` | `-34 / -12 / 2.0` |
| Vocal Presence Lift | `35` | `140` | `110` | `85` | `0.0` | `0.0` | `140` | `2800` | `-44 / -16 / -1.5` | `-36 / -12 / 1.0` | `-34 / -14 / 2.0` |
| Synth Hyper-Glue | `75` | `85` | `150` | `135` | `2.0` | `-2.0` | `90` | `2400` | `-36 / -10 / 0.5` | `-34 / -8 / 0.5` | `-32 / -8 / 1.5` |
| Master Polish | `20` | `220` | `65` | `70` | `0.0` | `0.0` | `85` | `2600` | `-42 / -14 / 0.0` | `-40 / -12 / 0.0` | `-38 / -12 / 0.5` |

---

## PART 3 — KEY ENGINEERING FINDINGS & UPGRADE OPPORTUNITIES

1. **`OttMultibandDevice` Parallel `depth` Phase Cancellation (`OttMultibandDevice.cpp:291-294`):**
   - `wetL` passes through the LR4 + AP2 crossover (which introduces all-pass phase rotation around `lowMidHz` and `midHighHz`), while `dryL` is the raw un-filtered input. Blending `dryL * (1 - depth) + wetL * depth` creates phase-cancellation notches near both crossover frequencies at intermediate `depth` values (e.g., `40%–55%`).
   - **Fix:** Use `phaseAlignedDryL = bandL[0] + bandL[1] + bandL[2]` (and `R`) as the dry reference for the `depth` blend.
2. **`OttMultibandDevice` Unsmoothed Band Gains, Solo/Mute Clicks & Stale Preset State:**
   - `low_gain`, `mid_gain`, `high_gain`, `*_solo`, and `*_mute` are read block-rate without smoothing, causing zipper clicks on automation or solo/mute toggles.
   - All 5 factory presets omit `*_solo` and `*_mute`, so switching presets while a band is soloed/muted leaves stale solo/mute state active.
3. **`OttMultibandDevice` Hard-Knee Dynamics & No Output Safety Clipper:**
   - Both upward and downward curves use hard knees (`0 dB`) and can apply up to `+24 dB` upward boost + `+18 dB` band gain + `+18 dB` `out_gain` with no soft safety limiter.
4. **`MultiCompDevice` Lookahead Automation Clicks:**
   - Changing `lookahead` while audio is playing jumps `readPos` by integer samples without interpolation or crossfading.
5. **`MultiCompDevice` FET/Opto Saturation Without Oversampling:**
   - `FET` (`tanh(x * 1.35) / 1.35` in All-Buttons mode) and `Opto` (`tanh(x * 1.06) / 1.06`) run at 1x base rate without oversampling or ADAA; gentle 2x oversampling or 1st-order ADAA would keep bright vocals/cymbals alias-free.
