"""UDP request/response client for the X-Plane-MCP plugin (protocol v1)."""

import json
import socket
import uuid


class PluginError(Exception):
    """Plugin-side error code or transport failure."""

    def __init__(self, code: str, message: str):
        super().__init__(f"{code}: {message}")
        self.code = code
        self.message = message


PROTOCOL_VERSION = 1
MAX_DATAGRAM = 65507


class PluginClient:
    """One UDP socket per client; requests are serialized (send -> await id)."""

    def __init__(self, host: str, port: int, timeout: float = 2.0, retries: int = 1):
        self.host = host
        self.port = port
        self.timeout = timeout
        self.retries = retries
        self._sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self._sock.bind(("127.0.0.1", 0))
        self._sock.settimeout(timeout)

    def close(self):
        self._sock.close()

    def request(self, method: str, params: dict | None = None) -> dict:
        """Returns the response `data` object; raises PluginError on failure."""
        req_id = uuid.uuid4().hex[:12]
        envelope = {
            "v": PROTOCOL_VERSION,
            "id": req_id,
            "type": method,
            "params": params if params is not None else {},
        }
        payload = json.dumps(envelope, ensure_ascii=False).encode("utf-8")
        if len(payload) > MAX_DATAGRAM:
            raise PluginError("INVALID_PARAMS", "request payload exceeds one UDP datagram")

        addr = (self.host, self.port)
        last_exc: Exception | None = None
        for _ in range(self.retries + 1):
            self._sock.sendto(payload, addr)
            try:
                while True:  # discard stale datagrams from earlier ids
                    data, _ = self._sock.recvfrom(MAX_DATAGRAM)
                    resp = json.loads(data.decode("utf-8"))
                    if resp.get("id") == req_id:
                        break
            except socket.timeout:
                last_exc = PluginError("TIMEOUT", f"no response from {self.host}:{self.port}")
                continue
            if resp.get("v") != PROTOCOL_VERSION:
                last_exc = PluginError("UNSUPPORTED_VERSION", f"reply version {resp.get('v')}")
                continue
            if resp.get("ok"):
                return resp.get("data") or {}
            err = resp.get("error") or {}
            raise PluginError(err.get("code", "INTERNAL"), err.get("message", ""))
        raise last_exc

    def status(self) -> dict:
        return self.request("status.query")
