# DSP and Factory Preset Audit: Tremolo/Auto-Pan, Half-Time, Downsampler

Read-only inspection of the live C++ device and UI sources. Source line references below use the repository-relative paths shown. Parameter values are denormalized APVTS values. `FactoryPreset::paramValues` entries are the complete authored values; omitted IDs are explicitly identified per preset.

## Shared native-device behavior

All three constructors call `NativeDeviceBase(createParameterLayout(), false, true)`: no sidechain bus is created, and base Mix/Output processing is enabled. The base class creates standard stereo input and stereo output buses, with the optional sidechain input only when the constructor flag is true ([NativeDeviceBase.cpp:8-25](src/audio/native/NativeDeviceBase.cpp#L8)). All three layouts add Mix (0–100%, default 100%) and Output (−24–+12 dB, default 0 dB) ([NativeDeviceBase.cpp:27-38](src/audio/native/NativeDeviceBase.cpp#L27)).

None of these devices calls `setOversamplingMode` or `setExtraLatencySamples`. NativeDeviceBase defaults to `OversamplingMode::Off`; latency is the selected oversampler latency plus extra latency ([NativeDeviceBase.h:177-189, NativeDeviceBase.cpp:91-120](src/audio/native/NativeDeviceBase.h#L177)). Therefore all three currently run at host sample rate and report **0 samples PDC latency**. They have no device-specific latency compensation. The base class still latency-aligns dry audio if a device reports latency, but that path is inactive here ([NativeDeviceBase.cpp:113-120, 236-257](src/audio/native/NativeDeviceBase.cpp#L113)).

Base Mix is a linear dry/wet crossfade: `smoothedMix += c * (targetMix-smoothedMix)` and output is `(dry*(1-mix) + wet*mix) * smoothedOutputGain`; `c = 1-exp(-1/(max(1,0.012*preparedSampleRate)))`. Mix and output gain thus have a 12 ms one-pole transition. No auto-gain is enabled by these constructors; default makeup is 1.0 ([NativeDeviceBase.cpp:144-148, 306-355](src/audio/native/NativeDeviceBase.cpp#L306)).

The generic parameter smoother is JUCE linear `SmoothedValue`; each `getNext()` refreshes its target from the raw APVTS atomic, and `reset(sampleRate, rampSeconds)` initializes current and target to the current parameter ([NativeDeviceBase.h:146-172, NativeDeviceBase.cpp:70-82](src/audio/native/NativeDeviceBase.h#L146)). “Smoothing” below means this registered per-sample ramp, as distinct from the device's own DSP filter/envelope.

## 1. `TremoloAutoPanDevice` — `angeldaw.tremolo_autopan`

### Architecture and parameter inventory

The class describes a unified left/right amplitude and auto-pan modulator, six LFO waves, shape, output smoothing, phase, amount, offset, invert, and an LR2 120 Hz “Bass Mono Safe” crossover ([TremoloAutoPanDevice.h:11-17](src/audio/native/devices/TremoloAutoPanDevice.h#L11)). Constructor flags are `hasSidechainBus=false`, `useBaseMixAndOutput=true`; oversampling is Off and reported PDC is 0 samples (shared behavior above; constructor at [TremoloAutoPanDevice.cpp:74-85](src/audio/native/devices/TremoloAutoPanDevice.cpp#L74)).

| ID / displayed parameter | Range, step, skew | Default | DSP smoothing |
|---|---|---:|---|
| `sync` / Sync | Boolean | false | Raw value read once per block |
| `rate` / Rate | 0.05–20 Hz, step 0.01, skew 0.4 | 3 Hz | Linear 20 ms |
| `division` / Division | Choice: 1/32, 1/16T, 1/16, 1/8T, 1/8, 1/4T, 1/4, 1/2, 1 Bar, 2 Bar | index 4 (`1/8`) | Raw choice once per block |
| `waveform` / Waveform | Choice: Sine, Tri, SawUp, SawDown, Square, Random | index 0 (Sine) | Raw choice once per block |
| `shape` / Shape | 0–100%, step 0.1, linear | 50% | Linear 20 ms |
| `smooth` / Smooth | 0–100%, step 0.1, linear | 10% | Linear 20 ms |
| `phase` / Phase | 0–360°, step 1, linear | 0° | Linear 20 ms |
| `amount` / Amount | 0–100%, step 0.1, linear | 65% | Linear 15 ms |
| `offset` / Offset | −100–+100%, step 0.1, linear | 0% | Linear 15 ms |
| `invert` / Invert | Boolean | false | Raw value read once per block |
| `bass_mono_safe` / Bass Mono Safe | Boolean | true | Raw value read once per block |
| `mix` / Mix | 0–100%, step 0.1, linear | 100% | Base 12 ms one-pole |
| `output_gain` / Output | −24–+12 dB, step 0.1, linear | 0 dB | Base 12 ms one-pole |

The device parameter definitions and smoother registrations are at [TremoloAutoPanDevice.cpp:18-85](src/audio/native/devices/TremoloAutoPanDevice.cpp#L18). Choice indexes are zero-based. The `rate` range is not used while `sync=true`.

### LFO waveform formulas, shape, and stereo phase

For all formulas, `p = phase01-floor(phase01)` and `s=clamp(shape01,0,1)` ([TremoloAutoPanDevice.cpp:144-182](src/audio/native/devices/TremoloAutoPanDevice.cpp#L144)). The six selected shapes are:

1. **Sine:** `raw=0.5*(1+sin(2πp-π/2))`; `e=2^((0.5-s)*2.2)`; output `clamp(raw,0,1)^e`.
2. **Triangle:** duty/symmetry `d=0.15+0.70s`; output `p/d` when `p<d`, otherwise `1-(p-d)/(1-d)`. This is a linear rise then fall with a shape-controlled peak position, not a curved triangle.
3. **SawUp:** `e=2^((0.5-s)*2.5)`; output `p^e`.
4. **SawDown:** same `e`; output `(1-p)^e`.
5. **Square:** pulse width `pw=0.10+0.80s`; output 1 if `p<pw`, otherwise 0.
6. **Random S&H:** `glide=clamp((s-0.25)/0.75,0,1)`; `t=(glide>0.001) ? min(1,p/glide) : 1`; output `randPrev+(randCurrent-randPrev)*t`. Below shape 25%, it is a step for the cycle; larger shape introduces a ramp over the first `glide` fraction of the cycle.

The unhandled waveform index fallback is `0.5*(1+sin(2πp))`. `invert=true` then maps each waveform output to `1-raw` ([TremoloAutoPanDevice.cpp:261-267](src/audio/native/devices/TremoloAutoPanDevice.cpp#L261)). Random values come from LCG `state=state*1664525+1013904223`; value is `(state>>8)/16777216`, in `[0,1)` ([TremoloAutoPanDevice.cpp:12-15](src/audio/native/devices/TremoloAutoPanDevice.cpp#L12)). New values are selected when phase wraps; right and left use the same RNG stream sequentially. If right phase offset is below 0.005 cycles, right random current/previous are copied from left at the right wrap ([TremoloAutoPanDevice.cpp:245-259](src/audio/native/devices/TremoloAutoPanDevice.cpp#L245)).

`phaseOffset01=phaseDegrees/360`; left phase is `lfoPhase`, right phase is `(lfoPhase+phaseOffset01) mod 1`. Thus 0° makes phases equal and 180° offsets by half a cycle. The UI’s Tremolo and Auto-Pan pills set phase to 0° and 180° respectively ([TremoloAutoPanUi.cpp:64-85, 113-119](src/ui/native/TremoloAutoPanUi.cpp#L64)). Intermediate values are allowed; 360° is phase-equivalent to 0°.

### Sync and transport behavior

For division index `idx`, beats per cycle are: 0→0.125; 1→1/6; 2→0.25; 3→1/3; 4→0.5; 5→2/3; 6→1; 7→2; 8→`barBeats`; 9→`2*barBeats`. `barBeats = numerator*4/denominator` when both time-signature fields are positive, else 4. `bpm=clamp(ctx.bpm,20,400)` and `syncedHz=(bpm/60)/max(0.03125,beatsPerCycle)` ([TremoloAutoPanDevice.cpp:125-142, 208-216](src/audio/native/devices/TremoloAutoPanDevice.cpp#L125)).

When Sync is on **and** `ctx.isPlaying`, each block sets `lfoPhase = frac(ctx.ppqPosition/max(0.03125,beatsPerCycle))` at its start, then advances the phase each sample by `hz/sampleRate`. This is a hard phase assignment, not a smoothed/continuous phase-locked loop. A PPQ seek or loop restart can jump phase; the audio LFO output is only softened by the separate LFO output filter. When stopped, PPQ is not consulted and the LFO free-runs at `syncedHz` (tempo-derived) because `hz=sync ? syncedHz : freeHz` is unconditional on play state. Switching Sync or starting/stopping does not reset or crossfade phase. Phase wraps subtract the integer part and preserve fractional increment ([TremoloAutoPanDevice.cpp:218-223, 232-243, 307-310](src/audio/native/devices/TremoloAutoPanDevice.cpp#L218)).

### Smooth/output gain, pan law, and low-frequency path

`Smooth` is converted to `[0,1]`; cutoff is `400*0.01^smooth01` Hz (400 Hz at 0%, 4 Hz at 100%). One-pole coefficient is `alpha=1-exp(-2π*cutoff/sampleRate)` and state updates `smoothedLfo += alpha*(raw-smoothedLfo)` per processing sample. This coefficient explicitly scales with sample rate, so for a fixed cutoff its exponential time constant is sample-rate-invariant. At 0% Smooth it still filters at 400 Hz; at 100% it filters at 4 Hz. It is an output smoother, not an LFO phase smoother ([TremoloAutoPanDevice.cpp:269-273](src/audio/native/devices/TremoloAutoPanDevice.cpp#L269)).

`amount=clamp(Amount/100,0,1)` and `offset=clamp(Offset/100,-1,1)`. For each channel: `gain=clamp(1-amount*(1-smoothedLfo)+0.5*offset,0,1.5)`. With offset zero and LFO in `[0,1]`, amount 0 gives unity and amount 100 gives gain `[0,1]` (unipolar amplitude modulation); there is no loudness compensation. Offset adds a fixed ±0.5 gain before clamping. Left/right are independently multiplied by their gains, a linear amplitude balance law rather than equal-power pan; at 180° and a complementary waveform this creates opposite level movement, not a constant-power pan law ([TremoloAutoPanDevice.cpp:275-276, 278-293](src/audio/native/devices/TremoloAutoPanDevice.cpp#L275)).

Bass crossover coefficients clamp cutoff to `[20,0.45*sampleRate]`, let `k=tan(πfc/fs)`, `norm=1/(1+k)^2`. LP coefficients: `b0L=k²norm`, `b1L=2k²norm`, `b2L=b0L`, `a1=2(k²-1)norm`, `a2=(1-k)²norm`. Inverted HP coefficients: `b0H=-norm`, `b1H=2norm`, `b2H=b0H`; both sections use the LP denominator. Direct-form-II-transposed state is updated as `y=b0*x+z1; z1=b1*x-a1*y+z2; z2=b2*x-a2*y`. This is the documented 2nd-order LR2 topology, implemented as two cascaded first-order Butterworth sections expressed as one second-order section; `low + high` is an all-pass complement ([TremoloAutoPanDevice.cpp:87-123](src/audio/native/devices/TremoloAutoPanDevice.cpp#L87)).

The crossover is prepared at 120 Hz. For each channel independently, output is `low + high*gain`. Despite the UI label “Bass <120Hz Mono”, no L/R low-band summation or mono duplication occurs; left low stays left and right low stays right. With unity modulation the low and inverted-high branches sum to an all-pass signal; when the high branch is modulated, their relative phase remains the crossover phase relation. The base Mix subsequently blends the original dry input with this crossover/all-pass-derived wet signal, so phase cancellation/comb filtering is possible in the parallel sum, especially with time-varying gain; no phase alignment compensation is applied ([TremoloAutoPanDevice.cpp:184-187, 278-293](src/audio/native/devices/TremoloAutoPanDevice.cpp#L184)).

### Complete factory preset dump

All six authored presets, transcribed from [TremoloAutoPanDevice.cpp:330-363](src/audio/native/devices/TremoloAutoPanDevice.cpp#L330). Each preset omits `rate` or `division` according to mode; `NativeDeviceBase::loadPreset` writes only listed IDs, so omitted values retain their pre-load/current APVTS values ([NativeDeviceBase.cpp:384-394](src/audio/native/NativeDeviceBase.cpp#L384)). These are all the preset-authored values:

| Preset | Authored ID = value | Omitted IDs |
|---|---|---|
| Classic Amp Tremolo | `sync=0`; `rate=4.2`; `waveform=0`; `shape=50`; `smooth=15`; `phase=0`; `amount=65`; `offset=0`; `invert=0`; `bass_mono_safe=0`; `mix=100`; `output_gain=0` | `division` |
| Wide Auto-Pan | `sync=1`; `division=6`; `waveform=0`; `shape=50`; `smooth=12`; `phase=180`; `amount=85`; `offset=0`; `invert=0`; `bass_mono_safe=1`; `mix=100`; `output_gain=0` | `rate` |
| 16th Chopper | `sync=1`; `division=2`; `waveform=4`; `shape=45`; `smooth=8`; `phase=0`; `amount=95`; `offset=0`; `invert=0`; `bass_mono_safe=1`; `mix=100`; `output_gain=0` | `rate` |
| Pumping Sidechain Sim | `sync=1`; `division=6`; `waveform=2`; `shape=65`; `smooth=12`; `phase=0`; `amount=80`; `offset=0`; `invert=0`; `bass_mono_safe=0`; `mix=100`; `output_gain=0` | `rate` |
| Random S&H Pan | `sync=1`; `division=4`; `waveform=5`; `shape=35`; `smooth=25`; `phase=180`; `amount=75`; `offset=0`; `invert=0`; `bass_mono_safe=1`; `mix=100`; `output_gain=0` | `rate` |
| Slow Stereo Swell | `sync=0`; `rate=0.35`; `waveform=1`; `shape=50`; `smooth=30`; `phase=90`; `amount=60`; `offset=0`; `invert=0`; `bass_mono_safe=1`; `mix=100`; `output_gain=0` | `division` |

## 2. `HalfTimeDevice` — `angeldaw.half_time`

### Architecture and parameter inventory

Constructor flags are `false,true`: no sidechain, base Mix/Output enabled. Oversampling Off; 0 samples reported PDC. The device allocates stereo circular write buffers during `prepareNative`; it uses two alternating Hermite read heads, loop-phase fades, and four LR4 filter instances ([HalfTimeDevice.cpp:22-29, 162-169](src/audio/native/devices/HalfTimeDevice.cpp#L22)).

| ID / displayed parameter | Range, step, skew | Default | DSP smoothing |
|---|---|---:|---|
| `loop` / Loop | Choice: 1/16, 1/8, 1/4, 1/2, 1 Bar, 2 Bar, 4 Bar | index 4 (1 Bar) | Raw choice once per block |
| `mode` / Mode | Choice: 2x, 1.5x, 4x | index 0 (2x) | Raw choice once per block |
| `smooth` / Smooth | 2–100 ms, step 0.1, skew 0.6 | 20 ms | Linear 15 ms |
| `fade_in` / Fade In | 0–50%, step 0.1, linear | 5% | Linear 15 ms |
| `fade_out` / Fade Out | 0–50%, step 0.1, linear | 5% | Linear 15 ms |
| `low_split` / Low Split | 20–2000 Hz, logarithmic, interval 0.1 Hz | 20 Hz | Linear 20 ms |
| `high_split` / High Split | 1000–20000 Hz, logarithmic, interval 1 Hz | 20000 Hz | Linear 20 ms |
| `mix` / Mix | 0–100%, step 0.1, linear | 100% | Base 12 ms one-pole |
| `output_gain` / Output | −24–+12 dB, step 0.1, linear | 0 dB | Base 12 ms one-pole |

Definitions and registrations: [HalfTimeDevice.cpp:22-29, 35-83](src/audio/native/devices/HalfTimeDevice.cpp#L22). The “Fade In/Out” UI knobs are in percent of loop phase, not milliseconds ([HalfTimeUi.cpp:64-84](src/ui/native/HalfTimeUi.cpp#L64)).

### Circular buffer, transport phase, speed ratios, interpolation

At prepare, buffer capacity is `max(4096, ceil(24.0*sampleRate)+128)` samples per channel. The 24 seconds comes from 4 bars × 4 quarter-note beats/bar × 60/40 seconds/beat. At 192 kHz this is `ceil(24*192000)+128 = 4,608,128` samples per channel, so it covers the stated 4/4, 4-bar, 40 BPM condition without wrapping/clipping. Actual loop length is clamped to `[64,bufferSize-16]`. This capacity assumes the stated 4/4 interpretation; an unusually long time signature can request more than 16 quarter-note beats and gets silently clamped to `bufferSize-16` ([HalfTimeDevice.cpp:162-169, 226-251](src/audio/native/devices/HalfTimeDevice.cpp#L162)).

Every processed input sample is written at `writePos`; after processing, `writePos=(writePos+1)%bufferSize`. `resetNative()` zero-fills both audio buffers, resets write position and phases/head state, resets filters and UI waveform telemetry ([HalfTimeDevice.cpp:171-198, 258-264, 401](src/audio/native/devices/HalfTimeDevice.cpp#L171)). There is no `prepareNative` or explicit reset on transport stop, seek, or loop restart. Each block starts phase calculation from `ctx.ppqPosition`; while playing, per-sample PPQ advances by `bpm/(60*sr)`. While stopped, `freeRunningPhase` advances by `1/loopLengthSamples` per sample, so the loop continues free-running. A seek or playback start/stop discontinuity changes phase but does not clear the circular audio history; reads can therefore include previously written/stale audio. The first buffer traversal after prepare reads zero-initialized history until it has filled ([HalfTimeDevice.cpp:256-278](src/audio/native/devices/HalfTimeDevice.cpp#L256)).

Loop beat lengths by choice index are 0→0.25 beat, 1→0.5, 2→1, 3→2, 4→beats/bar, 5→2×beats/bar, 6→4×beats/bar. `beatsPerBar=max(1,numerator)*4/max(1,denominator)`. Modes map to read speed ratios `{0.5, 2/3, 0.25}` for labels `{2x,1.5x,4x}`. `samplesPerBeat=(60/bpm)*sr`; `loopLengthSamples=clamp(loopBeats*samplesPerBeat,64,bufferSize-16)`. Playback phase `speed` therefore advances through the captured loop at half, two-thirds, or one-quarter of write speed, producing nominal 2×, 1.5×, or 4× time expansion. Active read offset is `4 + loopPhase*loopLengthSamples*(1-speed)`, with a fixed four-sample safety lag. Its read position is `writePos-offset`; an outgoing head offset increments by `1-speed` per sample ([HalfTimeDevice.cpp:226-251, 309-319](src/audio/native/devices/HalfTimeDevice.cpp#L226)).

For wrapped position `pos`, `wrapped=fmod(pos,bufferSize)` adjusted positive; `i1=int(wrapped)`, `x=wrapped-i1`, and indices `i0=(i1-1+N)%N`, `i2=(i1+1)%N`, `i3=(i1+2)%N`. Four-point Hermite coefficients are `c0=y1`; `c1=0.5*(y2-y0)`; `c2=y0-2.5*y1+2*y2-0.5*y3`; `c3=0.5*(y3-y0)+1.5*(y1-y2)`. Output is `((c3*x+c2)*x+c1)*x+c0` ([HalfTimeDevice.cpp:13-19, 200-217](src/audio/native/devices/HalfTimeDevice.cpp#L13)).

### Loop crossfade, Smooth, and Fade In/Out

On initial phase, head 0 is activated at `4 + loopPhase*loopLengthSamples*(1-speed)` and head 1 is off. Later, a wrap triggers only if `loopPhase < prevLoopPhase-0.5`. The old active head and the new active head both receive `fadeSamplesRemaining=fadeTotalSamples=smoothSamples`; the new head is placed at the current phase offset. `smoothSamples=clamp(smoothMs*0.001*sr,16,loopLengthSamples*0.5)`. For a 20 ms Smooth at 192 kHz, nominal duration is 3,840 samples = 20 ms unless the loop half-length clamp is smaller; minimum is 16 samples (0.0833 ms at 192 kHz). ([HalfTimeDevice.cpp:280-306](src/audio/native/devices/HalfTimeDevice.cpp#L280)).

Crossfade uses `t=1-fadeSamplesRemaining/max(1,fadeTotalSamples)`, `fadeIn=0.5*(1-cos(π*clamp(t,0,1)))`, active gain=`fadeIn`, other gain=`1-fadeIn`; both counters decrease by one per sample, then the other head deactivates at zero. These are complementary linear-amplitude raised-cosine gains, **not equal-power** gains. A large seek that does not satisfy the backward-difference threshold does not start a crossfade. A qualifying backward phase jump can start one even if it is a seek rather than a loop boundary ([HalfTimeDevice.cpp:293-306, 322-347](src/audio/native/devices/HalfTimeDevice.cpp#L293)).

The named Fade In/Out parameters are implemented as a loop-phase envelope on the wet read: `fadeInFrac=clamp(FadeIn*0.01,0,0.5)` and `fadeOutFrac=clamp(FadeOut*0.01,0,0.5)`. Start gain multiplies by `0.5*(1-cos(π*(phase/fadeInFrac)))` while `phase<fadeInFrac`; end gain multiplies by `0.5*(1-cos(π*clamp(((1-phase)/fadeOutFrac),0,1)))` while `phase>1-fadeOutFrac`. It is applied to wet audio before band split and base Mix. Thus Fade In/Out do exist for each loop cycle; they are not an engagement/disengagement or transport-state fade ([HalfTimeDevice.cpp:349-362](src/audio/native/devices/HalfTimeDevice.cpp#L349)).

No additional envelope is applied when Mix moves, the host bypasses the plugin, transport starts/stops, or loop/mode is changed. Mix itself has the generic 12 ms base smoothing, but effect bypass is not handled in this device. Loop/mode choice is read raw once per block; a live change immediately changes phase denominator/speed and can create read-position discontinuity. Smooth crossfade only runs on the stated phase-wrap test, not on parameter changes. Filter parameters are smoothed, but there is no engagement fade ([HalfTimeDevice.cpp:231-251, 258-278, 309-362](src/audio/native/devices/HalfTimeDevice.cpp#L231)).

### LR4 band split and phase behavior

There are four stereo filter sections: dry low-pass and wet high-pass at Low Split; dry high-pass and wet low-pass at effective High Split. Each section is two cascaded identical second-order Butterworth biquads (`Q=0.70710678`), yielding 4th-order Linkwitz-Riley low-pass or high-pass. For `w0=2πfc/fs`, `alpha=sin(w0)/(2Q)`, `a0Inv=1/(1+alpha)`, denominator coefficients are `a1=-2cos(w0)*a0Inv`, `a2=(1-alpha)*a0Inv`. LP numerators: `b0=b2=0.5*(1-cos(w0))*a0Inv`, `b1=(1-cos(w0))*a0Inv`. HP numerators: `b0=b2=0.5*(1+cos(w0))*a0Inv`, `b1=-(1+cos(w0))*a0Inv`. Frequency clamps to `[10,0.45*sr]`; coefficients update only when frequency differs by at least 0.05 Hz. Each biquad uses transposed direct form II: `y=b0*x+z1; z1=b1*x-a1*y+z2; z2=b2*x-a2*y` ([HalfTimeDevice.cpp:126-160](src/audio/native/devices/HalfTimeDevice.cpp#L126); state equation [HalfTimeDevice.h:48-60](src/audio/native/devices/HalfTimeDevice.h#L48)).

Low Split is active only if `lowSplitHz>21`: low dry is LP-filtered original input; wet is HP-filtered, then low dry is added. `effectiveHighHz=max(highSplitHz,lowSplitHz+50)`. High split is active only if effective high `<19850`: dry is HP-filtered original input; currently combined output is LP-filtered, then dry high is added. This routes outside-band frequencies dry around the time-stretched signal, but no delay/phase alignment is applied between original dry bands and the loop-buffered wet band. Even LR4 complementary magnitude/phase at a boundary does not align dry and time-shifted audio. The base linear dry/wet Mix adds another parallel sum; cancellation/comb filtering around split frequencies and throughout the spectrum is possible ([HalfTimeDevice.cpp:364-397](src/audio/native/devices/HalfTimeDevice.cpp#L364)).

### Complete factory preset dump

All six authored presets from [HalfTimeDevice.cpp:85-124](src/audio/native/devices/HalfTimeDevice.cpp#L85). No parameters are omitted in these presets.

| Preset | Authored ID = value | Omitted IDs |
|---|---|---|
| Classic Half-Time | `loop=4`; `mode=0`; `smooth=20`; `fade_in=5`; `fade_out=5`; `low_split=20`; `high_split=20000`; `mix=100`; `output_gain=0` | None |
| Trap Top-End | `loop=3`; `mode=0`; `smooth=15`; `fade_in=4`; `fade_out=4`; `low_split=450`; `high_split=16000`; `mix=100`; `output_gain=0` | None |
| Subtle Fifth | `loop=4`; `mode=1`; `smooth=30`; `fade_in=8`; `fade_out=8`; `low_split=120`; `high_split=12000`; `mix=65`; `output_gain=0` | None |
| Deep Chop 4x | `loop=2`; `mode=2`; `smooth=12`; `fade_in=3`; `fade_out=5`; `low_split=80`; `high_split=14000`; `mix=100`; `output_gain=0` | None |
| Ambient Wash | `loop=5`; `mode=0`; `smooth=75`; `fade_in=20`; `fade_out=20`; `low_split=200`; `high_split=8000`; `mix=55`; `output_gain=0` | None |
| Stutter Gate 1/8 | `loop=1`; `mode=0`; `smooth=6`; `fade_in=2`; `fade_out=2`; `low_split=20`; `high_split=20000`; `mix=85`; `output_gain=0` | None |

## 3. `DownsamplerDevice` — `angeldaw.downsampler`

### Architecture and parameter inventory

Constructor flags are `false,true`; no sidechain and base Mix/Output enabled. Oversampling Off; reported PDC 0 samples. The class uses a shared phase accumulator, held stereo samples, one deterministic xorshift32 RNG, and four stereo biquads ([DownsamplerDevice.cpp:14-22, DownsamplerDevice.h:38-97](src/audio/native/devices/DownsamplerDevice.cpp#L14)).

| ID / displayed parameter | Range, step, skew | Default | DSP smoothing |
|---|---|---:|---|
| `sample_rate` / Sample Rate | 200–44100 Hz; logarithmic mapping `s*(e/s)^v`; interval rounds to integer | 12000 Hz | Linear 15 ms |
| `clock_jitter` / Clock Jitter | 0–100%, step 0.1, linear | 0% | Linear 15 ms |
| `pre_filter` / Pre-Filter | Boolean | true | Raw value once per block |
| `bit_depth` / Bit Depth | 1–24 bits, step 0.05, linear | 12 bits | Linear 15 ms |
| `drive` / Drive | 0–24 dB, step 0.1, linear | 0 dB | Linear 15 ms |
| `dither` / Dither | Boolean | false | Raw value once per block |
| `post_hp` / Post HP | 20–2000 Hz; logarithmic mapping; interval rounds to integer | 20 Hz | Linear 20 ms |
| `post_lp` / Post LP | 500–20000 Hz; logarithmic mapping; interval rounds to integer | 20000 Hz | Linear 20 ms |
| `mix` / Mix | 0–100%, step 0.1, linear | 100% | Base 12 ms one-pole |
| `output_gain` / Output | −24–+12 dB, step 0.1, linear | 0 dB | Base 12 ms one-pole |

Exact layouts and smoother registration: [DownsamplerDevice.cpp:14-22, 28-84](src/audio/native/devices/DownsamplerDevice.cpp#L14). Continuous parameters are clamped again in the audio loop; parameter smoothing is linear, not logarithmic despite the logarithmic UI mapping for frequency controls.

### Anti-alias prefilter, fractional ZOH, and clock jitter

When `pre_filter=true` and `targetSr<44050`, prefilter cutoff is `clamp(0.42*targetSr,80,0.45*hostSr)`. It is a second-order Butterworth low-pass. `hostSr=max(8000,ctx.sampleRate)`. For cutoff `fc`, `w0=2πfc/hostSr`, `alpha=sin(w0)/(2*0.70710678)`, `a0Inv=1/(1+alpha)`, LP numerator is `b0=b2=0.5*(1-cos(w0))*a0Inv`, `b1=(1-cos(w0))*a0Inv`; denominator `a1=-2*cos(w0)*a0Inv`, `a2=(1-alpha)*a0Inv`. Cutoff clamps in coefficient builder to `[15,0.45*hostSr]`. Stereo states are independent. Coefficients are only recalculated if cutoff differs by at least 0.2 Hz, and state is retained during coefficient changes. `pre_filter=false` bypasses both prefilter and the reconstruction filter; it does not bypass the ZOH ([DownsamplerDevice.cpp:127-150, 179-213](src/audio/native/devices/DownsamplerDevice.cpp#L127)).

ZOH phase starts at 1.0. Per host sample, `baseStep=min(1,targetSr/hostSr)` and `zohPhase += baseStep*jitterStepFactor`. If phase reaches/exceeds one, it subtracts `floor(phase)` and samples the current prefiltered L/R into held values. Output is the last held sample; there is no fractional interpolation at the transition. It is a naive sample-and-hold, with one shared event clock for both channels. A swept sample-rate control is smoothed over 15 ms, so the phase increment changes each sample rather than stepping abruptly; sample quantization in the UI is integer Hz, but the parameter’s smoother can pass fractional values internally. This mitigates zippering but cannot make the discontinuous sample-hold waveform smooth ([DownsamplerDevice.cpp:156-161, 186-236](src/audio/native/devices/DownsamplerDevice.cpp#L156)).

The header’s RNG is xorshift32: `state ^= state<<13; state ^= state>>17; state ^= state<<5; return int32(state)*2.3283064365386963e-10`, nominal range `[-0.5,0.5)`. On each ZOH event with jitter >0.1%, it computes `randSigned`, then `jitterWalk=0.88*jitterWalk+0.12*randSigned`; next factor is `clamp(1+jitterWalk*0.85*jitterFrac,0.45,1.85)`, where `jitterFrac=clamp(ClockJitter*0.01,0,1)`. At zero jitter walk/factor reset to 0/1. Since factor is positive and bounded `[0.45,1.85]`, jitter cannot make the phase step zero or negative. It is one shared jitter walk and phase for stereo, so there is no independent L/R clock drift. The RNG state itself is not reset in `resetNative()`; only phase, held values, jitter factor/walk, and filter states reset ([DownsamplerDevice.h:68-83, DownsamplerDevice.cpp:156-170, 215-232](src/audio/native/devices/DownsamplerDevice.h#L68)).

### Quantization, TPDF dither, reconstruction and mix phase

Drive stage, when `driveDb>0.05`, is `tanh(out*10^(driveDb/20))`. For `bitDepth<23.95`, `levels=2^(bitDepth-1)`, `invLevels=1/levels`, and quantization is `round(out*levels)*invLevels`. This is symmetric mid-tread rounding with zero as a representable code; with dither disabled, exact zero stays exact zero through quantization (filter states can still emit residuals after prior nonzero input). ([DownsamplerDevice.cpp:238-256](src/audio/native/devices/DownsamplerDevice.cpp#L238)).

If dither is enabled, independent draws per channel add `tpdf=0.5*(u1-u2)*invLevels` before rounding; since `u` spans approximately ±0.5, the triangular difference gives approximately ±0.5 quantization-step peak amplitude. `invLevels=2^(1-bits)`, so the scaling tracks bit depth. At silent input this random value can round to nonzero codes; dither therefore produces audible-band noise/hiss rather than preserving digital silence. No noise gate or silence exception exists. With dither off, the 0 input quantizes to 0 exactly. RNG is deterministic from seed `0x12345678` and is shared sequentially across stereo dither draws ([DownsamplerDevice.h:68-83, DownsamplerDevice.cpp:245-255](src/audio/native/devices/DownsamplerDevice.h#L68)).

When Pre-Filter is enabled and target rate `<44050`, reconstruction low-pass cutoff is `clamp(0.45*targetSr,100,0.45*hostSr)`, implemented with the same second-order Butterworth LP topology/formulas above. It follows target rate, as does prefilter cutoff, but both filters are disabled together when Pre-Filter is off. Then optional Post HP uses a Butterworth high-pass at `post_hp` only if `>21 Hz`; optional Post LP uses Butterworth low-pass only if `<19850 Hz`. Their coefficient builder clamps cutoff to `[15,0.45*hostSr]`, uses Q `1/√2`, and updates only for a frequency change ≥0.2 Hz. There is no DC blocker beyond the optional HP, whose default 20 Hz value is bypassed by the `>21` condition. No reconstruction FIR or explicit latency is present ([DownsamplerDevice.cpp:127-150, 258-273](src/audio/native/devices/DownsamplerDevice.cpp#L127)).

The device writes only the processed signal into the wet buffer; base Mix then linearly combines it with original unfiltered dry input. The reconstruction/post-filter path has frequency-dependent phase delay and the ZOH adds its own timing/hold behavior, but the dry branch has no matching filters or delay. Parallel Mix can therefore create phase cancellation/comb filtering. At Mix 0 the base output is dry; at 100 it is processed ([NativeDeviceBase.cpp:340-355](src/audio/native/NativeDeviceBase.cpp#L340)).

### Complete factory preset dump

All six authored presets from [DownsamplerDevice.cpp:86-125](src/audio/native/devices/DownsamplerDevice.cpp#L86). No parameters are omitted.

| Preset | Authored ID = value | Omitted IDs |
|---|---|---|
| 12-Bit MPC | `sample_rate=26040`; `clock_jitter=5`; `pre_filter=0`; `bit_depth=12`; `drive=2.5`; `dither=1`; `post_hp=35`; `post_lp=14000`; `mix=100`; `output_gain=0` | None |
| 8-Bit Console | `sample_rate=11025`; `clock_jitter=0`; `pre_filter=1`; `bit_depth=8`; `drive=1.5`; `dither=0`; `post_hp=60`; `post_lp=8500`; `mix=100`; `output_gain=0` | None |
| Crunchy Lo-Fi | `sample_rate=6000`; `clock_jitter=25`; `pre_filter=1`; `bit_depth=6.5`; `drive=6`; `dither=1`; `post_hp=120`; `post_lp=5500`; `mix=100`; `output_gain=0` | None |
| Aliased Ring | `sample_rate=1400`; `clock_jitter=0`; `pre_filter=0`; `bit_depth=10`; `drive=3`; `dither=0`; `post_hp=40`; `post_lp=18000`; `mix=85`; `output_gain=0` | None |
| Telephone 4-Bit | `sample_rate=3400`; `clock_jitter=15`; `pre_filter=1`; `bit_depth=4`; `drive=8`; `dither=0`; `post_hp=350`; `post_lp=3400`; `mix=100`; `output_gain=-1.5` | None |
| Broken Clock | `sample_rate=4500`; `clock_jitter=80`; `pre_filter=0`; `bit_depth=7`; `drive=4`; `dither=1`; `post_hp=80`; `post_lp=9000`; `mix=100`; `output_gain=0` | None |

## UI/source surface inspected

Tremolo UI exposes Sync, Rate/Division switching, waveform, Shape, Smooth, Phase, Amount, Offset, Invert, Bass Mono Safe, Mix, Output and L/R history; phase pills write 0°/180° ([TremoloAutoPanUi.cpp:64-145](src/ui/native/TremoloAutoPanUi.cpp#L64), [TremoloAutoPanUi.h:25-66](src/ui/native/TremoloAutoPanUi.h#L25)). HalfTime UI exposes Loop, Mode, Smooth, Fade In/Out, Low/High Split, Mix, Output, dry/wet waveform history and loop playhead ([HalfTimeUi.cpp:8-12, 64-124](src/ui/native/HalfTimeUi.cpp#L8), [HalfTimeUi.h:18-75](src/ui/native/HalfTimeUi.h#L18)). Downsampler UI exposes Sample Rate, Bit Depth, Jitter, Drive, Post HP/LP, Mix/Output, Pre-Filter and Dither with scope history ([DownsamplerUi.cpp:6-32, 66-94](src/ui/native/DownsamplerUi.cpp#L6), [DownsamplerUi.h:15-61](src/ui/native/DownsamplerUi.h#L15)). UI timer rates and visualization do not change DSP behavior.

## Engineering findings

Concrete issues supported by the inspected code:

1. **Tremolo sync phase can jump.** Synced playing mode reanchors phase at every block directly from PPQ. PPQ loop jumps, seeks, and transport transitions do not receive a phase ramp. The one-pole LFO output smoother can reduce but does not guarantee click-free output, particularly at low Smooth settings (400 Hz cutoff at 0%).
2. **Tremolo “Bass Mono Safe” is not mono.** The 120 Hz low branches are filtered independently and returned to their original L/R channels; no low-band sum/duplication is present.
3. **Tremolo modulation is amplitude balance, not equal-power panning.** The L/R gains are independent linear multipliers with no pan-law compensation. Offset may also clamp gains at 0 or 1.5.
4. **HalfTime's loop fades do not cover engagement or transport.** Fade In/Out only shape the wet loop-phase envelope. There is no effect-engagement, bypass, start, or stop fade. Mix has only the base 12 ms smoothing, and loop/mode selections are raw per-block values.
5. **HalfTime head crossfade is not equal-power and only handles detected phase wraps.** Complementary raised-cosine gains can dip in level for uncorrelated signals; seeks or live loop changes may not meet the wrap detector and may jump read position without a fade.
6. **HalfTime can replay stale buffer content after seeks/transitions.** Audio history is cleared only in reset/prepare, not on transport stop, seek, or restart. The 24-second capacity is sufficient for 4 bars at 40 BPM in 4/4 at 192 kHz, but arbitrary time signatures can exceed its 16-quarter-note sizing and are clamped.
7. **HalfTime split-band dry/wet phases are not aligned.** Original dry bands are combined with loop-buffered time-shifted wet audio without delay matching; base parallel Mix adds another unaligned dry/wet sum. Phase cancellation/comb filtering is possible around the crossover and elsewhere.
8. **Downsampler ZOH transitions are sample-and-hold discontinuities.** The fractional phase controls which host sample is held but does not interpolate at sub-sample event times. Rate smoothing avoids raw parameter steps, but the held waveform itself can click/alias by design.
9. **Downsampler dither makes silence non-silent.** TPDF is added before rounding even when input is exactly zero; quantized noise codes can result. No silence gate or dither suppression exists.
10. **Downsampler filters are not phase matched to dry Mix.** Reconstruction and post filters are only in the wet path; the base linear Mix with unfiltered dry can cancel/comb-filter. The optional Post HP is the only DC rejection, and it is disabled at the default 20 Hz setting.
11. **Downsampler jitter is bounded positive and stereo-linked.** Factor limits prevent a zero/negative step and shared phase prevents L/R clock drift; this is a verified non-issue for the audited implementation, not a defect.
12. **Tremolo presets leave an inactive control stale.** Each preset authors either `rate` or `division`, not both, and the shared preset loader leaves omitted IDs untouched. Sync is set by every preset, so the omitted setting is normally inactive immediately after load, but toggling Sync later can reveal a Rate/Division value left by a previous preset or user state.

