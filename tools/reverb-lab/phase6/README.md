# Phase 6 · Shimmer and Size automation

[Investigation 166](https://github.com/Patrick-M-Bourget/reverb1/issues/166) followed up the [phase 5 flags](../phase5/README.md#automation-159) after the [Distance fix](../distance/README.md). **We reproduced all ten flags and found no confirmed Shimmer or Size discontinuity.** Keep the current DSP. The new tests distinguish a sudden jump from an increased rate of waveform curvature. They do not judge whether an octave buildup or a strong pitch bend sounds good.

We rendered 89 reverb1 and 53 FabFilter Pro-R 2.06 VST3 streams on macOS using the Release build at 62be08e with PlugKit a7ad44e. Binary hashes, normalized endpoints and host display values are saved for [reverb1](reverb1.json) and [Pro-R 2](pro-r.json). Only metrics and settings are stored. The plugin, presets and parameter mappings are unchanged.

## What triggered the old screen

The original sharpness metric divides peak second difference by channel peak and the squared angular frequency of the **input**. A clean 880 Hz output from 440 Hz input scores about 4, above the threshold of 2. The largest first difference and largest second difference need not coincide. This lab tags the latter directly.

| reverb1 movement | Old flags, step and ramp | Peak held | Peak step | Peak ramp |
|---|---:|---:|---:|---:|
| Shimmer 0–50%, +12 st | 7/10 | 11.76 | 6.45 | 2.64 |
| Shimmer 0–50%, −12 st | 0/6 | 0.87 | 1.02 | 1.02 |
| Shimmer 0–50%, +24 st | 6/6 | 118.49 | 127.95 | 43.08 |
| Shimmer 0–100%, +12 st | 6/6 | 169.86 | 89.42 | 23.25 |
| Size 100–200% | 3/10 | 1.00 | 5.16 | 1.88 |
| Size 100–50% | 1/6 | 1.49 | 2.04 | 1.54 |
| Size 100–101% | 0/6 | 1.03 | 1.03 | 1.02 |
| Size 100–200% with Shimmer 0–50% | 3/6 | 3.32 | 5.83 | 1.92 |

**Shimmer.** At fixed 50% all five +12 st holds exceeded 8 without a single host update. At the curvature maximum in each of the seven flagged movements the strongest component above 660 Hz was in the 875 Hz bin, consistent with the first octave up at 25 Hz resolution. Changing only the interval to −12 st cleared every flag. The first difference from the neutral stream above 1e−6 came 29.16–32.98 ms after starting the 50% +12 st movement. [Engine.cpp](../../../engine/src/Engine.cpp) feeds the shifter into the tank feedback path. The pinned kit's ReverbTank keeps the pitch shifter running and glides its share. A delay before the changed feedback reaches the output is expected.

**Size.** Increasing Size moves the tank and diffuser delay reads and crossfades early reflection layouts. Decay stays at 2.5 s. The three flagged second-difference peaks occurred 214.17, 79.21 and 77.25 ms from the nearest step at 48 kHz / 512, 48 kHz / 1024 and 96 kHz / 512 respectively. The worst was the 96 kHz case. This is consistent with motion in the delayed signal. Timing alone cannot exclude a delayed artifact. The isolation test below checks the surrounding waveform across both windows. The 1 percentage point move stayed below 1.04 on the original screen.

## Pro-R 2 comparison

The [reference VST3](pro-r.csv) exposes no equivalent to Shimmer. Character is a modulation stress case. Space changes room response and nominal decay together. The neutral pair starts at Hall / Modern, fully wet, 2.5 s, Width 100%, zero Character, Distance and pre-delay. We used three Space movements to separate the effect of changing nominal duration at the endpoints.

| Reference control | Space endpoint | Decay Rate endpoint | Streams with isolated peaks, moving only |
|---|---:|---:|---:|
| space | 1 s | 100% | 10/10 |
| contract | 1 s | 250% | 6/6 |
| expand | 10 s | 25% | 6/6 |
| character | 2.5 s | 100% | 10/10 |

The compensated pairs match the nominal 2.5 s product at the endpoints only. Both host controls follow normalized ramps. Their intermediate product and actual broadband decay can differ. No ranking or audibility claim follows from these counts. At 48 kHz / 512 the Space step's strongest isolated active peak measured −43.48 dBFS near 1761 ms, while its largest edge exactly spanning a host update was −123.65 dBFS. The uncompensated and compensated contractions gave nearly the same peak. Character showed a peak at the first update. Repeats differed on Character rows, in agreement with phase 5. All overlapping reverb1 measurements repeated exactly.

## Measurement contract

[Conditions](../motion_matrix.py) reuse the [phase 5 host and stimulus](../spatial.py) with fresh plugin instances and raw setting checks. An eight-second dual-mono 440 Hz sine at 0.125 peak runs through 2.5 s with 50 ms fades, followed by silence and a 0.25 recovery impulse at 7 s. Process continuously at 44.1, 48 and 96 kHz / 512 frames. Add 64 and 1024 frames at 48 kHz for the original Shimmer, Size, Space and Character movements. Hold the far endpoint from startup, step out and back over 0.75–1.25, 1.75–2 and 2.6–3 s, or use triangles spanning 0.75–1.75 and 2.6–3 s. Host updates land at block starts. Compare deterministic holds with single-call renders to within 1e−6. Pro-R 2 Character at 100% varies across instances, so that hold is excluded from the sample null.

The [reverb1 rows](reverb1.csv) retain [phase 5 columns](../phase5/README.md#reading-the-captures) and add the following diagnostics from [motion_metrics.py](../motion_metrics.py).

- curve_ms and curve_gap_ms locate peak normalized curvature and its distance to the closest update. upper_db is the fraction of local spectral power above 660 Hz in dB. upper_hz is the largest bin there in a centered 40 ms Hann window in the selected channel.
- pre_delta and first_delta are peak absolute differences against a synchronized neutral render before and at the first update in dBFS. departure_ms measures time from that update to the first difference above 1e−6.
- For each channel, take the magnitude of the centered fourth difference divided by six. An isolated one-sample impulse has unit peak gain. Compare each value with the maximum 0.25–4.25 ms away on either side, with a 1e−10 denominator floor. Flag a peak if at least four times its neighbors and at least −70 dBFS. These are diagnostic thresholds. A sustained high frequency can have a large fourth difference without a local spike.
- Active spans 0.5–2.4 s and tail spans 2.55–3.5 s. For each, hf is the peak fourth difference, contrast the maximum ratio in dB, isolated the largest amplitude among samples meeting the ratio threshold, at_ms its time, and edge the maximum over stencils crossing host updates. Amplitudes use dBFS with −200 as the floor. No candidate gives a blank time. Blank edge fields mean no updates.
- The active and tail peaks stayed below 0 dBFS. Both plugins fell below −80 dBFS before the probe and responded above −45 dBFS after it. No nonfinite samples or latency changes were observed.

## Sensitivity and matched step checks

[Calibration](../motion_calibration.py) exercises a continuous octave, a chirp, known impulses, a step and a delayed spike. The detector also adds a one-sample impulse to copies of both output channels at the first active and first tail update, or at 0.75 and 2.6 s on holds. The detect columns indicate a qualifying peak at that exact sample. This exercises the analysis only. An existing edge can also trigger the detector there.

- All 40 injection sites across the original 20 moving reverb1 Shimmer and Size cases passed at both −40 and −60 dBFS. Across all reverb1 streams, including holds, the totals were 166/178 and 160/178. Sustained octave feedback can mask brief events, especially at full share or +24 st. The Pro-R 2 counts are 98/106 and 89/106 in this run. The isolation test by itself cannot rule out small events in a dense signal.
- To remove that background, [replay](../motion.py) every reverb1 step with a fresh instance and the same input and prior updates. Omit only the target update and stop 50 ms later, before the next one. Require exact output equality up to the update. Store the absolute peak difference on that sample, over 20 ms and over 50 ms in [step-deltas.csv](step-deltas.csv). Events 1–4 are under the tone, 5–6 during free decay. Odd events go out and even events return.
- All 168 pairs passed. Across 84 Shimmer-only steps the first 20 ms nulled to the −200 dBFS reporting floor. All produced a difference above −61 dBFS within 50 ms. Across the other 84 pairs including Size, the largest first-sample difference was −115.55 dBFS. A delayed change in waveform is expected. The paired test targets an instantaneous jump, while the isolated-peak check also scans later samples.
- The [native engine test](../../../tests/engine/SpatialTest.cpp) independently compares a 48 kHz Hall against a synchronized hold at sample 36,352. It checks Shimmer's first 20 ms and Size's first sample below 1e−5, then requires a later change above 0.001 for each. It runs in the regular suite.

## Reproduce

Use the [build and Python setup](../README.md#rerun). From the repository root, the native and archived checks need no commercial plugin.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DREVERB1_LTO=OFF
cmake --build build --target reverb1_engine_tests reverb1_plugin_tests reverb1_VST3
build/tests/reverb1_engine_tests '*playing Hall*' -s
build/tests/reverb1_engine_tests
build/tests/reverb1_plugin_tests
cd tools/reverb-lab
python3 motion_check.py
```

For a new paired run activate the lab environment and keep both plugins at factory startup settings. Run from tools/reverb-lab on macOS.

```sh
python spatial_calibration.py
python motion_calibration.py
out=$(mktemp -d)
python motion.py ../../build/plugin/reverb1_artefacts/Release/VST3/reverb1.vst3 reverb1 "$out"
python motion.py '/Library/Audio/Plug-Ins/VST3/FabFilter Pro-R 2.vst3' pro-r "$out"
python motion_check.py "$out"
```

[The checker](../motion_check.py) verifies both matrices, readbacks, update counts, levels and recovery. It rejects reverb1 isolated peaks, first-sample changes at or above −100 dBFS, a Shimmer-only response that early within 20 ms, or a missing step response above −80 dBFS within 50 ms. It also checks injection sensitivity on the original moving reverb1 cases. Pro-R 2 peak counts and the legacy sharpness flags are informational. Compare changes with the archived tables using the same build configuration. These probes cover one tone and automation schedule. Dense program material, other hosts, live CPU load and subjective listening remain outside this test.
