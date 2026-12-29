# Distance automation fix and Pro-R 2 retest

[Issue 160](https://github.com/Patrick-M-Bourget/reverb1/issues/160) follows the [phase 5 investigation](../phase5/README.md). All 50 isolated Distance streams now pass the sharpness limit. All 77 static reverb1 field rows match the previous build byte for byte.

## What changed

At zero Distance the early reflections bypass the high cut. Moving even 0.01 percentage points above zero switched them immediately to a one-pole low-pass near 12 kHz. The first sample could see an empty or stale filter state. Returning to zero abruptly removed the filter.

[Engine.cpp](../../../engine/src/Engine.cpp) now crossfades the unfiltered and filtered early reflections using the kit's two-stage smoother with a 7 ms time constant. Both channels use the same blend. Changes above zero glide the prewarped filter gain, including large steps between active corners. During fade-out the filter keeps processing toward its last corner. Reversing mid-fade preserves its history. On entry from fully settled bypass the filter starts clean at the requested corner with its output faded in. Preparation snaps to the initial setting. Settled processing retains the original bypass and fixed-filter paths.

Only moving Distance changes sound. Parameter IDs, ranges, presets, delay times and reported latency are unchanged. No new allocation or buffer is needed on the audio thread.

## Results

Release VST3, PlugKit 664f357, reverb1 base 2b99bf5 and FabFilter Pro-R 2.06. Both reverb1 tables from the unmodified base (executable SHA-256 e256d13a0fef302f7d0e5364b2fe833b76097bedfa0515e9c76b985759b7a571) matched [the archive](../phase5) byte for byte. The new [reverb1 manifest](reverb1.json) and [reference manifest](pro-r.json) record binary hashes, setup and endpoint readbacks.

Peak sharpness across ten streams per row, with counts at or above 2 in parentheses. Each row includes steps and ramps at 44.1, 48 and 96 kHz with 512-frame buffers, plus 64 and 1024 frames at 48 kHz. The repeated movements include returns. A sampled ramp can miss the exact endpoint.

| Distance range | Before | Fixed | Pro-R 2 |
|---|---:|---:|---:|
| 0 → 100% | 279.334 (10) | 1.024 (0) | 1.068 (0) |
| 0 → 0.01% | 553.863 (10) | 1.021 (0) | 1.001 (0) |
| 0.01 → 0% | 566.525 (5) | 1.022 (0) | 1.001 (0) |
| 0.01 → 0.02% | 1.022 (0) | 1.022 (0) | 1.001 (0) |
| 1 → 100% | 2.791 (1) | 1.028 (0) | 1.008 (0) |

The first three rows reproduce the original 25/30 failures. Including both above-zero controls catches one additional failure at 96 kHz. The checker now selects every isolated move mapped to Distance. At 48 kHz / 512 the first tiny step's local second difference dropped from −26.17 to −71.76 dBFS. Pro-R 2 measured −73.99 dBFS.

The [native regression](../../../tests/engine/SpatialTest.cpp) failed on the original code in both directions. At sample 36,352 of a 48 kHz, −18 dBFS, 440 Hz tone, sharpness fell from 202.39 to 1.059 leaving zero and 4.61 to 1.061 returning. Eight alternating updates 512 samples apart scored 1.061. Full-range single steps scored 1.049 outward and 1.080 back. The test runs in the regular engine suite alongside allocation and settled-response checks.

Both [reverb1](reverb1-automation.csv) and [Pro-R 2](pro-r-automation.csv) passed stream continuity, finite output and recovery checks. The worst reverb1 combined movement scored 1.997, close to the screening limit. Combined changes are outside the isolated Distance gate. The reference's Character-dependent variation and the other phase 5 movement flags remain separate. This tone-based second-difference screen cannot establish inaudibility on every signal.

## Rerun

From the repository root with the [lab dependencies](../README.md#rerun) installed, run the native and archived checks.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DREVERB1_LTO=OFF
cmake --build build --target reverb1_engine_tests reverb1_plugin_tests reverb1_VST3
build/tests/reverb1_engine_tests '*Distance*' -s
build/tests/reverb1_engine_tests
build/tests/reverb1_plugin_tests
cd tools/reverb-lab
python3 spatial_check.py distance --strict-distance
cmp phase5/reverb1-field.csv distance/reverb1-field.csv
```

The last two commands need no commercial plugin. As a negative control, `python3 spatial_check.py phase5 --strict-distance` should exit 1 with 26/50 failures on the archived old build.

For a fresh paired capture, activate the lab environment and stay in tools/reverb-lab. Use factory startup states. Each binary runs in its own process. See the [phase 5 measurement contract](../phase5/README.md#reading-the-captures) for windowing, stimulus, readback and level conventions.

```sh
python spatial_calibration.py
out=$(mktemp -d)
python spatial.py ../../build/plugin/reverb1_artefacts/Release/VST3/reverb1.vst3 reverb1 "$out"
python spatial.py '/Library/Audio/Plug-Ins/VST3/FabFilter Pro-R 2.vst3' pro-r "$out"
python spatial_check.py "$out" --strict-distance
cmp phase5/reverb1-field.csv "$out/reverb1-field.csv"
```

The strict exit status gates reverb1. Inspect the printed reference count separately. The field comparison checks rounded measurements on the same platform. It does not test individual waveform samples. For the reference compare [field rows](pro-r-field.csv) with allowance for Character variation.
