# AngelDaw AgentBridge API (`127.0.0.1:47891`)

`AgentBridge` is a built-in localhost-only HTTP+JSON server that starts automatically when AngelDaw launches (`src/app/AgentBridge.h` / `src/app/AgentBridge.cpp`). It enables **Antigravity agents** and external AI tools to inspect the live session and assist with songwriting, sound design, arrangement, and mixing in real time.

All project mutations are marshaled safely onto the JUCE message thread and immediately rebuild the audio graph and refresh the UI.

## Endpoints

### 1. Inspect Live Project State
```bash
curl -s http://127.0.0.1:47891/api/state | jq
```
Returns `projectName`, `bpm`, `key`, `playing`, `playheadBeat`, and all `tracks` (with IDs, names, volume, pan, mute/solo, instrument, clip counts, and FX slots).

### 2. List All Native Instruments & FX
```bash
curl -s http://127.0.0.1:47891/api/devices | jq
```
Returns all 25 registered native devices (`angeldaw.angel_synth`, `angeldaw.angel_bass`, `angeldaw.angel_drums`, `angeldaw.multi_reverb`, `angeldaw.transient_shaper`, `angeldaw.stereo_imager`, `angeldaw.tape_color`, etc.).

### 3. Control Transport & Tempo
```bash
curl -s -X POST http://127.0.0.1:47891/api/transport \
  -H 'Content-Type: application/json' \
  -d '{"action":"play","bpm":140,"loopEnabled":true,"loopStartBeat":0,"loopLengthBeats":16}'
```

### 4. Add a Track
```bash
curl -s -X POST http://127.0.0.1:47891/api/track \
  -H 'Content-Type: application/json' \
  -d '{"type":"midi","name":"2077 Dystopia Pad","colorHex":"#4FB3B8","volumeDb":-3.0}'
```

### 5. Load a Native Instrument or FX on a Track
```bash
curl -s -X POST http://127.0.0.1:47891/api/device \
  -H 'Content-Type: application/json' \
  -d '{"trackId":"<trackId>","deviceId":"angeldaw.angel_synth"}'
```

### 6. Write a MIDI Clip (Chords, Melodies, 808s, Drums)
```bash
curl -s -X POST http://127.0.0.1:47891/api/midi \
  -H 'Content-Type: application/json' \
  -d '{
    "trackId":"<trackId>",
    "name":"Dark Minor Chords",
    "startBeat":0,
    "lengthBeats":8,
    "notes":[
      {"pitch":48,"startBeat":0,"lengthBeats":4,"velocity":0.85},
      {"pitch":51,"startBeat":0,"lengthBeats":4,"velocity":0.80},
      {"pitch":55,"startBeat":0,"lengthBeats":4,"velocity":0.80}
    ]
  }'
```

### 7. List & Load Factory FX Racks (`GET /api/racks`, `POST /api/rack`)
```bash
curl -s http://127.0.0.1:47891/api/racks | jq
curl -s -X POST http://127.0.0.1:47891/api/rack \
  -H 'Content-Type: application/json' \
  -d '{"trackId":"<trackId>","rackName":"Astroworld Space Vocal"}'
```

### 8. Collect All & Save Project Bundle (`POST /api/save`)
```bash
curl -s -X POST http://127.0.0.1:47891/api/save \
  -H 'Content-Type: application/json' \
  -d '{"folder":"/home/mello/Songs/MyTrack.angeldaw","collectAll":true}'
```
