# Reverb decay and frequency response

[Decay and Space automation](decay-space/README.md) includes the shared tank gain fix, sideband checks and matched Pro-R 2 captures.

[Phase 6 Shimmer and Size automation](phase6/README.md) separates pitch movement from isolated edges using held controls, matched step replays and synthetic injections.

[Distance fix and Pro-R 2 retest](distance/README.md) cover all 50 isolated Distance movements and the static response comparison.

[Phase 5 spatial and automation measurements](phase5/README.md) cover early reflections, diffusion, stereo width, mono compatibility and the Distance discontinuity.

[Phase 4 fixes, results and rerun commands](phase4/README.md) cover decay and host duration. The remaining sections describe the original baseline.

[Investigation #146](https://github.com/Patrick-M-Bourget/reverb1/issues/146) covers the measurement framework, calibrated VST3 baseline and decay analysis. This is an acoustic baseline. No plugin code, presets or parameters changed.

**The 2.5 s Hall tracks its target closely in the midrange.** The old broadband result of about 2 s includes frequency-dependent damping. A global increase in feedback would lengthen the midrange too. The short Hall and the sample-rate dependence of high-frequency decay deserve separate attention.

![T20 estimates by octave for four comparisons](results/decay.svg)

## Findings

Each T20 below is a 60 dB decay estimate in seconds from the −5 to −25 dB slope at 48 kHz. The two columns within each pair use the same analysis. All numbers describe this capture.

| Profile | reverb1 broadband | Pro-R 2 broadband | reverb1 1 kHz | Pro-R 2 1 kHz | reverb1 8 kHz | Pro-R 2 8 kHz |
|---|---:|---:|---:|---:|---:|---:|
| Historical | 2.006 | 2.094 | 2.240 | 2.159 | 0.618 | 1.786 |
| Neutral | 2.289 | 2.363 | 2.507 | 2.771 | 2.279 | 1.572 |
| Musical match | 2.387 | 2.332 | 2.479 | 2.421 | 2.280 | 1.949 |

- **Historical.** The archived REAPER 48 kHz stereo pair gives 2.006 and 2.099 s with this estimator. Both rerenders reproduce the respective onsets at samples 1786 and 1279 (37.21 and 26.65 ms). The difference includes the rooms' inherent onset. Adding 10, 20, 50 or 100 ms of pre-delay to neutral moved both onsets by exactly that amount. The original audit used a different absolute onset threshold and sample-wise integration.
- **Factory.** Startup Mix was 25% and 22.5% respectively. Both include the dry impulse at sample zero, so these decay fits describe mixed output. PluginDoctor 2.7.3, Reverb 2D, 5 s, 44.1 kHz, separate loads in Chain 2, showed visibly earlier loss of upper frequencies in reverb1. This is a qualitative startup check only. The 8 kHz ordering reverses under neutral settings.
- **Neutral.** Across Room, Chamber, Hall and Plate, 1 kHz T20 was 2.466–2.507 s at a 2.5 s target. Modern, Vintage and Plate measured 2.771, 2.104 and 2.817 s. Different styles are useful context, with no one-to-one mapping. The 48 kHz Hall measured 0.316, 0.509, 1.035, 2.507, 4.984, 7.957 and 14.870 s at 1 kHz for 0.25, 0.5, 1, 2.5, 5, 8 and 15 s settings. The 250 ms case exceeds a 5% investigation threshold.
- **Musical match.** At 48 kHz the 1 kHz T30 estimates were 2.469 and 2.472 s. With three lead times, ranges were 2.469–2.541 and 2.462–2.481 s. The 8 kHz minus 1 kHz energy difference narrowed from about 8 dB between plugins to about 1 dB. Overall wet energy remains 2.36 dB higher in reverb1. These are relative tone and decay matches, without loudness normalization or a listening judgement.
- **Level and repetition.** Neutral 1 kHz T20 remained constant to five decimals from −60 to 0 dBFS for each plugin at 48 kHz. Varying silence before the impulse gave 2.492–2.507 s in Hall and 2.771 s in Modern. A seeded independent stereo noise burst gave 2.508 and 2.808 s. Neutral broadband T20 is stable across 64, 512 and 1024 samples.
- **Frequency controls.** Low Decay ×2 at 250 Hz raised 63 Hz T20 from 2.506 to 4.712 s in reverb1 and from 2.797 to 5.405 s with a reference shelf. High Decay ×0.5 at 4 kHz reduced 8 kHz T20 from 2.279 to 1.334 s and from 1.572 to 0.827 s. In reverb1, moving the low crossover from 100 to 500 Hz lengthened 1 kHz T20 from 2.521 to 2.826 s. Moving the high crossover from 2 to 8 kHz raised it from 2.115 to 2.475 s. Tone 7 kHz alone gave 0.707 s at 8 kHz, falling to 0.559 s together with High Decay ×0.5.
- **Post EQ.** A −2 dB bell at 2 kHz, Q 2, reduced octave energy by 1.29 and 1.23 dB respectively while shifting octave T20 by less than 3 ms. This distinguishes output coloration from loop damping.
- **Narrow peaks.** Across three neutral lead times and three time windows, the strongest persistent local contrasts were 3.43 dB at 2230 Hz and 3.06 dB at 4470 Hz. This exploratory screen does not establish audible ringing. See the method below.
- **Processing cost.** On this Apple silicon host at 48 kHz and block 512, offline process time was 7.67 and 6.53 ms per second of audio. See the cost CSVs for the 96 kHz runs and other blocks. These include host overhead and are unsuitable as real-time CPU limits.

## Follow-ups

1. [Short host tails #151](https://github.com/Patrick-M-Bourget/reverb1/issues/151). Seven of 36 dual-mono tests reached or exceeded −60 dB relative to a channel's input after the baseline end. At 200 ms and maximum Distance the peaks were −48.65, −49.91 and −54.00 dB at 44.1, 48 and 96 kHz. This could truncate output in hosts that stop at the advertised duration. No host was observed cutting audio.
2. [Tone and sample rate #152](https://github.com/Patrick-M-Bourget/reverb1/issues/152). Neutral VST3 8 kHz T20 fell from 2.404 to 2.279 to 1.788 s at those rates. The separate native high-band test below removes early reflections and compares the same settings with and without the tank's high cut. At the host maximum the high cut still processes the feedback path.
3. [Short Hall decay #153](https://github.com/Patrick-M-Bourget/reverb1/issues/153). With Tone off and Distance 100%, the native 48 kHz Hall gave T30 estimates of 314, 331, 357, 427 and 514 ms at 200, 250, 300, 400 and 500 ms. Determine how much comes from buildup before considering sound changes. Tail reporting can be addressed independently.

| Native rate | Flat Hall broadband | High band, Tone off | High band, Tone 20 kHz |
|---|---:|---:|---:|
| 44.1 kHz | 2.497 | 2.500 | 2.390 |
| 48 kHz | 2.496 | 2.515 | 2.280 |
| 88.2 kHz | 2.498 | 2.518 | 1.899 |
| 96 kHz | 2.497 | 2.501 | 1.877 |
| 176.4 kHz | 2.498 | 2.510 | 1.795 |
| 192 kHz | 2.498 | 2.511 | 1.796 |

Native estimates use plugkit's sample-wise −5 to −35 dB fit on left output with identical inputs and the engine test's 5657–11314 Hz SVF band. The regular native suite guards the flat tank within 10%. Optional measurements print the high band and short-tail observations. The explicit failing duration check is separate.

## Rerun

From the repository root with CMake, Ninja and access to the pinned kit. The baseline was built from reverb1 9af214e with Plugkit 195afef, Release without LTO. The two JSON manifests record the Mach-O SHA-256, startup values and per-case overrides, including parameter text. Reference version was FabFilter Pro-R 2.06. No binaries or audio are included.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DREVERB1_LTO=OFF
cmake --build build --target reverb1_VST3 reverb1_engine_tests reverb1_plugin_tests
build/tests/reverb1_engine_tests
build/tests/reverb1_plugin_tests
build/tests/reverb1_engine_tests '*Short Hall*,*Hall high band*' -s
cd tools/reverb-lab
python3 check.py
python3 report.py
```

These last two commands use only the standard library. The following commands use the local macOS VST3 bundles and Python 3.12. Run both from their startup states with no custom defaults. Capture one plugin per process. Output goes to a fresh directory so the archived results stay intact.

```sh
python3.12 -m venv /tmp/reverb-lab
source /tmp/reverb-lab/bin/activate
python -m pip install numpy==2.6.0 scipy==1.18.1 pedalboard==0.9.26 soundfile==0.14.0
python calibration.py
own=../../build/plugin/reverb1_artefacts/Release/VST3/reverb1.vst3
ref="/Library/Audio/Plug-Ins/VST3/FabFilter Pro-R 2.vst3"
out=$(mktemp -d)
python lab.py "$own" reverb1 "$out"
python lab.py "$ref" pro-r "$out"
python check.py "$out"
python report.py "$out"
python benchmark.py "$own" reverb1 "$out/reverb1-cost.csv"
python benchmark.py "$ref" pro-r "$out/pro-r-cost.csv"
python tail.py "$out/tail.csv" --plugin "$own"
```

Run `python tail.py results/tail.csv --verify` to reproduce the known **non-zero exit** for #151. Substitute the new CSV for a fresh run. The archived CSV used the baseline formula for these settings, 1.2 × Decay + 20 ms × Distance fraction. The current script includes the diffuser allowance. Use the phase 4 instructions for a new run. The native short Hall diagnostic calls the Engine directly. The VST3 probe holds Character at 30%, Tone at maximum and both decay multipliers at unity.

For the archived REAPER comparison use `python archive.py /path/to/audit "$out/reaper.csv"` with the original pair11.wav and pair12.wav at 48 kHz. It reads 0.5–5 s, before the stepped tones. To recreate manually use the raw normalized parameters from historical.json, render a single left impulse of 0.5 at sample 24000 into stereo silence for at least five seconds, and disable normalization. The checker always uses the committed REAPER numbers for comparison.

## Measurement contract

- **Historical** restores the saved fully wet 2.5 s, 20 ms setup. Hall used 80 Hz Low Cut, 7 kHz Tone and ×1.2/×0.6 decay. Modern had 15 Hz and 2.2 kHz decay shaping, a 600 Hz bell and 12 kHz high cut. **Factory** uses untouched startup controls. **Neutral** uses unity trims, 100% wet and width, zero Character, Distance and pre-delay, no extra processing, reverb1 Tone 20 kHz and unity shelves, Pro-R 2 Brightness 0% with all EQ bands unused. Early reflections remain. Space and Decay Rate jointly set the reference time. The 7 kHz Tone probe pairs with −50% Brightness as a directional comparison only.
- **Musical** starts from neutral with 40% Distance, 30% Character and 20 ms pre-delay (`unmatched`). Pilot measurements at 48 kHz informed a 90% reference Decay Rate and a −7 dB, Q 0.707 high shelf at 4 kHz on reverb1 to bring mid decay and relative treble energy closer. Hold these settings at the other rates. These are lab controls only.
- [Matrix](matrix.py) lists 101 reverb1 and 84 reference renders. Each gets a fresh instance. Use stereo float at 512 samples with 0.5 s of silence and a 0.5 left impulse unless overridden. Capture 1 s plus 1.65 times the scaled target including low-band extension. Noise uses 0.5 s of independent stereo input, then measures decay after release. Normalize to total input energy, sum squared channel outputs and report dB. The peak column is maximum summed instantaneous power in dB. Energy is integrated across each octave, without bandwidth correction. Compare the same band across runs. The dry impulse remains in factory output.
- [Analysis](analysis.py) starts at the first sample reaching −60 dB relative to the response peak on either channel. Early, body and late energies cover 0–80, 80–320 and 320 ms onward. Causal Butterworth octave filtering uses a fourth-order prototype. The 16 kHz upper edge is capped at 0.49 × sample rate at 44.1 kHz. Filter ringing and short fit windows limit interpretation of low bands at very short settings.
- Reverse-integrate approximately 1 ms energy bins. Fit EDT, T20 and T30 over 0 to −10, −5 to −25 and −5 to −35 dB. Divide −60 by slope in dB/s. Leave estimates blank for insufficient range, fewer than ten bins, a fit reaching the last tenth, a nonnegative slope or R² below 0.90. Require at least 10 dB margin beyond the fit depth against integrated noise estimated from the final tenth. Seven reverb1 factory and ten reference T20 fits were excluded across 1,850 rows. Calibration includes clean exponentials, separate band slopes, delayed reflections, modulation, noise and truncation.
- Spectra are stereo-averaged one-sided power density from 100 ms Hann frames at 50% overlap, 20 Hz to 20 kHz. Average three frames per window starting at 0, 200 and 500 ms. The screen in report.py takes the minimum contrast above a 21-bin local median across all three windows and three neutral lead times, then finds the strongest bin from 120 Hz through 12 kHz. This tests persistence within those windows only.
- [Checker](check.py) enforces coverage, numeric integrity, historical readbacks, archived timing and T20, neutral midrange stability, added pre-delay, block consistency, shelf directions, bell behaviour and matched T30. Descriptive measurements remain separate from these thresholds. Benchmark timing uses five measured two-second seeded noise runs after warmup. Full automation, spatial quality and programme listening are outside this baseline.

## Reproducibility checks

A second full capture passed the same checks. Reverb1's band CSV matched byte for byte. The musical reference varies between instances, so the checker uses tolerances. After the dependency update in 0452b0d (Plugkit e87cbed), a rebuild with binary SHA-256 `c6b67c9438c5568259608aa67df115247d2379855cb455a476c254c8d2b7472b` reproduced the reverb1 band, spectrum and short-tail CSVs byte for byte. The stored processing costs describe the original baseline only.
