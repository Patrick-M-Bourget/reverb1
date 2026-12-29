"""Separate curvature, local pitch content and isolated sample edges."""

import numpy as np
from scipy.ndimage import maximum_filter1d

from analysis import db


def edges(y, sr):
    # Central fourth difference. A single-sample impulse has unit peak gain.
    q = np.zeros_like(y, dtype=float)
    q[:, 2:-2] = abs(np.diff(y, n=4, axis=1)) / 6
    gap = round(sr * 0.00025)
    width = round(sr * 0.002)
    local = maximum_filter1d(q, size=2 * width + 1, axis=1)
    offset = gap + width
    neighbors = np.maximum(
        np.roll(local, -offset, axis=1), np.roll(local, offset, axis=1)
    )
    return q, q / np.maximum(neighbors, 1e-10)


def metrics(y, sr, updates):
    start, stop = round(0.5 * sr), round(2.4 * sr)
    t = y[:, start:stop]
    d = abs(np.diff(t, n=2, axis=1)) / np.maximum(
        abs(t).max(axis=1, keepdims=True), 1e-12
    )
    ch, i = np.unravel_index(d.argmax(), d.shape)
    center = start + i + 1
    w = round(sr * 0.02)
    segment = y[ch, center - w : center + w]
    power = abs(np.fft.rfft(segment * np.hanning(2 * w))) ** 2
    hz = np.fft.rfftfreq(2 * w, 1 / sr)
    q, ratio = edges(y[:, : round(3.55 * sr)], sr)
    updates = np.asarray(updates, dtype=int)
    result = {
        "curve_ms": center * 1000 / sr,
        "curve_gap_ms": min(abs(updates - center)) * 1000 / sr
        if len(updates)
        else None,
        "upper_db": db(power[hz > 660].sum() / max(power.sum(), 1e-20)),
        "upper_hz": hz[hz > 660][power[hz > 660].argmax()],
    }
    for name, a, b in (
        ("active", start, stop),
        ("tail", round(2.55 * sr), round(3.5 * sr)),
    ):
        hits = updates[(updates >= a) & (updates < b)]
        v = q[:, a:b]
        isolated = ratio[:, a:b] >= 4
        peak = np.where(isolated, v, 0)
        col = peak.max(axis=0).argmax() + a
        result[name + "_contrast"] = db(ratio[:, a:b].max() ** 2)
        result[name + "_hf"] = db(v.max() ** 2)
        result[name + "_isolated"] = db(peak.max() ** 2)
        result[name + "_at_ms"] = col * 1000 / sr if peak.max() else None
        if len(hits):
            indices = hits[:, None] + np.arange(-2, 2)
            result[name + "_edge"] = db(q[:, indices].max() ** 2)
        else:
            result[name + "_edge"] = None
    return result


def departure(y, baseline, sr, updates):
    """Compare the first move with a synchronized neutral render."""
    result = {"pre_delta": None, "first_delta": None, "departure_ms": None}
    if len(updates):
        j = updates[0]
        diff = np.max(abs(y - baseline), axis=0)
        changed = np.flatnonzero(diff[j:] > 1e-6)
        result.update(
            pre_delta=db(diff[:j].max() ** 2),
            first_delta=db(diff[j] ** 2),
            departure_ms=changed[0] * 1000 / sr if len(changed) else None,
        )
    return result


def sensitivity(y, sr, updates):
    """Probe detection limits on copies. Never feed the injection into the plugin."""
    result = {}
    for band, time in (("active", 0.75), ("tail", 2.6)):
        j = next((i for i in updates if i >= time * sr), round(time * sr))
        radius = round(sr * 0.01)
        for level in (40, 60):
            excerpt = y[:, j - radius : j + radius].copy()
            excerpt[:, radius] += 10 ** (-level / 20)
            q, ratio = edges(excerpt, sr)
            result[f"{band}_detect_{level}"] = int(
                np.any((q[:, radius] >= 10 ** (-70 / 20)) & (ratio[:, radius] >= 4))
            )
    return result


def gain_images(y, sr):
    """Peak Hann-corrected amplitude around the first two gain update images."""
    start, stop = round(0.76 * sr), round(0.90 * sr)
    frame = y[:, start:stop]
    window = np.hanning(frame.shape[1])
    spectrum = abs(np.fft.rfft(frame * window, axis=1)) * 2 / window.sum()
    hz = np.fft.rfftfreq(len(window), 1 / sr)
    result = {}
    for harmonic in (1, 2):
        center = harmonic * sr / 16
        for side, offset in (("lower", -440), ("upper", 440)):
            band = abs(hz - (center + offset)) <= 80
            result[f"image_{harmonic}_{side}"] = db(spectrum[:, band].max() ** 2)
    return result
