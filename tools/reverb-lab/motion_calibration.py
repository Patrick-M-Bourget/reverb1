"""Synthetic positive and negative controls for the phase 6 diagnostic."""

import unittest

import numpy as np
from scipy.signal import chirp

from motion_metrics import departure, gain_images, metrics, sensitivity
from spatial import stream_metrics
from spatial_matrix import RATES


class MotionCalibration(unittest.TestCase):
    def test_continuous_pitch(self):
        for sr in RATES:
            t = np.arange(4 * sr) / sr
            for x in (np.sin(2 * np.pi * 880 * t), chirp(t, 440, 4, 2200)):
                y = np.tile(0.125 * x, (2, 1))
                a = metrics(y, sr, [])
                self.assertLess(a["active_isolated"], -70)
                self.assertLess(a["tail_isolated"], -70)
                self.assertGreater(a["upper_db"], -1)

    def test_original_screen_flags_clean_octave(self):
        sr = 48000
        y = np.tile(0.125 * np.sin(2 * np.pi * 880 * np.arange(8 * sr) / sr), (2, 1))
        self.assertAlmostEqual(
            stream_metrics("octave", "hold", sr, 512, y, [])["sharpness"], 4, delta=0.01
        )

    def test_update_images(self):
        for sr in RATES:
            t = np.arange(sr) / sr
            carrier = np.sin(2 * np.pi * 440 * t)
            y = np.tile(0.125 * carrier, (2, 1))
            self.assertLess(max(gain_images(y, sr).values()), -130)
            # A 2% amplitude modulation adds two sidebands with 1% of the carrier amplitude.
            y[1] *= 1 + 0.02 * np.cos(2 * np.pi * (sr / 16) * t)
            bands = gain_images(y, sr)
            for side in ("lower", "upper"):
                self.assertAlmostEqual(bands["image_1_" + side], -58.06, delta=1.5)
                self.assertLess(bands["image_2_" + side], -130)

    def test_injected_edges(self):
        for sr in RATES:
            y = np.zeros((2, 4 * sr))
            j = sr
            y[1, j] = 0.01
            y[0, 3 * j :] = 0.01
            a = metrics(y, sr, [j, 3 * j])
            self.assertAlmostEqual(a["active_isolated"], -40)
            self.assertAlmostEqual(a["active_at_ms"], 1000)
            self.assertAlmostEqual(a["tail_isolated"], -46.0206, places=3)
            self.assertAlmostEqual(a["curve_gap_ms"], 0)

    def test_delayed_spike(self):
        sr = 48000
        y = np.zeros((2, 4 * sr))
        y[0, sr + 960] = 0.001
        a = metrics(y, sr, [sr])
        self.assertAlmostEqual(a["active_isolated"], -60)
        self.assertLess(a["active_edge"], -100)
        self.assertAlmostEqual(a["curve_gap_ms"], 20)
        self.assertAlmostEqual(departure(y, 0 * y, sr, [sr])["departure_ms"], 20)

    def test_sensitivity_does_not_change_capture(self):
        y = np.zeros((2, 4 * 48000))
        self.assertEqual(sum(sensitivity(y, 48000, []).values()), 4)
        self.assertFalse(y.any())


if __name__ == "__main__":
    unittest.main()
