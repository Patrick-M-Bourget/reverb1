"""Validate estimators without any plugin installed."""

import unittest

import numpy as np

from analysis import fit, measure, onset

SR = 48000
T = np.arange(SR * 4) / SR


def decay(seconds):
    return 10 ** (-3 * T / seconds)


class Calibration(unittest.TestCase):
    def test_decay(self):
        for seconds in (0.25, 1, 2.5):
            row = fit(decay(seconds) ** 2, SR)
            for field in ("edt", "t20", "t30"):
                self.assertAlmostEqual(row[field] / seconds, 1, delta=0.01)

    def test_bands(self):
        x = sum(
            decay(s) * np.sin(2 * np.pi * f * T) for s, f in ((0.8, 250), (2, 4000))
        )
        rows = {r["hz"]: r for r in measure(x[None, :], SR)}
        for hz, s in ((250, 0.8), (4000, 2)):
            self.assertAlmostEqual(rows[hz]["t30"] / s, 1, delta=0.03)

    def test_delay_and_reflections(self):
        x = np.zeros((2, len(T)))
        x[1, 960] = 1
        x[0, 1920] = 0.5
        x[1, 5760:] = decay(1)[:-5760] * 0.002
        self.assertEqual(onset(x), 960)
        row = next(measure(x, SR))
        self.assertAlmostEqual(row["early"], 10 * np.log10(1.25), places=4)
        self.assertGreater(row["body"], row["late"])
        self.assertLess(row["late"], 0)

    def test_invalid(self):
        rng = np.random.default_rng(12)
        for x in (decay(2)[: SR // 2], decay(2) + rng.normal(0, 0.01, len(T))):
            self.assertIsNone(fit(x * x, SR)["t20"])
        for x in (np.zeros((2, 8)), np.full((2, 8), np.nan)):
            with self.assertRaises(ValueError):
                onset(x)

    def test_modulated(self):
        estimates = [
            fit((decay(2) * (1 + 0.1 * np.sin(2 * np.pi * 5 * T + phase))) ** 2, SR)[
                "t30"
            ]
            for phase in (0, 1, 2)
        ]
        self.assertLess(np.ptp(estimates), 0.04)
        self.assertAlmostEqual(np.mean(estimates), 2, delta=0.02)


if __name__ == "__main__":
    unittest.main()
