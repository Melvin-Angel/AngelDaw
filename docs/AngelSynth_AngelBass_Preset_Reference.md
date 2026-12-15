# AngelSynth and AngelBass Factory Preset Reference

This reference documents the factory preset configuration currently defined in the source. Values are the authored parameter values before JUCE range conversion. Preset order follows the instrument browser order. Descriptions are the source descriptions.

## AngelSynth implementation

AngelSynth is a 16-voice polyphonic hybrid wavetable synthesizer. Each voice combines two band-limited, mip-mapped wavetables with continuous morphing, up to five unison voices, detune and stereo spread, FM, and a sine sub layer. A per-voice filter and amp/filter envelopes shape the sound; an LFO can target pitch, filter, or pan. A texture generator adds vinyl, air, dust, or shimmer, and a shared chorus/delay/reverb/warmth stage processes the output. Factory presets set oscillator, filter, envelope, modulation, texture, effects, and playing-mode parameters. The six macro controls are all initialized to 50 in every factory preset (neutral macro position). Every preset also sets instrument output gain to 0 dB.

### AngelSynth value key

- `waveA`, `waveB`: wavetable names. Available tables: PureSine, WarmTriangle, AnalogSaw, PulseSquare, SuperSaw, ElectricTine, GlassyBell, WoodyMarimba, VocalFormantAh, VocalFormantOo, LushString, DarkOrgan, HollowFlute, MetallicFM, WarmSub, GrittyReese.
- `fmRatio`: index mapping 0=0.5x, 1=1x, 2=2x, 3=3x, 4=3.5x, 5=4x. `texture`: 0=Vinyl Warmth, 1=Breathy Air, 2=Pink Dust, 3=Bell Shimmer.
- `filter`: 0=LP 12dB, 1=LP 24dB, 2=HP 12dB, 3=BP 12dB, 4=Warm Ladder. `lfoTarget`: 0=Pitch, 1=Filter, 2=Pan.
- Envelope times are seconds; cutoff is Hz; LFO rate is Hz; modulation/effect levels are on 0–100-style scales unless noted. `morph` is 0–1; `res` is 0–0.95; sustain values are 0–1.

### Afrobeats

#### Keys

**Lagos Sunset Keys** — Warm sun-soaked Rhodes with gentle chorus

`A=ElectricTine; B=WarmTriangle; morph=0.22; unison=2; detune=12.0; spread=55.0; fmRatio=2; FM=16.0; sub=15.0; texture=0; texLvl=12.0; filter=4; cutoffHz=3800.0; res=0.12; filterEnv=28.0; ampA=0.004; ampD=0.65; ampS=0.55; ampR=0.45; fltA=0.004; fltD=0.45; fltS=0.25; fltR=0.35; LFOHz=1.8; LFO=10.0; LFOtarget=0; chorus=32.0; delay=18.0; reverb=32.0; warmth=24.0; mono=false; glideMs=0.0`

**Warm Afro Rhodes** — Classic bouncy Afrobeats electric piano

`A=ElectricTine; B=PureSine; morph=0.15; unison=2; detune=8.0; spread=45.0; fmRatio=2; FM=12.0; sub=20.0; texture=0; texLvl=8.0; filter=0; cutoffHz=4400.0; res=0.10; filterEnv=24.0; ampA=0.003; ampD=0.55; ampS=0.48; ampR=0.35; fltA=0.003; fltD=0.35; fltS=0.20; fltR=0.30; LFOHz=2.2; LFO=8.0; LFOtarget=2; chorus=28.0; delay=12.0; reverb=24.0; warmth=22.0; mono=false; glideMs=0.0`

**Palm Wine EP** — Vintage tape-warped Afro keys

`A=ElectricTine; B=DarkOrgan; morph=0.30; unison=3; detune=16.0; spread=60.0; fmRatio=1; FM=14.0; sub=18.0; texture=0; texLvl=16.0; filter=4; cutoffHz=2900.0; res=0.14; filterEnv=30.0; ampA=0.006; ampD=0.70; ampS=0.52; ampR=0.50; fltA=0.005; fltD=0.50; fltS=0.30; fltR=0.40; LFOHz=1.4; LFO=14.0; LFOtarget=0; chorus=38.0; delay=20.0; reverb=30.0; warmth=34.0; mono=false; glideMs=0.0`

**Soft Glass Tines** — Silky FM tine keys with airy shimmer

`A=ElectricTine; B=GlassyBell; morph=0.28; unison=2; detune=10.0; spread=65.0; fmRatio=3; FM=20.0; sub=10.0; texture=3; texLvl=14.0; filter=0; cutoffHz=5600.0; res=0.08; filterEnv=22.0; ampA=0.003; ampD=0.80; ampS=0.42; ampR=0.55; fltA=0.003; fltD=0.40; fltS=0.20; fltR=0.40; LFOHz=1.5; LFO=6.0; LFOtarget=2; chorus=26.0; delay=22.0; reverb=36.0; warmth=16.0; mono=false; glideMs=0.0`

#### Pads

**Island Breeze Pad** — Lush tropical analog pad with gentle motion

`A=LushString; B=VocalFormantOo; morph=0.38; unison=4; detune=24.0; spread=80.0; fmRatio=1; FM=6.0; sub=20.0; texture=1; texLvl=16.0; filter=0; cutoffHz=3200.0; res=0.15; filterEnv=18.0; ampA=0.35; ampD=1.20; ampS=0.82; ampR=1.40; fltA=0.40; fltD=1.00; fltS=0.50; fltR=1.20; LFOHz=0.7; LFO=16.0; LFOtarget=1; chorus=48.0; delay=24.0; reverb=52.0; warmth=20.0; mono=false; glideMs=0.0`

**Midnight Breeze Swell** — Warm late-night Afro chord swell

`A=VocalFormantOo; B=WarmTriangle; morph=0.42; unison=4; detune=20.0; spread=75.0; fmRatio=0; FM=4.0; sub=24.0; texture=0; texLvl=12.0; filter=4; cutoffHz=2400.0; res=0.18; filterEnv=20.0; ampA=0.45; ampD=1.40; ampS=0.85; ampR=1.60; fltA=0.50; fltD=1.20; fltS=0.45; fltR=1.40; LFOHz=0.5; LFO=14.0; LFOtarget=2; chorus=42.0; delay=28.0; reverb=58.0; warmth=28.0; mono=false; glideMs=0.0`

**Golden Hour Wash** — Bright airy chord bed for hooks

