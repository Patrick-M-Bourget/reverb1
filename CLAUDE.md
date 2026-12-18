# reverb1

- Read `CODING_STANDARDS.md` (plugkit's, copied byte for byte; `check.sh docs` holds it equal) and `GLOSSARY.md` before changing code.
- Before writing a DSP stage, a control, a meter, a test helper or CMake of your own, look for it in plugkit. Its checkout is at `.deps/plugkit-src` once the first build has run (or clone plugkit at `PLUGKIT_TAG`). Its `README.md` lists every header under "Every header", with how to link plugkit-ui, build a plugin and run the check harness, and its `GLOSSARY.md` defines the terms it shares with every plugin (the dynamics kit's Transfer Curve, Gate and Lookahead among them). Use the same terms here.
- The Engine (`engine/`) stays plain C++ with no JUCE. The Plugin Shell (`plugin/`) reads the host parameters into `Settings` once a block and hands them to the Engine. The Engine's `tailSecondsFor` and `latencySamplesFor` give its tail and latency for its settings, and the Plugin Shell tells the host both: keep them true as the DSP grows. Under Global Bypass a tail rings out (plugkit's `docs/adr/0005`).
- Shared code lives in plugkit. Change it there, release a tag, and bump `PLUGKIT_TAG` in `plugkit.conf`. Until a release has it, `PLUGKIT_TAG` may be a full commit hash on plugkit's main (never a branch); move it to the release once tagged. What plugkit has is what that tag has: a header on plugkit's main but not in `.deps/plugkit-src` needs the bump first.
- Check with plugkit's harness from this folder: `<plugkit>/scripts/check.sh build`, then `test`, `validate` and `docs`.

## Map (keep current)

**Keep this section current:** a PR that changes what it describes (views, parameters, plugkit pieces used, build steps) updates it in the same PR. A weekly check opens a small PR for any drift. README.md's "Layout" has the folder-by-folder detail.

- **Views and layout:** The Visualizer (`Visualizer.*`, on TimeEffectView) uses the shared SegmentedSwitch for its four views. Tail (LOWS/HIGHS handles for Low/High Decay, the onset knee for Character), Room (Size corner, Distance listener, echo rings whose outer one sets Decay), Field (Character on the swirl's edge); Room and Field light with each input hit (no audio-thread work), and Frequency (`FrequencyEq.*`: plugkit's eq1 EQ display over the post EQ's six Bands, Band 1 Low Cut and Band 6 Brightness as fixed Bands, Bands 2 to 5 eq1's, each node's settings on eq1's floating node card (no Band panel); a Decay EQ tab beside Post EQ shows Low Decay and High Decay as shelves at their crossovers (Low/High Decay Frequency), heights the multipliers, over the decay per Frequency; a live Analyzer of the input and the reverb from the Engine's analysis taps). Under it the refined ControlStrip (`Body.*`, readouts in `Controls.*`): Pre-delay with a Sync SectionTab, Character, Shimmer (Shimmer Pitch on its ring), Distance, the Decay Wheel (Size satellite, Space as stop dots dragged between for a stepless Space), Brightness (Tone's ID), Low Cut, Width, Mix (Duck on its ring), with a Duck & Gate SectionTab over Mix opening a card. Freeze is a compact pill beside the view selector (a click holds it, a press and hold freezes only while held). The card's Gate fader has an Auto step at its top (Gate Auto). A Sync icon over Release puts Gate Hold (on its ring) in Note Values. Global Bypass sits at the top right of the header. Footer: Output (its popover has Input Gain with Input Pan on its ring), UI Scale.
- **Parameters and IDs:** `plugin/Parameters.h` / `.cpp`, declared through plugkit's `ParameterTable` and read through its readers. Groups: space, decay, pre-delay (sync, note), mix, tone, distance, shimmer and pitch, size, low cut, post EQ Bands 2 to 5 (eq1's IDs, `band3_gain`: in_use, bypass, shape, frequency, gain, q, slope), low/high decay with their crossover frequencies (low_decay_frequency, high_decay_frequency), character, width, duck, gate (threshold, auto, hold with sync and note, release, key source, duck_gate_bypass), input (gain, pan), output section, Global Bypass. Freeze is not a host parameter. Never change an ID, range or default unless the issue says so: sessions, presets and automation depend on them.
- **plugkit pieces used:** PluginFooter (the footer row), PresetLibrary::bundledFactoryPresets, ParameterTable (declarations and readers), Wheel, ParameterRing, SectionIcons, SlideOutPanel (as a card), HeroControl, LabelledKnob, ControlStrip, SectionTab, SegmentedSwitch, TimeEffectView, the eq1 EQ lift (EqDisplay, BandPanel, BandEditing, BandParameters, EqHost), DecayResponse, FieldFloor, InputHistory, DuckBand, AnalyzerSpectrum and the AnalyzerLayer, parseNoteValue, and DSP TapRing and MeanTap (analysis taps), BandEq (the post EQ), InputStage, ReverbTank, Diffuser, EarlyReflections, PitchShifter, Ducker, WetGate (with Auto Gate), DelayTime. Look a piece up in plugkit's `docs/COMPONENTS.md` (UI, with opt-in flags and snippets) or README.md "Every header" at the pinned commit (`.deps/plugkit-src/`).
- **plugkit pin:** `PLUGKIT_TAG=` in `plugkit.conf`, a tag or a full 40-char sha on plugkit's `main`, never a branch. A bump is this repo's own PR; check plugkit's commits between the old and new pin for renamed APIs or saved-state changes.
- **Tracking issue:** [reverb1#34](https://github.com/Patrick-M-Bourget/reverb1/issues/34) (closer to Pro-R 2). Issues are labelled `ready` or `blocked`. Workflow (take the first unticked item, comment when starting, tick after merge): plugkit's `docs/HANDOFF.md`.

## Building on Linux (the container)

`check.sh` refuses Linux; CI on macOS and Windows is the gate. To build, test and take screenshots here:

```
sudo apt-get install -y libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libxcomposite-dev libasound2-dev \
  libfontconfig1-dev libgl1-mesa-dev libcurl4-openssl-dev libgtk-3-dev libwebkit2gtk-4.1-dev ninja-build
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build build --target reverb1_engine_tests reverb1_plugin_tests
env -u DISPLAY ./build/tests/reverb1_plugin_tests "<test name>"
env -u DISPLAY REVERB1_SCREENS=/tmp/reverb1-shots ./build/tests/reverb1_plugin_tests "[.screens]"
```

- Run headless with `env -u DISPLAY` (xvfb crashes). Focus and accessibility cases fail headless; only macOS CI decides those. First build is about 8 to 15 minutes.
- Screenshots for a PR go in project files under `reverb1/screenshots/<branch>/`, listed in the PR body. Pat wants them for every UI change.
- Snapshot tests only write PNGs (no compare), so a picture change never fails CI: look at them.

## Conventions

- pluginval picks a new random seed each run; replay one with `--random-seed 0x...` (not `--seed`, which is ignored). A one-off Windows "Fuzz parameters" death is usually a flake: rerun the seed.
- Values on screen come from plugkit's `ValueText`; host parameter text must read back as itself (`ParameterTable`'s `textRoundTripFailures`).
- `check.sh docs` fails on code citing a closed ticket or one the PR closes, and on a non-ASCII `TEST_CASE` title.
- GitHub rejects review requests to Pat (PRs are authored under Pat's account); set Pat as assignee instead.
- UI rules (Pat): eq1 is the reference look; pair a centre value with a ring value where it fits; toggles like Sync or Auto are icons above their knob; main panel shows the most impactful controls, rarely changed ones go in the footer or Advanced; extend plugkit components with opt-in setters rather than change what works.
