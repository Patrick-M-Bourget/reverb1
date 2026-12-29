"""Synthetic checks independent of VST3 loading."""

import unittest

import numpy as np

from spatial import density, describe, field, position

SR = 48000


class SpatialCalibration(unittest.TestCase):
    def test_mono_and_polarity(self):
        x = np.ones((2, SR // 10))
        mono = field(x, SR)
        self.assertEqual((mono["fold"], mono["side"], mono["corr"]), (0, -200, 1))
        x[1] *= -1
        anti = field(x, SR)
        self.assertEqual((anti["fold"], anti["side"], anti["corr"]), (-200, 0, -1))
        x[1] = 0
        self.assertAlmostEqual(field(x, SR)["fold"], -3.0103)
        self.assertIsNone(field(x, SR)["corr"])

    def test_lag_limit(self):
        x = np.zeros((2, SR // 10))
        x[0, 100] = x[1, 148] = 1
        self.assertEqual(field(x, SR)["corr"], 0)
        self.assertAlmostEqual(field(x, SR)["lag_corr"], 1)
        x[1] = np.roll(x[1], 1)
        self.assertAlmostEqual(field(x, SR)["lag_corr"], 0)

    def test_density(self):
        x = np.random.default_rng(157).normal(size=(2, SR))
        self.assertAlmostEqual(density(x, SR).mean(), 1, delta=0.02)
        x[:] = 0
        self.assertEqual(density(x, SR).max(), 0)
        x[0, 0] = 1
        self.assertAlmostEqual(density(x, SR)[0], 1 / (960 * 0.3173105), places=6)

    def test_arrivals(self):
        x = np.zeros((2, 2 * SR))
        x[0, 960] = 0.5
        x[1, 1440] = 1
        x[0, 960 + round(0.08 * SR)] = 0.25
        r = describe(x, SR, False)
        self.assertEqual(
            (r["onset"], r["right"], r["strongest"], r["clusters"]),
            (960, 1440, 1440, 2),
        )
        self.assertAlmostEqual(r["c80"], 10 * np.log10(20), places=4)
        self.assertIsNone(r["dense_ms"])
        with self.assertRaises(ValueError):
            describe(x * 0, SR, False)

    def test_controls_restore(self):
        for mode in ("step", "ramp"):
            self.assertEqual(position(0.5, mode), 0)
            self.assertEqual(position(1.0, mode), 1 if mode == "step" else 0.5)
            self.assertEqual(position(2.8, mode), 1)
            self.assertEqual(position(3.1, mode), 0)


if __name__ == "__main__":
    unittest.main()
