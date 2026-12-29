"""Phase 6 cases. Ranges are normalized VST3 values."""

from math import log

from matrix import config
from spatial_matrix import BLOCKS, RATES, moves


def ranges(ref):
    m = moves(ref)
    if ref:
        return {
            "space": m["space"],
            "contract": m["space"],
            "expand": ("space", 0.5, 1),
            "character": m["character"],
        }
    return {
        "size": m["size"],
        "shimmer": m["shimmer"],
        "shrink": ("size", 1 / 3, 0),
        "small": ("size", 1 / 3, 0.34),
        "full": ("shimmer", 0, 1),
        "down": ("shimmer", 0, 0.5),
        "double": ("shimmer", 0, 0.5),
        "together": m["size"],
    }


def cases(ref):
    for sr in RATES:
        for block in BLOCKS if sr == 48000 else (512,):
            yield "static", "hold", sr, block
            for name in ranges(ref):
                if (
                    name not in ("size", "shimmer", "space", "character")
                    and block != 512
                ):
                    continue
                for mode in ("hold", "step", "ramp"):
                    yield name, mode, sr, block


def profile(ref, name):
    initial = config("neutral", ref)
    targets = initial.copy()
    changes = []
    if name != "static":
        specs = ranges(ref)
        changes = [specs[name]]
        if name in ("expand", "contract"):
            # Hold nominal Space x Decay Rate at 2.5 s at both endpoints.
            changes.append(
                ("decay_rate", 0.5, 0 if name == "expand" else 0.5 + log(2.5, 16))
            )
        if name == "together":
            changes.append(specs["shimmer"])
        if name in ("down", "double"):
            initial["shimmer_pitch"] = targets["shimmer_pitch"] = float(
                name == "double"
            )
        for k, lo, hi in changes:
            initial[k] = lo
            targets[k] = hi
    return initial, targets, changes
