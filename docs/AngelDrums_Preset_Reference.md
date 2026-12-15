# AngelDrums Preset Reference

This document covers the 64 individual AngelDrums factory sounds and the 8 Drum Rack kit presets currently defined in the source. Preset order follows the source/browser bank. Numeric values are the authored values before JUCE range conversion.

## AngelDrums implementation

AngelDrums is a procedural, MIDI-playable drum synthesizer. A preset selects one of eight model-specific synthesis paths and supplies tune, decay, punch, tone, grit, and gain. The core supports up to four simultaneous voices, pitch offset from incoming MIDI notes, velocity response, voice stealing, choking, and a deterministic noise source. The models combine oscillators, noise, envelopes, filtering, and saturation in different ways: kick uses a swept sine body and click; snare combines a pitched shell with filtered noise wires and a crack; clap uses filtered noise and staggered slap bursts; hats use inharmonic metallic partials plus noise and high-pass/band-pass shaping; rim/percussion combines a pitched wood tone, FM, and a noise knock; shaker is filtered noise with a short attack; tom/conga combines a swept two-partial body and a transient slap. Grit adds nonlinear saturation and gain sets output level.

### Parameter key

- `Tune`: semitone offset (−24 to +24). In the Drum Rack, each pad MIDI note also shifts pitch relative to C3 / MIDI 60.
- `Decay`: milliseconds; controls the model envelope/tail, with some model-specific caps or minimums.
- `Punch`, `Tone`, `Grit`: 0–100 style controls. Punch affects pitch/transient energy, tone adjusts the tonal/noise balance or brightness, and grit controls saturation.
- `Gain`: dB. The individual factory sounds set explicit per-preset gain values; all entries are shown.

## Individual factory presets

### Kick

| # | Preset | Style | Tune (st) | Decay (ms) | Punch | Tone | Grit | Gain (dB) |
|---:|---|---|---:|---:|---:|---:|---:|---:|
| 1 | Punchy Trap Kick | Trap | 0.0 | 260.0 | 82.0 | 52.0 | 26.0 | 0.5 |
| 2 | Deep 808 Thump | 808/909 | -3.0 | 440.0 | 65.0 | 32.0 | 18.0 | 0.5 |
| 3 | Afro Bounce Kick | Afrobeats | 2.0 | 210.0 | 74.0 | 58.0 | 20.0 | 0.0 |
| 4 | Amapiano Soft Kick | Amapiano | 1.0 | 240.0 | 58.0 | 44.0 | 14.0 | 0.0 |
| 5 | R&B Pillow Kick | R&B | -2.0 | 300.0 | 46.0 | 28.0 | 12.0 | 0.0 |
| 6 | Lo-Fi Dusty Kick | Lo-Fi | -1.5 | 280.0 | 52.0 | 24.0 | 38.0 | 0.0 |
| 7 | 909 Club Kick | 808/909 | 1.5 | 290.0 | 88.0 | 64.0 | 30.0 | 0.5 |
| 8 | Hard Rage Kick | Trap | 0.5 | 230.0 | 92.0 | 70.0 | 62.0 | -1.0 |

### Snare

| # | Preset | Style | Tune (st) | Decay (ms) | Punch | Tone | Grit | Gain (dB) |
|---:|---|---|---:|---:|---:|---:|---:|---:|
| 9 | Crisp Trap Snare | Trap | 2.0 | 210.0 | 78.0 | 68.0 | 24.0 | 0.0 |
| 10 | 808 Analog Snare | 808/909 | 0.0 | 190.0 | 65.0 | 58.0 | 16.0 | 0.0 |
| 11 | 909 Punch Snare | 808/909 | 1.0 | 240.0 | 80.0 | 62.0 | 28.0 | 0.0 |
| 12 | R&B Tight Snare | R&B | -2.0 | 165.0 | 58.0 | 44.0 | 18.0 | 0.0 |
| 13 | Afro Pop Snare | Afrobeats | 3.0 | 175.0 | 72.0 | 60.0 | 20.0 | 0.0 |
| 14 | Lo-Fi Tape Snare | Lo-Fi | -3.5 | 220.0 | 48.0 | 30.0 | 42.0 | 0.0 |
| 15 | Amapiano Rim-Snare | Amapiano | 4.0 | 150.0 | 76.0 | 54.0 | 22.0 | 0.0 |
| 16 | Dark Industrial Snare | Trap | -4.0 | 280.0 | 82.0 | 64.0 | 55.0 | -0.5 |

### Clap

