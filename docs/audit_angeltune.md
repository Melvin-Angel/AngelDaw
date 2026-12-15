# AngelTune Deep DSP & Preset Audit

**Scope:** Read-only DSP & preset extraction of AngelTune real-time vocal pitch correction (`PitchDetector`, `VocalPitchShifter`, `AngelTuneDevice`, `AngelTuneUi`) and offline vocal note tuning (`VocalNoteAnalyzer`).  
**Source files inspected:**
- `c:\AngelDaw\src\audio\native\pitch\PitchDetector.h` (lines 1–61)
- `c:\AngelDaw\src\audio\native\pitch\PitchDetector.cpp` (lines 1–180)
- `c:\AngelDaw\src\audio\native\pitch\VocalPitchShifter.h` (lines 1–101)
- `c:\AngelDaw\src\audio\native\pitch\VocalPitchShifter.cpp` (lines 1–412)
- `c:\AngelDaw\src\audio\native\pitch\VocalNoteAnalyzer.h` (lines 1–51)
- `c:\AngelDaw\src\audio\native\pitch\VocalNoteAnalyzer.cpp` (lines 1–213)
- `c:\AngelDaw\src\audio\native\devices\AngelTuneDevice.h` (lines 1–111)
- `c:\AngelDaw\src\audio\native\devices\AngelTuneDevice.cpp` (lines 1–368)
- `c:\AngelDaw\src\audio\native\NativeDeviceBase.h` (lines 1–120) & `NativeDeviceBase.cpp` (lines 1–385)
- `c:\AngelDaw\src\ui\native\AngelTuneUi.h` (lines 1–75) & `AngelTuneUi.cpp` (lines 1–292)

---

## 1. `PitchDetector` Implementation

**Files:** `c:\AngelDaw\src\audio\native\pitch\PitchDetector.h`, `PitchDetector.cpp`

### 1.1 Window Sizes, Search Lag Bounds, and Hop / Update Cadence
- **Sample rate floor** (`PitchDetector.cpp:18`):
  $$\text{sampleRate\_} = \max(8000.0, \text{sampleRate})$$
- **Base vocal range lag bounds (65 Hz .. 1200 Hz)** (`PitchDetector.cpp:22-23`):
  - `minLag_ = std::max(8, static_cast<int>(sampleRate_ / 1200.0))`
  - `maxLag_ = std::max(minLag_ + 16, static_cast<int>(sampleRate_ / 65.0))`
- **Window size and mode-clamped `maxLag_`** (`PitchDetector.cpp:25-33`):
  - **`WindowMode::LowLatency` (0):**
    - `windowSize_ = std::clamp(static_cast<int>(sampleRate_ * 0.020), 512, 1024)` (at 48 kHz: `960` samples = `20.0 ms`; at 44.1 kHz: `882` samples = `20.0 ms`)
    - `maxLag_ = std::min(maxLag_, (windowSize_ * 5) / 8)` (at 48 kHz: `min(738, 600) = 600` samples, floor f0 = `80.0 Hz`; integration length `intLen = 960 - 600 = 360` samples)
  - **`WindowMode::HighPrecision` (1):**
    - `windowSize_ = std::clamp(static_cast<int>(sampleRate_ * 0.032), 1024, 2048)` (at 48 kHz: `1536` samples = `32.0 ms`; at 44.1 kHz: `1411` samples = `32.0 ms`)
    - `maxLag_ = std::min(maxLag_, windowSize_ / 2)` (at 48 kHz: `min(738, 768) = 738` samples, floor f0 = `65.04 Hz`; integration length `intLen = 1536 - 738 = 798` samples)
- **Buffer allocation** (`PitchDetector.cpp:35-36`):
  - `yinDiff_.assign(maxLag_ + 2, 0.0f)`
  - `cmndf_.assign(maxLag_ + 2, 1.0f)`
- **Hop / update cadence (caller-driven):**
  - `PitchDetector::detectFrame()` analyzes a single contiguous frame of length `>= windowSize_`.
  - In **`AngelTuneDevice::processNativeBlock()`** (`AngelTuneDevice.cpp:284-301`): per-block accumulation (`samplesSinceLastDetect_ += numSamples`), triggering `detectFrame()` when `samplesSinceLastDetect_ >= hop` (then resetting `samplesSinceLastDetect_ = 0`, **not** subtracting `hop` — so actual cadence is quantized to multiples of host block size `numSamples`):
    - `LowLatency`: `hop = 128` samples (`2.67 ms` at 48 kHz)
    - `Standard`: `hop = 256` samples (`5.33 ms` at 48 kHz)
  - In **`VocalNoteAnalyzer::analyzeAudioBuffer()`** (`VocalNoteAnalyzer.cpp:27-32`): fixed `hop = std::max(64, static_cast<int>(sr * 0.005))` (`240` samples = `5.0 ms` at 48 kHz).

### 1.2 YIN Difference Function, CMNDF, Thresholding, and Parabolic Interpolation
- **Integration length** (`PitchDetector.cpp:81-82`):
  - `intLen = windowSize_ - maxLag_`
  - Early return (unvoiced) if `intLen < 32`.
