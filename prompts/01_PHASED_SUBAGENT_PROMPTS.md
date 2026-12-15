# PHASED EXECUTION PROMPTS (OPTIONAL SUB-AGENT BREAKDOWN)

If you want Neon's orchestrator to execute and verify in sequential checkpoints rather than one single pass, feed these 4 milestone prompts in order:

---

## PHASE 1 PROMPT — Core Build, Audio Engine, Nested Routing, & Utility DSP
> Read `docs/AngelDaw_Workflow_Spec_v0.9.md` and `prompts/00_MASTER_ORCHESTRATOR_PROMPT.md`. Implement Milestone 1:
> 1. Cross-platform `CMakeLists.txt` (C++20 + JUCE + nlohmann_json + DSP time-stretch library) compiling cleanly on Windows and Linux.
> 2. Lock-free `AudioEngine`, `TransportEngine` (including single-`Space` play/pause and double-`Space` return-to-last-play-start), and `AudioGraphBuilder` supporting nested Track Groups, Send/Return tracks, Master bus, and the built-in end-of-chain `UtilityProcessor` (Gain, Width, Mono Below Hz, Phase Invert, Pan).
> 3. `ProjectModel`, `TrackModel`, `ClipModel`, and `ProjectSerializer` using relative paths (`./samples/`, `./recordings/`).
> 4. Write and run unit tests verifying group routing, send/return summing, Utility DSP, and project save/load.

---

## PHASE 2 PROMPT — Utilitarian Dark UI Shell, Arrangement, & Docked Bottom Stack
> Read `docs/AngelDaw_Workflow_Spec_v0.9.md` and `reference_images/03_concept_distinct_angeldaw_design_language.png` + `reference_images/04_ui_views_bible_all_layouts.png`. Implement Milestone 2:
> 1. `AngelDawLookAndFeel` implementing the utilitarian dark slate theme, muted complementary clip colors, minimal button chrome, and right-click context menus.
> 2. `TransportBar` (BPM, Time Signature, Project Key/Scale selector, Snap grid, Transport controls, CPU meter) and `ArrangementView` with left-aligned `TrackHeaderComponent` (supporting nested group folding, Return tracks, and right-click menus) and multi-clip `Shift`/`Ctrl` selection.
> 3. `BottomDockContainer` supporting top-to-bottom horizontal row stacking, draggable splitters, pop-out windows, and keyboard shortcuts (`Shift+Tab` mutually exclusive Clip Editor/Piano Roll, `Tab` Mixer, `Ctrl+Tab` FX Chain) plus `SettingsModal` with full keymap customization.

---

## PHASE 3 PROMPT — Auto-Warping, Key/Scale Engine, Audio Clip Editor, & FL Piano Roll
> Read `docs/AngelDaw_Workflow_Spec_v0.9.md`. Implement Milestone 3:
> 1. `WarpEngine` (auto-warping dropped audio to project BPM with `Beats`, `Repitch`, and `Complex` modes) and `ScaleEngine` (key detection, default scale adherence, `KeyChangeModal` prompt on global key change, track-level right-click scale awareness toggle).
> 2. `AudioClipEditorPanel` with waveform display, auto + manual warp/slice markers, Warp mode selector, manual Clip Key override, per-clip Scale Adherence toggle, and Instance vs. All-Source-Clips edit scope toggle.
> 3. `PianoRollPanel` with FL Studio-style mouse controls (left-click draw, right-click delete, edge-drag resize, bottom velocity lane) and 3 scale modes (`All Keys`, `Highlight Scale`, `Scale-Only Keys`).

---

## PHASE 4 PROMPT — Inline Third-Party Plugin Hosting, Mixer View, & Audio/MIDI Recording
> Read `docs/AngelDaw_Workflow_Spec_v0.9.md` and `reference_images/04_ui_views_bible_all_layouts.png`. Implement Milestone 4:
> 1. `PluginHostManager` and `InlinePluginSlot` rendering VST3/CLAP plugin UIs directly inside the bottom `FxChainPanel` (cross-platform child-window container) with optional Pop-Out window button and pinned `UtilityDeviceView` at the far right of every chain.
> 2. `MixerPanel` supporting docked horizontal row mode and Full-Screen Mixer + FX Chain mode with faders, pan, mute/solo, routing, sends, and peak/RMS metering.
> 3. Low-latency live vocal/audio recording to `./recordings/` and MIDI Overdub mode merging controller input into existing MIDI clips.