| # | Preset | Style | Tune (st) | Decay (ms) | Punch | Tone | Grit | Gain (dB) |
|---:|---|---|---:|---:|---:|---:|---:|---:|
| 17 | Metro Trap Clap | Trap | 0.0 | 260.0 | 76.0 | 62.0 | 22.0 | 0.0 |
| 18 | 808 Classic Clap | 808/909 | 0.0 | 220.0 | 68.0 | 58.0 | 14.0 | 0.0 |
| 19 | 909 Wide Clap | 808/909 | 1.0 | 290.0 | 72.0 | 68.0 | 24.0 | 0.0 |
| 20 | R&B Finger Clap | R&B | 3.0 | 180.0 | 84.0 | 52.0 | 12.0 | 0.0 |
| 21 | Afro Crowd Clap | Afrobeats | -1.0 | 310.0 | 55.0 | 60.0 | 20.0 | 0.0 |
| 22 | Amapiano Crisp Clap | Amapiano | 2.0 | 210.0 | 80.0 | 66.0 | 16.0 | 0.0 |
| 23 | Lo-Fi Vinyl Clap | Lo-Fi | -2.5 | 240.0 | 52.0 | 34.0 | 40.0 | 0.0 |
| 24 | Sharp Drill Clap | Trap | 2.5 | 195.0 | 88.0 | 74.0 | 34.0 | 0.0 |

### ClosedHat

| # | Preset | Style | Tune (st) | Decay (ms) | Punch | Tone | Grit | Gain (dB) |
|---:|---|---|---:|---:|---:|---:|---:|---:|
| 25 | Trap Crisp Hat | Trap | 2.0 | 65.0 | 75.0 | 72.0 | 12.0 | -2.0 |
| 26 | 808 Metallic CH | 808/909 | 0.0 | 55.0 | 65.0 | 64.0 | 8.0 | -2.0 |
| 27 | 909 Tight CH | 808/909 | 1.5 | 75.0 | 78.0 | 76.0 | 14.0 | -2.0 |
| 28 | Afro Pocket Hat | Afrobeats | 0.5 | 60.0 | 68.0 | 58.0 | 10.0 | -2.0 |
| 29 | Amapiano Tick Hat | Amapiano | 3.5 | 48.0 | 80.0 | 68.0 | 12.0 | -2.0 |
| 30 | R&B Silky Hat | R&B | -1.5 | 85.0 | 52.0 | 46.0 | 8.0 | -2.5 |
| 31 | Lo-Fi Dusty Hat | Lo-Fi | -3.0 | 90.0 | 48.0 | 34.0 | 28.0 | -2.5 |
| 32 | Dark Drill Hat | Trap | 4.0 | 52.0 | 85.0 | 80.0 | 18.0 | -2.0 |

### OpenHat

| # | Preset | Style | Tune (st) | Decay (ms) | Punch | Tone | Grit | Gain (dB) |
|---:|---|---|---:|---:|---:|---:|---:|---:|
| 33 | Trap Open Sizzle | Trap | 1.0 | 420.0 | 70.0 | 70.0 | 14.0 | -2.0 |
| 34 | 808 Classic OH | 808/909 | 0.0 | 480.0 | 64.0 | 64.0 | 10.0 | -2.0 |
| 35 | 909 Club OH | 808/909 | 1.5 | 540.0 | 74.0 | 74.0 | 16.0 | -2.0 |
| 36 | Afro Splash Hat | Afrobeats | 0.5 | 360.0 | 68.0 | 60.0 | 12.0 | -2.0 |
| 37 | Amapiano Airy OH | Amapiano | 2.5 | 390.0 | 72.0 | 66.0 | 10.0 | -2.0 |
| 38 | R&B Warm OH | R&B | -1.5 | 460.0 | 52.0 | 48.0 | 10.0 | -2.5 |
| 39 | Lo-Fi Tape OH | Lo-Fi | -3.0 | 440.0 | 46.0 | 36.0 | 26.0 | -2.5 |
| 40 | Minimal Crisp OH | 808/909 | 3.0 | 320.0 | 76.0 | 76.0 | 12.0 | -2.0 |

### RimPerc

| # | Preset | Style | Tune (st) | Decay (ms) | Punch | Tone | Grit | Gain (dB) |
|---:|---|---|---:|---:|---:|---:|---:|---:|
| 41 | Lagos Wood Rim | Afrobeats | 0.0 | 110.0 | 78.0 | 55.0 | 14.0 | 0.0 |
| 42 | Amapiano Clave | Amapiano | 4.0 | 95.0 | 84.0 | 62.0 | 10.0 | 0.0 |
| 43 | 808 Rimshot | 808/909 | 2.0 | 85.0 | 82.0 | 66.0 | 18.0 | 0.0 |
| 44 | R&B Soft Wood | R&B | -2.0 | 125.0 | 58.0 | 42.0 | 12.0 | 0.0 |
| 45 | Trap Hollow Perc | Trap | 3.0 | 130.0 | 74.0 | 68.0 | 24.0 | 0.0 |
| 46 | Lo-Fi Crackle Rim | Lo-Fi | -3.0 | 115.0 | 54.0 | 34.0 | 36.0 | 0.0 |
| 47 | Afro Talking Block | Afrobeats | 5.0 | 140.0 | 76.0 | 58.0 | 16.0 | 0.0 |
| 48 | 909 Sharp Rim | 808/909 | 3.5 | 90.0 | 88.0 | 72.0 | 22.0 | 0.0 |