`A=SuperSaw; B=VocalFormantAh; morph=0.35; unison=5; detune=26.0; spread=85.0; fmRatio=2; FM=8.0; sub=16.0; texture=1; texLvl=18.0; filter=0; cutoffHz=4100.0; res=0.12; filterEnv=22.0; ampA=0.28; ampD=1.10; ampS=0.80; ampR=1.30; fltA=0.30; fltD=0.90; fltS=0.55; fltR=1.10; LFOHz=0.8; LFO=12.0; LFOtarget=1; chorus=52.0; delay=26.0; reverb=54.0; warmth=18.0; mono=false; glideMs=0.0`

**Velvet Afro Cloud** — Smooth sub-warmed vocal cloud pad

`A=VocalFormantAh; B=LushString; morph=0.50; unison=4; detune=22.0; spread=78.0; fmRatio=1; FM=5.0; sub=26.0; texture=2; texLvl=10.0; filter=4; cutoffHz=2700.0; res=0.16; filterEnv=16.0; ampA=0.40; ampD=1.30; ampS=0.84; ampR=1.50; fltA=0.45; fltD=1.10; fltS=0.48; fltR=1.30; LFOHz=0.6; LFO=15.0; LFOtarget=0; chorus=46.0; delay=20.0; reverb=50.0; warmth=25.0; mono=false; glideMs=0.0`

#### Plucks

**Afro Wood Marimba** — Woody percussive marimba bounce

`A=WoodyMarimba; B=PureSine; morph=0.18; unison=1; detune=4.0; spread=30.0; fmRatio=2; FM=22.0; sub=14.0; texture=0; texLvl=6.0; filter=0; cutoffHz=3400.0; res=0.14; filterEnv=42.0; ampA=0.002; ampD=0.24; ampS=0.0; ampR=0.18; fltA=0.002; fltD=0.16; fltS=0.0; fltR=0.14; LFOHz=0.5; LFO=0.0; LFOtarget=0; chorus=12.0; delay=28.0; reverb=24.0; warmth=18.0; mono=false; glideMs=0.0`

**Kalimba Bounce Pluck** — Crisp thumb-pianoAfro groove pluck

`A=WoodyMarimba; B=GlassyBell; morph=0.32; unison=2; detune=8.0; spread=48.0; fmRatio=3; FM=26.0; sub=10.0; texture=3; texLvl=10.0; filter=0; cutoffHz=4800.0; res=0.12; filterEnv=38.0; ampA=0.002; ampD=0.28; ampS=0.0; ampR=0.22; fltA=0.002; fltD=0.18; fltS=0.0; fltR=0.16; LFOHz=1.2; LFO=4.0; LFOtarget=2; chorus=18.0; delay=32.0; reverb=28.0; warmth=14.0; mono=false; glideMs=0.0`

**Muted Guitar Synth** — Palm-muted Afro guitar groove

`A=WarmTriangle; B=AnalogSaw; morph=0.44; unison=2; detune=10.0; spread=40.0; fmRatio=1; FM=14.0; sub=18.0; texture=0; texLvl=8.0; filter=4; cutoffHz=2600.0; res=0.20; filterEnv=48.0; ampA=0.003; ampD=0.22; ampS=0.05; ampR=0.16; fltA=0.002; fltD=0.14; fltS=0.0; fltR=0.12; LFOHz=2.0; LFO=6.0; LFOtarget=0; chorus=22.0; delay=30.0; reverb=22.0; warmth=24.0; mono=false; glideMs=0.0`

**Tropical Mallet** — Bright steel-wood island mallet

`A=GlassyBell; B=WoodyMarimba; morph=0.52; unison=2; detune=12.0; spread=55.0; fmRatio=2; FM=24.0; sub=12.0; texture=3; texLvl=12.0; filter=0; cutoffHz=5200.0; res=0.10; filterEnv=36.0; ampA=0.002; ampD=0.32; ampS=0.04; ampR=0.26; fltA=0.002; fltD=0.20; fltS=0.0; fltR=0.18; LFOHz=1.0; LFO=5.0; LFOtarget=2; chorus=24.0; delay=34.0; reverb=30.0; warmth=15.0; mono=false; glideMs=0.0`

#### Leads

**Airy Flute Lead** — Breathy Afro flute solo with glide

`A=HollowFlute; B=PureSine; morph=0.20; unison=2; detune=6.0; spread=35.0; fmRatio=1; FM=8.0; sub=10.0; texture=1; texLvl=24.0; filter=0; cutoffHz=4200.0; res=0.12; filterEnv=16.0; ampA=0.035; ampD=0.30; ampS=0.85; ampR=0.28; fltA=0.020; fltD=0.25; fltS=0.70; fltR=0.25; LFOHz=4.8; LFO=16.0; LFOtarget=0; chorus=20.0; delay=26.0; reverb=38.0; warmth=18.0; mono=true; glideMs=55.0`

**Soft Whistle Glide** — Expressive monophonic whistle lead

`A=PureSine; B=HollowFlute; morph=0.35; unison=1; detune=0.0; spread=20.0; fmRatio=2; FM=6.0; sub=0.0; texture=1; texLvl=18.0; filter=0; cutoffHz=5500.0; res=0.08; filterEnv=10.0; ampA=0.025; ampD=0.25; ampS=0.90; ampR=0.22; fltA=0.020; fltD=0.20; fltS=0.80; fltR=0.20; LFOHz=5.2; LFO=18.0; LFOtarget=0; chorus=14.0; delay=30.0; reverb=40.0; warmth=14.0; mono=true; glideMs=75.0`

**Sweet Afro Vox Lead** — Formant vocal chop lead

`A=VocalFormantAh; B=VocalFormantOo; morph=0.40; unison=3; detune=14.0; spread=50.0; fmRatio=1; FM=10.0; sub=16.0; texture=1; texLvl=12.0; filter=0; cutoffHz=3800.0; res=0.18; filterEnv=20.0; ampA=0.018; ampD=0.35; ampS=0.82; ampR=0.30; fltA=0.015; fltD=0.30; fltS=0.65; fltR=0.25; LFOHz=4.5; LFO=14.0; LFOtarget=0; chorus=28.0; delay=28.0; reverb=36.0; warmth=20.0; mono=true; glideMs=60.0`

**Warm Sine Glide** — Round sub-kissed Afro sine lead

