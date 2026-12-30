import unittest

from _bootstrap import *  # noqa: F401,F403
from xp_mcp_server.validate import (
    ValidationError,
    validate_keyframes,
    validate_mark,
    validate_orbit,
    validate_time,
)


class TestOrbit(unittest.TestCase):
    def test_minimal(self):
        clean, warnings = validate_orbit({"duration_sec": 12, "radius_m": 45})
        self.assertEqual(clean["duration_sec"], 12.0)
        self.assertEqual(clean["radius_m"], 45.0)
        self.assertEqual(clean["center"], "aircraft")
        self.assertEqual(warnings, [])

    def test_clamps_and_warns(self):
        clean, warnings = validate_orbit({
            "duration_sec": 9999, "radius_m": 1, "elevation_deg": 200,
            "azimuth_rate_deg_s": -500,
        })
        self.assertEqual(clean["duration_sec"], 600.0)
        self.assertEqual(clean["radius_m"], 5.0)
        self.assertEqual(clean["elevation_deg"], 80.0)
        self.assertEqual(clean["azimuth_rate_deg_s"], -90.0)
        self.assertEqual(len(warnings), 4)

    def test_missing_required(self):
        with self.assertRaises(ValidationError):
            validate_orbit({"radius_m": 10})
        with self.assertRaises(ValidationError):
            validate_orbit({"duration_sec": 10})

    def test_bad_type_and_center(self):
        with self.assertRaises(ValidationError):
            validate_orbit({"duration_sec": "12", "radius_m": 10})
        with self.assertRaises(ValidationError):
            validate_orbit({"duration_sec": 10, "radius_m": 10, "center": "moon"})


class TestKeyframes(unittest.TestCase):
    def _frames(self, n=3):
        return [
            {"t": i * 2.0, "pos": [i * 10.0, 5.0, 0.0], "yaw_deg": i * 30}
            for i in range(n)
        ]

    def test_valid(self):
        clean, warnings = validate_keyframes({
            "frames": self._frames(), "easing": "linear", "min_agl_m": 3,
            "hold_last": True,
        })
        self.assertEqual(len(clean["frames"]), 3)
        self.assertEqual(clean["easing"], "linear")
        self.assertEqual(clean["min_agl_m"], 3.0)
        self.assertTrue(clean["hold_last"])
        self.assertEqual(warnings, [])

    def test_structural_errors(self):
        with self.assertRaises(ValidationError):
            validate_keyframes({"frames": [self._frames()[0]]})  # too few
        with self.assertRaises(ValidationError):
            validate_keyframes({"frames": self._frames(65)})     # too many
        frames = self._frames(3)
        frames[2]["t"] = frames[1]["t"]                          # not increasing
        with self.assertRaises(ValidationError):
            validate_keyframes({"frames": frames})
        frames = self._frames(3)
        frames[1]["pos"] = [1, 2]                                # wrong arity
        with self.assertRaises(ValidationError):
            validate_keyframes({"frames": frames})
        with self.assertRaises(ValidationError):
            validate_keyframes({"frames": self._frames(2), "easing": "spring"})
        with self.assertRaises(ValidationError):
            validate_keyframes({"frames": self._frames(2), "hold_last": "yes"})

    def test_roll_clamped(self):
        frames = self._frames(2)
        frames[1]["roll_deg"] = 95
        clean, warnings = validate_keyframes({"frames": frames})
        self.assertEqual(clean["frames"][1]["roll_deg"], 60.0)
        self.assertEqual(len(warnings), 1)

    def test_duration_bounds(self):
        frames = self._frames(2)
        frames[1]["t"] = 0.05
        with self.assertRaises(ValidationError):
            validate_keyframes({"frames": frames})
        frames = self._frames(2)
        frames[1]["t"] = 700
        with self.assertRaises(ValidationError):
            validate_keyframes({"frames": frames})


class TestMisc(unittest.TestCase):
    def test_time(self):
        clean, _ = validate_time({"time_sec": 3600})
        self.assertEqual(clean["time_sec"], 3600.0)
        with self.assertRaises(ValidationError):
            validate_time({"time_sec": 90000})
        with self.assertRaises(ValidationError):
            validate_time({})

    def test_mark(self):
        clean, _ = validate_mark({"name": "S01-推轨"})
        self.assertEqual(clean["name"], "S01-推轨")
        with self.assertRaises(ValidationError):
            validate_mark({"name": ""})
        with self.assertRaises(ValidationError):
            validate_mark({"name": "x" * 121})
        with self.assertRaises(ValidationError):
            validate_mark({})


if __name__ == "__main__":
    unittest.main()
