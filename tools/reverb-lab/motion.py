"""Capture phase 6 motion metrics. Use a fresh process per binary."""

import argparse
import json
from pathlib import Path

import numpy as np

from analysis import db
from lab import settings
from motion_matrix import cases, profile
from motion_metrics import departure, gain_images, metrics, sensitivity
from spatial import Host, save, stimulus, stream, stream_metrics


def step_deltas(host, name, sr, block, x, y, updates, initial, changes):
    """Replay each step through 50 ms past the update, leaving that last update out."""
    for i, j in enumerate(updates):
        stop = j + round(sr * 0.05)
        control, prior = stream(
            host, initial, changes, "step", sr, block, x[:, :stop], hold_from=j
        )
        if prior != updates[:i] or not np.array_equal(control[:, :j], y[:, :j]):
            raise ValueError(("unmatched history", name, sr, block, i))
        delta = np.max(abs(control[:, j:] - y[:, j:stop]), axis=0)
        yield {
            "control": name,
            "rate": sr,
            "block": block,
            "event": i + 1,
            "sample": j,
            "first_db": db(delta[0] ** 2),
            "first_20ms_db": db(delta[: round(sr * 0.02)].max() ** 2),
            "first_50ms_db": db(delta.max() ** 2),
        }


def capture(path, key, out, decay_space=False):
    host = Host(path, key)
    out.mkdir(parents=True, exist_ok=True)
    rows = []
    deltas = []
    host.metadata["profiles"] = {}
    inputs = {}
    for name, mode, sr, block in cases(host.ref, decay_space):
        initial, targets, changes = profile(host.ref, name, decay_space)
        if name not in host.metadata["profiles"]:
            pair = []
            for values in (initial, targets):
                _p, params = host.fresh(values)
                pair.append(settings(params, values))
            host.metadata["profiles"][name] = pair
        if sr not in inputs:
            inputs[sr] = stimulus(sr)
        hold = mode == "hold"
        y, updates = stream(
            host,
            targets if hold else initial,
            [] if hold else changes,
            mode,
            sr,
            block,
            inputs[sr],
        )
        row = stream_metrics(name, mode, sr, block, y, updates)
        row.update(metrics(y, sr, updates))
        if decay_space:
            row.update(gain_images(y, sr))
        if name == "static":
            baseline = y
        row.update(departure(y, baseline, sr, updates))
        row.update(sensitivity(y, sr, updates))
        rows.append(row)
        if mode == "step" and not host.ref:
            deltas.extend(
                step_deltas(
                    host, name, sr, block, inputs[sr], y, updates, initial, changes
                )
            )
    if deltas:
        save(out / "step-deltas.csv", deltas)
    save(out / f"{key}.csv", rows)
    (out / f"{key}.json").write_text(json.dumps(host.metadata, indent=1) + "\n")
    print(key, len(rows))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("plugin", type=Path)
    parser.add_argument("key", choices=("reverb1", "pro-r"))
    parser.add_argument("out", type=Path)
    parser.add_argument("--decay-space", action="store_true")
    args = parser.parse_args()
    capture(args.plugin, args.key, args.out, args.decay_space)