`A=PureSine; B=WarmTriangle; morph=0.25; unison=2; detune=8.0; spread=30.0; fmRatio=1; FM=10.0; sub=20.0; texture=0; texLvl=8.0; filter=4; cutoffHz=3000.0; res=0.10; filterEnv=18.0; ampA=0.012; ampD=0.30; ampS=0.88; ampR=0.25; fltA=0.012; fltD=0.25; fltS=0.70; fltR=0.22; LFOHz=4.2; LFO=12.0; LFOtarget=0; chorus=18.0; delay=22.0; reverb=32.0; warmth=26.0; mono=true; glideMs=85.0`

#### Strings

**Warm Highlife Strings** — Vintage West-African highlife string ensemble

`A=LushString; B=AnalogSaw; morph=0.25; unison=4; detune=22.0; spread=75.0; fmRatio=1; FM=4.0; sub=18.0; texture=0; texLvl=12.0; filter=4; cutoffHz=3600.0; res=0.12; filterEnv=14.0; ampA=0.18; ampD=0.80; ampS=0.86; ampR=0.75; fltA=0.20; fltD=0.70; fltS=0.65; fltR=0.70; LFOHz=3.2; LFO=10.0; LFOtarget=0; chorus=44.0; delay=16.0; reverb=44.0; warmth=26.0; mono=false; glideMs=0.0`

**Silky Afro Ensemble** — Smooth wide stereo string pad

`A=LushString; B=VocalFormantOo; morph=0.30; unison=5; detune=24.0; spread=85.0; fmRatio=1; FM=5.0; sub=14.0; texture=1; texLvl=10.0; filter=0; cutoffHz=4500.0; res=0.10; filterEnv=16.0; ampA=0.22; ampD=0.90; ampS=0.84; ampR=0.85; fltA=0.24; fltD=0.80; fltS=0.60; fltR=0.80; LFOHz=2.5; LFO=8.0; LFOtarget=2; chorus=48.0; delay=18.0; reverb=48.0; warmth=18.0; mono=false; glideMs=0.0`

**Soft Tape Violins** — Lo-fi tape saturated Afro strings

`A=LushString; B=WarmTriangle; morph=0.36; unison=4; detune=20.0; spread=70.0; fmRatio=0; FM=6.0; sub=16.0; texture=0; texLvl=16.0; filter=4; cutoffHz=2900.0; res=0.15; filterEnv=18.0; ampA=0.16; ampD=0.75; ampS=0.82; ampR=0.70; fltA=0.18; fltD=0.65; fltS=0.55; fltR=0.65; LFOHz=1.9; LFO=15.0; LFOtarget=0; chorus=38.0; delay=14.0; reverb=40.0; warmth=34.0; mono=false; glideMs=0.0`

**Breezy Chamber Pad** — Airy chamber strings for Afro R&B

`A=LushString; B=HollowFlute; morph=0.28; unison=4; detune=18.0; spread=78.0; fmRatio=1; FM=4.0; sub=12.0; texture=1; texLvl=14.0; filter=0; cutoffHz=4800.0; res=0.08; filterEnv=12.0; ampA=0.25; ampD=1.00; ampS=0.85; ampR=0.95; fltA=0.25; fltD=0.85; fltS=0.65; fltR=0.85; LFOHz=1.4; LFO=10.0; LFOtarget=1; chorus=40.0; delay=20.0; reverb=50.0; warmth=16.0; mono=false; glideMs=0.0`

### R&B

#### Keys

**Toronto Late Night Keys** — Dark moody underwater R&B electric keys

`A=ElectricTine; B=WarmSub; morph=0.35; unison=3; detune=14.0; spread=60.0; fmRatio=1; FM=12.0; sub=26.0; texture=0; texLvl=14.0; filter=4; cutoffHz=1850.0; res=0.16; filterEnv=24.0; ampA=0.008; ampD=0.75; ampS=0.55; ampR=0.60; fltA=0.008; fltD=0.50; fltS=0.25; fltR=0.45; LFOHz=1.2; LFO=12.0; LFOtarget=0; chorus=42.0; delay=24.0; reverb=48.0; warmth=30.0; mono=false; glideMs=0.0`

**Underwater Rhodes** — Low-passed dreamy neo-soul Rhodes

`A=ElectricTine; B=VocalFormantOo; morph=0.30; unison=3; detune=16.0; spread=65.0; fmRatio=2; FM=10.0; sub=22.0; texture=0; texLvl=12.0; filter=1; cutoffHz=1450.0; res=0.20; filterEnv=26.0; ampA=0.010; ampD=0.85; ampS=0.60; ampR=0.70; fltA=0.010; fltD=0.55; fltS=0.30; fltR=0.50; LFOHz=0.9; LFO=14.0; LFOtarget=1; chorus=46.0; delay=26.0; reverb=52.0; warmth=26.0; mono=false; glideMs=0.0`

**Velvet Bell Keys** — Smooth FM bell-tine R&B keys

`A=ElectricTine; B=GlassyBell; morph=0.38; unison=2; detune=10.0; spread=58.0; fmRatio=3; FM=18.0; sub=18.0; texture=3; texLvl=10.0; filter=0; cutoffHz=3600.0; res=0.12; filterEnv=28.0; ampA=0.004; ampD=0.80; ampS=0.45; ampR=0.55; fltA=0.004; fltD=0.45; fltS=0.22; fltR=0.40; LFOHz=1.6; LFO=8.0; LFOtarget=2; chorus=34.0; delay=22.0; reverb=42.0; warmth=20.0; mono=false; glideMs=0.0`

**Neo-Soul Tape EP** — Wobbly tape-saturated neo-soul keys

`A=ElectricTine; B=WarmTriangle; morph=0.26; unison=3; detune=18.0; spread=55.0; fmRatio=1; FM=14.0; sub=20.0; texture=0; texLvl=18.0; filter=4; cutoffHz=2400.0; res=0.14; filterEnv=30.0; ampA=0.006; ampD=0.70; ampS=0.52; ampR=0.50; fltA=0.006; fltD=0.45; fltS=0.25; fltR=0.40; LFOHz=1.8; LFO=18.0; LFOtarget=0; chorus=36.0; delay=18.0; reverb=34.0; warmth=38.0; mono=false; glideMs=0.0`

#### Pads

**6AM Underwater Pad** — Deep filtered 6AM chord wash

`A=VocalFormantOo; B=WarmSub; morph=0.45; unison=5; detune=24.0; spread=82.0; fmRatio=1; FM=6.0; sub=30.0; texture=0; texLvl=14.0; filter=1; cutoffHz=1300.0; res=0.22; filterEnv=18.0; ampA=0.42; ampD=1.50; ampS=0.86; ampR=1.80; fltA=0.45; fltD=1.20; fltS=0.40; fltR=1.50; LFOHz=0.4; LFO=16.0; LFOtarget=1; chorus=52.0; delay=30.0; reverb=64.0; warmth=28.0; mono=false; glideMs=0.0`

