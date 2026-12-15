# Roar Distortion — Deep DSP & Factory Preset Audit Dump

**Device ID:** `angeldaw.roar_distortion`  
**Display Name:** `Roar Distortion`  
**Category:** `Distortion`  
**Accent Colour:** `0xffE09F3E` (`Palette::accentAmber`)  
**Audited Source Files:**
- `c:\AngelDaw\src\audio\native\devices\RoarDistortionDevice.h` (162 lines)
- `c:\AngelDaw\src\audio\native\devices\RoarDistortionDevice.cpp` (575 lines)
- `c:\AngelDaw\src\audio\native\NativeDeviceBase.h` (259 lines)
- `c:\AngelDaw\src\audio\native\NativeDeviceBase.cpp` (385 lines)
- `c:\AngelDaw\src\ui\native\RoarDistortionUi.h` (85 lines)
- `c:\AngelDaw\src\ui\native\RoarDistortionUi.cpp` (283 lines)

---

## 1. Parameter Inventory

Defined in `RoarDistortionDevice::createParameterLayout()` (`RoarDistortionDevice.cpp:93-181`) and `NativeDeviceBase::addStandardMixOutputParams()` (`NativeDeviceBase.cpp:27-38`).  
Smoothed parameters are registered in `RoarDistortionDevice::RoarDistortionDevice()` (`RoarDistortionDevice.cpp:183-210`) via `NativeDeviceBase::registerSmoothedParam()` (`NativeDeviceBase.cpp:70-82`), which uses `juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>` (`NativeDeviceBase.h:149`).

> **Important Smoothing Rate Note (`NativeDeviceBase.cpp:139-143`):** All registered `SmoothedParamHandle` instances are reset using base `preparedSampleRate_` (not `getEffectiveProcessingSampleRate()`). Because `processNativeBlock()` calls `getNext()` once per **oversampled** sample (`RoarDistortionDevice.cpp:374-388`), the actual smoothing ramp time is divided by the oversampling factor (e.g., 15 ms becomes 7.5 ms at 2x and 3.75 ms at 4x; 25 ms becomes 12.5 ms at 2x and 6.25 ms at 4x).

Total parameters: **25**

