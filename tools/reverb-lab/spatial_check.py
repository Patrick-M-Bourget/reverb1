"""Check both phase 5 captures without loading plugins or scientific packages."""

import argparse
import itertools
import json
import math
from pathlib import Path

from check import read, require
from spatial_matrix import RATES, events, moves, profiles, static_cases


def check(root, key):
    ref = key == "pro-r"
    meta = json.loads((root / f"{key}.json").read_text())
    require(len(bytes.fromhex(meta["sha256"])) == 32, key)
    for name, values in profiles(ref):
        for k, target in values.items():
            raw, display = meta["profiles"][name][k]
            require(abs(target - raw) <= 1e-5 and display, name, k)
    for name, (k, lo, hi) in moves(ref).items():
        param, a, start, b, end = meta["moves"][name]
        require((param, a, b) == (k, lo, hi) and start and end, name)

    rows = read(root / f"{key}-field.csv")
    automation = read(root / f"{key}-automation.csv")
    for row in rows + automation:
        for k, v in row.items():
            if k not in ("profile", "route", "control", "mode") and v != "":
                require(math.isfinite(float(v)), k, v)
    fields = {
        (r["profile"], int(r["rate"]), r["route"], float(r["lead"])): r for r in rows
    }
    expected = {(n, s, r, l) for n, _, s, r, l in static_cases(ref)}
    require(
        len(rows) == len(expected) and fields.keys() == expected, key, "field matrix"
    )
    for case, r in fields.items():
        require(int(r["onset"]) >= 0 and r["c80"] and r["all_fold"], case)
        for w in ("early_", "body_", "late_", "all_"):
            if r[w + "fold"]:
                power = sum(10 ** (float(r[w + k]) / 10) for k in ("fold", "side"))
                require(abs(power - 1) < 2e-6, case, w)
            if r[w + "corr"]:
                require(
                    abs(float(r[w + "corr"])) <= float(r[w + "lag_corr"]) <= 1, case, w
                )
        if case[0] == "width-0":
            require(float(r["all_side"]) <= -120, case)
    for sr in RATES:
        base = fields["neutral", sr, "same", 0.5]
        delay = fields["pre-20", sr, "same", 0.5]
        require(abs(int(delay["onset"]) - int(base["onset"]) - sr * 0.02) <= 1, sr)
        require(abs(float(base["all_corr"])) < 0.1, sr)
    names = ["width-0", "width-50", "neutral", "width-120"]
    if not ref:
        names.append("width-150")
    corr = [float(fields[n, 48000, "same", 0.5]["all_corr"]) for n in names]
    require(all(x > y for x, y in itertools.pairwise(corr)), key, corr)
    cases = {
        (r["control"], r["mode"], int(r["rate"]), int(r["block"])): r
        for r in automation
    }
    require(
        len(cases) == len(automation) and cases.keys() == set(events(ref)),
        key,
        "automation matrix",
    )
    distance = {name for name, (param, _, _) in moves(ref).items() if param == "distance"}
    total = sum(case[0] in distance for case in cases)
    failures = []
    for case, r in cases.items():
        name, mode, *_ = case
        n = int(r["updates"])
        require(n == 0 if mode == "hold" else n == 6 if mode == "step" else n > 6, case)
        require(float(r["residue"]) < -80 and -45 < float(r["probe"]) < 0, case)
        require(max(float(r["active_peak"]), float(r["tail_peak"])) < 0, case)
        sharp = float(r["sharpness"])
        if mode == "hold":
            require(0.9 < sharp < 1.2, case)
        if name in distance and sharp >= 2:
            failures.append(case)
    print(
        f"{key} passed {len(rows)} field and {len(cases)} automation integrity checks. Distance flags {len(failures)}/{total}"
    )
    return failures


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path, nargs="?", default=Path("phase5"))
    parser.add_argument("--strict-distance", action="store_true")
    args = parser.parse_args()
    failures = check(args.root, "reverb1")
    check(args.root, "pro-r")
    if args.strict_distance and failures:
        raise SystemExit(f"reverb1 Distance sharpness >= 2 in {failures}")