**Intimate Vocal Cloud** — Lush R&B choir formant cloud

`A=VocalFormantAh; B=VocalFormantOo; morph=0.48; unison=4; detune=22.0; spread=80.0; fmRatio=1; FM=4.0; sub=20.0; texture=1; texLvl=18.0; filter=0; cutoffHz=2600.0; res=0.14; filterEnv=14.0; ampA=0.38; ampD=1.30; ampS=0.85; ampR=1.60; fltA=0.40; fltD=1.10; fltS=0.50; fltR=1.40; LFOHz=0.6; LFO=12.0; LFOtarget=2; chorus=48.0; delay=24.0; reverb=60.0; warmth=20.0; mono=false; glideMs=0.0`

**Purple Haze Swell** — Detuned analog slow-attack R&B swell

`A=SuperSaw; B=LushString; morph=0.40; unison=5; detune=28.0; spread=88.0; fmRatio=0; FM=8.0; sub=24.0; texture=2; texLvl=12.0; filter=4; cutoffHz=2100.0; res=0.18; filterEnv=24.0; ampA=0.50; ampD=1.60; ampS=0.84; ampR=1.70; fltA=0.55; fltD=1.30; fltS=0.45; fltR=1.50; LFOHz=0.5; LFO=14.0; LFOtarget=1; chorus=55.0; delay=28.0; reverb=58.0; warmth=30.0; mono=false; glideMs=0.0`

**Warm Analog Blanket** — Cozy Juno-style warm chord bed

`A=AnalogSaw; B=PulseSquare; morph=0.35; unison=4; detune=20.0; spread=74.0; fmRatio=1; FM=4.0; sub=26.0; texture=0; texLvl=10.0; filter=4; cutoffHz=1950.0; res=0.16; filterEnv=20.0; ampA=0.30; ampD=1.20; ampS=0.88; ampR=1.40; fltA=0.35; fltD=1.00; fltS=0.50; fltR=1.20; LFOHz=0.7; LFO=10.0; LFOtarget=0; chorus=50.0; delay=18.0; reverb=48.0; warmth=32.0; mono=false; glideMs=0.0`

#### Plucks

**Glass Harp Pluck** — Delicate crystalline R&B arpeggio pluck

`A=GlassyBell; B=ElectricTine; morph=0.30; unison=2; detune=10.0; spread=60.0; fmRatio=2; FM=18.0; sub=10.0; texture=3; texLvl=12.0; filter=0; cutoffHz=4600.0; res=0.12; filterEnv=36.0; ampA=0.002; ampD=0.38; ampS=0.02; ampR=0.35; fltA=0.002; fltD=0.24; fltS=0.0; fltR=0.22; LFOHz=1.1; LFO=5.0; LFOtarget=2; chorus=26.0; delay=34.0; reverb=44.0; warmth=14.0; mono=false; glideMs=0.0`

**Silky Mute Pluck** — Warm muted chord stab for R&B bounce

`A=WarmTriangle; B=ElectricTine; morph=0.42; unison=3; detune=12.0; spread=52.0; fmRatio=1; FM=10.0; sub=20.0; texture=0; texLvl=8.0; filter=4; cutoffHz=2100.0; res=0.18; filterEnv=44.0; ampA=0.003; ampD=0.26; ampS=0.06; ampR=0.20; fltA=0.003; fltD=0.18; fltS=0.0; fltR=0.15; LFOHz=1.4; LFO=6.0; LFOtarget=0; chorus=28.0; delay=28.0; reverb=34.0; warmth=24.0; mono=false; glideMs=0.0`

**Dreamy Music Box** — Nostalgic high-register chime pluck

`A=GlassyBell; B=PureSine; morph=0.22; unison=2; detune=8.0; spread=55.0; fmRatio=4; FM=22.0; sub=6.0; texture=3; texLvl=10.0; filter=0; cutoffHz=5800.0; res=0.10; filterEnv=30.0; ampA=0.002; ampD=0.45; ampS=0.0; ampR=0.42; fltA=0.002; fltD=0.28; fltS=0.0; fltR=0.25; LFOHz=0.8; LFO=8.0; LFOtarget=2; chorus=24.0; delay=38.0; reverb=50.0; warmth=16.0; mono=false; glideMs=0.0`

**Soft Nylon Synth** — Intimate acoustic-style R&B pluck

`A=WoodyMarimba; B=WarmTriangle; morph=0.46; unison=2; detune=8.0; spread=42.0; fmRatio=1; FM=12.0; sub=16.0; texture=1; texLvl=8.0; filter=0; cutoffHz=3200.0; res=0.14; filterEnv=38.0; ampA=0.003; ampD=0.34; ampS=0.04; ampR=0.28; fltA=0.003; fltD=0.22; fltS=0.0; fltR=0.20; LFOHz=1.2; LFO=4.0; LFOtarget=0; chorus=20.0; delay=26.0; reverb=36.0; warmth=20.0; mono=false; glideMs=0.0`

#### Leads

**Creamy Moog Lead** — Thick singing mono R&B synth lead

`A=AnalogSaw; B=WarmSub; morph=0.28; unison=2; detune=10.0; spread=30.0; fmRatio=1; FM=8.0; sub=28.0; texture=0; texLvl=6.0; filter=4; cutoffHz=2400.0; res=0.24; filterEnv=30.0; ampA=0.015; ampD=0.35; ampS=0.88; ampR=0.28; fltA=0.015; fltD=0.30; fltS=0.60; fltR=0.25; LFOHz=4.6; LFO=14.0; LFOtarget=0; chorus=22.0; delay=24.0; reverb=36.0; warmth=32.0; mono=true; glideMs=90.0`

**Breathy Glide Lead** — Airy portamento top-line lead

`A=HollowFlute; B=VocalFormantOo; morph=0.36; unison=3; detune=12.0; spread=50.0; fmRatio=1; FM=6.0; sub=12.0; texture=1; texLvl=22.0; filter=0; cutoffHz=3600.0; res=0.14; filterEnv=18.0; ampA=0.030; ampD=0.35; ampS=0.85; ampR=0.32; fltA=0.025; fltD=0.30; fltS=0.70; fltR=0.28; LFOHz=4.4; LFO=15.0; LFOtarget=0; chorus=26.0; delay=30.0; reverb=44.0; warmth=18.0; mono=true; glideMs=80.0`

