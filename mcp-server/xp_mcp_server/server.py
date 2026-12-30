"""MCP stdio server loop: newline-delimited JSON-RPC 2.0 on stdin/stdout.

Implements the core MCP surface (initialize, tools/list, tools/call, ping).
Never writes logs to stdout (stdout is the protocol channel).
"""

import json
import sys

SERVER_INFO = {"name": "x-plane-mcp", "version": "0.1.0"}
PROTOCOL_VERSION = "2024-11-05"


class McpServer:
    def __init__(self, tools: list[dict], router, stdin=None, stdout=None):
        self.tools = tools
        self.router = router
        self.stdin = stdin if stdin is not None else sys.stdin
        self.stdout = stdout if stdout is not None else sys.stdout
        self._running = False

    def handle(self, msg: dict):
        """Returns a response dict, or None for notifications."""
        method = msg.get("method")
        msg_id = msg.get("id")
        if method is None:
            return None
        if method == "initialize":
            requested = (msg.get("params") or {}).get("protocolVersion")
            return self._result(msg_id, {
                "protocolVersion": requested if isinstance(requested, str) else PROTOCOL_VERSION,
                "capabilities": {"tools": {}},
                "serverInfo": SERVER_INFO,
            })
        if method == "ping":
            return self._result(msg_id, {})
        if method == "tools/list":
            return self._result(msg_id, {"tools": self.tools})
        if method == "tools/call":
            return self._tools_call(msg_id, msg.get("params") or {})
        if method.startswith("notifications/"):
            return None
        if msg_id is not None:
            return {
                "jsonrpc": "2.0", "id": msg_id,
                "error": {"code": -32601, "message": f"method not found: {method}"},
            }
        return None

    def _tools_call(self, msg_id, params):
        name = params.get("name")
        if not isinstance(name, str):
            return self._error(msg_id, -32602, "params.name must be a string")
        args = params.get("arguments") or {}
        if not isinstance(args, dict):
            return self._error(msg_id, -32602, "params.arguments must be an object")
        payload, is_error = self.router.call(name, args)
        return self._result(msg_id, {
            "content": [{"type": "text", "text": json.dumps(payload, ensure_ascii=False)}],
            "isError": is_error,
        })

    @staticmethod
    def _result(msg_id, result):
        if msg_id is None:
            return None
        return {"jsonrpc": "2.0", "id": msg_id, "result": result}

    @staticmethod
    def _error(msg_id, code, message):
        if msg_id is None:
            return None
        return {"jsonrpc": "2.0", "id": msg_id, "error": {"code": code, "message": message}}

    def serve(self):
        self._running = True
        while self._running:
            line = self.stdin.readline()
            if not line:
                break
            line = line.strip()
            if not line:
                continue
            try:
                msg = json.loads(line)
            except ValueError:
                resp = self._error(None, -32700, "parse error")
                if resp:
                    self._write(resp)
                continue
            resp = self.handle(msg)
            if resp is not None:
                self._write(resp)

    def _write(self, resp: dict):
        self.stdout.write(json.dumps(resp, ensure_ascii=False) + "\n")
        self.stdout.flush()

    def stop(self):
        self._running = False