| # | Parameter ID | Display Name | Type | Range / Choices | Step | Skew (`setSkewForCentre`) | Default | Label | Smoothing Behavior |
|---|---|---|---|---|---|---|---|---|---|
| 1 | `oversampling` | `Oversampling` | `AudioParameterChoice` | `{"Off", "2x", "4x"}` (indices `0, 1, 2`) | Discrete | None | `1` (`"2x"`) | — | Unsmoothed (`std::atomic<float>*`), read per block (`RoarDistortionDevice.cpp:322`) |
| 2 | `routing` | `Routing` | `AudioParameterChoice` | `{"Serial", "Parallel", "Multiband", "Mid/Side"}` (indices `0, 1, 2, 3`) | Discrete | None | `0` (`"Serial"`) | — | Unsmoothed (`std::atomic<float>*`), read per block (`RoarDistortionDevice.cpp:357-358`) |
| 3 | `s1_shape` | `Stage 1 Shape` | `AudioParameterChoice` | `{"Soft Clip", "Warm Tube", "Tape Sat", "Hard Clip", "Diode", "Foldback", "Bitcrush", "Rectify"}` (indices `0..7`) | Discrete | None | `1` (`"Warm Tube"`) | — | Unsmoothed (`std::atomic<float>*`), read per block (`RoarDistortionDevice.cpp:360`) |
| 4 | `s1_drive` | `Stage 1 Drive` | `AudioParameterFloat` | `[0.0f, 36.0f]` | `0.1f` | None (Linear) | `12.0f` | `"dB"` | Linear `SmoothedValue`, `0.015` s (at base SR), stepped per oversampled sample (`RoarDistortionDevice.cpp:192, 375`) |
| 5 | `s1_bias` | `Stage 1 Bias` | `AudioParameterFloat` | `[-1.0f, 1.0f]` | `0.01f` | None (Linear) | `0.0f` | — | Linear `SmoothedValue`, `0.015` s (at base SR), stepped per oversampled sample (`RoarDistortionDevice.cpp:193, 376`) |
| 6 | `s1_amount` | `Stage 1 Amount` | `AudioParameterFloat` | `[0.0f, 100.0f]` | `0.5f` | None (Linear) | `100.0f` | `"%"` | Linear `SmoothedValue`, `0.015` s (at base SR), stepped per oversampled sample (`RoarDistortionDevice.cpp:194, 377`) |
| 7 | `s2_shape` | `Stage 2 Shape` | `AudioParameterChoice` | `{"Soft Clip", "Warm Tube", "Tape Sat", "Hard Clip", "Diode", "Foldback", "Bitcrush", "Rectify"}` (indices `0..7`) | Discrete | None | `2` (`"Tape Sat"`) | — | Unsmoothed (`std::atomic<float>*`), read per block (`RoarDistortionDevice.cpp:361`) |
| 8 | `s2_drive` | `Stage 2 Drive` | `AudioParameterFloat` | `[0.0f, 36.0f]` | `0.1f` | None (Linear) | `0.0f` | `"dB"` | Linear `SmoothedValue`, `0.015` s (at base SR), stepped per oversampled sample (`RoarDistortionDevice.cpp:192, 379`) |
| 9 | `s2_bias` | `Stage 2 Bias` | `AudioParameterFloat` | `[-1.0f, 1.0f]` | `0.01f` | None (Linear) | `0.0f` | — | Linear `SmoothedValue`, `0.015` s (at base SR), stepped per oversampled sample (`RoarDistortionDevice.cpp:193, 380`) |
| 10 | `s2_amount` | `Stage 2 Amount` | `AudioParameterFloat` | `[0.0f, 100.0f]` | `0.5f` | None (Linear) | `0.0f` | `"%"` | Linear `SmoothedValue`, `0.015` s (at base SR), stepped per oversampled sample (`RoarDistortionDevice.cpp:194, 381`) |
| 11 | `s3_shape` | `Stage 3 Shape` | `AudioParameterChoice` | `{"Soft Clip", "Warm Tube", "Tape Sat", "Hard Clip", "Diode", "Foldback", "Bitcrush", "Rectify"}` (indices `0..7`) | Discrete | None | `0` (`"Soft Clip"`) | — | Unsmoothed (`std::atomic<float>*`), read per block (`RoarDistortionDevice.cpp:362`) |
| 12 | `s3_drive` | `Stage 3 Drive` | `AudioParameterFloat` | `[0.0f, 36.0f]` | `0.1f` | None (Linear) | `0.0f` | `"dB"` | Linear `SmoothedValue`, `0.015` s (at base SR), stepped per oversampled sample (`RoarDistortionDevice.cpp:192, 383`) |
| 13 | `s3_bias` | `Stage 3 Bias` | `AudioParameterFloat` | `[-1.0f, 1.0f]` | `0.01f` | None (Linear) | `0.0f` | — | Linear `SmoothedValue`, `0.015` s (at base SR), stepped per oversampled sample (`RoarDistortionDevice.cpp:193, 384`) |
| 14 | `s3_amount` | `Stage 3 Amount` | `AudioParameterFloat` | `[0.0f, 100.0f]` | `0.5f` | None (Linear) | `0.0f` | `"%"` | Linear `SmoothedValue`, `0.015` s (at base SR), stepped per oversampled sample (`RoarDistortionDevice.cpp:194, 385`) |
| 15 | `fb_time` | `Feedback Time` | `AudioParameterFloat` | `[1.0f, 200.0f]` | `0.1f` | `25.0f` | `15.0f` | `"ms"` | Linear `SmoothedValue`, `0.025` s (at base SR), stepped per oversampled sample (`RoarDistortionDevice.cpp:197, 387`) |
| 16 | `fb_amount` | `Feedback` | `AudioParameterFloat` | `[0.0f, 95.0f]` | `0.1f` | None (Linear) | `0.0f` | `"%"` | Linear `SmoothedValue`, `0.015` s (at base SR), stepped per oversampled sample (`RoarDistortionDevice.cpp:198, 388`) |
| 17 | `fb_lp` | `Feedback LP` | `AudioParameterFloat` | `[200.0f, 20000.0f]` | `1.0f` | `3000.0f` | `8000.0f` | `"Hz"` | Unsmoothed (`std::atomic<float>*`), read per block (`RoarDistortionDevice.cpp:365`) |
| 18 | `fb_hp` | `Feedback HP` | `AudioParameterFloat` | `[20.0f, 2000.0f]` | `1.0f` | `200.0f` | `80.0f` | `"Hz"` | Unsmoothed (`std::atomic<float>*`), read per block (`RoarDistortionDevice.cpp:366`) |
| 19 | `fb_invert` | `Feedback Invert` | `AudioParameterBool` | `{false, true}` | Boolean | None | `false` | — | Unsmoothed (`std::atomic<float>*`), read per block (`>= 0.5f`) (`RoarDistortionDevice.cpp:369`) |
| 20 | `post_lc` | `Low Cut` | `AudioParameterFloat` | `[20.0f, 500.0f]` | `0.5f` | `80.0f` | `20.0f` | `"Hz"` | Unsmoothed (`std::atomic<float>*`), coefficients updated per block if `|Δ| > 0.1f` (`RoarDistortionDevice.cpp:327, 339-343`) |
| 21 | `post_hc` | `High Cut` | `AudioParameterFloat` | `[1000.0f, 20000.0f]` | `1.0f` | `6000.0f` | `20000.0f` | `"Hz"` | Unsmoothed (`std::atomic<float>*`), coefficients updated per block if `|Δ| > 0.5f` (`RoarDistortionDevice.cpp:328, 344-348`) |
| 22 | `post_tilt` | `Tilt EQ` | `AudioParameterFloat` | `[-12.0f, 12.0f]` | `0.1f` | None (Linear) | `0.0f` | `"dB"` | Unsmoothed (`std::atomic<float>*`), coefficients updated per block if `|Δ| > 0.05f` (`RoarDistortionDevice.cpp:329, 349-355`) |
| 23 | `auto_gain` | `Auto-Gain` | `AudioParameterBool` | `{false, true}` | Boolean | None | `true` | — | Unsmoothed (`std::atomic<float>*`), read per block (`>= 0.5f`) (`RoarDistortionDevice.cpp:324`) |
| 24 | `mix` | `Mix` | `AudioParameterFloat` | `[0.0f, 100.0f]` | `0.1f` | None (Linear) | `100.0f` | `"%"` | Unsmoothed (`getParamValue`), read once per block (`NativeDeviceBase.cpp:296`) |
| 25 | `output_gain` | `Output` | `AudioParameterFloat` | `[-24.0f, 12.0f]` | `0.1f` | None (Linear) | `0.0f` | `"dB"` | Unsmoothed (`getParamValue`), read once per block (`NativeDeviceBase.cpp:297-298`) |

---

## 2. Routing Topologies & Signal Flow