**Vintage Portamento** — Classic 70s/90s R&B gliding solo

`A=PulseSquare; B=WarmTriangle; morph=0.34; unison=2; detune=8.0; spread=35.0; fmRatio=1; FM=6.0; sub=22.0; texture=0; texLvl=8.0; filter=4; cutoffHz=2100.0; res=0.22; filterEnv=26.0; ampA=0.012; ampD=0.30; ampS=0.90; ampR=0.25; fltA=0.012; fltD=0.25; fltS=0.65; fltR=0.22; LFOHz=5.0; LFO=16.0; LFOtarget=0; chorus=24.0; delay=26.0; reverb=38.0; warmth=30.0; mono=true; glideMs=110.0`

**Silky Ribbon Lead** — Smooth expressive ribbon lead

`A=LushString; B=PureSine; morph=0.45; unison=3; detune=14.0; spread=55.0; fmRatio=2; FM=10.0; sub=18.0; texture=1; texLvl=10.0; filter=0; cutoffHz=3200.0; res=0.14; filterEnv=20.0; ampA=0.020; ampD=0.40; ampS=0.86; ampR=0.35; fltA=0.020; fltD=0.35; fltS=0.68; fltR=0.30; LFOHz=4.0; LFO=12.0; LFOtarget=0; chorus=30.0; delay=28.0; reverb=42.0; warmth=22.0; mono=true; glideMs=70.0`

#### Strings

**90s R&B Lush Strings** — Iconic wide 90s R&B string section

`A=LushString; B=SuperSaw; morph=0.32; unison=5; detune=26.0; spread=88.0; fmRatio=1; FM=4.0; sub=18.0; texture=0; texLvl=10.0; filter=0; cutoffHz=4200.0; res=0.12; filterEnv=16.0; ampA=0.24; ampD=1.00; ampS=0.88; ampR=0.95; fltA=0.26; fltD=0.85; fltS=0.65; fltR=0.85; LFOHz=2.8; LFO=10.0; LFOtarget=0; chorus=52.0; delay=20.0; reverb=52.0; warmth=24.0; mono=false; glideMs=0.0`

**Slow Tape Solina** — Classic ensemble string machine on tape

`A=LushString; B=DarkOrgan; morph=0.26; unison=4; detune=24.0; spread=76.0; fmRatio=1; FM=5.0; sub=14.0; texture=0; texLvl=16.0; filter=4; cutoffHz=3100.0; res=0.14; filterEnv=14.0; ampA=0.32; ampD=1.10; ampS=0.86; ampR=1.10; fltA=0.34; fltD=0.90; fltS=0.58; fltR=0.90; LFOHz=2.2; LFO=14.0; LFOtarget=0; chorus=56.0; delay=18.0; reverb=50.0; warmth=34.0; mono=false; glideMs=0.0`

**Midnight Cellos** — Dark low-register emotional strings

`A=LushString; B=WarmSub; morph=0.34; unison=4; detune=18.0; spread=68.0; fmRatio=0; FM=6.0; sub=30.0; texture=0; texLvl=12.0; filter=4; cutoffHz=1800.0; res=0.16; filterEnv=18.0; ampA=0.28; ampD=1.00; ampS=0.85; ampR=1.00; fltA=0.30; fltD=0.90; fltS=0.50; fltR=0.90; LFOHz=1.8; LFO=10.0; LFOtarget=0; chorus=40.0; delay=16.0; reverb=48.0; warmth=30.0; mono=false; glideMs=0.0`

**Warm Detuned Strings** — Rich detuned slow-swell R&B strings

`A=SuperSaw; B=VocalFormantOo; morph=0.28; unison=5; detune=28.0; spread=84.0; fmRatio=1; FM=4.0; sub=20.0; texture=1; texLvl=10.0; filter=0; cutoffHz=3500.0; res=0.12; filterEnv=16.0; ampA=0.26; ampD=1.05; ampS=0.86; ampR=1.00; fltA=0.28; fltD=0.85; fltS=0.60; fltR=0.85; LFOHz=2.4; LFO=12.0; LFOtarget=2; chorus=48.0; delay=22.0; reverb=54.0; warmth=22.0; mono=false; glideMs=0.0`

### Trap

#### Keys

**Dark Haunted Keys** — Eerie minor-key dark trap piano

`A=ElectricTine; B=MetallicFM; morph=0.28; unison=3; detune=20.0; spread=65.0; fmRatio=4; FM=24.0; sub=18.0; texture=0; texLvl=18.0; filter=4; cutoffHz=2200.0; res=0.18; filterEnv=32.0; ampA=0.004; ampD=0.85; ampS=0.42; ampR=0.65; fltA=0.004; fltD=0.50; fltS=0.20; fltR=0.45; LFOHz=1.2; LFO=16.0; LFOtarget=0; chorus=32.0; delay=32.0; reverb=54.0; warmth=32.0; mono=false; glideMs=0.0`

**Detuned Ghost Piano** — Unsettled lo-fi detuned trap keys

`A=ElectricTine; B=DarkOrgan; morph=0.36; unison=4; detune=26.0; spread=70.0; fmRatio=3; FM=20.0; sub=16.0; texture=0; texLvl=22.0; filter=1; cutoffHz=1900.0; res=0.20; filterEnv=28.0; ampA=0.005; ampD=0.90; ampS=0.40; ampR=0.70; fltA=0.005; fltD=0.55; fltS=0.22; fltR=0.50; LFOHz=1.6; LFO=22.0; LFOtarget=0; chorus=38.0; delay=30.0; reverb=58.0; warmth=36.0; mono=false; glideMs=0.0`

**Cold Glass Keys** — Icy metallic-tine trap melody keys

`A=GlassyBell; B=ElectricTine; morph=0.42; unison=3; detune=16.0; spread=72.0; fmRatio=5; FM=28.0; sub=10.0; texture=3; texLvl=16.0; filter=0; cutoffHz=5200.0; res=0.14; filterEnv=30.0; ampA=0.003; ampD=0.75; ampS=0.38; ampR=0.55; fltA=0.003; fltD=0.42; fltS=0.18; fltR=0.40; LFOHz=1.4; LFO=10.0; LFOtarget=2; chorus=28.0; delay=36.0; reverb=52.0; warmth=16.0; mono=false; glideMs=0.0`

**Lo-Fi Attic Keys** — Dusty vinyl-soaked dark attic keys

