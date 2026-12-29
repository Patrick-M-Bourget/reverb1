"""Stereo impulse metrics. Input is channels by samples relative to the stimulus."""

import numpy as np
from scipy.signal import butter, sosfilt

BANDS = (63, 125, 250, 500, 1000, 2000, 4000, 8000, 16000)


def db(power):
    return round(10 * np.log10(max(float(power), 1e-20)), 5)


def band(y, sr, hz):
    if not hz:
        return y
    # Narrow the last band if its upper edge reaches Nyquist.
    edges = (hz / np.sqrt(2), min(hz * np.sqrt(2), 0.49 * sr))
    return sosfilt(butter(4, edges, btype="bandpass", fs=sr, output="sos"), y)


def onset(y):
    peak = np.max(abs(y), axis=0)
    hit = np.flatnonzero(peak >= peak.max() * 0.001)
    if not hit.size or not np.isfinite(peak).all() or peak.max() == 0:
        raise ValueError("silent or invalid response")
    return int(hit[0])


def fit(e, sr):
    # Integrate squared samples in ~1 ms bins. Reject low-margin fits.
    count = round(sr * 0.001)
    p = e[: len(e) // count * count].reshape(-1, count).sum(axis=1)
    tail = max(10, len(p) // 10)
    floor = p[-tail:].mean()
    energy = np.cumsum(p[::-1])[::-1]
    margin = db(energy[0] / max(floor * len(p), 1e-30))
    curve = 10 * np.log10(np.maximum(energy, 1e-30) / max(energy[0], 1e-30))
    result = {"margin": margin}
    for name, lo, hi in (("edt", 0, 10), ("t20", 5, 25), ("t30", 5, 35)):
        idx = np.flatnonzero((curve <= -lo) & (curve >= -hi))
        t = r2 = None
        if (
            margin >= hi + 10
            and len(idx) >= 10
            and idx[-1] < len(p) - tail
            and curve[idx[-1]] <= -hi + 1
        ):
            x = idx * count / sr
            y = curve[idx]
            slope, offset = np.polyfit(x, y, 1)
            if slope < 0:
                r2 = round(
                    float(
                        1
                        - np.sum((y - slope * x - offset) ** 2)
                        / np.sum((y - y.mean()) ** 2)
                    ),
                    5,
                )
                if r2 >= 0.9:
                    t = round(float(-60 / slope), 5)
        result[name] = t
        result[name + "_r2"] = r2
    return result


def measure(y, sr):
    start = onset(y)
    y = y[:, start:]
    for hz in (0, *BANDS):
        a = band(y, sr, hz)
        e = np.sum(a * a, axis=0)
        row = {"hz": hz, "onset": start, "peak": db(np.max(e)), "energy": db(e.sum())}
        for key, lo, hi in (
            ("early", 0, 0.08),
            ("body", 0.08, 0.32),
            ("late", 0.32, None),
        ):
            row[key] = db(
                e[round(sr * lo) : None if hi is None else round(sr * hi)].sum()
            )
        yield {**row, **fit(e, sr)}


def spectrum(y, sr):
    """Overlay initial and late spectra, using 100 ms Hann frames at 10 Hz spacing."""
    a = y[:, onset(y) :]
    n = round(sr * 0.1)
    frames = np.lib.stride_tricks.sliding_window_view(a, n, axis=1)[:, :: n // 2, :]
    spec = np.mean(abs(np.fft.rfft(frames * np.hanning(n))) ** 2, axis=0)
    # Mean power density relative to unit impulse energy per Hz.
    power = spec * 2 / (sr * np.sum(np.hanning(n) ** 2))
    for i in range(2, min(2001, power.shape[1])):
        yield {
            "hz": i * 10,
            "first": db(power[:3, i].mean()),
            "middle": db(power[4:7, i].mean()),
            "late": db(power[10:13, i].mean()),
        }