### 2.1 Outer Base-Class Signal Flow (`NativeDeviceBase::processBlock`, `NativeDeviceBase.cpp:208-340`)

```
Stereo Input (base SR)
  ├──► Input Peak Metering (pkInL, pkInR) & Input Mean-Square Sum (inSqSum) [lines 219-258]
  ├──► Dry Path Copy into dryBuffer_ (delayed by getLatencySamples() via 8192-sample ring buffer) [lines 224-246]
  └──► Oversampling Wrapper [lines 261-289]:
         • Off: processNativeBlock(buffer, midi, musicalContext_) at preparedSampleRate_
         • 2x:  oversampler2x_->processSamplesUp(block)
                  ──► processNativeBlock(osAudioBuf, midi, osCtx{sampleRate = preparedSampleRate_ * 2.0})
                  ──► oversampler2x_->processSamplesDown(block)
         • 4x:  oversampler4x_->processSamplesUp(block)
                  ──► processNativeBlock(osAudioBuf, midi, osCtx{sampleRate = preparedSampleRate_ * 4.0})
                  ──► oversampler4x_->processSamplesDown(block)
  ──► sanitizeBuffer(buffer, numSamples) (replaces !std::isfinite with 0.0f) [line 292]
  ──► Auto-Gain RMS Calculation & Output Gain Scaling [lines 295-315]
  ──► Dry/Wet Mix & Output Gain Multiply [lines 317-326]:
        wL[i] = (dL[i] * (1.0f - mix) + wL[i] * mix) * outGain
        wR[i] = (dR[i] * (1.0f - mix) + wR[i] * mix) * outGain
  ──► Output Peak Metering (outPeakL_, outPeakR_) [lines 330-339]
```

### 2.2 Oversampling Implementation Details (`NativeDeviceBase.cpp:91-127, 261-289`, `RoarDistortionDevice.cpp:322-323`)

- **What runs oversampled:** The ENTIRE `RoarDistortionDevice::processNativeBlock()` runs at the oversampled rate (`2x` or `4x`), including:
  - Feedback delay line read/write and 1-pole feedback HPF/LPF/soft-clip (`RoarDistortionDevice.cpp:393-418, 473-478`)
  - All 3 distortion stages and all 4 routing topologies (including LR4 crossovers in Multiband mode) (`RoarDistortionDevice.cpp:423-471`)
  - Post Tone filters: Low Cut, High Cut, Tilt EQ (`RoarDistortionDevice.cpp:480-487`)
  - Soft safety clipper: `2.0f * std::tanh(out * 0.5f)` (`RoarDistortionDevice.cpp:489-491`)
  - Scope and FFT ring buffer pushes (`RoarDistortionDevice.cpp:496-498`) — note these are pushed at the oversampled rate.
- **What runs at base sample rate:**
  - Input peak metering & `inSqSum` (`NativeDeviceBase.cpp:219-258`)
  - Dry path delay line (`NativeDeviceBase.cpp:224-246`)
  - `sanitizeBuffer()` (`NativeDeviceBase.cpp:292`)
  - Auto-Gain RMS tracker (`NativeDeviceBase.cpp:300-315`)
  - Dry/Wet Mix and Output Gain (`NativeDeviceBase.cpp:317-326`)
  - Output peak metering (`NativeDeviceBase.cpp:330-339`)
- **JUCE `dsp::Oversampling` Configuration (`NativeDeviceBase.cpp:120-126`):**
  - 2x: `juce::dsp::Oversampling<float>(/*numChannels=*/2, /*factor=*/1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, /*isMaxQuality=*/true, /*useIntegerLatency=*/false)`
  - 4x: `juce::dsp::Oversampling<float>(/*numChannels=*/2, /*factor=*/2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, /*isMaxQuality=*/true, /*useIntegerLatency=*/false)`
  - `initProcessing(static_cast<size_t>(preparedBlockSize_))` is called in `prepareToPlay()`.
- **State Reset / Mode Switching Behavior:**
  - `oversampler2x_->reset()` and `oversampler4x_->reset()` are **NEVER called** when switching `oversamplingMode_` at runtime (`NativeDeviceBase.cpp:91-95`).
  - `setOversamplingMode()` is called **inside** `RoarDistortionDevice::processNativeBlock()` (`RoarDistortionDevice.cpp:323`), which executes **after** `NativeDeviceBase::processBlock()` has already chosen the oversampling branch and read `getLatencySamples()` for the dry delay line. Thus, a mode change takes effect on the **next** block.
  - When `sr` changes (`std::abs(sr - lastEffectiveSr_) > 1.0`, `RoarDistortionDevice.cpp:331-355`), `xoverLowL_/R_`, `xoverHighL_/R_`, `postLcL_/R_`, `postHcL_/R_`, `postTiltLsL_/R_`, and `postTiltHsL_/R_` recompute their coefficients, **without** calling `.reset()` on their filter states (`z1, z2`) and **without** clearing `fbDelayL_/R_`.
  - If `numSamples > preparedBlockSize_`, `NativeDeviceBase::processBlock()` silently falls back to non-oversampled `processNativeBlock()` (`NativeDeviceBase.cpp:261, 274, 287-289`).

### 2.3 Inner Sample-by-Sample Signal Flow (`RoarDistortionDevice::processNativeBlock`, `RoarDistortionDevice.cpp:374-499`)