`A=DarkOrgan; B=ElectricTine; morph=0.52; unison=3; detune=22.0; spread=55.0; fmRatio=2; FM=16.0; sub=20.0; texture=0; texLvl=28.0; filter=4; cutoffHz=1700.0; res=0.16; filterEnv=26.0; ampA=0.006; ampD=0.70; ampS=0.46; ampR=0.50; fltA=0.006; fltD=0.45; fltS=0.22; fltR=0.40; LFOHz=1.1; LFO=20.0; LFOtarget=0; chorus=30.0; delay=26.0; reverb=46.0; warmth=40.0; mono=false; glideMs=0.0`

#### Pads

**Ominous Dark Pad** — Menacing low-filtered trap atmosphere

`A=GrittyReese; B=DarkOrgan; morph=0.40; unison=5; detune=28.0; spread=84.0; fmRatio=0; FM=12.0; sub=32.0; texture=2; texLvl=16.0; filter=1; cutoffHz=1200.0; res=0.26; filterEnv=22.0; ampA=0.45; ampD=1.60; ampS=0.85; ampR=1.80; fltA=0.50; fltD=1.30; fltS=0.35; fltR=1.50; LFOHz=0.4; LFO=18.0; LFOtarget=1; chorus=46.0; delay=28.0; reverb=62.0; warmth=34.0; mono=false; glideMs=0.0`

**Deep Space Choir** — Haunting wide trap vocal choir

`A=VocalFormantOo; B=VocalFormantAh; morph=0.42; unison=5; detune=24.0; spread=88.0; fmRatio=1; FM=6.0; sub=22.0; texture=1; texLvl=18.0; filter=0; cutoffHz=2400.0; res=0.16; filterEnv=18.0; ampA=0.40; ampD=1.40; ampS=0.86; ampR=1.70; fltA=0.45; fltD=1.20; fltS=0.45; fltR=1.40; LFOHz=0.5; LFO=14.0; LFOtarget=2; chorus=50.0; delay=32.0; reverb=68.0; warmth=20.0; mono=false; glideMs=0.0`

**Frozen Mist Swell** — Cold crystalline ambient trap swell

`A=GlassyBell; B=LushString; morph=0.58; unison=4; detune=22.0; spread=86.0; fmRatio=3; FM=14.0; sub=14.0; texture=3; texLvl=18.0; filter=0; cutoffHz=3800.0; res=0.14; filterEnv=20.0; ampA=0.48; ampD=1.50; ampS=0.82; ampR=1.80; fltA=0.50; fltD=1.20; fltS=0.48; fltR=1.50; LFOHz=0.6; LFO=12.0; LFOtarget=1; chorus=44.0; delay=34.0; reverb=66.0; warmth=14.0; mono=false; glideMs=0.0`

**Shadow Drone Pad** — Dark metallic drone bed

`A=MetallicFM; B=WarmSub; morph=0.35; unison=4; detune=26.0; spread=78.0; fmRatio=4; FM=18.0; sub=34.0; texture=2; texLvl=18.0; filter=4; cutoffHz=1500.0; res=0.24; filterEnv=20.0; ampA=0.50; ampD=1.70; ampS=0.88; ampR=1.90; fltA=0.55; fltD=1.40; fltS=0.38; fltR=1.60; LFOHz=0.3; LFO=16.0; LFOtarget=1; chorus=40.0; delay=24.0; reverb=60.0; warmth=32.0; mono=false; glideMs=0.0`

#### Plucks

**Dark Trap Bell** — Classic Metro-style dark FM trap bell

`A=GlassyBell; B=MetallicFM; morph=0.36; unison=2; detune=14.0; spread=58.0; fmRatio=4; FM=34.0; sub=12.0; texture=3; texLvl=12.0; filter=0; cutoffHz=4400.0; res=0.16; filterEnv=40.0; ampA=0.002; ampD=0.55; ampS=0.0; ampR=0.48; fltA=0.002; fltD=0.30; fltS=0.0; fltR=0.28; LFOHz=1.0; LFO=6.0; LFOtarget=0; chorus=22.0; delay=36.0; reverb=50.0; warmth=22.0; mono=false; glideMs=0.0`

**Eerie Plucked Harp** — Dark cinematic trap harp arpeggio

`A=WoodyMarimba; B=GlassyBell; morph=0.48; unison=3; detune=14.0; spread=62.0; fmRatio=3; FM=22.0; sub=14.0; texture=0; texLvl=10.0; filter=4; cutoffHz=3200.0; res=0.18; filterEnv=44.0; ampA=0.002; ampD=0.42; ampS=0.02; ampR=0.38; fltA=0.002; fltD=0.26; fltS=0.0; fltR=0.24; LFOHz=1.2; LFO=8.0; LFOtarget=2; chorus=26.0; delay=34.0; reverb=46.0; warmth=24.0; mono=false; glideMs=0.0`

**Ice Crystal Pluck** — Sharp freezing high-end trap pluck

`A=GlassyBell; B=PulseSquare; morph=0.28; unison=3; detune=16.0; spread=68.0; fmRatio=5; FM=32.0; sub=8.0; texture=3; texLvl=16.0; filter=0; cutoffHz=6200.0; res=0.14; filterEnv=36.0; ampA=0.002; ampD=0.38; ampS=0.0; ampR=0.35; fltA=0.002; fltD=0.22; fltS=0.0; fltR=0.20; LFOHz=1.4; LFO=5.0; LFOtarget=2; chorus=24.0; delay=38.0; reverb=48.0; warmth=14.0; mono=false; glideMs=0.0`

**Sinister Koto Synth** — Sharp Asian-inspired dark trap koto

`A=MetallicFM; B=WoodyMarimba; morph=0.44; unison=2; detune=10.0; spread=48.0; fmRatio=3; FM=28.0; sub=14.0; texture=2; texLvl=10.0; filter=4; cutoffHz=3800.0; res=0.22; filterEnv=48.0; ampA=0.002; ampD=0.32; ampS=0.0; ampR=0.26; fltA=0.002; fltD=0.20; fltS=0.0; fltR=0.18; LFOHz=1.8; LFO=6.0; LFOtarget=0; chorus=18.0; delay=32.0; reverb=40.0; warmth=26.0; mono=false; glideMs=0.0`

#### Leads

**Piercing Trap Glide** — Cutting mono saw-FM trap glide lead

