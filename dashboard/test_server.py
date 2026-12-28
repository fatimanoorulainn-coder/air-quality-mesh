import json, os, sys, unittest
from datetime import datetime, timedelta

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(HERE, "..", "ml")]
import numpy as np
import server, train_forecast as tf

H = timedelta(hours=1)
MODEL = server.load_json("ml", "model.json")


class Tests(unittest.TestCase):
    def test_exact_location_not_published(self):
        pts = server.load_json("dashboard", "locations.example.json")
        out = server.fuzz(pts)
        for p in pts:
            self.assertNotIn(str(p["lat"]), json.dumps(out))
            self.assertLess(abs(out["z1"]["lat"] - p["lat"]), server.GRID)
        self.assertEqual(out, server.fuzz(pts))
        self.assertEqual(list(out["z1"]), ["lat", "lon"])

    def test_aqi_matches_firmware(self):
        self.assertEqual([server.aqi(v) for v in (32, 96.4, 99.5)], [94, 180, 182])

    def test_server_model_matches_training(self):
        v = [80, 90, 100, 110, 120, 130]
        x, _ = tf.fill_short_gaps(np.array(v + [0, 0, 0], dtype=float))
        times = [datetime(2026, 1, 1) + H * i for i in range(9)]
        X = tf.windows(times, x)[0]
        params = [(np.array(W), np.array(b)) for W, b in MODEL]
        want = v[-1] + tf.forward(params, X)[-1][0, 0] * 100
        self.assertAlmostEqual(server.predict(MODEL, v, 5), max(want, 0), places=4)

    def test_forecast_needs_consecutive_data(self):
        t = datetime(2026, 1, 1)
        series = {t + H * i: 50.0 for i in range(6)}
        self.assertIsNotNone(server.forecast(MODEL, series, H))
        del series[t + H * 2]
        self.assertIsNone(server.forecast(MODEL, series, H))

    def test_unfinished_window_is_ignored(self):
        t = datetime(2026, 1, 1)
        series = {t + H * i: 50.0 for i in range(6)}
        want = server.forecast(MODEL, series, H)
        series[t + H * 5 + timedelta(minutes=34, seconds=12)] = 300.0
        self.assertEqual(server.forecast(MODEL, series, H), want)

    def test_long_gaps_stay_empty(self):
        n = float("nan")
        out, filled = tf.fill_short_gaps(np.array([1, n, 3, n, n, n, n, 8]))
        self.assertEqual((out[1], filled), (2, 1))
        self.assertTrue(np.isnan(out[3:7]).all())

    def test_influx_csv(self):
        rows = server.parse_csv(",_time,_value\r\n,a,1\r\n\r\n,_time,_value\r\n,b,2\r\n")
        self.assertEqual([r["_value"] for r in rows], ["1", "2"])


if __name__ == "__main__":
    unittest.main()