For each sample `i = 0 .. numSamples - 1` (at effective sample rate `sr`):
1. Advance smoothed parameters: `d1, b1, a1, d2, b2, a2, d3, b3, a3, fbMs, fbAmt`.
2. Read `rawInL = chL[i]`, `rawInR = (numCh > 1) ? chR[i] : rawInL`.
3. Compute feedback taps `fbTapL`, `fbTapR` from `fbDelayL_`, `fbDelayR_` (see Section 4).
4. Sum feedback into stage input:
   - `inL = rawInL + fbTapL`
   - `inR = rawInR + fbTapR`
5. Route `(inL, inR)` through the selected topology (`RoarDistortionDevice.cpp:423-471`):

#### Mode 0: Serial (`RoutingMode::Serial`, `RoarDistortionDevice.cpp:424-433`)
```cpp
outL = evaluateShaperSample(s1Type, inL, d1, b1, a1);
outL = evaluateShaperSample(s2Type, outL, d2, b2, a2);
outL = evaluateShaperSample(s3Type, outL, d3, b3, a3);

outR = evaluateShaperSample(s1Type, inR, d1, b1, a1);
outR = evaluateShaperSample(s2Type, outR, d2, b2, a2);
outR = evaluateShaperSample(s3Type, outR, d3, b3, a3);
```
- L and R are processed independently in strict cascade: `Stage 1 -> Stage 2 -> Stage 3`.

#### Mode 1: Parallel (`RoutingMode::Parallel`, `RoarDistortionDevice.cpp:434-445`)
```cpp
const float y1L = evaluateShaperSample(s1Type, inL, d1, b1, a1);
const float y2L = evaluateShaperSample(s2Type, inL, d2, b2, a2);
const float y3L = evaluateShaperSample(s3Type, inL, d3, b3, a3);
outL = (y1L + y2L + y3L) * (1.0f / 3.0f);

const float y1R = evaluateShaperSample(s1Type, inR, d1, b1, a1);
const float y2R = evaluateShaperSample(s2Type, inR, d2, b2, a2);
const float y3R = evaluateShaperSample(s3Type, inR, d3, b3, a3);
outR = (y1R + y2R + y3R) * (1.0f / 3.0f);
```
- All 3 stages receive the same `(inL, inR)` and are summed with fixed `1/3` scaling (`-9.54 dB` per branch, unity sum when all stages are bypassed/unity).

#### Mode 2: Multiband (`RoutingMode::Multiband`, `RoarDistortionDevice.cpp:446-461`)
- **Crossover Topology:** 4th-order Linkwitz-Riley (`LR4Pair`, `RoarDistortionDevice.h:100-118`) implemented as 2 cascaded 2nd-order Butterworth biquads (`Q = 0.70710678f`) per LP/HP branch.
- **Fixed Crossover Frequencies (`RoarDistortionDevice.cpp:334-337`):**
  - Low / Mid-High split (`xoverLowL_`, `xoverLowR_`): **`250.0f Hz`**
  - Mid / High split (`xoverHighL_`, `xoverHighR_`): **`2500.0f Hz`**
- **Note on Phase Alignment:** `lowL` is NOT passed through an all-pass filter matching `xoverHigh` at 2500 Hz.
- **Exact Band Routing & Summing:**
```cpp
float lowL, midHighL, midL, highL;
xoverLowL_.split(inL, lowL, midHighL);
xoverHighL_.split(midHighL, midL, highL);
outL = evaluateShaperSample(s1Type, lowL, d1, b1, a1)
     + evaluateShaperSample(s2Type, midL, d2, b2, a2)
     + evaluateShaperSample(s3Type, highL, d3, b3, a3);

float lowR, midHighR, midR, highR;
xoverLowR_.split(inR, lowR, midHighR);
xoverHighR_.split(midHighR, midR, highR);
outR = evaluateShaperSample(s1Type, lowR, d1, b1, a1)
     + evaluateShaperSample(s2Type, midR, d2, b2, a2)
     + evaluateShaperSample(s3Type, highR, d3, b3, a3);
```
- Stage 1 processes Low (`< 250 Hz`), Stage 2 processes Mid (`250..2500 Hz`), Stage 3 processes High (`> 2500 Hz`). Summed directly with unity gain (`+`).

#### Mode 3: Mid/Side (`RoutingMode::MidSide`, `RoarDistortionDevice.cpp:462-470`)
```cpp
const float mid  = 0.5f * (inL + inR);
const float side = 0.5f * (inL - inR);
const float sMid  = evaluateShaperSample(s1Type, mid, d1, b1, a1);
const float sSide = evaluateShaperSample(s2Type, side, d2, b2, a2);
outL = evaluateShaperSample(s3Type, sMid + sSide, d3, b3, a3);
outR = evaluateShaperSample(s3Type, sMid - sSide, d3, b3, a3);
```
- Stage 1 shapes Mid (`0.5 * (L + R)`), Stage 2 shapes Side (`0.5 * (L - R)`), then decoded back to L/R (`sMid + sSide`, `sMid - sSide`) and passed through Stage 3 as a stereo glue/finishing stage.

6. Write bounded signal to feedback delay line (`RoarDistortionDevice.cpp:474-478`).
7. Apply Post Tone chain (`postLc -> postHc -> postTiltLs -> postTiltHs`) (`RoarDistortionDevice.cpp:481-487`).
8. Apply soft safety clipper: `outL = 2.0f * std::tanh(outL * 0.5f); outR = 2.0f * std::tanh(outR * 0.5f);` (`RoarDistortionDevice.cpp:490-491`).
9. Write `outL`, `outR` to `buffer`, push `monoPost = 0.5f * (outL + outR)` to scope and `(0.5f * (rawInL + rawInR), monoPost)` to FFT ring buffers (`RoarDistortionDevice.cpp:493-498`).