`A=SuperSaw; B=MetallicFM; morph=0.30; unison=3; detune=18.0; spread=55.0; fmRatio=2; FM=18.0; sub=22.0; texture=2; texLvl=8.0; filter=4; cutoffHz=4800.0; res=0.24; filterEnv=32.0; ampA=0.008; ampD=0.30; ampS=0.88; ampR=0.24; fltA=0.008; fltD=0.25; fltS=0.70; fltR=0.22; LFOHz=5.0; LFO=12.0; LFOtarget=0; chorus=24.0; delay=28.0; reverb=38.0; warmth=32.0; mono=true; glideMs=85.0`

**Rage Detuned Lead** — Huge wide hyper-trap super-saw lead

`A=SuperSaw; B=GrittyReese; morph=0.38; unison=5; detune=34.0; spread=90.0; fmRatio=2; FM=14.0; sub=26.0; texture=2; texLvl=10.0; filter=0; cutoffHz=6500.0; res=0.18; filterEnv=28.0; ampA=0.005; ampD=0.35; ampS=0.90; ampR=0.28; fltA=0.005; fltD=0.30; fltS=0.75; fltR=0.25; LFOHz=3.5; LFO=10.0; LFOtarget=1; chorus=36.0; delay=24.0; reverb=36.0; warmth=38.0; mono=false; glideMs=0.0`

**Dark Whistle Lead** — Eerie sliding minor trap whistle

`A=HollowFlute; B=PureSine; morph=0.25; unison=2; detune=10.0; spread=40.0; fmRatio=2; FM=10.0; sub=8.0; texture=1; texLvl=20.0; filter=0; cutoffHz=4200.0; res=0.14; filterEnv=16.0; ampA=0.022; ampD=0.30; ampS=0.88; ampR=0.26; fltA=0.018; fltD=0.25; fltS=0.75; fltR=0.24; LFOHz=4.8; LFO=18.0; LFOtarget=0; chorus=20.0; delay=34.0; reverb=48.0; warmth=20.0; mono=true; glideMs=95.0`

**Buzzing Acid Lead** — Resonant distorted trap acid synth

`A=PulseSquare; B=GrittyReese; morph=0.45; unison=2; detune=12.0; spread=42.0; fmRatio=1; FM=16.0; sub=24.0; texture=2; texLvl=8.0; filter=4; cutoffHz=2100.0; res=0.56; filterEnv=55.0; ampA=0.004; ampD=0.28; ampS=0.78; ampR=0.20; fltA=0.004; fltD=0.22; fltS=0.45; fltR=0.18; LFOHz=6.0; LFO=14.0; LFOtarget=1; chorus=16.0; delay=26.0; reverb=32.0; warmth=42.0; mono=true; glideMs=65.0`

#### Strings

**Cinematic Trap Strings** — Epic dark orchestral trap strings

`A=LushString; B=GrittyReese; morph=0.25; unison=5; detune=24.0; spread=86.0; fmRatio=1; FM=6.0; sub=28.0; texture=2; texLvl=10.0; filter=4; cutoffHz=3400.0; res=0.16; filterEnv=20.0; ampA=0.18; ampD=0.90; ampS=0.86; ampR=0.85; fltA=0.20; fltD=0.80; fltS=0.60; fltR=0.80; LFOHz=2.2; LFO=10.0; LFOtarget=0; chorus=46.0; delay=22.0; reverb=56.0; warmth=28.0; mono=false; glideMs=0.0`

**Dark Tension Violins** — Tense minor-key thriller strings

`A=LushString; B=MetallicFM; morph=0.20; unison=4; detune=22.0; spread=78.0; fmRatio=3; FM=10.0; sub=18.0; texture=1; texLvl=12.0; filter=1; cutoffHz=2900.0; res=0.22; filterEnv=24.0; ampA=0.14; ampD=0.80; ampS=0.82; ampR=0.75; fltA=0.16; fltD=0.70; fltS=0.55; fltR=0.70; LFOHz=3.0; LFO=14.0; LFOtarget=0; chorus=38.0; delay=24.0; reverb=52.0; warmth=26.0; mono=false; glideMs=0.0`

**Gothic Choir Strings** — Dark cathedral choir + string hybrid

`A=VocalFormantOo; B=LushString; morph=0.46; unison=5; detune=26.0; spread=88.0; fmRatio=1; FM=8.0; sub=24.0; texture=1; texLvl=14.0; filter=0; cutoffHz=2600.0; res=0.14; filterEnv=16.0; ampA=0.28; ampD=1.10; ampS=0.88; ampR=1.10; fltA=0.30; fltD=0.95; fltS=0.58; fltR=0.95; LFOHz=1.8; LFO=12.0; LFOtarget=2; chorus=50.0; delay=26.0; reverb=64.0; warmth=24.0; mono=false; glideMs=0.0`

**Cold Staccato Strings** — Punchy short cinematic trap staccato

`A=LushString; B=AnalogSaw; morph=0.35; unison=4; detune=20.0; spread=76.0; fmRatio=1; FM=8.0; sub=22.0; texture=2; texLvl=8.0; filter=4; cutoffHz=4100.0; res=0.18; filterEnv=42.0; ampA=0.005; ampD=0.28; ampS=0.15; ampR=0.22; fltA=0.004; fltD=0.20; fltS=0.10; fltR=0.18; LFOHz=1.0; LFO=4.0; LFOtarget=0; chorus=28.0; delay=24.0; reverb=44.0; warmth=26.0; mono=false; glideMs=0.0`

## AngelBass implementation

AngelBass is a monophonic bass instrument with four synthesis flavors: 808, Log Drum, Sub/Moog, and Reese. The 808 path uses a sine/warm-sub wavetable with a pitch-drop transient; Log Drum uses a woody wavetable and a short FM knock; Sub/Moog morphs warm sub toward analog saw and uses a warm ladder filter; Reese uses a detuned stereo unison stack and a 120 Hz mono-safe low-frequency crossover. The shared controls shape punch, decay, drive, tone, glide, and sub boost; octave sub is optional. Preset values are authored in the preset table below.

### AngelBass value key

- `flavor`: 0=808, 1=Log Drum, 2=Sub/Moog, 3=Reese. `punch`, `drive`, `width`, and `subBoost` use 0–100-style scales; `decayMs` and `glideMs` are milliseconds; `toneHz` is Hz; `subOctave` is on/off.
- Some controls are flavor-specific in the DSP: width shapes the Reese stereo stack, while punch has its strongest character-specific role in 808/log-drum transients. Glide is heard during pitch transitions/legato, not as a static single-note timbre setting.

### 808

**Spinzy Punch 808** — Classic hard-hitting trap 808 with crisp pitch punch

