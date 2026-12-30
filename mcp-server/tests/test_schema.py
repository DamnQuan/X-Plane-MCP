"""Schema cross-check: tool schemas exist for all protocol methods they
forward, and validation limits match protocol/protocol.json."""

import json
import pathlib
import unittest

from _bootstrap import *  # noqa: F401,F403
from xp_mcp_server import tools as tools_mod
from xp_mcp_server import validate as val

ROOT = pathlib.Path(__file__).resolve().parents[2]


class TestSchemaConsistency(unittest.TestCase):
    def test_tool_names_unique(self):
        names = [t["name"] for t in tools_mod.TOOLS]
        self.assertEqual(len(names), len(set(names)))

    def test_forwarded_methods_exist_in_protocol(self):
        protocol = json.loads((ROOT / "protocol" / "protocol.json").read_text(encoding="utf-8"))
        methods = set(protocol["methods"])
        # Methods the router forwards to the plugin.
        forwarded = {
            "status.query", "camera.take_control", "camera.release_control",
            "camera.stop", "camera.orbit", "camera.keyframe.play",
            "env.set_time", "replay.set_anchor", "replay.get_anchor", "shot.mark",
        }
        self.assertTrue(forwarded.issubset(methods), forwarded - methods)

    def test_limits_match_protocol_json(self):
        protocol = json.loads((ROOT / "protocol" / "protocol.json").read_text(encoding="utf-8"))
        limits = protocol["limits"]
        for key, (lo, hi) in val.ORBIT_LIMITS.items():
            plo, phi = limits["orbit"][key]
            self.assertEqual((lo, hi), (plo, phi), key)
        kf = limits["keyframe"]
        self.assertEqual(val.KEYFRAME_LIMITS["frame_count"], tuple(kf["frame_count"]))
        self.assertEqual(val.KEYFRAME_LIMITS["duration_sec"], tuple(kf["duration_sec"]))
        self.assertEqual(val.KEYFRAME_LIMITS["roll_deg"], tuple(kf["roll_deg"]))
        self.assertEqual(val.KEYFRAME_LIMITS["min_agl_m"], tuple(kf["min_agl_m"]))
        self.assertEqual((0.0, val.TIME_OF_DAY_MAX), tuple(limits["env_time_sec"]))
        self.assertEqual((1, val.MARK_NAME_MAX), tuple(limits["shot_mark_name_len"]))

    def test_protocol_version_matches(self):
        protocol = json.loads((ROOT / "protocol" / "protocol.json").read_text(encoding="utf-8"))
        self.assertEqual(protocol["protocol_version"], tools_mod.PROTOCOL_VERSION)


if __name__ == "__main__":
    unittest.main()