---

## 3. 3 Distortion Stages & 8 Waveshapers

All 3 stages call `RoarDistortionDevice::evaluateShaperSample()` (`RoarDistortionDevice.cpp:247-312`).

### 3.1 Pre-Shaper Gain Staging, Bias & Bypass
```cpp
const float amt = std::clamp(amountPct * 0.01f, 0.0f, 1.0f);
if (amt <= 0.0001f) return input;

const float driveGain = std::pow(10.0f, std::clamp(driveDb, 0.0f, 36.0f) / 20.0f);
const float x = input * driveGain + std::clamp(bias, -1.0f, 1.0f) * 0.5f;
float y = x;
```
- **Drive dB to Linear Gain:** `driveGain = 10^(clamp(driveDb, 0.0f, 36.0f) / 20.0f)` → range `[1.0, 63.095734]`.
- **Bias / DC Offset:** Added directly **after** `driveGain` as `clamp(bias, -1.0f, 1.0f) * 0.5f` (range `[-0.5, +0.5]`).
- **DC Blocker:** **NONE.** Despite the comment on line 309 (`// Remove DC offset introduced by bias/asymmetry gently in mix`), there is **no DC-blocking high-pass filter** after each stage or inside `evaluateShaperSample()`. The only HPF in the entire forward path is `postLc` (default `20.0 Hz`). Any DC offset generated by `bias`, `WarmTube`, `Diode`, or `Rectify` in Stage 1 feeds directly into Stage 2's `driveGain` (up to `63.1x`), and then into Stage 3's `driveGain` (up to `63.1x`).
- **Stage Pre/Post Filtering:** **NONE** (except in Multiband mode where LR4 crossovers precede the stages).

### 3.2 Exact Mathematical Formulas for All 8 Waveshapers (`RoarDistortionDevice.cpp:259-307`)

1. **`ShaperType::SoftClip` (index `0`, `"Soft Clip"`, lines 260-263):**
   ```cpp
   y = std::tanh(x);
   ```
   Output range: `(-1.0, +1.0)`.

2. **`ShaperType::WarmTube` (index `1`, `"Warm Tube"`, lines 264-270):**
   ```cpp
   const float pos = std::tanh(x * 1.2f);
   const float neg = std::tanh(x * 0.85f) - 0.08f * x * x;
   y = (x >= 0.0f) ? pos : std::clamp(neg, -1.0f, 1.0f);
   ```
   Output range: `[-1.0, +1.0]`. Asymmetric (even harmonics + negative DC shift).

3. **`ShaperType::TapeSat` (index `2`, `"Tape Sat"`, lines 271-275):**
   ```cpp
   y = (2.0f / kPi) * std::atan(x * 1.4f);
   ```
   where `kPi = 3.14159265358979323846f`. Output range: `(-1.0, +1.0)`.

4. **`ShaperType::HardClip` (index `3`, `"Hard Clip"`, lines 276-279):**
   ```cpp
   y = std::clamp(x, -1.0f, 1.0f);
   ```
   Output range: `[-1.0, +1.0]`. Discontinuous derivative at `|x| = 1.0`.

5. **`ShaperType::Diode` (index `4`, `"Diode"`, lines 280-290):**
   ```cpp
   if (x > 0.2f) {
       y = 0.2f + std::tanh((x - 0.2f) * 2.5f) * 0.55f;
   } else if (x < -0.6f) {
       y = -0.6f + std::tanh((x + 0.6f) * 1.5f) * 0.35f;
   } else {
       y = x;
   }
   ```
   Output range: `(-0.95, +0.75)`. Asymmetric (strong DC shift under drive). Note: derivative is discontinuous at `x = 0.2f` (left slope `1.0`, right slope `2.5 * 0.55 = 1.375`) and at `x = -0.6f` (right slope `1.0`, left slope `1.5 * 0.35 = 0.525`).

6. **`ShaperType::Foldback` (index `5`, `"Foldback"`, lines 291-296):**
   ```cpp
   const float scaled = std::clamp(x * 0.5f, -12.0f, 12.0f);
   y = std::sin(scaled * kPi * 0.5f);
   ```
   Output range: `[-1.0, +1.0]`. Sine wavefolder: up to 6 full cycles (`±6π` radians) before clamping at `|x| = 24.0`. High drive causes severe harmonic foldover/aliasing.

7. **`ShaperType::Bitcrush` (index `6`, `"Bitcrush"`, lines 297-301):**
   ```cpp
   const float steps = std::max(2.0f, 32.0f - (driveDb / 36.0f) * 28.0f);
   y = std::round(std::clamp(x, -1.5f, 1.5f) * steps) / steps;
   ```
   Output range: `[-1.5, +1.5]`. At `driveDb = 0`, `steps = 32.0`; at `driveDb = 36`, `steps = 4.0`. Hard quantization staircase with infinite-bandwidth discontinuities.

8. **`ShaperType::Rectify` (index `7`, `"Rectify"`, lines 302-306):**
   ```cpp
   const float rect = std::abs(x) * 1.3f - 0.35f;
   y = std::tanh(rect);
   ```
   Output range: `[-tanh(0.35), +1.0) = [-0.3363755, +1.0)`. Full-wave rectifier with `-0.35` offset, producing heavy DC offset (`-0.336` at `x = 0` silence, shifting positive up to `+1.0` under signal). **Note:** Even with `input = 0.0f` and `bias = 0.0f`, `Rectify` outputs `tanh(-0.35f) = -0.3363755f` constant DC!