`flavor=0; punch=68.0; decayMs=1100.0; drive=34.0; toneHz=2200.0; width=0.0; glideMs=28.0; subBoost=45.0; subOctave=false`

**Zay Clean 808** — Clean round sine-sub 808 that sits in any mix

`flavor=0; punch=42.0; decayMs=950.0; drive=14.0; toneHz=1600.0; width=0.0; glideMs=20.0; subBoost=55.0; subOctave=false`

**Distorted Rage 808** — Aggressive saturated rage 808 with upper grit

`flavor=0; punch=78.0; decayMs=1350.0; drive=78.0; toneHz=4800.0; width=12.0; glideMs=35.0; subBoost=50.0; subOctave=false`

**Long Glide Sub 808** — Long sustaining 808 tailored for FL-style slides

`flavor=0; punch=48.0; decayMs=2600.0; drive=28.0; toneHz=1900.0; width=0.0; glideMs=95.0; subBoost=60.0; subOctave=false`

**Warm Tape 808** — Analog tape-warmed 808 with smooth harmonic tail

`flavor=0; punch=38.0; decayMs=1400.0; drive=42.0; toneHz=1400.0; width=0.0; glideMs=32.0; subBoost=52.0; subOctave=false`

**Short Bouncy 808** — Tight punchy 808 for fast bouncy hi-hat grooves

`flavor=0; punch=74.0; decayMs=420.0; drive=30.0; toneHz=2400.0; width=0.0; glideMs=18.0; subBoost=42.0; subOctave=false`

**Dark Saturated 808** — Heavy dark tube-driven 808

`flavor=0; punch=62.0; decayMs=1600.0; drive=66.0; toneHz=2800.0; width=8.0; glideMs=40.0; subBoost=58.0; subOctave=false`

**Soft R&B 808** — Gentle pillowy 808 for late-night R&B

`flavor=0; punch=24.0; decayMs=1250.0; drive=16.0; toneHz=1100.0; width=0.0; glideMs=45.0; subBoost=62.0; subOctave=false`

### Log Drum

**Classic Amapiano Log** — Authentic Amapiano woody FM knock + sub tail

`flavor=1; punch=65.0; decayMs=520.0; drive=26.0; toneHz=2400.0; width=0.0; glideMs=18.0; subBoost=55.0; subOctave=false`

**Deep Woody Log Drum** — Deep hollow percussive log drum

`flavor=1; punch=58.0; decayMs=640.0; drive=20.0; toneHz=1800.0; width=0.0; glideMs=15.0; subBoost=65.0; subOctave=false`

**Bouncy Lagos Log** — Snappy Afrobeats bounce log drum

`flavor=1; punch=76.0; decayMs=440.0; drive=32.0; toneHz=2800.0; width=6.0; glideMs=22.0; subBoost=50.0; subOctave=false`

**Punchy Afro Knock** — Hard transient knock with tight sub

`flavor=1; punch=86.0; decayMs=380.0; drive=38.0; toneHz=3200.0; width=0.0; glideMs=12.0; subBoost=48.0; subOctave=false`

**Soft Muted Log** — Warm muted log drum for laid-back grooves

`flavor=1; punch=40.0; decayMs=480.0; drive=14.0; toneHz=1300.0; width=0.0; glideMs=25.0; subBoost=58.0; subOctave=false`

**Heavy Club Log** — Club-ready saturated log drum with extra sub

`flavor=1; punch=72.0; decayMs=680.0; drive=48.0; toneHz=2600.0; width=10.0; glideMs=20.0; subBoost=70.0; subOctave=true`

### Sub / Moog

**Toronto Warm Moog** — Creamy ladder-filtered R&B Moog bass

`flavor=2; punch=34.0; decayMs=1800.0; drive=24.0; toneHz=820.0; width=10.0; glideMs=55.0; subBoost=60.0; subOctave=true`

**Silky R&B Sub** — Smooth warm analog sub foundation

`flavor=2; punch=20.0; decayMs=2200.0; drive=14.0; toneHz=620.0; width=0.0; glideMs=65.0; subBoost=68.0; subOctave=false`

**Afro Round Sub** — Round melodic Afro bassline sub

`flavor=2; punch=28.0; decayMs=1400.0; drive=18.0; toneHz=740.0; width=0.0; glideMs=40.0; subBoost=64.0; subOctave=false`

**Creamy Glide Bass** — Expressive legato gliding analog bass

`flavor=2; punch=40.0; decayMs=1900.0; drive=28.0; toneHz=980.0; width=14.0; glideMs=115.0; subBoost=56.0; subOctave=true`

**Deep Sine Foundation** — Ultra-clean deep sub weight

`flavor=2; punch=12.0; decayMs=2400.0; drive=8.0; toneHz=480.0; width=0.0; glideMs=35.0; subBoost=75.0; subOctave=false`

### Reese

**Dark Trap Reese** — Wide detuned trap Reese with mono-safe sub

`flavor=3; punch=25.0; decayMs=2400.0; drive=46.0; toneHz=1600.0; width=72.0; glideMs=65.0; subBoost=60.0; subOctave=true`

**Wide Midnight Reese** — Lush wide R&B Reese for intros & hooks

`flavor=3; punch=18.0; decayMs=2600.0; drive=28.0; toneHz=1100.0; width=84.0; glideMs=80.0; subBoost=58.0; subOctave=true`

**Filtered R&B Reese** — Dark low-passed Reese with warm movement

`flavor=3; punch=20.0; decayMs=2500.0; drive=22.0; toneHz=760.0; width=66.0; glideMs=70.0; subBoost=64.0; subOctave=false`

**Gritty Saw Reese** — Aggressive distorted saw-stack Reese

`flavor=3; punch=35.0; decayMs=2200.0; drive=68.0; toneHz=2600.0; width=78.0; glideMs=55.0; subBoost=55.0; subOctave=true`

**Underwater Reese** — Submerged moody Reese with tight mono bottom

`flavor=3; punch=15.0; decayMs=2800.0; drive=20.0; toneHz=580.0; width=74.0; glideMs=90.0; subBoost=66.0; subOctave=false`

## Source files

- [AngelSynth preset definitions](../src/audio/native/devices/AngelSynthPresets.cpp)
- [AngelSynth DSP](../src/audio/native/devices/AngelSynthDevice.cpp)
- [AngelBass preset definitions](../src/audio/native/devices/AngelBassPresets.cpp)
- [AngelBass DSP](../src/audio/native/devices/AngelBassDevice.cpp)


