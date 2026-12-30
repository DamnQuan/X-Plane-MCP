"""End-to-end smoke test: fake plugin in-process + ToolRouter tool calls.
Run from repo root: python scripts/smoke_test.py"""

import pathlib
import socket
import subprocess
import sys
import time

ROOT = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "mcp-server"))
sys.path.insert(0, str(ROOT / "scripts"))

from fake_plugin import serve  # noqa: E402
from xp_mcp_server.config import Config  # noqa: E402
from xp_mcp_server.tools import TOOLS, ToolRouter  # noqa: E402


def free_port() -> int:
    s = socket.socket()
    s.bind(("127.0.0.1", 0))
    port = s.getsockname()[1]
    s.close()
    return port


def main() -> int:
    port = free_port()
    proc = subprocess.Popen(
        [sys.executable, str(ROOT / "scripts" / "fake_plugin.py"), "--port", str(port)],
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    time.sleep(0.5)

    config = Config(env={
        "XPMCP_PLUGIN_PORT": str(port),
        "XPMCP_PLUGIN_TIMEOUT": "1.0",
        "XPMCP_PLUGIN_RETRIES": "1",
    })
    router = ToolRouter(config)
    failures = []
    try:
        names = {t["name"] for t in TOOLS}

        def call(name, args):
            payload, is_error = router.call(name, args)
            print(f"[{name}] -> {payload}")
            if is_error:
                failures.append(f"{name}: unexpected error {payload}")
            return payload

        status = call("xp_status", {})
        if status.get("protocol") != 1:
            failures.append(f"protocol version mismatch: {status.get('protocol')}")

        call("xp_camera_take_control", {})
        call("xp_camera_orbit", {"duration_sec": 15, "radius_m": 60,
                                 "elevation_deg": -15, "azimuth_rate_deg_s": 12})
        # Out-of-range input must be clamped, not rejected.
        call("xp_camera_orbit", {"duration_sec": 9999, "radius_m": 2})
        call("xp_camera_keyframe_shot", {"frames": [
            {"t": 0, "pos": [-120, 8, 60], "yaw_deg": 45, "pitch_deg": -10},
            {"t": 4, "pos": [-40, 12, 20], "yaw_deg": 90, "pitch_deg": -14},
            {"t": 9.5, "pos": [30, 10, -30], "yaw_deg": 135},
        ], "easing": "smooth", "min_agl_m": 3})
        call("xp_camera_stop", {})
        call("xp_env_set_time", {"time_sec": 5400})
        call("xp_replay_set_anchor", {})
        call("xp_shot_mark", {"name": "S01-推轨入场"})
        # OBS not configured -> this tool must fail explicitly, not silently.
        payload, is_error = router.call("xp_record_start", {"shot_name": "S02"})
        if not is_error:
            failures.append("xp_record_start should fail without OBS config")
        print("tool count:", len(names))
    finally:
        router.close()
        proc.terminate()

    if failures:
        print("\nSMOKE FAILED:")
        for f in failures:
            print(" -", f)
        return 1
    print("\nSMOKE OK")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
