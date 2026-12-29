# Phase 5 · Spatial response and automation

[Investigation #157](https://github.com/Patrick-M-Bourget/reverb1/issues/157) compared the phase 4 Release VST3 (4359009, PlugKit 92a18ef) with FabFilter Pro-R 2.06. We measured 147 static responses and 335 continuous streams, plus ten continuity controls. No DSP or preset changes.

**Fix the Distance transition first.** It produced a repeatable discontinuity even at a 0.01 percentage point change. See [#160](https://github.com/Patrick-M-Bourget/reverb1/issues/160). The Hall starts later and fills in faster than Modern. Both give a decorrelated wet signal at nominal Width. The measurements alone give no reason to retune the Hall or narrow its stereo field. Judging preference, envelopment or audibility would require level-matched listening.

The [Distance follow-up](../distance/README.md) preserves this archive. The current native test enforces the limit in both directions and the strict checker now also includes 20 movements above zero. This report describes the original build and checker.

## Early energy and diffusion (#158)

Dual-mono impulse, 48 kHz, 512 frames, 0.5 s lead, fully wet. The neutral pair uses 2.5 s Hall and Modern, 100% Width, no pre-delay, Distance or Character, maximum Tone or neutral Brightness and no active EQ bands. The algorithms and output gains differ. Compare energy fractions within each response.

| Neutral measurement | reverb1 | Pro-R 2 |
|---|---:|---:|
| First L / R arrival, ms | 17.21 / 21.90 | 6.67 / 8.29 |
| Strongest early arrival from input, ms | 17.21 | 32.40 |
| Resolved early peaks | 12 | 9 |
| Early / remaining energy from input, dB | −2.59 | +5.20 |
| Early / remaining energy from onset, dB | −1.19 | +5.57 |
| Sustained density from onset, ms | 80 | 280 |
| Peak absolute correlation within ±1 ms, early / late | .019 / .033 | .054 / .028 |
| Full correlation | +.0007 | −.0024 |
| Mono fold relative to stereo, dB | −3.01 | −3.02 |

![Density in 20 ms frames and correlation at measured Width settings](spatial.svg)

The first Hall peaks stand out against a sparse start. By 80–100 ms its density reaches 0.99 compared with 0.40 in Modern. The sustained-density times repeat at 0.7 and 1.1 s leads. With the [musical calibration](../README.md) they become 40 and 320 ms at the default lead. That pair adds 20 ms pre-delay, Distance 40%, Character 30%, a reverb1 shelf at 4 kHz (−7 dB) and reference Decay Rate 90%. With neutral 250 ms targets, density starts at 60 and 80 ms and the onset-relative early energy ratios are +3.96 and +22.42 dB. A shorter tail raises this ratio even if the first reflections stay the same.

- Room, Chamber and Plate start at 3.1, 5.3 and 8.0 ms and sustain density from 40, 60 and 0 ms. Zero means the first frame qualifies. The three halfway Space morphs start at 3.1, 5.3 and 14.9 ms. Pro-R Vintage and Plate start at 13.6 and 0.08 ms.
- Changing Hall Size from 50% to 200% shifts onset from 8.6 to 34.4 ms and density from 40 to 140 ms. Increasing Character to maximum leaves Hall density time at 80 ms and shifts Modern to 220 ms.
- At Distance 80% and 100% the Hall onset shifts from 17.2 to 49.2 ms as the early path disappears. The onset-relative ratio rises from −9.68 to −5.26 dB. Keeping the anchor at the input shows early energy continuing to fall relative to the rest (−13.98 to −14.99 dB). Modern's onset-relative ratio falls from −10.72 to −15.50 dB.

### Stereo and mono playback

Both fold exactly to mono at zero Width within measurement precision. At 50%, full-response correlation is +.60 / +.46. At 120% it is −.18 / −.37 and mono loss reaches 3.87 / 5.01 dB. At reverb1's maximum 150% it reaches −.38 and 5.11 dB loss. The native test verifies that Width scales side while preserving mid. The larger loss reflects extra stereo energy, with the absolute mono sum preserved.

Single-sided impulses feed both Hall outputs. In neutral Modern the opposite channel is too quiet for a meaningful correlation. Opposite-polarity stereo cancels the Hall's mid-fed early reflections, pushing onset to 29.17 ms while leaving a stereo tail. Modern retains its onset. This matters for very wide sources. Independent stereo noise produces near-zero full release correlation in both (+.004 / −.002).

## Automation (#159)

At 48 kHz and 512 frames, sharpness near 1 is typical of the steady tone. Values at or above 2 warrant inspection.

| Movement | reverb1 | Pro-R 2 |
|---|---:|---:|
| Static | 1.02 | 1.00 |
| Distance 0–100%, step | 150.56 | 1.00 |
| Distance 0–100%, ramp | 134.4 | 1.00 |
| Distance 0–0.01%, step | 185.61 | 1.00 |
| Distance 0.01–0.02%, step | 1.02 | 1.00 |
| Combined step excluding Distance | 1.10 | 99.18 |

On the first tiny step from zero, the local second difference peaks at −26.17 dBFS versus −71.79 dBFS for the interior step. The native 48 kHz test changes only once at sample 36,352 on a −18 dBFS sine. Sharpness is 202.39 leaving zero, 4.61 returning, 1.06 for the interior move and 1.11 leaving zero with opposite input polarity. This localizes the problem to the early path independently of the VST3 host. In [Engine.cpp](../../../engine/src/Engine.cpp) apply switches earlyHighCutOn immediately and processPiece skips that filter at zero. Check the filter state and blend at both boundaries before changing the distance law.

Across five rate/block combinations and both movement types, reverb1 flagged 10/10 full Distance moves, 10/10 tiny moves starting at zero and 5/10 reversed tiny moves. A sampled triangular ramp may miss the exact endpoint. Pro-R 2 flagged 0/30. Combined moves including Distance flagged 10/10 in both. Other flags for reverb1 were Shimmer (7), Size (3), short Decay (2), above-zero Distance (1), Decay (1) and Space (1). Pro-R 2 also flagged Character (10), Space (10), Style (5) and combined excluding Distance (9). Pitch shifts, moving delays and algorithm changes can raise this metric. These flags need separate isolation before calling them clicks. The plugins expose different parameter ranges and controls.

Both passed the continuity, finite-output and recovery checks. Active and tail peaks stayed below −9 dBFS, pre-probe residual below −99 dBFS and the recovery peak above −32 dBFS. These bounds apply to this stimulus and schedule. They do not establish stability under arbitrary host automation, real-time CPU load or indefinite holds. Freeze here is a reference host control. reverb1 has native Freeze coverage and a VST3 Infinite step.

## Reproduce

Use the [build and Python environment instructions](../README.md#rerun) with the phase 5 tests present. From the repository root run

```sh
build/tests/reverb1_engine_tests '*Hall Width*,*Opposite input*,*Distance automation*' -s
cd tools/reverb-lab
python3 spatial_check.py
python3 spatial_report.py
```

The last two commands use the standard library and the archived tables. For a fresh macOS run, activate the lab environment, keep both plugins at factory startup settings and stay in tools/reverb-lab.

```sh
python spatial_calibration.py
out=$(mktemp -d)
python spatial.py ../../build/plugin/reverb1_artefacts/Release/VST3/reverb1.vst3 reverb1 "$out"
python spatial.py '/Library/Audio/Plug-Ins/VST3/FabFilter Pro-R 2.vst3' pro-r "$out"
python spatial_check.py "$out"
python spatial_report.py "$out"
python spatial_check.py "$out" --strict-distance
```

**The last command should fail on this build.** The default checker verifies the matrix, settings, numeric consistency, stereo invariants, timing and recovery. The strict mode additionally requires sharpness below 2 in every reverb1 full, tiny and reversed Distance stream. The hidden native measurement prints the crossing results with -s and enforces only finiteness and the two negative controls pending #160.

## Independent repeat

A second complete run from fresh processes reproduced both manifests and both reverb1 tables byte for byte. For Pro-R 2, 18 of 70 [field rows](repeat/pro-r-field.csv) and 30 of 145 [automation rows](repeat/pro-r-automation.csv) varied. All differences involved nonzero Character or moves including Character. Neutral and isolated Distance rows repeated exactly. The counts of automation flags by control were unchanged. This pair of runs establishes observed variation only.

Among the differing reference fields, the largest absolute change was 0.263 dB in c80, 0.037 in full correlation and 80 ms in sustained density time. Musical density at 48 kHz with the 0.5 s lead moved from 320 to 300 ms. Treat individual peaks and exact times in these profiles as run-specific. Repeat both capture commands into another fresh directory and run the checker again. To list changed profiles with the standard library, run this from tools/reverb-lab with the fresh output directory in `$out`.

```sh
python3 - "$out" <<'PYTHON'
from collections import Counter
from pathlib import Path
from sys import argv
from check import read

for path in sorted(Path("phase5").glob("*.csv")):
    rows = read(path)
    fresh = read(Path(argv[1]) / path.name)
    key = "profile" if "profile" in rows[0] else "control"
    print(path.name, Counter(a[key] for a, b in zip(rows, fresh, strict=True) if a != b))
PYTHON
```

## Reading the captures

[Matrix](../spatial_matrix.py) and [capture code](../spatial.py) define the conditions. Each row uses a fresh plugin, phase 4 startup checks and host readback. The manifests ([reverb1](reverb1.json), [Pro-R 2](pro-r.json)) include executable SHA-256, profile overrides and movement endpoints. Tiny moves may round to the same display text. No plugin binaries or audio are distributed.

- [Hall and other spaces](reverb1-field.csv) and [reference fields](pro-r-field.csv) use 0.5 amplitude impulses or half a second of independent noise (seed 146). Capture 5.125 s from stimulus start, normalize by square root of total input energy and analyze noise from release. Timing columns onset, left, right and strongest are samples from input or release. Use −60 dB relative to peak stereo magnitude for arrival. Count peaks in the first 80 ms within 20 dB of the strongest and spaced at least 1 ms apart. They can include tank energy.
- input80 splits energy at 80 ms from input. c80 starts at detected onset. Both use the whole remaining capture as denominator. Noise uses release for both. Density divides the fraction above channel RMS by the Gaussian expectation, averaging active channels in nonoverlapping 20 ms frames. dense_ms marks the first of three consecutive frames scoring at least 0.7 within one second. Blank means no qualifying run. The chart plots frame centers for the first 500 ms.
- Early, body, late and all cover 0–80, 80–320, 320–1000 ms and the full response from onset or noise release. db reports summed channel energy in dB and balance reports R/L. With E the summed energy, fold and side report energy of L+R and L−R divided by 2E in dB. corr is the normalized dot product without mean subtraction. lag_corr maximizes its absolute value within ±1 ms using full-window norms. Correlation is blank when either channel contributes at most 1e−10 of E. These electrical measurements cannot capture binaural perception.
- [reverb1 streams](reverb1-automation.csv) and [reference streams](pro-r-automation.csv) run at 44.1, 48 and 96 kHz with 512 frames, plus 64 and 1024 at 48 kHz. Process eight seconds without resetting between blocks. Compare static segmentation with one uninterrupted call to within 1e−6. Play a dual-mono 440 Hz sine at 0.125 peak with 50 ms squared-sine fades through 2.5 s. Step out and back at 0.75–1.25, 1.75–2 and 2.6–3 s or sample triangular ramps at block starts over 0.75–1.75 and 2.6–3 s in normalized host units. Combined moves Width, Distance, Character, pre-delay, tone and decay.
- Sharpness is the maximum absolute second difference over 0.5–2.4 s divided by channel peak and squared angular frequency in radians/sample, taking the worse channel. first_corner and return_corner are local second-difference peaks at the first update and first step back. jump is the largest first difference over 0.75–2.4 s, worst_ms its time and nearest_update_ms its distance to an update. edge_jump samples only active updates. Peak levels and differences use dBFS. Active, tail, residue and probe peak windows span 0.5–2.5, 2.6–3.5, 6.75–7 and 7–8 s. A 0.25 impulse at 7 s checks recovery.
