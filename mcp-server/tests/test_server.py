import io
import json
import unittest

from _bootstrap import *  # noqa: F401,F403
from xp_mcp_server.config import Config
from xp_mcp_server.server import McpServer
from xp_mcp_server.tools import TOOLS, ToolRouter


class RecordingRouter:
    """Router stub: records tool calls, returns canned payloads."""

    def __init__(self, result=None, is_error=False):
        self.calls = []
        self.result = result if result is not None else {"ok": True}
        self.is_error = is_error

    def call(self, name, args):
        self.calls.append((name, args))
        return self.result, self.is_error


def _serve(router, *requests):
    """Runs the server over a batch of requests; returns parsed replies."""
    stdin = io.StringIO("".join(json.dumps(r) + "\n" for r in requests))
    stdout = io.StringIO()
    McpServer(TOOLS, router, stdin=stdin, stdout=stdout).serve()
    return [json.loads(line) for line in stdout.getvalue().splitlines()]


class TestMcpServer(unittest.TestCase):
    def test_initialize(self):
        replies = _serve(RecordingRouter(), {
            "jsonrpc": "2.0", "id": 1, "method": "initialize",
            "params": {"protocolVersion": "2025-06-18"}})
        self.assertEqual(len(replies), 1)
        result = replies[0]["result"]
        self.assertEqual(result["protocolVersion"], "2025-06-18")
        self.assertIn("tools", result["capabilities"])
        self.assertEqual(result["serverInfo"]["name"], "x-plane-mcp")

    def test_initialize_fallback_version(self):
        replies = _serve(RecordingRouter(), {
            "jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {}})
        self.assertEqual(replies[0]["result"]["protocolVersion"], "2024-11-05")

    def test_tools_list(self):
        replies = _serve(RecordingRouter(), {"jsonrpc": "2.0", "id": 2, "method": "tools/list"})
        tools = replies[0]["result"]["tools"]
        names = [t["name"] for t in tools]
        self.assertIn("xp_camera_orbit", names)
        self.assertIn("xp_camera_keyframe_shot", names)
        for t in tools:
            self.assertIn("inputSchema", t)
            self.assertIn("description", t)

    def test_tools_call(self):
        router = RecordingRouter(result={"duration_sec": 12})
        replies = _serve(router, {
            "jsonrpc": "2.0", "id": 3, "method": "tools/call",
            "params": {"name": "xp_camera_orbit",
                       "arguments": {"duration_sec": 12, "radius_m": 45}}})
        self.assertFalse(replies[0]["result"]["isError"])
        payload = json.loads(replies[0]["result"]["content"][0]["text"])
        self.assertEqual(payload["duration_sec"], 12)
        self.assertEqual(router.calls[0][0], "xp_camera_orbit")

    def test_tools_call_error_payload(self):
        router = RecordingRouter(result={"error": "boom"}, is_error=True)
        replies = _serve(router, {
            "jsonrpc": "2.0", "id": 4, "method": "tools/call",
            "params": {"name": "xp_status", "arguments": {}}})
        self.assertTrue(replies[0]["result"]["isError"])

    def test_unknown_method(self):
        replies = _serve(RecordingRouter(),
                         {"jsonrpc": "2.0", "id": 5, "method": "resources/list"})
        self.assertEqual(replies[0]["error"]["code"], -32601)

    def test_notification_no_reply(self):
        replies = _serve(RecordingRouter(),
                         {"jsonrpc": "2.0", "method": "notifications/initialized"},
                         {"jsonrpc": "2.0", "id": 6, "method": "ping"})
        self.assertEqual(replies, [{"jsonrpc": "2.0", "id": 6, "result": {}}])

    def test_parse_error_ignored(self):
        router = RecordingRouter()
        stdin = io.StringIO("not json\n" + json.dumps(
            {"jsonrpc": "2.0", "id": 7, "method": "ping"}) + "\n")
        stdout = io.StringIO()
        McpServer(TOOLS, router, stdin=stdin, stdout=stdout).serve()
        replies = [json.loads(l) for l in stdout.getvalue().splitlines()]
        self.assertEqual(len(replies), 1)
        self.assertEqual(replies[0]["id"], 7)


class TestRouterIntegration(unittest.TestCase):
    def test_record_start_without_obs(self):
        config = Config(env={})
        router = ToolRouter(config)
        router.plugin.close()  # socket unused on this path
        try:
            payload, is_error = router.call("xp_record_start", {})
            self.assertTrue(is_error)
            self.assertIn("OBS not configured", payload["error"])
        finally:
            router.close()

    def test_validation_error_via_call(self):
        config = Config(env={})
        router = ToolRouter(config)
        router.plugin.close()
        try:
            payload, is_error = router.call("xp_camera_orbit", {"radius_m": 10})
            self.assertTrue(is_error)
            self.assertIn("duration_sec", payload["error"])
        finally:
            router.close()


if __name__ == "__main__":
    unittest.main()
