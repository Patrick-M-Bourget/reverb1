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
