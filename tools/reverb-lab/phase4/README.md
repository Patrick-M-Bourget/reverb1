# Phase 4 measurements

Compare with the [archived baseline](../README.md). The commands there still run the same matrix. The saved tail failure refers to the original duration formula.

## Host duration (#151)

Use the longer of 1.2 times the longest band decay and 0.5 seconds times the Space diffuser scale times Size. Add pre-delay and Distance onset. Freeze and Infinite still report infinity. This conservative allowance follows diffuser length even when the tank is short.

At 48 kHz a 200 ms Hall, Size 100%, Distance 100%, no pre-delay and unity decay shelves now reports 520 ms instead of 260 ms. Nine assertions failed on the original native implementation. The native engine checks exercise all six rates and the host check covers two Sizes. In [36 VST3 probes](host-tail.csv), seven residual peak failures fell to zero. The full 101-case reverb1 band CSV matched the original byte for byte. The paired 84-case Pro-R 2 rerun also passed the lab checks.

Use the updated tail.py to capture the new duration estimate. It mirrors the formula for the test profile. The C++ tests exercise the actual engine and processor.

## Brightness across sample rates (#152)

At bright settings the same dial frequency had a different effect on each pass around the feedback loop. The one-pole response at 8 kHz depends on the ratio of the bilinear prewarped gains at 8 kHz and the cut. Above 8 kHz, reverb1 converts the 48 kHz ratio back into a corner at the running sample rate. This preserves the 48 kHz settings and the 8 kHz boundary. The mapped corner is internal and can exceed 20 kHz at higher rates. The brightness multiplier still uses the display value. This targets the musically important 8 kHz octave. It cannot make the entire spectrum identical at every sample rate.

| Rate | Native high-band T30 before | After |
|---|---:|---:|
| 44.1 kHz | 2.390 | 2.273 |
| 48 kHz | 2.280 | 2.280 |
| 88.2 kHz | 1.899 | 2.284 |
| 96 kHz | 1.877 | 2.273 |
| 176.4 kHz | 1.795 | 2.276 |
| 192 kHz | 1.796 | 2.269 |

The normal native suite now checks the 8 kHz octave against 2.28 s within 5%, failing at four rates before the change. All 48 kHz band rows were unchanged at this checkpoint. The 16 kHz octave's neutral VST3 T20 range across the three rates narrowed from 1.126–2.051 s to 1.762–1.855 s. See the final paired measurements for the remaining variation.

## Short Decay (#153)

![Short decay error before and after, with tenfold magnification on the right](residual.svg)

For flat Hall, Size 100%, Character 30%, Distance 100%, the first fit (−5 to −35 dB) and a second later fit (−25 to −55 dB) show both buildup and sustained ringing. At 200 ms the later fit alone still gave 272 ms. We therefore limited recirculation in the input diffuser without changing the tank feedback target.

| Dial (ms) | T30 before | T30 after | Later fit before | Later fit after |
|---:|---:|---:|---:|---:|
| 200 | 314 | 200 | 272 | 206 |
| 250 | 331 | 257 | 285 | 254 |
| 300 | 357 | 310 | 314 | 302 |
| 400 | 427 | 412 | 404 | 403 |
| 500 | 514 | 513 | 502 | 502 |

The [native grid](short.csv) uses the engine test's flat, fully wet, dual-mono impulse at 48 kHz for all four Spaces, three Sizes (50/100/200%), three Character positions (0/30/100%) and seven Decay targets (200 to 1000 ms). Forty-nine of 252 fits missed the ±10% target before calibration. All passed after, with a worst absolute error of 7.67% and mean absolute error down from 12.29% to 1.74%.

The stage coefficient is capped at the greater of 0.30 and exp(−0.17 × diffuser scale × Size / Decay in seconds). This calibration is empirical. The floor preserves some diffusion at large Sizes. The limiter is inactive at and above 0.6 s per unit of scaled Size. A trial that shortened stage lengths instead missed five cases and would have moved delay times when automating Decay. No change was made to the shared kit, early reflection pattern, preset format or parameter mapping. Existing sessions can sound different at short Decay or bright Tone away from 48 kHz. Full-mix listening is outside these measurements.

## Final VST3 comparison

The same [matrix](../matrix.py) ran after each fix against Pro-R 2.06. The final run used the dependency update from reverb1 6b21692 (Plugkit 92a18ef). Its reverb1 band and duration CSVs matched the calibrated build on the previous pin byte for byte. JSON files record binary hashes, startup state and per-case settings. No audio is stored.

| Rate | 250 ms broadband T20 before | After | Pro-R 2 | 2.5 s neutral 8 kHz T20 before | After | Pro-R 2 |
|---|---:|---:|---:|---:|---:|---:|
| 44.1 kHz | 0.312 | 0.264 | 0.285 | 2.404 | 2.271 | 1.594 |
| 48 kHz | 0.308 | 0.262 | 0.283 | 2.279 | 2.279 | 1.572 |
| 96 kHz | 0.292 | 0.251 | 0.281 | 1.788 | 2.280 | 1.596 |

All times are seconds. These are stereo VST3 measurements with early reflections and Tone at maximum on reverb1. Pro-R 2 uses Modern with EQ bands disabled and 200 ms Space at 125% Decay Rate for the short case. Reference voicing differs, particularly in the treble. A close broadband match does not guarantee a match in every band. For example at 44.1 kHz, the 250 ms reverb1 setting measured 281 ms by T20 at 1 kHz. The neutral 2.5 s Hall at 48 kHz still gave 2.507 s at 1 kHz. The musical match gave 2.469 s versus 2.492 s by T30 at 1 kHz.

![Final decay by octave](decay.svg)

The same 17 low-quality T20 fits were excluded by the original quality gates. In the [final host probes](tail.csv) the highest peak after the reported end was below −81 dB. At block 512 offline processing took 6.48 and 13.89 ms per second of audio at 48 and 96 kHz for reverb1. The corresponding reference values were 6.19 and 12.48 ms. These observations include Python overhead and the intervening kit update.

## Verification

Use the [parent runbook](../README.md) for the build, Python environment and both VST3 captures. From tools/reverb-lab, the following verify the saved results without the plugins and regenerate the plots.

```sh
python3 phase4.py
python3 report.py phase4
python3 tail.py phase4/tail.csv --verify
```

For fresh results, first follow the parent runbook through both lab.py commands with the same shell variables. Then run these commands. The sweep compares fresh native output with the frozen pre-calibration grid in short.csv. All outputs go under the temporary capture directory.

```sh
../../build/tests/reverb1_engine_tests '*Short tank decay*' -s > "$out/grid.txt"
../../build/tests/reverb1_engine_tests '*Short diffuse*,*Short Hall*,*Hall high band*' -s
../../build/tests/reverb1_plugin_tests '*host tail covers*'
python tail.py "$out/tail.csv" --plugin "$own" --verify
python phase4.py "$out" --grid "$out/grid.txt"
python report.py "$out"
```

The checker requires all 252 native T30 values within 10% of target, neutral 8 kHz T20 within 5% of the 48 kHz reference, 250 ms broadband T20 within 10%, all 36 residuals below −60 dB and the original calibration checks. It guards 48 kHz energy and T30 in unaffected profiles against the baseline.
