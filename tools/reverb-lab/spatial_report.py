"""Plot the 48 kHz dual-mono comparison from the saved field tables."""

import sys
from pathlib import Path

from check import read


def plot(root):
    svg = [
        '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 920 340" font-family="sans-serif" font-size="14" fill="#213249">',
        '<rect width="100%" height="100%" fill="#fafbfd"/>',
    ]

    def label(x, y, s, anchor="middle", fill="#213249"):
        svg.append(
            f'<text x="{x}" y="{y}" text-anchor="{anchor}" fill="{fill}">{s}</text>'
        )

    def line(points, color, width):
        xy = " ".join(f"{x:.2f},{y:.2f}" for x, y in points)
        svg.append(
            f'<polyline points="{xy}" fill="none" stroke="{color}" stroke-width="{width}"/>'
        )

    for left, title, xmax, xticks, low, yticks in [
        (
            60,
            "Echo density · ms from onset",
            500,
            range(0, 501, 100),
            0,
            [0, 0.35, 0.7, 1, 1.2],
        ),
        (
            520,
            "L/R correlation · Width (%)",
            150,
            [0, 50, 100, 120, 150],
            -0.5,
            [-0.5, 0, 0.5, 1],
        ),
    ]:
        label(left + 175, 62, title)

        def point(x, y, left=left, xmax=xmax, low=low, top=yticks[-1]):
            return left + 350 * x / xmax, 280 - 190 * (y - low) / (top - low)

        for y in yticks:
            label(left - 10, point(0, y)[1] + 5, y, "end")
            line([point(0, y), point(xmax, y)], "#c7d3de", 1)
        for x in xticks:
            label(point(x, 0)[0], 304, x)
        for i, (key, name, color) in enumerate(
            [
                ("reverb1", "reverb1 Hall", "#007771"),
                ("pro-r", "Pro-R 2 Modern", "#ba4b19"),
            ]
        ):
            rows = {
                r["profile"]: r
                for r in read(root / f"{key}-field.csv")
                if r["rate"] == "48000" and r["route"] == "same" and r["lead"] == "0.5"
            }
            if xmax == 500:
                x = 295 + i * 175
                line([(x, 24), (x + 25, 24)], color, 4)
                label(x + 32, 29, name, "start", color)
                line(
                    [
                        point(j + 10, float(rows["neutral"][f"dense_{j}"]))
                        for j in range(0, 500, 20)
                    ],
                    color,
                    2.5,
                )
            else:
                pts = [
                    point(
                        j,
                        float(
                            rows["neutral" if j == 100 else f"width-{j}"]["all_corr"]
                        ),
                    )
                    for j in xticks
                    if j <= 120 or i == 0
                ]
                line(pts, color, 2)
                for x, y in pts:
                    svg.append(
                        f'<circle cx="{x}" cy="{y}" r="{5 - i * 2}" fill="{color}"/>'
                    )
    svg.append("</svg>")
    (root / "spatial.svg").write_text("\n".join(svg) + "\n")


if __name__ == "__main__":
    plot(Path(sys.argv[1] if len(sys.argv) > 1 else "phase5"))
