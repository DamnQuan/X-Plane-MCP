"""MCP tool definitions and handlers. Validation happens here; the plugin
receives only protocol-valid params. Handlers return (payload dict, is_error)."""

import json

from .config import Config
from .plugin_client import PluginClient, PluginError
from .validate import (
    ValidationError,
    validate_keyframes,
    validate_mark,
    validate_orbit,
    validate_time,
)

PROTOCOL_VERSION = 1


def _schema(props: dict, required: list) -> dict:
    return {
        "type": "object",
        "properties": props,
        "required": required,
        "additionalProperties": False,
    }


_KEYFRAME_FRAME = {
    "type": "object",
    "properties": {
        "t": {"type": "number", "description": "Time offset in seconds, strictly increasing"},
        "pos": {
            "type": "array",
            "items": {"type": "number"},
            "minItems": 3,
            "maxItems": 3,
            "description": "[x, y, z] meters in X-Plane local scenery coordinates",
        },
        "yaw_deg": {"type": "number"},
        "pitch_deg": {"type": "number"},
        "roll_deg": {"type": "number"},
    },
    "required": ["t", "pos"],
    "additionalProperties": False,
}


TOOLS = [
    {
        "name": "xp_status",
        "description": (
            "Query X-Plane status: aircraft position/attitude, AGL, sim time, "
            "camera control state. Use before planning camera shots."
        ),
        "inputSchema": _schema({}, []),
    },
    {
        "name": "xp_camera_take_control",
        "description": "Take over the external camera via the plugin.",
        "inputSchema": _schema({}, []),
    },
    {
        "name": "xp_camera_release_control",
        "description": "Release the camera and stop any running motion.",
        "inputSchema": _schema({}, []),
    },
    {
        "name": "xp_camera_stop",
        "description": "Abort the current orbit/keyframe motion and release the camera.",
        "inputSchema": _schema({}, []),
    },
    {
        "name": "xp_camera_orbit",
        "description": (
            "Orbit shot around the aircraft (or a replay anchor). High-level intent: "
            "duration, radius, elevation, azimuth rate. Not per-frame coordinates."
        ),
        "inputSchema": _schema(
            {
                "duration_sec": {"type": "number", "description": "0.5..600 s"},
                "radius_m": {"type": "number", "description": "5..5000 m"},
                "elevation_deg": {"type": "number", "description": "-80..80"},
                "height_offset_m": {"type": "number", "description": "-2000..2000"},
                "azimuth_start_deg": {"type": "number", "description": "-360..360"},
                "azimuth_rate_deg_s": {"type": "number", "description": "-90..90"},
                "center": {
                    "type": "string",
                    "enum": ["aircraft", "anchor"],
                    "description": "Orbit target: follow aircraft or fixed replay anchor",
                },
            },
            ["duration_sec", "radius_m"],
        ),
    },
    {
        "name": "xp_camera_keyframe_shot",
        "description": (
            "Spline camera shot through 2..64 waypoints (Catmull-Rom). Waypoints are "
            "broad poses; the plugin interpolates and clamps AGL."
        ),
        "inputSchema": _schema(
            {
                "frames": {"type": "array", "items": _KEYFRAME_FRAME},
                "easing": {"type": "string", "enum": ["linear", "smooth"]},
                "min_agl_m": {"type": "number", "description": "Terrain clearance floor, 0..100"},
                "hold_last": {"type": "boolean", "description": "Stay on the last pose when done"},
            },
            ["frames"],
        ),
    },
    {
        "name": "xp_camera_preset",
        "description": (
            "Director-technique preset shots, generated from the aircraft's current "
            "position/heading and played as validated spline shots. Assumes the aircraft "
            "is stationary or slow-moving. Presets: hitchcock_zoom (Vertigo dolly zoom, "
            "background distorts while subject size stays constant), crash_push_in "
            "(Scorsese rapid push-in), crane_reveal (low close-up rising to epic wide), "
            "whip_pan (fast pan transition), dutch_orbit (tilted-horizon orbit), "
            "low_chase (low-angle chase orbit)."
        ),
        "inputSchema": _schema(
            {
                "preset": {"type": "string", "enum": [
                    "hitchcock_zoom", "crash_push_in", "crane_reveal",
                    "whip_pan", "dutch_orbit", "low_chase"]},
                "duration_sec": {"type": "number", "description": "Override preset duration, 0.5..600"},
                "scale": {"type": "number", "description": "Distance scale multiplier, 0.1..20, default 1.0"},
                "roll_deg": {"type": "number", "description": "dutch_orbit only: camera roll, -60..60"},
                "sweep_deg": {"type": "number", "description": "whip_pan only: pan sweep, 20..300"},
            },
            ["preset"],
        ),
    },
    {
        "name": "xp_env_set_time",
        "description": "Set the time of day (sim/time/local_time_sec).",
        "inputSchema": _schema(
            {"time_sec": {"type": "number", "description": "0..86399 s since midnight local"}},
            ["time_sec"],
        ),
    },
    {
        "name": "xp_replay_set_anchor",
        "description": "Store the current aircraft pose/time as the replay anchor.",
        "inputSchema": _schema({}, []),
    },
    {
        "name": "xp_replay_get_anchor",
        "description": "Read the stored replay anchor.",
        "inputSchema": _schema({}, []),
    },
    {
        "name": "xp_shot_mark",
        "description": "Write a named shot mark into the X-Plane log for post-edit sync.",
        "inputSchema": _schema(
            {"name": {"type": "string", "maxLength": 120}}, ["name"]
        ),
    },
    {
        "name": "xp_record_start",
        "description": "Start OBS recording (requires OBS WebSocket config).",
        "inputSchema": _schema(
            {"shot_name": {"type": "string", "description": "Optional shot name for the log"}},
            [],
        ),
    },
    {
        "name": "xp_record_stop",
        "description": "Stop OBS recording and report the output path.",
        "inputSchema": _schema({}, []),
    },
    {
        "name": "xp_record_chapter",
        "description": "Create an OBS record chapter marker (obs-websocket >= 30.2).",
        "inputSchema": _schema({"name": {"type": "string"}}, ["name"]),
    },
]


