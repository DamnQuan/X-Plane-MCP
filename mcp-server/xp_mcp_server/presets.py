"""Director-technique preset shots, composed from protocol v1 primitives
(camera.keyframe.play / camera.orbit). Each preset is generated relative to
the aircraft's current position and heading; presets assume the aircraft is
stationary or slow-moving (positions are frozen at call time).

Preset -> film reference:
- hitchcock_zoom  Vertigo (Hitchcock 1958) dolly zoom / contra-zoom
- crash_push_in   Scorsese (Goodfellas) rapid push-in
- crane_reveal    epic crane pull-back (Shawshank ending style)
- whip_pan        whip pan transition
- dutch_orbit     dutch-angle orbit (The Third Man / Sin City)
- low_chase       low-angle chase orbit (blockbuster action style)
"""

import math

from .validate import ValidationError, validate_keyframes, validate_orbit

PRESETS = (
    "hitchcock_zoom",
    "crash_push_in",
    "crane_reveal",
    "whip_pan",
    "dutch_orbit",
    "low_chase",
)

ZOOM_LIMITS = (0.2, 5.0)


def _rad(deg):
    return deg * math.pi / 180.0


def _deg(rad):
    return rad * 180.0 / math.pi


def _rel_pos(status, front, right, up):
    """Aircraft-relative offset -> absolute local position.
    Heading is clockwise from north: forward = (sin h, -cos h), right = (cos h, sin h)."""
    ac = status["aircraft"]
    h = _rad(ac["heading_deg"])
    return [
        ac["x"] + math.sin(h) * front + math.cos(h) * right,
        ac["y"] + up,
        ac["z"] + -math.cos(h) * front + math.sin(h) * right,
    ]


def _look_at_frame(t, cam, status, roll=0.0, zoom=1.0, yaw_offset_deg=0.0, pitch_offset_deg=0.0):
    ac = status["aircraft"]
    dx, dy, dz = ac["x"] - cam[0], ac["y"] - cam[1], ac["z"] - cam[2]
    yaw = _deg(math.atan2(dx, -dz)) if (dx or dz) else 0.0
    pitch = _deg(math.atan2(dy, math.hypot(dx, dz)))
    return {
        "t": round(t, 3),
        "pos": [round(c, 2) for c in cam],
        "yaw_deg": round((yaw + yaw_offset_deg + 180.0) % 360.0 - 180.0, 2),
        "pitch_deg": round(pitch + pitch_offset_deg, 2),
        "roll_deg": roll,
        "zoom": round(zoom, 4),
    }


def _num(args, key, default, lo, hi):
    v = args.get(key, default)
    if isinstance(v, bool) or not isinstance(v, (int, float)):
        raise ValidationError(f"param {key} must be a number")
    if v < lo or v > hi:
        raise ValidationError(f"param {key} out of range [{lo}, {hi}]")
    return float(v)


def build_preset(preset, status, args):
    """Returns (method, params, warnings) ready for PluginClient.request."""
    scale = _num(args, "scale", 1.0, 0.1, 20.0)
    duration = _num(args, "duration_sec", None, 0.5, 600.0) if "duration_sec" in args else None
    warnings = []

    if preset == "hitchcock_zoom":
        d = duration or 6.0
        start_m = 120.0 * scale
        end_m = 30.0 * scale
        height = 6.0 * scale
        # Subject angular size ~ zoom/radius; keep it constant so only the
        # background perspective distorts: zoom2 = zoom1 * r2/r1.
        zoom_end = end_m / start_m
        if zoom_end < ZOOM_LIMITS[0]:
            zoom_end = ZOOM_LIMITS[0]
            warnings.append(f"zoom clamped to {zoom_end}; subject will grow (reduce scale)")
        frames = [
            _look_at_frame(0.0, _rel_pos(status, 0.0, start_m, height), status),
            _look_at_frame(d, _rel_pos(status, 0.0, end_m, height * 0.5), status,
                           zoom=zoom_end),
        ]
        return "camera.keyframe.play", {
            "frames": frames, "easing": "smooth", "min_agl_m": 2.0,
        }, warnings

    if preset == "crash_push_in":
        d = duration or 2.5
        start_m = 60.0 * scale
        end_m = 12.0 * scale
        frames = [
            _look_at_frame(0.0, _rel_pos(status, start_m * 0.7, start_m * 0.7, 4.0 * scale), status),
            _look_at_frame(d, _rel_pos(status, end_m * 0.7, end_m * 0.7, 2.5 * scale), status,
                           zoom=1.5),
        ]
        return "camera.keyframe.play", {
            "frames": frames, "easing": "linear", "min_agl_m": 2.0,
        }, warnings

    if preset == "crane_reveal":
        d = duration or 10.0
        close_m, far_m, top_m = 15.0 * scale, 120.0 * scale, 60.0 * scale
        frames = [
            _look_at_frame(0.0, _rel_pos(status, close_m, 8.0 * scale, 2.0), status),
            _look_at_frame(d * 0.4, _rel_pos(status, far_m * 0.4, 20.0 * scale, top_m * 0.5), status),
            _look_at_frame(d, _rel_pos(status, far_m, 30.0 * scale, top_m), status),
        ]
        return "camera.keyframe.play", {
            "frames": frames, "easing": "smooth", "min_agl_m": 2.0,
        }, warnings

    if preset == "whip_pan":
        d = duration or 1.4
        sweep = _num(args, "sweep_deg", 140.0, 20.0, 300.0)
        dist = 80.0 * scale
        cam = _rel_pos(status, 0.0, dist, 6.0)
        base = _look_at_frame(0.0, cam, status)
        yaw_c = base["yaw_deg"]
        half = sweep / 2.0
        frames = [
            _look_at_frame(0.0, cam, status, yaw_offset_deg=-half),
            _look_at_frame(d * 0.35, cam, status, yaw_offset_deg=half),
            _look_at_frame(d, cam, status),
        ]
        return "camera.keyframe.play", {
            "frames": frames, "easing": "linear", "min_agl_m": 2.0, "hold_last": False,
        }, warnings

    if preset == "dutch_orbit":
        d = duration or 8.0
        radius = 45.0 * scale
        roll = _num(args, "roll_deg", 25.0, -60.0, 60.0)
        height = 8.0 * scale
        ac = status["aircraft"]
        frames = []
        for i in range(6):
            az = _rad(i * 60.0)
            cam = [ac["x"] + math.sin(az) * radius,
                   ac["y"] + height,
                   ac["z"] + -math.cos(az) * radius]
            frames.append(_look_at_frame(d * i / 5.0, cam, status, roll=roll))
        return "camera.keyframe.play", {
            "frames": frames, "easing": "smooth", "min_agl_m": 2.0,
        }, warnings

    if preset == "low_chase":
        d = duration or 15.0
        params, warn = validate_orbit({
            "duration_sec": d,
            "radius_m": max(5.0, 25.0 * scale),
            "elevation_deg": 3.0,
            "azimuth_rate_deg_s": 360.0 / d,
            "center": "aircraft",
        })
        return "camera.orbit", params, warn

    raise ValidationError(f"unknown preset {preset}")
