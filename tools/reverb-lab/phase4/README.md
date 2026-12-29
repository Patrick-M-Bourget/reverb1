# Phase 4 measurements

Compare with the [archived baseline](../README.md). The commands there still run the same matrix. The saved tail failure refers to the original duration formula.

## Host duration (#151)

Use the longer of 1.2 times the longest band decay and 0.5 seconds times the Space diffuser scale times Size. Add pre-delay and Distance onset. Freeze and Infinite still report infinity. This conservative allowance follows diffuser length even when the tank is short.

At 48 kHz a 200 ms Hall, Size 100%, Distance 100%, no pre-delay and unity decay shelves now reports 520 ms instead of 260 ms. Nine assertions failed on the original native implementation. The native engine checks exercise all six rates and the host check covers two Sizes. In [36 VST3 probes](host-tail.csv), seven residual peak failures fell to zero. The full 101-case reverb1 band CSV matched the original byte for byte. The paired 84-case Pro-R 2 rerun also passed the lab checks.

Use the updated tail.py to capture the new duration estimate. It mirrors the formula for the test profile. The C++ tests exercise the actual engine and processor.
