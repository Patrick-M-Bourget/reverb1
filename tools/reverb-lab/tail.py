"""Measure the shortest Hall tails. --verify enforces the -60 dB criterion."""

import argparse
import csv
from pathlib import Path


def capture(plugin, path):
    import numpy as np
    from pedalboard import load_plugin

    from lab import render
    from matrix import config

    with path.open("w") as f:
        writer = csv.writer(f, lineterminator="\n")
        writer.writerow(("rate", "decay", "distance", "end", "residual_db"))
        for rate in (44100, 48000, 96000):
            for d in (0.2, 0.25, 0.3, 0.5):
                for dist in (0, 0.4, 1):
                    p = load_plugin(str(plugin.resolve()))
                    m = p.parameters
                    for k, v in config(
                        "neutral", False, d=d, distance=dist, character=0.3
                    ).items():
                        m[k].raw_value = v
                        if abs(m[k].raw_value - v) > 1e-5:
                            raise ValueError(k)
                    y = render(p, rate, d=d, route="same") * np.sqrt(2)
                    # Mirror Engine::tailSecondsFor for Hall at Size 100%, no pre-delay.
                    end = round((max(0.5, 1.2 * d) + 0.02 * dist) * rate)
                    peak = abs(y[:, end:]).max()
                    writer.writerow(
                        (rate, d, dist, end, round(20 * np.log10(max(peak, 1e-10)), 4))
                    )


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("csv", type=Path)
    p.add_argument("--plugin", type=Path)
    p.add_argument("--verify", action="store_true")
    args = p.parse_args()
    if args.plugin:
        capture(args.plugin, args.csv)
    with args.csv.open() as f:
        rows = list(csv.DictReader(f))
    failed = [r for r in rows if float(r["residual_db"]) >= -60]
    print(len(failed), "of", len(rows), "exceed the reported duration at -60 dB")
    if args.verify and (failed or len(rows) != 36):
        raise SystemExit(1)
