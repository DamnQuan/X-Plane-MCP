import math
import unittest

from _bootstrap import *  # noqa: F401,F403
from xp_mcp_server.presets import PRESETS, build_preset
from xp_mcp_server.validate import ValidationError, validate_keyframes, validate_orbit

STATUS = {
    "aircraft": {
        "x": 1000.0, "y": 500.0, "z": 2000.0,
        "pitch_deg": 0.0, "roll_deg": 0.0, "heading_deg": 90.0,  # facing east
    }
}


def _yaw_deg(dx, dz):
    return math.degrees(math.atan2(dx, -dz)) if (dx or dz) else 0.0


class TestPresets(unittest.TestCase):
    def _build(self, preset, **kw):
        return build_preset(preset, STATUS, kw)

    def test_all_presets_validate(self):
        for preset in PRESETS:
            method, params, warnings = self._build(preset)
            self.assertIn(method, ("camera.keyframe.play", "camera.orbit"))
            if method == "camera.keyframe.play":
                clean, w = validate_keyframes(params)
            else:
                clean, w = validate_orbit(params)
            self.assertEqual(warnings + w, [], preset)

    def test_hitchcock_subject_size_constant(self):
        _, params, _ = self._build("hitchcock_zoom")
        f0, f1 = params["frames"]
        # zoom/radius must be equal: subject angular size constant.
        r0 = math.dist(f0["pos"], [1000.0, 500.0, 2000.0])
        r1 = math.dist(f1["pos"], [1000.0, 500.0, 2000.0])
        self.assertAlmostEqual(f0["zoom"] / r0, f1["zoom"] / r1, places=3)
        self.assertAlmostEqual(f1["zoom"], 0.25, places=3)

    def test_look_at_frames_face_aircraft(self):
        for preset in ("crane_reveal", "dutch_orbit", "hitchcock_zoom", "crash_push_in"):
            _, params, _ = self._build(preset)
            for f in params["frames"]:
                expected = _yaw_deg(1000.0 - f["pos"][0], 2000.0 - f["pos"][2])
                diff = (f["yaw_deg"] - expected + 180.0) % 360.0 - 180.0
                self.assertAlmostEqual(diff, 0.0, delta=0.5, msg=preset)

    def test_whip_pan_sweep(self):
        _, params, _ = self._build("whip_pan", sweep_deg=200)
        f = params["frames"]
        sweep = f[1]["yaw_deg"] - f[0]["yaw_deg"]
        self.assertAlmostEqual(sweep, 200.0, delta=1.0)

    def test_dutch_orbit_roll(self):
        _, params, _ = self._build("dutch_orbit", roll_deg=-30)
        for f in params["frames"]:
            self.assertEqual(f["roll_deg"], -30.0)

    def test_scale_multiplies_distance(self):
        _, p1, _ = self._build("crash_push_in")
        _, p2, _ = self._build("crash_push_in", scale=2.0)
        d1 = math.dist(p1["frames"][0]["pos"], [1000.0, 500.0, 2000.0])
        d2 = math.dist(p2["frames"][0]["pos"], [1000.0, 500.0, 2000.0])
        self.assertAlmostEqual(d2, d1 * 2.0, delta=1.0)

    def test_duration_override(self):
        _, params, _ = self._build("crane_reveal", duration_sec=20.0)
        self.assertAlmostEqual(params["frames"][-1]["t"], 20.0)

    def test_heading_aware(self):
        # Aircraft facing north (heading 0): push-in should come from the
        # front-right quadrant, i.e. positive x (east) and negative z (north).
        status = dict(STATUS)
        status["aircraft"] = dict(STATUS["aircraft"], heading_deg=0.0)
        _, params, _ = build_preset("crash_push_in", status, {})
        pos = params["frames"][0]["pos"]
        self.assertGreater(pos[0], 1000.0)
        self.assertLess(pos[2], 2000.0)

    def test_unknown_preset_and_bad_params(self):
        with self.assertRaises(ValidationError):
            self._build("michael_bay")
        with self.assertRaises(ValidationError):
            self._build("hitchcock_zoom", scale=0.01)
        with self.assertRaises(ValidationError):
            self._build("whip_pan", sweep_deg=1000)
        with self.assertRaises(ValidationError):
            self._build("dutch_orbit", roll_deg=90)


if __name__ == "__main__":
    unittest.main()
