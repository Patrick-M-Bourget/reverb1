"""Compare a complete phase 4 run with the archived band data."""

import argparse
import csv
import statistics
from pathlib import Path

from check import check, read, require


def grid(path):
    out = {}
    for line in path.read_text().splitlines():
        if "short-grid " in line:
            name, size, character, decay, t30, late = line.split("short-grid ")[
                1
            ].split(",")
            key = name, float(size), float(character), float(decay)
            require(key not in out, key)
            out[key] = float(t30), float(late)
    require(len(out) == 252, path)
    return out


def compare(root):
    a = check(root, "reverb1")
    b = check(root, "pro-r")
    original = read(Path("results/reverb1.csv"))
    new = read(root / "reverb1.csv")
    index = {(r["case"], r["rate"], r["hz"]): r for r in new}
    for old in original:
        case, rate, hz = (old[k] for k in ("case", "rate", "hz"))
        if rate == "48000" and case not in (
            "decay-0.25",
            "far-0.25",
            "decay-0.5",
            "Hall-0.5",
        ):
            # Compare stable estimates rather than requiring identical floating point formatting.
            row = index[case, rate, hz]
            for metric in ("energy", "t30"):
                if old[metric]:
                    require(
                        abs(float(row[metric]) - float(old[metric])) < 0.01,
                        case,
                        hz,
                        metric,
                    )
    for rate in (44100, 48000, 96000):
        require(
            abs(a("neutral", 8000, sr=rate) / 2.28 - 1) < 0.05, "bright octave", rate
        )
        require(
            abs(a("decay-0.25", sr=rate) / 0.25 - 1) < 0.10, "short broadband", rate
        )
        require(
            abs(a("musical", 1000, "t30", rate) / b("musical", 1000, "t30", rate) - 1)
            < 0.08,
            "matched",
            rate,
        )
        print(
            rate, "Hz, 250 ms T20", a("decay-0.25", sr=rate), b("decay-0.25", sr=rate)
        )
    rows = read(root / "tail.csv")
    require(
        len(rows) == 36 and all(float(r["residual_db"]) < -60 for r in rows),
        "host duration",
    )


def residual_plot(root):
    rows = read(root / "short.csv")
    svg = [
        '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 920 410" width="920" height="410"><rect width="920" height="410" fill="#fafafa"/><g font-family="Arial,sans-serif" fill="#183048">',
        '<text x="34" y="42" font-size="24" font-weight="bold">Short decay error in milliseconds</text>',
        '<text x="34" y="70" font-size="15">Measured T30 minus target · 48 kHz · one dot per Space, Size and Character setting</text>',
    ]
    for i, (field, title, scale, color) in enumerate(
        (
            ("before_t30", "Before", 0.40, "#b44825"),
            ("after_t30", "After · vertical scale × 10", 4.0, "#087e86"),
        )
    ):
        left = 66 + 446 * i
        svg.append(
            f'<text x="{left}" y="108" font-size="17" font-weight="bold">{title}</text>'
        )
        for n in (-2, -1, 0, 1, 2, 3, 4) if i else (0, 1, 2, 3, 4, 5):
            y = (293 if i else 333) - n * 40
            svg.append(
                f'<path stroke="#bccbd0" d="M{left} {y}h360"/><text x="{left - 8}" y="{y + 4}" font-size="12" text-anchor="end">{n * (10 if i else 100)}</text>'
            )
        for j, d in enumerate((0.2, 0.25, 0.3, 0.4, 0.5, 0.8, 1.0)):
            x = left + j * 60
            svg.append(
                f'<text x="{x}" y="398" font-size="12" text-anchor="middle">{int(d * 1000)} ms</text>'
            )
            for t, r in enumerate(r for r in rows if float(r["decay"]) == d):
                y = (293 if i else 333) - (float(r[field]) - d) * 1000 * scale
                svg.append(
                    f'<circle cx="{x + (t - 17.5) * 0.78:.2f}" cy="{y:.2f}" r="2.8" fill="{color}" opacity=".55"/>'
                )
    svg.append("</g></svg>")
    (root / "residual.svg").write_text("\n".join(svg) + "\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path, nargs="?", default=Path("phase4"))
    parser.add_argument(
        "--grid", type=Path, help="Catch2 output from the 252-case sweep"
    )
    args = parser.parse_args()
    compare(args.root)
    if args.grid:
        before = {
            (r["space"], float(r["size"]), float(r["character"]), float(r["decay"])): (
                float(r["before_t30"]),
                float(r["before_late"]),
            )
            for r in read(Path("phase4/short.csv"))
        }
        after = grid(args.grid)
        require(before.keys() == after.keys(), "grid settings")
        with (args.root / "short.csv").open("w") as f:
            w = csv.writer(f, lineterminator="\n")
            w.writerow(
                (
                    "space",
                    "size",
                    "character",
                    "decay",
                    "before_t30",
                    "before_late",
                    "after_t30",
                    "after_late",
                )
            )
            for k, v in before.items():
                w.writerow((*k, *v, *after[k]))
    for field in ("before_t30", "after_t30"):
        errors = [
            abs(float(r[field]) / float(r["decay"]) - 1)
            for r in read(args.root / "short.csv")
        ]
        print(
            field,
            "mean",
            statistics.mean(errors),
            "worst",
            max(errors),
            "outside 10%",
            sum(e >= 0.1 for e in errors),
        )
        if field == "after_t30":
            require(len(errors) == 252 and max(errors) < 0.1, field)
    residual_plot(args.root)
