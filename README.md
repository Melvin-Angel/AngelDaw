# AngelDaw (`v1.0.0 Candidate 3`)

**AngelDaw** is a cross-platform C++20 + JUCE + CMake DAW (Windows 10/11 & Ubuntu Linux portable) featuring an Ableton-style Arrangement-only timeline with drag-and-drop track grouping, an FL-Studio-style Piano Roll (per-track MIDI Scale Mapping, Chord Expansion, 4×4 playable `PadChordsPanel`, and 808 slide notes), a Hybrid Drum Rack & 16-step Drum Sequencer, a Melodyne-style Clip Editor `Tuning` tab, standalone non-destructive `Audio Cleanup`, Hardware MIDI Learn, Curved Automation, full VST3 & CLAP hosting (zero bundled third-party VST3s), and the **20-Device AngelDaw Native Suite** (**15 Native FX** including `Noise Gate`, `Multi-Comp` ARC/Electro, and `AngelTune` + **5 Native Instruments**: `QuickSampler`, `MultiSampler`, 4-osc `AngelSynth`, 4-osc `AngelBass`, and `AngelDrums`).

## Build & Test (Windows Release)
```powershell
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure   # 17/17 PASS
build\AngelDaw_artefacts\Release\AngelDaw.exe --dump-screenshots C:\AngelDaw\docs\shots
python docs\build_report.py
```

## Build (Ubuntu / Linux Portable)
```bash
bash scripts/build_ubuntu.sh
```
See `docs/UBUNTU_BUILD.md` for dependencies (`pw-jack`, ALSA, X11) and `docs/AngelDaw_Report.pdf` for the full feature, architecture, and production-readiness report.

## Package Contents
* `prompts/00_MASTER_ORCHESTRATOR_PROMPT.md` — Complete one-shot orchestrator specification & implementation prompt (C++20 + JUCE + CMake).
* `prompts/01_PHASED_SUBAGENT_PROMPTS.md` — Optional 4-milestone breakdown if you prefer step-by-step checkpoint verification.
* `docs/AngelDaw_Workflow_Spec_v0.9.md` — Full functional & workflow specification covering Windows -> Ubuntu cross-compatibility, Arrangement-only timeline, docked stackable bottom panels, built-in Utility device, auto-warping, scale adherence, FL-style piano roll, and keyboard shortcuts.
* `reference_images/` — Visual UI & layout bible:
  * `01_concept_initial_ableton_layout.png`
  * `02_concept_with_builtin_utility_device.png`
  * `03_concept_distinct_angeldaw_design_language.png` (Primary visual & styling reference)
  * `04_ui_views_bible_all_layouts.png` (All 6 workspace & bottom-panel stacking configurations)
