"""Fake X-Plane-MCP plugin: protocol v1 UDP responder for testing without
X-Plane. Run: python scripts/fake_plugin.py [--port 51700]"""

import argparse
import json
import socket
import time

PROTOCOL_VERSION = 1


def handle(req: dict) -> dict:
    mtype = req.get("type", "")
    if mtype == "status.query":
        data = {
            "protocol": PROTOCOL_VERSION,
            "plugin": "fake",
            "enabled": True,
            "camera_control": "none",
            "aircraft": {
                "x": 100.0, "y": 250.0, "z": -80.0,
                "lat": 47.6, "lon": -122.3, "elevation_ft": 820.0,
                "pitch_deg": 2.0, "roll_deg": -1.0, "heading_deg": 273.0,
            },
            "agl_m": 152.0,
            "sim_time_sec": 43200.0,
        }
    elif mtype == "camera.keyframe.play":
        frames = req.get("params", {}).get("frames", [])
        data = {"frames": len(frames),
                "duration_sec": frames[-1]["t"] if frames else 0.0}
    elif mtype == "camera.orbit":
        data = {"duration_sec": req.get("params", {}).get("duration_sec", 0.0)}
    elif mtype == "replay.set_anchor":
        data = {"lat": 47.6, "lon": -122.3, "sim_time_sec": 43200.0}
    else:
        data = {}
    return {"v": PROTOCOL_VERSION, "id": req.get("id", ""), "ok": True, "data": data}


def serve(port: int):
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.bind(("127.0.0.1", port))
    print(f"fake plugin listening on UDP {port}")
    while True:
        data, addr = sock.recvfrom(65536)
        try:
            req = json.loads(data.decode("utf-8"))
            resp = handle(req)
        except (ValueError, KeyError, TypeError) as e:
            resp = {"v": PROTOCOL_VERSION, "id": "", "ok": False,
                    "error": {"code": "PARSE_ERROR", "message": str(e)}}
        sock.sendto(json.dumps(resp).encode("utf-8"), addr)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--port", type=int, default=51700)
    args = parser.parse_args()
    try:
        serve(args.port)
    except KeyboardInterrupt:
        pass