### Shaker

| # | Preset | Style | Tune (st) | Decay (ms) | Punch | Tone | Grit | Gain (dB) |
|---:|---|---|---:|---:|---:|---:|---:|---:|
| 49 | Afro Groove Shaker | Afrobeats | 0.0 | 130.0 | 62.0 | 64.0 | 8.0 | -2.0 |
| 50 | Amapiano Cabasa | Amapiano | 2.0 | 115.0 | 76.0 | 72.0 | 12.0 | -2.0 |
| 51 | R&B Silk Shaker | R&B | -2.0 | 145.0 | 48.0 | 48.0 | 6.0 | -2.5 |
| 52 | Trap Tight Shaker | Trap | 3.0 | 95.0 | 82.0 | 76.0 | 14.0 | -2.0 |
| 53 | Lo-Fi Brush Shaker | Lo-Fi | -3.0 | 160.0 | 40.0 | 36.0 | 22.0 | -2.5 |
| 54 | 808 Maraca | 808/909 | 1.0 | 105.0 | 74.0 | 68.0 | 10.0 | -2.0 |
| 55 | Island Shekere | Afrobeats | -1.0 | 175.0 | 55.0 | 58.0 | 12.0 | -2.0 |
| 56 | Minimal Tick Shaker | 808/909 | 4.0 | 80.0 | 86.0 | 78.0 | 10.0 | -2.0 |

### TomConga

| # | Preset | Style | Tune (st) | Decay (ms) | Punch | Tone | Grit | Gain (dB) |
|---:|---|---|---:|---:|---:|---:|---:|---:|
| 57 | Afro Warm Conga | Afrobeats | 3.0 | 240.0 | 70.0 | 52.0 | 14.0 | 0.0 |
| 58 | Amapiano Bongo | Amapiano | 7.0 | 180.0 | 78.0 | 60.0 | 12.0 | 0.0 |
| 59 | 808 Low Tom | 808/909 | -4.0 | 320.0 | 66.0 | 44.0 | 16.0 | 0.0 |
| 60 | 909 Punch Tom | 808/909 | 0.0 | 280.0 | 82.0 | 58.0 | 22.0 | 0.0 |
| 61 | R&B Mellow Tom | R&B | -2.0 | 260.0 | 52.0 | 38.0 | 12.0 | 0.0 |
| 62 | Trap Sub Tom | Trap | -6.0 | 340.0 | 74.0 | 46.0 | 28.0 | 0.0 |
| 63 | Lo-Fi Tape Conga | Lo-Fi | 1.0 | 220.0 | 56.0 | 34.0 | 34.0 | 0.0 |
| 64 | High Afro Bongo | Afrobeats | 9.0 | 160.0 | 76.0 | 64.0 | 14.0 | 0.0 |

## Drum Rack kits

Each kit is an 8-pad map. The preset referenced by each pad is copied into that pad, so its synthesis model and six sound parameters come from the individual preset bank above. MIDI notes and choke groups are fixed by the shared kit builder: Kick 36, Snare 37, Clap 38, Closed Hat 39, Open Hat 40, Rim/Perc 41, Shaker 42, Tom/Conga 43; closed and open hats share choke group 1, all other pads use group 0. Colors are presentation metadata.

### Trap Dark Kit (Trap)

| Pad | MIDI | Choke | Individual preset |
|---|---:|---:|---|
| Kick | 36 | 0 | Punchy Trap Kick |
| Snare | 37 | 0 | Crisp Trap Snare |
| Clap | 38 | 0 | Metro Trap Clap |
| Closed Hat | 39 | 1 | Trap Crisp Hat |
| Open Hat | 40 | 1 | Trap Open Sizzle |
| Rim / Perc | 41 | 0 | Trap Hollow Perc |
| Shaker | 42 | 0 | Trap Tight Shaker |
| Tom / Conga | 43 | 0 | Trap Sub Tom |

### Afrobeats Groove Kit (Afrobeats)