- **YIN Difference Function $d(\tau)$** (`PitchDetector.cpp:84-92`):
  - `yinDiff_[0] = 0.0f`
  - For $\tau = 1 \dots \text{maxLag\_}$:
    $$d(\tau) = \sum_{j=0}^{\text{intLen}-1} \left(x[j] - x[j + \tau]\right)^2$$
- **Cumulative Mean Normalized Difference Function (CMNDF) $d'(\tau)$** (`PitchDetector.cpp:95-105`):
  - `cmndf_[0] = 1.0f`
  - Running sum $S(\tau) = \sum_{k=1}^{\tau} d(k)$
  - If $S(\tau) > 10^{-12}$:
    $$d'(\tau) = \frac{d(\tau) \cdot \tau}{S(\tau)}$$
  - Else `cmndf_[tau] = 1.0f`.
- **Absolute threshold search + global minimum fallback** (`PitchDetector.cpp:108-135`):
  - `constexpr float kThreshold = 0.16f;`
  - Scans `tau` from `minLag_` to `maxLag_ - 1`:
    - On first `tau` where `cmndf_[tau] < 0.16f`, descends to the local minimum (`while (tau + 1 < maxLag_ && cmndf_[tau + 1] < cmndf_[tau]) ++tau;`), sets `bestTau = tau`, and breaks.
  - **Global fallback** (`PitchDetector.cpp:120-128`): if no lag fell below `0.16f` (`bestTau < 0`), scans `minLag_ <= tau < maxLag_` for the global minimum `< 1.0f`.
  - Bounds check: if `bestTau < minLag_ || bestTau >= maxLag_`, returns unvoiced.
  - **Confidence** (`PitchDetector.cpp:134-135`):
    $$\text{confidence} = \text{clamp}(1.0 - d'(\text{bestTau}),\; 0.0,\; 1.0)$$
- **Parabolic sub-sample interpolation** (`PitchDetector.cpp:138-148`):
  - If `bestTau > 1 && bestTau + 1 <= maxLag_`:
    - $y_0 = d'(\text{bestTau} - 1)$, $y_1 = d'(\text{bestTau})$, $y_2 = d'(\text{bestTau} + 1)$
    - $\text{denom} = 2.0 \cdot (y_0 - 2.0 \cdot y_1 + y_2)$
    - If $|\text{denom}| > 10^{-7}$:
      $$\delta = \text{clamp}\!\left(\frac{y_0 - y_2}{\text{denom}},\; -0.5,\; 0.5\right), \qquad \tau_{\text{refined}} = \text{bestTau} + \delta$$
- **Frequency & MIDI conversion** (`PitchDetector.cpp:8-15, 150-155`):
  - $f_0 = \text{sampleRate\_} / \max(1.0, \tau_{\text{refined}})$
  - Valid f0 gate: if `f0 < 60.0f || f0 > 1250.0f`, returns unvoiced.
  - $\text{hzToMidi}(f_0) = 69.0 + 12.0 \cdot \log_2(f_0 / 440.0)$ (returns `0.0f` if $f_0 \le 10.0$)
  - $\text{midiToHz}(m) = 440.0 \cdot 2^{(m - 69.0) / 12.0}$

### 1.3 Octave-Error Suppression Logic
- **Location:** `PitchDetector.cpp:157-165`
- **Condition:** Only active when `mode_ == WindowMode::HighPrecision && historyCount_ >= 2 && out.confidence < 0.92f` (disabled in `LowLatency` mode).
- **Reference:** `med = recentMidi_[1]` (note: `recentMidi_` is a 3-element FIFO shift register `[oldest, middle, newest]` updated on voiced frames at lines 171–174, **not** a sorted median; `recentMidi_[1]` is the second-most-recent voiced frame).
- **Rule:**
  - If $|(\text{midi} + 12.0) - \text{med}| < 4.0$: `midi += 12.0f`
  - Else if $|(\text{midi} - 12.0) - \text{med}| < 4.0$: `midi -= 12.0f`

### 1.4 Voiced / Unvoiced / Sibilance Classification Math
- **Feature extraction over `windowSize_`** (`PitchDetector.cpp:52-78`):
  - **RMS:**
    $$\text{rms} = \sqrt{\frac{1}{W} \sum_{i=0}^{W-1} x[i]^2}$$
  - **Zero-Crossing Rate (ZCR):** counts sign transitions `(s >= 0 && prev < 0) || (s < 0 && prev >= 0)` for $i = 1 \dots W-1$:
    $$\text{zcr} = \frac{\text{zc}}{\max(1, W - 1)}$$
  - **High-Frequency Energy Ratio (`hfRatio`):** first-difference energy ratio:
    $$\text{hfRatio} = \begin{cases} \dfrac{\sum_{i=1}^{W-1} (x[i] - x[i-1])^2}{\sum_{i=0}^{W-1} x[i]^2} & \text{if } \sum x[i]^2 > 10^{-12} \\ 0.0 & \text{otherwise} \end{cases}$$
- **Energy / RMS Gate** (`PitchDetector.cpp:71-73`):
  - If `out.rms < 0.0025f` ($\approx -52.04\text{ dBFS}$), returns immediately (`isVoiced = false`, `isSibilant = false`).
- **Sibilance / Unvoiced Consonant Flag** (`PitchDetector.cpp:76-78`):
  - `out.isSibilant = (out.zcr > 0.24f || out.hfRatio > 0.85f)`
- **Voiced Decision** (`PitchDetector.cpp:167`):
  - `out.isVoiced = (out.confidence >= 0.62f) && !out.isSibilant` (equivalent to `bestCmndf <= 0.38f` and not sibilant).
- **Hysteresis / Smoothing:**
  - **None** inside `PitchDetector`. Classification is purely frame-by-frame stateless (aside from `recentMidi_` octave history). Temporal smoothing of voiced/unvoiced dry bypass is handled downstream by `VocalPitchShifter::dryBlend_`.

---

## 2. `VocalPitchShifter` Implementation

**Files:** `c:\AngelDaw\src\audio\native\pitch\VocalPitchShifter.h`, `VocalPitchShifter.cpp`

### 2.1 Exact Latency & PDC Reporting
- **`getPsolaLatencySamples()`** (`VocalPitchShifter.cpp:92-95`):
  - `LowLatency`: `sec = 0.010` → `std::clamp(static_cast<int>(sampleRate_ * 0.010), 64, 4096)`
    - At 48 kHz: **`480` samples (`10.0 ms`)**
    - At 44.1 kHz: **`441` samples (`10.0 ms`)**
  - `Standard`: `sec = 0.032` → `std::clamp(static_cast<int>(sampleRate_ * 0.032), 64, 4096)`
    - At 48 kHz: **`1536` samples (`32.0 ms`)**
    - At 44.1 kHz: **`1411` samples (`32.0 ms`)**
- **`getLatencySamples()`** (`VocalPitchShifter.cpp:97-100`):
  - `LowLatency`: `psolaLat` → **`480` samples (`10.0 ms`)** at 48 kHz.
  - `Standard`: `psolaLat + kFftSize` (`kFftSize = 1024`) → **`2560` samples (`53.33 ms`)** at 48 kHz (`2435` samples = `55.22 ms` at 44.1 kHz).
- **PDC reporting (`setLatencySamples()`):**
  - `AngelTuneDevice::prepareNative()` (`AngelTuneDevice.cpp:121`) and `processNativeBlock()` (`AngelTuneDevice.cpp:225`) call `setExtraLatencySamples(shifter_.getLatencySamples())`.
  - `NativeDeviceBase::updateTotalLatency()` (`NativeDeviceBase.cpp:105-113`) calls `setLatencySamples(osLatency + extraLatencySamples_)` (`osLatency = 0` since AngelTune does not enable oversampling).
  - UI telemetry (`telLatencyMs_`) reports `shifter_.getLatencySamples() * 1000.0 / sr`.

### 2.2 TD-PSOLA Mechanics
- **Ring buffers** (`VocalPitchShifter.h:46-47, 63-67`):
  - `kRingSize = 16384`, `kRingMask = 16383`.
  - Five pre-allocated buffers: `inRingL_`, `inRingR_`, `outRingL_`, `outRingR_`, `normRing_`.
- **Source period & pitch-mark / epoch detection** (`VocalPitchShifter.cpp:264-266, 280-301`):
  - `safeF0 = (detectedF0Hz >= 60.0f && detectedF0Hz <= 1250.0f) ? detectedF0Hz : 180.0f`
  - `srcPeriod = std::clamp(sampleRate_ / static_cast<double>(safeF0), 32.0, 1200.0)`
  - `searchRadius = std::max(4, static_cast<int>(std::llround(srcPeriod * 0.25)))`
  - Pitch-mark history ring: `kMaxMarks = 64` (`pitchMarks_`).
  - Per-sample tracking:
    - Drift reset: if `writePos_ - nextExpectedMark_ > static_cast<int64_t>(srcPeriod * 1.5)`, sets `nextExpectedMark_ = writePos_`.
    - When `writePos_ >= nextExpectedMark_ + searchRadius && nextExpectedMark_ >= searchRadius`:
      - Searches `p` in `[nextExpectedMark_ - searchRadius, nextExpectedMark_ + searchRadius]` for the **maximum positive mono-summed sample** `m = 0.5f * (inRingL_[pIdx] + inRingR_[pIdx])`.
      - Stores `bestMark` into `pitchMarks_[markWriteIdx_]`, advances `markWriteIdx_ = (markWriteIdx_ + 1) % 64`, increments `markCount_` up to `64`.
      - Schedules next mark: `nextExpectedMark_ = bestMark + static_cast<int64_t>(std::llround(srcPeriod))`.
- **Synthesis pitch-period scheduling** (`VocalPitchShifter.cpp:253-254, 304-337`):
  - `readLag = psolaLatency / 2`
  - `maxHalfWin = std::max(32, psolaLatency - readLag - 4)`
  - Per-sample countdown: `synthCountdown_ -= 1.0`.
  - When `synthCountdown_ <= 0.0`:
    - `synthPeriod = std::clamp(srcPeriod / static_cast<double>(smoothedRatio_), 20.0, 1600.0)`
    - `halfWin = std::clamp(static_cast<int>(std::llround(std::max(srcPeriod * 0.95, synthPeriod * 0.65))), 48, maxHalfWin)`
    - Nearest valid pitch mark selection:
      - `idealRead = writePos_ - readLag`
      - `margin = static_cast<int64_t>(std::ceil(halfWin * std::max(1.0f, grainRate))) + 2`
      - `maxAllowedRead = writePos_ - margin`
      - `minAllowedRead = writePos_ - kRingSize + margin + 4`
      - Initializes `bestRead = std::clamp(idealRead, minAllowedRead, maxAllowedRead)`, then linearly scans all `markCount_` stored marks in `[minAllowedRead, maxAllowedRead]` to pick the mark minimizing `|cand - idealRead|`.
    - Output grain center: `outCenter = writePos_ + (psolaLatency - readLag)`.
    - Calls `emitGrain(static_cast<double>(bestRead), outCenter, halfWin, grainRate)`.
    - Advances `synthCountdown_ += synthPeriod`.
- **Grain extraction, windowing, and OLA accumulation** (`VocalPitchShifter.cpp:102-124`):
  - `hw = std::clamp(halfWinSamples, 32, 2048)`, `invLen = 1.0f / hw`.
  - For `k = -hw .. +hw` (total length `2 * hw + 1`):
    - Normalized coordinate $u = k / \text{hw} \in [-1, 1]$.
    - **Hann window:**
      $$w[k] = 0.5 \cdot (1.0 + \cos(\pi u))$$
    - **Source position & linear interpolation:**
      - `srcPos = readCenterPos + k * grainRate`
      - `srcFloor = floor(srcPos)`, `frac = srcPos - srcFloor`
      - `i0 = srcFloor & kRingMask`, `i1 = (i0 + 1) & kRingMask`
      - `sL = inRingL_[i0] + frac * (inRingL_[i1] - inRingL_[i0])`
      - `sR = inRingR_[i0] + frac * (inRingR_[i1] - inRingR_[i0])`
    - **OLA accumulation:**
      - `dstIdx = (writeCenterPos + k) & kRingMask`
      - `outRingL_[dstIdx] += sL * w`
      - `outRingR_[dstIdx] += sR * w`
      - `normRing_[dstIdx] += w`
- **OLA gain normalization & slot clearing** (`VocalPitchShifter.cpp:344-351`):
  - `norm = normRing_[wIdx]`
  - If `norm > 1.0e-5f`: `psolaWetL = outRingL_[wIdx] / norm`, `psolaWetR = outRingR_[wIdx] / norm`.
  - Else falls back to `psolaDryL` / `psolaDryR` (at `writePos_ - psolaLatency`).
  - Clears `outRingL_[wIdx] = outRingR_[wIdx] = normRing_[wIdx] = 0.0f`.
- **Smooth `pitchRatio` & `formant` changes** (`VocalPitchShifter.cpp:255, 269-270`):
  - `targetRatio = std::clamp(pitchRatio, 0.25f, 4.0f)`
  - Per-sample 1-pole IIR smoothing:
    - `smoothedRatio_ += 0.008f * (targetRatio - smoothedRatio_)` ($\tau \approx 125$ samples $\approx 2.60\text{ ms}$ at 48 kHz)
    - `smoothedFormant_ += 0.008f * (targetFormant - smoothedFormant_)`
  - **Between-grain vs mid-grain:** `smoothedRatio_` and `smoothedFormant_` are sampled **between grains** (only when `synthCountdown_ <= 0.0`); `grainRate` is constant across a single grain's `emitGrain()` loop.

### 2.3 Formant Implementation (`Preserve Formants` ON vs. OFF & `-12..+12 st`)
- **Formant ratio math** (`VocalPitchShifter.cpp:256-259`):
  - `formantOffset = std::pow(2.0f, std::clamp(formantSemitones, -12.0f, 12.0f) / 12.0f)`
  - `targetFormant`:
    - If `preserveFormants == true`: `formantOffset`
    - If `preserveFormants == false`:
      - `Standard` mode: `targetRatio * formantOffset`
      - `LowLatency` mode: `targetRatio` (ignores `formantOffset` when `preserveFormants == false`)
- **`LowLatency` mode formant path** (`VocalPitchShifter.cpp:310-312`):
  - Time-domain grain resampling: `grainRate = preserveFormants ? smoothedFormant_ : smoothedRatio_` using linear interpolation inside `emitGrain()`.
- **`Standard` mode STFT cepstral spectral-envelope formant warper** (`VocalPitchShifter.h:49-53`, `VocalPitchShifter.cpp:22-56, 126-234, 356-390`):
  - In `Standard` mode, TD-PSOLA fixes `grainRate = 1.0f` (preserving original spectral envelope inherently via pitch-synchronous overlap-add) and feeds `psolaWetL/R` into a post-PSOLA STFT cepstral warper.
  - **STFT parameters:** `kFftOrder = 10`, `kFftSize = 1024`, `kHopSize = 256` (75% overlap), `kStftRingSize = 4096` (`kStftRingMask = 4095`).
  - **Analysis & synthesis window:** Periodic Hann (`0.5 * (1 - cos(2 * pi * n / 1024))`).
  - **Cepstral lifter (`cepLifter_`)** (`VocalPitchShifter.cpp:30-45`):
    - `qCutoff = std::clamp(static_cast<int>(std::llround(sampleRate_ / 650.0)), 16, 256)` (at 48 kHz: `74`)
    - `qTaper = std::max(8, qCutoff / 4)` (at 48 kHz: `18`)
    - `qFlat = std::max(1, qCutoff - qTaper)` (at 48 kHz: `56`)
    - `cepLifter_[0] = 1.0f`; for `n = 1 .. 511`: `1.0f` for `n <= qFlat`, raised-cosine `0.5 * (1 + cos(pi * (n - qFlat) / qTaper))` for `qFlat < n < qCutoff`, `0.0f` for `n >= qCutoff`, mirrored to `kFftSize - n`.
  - **Per-hop processing (`processStftFormantFrame`)**:
    1. Windows last `1024` samples of `stftInL_` (and `stftInR_` if stereo), runs `performRealOnlyForwardTransform(..., true)`.
    2. Computes stereo-averaged power magnitude per bin $k \in [0, 512]$:
       $$\text{mag}[k] = \sqrt{\frac{|X_L[k]|^2 + |X_R[k]|^2}{2}}, \qquad \text{cepWork}[2k] = \ln(\max(\text{mag}[k], 10^{-6}))$$
    3. Inverse FFT → multiplies by `cepLifter_` → zeroes upper half `[1024..2047]` → forward FFT → extracts smooth log spectral envelope `envOrig_[k] = cepWork_[2k]`.
    4. **Envelope warping** (`safeAlpha = clamp(formantAlpha, 0.25f, 4.0f)`):
       - `srcBin = k / safeAlpha`
       - If `srcBin <= 512`: linear interpolation of `envOrig_` at `srcBin`.
       - Else (downward shift HF roll-off): `excess = (srcBin - 512) / 512`, `eWarped = envOrig_[512] - min(2.5f, excess * 1.5f)`.
       - Clamped transfer gain (`kMaxBoostLog = 2.07232658f`, $\pm 18\text{ dB}$):
         $$g[k] = \exp\!\left(\text{clamp}(E_{\text{warped}}[k] - E_{\text{orig}}[k],\; -2.07232658,\; +2.07232658)\right)$$
    5. **RMS energy matching** (computed on Left channel only, lines 196–206):
       - $\text{rmsMatch} = \text{clamp}(\sqrt{E_{\text{in}} / E_{\text{out}}},\; 0.5,\; 2.0)$
       - $\text{postScale} = 0.7 \cdot \text{rmsMatch} + 0.3$
    6. Multiplies both real & imaginary parts of L and R by `binGain_[k] * postScale` (preserving exact phase), inverse FFT, multiplies by synthesis Hann window `w`, OLA-accumulates into `stftOutL_/R_` at `(stftWritePos_ + 1 + n) & kStftRingMask`, and `stftNorm_` accumulates `w * w`.
  - **STFT Bypass & Crossfade (`formantWet_`)** (`VocalPitchShifter.cpp:357-390`):
    - `targetFormantWet = (!isVoiced || isSibilant || std::abs(smoothedFormant_ - 1.0f) < 0.005f) ? 0.0f : 1.0f`
    - `formantWet_ += 0.004f * (targetFormantWet - formantWet_)` ($\tau \approx 250$ samples $\approx 5.2\text{ ms}$ at 48 kHz)
    - STFT frame only runs if `formantWet_ > 1.0e-4f || targetFormantWet > 1.0e-4f`.
    - Phase-aligned bypass reads `stftInL_/R_` delayed by exact `kFftSize` (`1024`) samples; `stftWetL/R` normalizes `stftOut / stftNorm` (if `sNorm > 1e-5f`, else `bypassL/R`).
    - `tunedL = bypassL * (1 - formantWet_) + stftWetL * formantWet_`.

### 2.4 Unvoiced / Sibilance Bypass Crossfade & Time Alignment
- **Target & smoothing** (`VocalPitchShifter.cpp:262, 271`):
  - `targetDry = (!isVoiced || isSibilant) ? 1.0f : 0.0f`
  - `dryBlend_ += 0.004f * (targetDry - dryBlend_)` ($\tau \approx 250$ samples $\approx 5.21\text{ ms}$ at 48 kHz)
- **Latency-aligned dry/wet mix:**
  - **`LowLatency` mode** (`VocalPitchShifter.cpp:340-342, 398-399`):
    - `psolaDryIdx = (writePos_ - psolaLatency + kRingSize) & kRingMask`
    - `outL = psolaWetL * (1.0f - dryBlend_) + psolaDryL * dryBlend_`
  - **`Standard` mode** (`VocalPitchShifter.cpp:391-396`):
    - `totalDryIdx = (writePos_ - totalLatency + kRingSize) & kRingMask` (where `totalLatency = psolaLatency + 1024`)
    - `outL = tunedL * (1.0f - dryBlend_) + dryL * dryBlend_`

### 2.5 Stereo Handling
- **Pitch detection (`AngelTuneDevice.cpp:277-280`):** Mono sum `0.5f * (ch0[i] + ch1[i])` fed into a single `PitchDetector`.
- **Pitch-mark peak search (`VocalPitchShifter.cpp:291`):** Mono sum `0.5f * (inRingL_[pIdx] + inRingR_[pIdx])`.
- **TD-PSOLA synthesis (`VocalPitchShifter.cpp:116-122`):** Linked pitch marks and grain schedule applied identically to separate `inRingL_`/`inRingR_` and `outRingL_`/`outRingR_` buffers.
- **STFT Formant Warper (`VocalPitchShifter.cpp:139-160, 196-223`):** Separate L/R FFTs; cepstral envelope computed from stereo-averaged power `0.5 * (|L|^2 + |R|^2)`; RMS match computed from L channel only; shared `binGain_[k] * postScale` applied to both L and R.

---

## 3. `AngelTuneDevice` Control & Musicality Math

**Files:** `c:\AngelDaw\src\audio\native\devices\AngelTuneDevice.h`, `AngelTuneDevice.cpp`, `NativeDeviceBase.cpp`, `AngelTuneUi.cpp`

### 3.1 Complete Parameter List (27 Parameters)

| Param ID | Display Name | Type | Range / Choices | Step / Skew | Default | Smoothed Ramp |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| `retune_ms` | Retune Speed | Float | `0.0 .. 400.0` ms | step `0.5`, skew `0.35` | `25.0` ms | `15 ms` |
| `flex_tune` | Flex-Tune | Float | `0.0 .. 100.0` % | step `0.1`, linear | `25.0` % | `15 ms` |
| `humanize` | Humanize | Float | `0.0 .. 100.0` % | step `0.1`, linear | `30.0` % | `15 ms` |
| `formant_st` | Formant | Float | `-12.0 .. 12.0` st | step `0.1`, linear | `0.0` st | `15 ms` |
| `smoothing` | Smoothing | Float | `0.0 .. 100.0` % | step `0.1`, linear | `20.0` % | `15 ms` |
| `preserve_formants` | Preserve Formants | Bool | `false` / `true` | — | `true` (`1.0`) | None |
| `quality_mode` | Quality Mode | Choice | `0: Low Latency`, `1: Standard` | — | `1` (`Standard`) | None |
| `follow_project_key` | Follow Project Key | Bool | `false` / `true` | — | `true` (`1.0`) | None |
| `key_root` | Key | Choice | `0: C`, `1: C#`, `2: D`, `3: D#`, `4: E`, `5: F`, `6: F#`, `7: G`, `8: G#`, `9: A`, `10: A#`, `11: B` | — | `0` (`C`) | None |
| `scale_type` | Scale | Choice | `0: Chromatic`, `1: Major`, `2: Natural Minor`, `3: Harmonic Minor`, `4: Dorian`, `5: Mixolydian`, `6: Pentatonic Maj`, `7: Pentatonic Min` | — | `2` (`Natural Minor`) | None |
| `octave` | Octave | Choice | `0: -1 Oct`, `1: 0`, `2: +1 Oct` | — | `1` (`0`) | None |
| `transpose` | Transpose | Float | `-12.0 .. 12.0` st | step `1.0`, linear | `0.0` st | `15 ms` |
| `detune` | Detune | Float | `-50.0 .. 50.0` ct | step `0.5`, linear | `0.0` ct | `15 ms` |
| `note_0` .. `note_11` | Note C .. Note B | Bool (×12) | `false` / `true` | — | `true` (`1.0`) | None |
| `mix` | Mix | Float | `0.0 .. 100.0` % | step `0.1`, linear | `100.0` % | None (base) |
| `output_gain` | Output | Float | `-24.0 .. 12.0` dB | step `0.1`, linear | `0.0` dB | None (base) |

*Note:* Constructor (`AngelTuneDevice.cpp:81`) loads factory preset index `1` (`"Modern R&B Smooth"`) immediately after construction. All 7 smoothed params are sampled once per block (`getNext()` followed by `skip(numSamples - 1)` at lines 255–268).

### 3.2 Scale Quantization & Nearest-Note Selection
- **Scale intervals (`isNoteInScaleIdx`, `AngelTuneDevice.cpp:145-166`):**
  - `rel = ((pc - rootMidi) % 12 + 12) % 12`
  - `0` Chromatic: all 12
  - `1` Major: `{0, 2, 4, 5, 7, 9, 11}`
  - `2` Natural Minor: `{0, 2, 3, 5, 7, 8, 10}`
  - `3` Harmonic Minor: `{0, 2, 3, 5, 7, 8, 11}`
  - `4` Dorian: `{0, 2, 3, 5, 7, 9, 10}`
  - `5` Mixolydian: `{0, 2, 4, 5, 7, 9, 10}`
  - `6` Pentatonic Maj: `{0, 2, 4, 7, 9}`
  - `7` Pentatonic Min: `{0, 3, 5, 7, 10}`
- **Nearest allowed note (`findNearestAllowedMidi`, `AngelTuneDevice.cpp:168-185`):**
  - `center = static_cast<int>(std::round(rawMidi))`
  - Loops `cand` from `center - 12` to `center + 12`, skipping any `pc = ((cand % 12) + 12) % 12` where `!noteMask[pc]` or `!isNoteInScaleIdx(pc, rootMidi, scaleIdx)`.
  - Picks `cand` strictly minimizing `d = std::abs(cand - rawMidi)` (ties favor the lower note due to strict `<`).
  - **Hysteresis at the 50-cent midpoint:** **NONE.** There is no deadband or sticky-note hysteresis to prevent chatter when `rawMidi` hovers near a 50-cent boundary between two allowed notes.

### 3.3 Tuning Curve & Control Math (`AngelTuneDevice.cpp:303-365`)
All tuning state updates execute **once per audio block** (`numSamples`):

1. **Voiced onset reset** (`lines 307-312`):
   - When `lastVoiced_ && !wasVoiced`:
     - `smoothedTargetMidi_ = nearestScaleMidi`
     - `appliedMidi_ = lastRawMidi_`
     - `prevTargetBaseMidi_ = nearestScaleMidi`
     - `sustainedSec_ = 0.0f`
2. **Sustained note detection for Humanize** (`lines 315-320`):
   - If `std::abs(nearestScaleMidi - prevTargetBaseMidi_) < 0.25f`:
     `sustainedSec_ += static_cast<float>(numSamples) / static_cast<float>(sr)`
   - Else: `sustainedSec_ = 0.0f`, `prevTargetBaseMidi_ = nearestScaleMidi`.
3. **Target transition `Smoothing`** (`lines 323-325`):
   - $\tau_{\text{smooth}} = 0.002 + \text{smooth01} \cdot 0.080$ seconds (`2 ms .. 82 ms`)
   - $\alpha_{\text{smooth}} = 1.0 - \exp\!\left(-\dfrac{\text{numSamples}}{\max(8.0,\; \tau_{\text{smooth}} \cdot \text{sr})}\right)$
   - `smoothedTargetMidi_ += smoothAlpha * (nearestScaleMidi - smoothedTargetMidi_)`
4. **`Flex-Tune`** (`lines 328-329, 338`):
   - $\text{errSemis} = |\text{smoothedTargetMidi\_} - \text{lastRawMidi\_}|$
   - $\text{flexStrength} = 1.0 - \text{flex01} \cdot \text{clamp}((\text{errSemis} - 0.15) \cdot 0.65,\; 0.0,\; 0.85)$
   - $\text{desiredMidi} = \text{lastRawMidi\_} + \text{flexStrength} \cdot (\text{smoothedTargetMidi\_} - \text{lastRawMidi\_})$
5. **`Humanize` & `Retune Speed`** (`lines 332-339`):
   - $\text{humanizeScale} = 1.0 + \text{humanize01} \cdot \text{clamp}(\text{sustainedSec\_} \cdot 4.5,\; 0.0,\; 3.5)$ (reaches max `4.5x` slowdown at `~0.778 s` when `humanize = 100%`)
   - $\text{effRetuneSec} = \max(0.0005,\; \text{retuneMs} \cdot 0.001 \cdot \text{humanizeScale})$
   - $\alpha_{\text{retune}} = \begin{cases} 1.0 & \text{if } \text{retuneMs} < 0.5 \\ 1.0 - \exp\!\left(-\dfrac{\text{numSamples}}{\text{effRetuneSec} \cdot \text{sr}}\right) & \text{otherwise} \end{cases}$
   - `appliedMidi_ += retuneAlpha * (desiredMidi - appliedMidi_)`
6. **`Octave`, `Transpose`, `Detune`, and `pitchRatio`** (`lines 271-272, 341-343, 354-356`):
   - `octaveSemis = (octIdx - 1) * 12.0f` (`-12`, `0`, or `+12` st)
   - Voiced: `finalMidi = appliedMidi_ + octaveSemis + transposeSt + (detuneCt * 0.01f)`, `shiftSemis = clamp(finalMidi - lastRawMidi_, -24.0f, 24.0f)`
   - Unvoiced: `appliedMidi_ = lastRawMidi_`, `shiftSemis = clamp(octaveSemis + transposeSt + (detuneCt * 0.01f), -24.0f, 24.0f)`
   - `pitchRatio = std::pow(2.0f, shiftSemis / 12.0f)`
7. **`Mix` & `Output Gain`** (`NativeDeviceBase.cpp:224-246, 295-327`):
   - `NativeDeviceBase` maintains an `8192`-sample latency-compensated dry delay line (`dryDelayL_/R_`) delayed by `getLatencySamples()`.
   - `mix = clamp(getParamValue("mix", 100.0f) * 0.01f, 0.0f, 1.0f)`
   - `outGain = pow(10.0f, clamp(getParamValue("output_gain", 0.0f), -24.0f, 12.0f) / 20.0f)`
   - Per sample: `out = (dryDelayed * (1.0f - mix) + wet * mix) * outGain`.

---

## 4. `VocalNoteAnalyzer` (Offline Clip Tuning Summary)

**Files:** `c:\AngelDaw\src\audio\native\pitch\VocalNoteAnalyzer.h`, `VocalNoteAnalyzer.cpp`

### 4.1 Offline Note-Blob Segmentation (`analyzeAudioBuffer`, `VocalNoteAnalyzer.cpp:8-110`)
- Mixes input buffer to mono (average of all channels), runs `PitchDetector` in `WindowMode::HighPrecision` with fixed hop `max(64, int(sr * 0.005))` (~5 ms).
- Groups contiguous voiced frames into `VocalNoteBlob`s:
  - Bridges a 1-frame unvoiced dip if the next frame is voiced and within `< 0.75` semitones of `anchorMidi`.
  - Splits a blob if `|f.midiFloat - anchorMidi| > 0.70f` for `3` consecutive frames (`pitchJumpRun >= 3`); otherwise updates `anchorMidi = 0.85 * anchorMidi + 0.15 * f.midiFloat`.
  - Discards blobs shorter than `4` frames (`endFrame - startFrame < 4`, ~20 ms).
  - Sets `detectedMidiPitch` and `editedMidiPitch` to the **median** of voiced frame pitches in the blob.
  - Stores `pitchCurveCents` per hop as `clamp((f.midiFloat - medianMidi) * 100.0f, -250.0f, 250.0f)` (`0.0f` on bridged unvoiced frames).

### 4.2 Pitch-Drift / Vibrato Adjustment & `renderTunedClip()` (`VocalNoteAnalyzer.cpp:112-211`)
- Uses `VocalPitchShifter` in `QualityMode::Standard` with `preserveFormants = true`, block size `128`, and latency pre-roll/post-roll padding (`numSamples + latency`, then copies from offset `latency`).
- **Differences from real-time `AngelTuneDevice`:**
  - **No real-time scale quantization, Flex-Tune, Humanize, or Smoothing:** instead uses per-blob `editedMidiPitch`, `globalPitchCenter01` (`effEditedMidi = editedMidiPitch + centerBlend * (round(editedMidiPitch) - editedMidiPitch)`), and `pitchCurveCents` drift/vibrato scaling:
    $$\text{effDrift} = \text{clamp}(\text{pitchDriftAmount} \cdot (1 - \text{driftReduce}) \cdot \text{vibratoDepth},\; 0.0,\; 2.0)$$
    $$\text{deltaSemis} = (\text{effEditedMidi} - \text{detectedMidiPitch}) + \text{origDevSemis} \cdot (\text{effDrift} - 1.0)$$
  - **Per-blob glide:** `blockAlpha = 1 - exp(-n / max(8.0f, glideMs * 0.001f * sr))`, `currentRatio += blockAlpha * (targetRatio - currentRatio)`.
  - **Per-blob gain:** `gainLin = juce::Decibels::decibelsToGain(clamp(b.gainDb, -24.0f, 12.0f))` applied post-shifter.
  - **Unvoiced handling:** passes `isVoiced = voiced`, `isSibilant = !voiced` (outside blobs, `f0Hz = 220.0f`, `targetRatio = 1.0f`).

---

## 5. Complete Factory Preset Dump (6 Presets, Zero Omissions)

**Source:** `c:\AngelDaw\src\audio\native\devices\AngelTuneDevice.cpp:84-111`

Every authored parameter value in `AngelTuneDevice::getFactoryPresets()` is listed verbatim below. Parameters not listed in a preset retain their current/default APVTS values (`follow_project_key=true`, `key_root=0 (C)`, `scale_type=2 (Natural Minor)`, `transpose=0.0`, `detune=0.0`, `note_0..note_11=true`, `output_gain=0.0`).

| # | Preset Name | `quality_mode` | `retune_ms` | `flex_tune` | `humanize` | `smoothing` | `formant_st` | `preserve_formants` | `octave` | `mix` |
| :-: | :--- | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: |
| 0 | **Hard Trap Snap** | `1.0` (Standard) | `0.0` ms | `5.0` % | `5.0` % | `5.0` % | `0.0` st | `1.0` (On) | `1.0` (0) | `100.0` % |
| 1 | **Modern R&B Smooth** *(default)* | `1.0` (Standard) | `24.0` ms | `35.0` % | `35.0` % | `22.0` % | `0.0` st | `1.0` (On) | `1.0` (0) | `100.0` % |
| 2 | **Natural Vocal Polish** | `1.0` (Standard) | `75.0` ms | `55.0` % | `65.0` % | `40.0` % | `0.0` st | `1.0` (On) | `1.0` (0) | `100.0` % |
| 3 | **Live Tracking (Low Latency)** | `0.0` (Low Latency) | `12.0` ms | `25.0` % | `20.0` % | `15.0` % | `0.0` st | `1.0` (On) | `1.0` (0) | `100.0` % |
| 4 | **Deep Formant Layer** | `1.0` (Standard) | `18.0` ms | `20.0` % | `15.0` % | `20.0` % | `-4.5` st | `1.0` (On) | `1.0` (0) | `100.0` % |
| 5 | **Octave Up Ad-Lib** | `1.0` (Standard) | `10.0` ms | `15.0` % | `10.0` % | `15.0` % | `2.0` st | `1.0` (On) | `2.0` (+1 Oct) | `100.0` % |
