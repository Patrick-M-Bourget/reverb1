# Phase 6 · Decay and Space automation

[Investigation 168](https://github.com/Patrick-M-Bourget/reverb1/issues/168) continues the [Shimmer and Size work](../phase6/README.md). **Decay had a repeating artifact.** Smoothing the shared tank gains removed the measured update-rate images down to the background of the test. **Space showed no confirmed jump.** Its moving delays still produce high curvature in some conditions. We kept the existing Space voicings and morph law.

## Why the earlier detector missed Decay

The tank glides its decay rates but previously held each set of feedback gains for 16 samples. The repeated changes modulated the tone going round the delay lines. After a Decay step, the old sharpness peaks arrived roughly 50 ms later and repeated peaks were close enough to count as one another's background. The local spike detector alone passed the old build.

[PlugKit PR 666](https://github.com/Patrick-M-Bourget/plugkit/pull/666) keeps the 24 gain target calculations at the existing update rate and linearly interpolates the gains between them. Each run ends exactly on its target, including unity during lossless operation. Preparation and snap still apply gains immediately. No extra powers or allocations run per sample. The change applies to moving feedback gains, including when delay lengths change. Parameter IDs, ranges and presets are unchanged.

Two native regressions isolate the change with a 440 Hz sine at −18 dBFS, a 50 ms fade-in and a 2.5 s to 200 ms step. Without the fade, the abrupt onset can recur during the analysis even on a static hold.

- In the kit's ReverbTankTest.cpp all six rates from 44.1 to 192 kHz failed the existing sharpness limit of 2 before the fix (5.85–62.60). Afterward all six passed (1.03–1.16).
- In [SpatialTest.cpp](../../../tests/engine/SpatialTest.cpp) the 96 kHz Hall changed from 6.381 to 1.014. This regression runs with the usual engine tests. It uses the first block at or after 750 ms and measures from 500 ms through the end of the one-second render.

## VST3 comparison

The [original reverb1 capture](before/reverb1.csv) used d4930f0 with PlugKit a7ad44e. The [new reverb1 capture](reverb1.csv) uses PlugKit 9e4be08. The [reference](pro-r.csv) is FabFilter Pro-R 2.06. Each folder contains both executable hashes, normalized values and displayed endpoint text in the corresponding JSON files.

The original four curvature flags reproduced. They were 625 ms at 96 kHz, 200 ms at 44.1 and 96 kHz, and Hall to Room at 96 kHz. The added 250 ms target also flagged at two rates. All 13 isolated Decay steps failed the new spectral limit before the fix. Afterward all 13 steps and 13 ramps passed both checks.

| Decay target | Worst step sharpness before → after | Strongest image before → after, dBFS |
|---|---:|---:|
| 625 ms | 2.114 → 1.021 | −87.30 → −115.85 |
| 250 ms | 4.538 → 1.021 | −82.67 → −117.41 |
| 200 ms | 5.199 → 1.021 | −82.43 → −117.96 |

Each cell reports the worst value over all tested step streams for that target. At 96 kHz / 512 frames specifically, the 200 ms step improved from −90.11 to −130.35 dBFS. This is a narrow-band signal measurement. A listening test would be needed to establish audibility.

**Reference calibration.** At 2.5 s Space, 25% Decay Rate gives a nominal 625 ms in Pro-R 2. That direct comparison peaked at 1.003 sharpness and −142.03 dBFS in the same spectral windows. To reach 250 ms the reference also changes Space to 1 s, so it exercises two controls. Its Space moves cannot isolate feedback gain behavior. We did not assign a standalone 200 ms Decay Rate equivalent.

**Space.** reverb1 moved from Hall to Room, Chamber, the Chamber/Hall midpoint and Plate, plus Room with the shortest Decay. The Pro-R 2 matrix includes a Space change from 2.5 s to 1 s, the same change with Decay Rate at 250%, and expansion to 10 s with Decay Rate at 25%. Compensation matches the nominal endpoint product only. The 28 reference movements involving Space triggered isolated peaks. The ten reference Decay Rate movements did not. These controls can switch different internal algorithms and the counts do not establish a quality ranking.

The reverb1 Hall to Room step at 96 kHz still measured 2.58 sharpness, peaking 62 ms from the closest update. Plate also exceeded 2 during two steps and during some fixed holds. No reverb1 peak crossed both isolation and level thresholds. The matched first samples and lack of evidence for a repeating Decay-like artifact support keeping Space unchanged.

## Measurement contract and limits

[Matrix](../motion_matrix.py), [capture](../motion.py), [metrics](../motion_metrics.py) and [checker](../motion_check.py) share the [phase 6 protocol](../phase6/README.md#measurement-contract). Use the fully wet neutral Hall and Modern pair, a 440 Hz dual-mono tone, 44.1, 48 and 96 kHz at 512 frames, plus 64 and 1024 frames at 48 kHz for the primary movements. A hold starts at the far endpoint. Steps and normalized triangular ramps return to the starting setting, including movement in the tail. Keep generated data in a new directory.

- The image columns use the 760–900 ms interval around the first step response. Apply a Hann window and normalize FFT magnitude by 2 divided by the window sum. Take the largest magnitude in either channel within ±80 Hz of each of the four frequencies k × sample rate / 16 ± 440 Hz for k = 1, 2. The windows allow for spectral spreading during the glide. Calibration includes known 2% amplitude modulation.
- Flag isolated reverb1 Decay moves at sharpness ≥2 or any image ≥−105 dBFS. This fixture-specific guard sits between the old step levels and the neutral hold background. It cannot identify the cause of energy at these frequencies during a Space sweep. Space uses the shared isolated-edge and matched-history checks. A fourth-difference peak must exceed its neighbors by a factor of four and reach −70 dBFS to count as isolated.
- [Matched replays](step-deltas.csv) check 180 individual reverb1 steps. Require exact history before the withheld update and first-sample differences below −100 dBFS. Require a later change above −80 dBFS within 50 ms except for event six after shortening the tail. At that last return the preceding short response may already have decayed below −160 dBFS. The active returns and the subsequent recovery probe remain required.
- With Plate held, the 96 kHz recovery impulse peaks at −46.96 dBFS on both builds. Plate lacks dedicated early taps. Use a −50 dBFS minimum for held Plate only and −45 dBFS elsewhere. All pre-probe residuals must be below −80 dBFS. Injection sensitivity, finite output and update readbacks remain required.

## Recovery and prior checks

All 95 reverb1 streams and 62 reference streams passed the level and recovery checks. The 180 reverb1 [withheld-update comparisons](step-deltas.csv) passed. Every injected −40 and −60 dBFS impulse was detected at the 190 reverb1 sites per level. Pro-R 2 matched its own [before capture](before/pro-r.csv) byte for byte. We also repeated the [Distance](../distance/README.md) and [Shimmer and Size](../phase6/README.md) matrices on the merged dependency.

The same startup settings can still move from the prepared defaults when the host sends its first parameter block. With 0.5 s of silence, 12 of 77 [field rows](reverb1-field.csv) differed from the [previous capture](../distance/reverb1-field.csv) at non-default Space or Size settings. The largest level change was 0.00024 dB. The remaining 65 rows matched exactly. Peak levels under the immediate tone holds differed by up to 0.00029 dB during the active window. With a five-second silent lead-in the twelve affected responses produced identical sample hashes on the two builds. [Settled hashes](settled.txt) cover the normalized stereo arrays from lab.render on this machine.

## Reproduce

Use the [lab environment](../README.md#rerun) and pinned Release build. The saved-data verifier needs only Python 3.12 and the standard library.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DREVERB1_LTO=OFF
cmake --build build --target reverb1_VST3 reverb1_engine_tests reverb1_plugin_tests
build/tests/reverb1_engine_tests '*Shortening Hall*' -s
build/tests/reverb1_engine_tests
build/tests/reverb1_plugin_tests
cd tools/reverb-lab
python3 motion_check.py decay-space --decay-space
```

For a negative control, `python3 motion_check.py decay-space/before --decay-space` should exit 1 and list the 13 original Decay step failures. Run the original phase 6 archive without the option using `python3 motion_check.py`.

For a fresh paired run on macOS activate the lab environment and keep both plugins at factory defaults. Run from tools/reverb-lab with one process per binary.

```sh
python spatial_calibration.py
python motion_calibration.py
own=../../build/plugin/reverb1_artefacts/Release/VST3/reverb1.vst3
ref='/Library/Audio/Plug-Ins/VST3/FabFilter Pro-R 2.vst3'
out=$(mktemp -d)
python motion.py "$own" reverb1 "$out" --decay-space
python motion.py "$ref" pro-r "$out" --decay-space
python motion_check.py "$out" --decay-space
python settled_fields.py "$own" > "$out/settled.txt"
cmp decay-space/settled.txt "$out/settled.txt"
```

For a fresh before run, build d4930f0 in a separate worktree using its original pin. Use the same current lab scripts with the old VST3 path in a fresh process and a separate output directory. Compare settled hashes on the same platform. Run `plugkit_dsp_tests '*Shortening Decay*' -s` in a standalone PlugKit test build to exercise the six-rate regression. The tone tests cover these schedules and controls. They cannot rule out all artifacts in other host automation, settings or program material.