### 3.3 Post-Shaper Clamp, Stage Blend & NaN Guards (`RoarDistortionDevice.cpp:310-311`)
```cpp
const float shaped = std::clamp(y, -2.0f, 2.0f);
return input + amt * (shaped - input);
```
- **Hard Clamp:** `shaped = std::clamp(y, -2.0f, 2.0f)`.
- **Amount Blend:** Linear wet/dry blend `input + amt * (shaped - input)` where `amt = clamp(amountPct * 0.01f, 0.0f, 1.0f)`.
- **NaN Guards:** None inside `evaluateShaperSample()` or `processNativeBlock()`. NaN/Inf sanitization occurs only once per block **after** downsampling in `NativeDeviceBase::sanitizeBuffer()` (`NativeDeviceBase.cpp:150-160, 292`).

---

## 4. Feedback Loop

Implemented in `RoarDistortionDevice::prepareNative()` (`RoarDistortionDevice.cpp:212-228`) and `RoarDistortionDevice::processNativeBlock()` (`RoarDistortionDevice.cpp:364-418, 473-478`).

- **Execution Rate:** Runs **inside** the oversampled `processNativeBlock()` at `sr = ctx.sampleRate` (`1x`, `2x`, or `4x` base SR).
- **Delay Line Allocation (`RoarDistortionDevice.cpp:214-221`):**
  ```cpp
  const int minCap = static_cast<int>(std::ceil(0.25 * std::max(8000.0, sampleRate) * 4.0)) + 16;
  int pow2Cap = 1024;
  while (pow2Cap < minCap) pow2Cap <<= 1;
  fbDelayL_.assign(static_cast<size_t>(pow2Cap), 0.0f);
  fbDelayR_.assign(static_cast<size_t>(pow2Cap), 0.0f);
  fbMask_ = pow2Cap - 1;
  fbWritePos_ = 0;
  ```
  - At `sampleRate = 44100 Hz`: `minCap = 44116`, `pow2Cap = 65536` samples per channel.
  - At `sampleRate = 48000 Hz`: `minCap = 48016`, `pow2Cap = 65536` samples per channel.
- **Delay Read & Fractional Interpolation (`RoarDistortionDevice.cpp:396-403`):**
  - Only executed when `fbMask_ > 0 && fbAmt > 0.0001f`.
  - `fbMs` range: `[1.0f, 200.0f]` ms (smoothed, `0.025` s at base SR).
  - `delaySamples = std::clamp(static_cast<float>(fbMs * 0.001 * sr), 1.0f, static_cast<float>(fbMask_ - 2))`
  - Linear interpolation between `p0 = (fbWritePos_ - d0) & fbMask_` and `p1 = (fbWritePos_ - d0 - 1) & fbMask_`:
    ```cpp
    const int d0 = static_cast<int>(delaySamples);
    const float frac = delaySamples - static_cast<float>(d0);
    fbTapL = fbDelayL_[p0] * (1.0f - frac) + fbDelayL_[p1] * frac;
    fbTapR = fbDelayR_[p0] * (1.0f - frac) + fbDelayR_[p1] * frac;
    ```
- **Feedback Filters (`RoarDistortionDevice.cpp:365-369, 405-414`):**
  - 1-pole HPF followed by 1-pole LPF per channel:
    ```cpp
    const float fbLpFc = std::clamp(fbLpHz_->load(std::memory_order_relaxed), 200.0f, static_cast<float>(0.45 * sr));
    const float fbHpFc = std::clamp(fbHpHz_->load(std::memory_order_relaxed), 20.0f, static_cast<float>(0.45 * sr));
    const float lpAlpha = 1.0f - std::exp(-2.0f * kPi * fbLpFc / static_cast<float>(sr));
    const float hpAlpha = std::exp(-2.0f * kPi * fbHpFc / static_cast<float>(sr));
    const float fbSign = (fbInvert_->load(std::memory_order_relaxed) >= 0.5f) ? -1.0f : 1.0f;
    ```
  - Per-sample filter equations (L shown; R identical):
    ```cpp
    fbHpStateL_ = hpAlpha * (fbHpStateL_ + fbTapL - fbHpPrevInL_);
    fbHpPrevInL_ = fbTapL;
    fbLpStateL_ += lpAlpha * (fbHpStateL_ - fbLpStateL_);
    fbTapL = std::tanh(fbLpStateL_) * fbAmt * fbSign;
    ```
- **Feedback Gain Scaling & Invert:**
  - `fbAmt = std::clamp(fbAmountPct_->getNext() * 0.01f, 0.0f, 0.95f)`
  - `fbSign = -1.0f` if `fb_invert >= 0.5f`, else `+1.0f`.
- **Soft-Clippers / Limiters Inside Feedback Path:**
  - **Read side (line 409/414):** `std::tanh(fbLpStateL_) * fbAmt * fbSign` (bounds feedback injection to `[-0.95, +0.95]`).
  - **Write side (lines 474-478):** Always written (even when `fbAmt == 0`):
    ```cpp
    fbDelayL_[static_cast<size_t>(fbWritePos_)] = std::tanh(outL * 0.9f);
    fbDelayR_[static_cast<size_t>(fbWritePos_)] = std::tanh(outR * 0.9f);
    fbWritePos_ = (fbWritePos_ + 1) & fbMask_;
    ```

---

## 5. Post Tone, Auto-Gain & Output

### 5.1 Post Tone Filters (`RoarDistortionDevice.h:79-97`, `RoarDistortionDevice.cpp:29-91, 339-355, 480-487`)

