# AngelDaw — Longer-Term Goals & Roadmap (`v1.0.0 Candidate 1`)

This document captures larger, multi-session architectural features and hardening items beyond `v1.0.0 Candidate 1`.

> **Completed in `v1.0.0 Candidate 1`:** 19-Device AngelDaw Native Suite (`AngelSynth`, `AngelBass`, `AngelDrums`, `QuickSampler`, `MultiSampler`, 14 Native FX including `AngelTune` & `Multi Reverb` Convolution Mode), Melodyne-style Clip Editor `Tuning` Tab, Hardware MIDI Learn (`Ctrl+Shift+M`), Curved Automation Handles (`Standard` / `SCurve` / `Step`), Full CLAP C ABI Hosting, Mastering Export (`Range` / `Tail` / `Dither`), Bundled VST3 Removal, and Ubuntu/Linux Cross-Platform Hardening (`15/15` CTest PASS).

---

## 1. Bitwig-Style Deep Modulation System
- **Multi-Point Automation Curves & Shapes:**
  - Upgrade linear breakpoint automation (`AutomationPoint`) to support per-segment tension/curvature handles, S-curves, exponential/logarithmic slopes, and step/hold shapes.
  - Add brush/pencil/curve-stamp tools in Arrangement automation lanes.
- **General LFO & Envelope Modulators:**
  - Introduce per-device and per-track modulator slots (LFO, Random/Sample-and-Hold, Audio Envelope Follower, ADSR, Macro Sequencer) with beat-sync, phase, bipolar/unipolar range, and smoothing.
- **Flexible Cross-Parameter & Sidechain Modulation Routing:**
  - Lock-free modulation matrix on the audio thread (`AudioGraphBuilder` / `AudioEngine`) so any modulator or audio sidechain signal can modulate track volume, pan, sends, Utility parameters, or any hosted VST3/CLAP parameter with per-connection depth attenuverters.
  - Visual modulation rings/halos around `ParameterMicroWidget` knobs in `InlinePluginSlot`.

---

## 2. Full Mixer Mastering & Analysis Suite *(Core Implemented)*
- **Implemented:** ITU-R BS.1770-4 / EBU R128 **Momentary / Short-Term / Gated Integrated LUFS** and **4x True-Peak (`dBTP`)** metering on Master or Selected Track via lock-free SPSC FIFO, **Real-Time 4096-pt FFT Spectrum Analyzer** (`20 Hz – 20 kHz` log axis, peak hold, `Flat / +3 dB/oct / +4.5 dB/oct` slope), and **Pre-FX Input Gain Trim** (`-24..+24 dB`) with pre/post peak + clip LEDs across all mixer strips.
- **Deferred Enhancements:** K-system / VU meter modes, and reference-track A/B switching on the Master strip.

---

## 3. Custom Stock FX & Instruments
Once core DAW workflows feel effortless, build proprietary, zero-external-dependency stock DSP modules one by one:
- **Stock Instruments:**
  - Dedicated **Multi-Sampler / Slicer** (transient/beat slicing, choke groups, filter/amp envelopes, velocity layers) to complement the Drum Rack.
  - Proprietary **Wavetable / Subtractive Synth** and **FM/Drum Synth** with custom inline visualizers.
- **Stock Audio Effects:**
  - Parametric EQ with interactive spectrum overlay, Glue/VCA Compressor with GR history, Tape/Tube Saturator, Algorithmic Reverb, Stereo Ping-Pong Delay, and Brickwall True-Peak Limiter.

---

## 4. Distribution, Licensing Audit & Cross-OS Hardening
- **Bundled Third-Party Plugin Licensing Audit:**
  - Audit all binaries and sources under `plugins/bundled` and `third_party/` (e.g., AGPL/GPL vs. MIT/BSD/ISC/permissive vs. personal/non-commercial licenses) before any public binary distribution.
  - Separate or replace any copyleft-restricted bundled plugins with permissively licensed or proprietary stock equivalents for commercial/distributable builds.
- **Linux PipeWire / JACK / ALSA Validation:**
  - End-to-end audio device enumeration, low-latency buffer/sample-rate switching, MIDI hot-plugging, and X11/Wayland VST3/CLAP editor hosting tests on Linux.
- **Plugin Crash Sandboxing *(Implemented)*:**
  - Out-of-process plugin hosting (`--host-plugin` worker + `SandboxedPluginInstance`) with shared-memory audio/MIDI IPC, heartbeat watchdog, and inline **"Plugin Crashed — Reload"** state-blob recovery is implemented (toggleable in `Settings > Plugins`).
- **Expanded Automated & Soak Tests:**
  - Long-running audio-callback fuzz/soak tests (allocations, lock-freedom, NaN/denormal guards, PDC/sidechain topology changes under load), UI interaction tests, and cross-platform CI matrix (Windows/macOS/Linux).
