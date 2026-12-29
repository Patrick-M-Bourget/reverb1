"""Optional cross-check of the historical REAPER pair before the stepped tones."""

import csv
import sys
from pathlib import Path

import soundfile as sf

from analysis import measure

rows = []
for idx in (11, 12):
    y, sr = sf.read(Path(sys.argv[1]) / f"pair{idx}.wav", start=24000, stop=240000)
    if sr != 48000 or y.shape != (216000, 2):
        raise ValueError("Expected the original 48 kHz stereo audit")
    for row in measure(y.T / 0.5, sr):
        rows.append(dict(pair=idx, **row))
with Path(sys.argv[2]).open("w") as f:
    w = csv.DictWriter(f, fieldnames=rows[0], lineterminator="\n")
    w.writeheader()
    w.writerows(rows)
