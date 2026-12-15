# AngelDaw — Functional & Workflow Specification (v0.9)

## 1. Product Vision & Target Context
* **Working Name:** AngelDaw
* **Target Platforms (Two-Phase Rollout):**
  * **Phase 1 (Initial Build):** Windows 10/11 (primary development and early beatmaking/tracking).
  * **Phase 2 (Migration & Long-Term Home):** Ubuntu Linux (seamless source-level continuation after OS switch).
* **Primary Genres & Use Cases:** Hip hop, rap, and trap production—combining sample-based beatmaking (chopping, pitch/tempo manipulation), MIDI beat/melody programming, vocal tracking, sound design, mixing, and basic mastering/export prep.
* **Design Philosophy:** Utilitarian, performant, and intuitive dark UI with complementary colors, Arrangement-first speed, keyboard-driven ergonomics, and clean right-click context menus instead of visual button clutter.

---

## 2. Cross-Platform & Build Architecture (Windows -> Ubuntu)
* **Selected Stack:** **C++20 + JUCE** built via **CMake**, chosen for rapid AI-assisted development, clean modular architecture, deterministic real-time audio performance, and cross-platform Windows/Ubuntu parity.
* **Clean Modular Boundaries:** Strict separation between:
  1. Real-time Audio & DSP Engine (lock-free audio thread)
  2. Project, Track, Clip, Routing & Keymap State Model (undo/redo command pattern)
  3. UI / View Layer & Platform Hosting Bridges
* **Audio Backend Abstraction:**
  * **Windows:** WASAPI / ASIO for low-latency playback and vocal monitoring.
  * **Ubuntu:** PipeWire / JACK / ALSA behind JUCE's `AudioDeviceManager` abstraction.
* **Plugin Standard Strategy (Cross-OS Ready):**
  * Support **VST3** and **CLAP** plugin hosting (both have native Windows and Linux builds).
  * Abstract native child-window embedding inside the bottom FX panel (`HWND` on Windows; X11/native view handles on Linux) so inline third-party plugin UIs render cleanly across both OSes, with an optional pop-out window toggle per plugin.
* **Self-Contained, Relative-Path Project Format:**
  * Store projects as human-readable JSON manifests (`project.angeldaw.json`) inside a self-contained project folder with **relative paths** to bundled audio/samples (`./samples/`, `./recordings/`) so projects created on Windows open seamlessly on Ubuntu.
* **Git-First Dev Setup:**
  * Keep source code, CMake `FetchContent` / submodule dependencies, and user keymaps in Git for a clean `git clone` transition to Ubuntu.

---

## 3. Core Workspace & UI Architecture
* **Visual Design Language:**
  * Utilitarian dark slate/charcoal theme with muted, complementary track/clip colors and crisp typography.
  * Minimal chrome: hide secondary/auxiliary actions inside right-click context menus rather than cluttering toolbars with excess buttons.
  * Distinct AngelDaw identity (left-aligned track headers/controls, clean recessed panels, subtle status LEDs, modular rack borders).
* **Arrangement-Only Timeline:**
  * Single primary linear timeline view (Ableton Arrangement View style).
  * **Explicitly Excluded:** Session View, clip-launching matrices, and scene-launching grids.
* **Docked Bottom Panel System (No Floating Windows by Default):**
  * All secondary editors and tools live inside a resizable, hideable bottom panel below the Arrangement view.
  * **Supported Bottom Panels:**
    * Track / Group / Return Device & FX Chain (always terminated on the far right by the built-in **Utility** device)
    * Mixer (channel strips with faders, pan, mute/solo, routing, sends, metering)
    * Piano Roll (MIDI Clip Editor)
    * Audio Clip Editor (Warp, Pitch, Tempo, Key/Scale, Markers)
  * **Top-to-Bottom Horizontal Stacking & Pop-Out Flexibility:**
    * Stacked panels arrange as **top-to-bottom horizontal rows** inside the bottom area (e.g., Piano Roll / Audio Clip Editor on top, Mixer in middle, FX Chain on bottom) so multiple tools can be viewed simultaneously.
    * Can also toggle **Full-Screen Mixer + FX Chain** view for dedicated mixing passes.
    * When all bottom panels are toggled off, the bottom workspace collapses completely so the Arrangement fills the screen.
    * Any docked panel—or individual third-party plugin UI—can be optionally popped out into a separate window when needed.
  * **Mutually Exclusive Clip Editors:**
    * The **Audio Clip Editor** and **Piano Roll** are mutually exclusive (opening one replaces the other in the editor slot).
* **Default Panel Toggle Shortcuts (All Editable in Settings):**
  * `Shift + Tab`: Toggles the **Audio Clip Editor** on/off when an audio track/clip is selected, or toggles the **Piano Roll** on/off when a MIDI track/clip is selected (mutually exclusive).
  * `Tab`: Toggles the **Mixer** on/off.
  * `Ctrl + Tab`: Toggles the **Device / FX Chain** on/off.

---