All post tone filters are Direct Form II Transposed 2nd-order biquads (`RoarDistortionDevice.h:86-91`) running at the **oversampled** rate `sr`:
```cpp
const float y = b0 * x + z1;
z1 = b1 * x - a1 * y + z2;
z2 = b2 * x - a2 * y;
return y;
```
Processing order per channel (`RoarDistortionDevice.cpp:481-487`):
1. **Low Cut (`postLcL_`, `postLcR_`):** 2nd-order RBJ High-Pass (`Q = 0.70710678f`), `fc = clamp(postLc, 10.0f, 0.47f * fs)`. Always active (never bypassed even at `20.0 Hz`).
   ```cpp
   w0 = 2 * pi * fc / fs; alpha = sin(w0) / (2 * Q); a0 = 1 + alpha;
   b0 = ((1 + cos(w0)) * 0.5) / a0; b1 = -(1 + cos(w0)) / a0; b2 = b0;
   a1 = (-2 * cos(w0)) / a0; a2 = (1 - alpha) / a0;
   ```
2. **High Cut (`postHcL_`, `postHcR_`):** 2nd-order RBJ Low-Pass (`Q = 0.70710678f`), `fc = clamp(postHc, 10.0f, 0.47f * fs)`. Always active (never bypassed even at `20000.0 Hz`).
   ```cpp
   w0 = 2 * pi * fc / fs; alpha = sin(w0) / (2 * Q); a0 = 1 + alpha;
   b0 = ((1 - cos(w0)) * 0.5) / a0; b1 = (1 - cos(w0)) / a0; b2 = b0;
   a1 = (-2 * cos(w0)) / a0; a2 = (1 - alpha) / a0;
   ```
3. **Tilt EQ (`postTiltLsL_/R_` -> `postTiltHsL_/R_`):** Cascaded RBJ Low Shelf (`fc = 1000.0f Hz`, `gainDb = -postTilt * 0.5f`) and RBJ High Shelf (`fc = 1000.0f Hz`, `gainDb = +postTilt * 0.5f`), with slope parameter `alpha = sin(w0) * 0.5f * sqrt(2.0f)` (`S = 1.0`, `Q = 0.7071`) and `A = 10^(clamp(gainDb, -24, 24) / 40)`.
4. **Post Soft Safety Clipper (`RoarDistortionDevice.cpp:490-491`):**
   ```cpp
   outL = 2.0f * std::tanh(outL * 0.5f);
   outR = 2.0f * std::tanh(outR * 0.5f);
   ```
   Ceiling is `±2.0` (`+6.02 dBFS`).

### 5.2 Dry/Wet Mix & Latency Alignment (`NativeDeviceBase.cpp:224-246, 295-327`)
- **Latency Compensation:** Yes — `dryBuffer_` is delayed by `lat = std::min(getLatencySamples(), dryDelayMask_ - 1)` using an 8192-sample (`dryDelayMask_ = 8191`) integer ring buffer.
  - **Caveat 1:** `getLatencySamples()` is `std::lround(oversampler->getLatencyInSamples())`. Because `useIntegerLatency=false` on the polyphase IIR oversampler, the actual oversampler latency is fractional/non-linear-phase, so integer delay alignment is approximate.
  - **Caveat 2:** `mix` is **unsmoothed** (read once per block).
  - **Caveat 3:** When `numSamples > dryBuffer_.getNumSamples()` (`preparedBlockSize_`), the entire `if (useBaseMixAndOutput_ && safeDryN == numSamples)` block is skipped (no mix, no auto-gain, no output gain).

### 5.3 Exact Auto-Gain Formula (`NativeDeviceBase.cpp:221, 233, 253, 297-315, 321-326`)
```cpp
const float outDb = std::clamp(getParamValue(outputGainParamId_, 0.0f), -24.0f, 12.0f);
float outGain = std::pow(10.0f, outDb / 20.0f);

if (autoGainEnabled_) {
    const float inRms = std::sqrt(inSqSum / static_cast<float>(std::max(1, numSamples)));
    float wetSqSum = 0.0f;
    const float* wL = buffer.getReadPointer(0);
    const float* wR = (numCh > 1) ? buffer.getReadPointer(1) : wL;
    for (int i = 0; i < numSamples; ++i) {
        wetSqSum += 0.5f * (wL[i] * wL[i] + wR[i] * wR[i]);
    }
    const float outRms = std::sqrt(wetSqSum / static_cast<float>(std::max(1, numSamples)));
    autoGainInRms_ = 0.95f * autoGainInRms_ + 0.05f * inRms;
    autoGainOutRms_ = 0.95f * autoGainOutRms_ + 0.05f * outRms;
    if (autoGainOutRms_ > 1e-4f && autoGainInRms_ > 1e-4f) {
        const float makeup = std::clamp(autoGainInRms_ / autoGainOutRms_, 0.25f, 4.0f);
        outGain *= makeup;
    }
}
```
- **Detector:** Block-level stereo RMS (`sqrt(mean(0.5*(L^2 + R^2)))`) smoothed with a fixed **per-block** 1-pole IIR (`0.95 * prev + 0.05 * current`), meaning attack and release are identical and dependent on host buffer size (not sample rate).
- **Threshold Gate:** Active only when `autoGainOutRms_ > 1e-4f` (`-80 dBFS`) AND `autoGainInRms_ > 1e-4f` (`-80 dBFS`).
- **Clamp Bounds:** `makeup ∈ [0.25f, 4.0f]` (`-12.04 dB` to `+12.04 dB`).
- **Application:** `outGain` is applied **unsmoothed** (step-changed once per block) to the **mixed** `(dry * (1 - mix) + wet * mix) * outGain` signal — meaning Auto-Gain also scales the dry signal when `mix < 100%`, and can cause block-rate zipper noise when `outGain` jumps between blocks.

