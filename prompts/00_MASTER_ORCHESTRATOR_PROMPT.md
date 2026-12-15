# MASTER ORCHESTRATOR PROMPT — BUILD ANGELDAW (C++20 + JUCE + CMAKE)

You are acting as Lead Principal Audio Software Architect and Orchestrator. Your mission is to design, scaffold, implement, compile, and verify **AngelDaw**, a cross-platform (Windows 10/11 first, Ubuntu Linux ready) Digital Audio Workstation built in **C++20 + JUCE + CMake**, engineered specifically for hip-hop/rap/trap beatmaking, sample manipulation, MIDI programming, vocal tracking, and fast keyboard-driven mixing.

Before writing code, inspect the attached `docs/AngelDaw_Workflow_Spec_v0.9.md` and `reference_images/` (`01` through `04`, especially `03_concept_distinct_angeldaw_design_language.png` and `04_ui_views_bible_all_layouts.png`) to align visual design, layout configurations, and every workflow requirement.

---

## 0. ORCHESTRATION RULES & EXECUTION DISCIPLINE
1. **Decompose into Sub-Agents / Workstreams:** Break execution into clean, verifiable workstreams with explicit interfaces before coding:
   * **WS1: Build System & Cross-Platform Core (`CMakeLists.txt`, JUCE FetchContent, Platform Abstraction)**
   * **WS2: Lock-Free Real-Time Audio Engine, Graph Routing, & Built-in Utility DSP**
   * **WS3: Time-Stretching, Pitch-Shifting, Auto-Warping, & Key/Scale Engine**
   * **WS4: Project State Model, Undo/Redo Command Bus, & Relative-Path Serialization**
   * **WS5: Custom LookAndFeel & Utilitarian Dark UI Shell (Arrangement + Docked Stackable Bottom Panels)**
   * **WS6: FL-Style Piano Roll & Audio Clip Editor (Markers, Instance vs. Source Scope)**
   * **WS7: Inline Third-Party VST3/CLAP Hosting + Pop-Out Window Manager + Mixer View**
   * **WS8: Keyboard Shortcut Engine, Settings Modal, & End-to-End Integration Tests**
2. **Real-Time Audio Safety (Non-Negotiable):**
   * ZERO heap allocations (`new`, `malloc`, `std::vector` resizing), ZERO mutex locks, ZERO file/UI I/O on the audio callback thread (`processBlock`).
   * Communicate between UI/Command threads and the Audio thread exclusively via lock-free SPSC ring buffers, atomic parameters (`std::atomic`), and immutable double-buffered audio graph snapshots.
3. **Cross-Platform Parity (Windows <-> Ubuntu):**
   * Every file path must use `juce::File` / `std::filesystem::path` with relative paths inside project bundles.
   * Isolate OS-specific window handles (`HWND` on Windows, X11/Linux native view handles on Ubuntu) inside a dedicated `PluginEditorHostContainer` abstraction.
   * No Windows-only headers (`<windows.h>`) in shared engine or UI code.
4. **No Placeholder Stubs:** Every panel, shortcut, DSP block, routing path, and serialization routine must be genuinely implemented, wired up, and compilable.

---

## 1. REPOSITORY & DIRECTORY STRUCTURE

Create the following clean repository layout:

```text
AngelDaw/
├── CMakeLists.txt
├── cmake/
│   └── Dependencies.cmake          # JUCE (via FetchContent), Signalsmith Stretch / RubberBand, nlohmann_json
├── docs/
│   └── AngelDaw_Workflow_Spec_v0.9.md
├── reference_images/               # Visual bible references
├── src/
│   ├── main.cpp
│   ├── app/
│   │   ├── AngelDawApplication.h/.cpp
│   │   ├── MainWindow.h/.cpp
│   │   └── CommandManager.h/.cpp   # Editable keymap + transport Space/Double-Space logic
│   ├── model/
│   │   ├── ProjectModel.h/.cpp     # BPM, TimeSig, Project Key/Scale, Tracks, Returns, Master
│   │   ├── TrackModel.h/.cpp       # Audio, MIDI, Group (nested), Return, Master; scaleAwareness flag
│   │   ├── ClipModel.h/.cpp        # AudioClip & MidiClip; instance vs shared source; warp markers
│   │   ├── ScaleEngine.h/.cpp      # Musical keys, scales, pitch-interval solver, key detection
│   │   └── ProjectSerializer.h/.cpp# Self-contained folder + relative paths + keymap.json
│   ├── audio/
│   │   ├── AudioEngine.h/.cpp      # AudioDeviceManager wrapper (WASAPI/ASIO & PipeWire/JACK/ALSA)
│   │   ├── AudioGraphBuilder.h/.cpp# Compiles nested groups, sends/returns, and FX chains into lock-free graph
│   │   ├── TransportEngine.h/.cpp  # Sample-accurate playhead, loop brace, lastPlayStartSample
│   │   ├── RecorderEngine.h/.cpp   # Lock-free ring-buffer WAV recording + MIDI overdub merger
│   │   ├── WarpEngine.h/.cpp       # Beats, Repitch, Complex time-stretch & pitch-shift processor
│   │   ├── PluginHostManager.h/.cpp# VST3 + CLAP scanning, loading, state save/restore
│   │   └── dsp/
│   │       └── UtilityProcessor.h/.cpp # Built-in end-of-chain Gain, Width, Mono-Below-Hz, Phase, Pan
│   └── ui/
│       ├── theme/
│       │   └── AngelDawLookAndFeel.h/.cpp # Utilitarian dark slate palette, recessed panels, minimal chrome
│       ├── topbar/
│       │   └── TransportBar.h/.cpp # Logo, BPM, TimeSig, Key/Scale selector, Snap, Transport, CPU meter
│       ├── arrangement/
│       │   ├── ArrangementView.h/.cpp     # Timeline ruler, playhead, loop bar, multi-clip Shift/Ctrl selection
│       │   ├── TrackHeaderComponent.h/.cpp# Left-aligned track controls, nested group indent, right-click menu
│       │   └── ClipComponent.h/.cpp       # Waveform/MIDI preview, clip colors, drag/trim/split
│       ├── bottom/
│       │   ├── BottomDockContainer.h/.cpp # Top-to-bottom horizontal row stacker + splitter resizers
│       │   ├── FxChainPanel.h/.cpp        # Horizontal device rack + inline plugin UIs + pinned Utility on right
│       │   ├── InlinePluginSlot.h/.cpp    # Native child-window host for VST3/CLAP UI + Pop-Out toggle
│       │   ├── UtilityDeviceView.h/.cpp   # Built-in Utility UI (Gain, Width, Mono Below Hz, Phase, Pan)
│       │   ├── MixerPanel.h/.cpp          # Channel strips, group/return/master faders, sends, metering
│       │   ├── PianoRollPanel.h/.cpp      # FL-style note draw/delete/resize, velocity lane, 3 scale modes
│       │   └── AudioClipEditorPanel.h/.cpp# Waveform, auto/manual warp markers, Beats/Repitch/Complex, scope toggle
│       └── dialogs/
│           ├── KeyChangeModal.h/.cpp      # Prompt on project key change: shift scale-aware clips or keep?
│           └── SettingsModal.h/.cpp       # Audio device setup, plugin folders, full keyboard shortcut editor
└── tests/
    ├── TestScaleAndKeyShift.cpp
    ├── TestRoutingAndGroups.cpp
    ├── TestTransportAndShortcuts.cpp
    └── TestSerialization.cpp
```

---

## 2. DETAILED FUNCTIONAL & ARCHITECTURAL SPECIFICATIONS

### A. Visual Design & Layout Bible (`03` & `04` Reference Images)
* **Theme & Palette:** Deep charcoal/slate background (`#191C20` main canvas, `#20242A` panels, `#282D35` headers/cards, `#343A44` hairline borders), crisp off-white text (`#E6E9EF`), muted complementary track/clip colors (sage green, dusty amber, slate teal, muted violet, terracotta), and warm amber/teal active status indicators.
* **Minimal Clutter Rule:** Do NOT crowd track headers or toolbars with extra icons. Secondary track/clip operations (toggle track scale awareness, create/ungroup group, bounce/consolidate, color picker, delete) belong in clean **right-click context menus**.
* **Arrangement-Only Main View:**
  * Track headers sit cleanly on the **left** side of the Arrangement (matching `03_concept_distinct_angeldaw_design_language.png`), showing fold/group hierarchy, track name, `M` (Mute), `S` (Solo), Record Arm LED, and compact I/O/routing selectors when expanded.
  * Support **nested track groups** (groups inside groups) and **Return tracks (`A Reverb`, `B Delay`, etc.) + `Master`** pinned cleanly at the bottom of the track list.
* **Docked Bottom Panel System (Top-to-Bottom Horizontal Rows):**
  * Lives directly beneath the Arrangement View with draggable horizontal splitters.
  * Panels stack vertically as **top-to-bottom horizontal rows** in consistent order when active:
    1. **Clip Editor Slot (Mutually Exclusive):** Either `PianoRollPanel` (for MIDI) OR `AudioClipEditorPanel` (for Audio). Never both simultaneously.
    2. **Mixer Slot:** `MixerPanel` (collapsible horizontal row, or expandable to Full-Screen Mixer + FX Chain mode).
    3. **FX Chain Slot:** `FxChainPanel` (horizontal scrollable rack of devices for the currently selected Track, Group, Return, or Master, always ending with `UtilityDeviceView` pinned on the far right).
  * When all bottom panels are toggled off, the bottom dock collapses to `0px` height so the Arrangement uses 100% of the workspace.
  * Every bottom panel header has a **Pop-Out** button to detach into a floating `juce::DocumentWindow` and re-dock when closed.

