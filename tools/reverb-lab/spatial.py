"""Capture stereo field and continuous automation. Run one binary per process."""

import argparse
import csv
import hashlib
import json
from math import erfc, pi, sqrt
from pathlib import Path

import numpy as np
from pedalboard import load_plugin
from scipy.signal import correlate, find_peaks

from analysis import db
from lab import render, settings
from matrix import config
from spatial_matrix import events, moves, static_cases


def power(a):
    return np.sum(a * a)


def ratio(x, y):
    return db(x / max(y, 1e-30))


def field(x, sr):
    l, r = x
    a, b = power(l), power(r)
    e = a + b
    if e < 1e-16:
        return {
            "db": db(e),
            "balance": None,
            "fold": None,
            "side": None,
            "corr": None,
            "lag_corr": None,
        }
    corr = lag = None
    if min(a, b) > e * 1e-10:
        den = sqrt(a * b)
        corr = np.sum(l * r) / den
        n = len(l) - 1
        w = round(sr * 0.001)
        lag = max(abs(correlate(l, r, method="fft")[n - w : n + w + 1])) / den
    return {
        "db": db(e),
        "balance": ratio(b, a),
        "fold": ratio(power(l + r), 2 * e),
        "side": ratio(power(l - r), 2 * e),
        "corr": corr,
        "lag_corr": lag,
    }


