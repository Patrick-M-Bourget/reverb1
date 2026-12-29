"""Shared case definitions, free of VST and DSP dependencies."""

from math import log


def cases(ref):
    for sr in (48000, 44100, 96000):
        for name in ("historical", "factory", "neutral", "musical"):
            yield name, sr, {}
        yield "unmatched", sr, {}
        for lead in (0.7, 1.1):
            yield f"musical-{lead}", sr, {"lead": lead}
        for d in (0.25, 0.5, 1, 5, 8, 15):
            yield f"decay-{d}", sr, {"d": d}
        for key, value in (("low", 2), ("high", 0.5), ("tone", 7000), ("post", 1)):
            yield f"{key}-{value}", sr, {key: value}
        if not ref:
            for d in (0.25, 2.5):
                yield f"far-{d}", sr, {"distance": 1, "d": d}
    for i, name in enumerate(
        ("Modern", "Vintage", "Plate") if ref else ("Room", "Chamber", "Hall", "Plate")
    ):
        for d in (0.5, 2.5, 8):
            yield f"{name}-{d}", 48000, {"space": i, "d": d}
    for key, values in {
        "pre": [10, 20, 50, 100],
        "distance": [0.4, 1],
        "character": [0.3, 1],
        "block": [64, 1024],
        "lead": [0.7, 1.1],
        "route": ["R", "same", "opposite", "noise"],
        "amp": [0.001, 0.01, 1],
    }.items():
        for v in values:
            yield f"{key}-{v}", 48000, {key: v}
    if ref:
        for k in ("decay", "post", "both"):
            yield f"startup-eq-{k}", 48000, {"eq": k}
        for v in (0.5, 2):
            yield f"rate-{v}", 48000, {"factor": v}
    else:
        for k, kw in {
            "low-half": {"low": 0.5},
            "low-x100": {"low": 2, "lf": 100},
            "low-x500": {"low": 2, "lf": 500},
            "high-x2k": {"high": 0.5, "hf": 2000},
            "high-x8k": {"high": 0.5, "hf": 8000},
            "high-min": {"high": 0.2},
            "tone-min": {"tone": 1000},
            "tone-high": {"tone": 7000, "high": 0.5},
            "lowcut": {"cut": 1},
            "extremes": {"low": 2, "high": 0.2, "tone": 7000},
            "mid-room": {"space": 0.5},
            "mid-chamber": {"space": 1.5},
            "mid-hall": {"space": 2.5},
        }.items():
            yield k, 48000, kw


def config(
    name,
    ref,
    d=2.5,
    space=None,
    pre=0,
    low=1,
    high=1,
    lf=250,
    hf=4000,
    cut=0,
    tone=20000,
    distance=0,
    character=0,
    post=0,
    eq="",
    factor=1,
    **rest,
):
    if name == "factory":
        return {}
    if name == "historical":
        return (
            {"mix": 1, "predelay": 0.33331298828125}
            if ref
            else {"mix": 1, "decay_s": 0.548828125}
        )
    if name.startswith("musical") or name == "unmatched":
        pre = 20
        distance = 0.4
        character = 0.3
    if name.startswith("musical") and ref:
        factor = 0.9
    a = {"mix": 1, "distance": distance, "character": character}
    if ref:
        a.update(
            style=0 if space is None else space / 2,
            stereo_width=100 / 120,
            predelay={0: 0, 10: 0.25, 20: 1 / 3, 50: 0.5, 100: 37 / 60}[pre],
            space={0.25: 0, 0.5: 0, 1: 0.25, 2.5: 0.5, 5: 1, 8: 1, 15: 1}[d],
            decay_rate=0.5
            + log(factor * d / (0.2 if d < 1 else 10 if d >= 5 else d), 16),
            brightness={7000: 0.25, 20000: 0.5}[tone],
        )
        for kind in ("decay", "post"):
            for i in range(1, 7):
                if eq not in (kind, "both"):
                    a[f"{kind}_eq_band_{i}_used"] = 0
        if post:
            a.update(post_eq_band_1_used=1, post_eq_band_1_enabled=1)
        if low != 1 or high != 1:
            a.update(
                decay_eq_band_1_used=1,
                decay_eq_band_1_enabled=1,
                decay_eq_band_1_frequency=log((250 if low != 1 else 4000) / 10, 3000),
                decay_eq_band_1_rate=0.75 + log(low * high, 16),
                decay_eq_band_1_shape=1 / 3 if low != 1 else 2 / 3,
            )
    else:
        a.update(
            space=(2 if space is None else space) / 3,
            decay_s=log(d / 0.2, 100),
            pre_delay_ms=(pre / 500) ** 0.5,
            low_decay_x=log(low / 0.5, 4),
            high_decay_x=log(high / 0.2, 5),
            low_decay_frequency_hz=log(lf / 50, 20),
            high_decay_frequency_hz=log(hf / 1000, 16),
            low_cut_hz=0.35436764 if cut else 0,
            tone_hz=log(tone / 1000, 20),
        )
        if name.startswith("musical"):
            a.update(
                band_2_in_use=1,
                band_2_shape=1 / 3,
                band_2_frequency_hz=log(400, 3000),
                band_2_gain_db=0.5 - 7 / 60,
                band_2_q=log(0.707 / 0.025, 1600),
            )
        if post:
            a.update(
                band_2_in_use=1,
                band_2_frequency_hz=log(200, 3000),
                band_2_gain_db=0.5 - 2 / 60,
                band_2_q=0.5 + log(2, 1600),
            )
    return a