class ToolRouter:
    def __init__(self, config: Config):
        self.config = config
        self.plugin = PluginClient(
            config.plugin_host, config.plugin_port,
            timeout=config.plugin_timeout, retries=config.plugin_retries,
        )

    def close(self):
        self.plugin.close()

    def _obs(self):
        if not self.config.obs_configured:
            raise RuntimeError(
                "OBS not configured: set OBS_HOST (and optional OBS_PORT/OBS_PASSWORD)"
            )
        from .obs import ObsClient

        client = ObsClient(self.config.obs_host, self.config.obs_port, self.config.obs_password)
        client.connect()
        return client

    def call(self, name: str, args: dict) -> tuple[dict, bool]:
        """Returns (result payload, is_error)."""
        try:
            if name == "xp_status":
                return self.plugin.status(), False
            if name == "xp_camera_take_control":
                return self.plugin.request("camera.take_control"), False
            if name == "xp_camera_release_control":
                return self.plugin.request("camera.release_control"), False
            if name == "xp_camera_stop":
                return self.plugin.request("camera.stop"), False
            if name == "xp_camera_orbit":
                params, warnings = validate_orbit(args)
                data = self.plugin.request("camera.orbit", params)
                if warnings:
                    data = dict(data or {})
                    data["warnings"] = warnings
                return data, False
            if name == "xp_camera_keyframe_shot":
                params, warnings = validate_keyframes(args)
                data = self.plugin.request("camera.keyframe.play", params)
                if warnings:
                    data = dict(data or {})
                    data["warnings"] = warnings
                return data, False
            if name == "xp_camera_preset":
                from .presets import PRESETS, build_preset

                preset = args.get("preset")
                if preset not in PRESETS:
                    return {"error": f"preset must be one of {list(PRESETS)}"}, True
                status = self.plugin.status()
                method, params, warnings = build_preset(preset, status, args)
                data = self.plugin.request(method, params)
                data = dict(data or {})
                data["preset"] = preset
                if warnings:
                    data["warnings"] = warnings
                return data, False
            if name == "xp_env_set_time":
                params, _ = validate_time(args)
                return self.plugin.request("env.set_time", params), False
            if name == "xp_replay_set_anchor":
                return self.plugin.request("replay.set_anchor"), False
            if name == "xp_replay_get_anchor":
                return self.plugin.request("replay.get_anchor"), False
            if name == "xp_shot_mark":
                params, _ = validate_mark(args)
                return self.plugin.request("shot.mark", params), False
            if name == "xp_record_start":
                obs = self._obs()
                try:
                    data = obs.start_record()
                finally:
                    obs.close()
                if args.get("shot_name"):
                    self.plugin.request(
                        "shot.mark", {"name": str(args["shot_name"])[:120]})
                return data, False
            if name == "xp_record_stop":
                obs = self._obs()
                try:
                    data = obs.stop_record()
                finally:
                    obs.close()
                return data, False
            if name == "xp_record_chapter":
                name_val = args.get("name")
                if not isinstance(name_val, str) or not name_val:
                    return {"error": "name must be a non-empty string"}, True
                obs = self._obs()
                try:
                    data = obs.create_record_chapter(name_val)
                finally:
                    obs.close()
                return data, False
            return {"error": f"unknown tool {name}"}, True
        except PluginError as e:
            return {"error": e.message, "code": e.code}, True
        except ValidationError as e:
            return {"error": e.message}, True
        except (RuntimeError, OSError, ValueError) as e:
            return {"error": str(e)}, True
