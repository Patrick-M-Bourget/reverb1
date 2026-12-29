"""Validate measurements independently of the licensed plugin and analysis stack."""

import csv
import json
import math
import sys
from pathlib import Path

from matrix import cases, config


def require(ok, *detail):
    if not ok:
        raise ValueError(detail)


def read(path):
    with path.open() as f:
        return list(csv.DictReader(f))


def check(root, key):
    ref = key == "pro-r"
    manifest = json.loads((root / f"{key}.json").read_text())
    expected = {(name, sr) for name, sr, _ in cases(ref)}
    require(
        set(manifest["cases"]) == {f"{n}@{sr}" for n, sr in expected},
        key,
        "profile matrix",
    )
    original = json.loads(Path("historical.json").read_text())[key]
    actual = manifest["startup"] | manifest["cases"]["historical@48000"]
    for k, v in original.items():
        require(abs(actual[k][0] - v) < 1e-5, key, k)
    for name, sr, kw in cases(ref):
        desired = config(name, ref, **kw)
        observed = manifest["cases"][f"{name}@{sr}"]
        require(observed.keys() == desired.keys(), key, name, sr)
        for param, x in desired.items():
            require(abs(observed[param][0] - x) < 1e-5, key, name, param)
    rows = read(root / f"{key}.csv")
    data = {}
    for r in rows:
        idx = (r["case"], int(r["rate"]), int(r["hz"]))
        require(idx not in data, idx)
        for k, v in r.items():
            if k != "case" and not (v == "" and k.startswith(("edt", "t20", "t30"))):
                require(math.isfinite(float(v)), idx, k)
        for field in ("edt", "t20", "t30"):
            if r[field]:
                require(
                    float(r[field]) > 0 and 0.9 <= float(r[field + "_r2"]) <= 1,
                    idx,
                    field,
                )
        data[idx] = r
    require(
        set(data)
        == {
            (n, sr, h)
            for n, sr in expected
            for h in (0, 63, 125, 250, 500, 1000, 2000, 4000, 8000, 16000)
        },
        key,
        "incomplete band data",
    )

    def value(case, hz=0, field="t20", sr=48000):
        return float(data[case, sr, hz][field])

    for sr in (44100, 48000, 96000):
        require(
            abs(value("neutral", 1000, sr=sr) / (2.77 if ref else 2.5) - 1) < 0.05,
            key,
            sr,
        )
        require(
            value("low-2", 63, sr=sr) > value("neutral", 63, sr=sr) * 1.4,
            key,
            "low",
            sr,
        )
        require(
            value("high-0.5", 8000, sr=sr) < value("neutral", 8000, sr=sr) * 0.8,
            key,
            "high",
            sr,
        )
        require(
            abs(value("post-1", 2000, sr=sr) - value("neutral", 2000, sr=sr)) < 0.06,
            key,
            "post",
            sr,
        )
        require(
            value("post-1", 2000, "energy", sr)
            < value("neutral", 2000, "energy", sr) - 0.7,
            key,
            "bell",
            sr,
        )
        require(
            all(value(f"decay-{d}", 1000, sr=sr) > 0 for d in (0.25, 0.5, 1, 5, 8, 15)),
            sr,
        )
    for ms in (10, 20, 50, 100):
        require(
            abs(value(f"pre-{ms}", 0, "onset") - value("neutral", 0, "onset") - ms * 48)
            <= 1,
            ms,
        )
    for block in (64, 1024):
        require(abs(value(f"block-{block}") - value("neutral")) < 0.03, block)
    spectra = read(root / f"{key}-spectrum.csv")
    groups = ("historical", "neutral", "musical", "lead-0.7", "lead-1.1", "route-noise")
    require(
        len(spectra) == 1999 * len(groups)
        and {(r["case"], int(r["hz"])) for r in spectra}
        == {(n, f) for n in groups for f in range(20, 20001, 10)},
        key,
        "spectrum",
    )
    require(
        all(
            math.isfinite(float(r[k]))
            for r in spectra
            for k in ("first", "middle", "late")
        ),
        key,
    )
    archived = read(Path("results/reaper.csv"))
    old = next(
        r for r in archived if r["pair"] == ("12" if ref else "11") and r["hz"] == "0"
    )
    require(abs(value("historical") - float(old["t20"])) < 0.05, key, "REAPER T20")
    require(
        abs(value("historical", 0, "onset") - float(old["onset"])) <= 2,
        key,
        "REAPER onset",
    )
    print(
        key,
        len(expected),
        "renders,",
        sum(not r["t20"] for r in rows),
        "excluded T20 fits",
    )
    return value


if __name__ == "__main__":
    root = Path(sys.argv[1] if len(sys.argv) > 1 else "results")
    a, b = (check(root, key) for key in ("reverb1", "pro-r"))
    for sr in (44100, 48000, 96000):
        require(
            abs(a("musical", 1000, "t30", sr) / b("musical", 1000, "t30", sr) - 1)
            < 0.08,
            "matched decay",
            sr,
        )
