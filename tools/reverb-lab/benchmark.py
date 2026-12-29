"""Offline processing cost, including Python host calls but excluding plugin load."""

import argparse
import csv
from pathlib import Path
from statistics import median
from time import process_time

import numpy as np
from pedalboard import load_plugin

from lab import config

p = argparse.ArgumentParser(description=__doc__)
p.add_argument("plugin", type=Path)
p.add_argument("key", choices=["reverb1", "pro-r"])
p.add_argument("out", type=Path)
args = p.parse_args()
with args.out.open("w") as f:
    w = csv.writer(f, lineterminator="\n")
    w.writerow(
        ("plugin", "rate", "block", "median_ms_per_audio_second", "min_ms", "max_ms")
    )
    for sr in (48000, 96000):
        for block in (64, 512, 1024):
            host = load_plugin(str(args.plugin.resolve()))
            params = host.parameters
            for k, v in config("neutral", args.key == "pro-r").items():
                params[k].raw_value = v
            x = (
                np.random.default_rng(146)
                .normal(0, 0.05, (2, 2 * sr))
                .astype(np.float32)
            )
            times = []
            for _ in range(6):
                start = process_time()
                y = host.process(x, sr, buffer_size=block)
                times.append(round(500 * (process_time() - start), 3))
                if y.shape != x.shape or not np.isfinite(y).all() or not y.any():
                    raise ValueError("invalid benchmark render")
            w.writerow(
                (args.key, sr, block, median(times[1:]), min(times[1:]), max(times[1:]))
            )
