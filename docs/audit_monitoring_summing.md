# AngelDaw Audio Engine Audit — Live Vocal Monitoring & Audio Summing Static

**Scope:** `src/audio/AudioEngine.h/.cpp` and `src/audio/AudioGraphBuilder.h/.cpp`  
**Goal:** Audit the live-input, vocal monitoring, PDC, and bus-summing signal path for any causes of static, garbage-buffer leakage, double-summing, or NaN/Inf propagation.

---

## 1A. Mandatory Code Inspection Findings

### 1. Buffer Zero-Clearing Before Summing
- **Output hardware channels (`src/audio/AudioEngine.cpp:1140-1144`):** Confirmed clean. All `numOutputChannels` are explicitly zero-cleared via `juce::FloatVectorOperations::clear` at the start of every callback.
- **Live input scratch buffer (`src/audio/AudioEngine.cpp:1146`):** Confirmed clean. `scratchInBuffer_.clear(0, std::min(numSamples, scratchInBuffer_.getNumSamples()))` clears all channels before copying hardware inputs.
- **Per-track / group / return / master buffers (`src/audio/AudioGraphBuilder.cpp:649-650`):** Confirmed clean. Every `node->buffer` is explicitly cleared (`node->buffer.clear(0, n)`) before clip playback or live input monitoring is added.
- **BUG FOUND — Stale tail in `renderTransportBlock` when `!playing` (`src/audio/AudioGraphBuilder.cpp:1060-1064`):** When transport is stopped (the primary live-vocal monitoring state) and `numSamples > snapshot.maxBlockSize`, `renderTransportBlock` called `renderBlock` once without chunking, and `renderBlock` clamped `n = std::min(numSamples, snapshot.maxBlockSize)` (line 624), leaving samples `[n .. numSamples-1]` in `output` un-cleared (stale audio from the previous callback -> buzz/static).
  - **Fix applied:** Chunk the `!playing` path in `renderTransportBlock` by `snapshot.maxBlockSize` (and clear `output` across `numSamples`) identically to the `playing` path.

### 2. Mono vs. Stereo Live Input Channel Mapping
- **Mono/Stereo parsing (`src/audio/AudioGraphBuilder.cpp:76-102`):** Confirmed clean. `"Mono In 1 (Mic)"` maps `chL = 0, chR = 0`; `"Stereo In 1/2"` maps `chL = 0, chR = 1`; `"None"` maps `-1, -1`.
- **Single-channel USB mic mirroring (`src/audio/AudioEngine.cpp:1164-1166`):** Confirmed clean. When the hardware reports `numInputChannels == 1`, channel 0 is mirrored to channel 1 of `scratchInBuffer_` so `Stereo In 1/2` remains centered without reading uninitialized memory.
- **Bounds & Sanitization (`src/audio/AudioEngine.cpp:1158-1162`, `src/audio/AudioGraphBuilder.cpp:712-717`):**
  - **BUG FOUND:** Raw hardware input samples copied into `scratchInBuffer_` were not sanitized for `NaN`/`Inf` (which some WASAPI/ASIO drivers can emit on stream start or buffer glitch), and `renderBlock` did not guard `n <= liveInput->getNumSamples()`.
  - **Fix applied:** Sanitize all copied hardware input samples in `AudioEngine::audioDeviceIOCallbackWithContext` (`std::isfinite(s) ? s : 0.0f`) and clamp `inN = std::min(n, liveInput->getNumSamples())` in `AudioGraphBuilder::renderBlock`.
- **Hardware note (Stereo In 1/2 vs Mono In 1):** On 2-channel interfaces with a microphone plugged only into Input 1, selecting `Stereo In 1/2` will route the open preamp on Input 2 into the right channel. Vocal tracks should use `Mono In 1 (Mic)` (which copies Ch 0 to both L and R) plus the new native `Noise Gate` (`angeldaw.noise_gate`).

### 3. Double-Summing / Feedback Loop / Monitoring + Playback Overlap
- **Confirmed clean (`src/audio/AudioGraphBuilder.cpp:704-719`, `src/audio/AudioEngine.cpp:1220-1237`):**
  - `scratchInBuffer_` is never summed directly to `outputChannelData`; it is only passed to `renderTransportBlock` and `recorder_.pushAudioSamples`.
  - Monitoring logic is mutually exclusive per mode: `In` always monitors; `Auto` monitors only when `recordArm && (!isPlaying || isRecording)`; `Off` never monitors.
  - Topological `evalOrder` guarantees leaf tracks -> parent groups -> returns -> Master with zero feedback cycles.

### 4. Live Monitoring + PDC Delay Line Interaction
- **Confirmed clean (`src/audio/AudioGraphBuilder.h:25-100`, `src/audio/AudioGraphBuilder.cpp:585-604`):**
  - `PdcDelayLine::prepare()` zero-initializes `bufL_` and `bufR_` via `.assign(cap, 0.0f)` with power-of-2 capacity `cap >= delay_ + max(64, maxBlockSize) + 16`, resetting `writePos_ = 0`.
  - Parallel tracks and sends cannot wrap into stale or uninitialized memory.

### 5. Sample-Rate, Block-Size & Denormal Hygiene
- **`juce::ScopedNoDenormals`:** Confirmed active at `src/audio/AudioEngine.cpp:1045`.
- **BUG FOUND — Missing Per-Track NaN/Inf Sanitization Before Bus Summing (`src/audio/AudioGraphBuilder.cpp:937-1003`):**
  - `NaN`/`Inf` sanitization only existed at the final Master-to-output copy (line 1016). Any `NaN`/`Inf` emitted by a track plugin or live input would be summed into Group, Return, and Master buses, poisoning downstream IIR filters/reverbs/compressors.
  - **Fix applied:** Added lock-free, allocation-free per-node `NaN`/`Inf` sanitization immediately after plugin + utility processing (before pre-fader sends, metering, and Group/Master summing).

### 6. Hardware Driver / Buffer-Size Reporting
- **Confirmed clean (`src/audio/AudioEngine.cpp:20-65, 80-100, 990-1003`):**
  - `initializeDefaultDevice()` attempts saved XML -> default 2x2 -> output-only fallback if Windows input/output sample rates mismatch.
  - `audioDeviceAboutToStart()` resizes `scratchOutBuffer_` and `scratchInBuffer_` to `max(4096, currentBlockSize_)` with zero-clear (`clearExtraSpace = true`) before audio callbacks begin.

---

## 1B. Summary of Engine Fixes Applied
1. **`src/audio/AudioEngine.cpp`:** Sanitize hardware `inputChannelData` for `NaN`/`Inf` immediately when copying into `scratchInBuffer_`.
2. **`src/audio/AudioGraphBuilder.cpp`:**
   - Guard `liveInput` copy length with `std::min(n, liveInput->getNumSamples())`.
   - Sanitize every `AudioBusNode::buffer` for `NaN`/`Inf` before sends, metering, and Group/Master summing.
   - Chunk the `!playing` path in `renderTransportBlock` by `snapshot.maxBlockSize` so `numSamples > maxBlockSize` never leaves stale samples in `output`.