### B. Keyboard Shortcuts & Transport (`CommandManager`)
* **Editable Keymap:** Every action is registered with `juce::ApplicationCommandManager` and configurable in `SettingsModal`, saved to `keymap.json`.
* **Default Bindings:**
  * `Space` (single press): Toggle Play / Pause.
  * `Space` (double press within 300 ms): Stop/pause if playing and jump playhead back to `lastPlayStartSample` (the exact timeline position where playback was most recently initiated).
  * `Shift + Tab`:
    * If selected track/clip is **Audio**: toggles `AudioClipEditorPanel` ON/OFF (and hides `PianoRollPanel`).
    * If selected track/clip is **MIDI**: toggles `PianoRollPanel` ON/OFF (and hides `AudioClipEditorPanel`).
  * `Tab`: Toggles `MixerPanel` ON/OFF.
  * `Ctrl + Tab`: Toggles `FxChainPanel` ON/OFF.
  * `Ctrl + G`: Group selected tracks into a nested Group Track.
  * `Ctrl + D`: Duplicate selected clips/notes.
  * `Ctrl + E` / `B`: Split clip at playhead/cursor.
  * `Ctrl + Z` / `Ctrl + Shift + Z`: Undo / Redo.
* **Multi-Clip Selection:**
  * Clicking a clip selects it and updates the bottom editor context.
  * `Ctrl + Click` toggles individual clips in the selection set.
  * `Shift + Click` selects a contiguous range of clips.
  * When multiple clips are selected, edits made in the Clip Editor (pitch, warp mode, scale adherence, gain) batch-apply identically to all selected clips.

### C. Audio Engine, Routing Graph, & Built-In Utility DSP
* **Routing Topology:**
  * Audio/MIDI Tracks -> Parent Group Bus (supports arbitrary nesting depth: Child -> SubGroup -> ParentGroup -> Master) -> Master Bus.
  * Post-fader (and optional pre-fader) Send taps on every Track and Group -> Return Tracks (`A`, `B`, ...) -> Master Bus.
  * Each Track, Group, Return, and Master owns an ordered `DeviceChain` of hosted VST3/CLAP plugins followed unconditionally by a built-in `UtilityProcessor`.
* **Built-In `UtilityProcessor` (End of Every FX Chain):**
  * **Gain:** Smoothly interpolated gain (`-inf dB` to `+35 dB`, default `0.0 dB`).
  * **Width:** Mid/Side stereo width (`0%` mono to `200%` wide, default `100%`).
  * **Mono Below Hz:** Crossover low-pass filter (`20 Hz` to `500 Hz`, default `120 Hz`) with `Bass Mono` toggle that sums frequencies below the cutoff to mono while keeping highs stereo (essential for 808s and trap low-end).
  * **Phase Invert (`ØL` / `ØR`):** Independent left/right polarity inversion buttons.
  * **Pan:** Equal-power stereo panner (`-1.0 L` to `+1.0 R`).

### D. Warping, Pitch, & Project Key/Scale Intelligence
* **Auto-Warping on Import:**
  * Dragging/dropping WAV/AIFF/FLAC/MP3 audio onto the Arrangement analyzes BPM/transients and automatically warps the clip to match the project BPM.
  * **Three Warp Modes (`WarpEngine`):**
    1. `Beats`: Transient-preserving rhythmic slicing/windowing (best for drum loops & percussive chops).
    2. `Repitch`: Resampling speed locked to tempo ratio (vinyl/tape pitch-shift effect).
    3. `Complex`: Phase-vocoder / spectral-preserving time-stretch + independent pitch shift (best for melodies, vocals, and samples).
* **Auto & Manual Warp/Slice Markers:**
  * On import, auto-detect transient/beat markers (`WarpMarker` structs mapping sample position -> beat position).
  * In `AudioClipEditorPanel`, users can double-click to add manual warp/slice markers, drag markers to tighten groove, or right-click/delete markers.