## 4. Transport & Global Keyboard Control
* **Keyboard-First Operation:** All primary editing, navigation, transport, track, and panel actions are controllable via keyboard shortcuts.
* **Customizable Keymap in Settings:** Every keyboard shortcut is editable through a dedicated Settings menu and persisted to a portable JSON keymap file (`keymap.json`).
* **Transport Controls:**
  * `Space` (Single Press): Toggle Play / Pause.
  * `Space` (Double Press within threshold, e.g. 300ms): Return playhead to the exact position where playback last started.

---

## 5. Recording, Overdubs, Warping, & Key/Scale Management
* **Audio Recording (v1 Scope):**
  * Direct audio recording onto armed tracks for vocal tracking and live audio capture (no audio take lanes/comping required in v1).
* **MIDI Recording & Overdub Mode:**
  * **MIDI Overdub Mode:** Recording from a MIDI controller appends/merges newly played notes into the active MIDI clip (preserving existing notes) rather than overwriting or forcing separate clips.
* **Low-Latency Audio & Monitoring:**
  * Low-latency input monitoring for armed vocal/audio tracks over active beats on both Windows (ASIO/WASAPI) and Ubuntu (PipeWire/JACK).
* **Clip Scope, Multi-Clip Batch Editing, & Markers:**
  * **Edit Scope Toggle (Instance vs. Shared Source):** Inside the clip editor, users can toggle whether edits apply **only to the selected clip instance** or **to all clips referencing that sample/MIDI** across the arrangement.
  * **Multi-Clip Selection & Batch Editing:** Users can select multiple clips using `Shift` (range) and `Ctrl` (toggle) in the arrangement and apply edits identically across all selected clips in one move.
  * **Auto & Manual Slice/Warp Markers:** Audio clips support automatic transient/warp/slice marker detection plus adding, dragging, and deleting manual markers inside the Audio Clip Editor.
* **Automatic Sample Warping:**
  * Imported or dropped audio samples automatically warp to match the project BPM.
  * **Warp Modes (Ableton-style):**
    * `Beats` (transient/rhythmic preservation)
    * `Repitch` (pitch coupled to tempo/playback speed)
    * `Complex` (polyphonic/melodic material preservation)
* **Project Key & Scale Adherence:**
  * **Default Scale Adherence:** Audio and MIDI clips dragged into the arrangement follow the active project key/scale by default.
  * **Per-Clip Scale Toggle & Manual Key Override:** Inside the clip editor, users can toggle scale adherence **on/off per clip** and **manually set/override the clip's source key** if auto-detection is inaccurate.
  * **Track-Level Bulk Toggle:** Right-clicking a track lets users toggle scale awareness **on/off for all clips on that track** at once (ideal for quickly marking drum and percussion tracks to ignore scale).
  * **Global Project Key Changes:** Changing the project key presents an explicit confirmation prompt/command to automatically shift scale-aware audio samples and MIDI clips to match the new key, while leaving clips/tracks with scale awareness turned off untouched.

---

## 6. MIDI & FL-Style Piano Roll
* **FL Studio-Style Note Editing Controls:**
  * Left-click to draw/paint notes at current snap division; drag right edge to resize; drag body to move.
  * Right-click (or right-click drag) to delete notes immediately.
  * Integrated bottom velocity lane with per-note velocity stalks.
  * Keyboard shortcuts for octave/semitone nudging, duplicate (`Ctrl+D`), select all, and grid snap divisions.
* **Scale Display Modes:**
  * **All Keys:** Standard full chromatic keyboard view.
  * **Highlight Scale:** Full chromatic keyboard with notes belonging to the active project scale visually highlighted.
  * **Scale-Only Keys:** Collapsed vertical keyboard showing only notes within the active project scale.

---

## 7. Mixing, Routing, & Plugin Hosting
* **Track Grouping (Nested):**
  * Tracks can be grouped so all child track audio routes automatically into the group bus.
  * Groups support their own FX chains and can be nested inside parent groups (Ableton-style).
* **Send / Return System:**
  * Dedicated Return tracks fed by per-track/per-group send levels (Ableton-style parallel FX workflow).
* **Inline Bottom-Panel Plugin Hosting + Built-in End-of-Chain Utility:**
  * Track, group, and return device chains render horizontally left-to-right in the bottom panel.
  * **Inline Third-Party Plugin UIs:** Third-party VST3/CLAP plugin UIs render directly embedded inside the bottom panel by default, with a header pop-out icon to float the window optionally, plus bypass and remove controls.
  * **Built-In Utility Device (Pinned at Far Right of Every Chain):** Every track, group, and return FX chain terminates with a permanent built-in **Utility** module featuring:
    * **Gain** (`-inf` to `+35 dB` rotary knob)
    * **Width** (`0%` to `200%` + `Mono` toggle)
    * **Mono Below Hz** (`Bass Mono` toggle + frequency knob, default `120 Hz`)
    * **Phase Invert (`ØL` / `ØR`)** and **Pan** control
* **Dedicated Mixer View:**
  * Full channel-strip mixer (faders, panning, mute/solo, input/output routing, send knobs, peak/RMS metering) dockable as a horizontal row in the bottom panel, stackable with other panels, or expandable to Full-Screen Mixer + FX Chain.