---

## 6. Complete Factory Preset Dump (ZERO OMISSIONS)

Defined in `RoarDistortionDevice::getFactoryPresets()` (`RoarDistortionDevice.cpp:502-573`).  
Total factory presets: **6**

> **Note on `NativeDeviceBase::loadPreset()` (`NativeDeviceBase.cpp:354-365`):** Only parameters explicitly listed in `preset.paramValues` are updated when loading a preset; omitted parameters (marked `—` below) retain their previous value rather than resetting to default.

| Parameter ID | 1. `808 Multiband Growl` | 2. `Warm Analog Tape` | 3. `Foldback Lead Rip` | 4. `Vocal Edge Exciter` | 5. `Feedback Metallic Resonator` | 6. `Subtle Console Warmth` |
|---|---|---|---|---|---|---|
| `oversampling` | `1.0f` (`2x`) | `1.0f` (`2x`) | `2.0f` (`4x`) | `1.0f` (`2x`) | `1.0f` (`2x`) | `1.0f` (`2x`) |
| `routing` | `2.0f` (`Multiband`) | `0.0f` (`Serial`) | `0.0f` (`Serial`) | `1.0f` (`Parallel`) | `0.0f` (`Serial`) | `3.0f` (`Mid/Side`) |
| `s1_shape` | `1.0f` (`Warm Tube`) | `2.0f` (`Tape Sat`) | `5.0f` (`Foldback`) | `1.0f` (`Warm Tube`) | `0.0f` (`Soft Clip`) | `1.0f` (`Warm Tube`) |
| `s1_drive` | `10.0f` | `9.0f` | `18.0f` | `14.0f` | `15.0f` | `5.5f` |
| `s1_bias` | `0.05f` | `0.08f` | `0.2f` | `0.1f` | `0.0f` | `0.03f` |
| `s1_amount` | `65.0f` | `85.0f` | `90.0f` | `75.0f` | `100.0f` | `60.0f` |
| `s2_shape` | `0.0f` (`Soft Clip`) | `1.0f` (`Warm Tube`) | `3.0f` (`Hard Clip`) | `4.0f` (`Diode`) | `5.0f` (`Foldback`) | `2.0f` (`Tape Sat`) |
| `s2_drive` | `22.0f` | `4.0f` | `12.0f` | `10.0f` | `8.0f` | `4.0f` |
| `s2_bias` | `0.15f` | `0.0f` | `0.0f` | `-0.05f` | `0.15f` | `0.0f` |
| `s2_amount` | `100.0f` | `40.0f` | `65.0f` | `50.0f` | `55.0f` | `45.0f` |
| `s3_shape` | `2.0f` (`Tape Sat`) | `0.0f` (`Soft Clip`) | `0.0f` (`Soft Clip`) | `2.0f` (`Tape Sat`) | `2.0f` (`Tape Sat`) | `0.0f` (`Soft Clip`) |
| `s3_drive` | `14.0f` | `0.0f` | `6.0f` | `6.0f` | `4.0f` | `2.5f` |
| `s3_bias` | `0.0f` | `0.0f` | `0.0f` | `0.0f` | `0.0f` | `0.0f` |
| `s3_amount` | `80.0f` | `0.0f` | `50.0f` | `40.0f` | `50.0f` | `30.0f` |
| `fb_time` | — | — | `8.0f` | — | `6.5f` | — |
| `fb_amount` | `0.0f` | `0.0f` | `18.0f` | `0.0f` | `72.0f` | `0.0f` |
| `fb_lp` | — | — | `6500.0f` | — | `5200.0f` | — |
| `fb_hp` | — | — | `180.0f` | — | `240.0f` | — |
| `fb_invert` | — | — | `0.0f` (`false`) | — | `1.0f` (`true`) | — |
| `post_lc` | `28.0f` | `24.0f` | `80.0f` | `110.0f` | `60.0f` | `20.0f` |
| `post_hc` | `12000.0f` | `15500.0f` | `14000.0f` | `16000.0f` | `11000.0f` | `19000.0f` |
| `post_tilt` | `1.5f` | `-1.0f` | `2.0f` | `2.5f` | `0.5f` | `0.0f` |
| `auto_gain` | `1.0f` (`true`) | `1.0f` (`true`) | `1.0f` (`true`) | `1.0f` (`true`) | `1.0f` (`true`) | `1.0f` (`true`) |
| `mix` | `100.0f` | `100.0f` | `85.0f` | `35.0f` | `75.0f` | `100.0f` |
| `output_gain` | `0.0f` | `0.0f` | `-1.5f` | `0.0f` | `-2.0f` | `0.0f` |

---

## 7. UI Metadata Notes (`RoarDistortionUi.h/.cpp`)
- `RoarDistortionPopOutView` (`RoarDistortionUi.cpp:76-264`) binds directly to all 25 APVTS parameter IDs listed in Section 1; no additional hidden parameters or preset metadata exist in the UI layer.
- `TransferCurveCanvas::paint()` (`RoarDistortionUi.cpp:17-59`) evaluates `RoarDistortionDevice::evaluateShaperSample()` across 96 points in `[-1.0, +1.0]` and clamps display output to `[-1.2, +1.2]`.