* **Project Key & Scale Adherence:**
  * Project header displays active **Project Key & Scale** (e.g., `C Minor - Natural`, `F# Minor`, `D Dorian`, etc.).
  * **Default Behavior:** Newly added Audio and MIDI clips have `scaleAdherenceEnabled = true` by default.
  * **Key Detection & Override:** Audio clips run lightweight chroma/pitch-class estimation on import to infer `detectedKey`; users can manually override `clipSourceKey` in `AudioClipEditorPanel` if auto-detection misses.
  * **Auto-Transpose to Project Key:** When `scaleAdherenceEnabled` is true, AngelDaw computes the shortest semitone delta from `clipSourceKey` to `projectKey` and applies that pitch shift non-destructively (or maps MIDI notes into the project scale).
  * **Per-Clip & Per-Track Controls:**
    * `AudioClipEditorPanel` / `PianoRollPanel` includes a toggle for **Scale Adherence (On/Off)**, manual **Clip Key** selector, and **Edit Scope** toggle (`This Clip Instance Only` vs. `All Clips Using Source`).
    * Right-clicking any Track header provides **"Scale Awareness: On / Off (All Clips on Track)"** so drum/808/percussion tracks can be excluded in one click.
  * **Global Project Key Change Prompt:**
    * When the user changes the global Project Key in the top bar, display `KeyChangeModal` asking: *"Shift all scale-aware audio and MIDI clips to match [New Key]?"* (`Yes, Transpose Scale-Aware Clips` / `No, Change Key Reference Only`).

### E. FL Studio-Style Piano Roll (`PianoRollPanel`)
* **Interactions:**
  * **Left-Click / Drag:** Paint/draw note snapped to active grid division (`1/1` down to `1/64` + triplets); dragging horizontally sets note duration.
  * **Right-Click / Right-Drag:** Delete note(s) immediately.
  * **Hover Right Edge + Drag:** Resize note length.
  * **Ctrl + Drag:** Marquee box-select notes.
  * **Shift + Up/Down** or **Ctrl + Up/Down:** Transpose selected notes by semitone or octave.
  * **Bottom Velocity Lane:** Interactive vertical velocity bars synced beneath the note grid.
* **Three Scale View Modes (Toolbar Selector in Piano Roll):**
  1. `All Keys`: Full chromatic piano keys on the left.
  2. `Highlight Scale`: Full chromatic piano keys with in-scale rows subtly illuminated.
  3. `Scale-Only Keys`: Folded vertical keyboard hiding out-of-scale rows so only project scale notes are shown and playable.

### F. Inline Third-Party Plugin Hosting (`InlinePluginSlot`)
* Scan VST3 (and CLAP via C API wrapper / JUCE module) paths configured in Settings.
* Inside `FxChainPanel`, each plugin slot renders:
  * Header bar: Bypass LED, Plugin Name, **Pop-Out Window (`↗`)** button, Remove (`×`) button.
  * Body: Embedded native `AudioProcessorEditor` component sized to the plugin's editor bounds (with horizontal scroll in `FxChainPanel` so multiple inline plugin UIs sit side-by-side cleanly).
  * Clicking **Pop-Out** detaches the `AudioProcessorEditor` into a floating window and shows a compact placeholder card in the rack until closed/re-docked.

### G. Recording & MIDI Overdub
* **Audio Recording:** Armed audio tracks stream input buffers via lock-free FIFO to a background writer thread creating 24-bit WAV files in `./recordings/`, appearing live as an audio clip on the timeline.
* **MIDI Overdub:** When MIDI Overdub mode is active on an armed MIDI track, incoming `MidiMessage` events during playback/recording are quantized (optional) and merged directly into the existing `MidiClip` at the current playhead beat without erasing existing notes.

---

## 3. VERIFICATION & ACCEPTANCE CRITERIA

Before concluding, execute and verify all of the following:
1. **Clean CMake Configure & Build:** Verify `cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build` succeeds cleanly with zero errors and no OS-locked code outside platform abstractions.
2. **Automated Unit & Integration Tests (`ctest`):**
   * `TestScaleAndKeyShift`: Verify shortest-interval transposition, track-level scale awareness bulk toggle, per-clip override, and instance vs. shared-source scope isolation.
   * `TestRoutingAndGroups`: Verify nested group summing (`Track -> SubGroup -> Group -> Master`), post-fader Send/Return routing, and `UtilityProcessor` Gain / Width / Bass-Mono DSP accuracy.
   * `TestTransportAndShortcuts`: Verify single-press `Space` play/pause, double-press `Space` return-to-last-start-position, and mutually exclusive `Shift+Tab` panel toggling.
   * `TestSerialization`: Verify saving a project folder with relative `./samples/` and `./recordings/` paths, reloading it, and verifying intact state.
3. **Final Report:** Output a concise architectural summary, exact build commands for Windows (MSVC/Ninja) and Ubuntu (`apt` dependencies + GCC/Clang CMake commands), and any remaining manual hardware test steps (ASIO/PipeWire interface checks).
