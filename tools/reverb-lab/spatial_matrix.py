"""Phase 5 conditions. No commercial software needed to enumerate them."""

from math import log

from matrix import config

RATES = (44100, 48000, 96000)
BLOCKS = (64, 512, 1024)


def profiles(ref):
    yield "neutral", config("neutral", ref)
    yield "musical", config("musical", ref)
    yield "short", config("neutral", ref, d=0.25)
    for i, name in enumerate(
        ("Modern", "Vintage", "Plate") if ref else ("Room", "Chamber", "Hall", "Plate")
    ):
        yield name, config("neutral", ref, space=i)
    if not ref:
        for i in (0.5, 1.5, 2.5):
            yield f"morph-{i}", config("neutral", ref, space=i)
        for x in (0.5, 2):
            yield f"size-{x}", config("neutral", ref) | {"size": (x - 0.5) / 1.5}
    for x in (0.4, 0.8, 1):
        yield f"distance-{x}", config("neutral", ref, distance=x)
    for x in (0.3, 0.6, 1):
        yield f"character-{x}", config("neutral", ref, character=x)
    for x in (0, 50, 120) if ref else (0, 50, 120, 150):
        yield (
            f"width-{x}",
            config("neutral", ref)
            | ({"stereo_width": x / 120} if ref else {"width": x / 150}),
        )
    yield "pre-20", config("neutral", ref, pre=20)


def static_cases(ref):
    for name, a in profiles(ref):
        for rate in (
            RATES
            if name in ("neutral", "musical", "short", "width-0", "pre-20")
            else (48000,)
        ):
            yield name, a, rate, "same", 0.5
            if rate == 48000:
                if name in (
                    "neutral",
                    "musical",
                    "short",
                    "width-0",
                    "width-50",
                    "width-120",
                    "distance-1",
                    "character-1",
                    "Plate",
                ):
                    for route in ("L", "R", "opposite", "noise"):
                        yield name, a, rate, route, 0.5
                if name in ("neutral", "musical", "character-1", "distance-1"):
                    for lead in (0.7, 1.1):
                        yield name, a, rate, "same", lead


def moves(ref):
    # (host parameter, start, far end), in normalized units.
    return {
        "width": ("stereo_width", 100 / 120, 0) if ref else ("width", 100 / 150, 0),
        "distance": ("distance", 0, 1),
        "threshold": ("distance", 0, 0.0001),
        "interior": ("distance", 0.0001, 0.0002),
        "reverse": ("distance", 0.0001, 0),
        "above": ("distance", 0.01, 1),
        "character": ("character", 0, 1),
        "predelay": ("predelay", 0, 37 / 60)
        if ref
        else ("pre_delay_ms", 0, (100 / 500) ** 0.5),
        "decay": ("decay_rate", 0.5, 0)
        if ref
        else ("decay_s", log(2.5 / 0.2, 100), log(0.625 / 0.2, 100)),
        "tone": ("brightness", 0.5, 0) if ref else ("tone_hz", 1, 0),
        **(
            {
                "space": ("space", 0.5, 0.25),
                "style": ("style", 0, 1),
                "freeze": ("freeze", 0, 1),
            }
            if ref
            else {
                "space": ("space", 2 / 3, 0),
                "size": ("size", 1 / 3, 1),
                "shimmer": ("shimmer", 0, 0.5),
                "short": ("decay_s", log(2.5 / 0.2, 100), 0),
                "infinite": ("decay_s", log(2.5 / 0.2, 100), 1),
                "high": ("high_decay_x", 1, 0),
                "low": ("low_decay_x", 0.5, 1),
            }
        ),
    }


def events(ref):
    for k in ["static", *moves(ref), "combined", "except-distance"]:
        for mode in (
            ["hold"]
            if k == "static"
            else ["step"]
            if k in ("style", "freeze", "infinite")
            else ["step", "ramp"]
        ):
            for rate in RATES:
                for block in BLOCKS if rate == 48000 else (512,):
                    yield k, mode, rate, block
