"""Verify phase 6 archives with the standard library. Reference peaks are informational."""

import json
import math
import sys
from pathlib import Path

from check import read, require
from motion_matrix import cases, profile


def check(root, key):
    ref = key == "pro-r"
    manifest = json.loads((root / f"{key}.json").read_text())
    require(len(bytes.fromhex(manifest["sha256"])) == 32, key)
    rows = read(root / f"{key}.csv")
    expected = set(cases(ref))
    index = {
        (r["control"], r["mode"], int(r["rate"]), int(r["block"])): r for r in rows
    }
    require(set(index) == expected and len(rows) == len(expected), key, "matrix")
    for name in {k[0] for k in expected}:
        for saved, expected_settings in zip(
            manifest["profiles"][name], profile(ref, name)[:2], strict=True
        ):
            require(saved.keys() == expected_settings.keys(), name)
            for param, value in expected_settings.items():
                raw, display = saved[param]
                require(abs(raw - value) <= 1e-5 and display, name, param)

    flagged = []
    for case, r in index.items():
        name, mode, sr, _ = case
        for k, v in r.items():
            if k not in ("control", "mode") and v != "":
                require(math.isfinite(float(v)), case, k)
        n = int(r["updates"])
        require(n == 0 if mode == "hold" else n == 6 if mode == "step" else n > 6, case)
        require(-45 < float(r["probe"]) < 0 and float(r["residue"]) < -80, case)
        require(
            0.5 <= float(r["curve_ms"]) / 1000 <= 2.4
            and 660 < float(r["upper_hz"]) <= sr / 2,
            case,
        )
        require(float(r["sharpness"]) > 0 and float(r["upper_db"]) <= 0, case)
        if n:
            require(
                float(r["pre_delta"]) <= -120 and float(r["curve_gap_ms"]) >= 0, case
            )
            delay = float(r["departure_ms"])
            require(0 <= delay < 500, case)
            if not ref:
                require(float(r["first_delta"]) < -100, case)
                if name in ("shimmer", "down", "double", "full"):
                    require(delay >= 20, case)
        for w in ("active", "tail"):
            require(-100 < float(r[w + "_peak"]) < 0, case, w)
            require(
                all(r[f"{w}_detect_{level}"] in ("0", "1") for level in (40, 60)), case
            )
            if not ref and n and name in ("size", "shimmer"):
                require(
                    r[w + "_detect_40"] == "1" and r[w + "_detect_60"] == "1",
                    case,
                    w,
                    "missed injection",
                )
            hf = float(r[w + "_hf"])
            isolated = float(r[w + "_isolated"])
            require(isolated <= hf and (not n or float(r[w + "_edge"]) <= hf), case, w)
            require(
                isolated == -200
                or (r[w + "_at_ms"] and float(r[w + "_contrast"]) >= 12.04119),
                case,
                w,
            )
        if max(float(r[w + "_isolated"]) for w in ("active", "tail")) >= -70:
            flagged.append(case)
    print(
        key,
        len(rows),
        "streams,",
        len(flagged),
        "with isolated peaks at or above -70 dBFS",
    )
    for level in (40, 60):
        count = sum(
            int(r[f"{w}_detect_{level}"]) for r in rows for w in ("active", "tail")
        )
        print(f"Detected {count}/{2 * len(rows)} injections at -{level} dBFS")
    return flagged


def check_steps(root):
    rows = read(root / "step-deltas.csv")
    wanted = {
        (name, sr, block, i): math.ceil(t * sr / block) * block
        for name, mode, sr, block in cases(False)
        if mode == "step"
        for i, t in enumerate((0.75, 1.25, 1.75, 2, 2.6, 3), 1)
    }
    for row in rows:
        case = (row["control"], int(row["rate"]), int(row["block"]), int(row["event"]))
        require(int(row["sample"]) == wanted.pop(case), case)
        first, early, late = (
            float(row[k]) for k in ("first_db", "first_20ms_db", "first_50ms_db")
        )
        require(-200 <= first <= early <= late < 0 and first < -100, case, first)
        require(late > -80, case, "no response within 50 ms")
        if case[0] in ("shimmer", "down", "double", "full"):
            require(early < -100, case, early)
    require(not wanted, "missing events", wanted)
    print(len(rows), "matched step comparisons passed")


if __name__ == "__main__":
    root = Path(sys.argv[1] if len(sys.argv) > 1 else "phase6")
    failures = check(root, "reverb1")
    check(root, "pro-r")
    check_steps(root)
    if failures:
        raise SystemExit(f"Inspect isolated reverb1 peaks in {failures}")
