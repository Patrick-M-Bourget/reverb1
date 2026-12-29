"""Offline VST3 captures. Run from tools/reverb-lab."""

import argparse
import csv
import hashlib
import json
from pathlib import Path

import numpy as np
from pedalboard import load_plugin

from analysis import measure, spectrum
from matrix import cases, config


def settings(params, keys):
    return {k: [round(params[k].raw_value, 9), params[k].string_value] for k in keys}


def render(
    p, sr, d=2.5, block=512, lead=0.5, amp=0.5, route="L", low=1, factor=1, **rest
):
    start = round(sr * lead)
    length = round(sr * (1 + 1.65 * d * max(low, 1) * factor))
    x = np.zeros((2, start + length), np.float32)
    x[0, start] = amp
    if route == "R":
        x = x[::-1].copy()
    if route in ("same", "opposite"):
        x[1] = x[0] * (1 if route == "same" else -1)
    if route == "noise":
        noise = np.random.default_rng(146).normal(size=(2, sr // 2))
        x[:, start : start + sr // 2] = noise * (amp / abs(noise).max())
    y = p.process(x, sr, buffer_size=block)
    if y.shape != x.shape or p.reported_latency_samples or not np.isfinite(y).all():
        raise ValueError("invalid render")
    # For noise, measure only the free decay from the stimulus end.
    skip = sr // 2 if route == "noise" else 0
    return y[:, start + skip :].astype(float) / np.sqrt(np.sum(x.astype(float) ** 2))


def capture(path, key, out):
    ref = key == "pro-r"
    original = json.loads(Path("historical.json").read_text())[key]
    binary = path / "Contents/MacOS" / path.stem
    manifest = {"sha256": hashlib.sha256(binary.read_bytes()).hexdigest(), "cases": {}}
    rows = []
    spectra = []
    for name, sr, kw in cases(ref):
        p = load_plugin(str(path.resolve()))
        params = p.parameters
        if "startup" not in manifest:
            manifest["startup"] = settings(params, original)
        for k, raw in original.items():
            if (
                k not in ("mix", "decay_s", "predelay")
                and abs(params[k].raw_value - raw) > 1e-5
            ):
                raise ValueError(f"Unexpected startup setting: {k}")
        values = config(name, ref, **kw)
        for k, x in values.items():
            params[k].raw_value = x
        state = settings(params, original)
        for k, v in state.items():
            expected = values.get(k, manifest["startup"][k][0])
            if abs(v[0] - expected) > 1e-5 or (
                name == "historical" and abs(v[0] - original[k]) > 1e-5
            ):
                raise ValueError((name, k, v, expected))
        manifest["cases"][f"{name}@{sr}"] = {
            k: v for k, v in state.items() if k in values
        }
        y = render(p, sr, **kw)
        metrics = list(measure(y, sr))
        if sr == 48000 and (
            name
            in (
                "historical",
                "neutral",
                "musical",
                "lead-0.7",
                "lead-1.1",
                "route-noise",
            )
        ):
            spectra.extend(dict(case=name, **r) for r in spectrum(y, sr))
        print(
            name,
            sr,
            metrics[0]["onset"],
            metrics[0]["t20"],
            metrics[5]["t20"],
            flush=True,
        )
        rows.extend({"case": name, "rate": sr, **r} for r in metrics)
    out.mkdir(exist_ok=True, parents=True)
    with (out / f"{key}-spectrum.csv").open("w") as f:
        w = csv.DictWriter(f, fieldnames=spectra[0], lineterminator="\n")
        w.writeheader()
        w.writerows(spectra)
    (out / f"{key}.json").write_text(json.dumps(manifest, indent=1) + "\n")
    with (out / f"{key}.csv").open("w") as f:
        w = csv.DictWriter(f, fieldnames=rows[0], lineterminator="\n")
        w.writeheader()
        w.writerows(rows)


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("plugin", type=Path)
    p.add_argument("key", choices=["reverb1", "pro-r"])
    p.add_argument("out", type=Path)
    args = p.parse_args()
    capture(args.plugin, args.key, args.out)