| Pad | MIDI | Choke | Individual preset |
|---|---:|---:|---|
| Kick | 36 | 0 | Afro Bounce Kick |
| Snare | 37 | 0 | Afro Pop Snare |
| Clap | 38 | 0 | Afro Crowd Clap |
| Closed Hat | 39 | 1 | Afro Pocket Hat |
| Open Hat | 40 | 1 | Afro Splash Hat |
| Rim / Perc | 41 | 0 | Lagos Wood Rim |
| Shaker | 42 | 0 | Afro Groove Shaker |
| Tom / Conga | 43 | 0 | Afro Warm Conga |

### Amapiano Bounce Kit (Amapiano)

| Pad | MIDI | Choke | Individual preset |
|---|---:|---:|---|
| Kick | 36 | 0 | Amapiano Soft Kick |
| Snare | 37 | 0 | Amapiano Rim-Snare |
| Clap | 38 | 0 | Amapiano Crisp Clap |
| Closed Hat | 39 | 1 | Amapiano Tick Hat |
| Open Hat | 40 | 1 | Amapiano Airy OH |
| Rim / Perc | 41 | 0 | Amapiano Clave |
| Shaker | 42 | 0 | Amapiano Cabasa |
| Tom / Conga | 43 | 0 | Amapiano Bongo |

### R&B Silk Kit (R&B)

| Pad | MIDI | Choke | Individual preset |
|---|---:|---:|---|
| Kick | 36 | 0 | R&B Pillow Kick |
| Snare | 37 | 0 | R&B Tight Snare |
| Clap | 38 | 0 | R&B Finger Clap |
| Closed Hat | 39 | 1 | R&B Silky Hat |
| Open Hat | 40 | 1 | R&B Warm OH |
| Rim / Perc | 41 | 0 | R&B Soft Wood |
| Shaker | 42 | 0 | R&B Silk Shaker |
| Tom / Conga | 43 | 0 | R&B Mellow Tom |

### Lo-Fi Dusty Kit (Lo-Fi)

| Pad | MIDI | Choke | Individual preset |
|---|---:|---:|---|
| Kick | 36 | 0 | Lo-Fi Dusty Kick |
| Snare | 37 | 0 | Lo-Fi Tape Snare |
| Clap | 38 | 0 | Lo-Fi Vinyl Clap |
| Closed Hat | 39 | 1 | Lo-Fi Dusty Hat |
| Open Hat | 40 | 1 | Lo-Fi Tape OH |
| Rim / Perc | 41 | 0 | Lo-Fi Crackle Rim |
| Shaker | 42 | 0 | Lo-Fi Brush Shaker |
| Tom / Conga | 43 | 0 | Lo-Fi Tape Conga |

### Classic 808 Kit (808/909)

| Pad | MIDI | Choke | Individual preset |
|---|---:|---:|---|
| Kick | 36 | 0 | Deep 808 Thump |
| Snare | 37 | 0 | 808 Analog Snare |
| Clap | 38 | 0 | 808 Classic Clap |
| Closed Hat | 39 | 1 | 808 Metallic CH |
| Open Hat | 40 | 1 | 808 Classic OH |
| Rim / Perc | 41 | 0 | 808 Rimshot |
| Shaker | 42 | 0 | 808 Maraca |
| Tom / Conga | 43 | 0 | 808 Low Tom |

### Classic 909 Kit (808/909)

| Pad | MIDI | Choke | Individual preset |
|---|---:|---:|---|
| Kick | 36 | 0 | 909 Club Kick |
| Snare | 37 | 0 | 909 Punch Snare |
| Clap | 38 | 0 | 909 Wide Clap |
| Closed Hat | 39 | 1 | 909 Tight CH |
| Open Hat | 40 | 1 | 909 Club OH |
| Rim / Perc | 41 | 0 | 909 Sharp Rim |
| Shaker | 42 | 0 | Minimal Tick Shaker |
| Tom / Conga | 43 | 0 | 909 Punch Tom |

### Minimal Club Perc Kit (808/909)

| Pad | MIDI | Choke | Individual preset |
|---|---:|---:|---|
| Kick | 36 | 0 | 909 Club Kick |
| Snare | 37 | 0 | Dark Industrial Snare |
| Clap | 38 | 0 | Sharp Drill Clap |
| Closed Hat | 39 | 1 | Dark Drill Hat |
| Open Hat | 40 | 1 | Minimal Crisp OH |
| Rim / Perc | 41 | 0 | Afro Talking Block |
| Shaker | 42 | 0 | Island Shekere |
| Tom / Conga | 43 | 0 | High Afro Bongo |

## Source files

- [Individual presets and Drum Rack kit mappings](../src/audio/native/drums/DrumSynthPresets.cpp)
- [Drum synthesis models and parameter definitions](../src/audio/native/drums/DrumSynthCore.h)
- [Drum synthesis implementation](../src/audio/native/drums/DrumSynthCore.cpp)
- [AngelDrums instrument wrapper](../src/audio/native/devices/AngelDrumsDevice.cpp)