def density(x, sr):
    w = round(sr * 0.02)
    windows = x[:, : len(x[0]) // w * w].reshape(2, -1, w)
    rms = np.sqrt(np.mean(windows**2, axis=2, keepdims=True))
    active = rms[:, :, 0] > 1e-10
    scores = np.mean(abs(windows) > rms, axis=2) / erfc(1 / sqrt(2))
    return (scores * active).sum(axis=0) / np.maximum(1, active.sum(axis=0))


def first(arr):
    i = np.flatnonzero(arr)
    return int(i[0]) if len(i) else None


def describe(x, sr, noise):
    # Normalize each impulse response against its own peak for timing only.
    p = np.sqrt(np.sum(x * x, axis=0))
    if max(p) < 1e-8:
        raise ValueError("silent response")
    gate = p.max() * 0.001
    onset = first(p >= gate)
    absolute = ratio(power(x[:, : round(sr * 0.08)]), power(x[:, round(sr * 0.08) :]))
    left, right = (first(abs(a) >= gate) for a in x)
    t = 0 if noise else onset
    x = x[:, t:]
    n = round(0.08 * sr)
    end = round(0.32 * sr)
    pk = p[t : t + n]
    peaks, _ = find_peaks(
        np.r_[0, pk, 0], height=pk.max() * 0.1, distance=round(0.001 * sr)
    )
    row = {
        "input80": absolute,
        "onset": onset,
        "left": left,
        "right": right,
        "strongest": int(pk.argmax()) + t,
        "clusters": len(peaks),
        "c80": ratio(power(x[:, :n]), power(x[:, n:])),
    }
    d = density(x[:, :sr], sr)
    row.update({f"dense_{j * 20}": v for j, v in enumerate(d[:25])})
    i = first(np.convolve((d >= 0.7).astype(int), np.ones(3), mode="valid") == 3)
    row.update(dense_ms=None if i is None else i * 20)
    for name, a in (
        ("early", x[:, :n]),
        ("body", x[:, n:end]),
        ("late", x[:, end:sr]),
        ("all", x),
    ):
        row.update({f"{name}_{k}": v for k, v in field(a, sr).items()})
    return row


def save(path, rows):
    with path.open("w") as f:
        w = csv.DictWriter(f, fieldnames=rows[0], lineterminator="\n")
        w.writeheader()
        for row in rows:
            w.writerow(
                {
                    k: round(float(v), 6) if isinstance(v, (float, np.floating)) else v
                    for k, v in row.items()
                }
            )


class Host:
    def __init__(self, path, key):
        self.path = str(path.resolve())
        self.ref = key == "pro-r"
        self.start = json.loads(Path(f"phase4/{key}.json").read_text())["startup"]
        self.metadata = {
            "sha256": hashlib.sha256(
                (path / "Contents/MacOS" / path.stem).read_bytes()
            ).hexdigest(),
            "profiles": {},
        }

    def fresh(self, values):
        p = load_plugin(self.path)
        params = p.parameters
        for k, (v, _) in self.start.items():
            if abs(params[k].raw_value - v) > 1e-5:
                raise ValueError(("startup", k))
        for k, v in values.items():
            params[k].raw_value = v
        for k, v in values.items():
            if abs(params[k].raw_value - v) > 1e-5:
                raise ValueError((k, v, params[k].string_value))
        return p, params


def static(host):
    for name, a, sr, route, lead in static_cases(host.ref):
        p, params = host.fresh(a)
        host.metadata["profiles"][name] = settings(params, a)
        y = render(p, sr, route=route, lead=lead)
        yield dict(
            profile=name,
            rate=sr,
            route=route,
            lead=lead,
            **describe(y, sr, route == "noise"),
        )


def stimulus(sr):
    t = np.arange(8 * sr) / sr
    fade = np.clip(np.minimum(t, 2.5 - t) / 0.05, 0, 1)
    tone = 0.125 * np.sin(2 * pi * 440 * t) * np.sin(fade * pi / 2) ** 2
    x = np.tile(tone.astype(np.float32), (2, 1))
    x[:, 7 * sr] = 0.25
    return x


def position(t, mode):
    if mode == "step":
        return float(0.75 <= t < 1.25 or 1.75 <= t < 2.0 or 2.6 <= t < 3.0)
    return max(0, 1 - abs(t - 1.25) / 0.5, 1 - abs(t - 2.8) / 0.2)


def automate(host, case, mode, sr, block, x):
    choices = moves(host.ref)
    names = (
        ("width", "distance", "character", "predelay", "tone", "decay")
        if case == "combined"
        else ("width", "character", "predelay", "tone", "decay")
        if case == "except-distance"
        else ()
        if case == "static"
        else (case,)
    )
    initial = config("neutral", host.ref)
    for name in names:
        k, lo, _ = choices[name]
        initial[k] = lo
    y, events_at = stream(
        host, initial, [choices[n] for n in names], mode, sr, block, x
    )
    return stream_metrics(case, mode, sr, block, y, events_at)


def stream(host, initial, changes, mode, sr, block, x, *, hold_from=None):
    """Render uninterrupted host updates and return their exact sample indices."""
    p, params = host.fresh(initial)
    controls = [(params[k], lo, hi) for k, lo, hi in changes]
    previous = 0
    events_at = []
    chunks = []
    for j in range(0, x.shape[1], block):
        u = position(j / sr, mode)
        if u != previous and controls and (hold_from is None or j < hold_from):
            for control, lo, hi in controls:
                target = lo + u * (hi - lo)
                control.raw_value = target
                if abs(control.raw_value - target) > 1e-5:
                    raise ValueError((mode, control.string_value, target))
            events_at.append(j)
            previous = u
        chunks.append(
            p.process(x[:, j : j + block].copy(), sr, buffer_size=block, reset=j == 0)
        )
    y = np.concatenate(chunks, axis=1).astype(float)
    if (
        y.shape != x.shape
        or not np.isfinite(y).all()
        or p.reported_latency_samples
        or (previous and hold_from is None)
    ):
        raise ValueError((mode, sr, block))
    # Pro-R Character varies across fresh instances, including at a fixed endpoint.
    if not controls and not (host.ref and initial["character"] != 0):
        q, _ = host.fresh(initial)
        direct = q.process(x.copy(), sr, buffer_size=block)
        if abs(y - direct).max() > 1e-6:
            raise ValueError(("segmented render", sr, block, abs(y - direct).max()))
    return y, events_at


def stream_metrics(case, mode, sr, block, y, events_at):
    t = y[:, round(0.5 * sr) : round(2.4 * sr)]
    pks = np.max(abs(t), axis=1)
    d = np.max(abs(np.diff(t, n=2)), axis=1)
    sharp = max(d / np.maximum(pks, 1e-12)) / (2 * pi * 440 / sr) ** 2
    dd = np.max(abs(np.diff(y, n=2)), axis=0)

    def spike(j):
        return db(max(dd[j - 2 : j + 1]) ** 2)

    rise = spike(events_at[0]) if events_at else None
    fall = spike(events_at[1]) if mode == "step" and events_at else None
    jump = np.max(abs(np.diff(y, axis=1)), axis=0)
    start = round(0.75 * sr)
    stop = round(2.4 * sr)
    peak_index = start + int(jump[start:stop].argmax()) + 1
    active = [i for i in events_at if i < stop]
    edge = max((jump[i - 1] for i in active), default=0)

    def peak(a, b):
        return db(abs(y[:, round(a * sr) : round(b * sr)]).max() ** 2)

    return {
        "control": case,
        "mode": mode,
        "rate": sr,
        "block": block,
        "updates": len(events_at),
        "sharpness": sharp,
        "first_corner": rise,
        "return_corner": fall,
        "jump": db(jump[peak_index - 1] ** 2),
        "edge_jump": db(edge**2) if active else None,
        "worst_ms": round(1000 * peak_index / sr, 3),
        "nearest_update_ms": min(
            (abs(peak_index - i) * 1000 / sr for i in active), default=None
        ),
        "active_peak": peak(0.5, 2.5),
        "tail_peak": peak(2.6, 3.5),
        "residue": peak(6.75, 7),
        "probe": peak(7, 8),
    }


def dynamic(host):
    inputs = {}
    host.metadata["moves"] = {}
    _p, m = host.fresh(config("neutral", host.ref))
    for name, (k, lo, hi) in moves(host.ref).items():
        v = m[k]
        v.raw_value = lo
        start = v.string_value
        v.raw_value = hi
        host.metadata["moves"][name] = [k, lo, start, hi, v.string_value]
        v.raw_value = lo
    for case, mode, sr, block in events(host.ref):
        if sr not in inputs:
            inputs[sr] = stimulus(sr)
        yield automate(host, case, mode, sr, block, inputs[sr])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("plugin", type=Path)
    parser.add_argument("key", choices=("reverb1", "pro-r"))
    parser.add_argument("out", type=Path)
    args = parser.parse_args()
    args.out.mkdir(exist_ok=True, parents=True)
    h = Host(args.plugin, args.key)
    for section, fn in (("field", static), ("automation", dynamic)):
        rows = list(fn(h))
        save(args.out / f"{args.key}-{section}.csv", rows)
        print(section, len(rows), flush=True)
    (args.out / f"{args.key}.json").write_text(json.dumps(h.metadata, indent=1) + "\n")
