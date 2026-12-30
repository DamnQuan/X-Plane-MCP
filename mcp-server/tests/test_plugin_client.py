import json
import socket
import threading
import unittest

from _bootstrap import *  # noqa: F401,F403
from xp_mcp_server.plugin_client import PluginClient, PluginError, PROTOCOL_VERSION


class FakePlugin:
    """UDP responder implementing the protocol envelope on a random port."""

    def __init__(self, behavior="ok"):
        self.behavior = behavior
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.sock.bind(("127.0.0.1", 0))
        self.port = self.sock.getsockname()[1]
        self.requests = []
        self._stop = threading.Event()
        self.thread = threading.Thread(target=self._run, daemon=True)

    def start(self):
        self.thread.start()

    def stop(self):
        self._stop.set()
        self.sock.close()
        self.thread.join(timeout=2)

    def _reply(self, req_id, payload, addr):
        resp = {"v": PROTOCOL_VERSION, "id": req_id}
        resp.update(payload)
        self.sock.sendto(json.dumps(resp).encode("utf-8"), addr)

    def _run(self):
        while not self._stop.is_set():
            try:
                data, addr = self.sock.recvfrom(65536)
            except OSError:
                return
            req = json.loads(data.decode("utf-8"))
            self.requests.append(req)
            req_id = req.get("id", "")
            if self.behavior == "ok":
                self._reply(req_id, {"ok": True, "data": {"echo": req.get("type")}}, addr)
            elif self.behavior == "error":
                self._reply(req_id, {"ok": False, "error": {
                    "code": "OUT_OF_RANGE", "message": "radius_m out of range"}}, addr)
            elif self.behavior == "silent":
                pass


class TestPluginClient(unittest.TestCase):
    def _client(self, **kw):
        return PluginClient("127.0.0.1", self.fake.port, timeout=0.5, **kw)

    def test_roundtrip(self):
        self.fake = FakePlugin("ok")
        self.fake.start()
        try:
            client = self._client()
            data = client.request("status.query", {})
            self.assertEqual(data["echo"], "status.query")
            client.close()
        finally:
            self.fake.stop()

    def test_error_response(self):
        self.fake = FakePlugin("error")
        self.fake.start()
        try:
            client = self._client()
            with self.assertRaises(PluginError) as ctx:
                client.request("camera.orbit", {"radius_m": 1})
            self.assertEqual(ctx.exception.code, "OUT_OF_RANGE")
            client.close()
        finally:
            self.fake.stop()

    def test_timeout(self):
        self.fake = FakePlugin("silent")
        self.fake.start()
        try:
            client = self._client(retries=0)
            with self.assertRaises(PluginError) as ctx:
                client.request("status.query", {})
            self.assertEqual(ctx.exception.code, "TIMEOUT")
            client.close()
        finally:
            self.fake.stop()

    def test_retries(self):
        # silent for the first request, then responsive: retry must succeed.
        self.fake = FakePlugin("silent")
        self.fake.start()
        try:
            client = self._client(retries=1)
            self.fake.behavior = "ok"
            data = client.request("camera.stop", {})
            self.assertEqual(data["echo"], "camera.stop")
            client.close()
        finally:
            self.fake.stop()


if __name__ == "__main__":
    unittest.main()
