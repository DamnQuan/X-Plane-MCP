"""Validation and clamping of high-level shooting intents before they reach
the plugin. Limits mirror protocol/protocol.json (cross-checked by tests)."""


class ValidationError(ValueError):
    """Structural error; the request cannot be made valid."""

    def __init__(self, message: str):
        super().__init__(message)
        self.message = message


ORBIT_LIMITS = {
    "duration_sec": (0.5, 600.0),
    "radius_m": (5.0, 5000.0),
    "elevation_deg": (-80.0, 80.0),
    "height_offset_m": (-2000.0, 2000.0),
    "azimuth_start_deg": (-360.0, 360.0),
    "azimuth_rate_deg_s": (-90.0, 90.0),
}
KEYFRAME_LIMITS = {
    "frame_count": (2, 64),
    "duration_sec": (0.1, 600.0),
    "roll_deg": (-60.0, 60.0),
    "zoom": (0.2, 5.0),
    "min_agl_m": (0.0, 100.0),
}
CENTER_VALUES = ("aircraft", "anchor")
EASING_VALUES = ("linear", "smooth")
TIME_OF_DAY_MAX = 86399.0
MARK_NAME_MAX = 120


def _num(params: dict, key: str, lo: float, hi: float, required: bool, default=None):
    if key not in params:
        if required:
            raise ValidationError(f"missing param {key}")
        return default
    v = params[key]
    if isinstance(v, bool) or not isinstance(v, (int, float)):
        raise ValidationError(f"param {key} must be a number")
    if v < lo or v > hi:
        raise ValidationError(f"param {key} out of range [{lo}, {hi}]")
    return float(v)


def validate_orbit(params: dict) -> tuple[dict, list[str]]:
    """Returns (clean params, warnings). Out-of-range numeric values are
    clamped with a warning; structural problems raise ValidationError."""
    warnings = []
    clean = {}
    for key, (lo, hi) in ORBIT_LIMITS.items():
        if key not in params:
            continue
        v = params[key]
        if isinstance(v, bool) or not isinstance(v, (int, float)):
            raise ValidationError(f"param {key} must be a number")
        if v < lo or v > hi:
            warnings.append(f"{key}={v} clamped to [{lo}, {hi}]")
            v = lo if v < lo else hi
        clean[key] = float(v)
    for key in ("duration_sec", "radius_m"):
        if key not in clean:
            raise ValidationError(f"missing param {key}")

    center = params.get("center", "aircraft")
    if center not in CENTER_VALUES:
        raise ValidationError(f"center must be one of {CENTER_VALUES}")
    clean["center"] = center
    return clean, warnings


def validate_keyframes(params: dict) -> tuple[dict, list[str]]:
    warnings = []
    frames = params.get("frames")
    if not isinstance(frames, list):
        raise ValidationError("frames must be a list")
    lo, hi = KEYFRAME_LIMITS["frame_count"]
    if len(frames) < lo:
        raise ValidationError(f"frames needs at least {lo} keyframes")
    if len(frames) > hi:
        raise ValidationError(f"frames supports at most {hi} keyframes")

    clean_frames = []
    prev_t = None
    for f in frames:
        if not isinstance(f, dict):
            raise ValidationError("each frame must be an object")
        t = f.get("t")
        if isinstance(t, bool) or not isinstance(t, (int, float)) or t < 0:
            raise ValidationError("frame.t must be a number >= 0")
        if prev_t is not None and t <= prev_t:
            raise ValidationError("frame.t must be strictly increasing")
        prev_t = t
        pos = f.get("pos")
        if not isinstance(pos, list) or len(pos) != 3 or any(
            isinstance(c, bool) or not isinstance(c, (int, float)) for c in pos
        ):
            raise ValidationError("frame.pos must be [x, y, z] numbers")
        if any(abs(c) > 1e7 for c in pos):
            raise ValidationError("frame.pos coordinates look implausible (> 10000 km)")

        frame = {"t": float(t), "pos": [float(pos[0]), float(pos[1]), float(pos[2])]}
        roll = f.get("roll_deg", 0.0)
        if isinstance(roll, (int, float)) and not isinstance(roll, bool):
            rlo, rhi = KEYFRAME_LIMITS["roll_deg"]
            if roll < rlo or roll > rhi:
                warnings.append(f"roll_deg={roll} clamped to [{rlo}, {rhi}]")
                roll = rlo if roll < rlo else rhi
            frame["roll_deg"] = float(roll)
        if "zoom" in f:
            zoom = f["zoom"]
            if isinstance(zoom, bool) or not isinstance(zoom, (int, float)):
                raise ValidationError("frame.zoom must be a number")
            zlo, zhi = KEYFRAME_LIMITS["zoom"]
            if zoom < zlo or zoom > zhi:
                warnings.append(f"zoom={zoom} clamped to [{zlo}, {zhi}]")
                zoom = zlo if zoom < zlo else zhi
            frame["zoom"] = float(zoom)
        clean_frames.append(frame)

    duration = clean_frames[-1]["t"]
    dlo, dhi = KEYFRAME_LIMITS["duration_sec"]
    if duration < dlo or duration > dhi:
        raise ValidationError(f"total duration out of range [{dlo}, {dhi}]")

    clean = {"frames": clean_frames}
    easing = params.get("easing", "smooth")
    if easing not in EASING_VALUES:
        raise ValidationError(f"easing must be one of {EASING_VALUES}")
    clean["easing"] = easing

    if "min_agl_m" in params:
        v = params["min_agl_m"]
        if isinstance(v, bool) or not isinstance(v, (int, float)):
            raise ValidationError("min_agl_m must be a number")
        alo, ahi = KEYFRAME_LIMITS["min_agl_m"]
        if v < alo or v > ahi:
            warnings.append(f"min_agl_m={v} clamped to [{alo}, {ahi}]")
            v = alo if v < alo else ahi
        clean["min_agl_m"] = float(v)
    if "hold_last" in params:
        if not isinstance(params["hold_last"], bool):
            raise ValidationError("hold_last must be a boolean")
        clean["hold_last"] = params["hold_last"]
    return clean, warnings


def validate_time(params: dict) -> tuple[dict, list[str]]:
    t = _num(params, "time_sec", 0.0, TIME_OF_DAY_MAX, required=True)
    return {"time_sec": t}, []


def validate_mark(params: dict) -> tuple[dict, list[str]]:
    name = params.get("name")
    if not isinstance(name, str) or not name or len(name) > MARK_NAME_MAX:
        raise ValidationError(f"name must be a 1..{MARK_NAME_MAX} char string")
    return {"name": name}, []
