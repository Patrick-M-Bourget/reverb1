"""Plot valid 48 kHz octave fits and screen narrow peaks in repeated neutral renders."""

import statistics
import sys
from pathlib import Path

from check import read

root = Path(sys.argv[1] if len(sys.argv) > 1 else "results")
keys = ("reverb1", "pro-r")
colors = ("#087e86", "#b44825")
data = {k: read(root / f"{k}.csv") for k in keys}
bands = (63, 125, 250, 500, 1000, 2000, 4000, 8000, 16000)


def chart():
    yield '<svg xmlns="http://www.w3.org/2000/svg" width="920" height="660" viewBox="0 0 920 660"><rect width="920" height="660" fill="#fafafa"/><g font-family="Arial,sans-serif" fill="#183048">'
    yield '<text x="36" y="44" font-size="25" font-weight="bold">Octave decay estimates</text><text x="36" y="70" font-size="15">48 kHz · T20 extrapolated to 60 dB · seconds</text>'
    for i, title in enumerate(("reverb1", "Pro-R 2")):
        yield f'<text x="{640 + 130 * i}" y="48" fill="{colors[i]}" font-weight="bold">● {title}</text>'
    for j, profile in enumerate(("historical", "neutral", "musical", "tone-7000")):
        x0 = 66 + j % 2 * 446
        y0 = 300 + j // 2 * 259
        title = (
            "Historical",
            "Neutral",
            "Musical match",
            "Tone 7 kHz / Brightness −50%",
        )[j]
        yield f'<text x="{x0}" y="{y0 - 188}" font-size="17" font-weight="bold">{title}</text>'
        for level in range(4):
            y = y0 - level * 52
            yield f'<path stroke="#d2dce0" d="M{x0} {y}h360"/><text x="{x0 - 22}" y="{y + 4}" font-size="12">{level}</text>'
        for i, label in enumerate(
            ("63", "125", "250", "500", "1k", "2k", "4k", "8k", "16k")
        ):
            yield f'<text x="{x0 + i * 45}" y="{y0 + 20}" text-anchor="middle" font-size="12">{label}</text>'
        for key, color in zip(keys, colors):
            prev = None
            for r in data[key]:
                if r["case"] != profile or r["rate"] != "48000" or r["hz"] == "0":
                    continue
                if not r["t20"]:
                    prev = None
                    continue
                x = x0 + bands.index(int(r["hz"])) * 45
                y = round(y0 - float(r["t20"]) * 52, 2)
                if prev:
                    yield f'<path stroke="{color}" stroke-width="2.4" d="M{prev}L{x} {y}"/>'
                yield f'<circle cx="{x}" cy="{y}" r="3.7" fill="{color}"/>'
                prev = f"{x} {y}"
    yield '<text x="36" y="629" font-size="14">Band centre in Hz · Tone and Brightness are separate controls with different scales.</text></g></svg>'


(root / "decay.svg").write_text("\n".join(chart()) + "\n")
for key in keys:
    rows = read(root / f"{key}-spectrum.csv")
    scores = []
    for case in ("neutral", "lead-0.7", "lead-1.1"):
        subset = [r for r in rows if r["case"] == case]
        for frame in ("first", "middle", "late"):
            db = [float(r[frame]) for r in subset]
            scores.append(
                [
                    db[i] - statistics.median(db[i - 10 : i + 11])
                    for i in range(10, 1199)
                ]
            )
    score, hz = max((min(s), 120 + i * 10) for i, s in enumerate(zip(*scores)))
    print(
        key, "strongest persistent local contrast", round(score, 2), "dB at", hz, "Hz"
    )
