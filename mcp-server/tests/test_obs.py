import base64
import hashlib
import json
import socket
import struct
import threading
import unittest

from _bootstrap import *  # noqa: F401,F403
from xp_mcp_server.obs import ObsClient, compute_accept, compute_auth, decode_frame, encode_frame


class TestPrimitives(unittest.TestCase):
    def test_accept_rfc6455_example(self):
        key = "dGhlIHNhbXBsZSBub25jZQ=="
        self.assertEqual(compute_accept(key), "s3pPLMBiTxaQ9kYGzzhZRbK+xOo=")

    def test_auth_deterministic(self):
        a = compute_auth("secret", "salt-xyz", "challenge-abc")
        b = compute_auth("secret", "salt-xyz", "challenge-abc")
        self.assertEqual(a, b)
        secret = base64.b64encode(hashlib.sha256(b"secretsalt-xyz").digest()).decode()
        expected = base64.b64encode(hashlib.sha256((secret + "challenge-abc").encode()).digest()).decode()
        self.assertEqual(a, expected)

    def test_frame_roundtrip_masked(self):
        payload = json.dumps({"op": 1, "d": {"rpcVersion": 1}}).encode()
        raw = encode_frame(payload, opcode=0x1, mask_key=b"MASK")
        opcode, out = _decode_raw(raw)
        self.assertEqual(opcode, 0x1)
        self.assertEqual(out, payload)

    def test_frame_extended_length(self):
        payload = b"x" * 70000
        raw = encode_frame(payload, mask_key=b"\x01\x02\x03\x04")
        opcode, out = _decode_raw(raw)
        self.assertEqual(opcode, 0x1)
        self.assertEqual(len(out), 70000)


def _decode_raw(raw):
    """Decode a self-contained masked frame from bytes (no socket)."""
    opcode = raw[0] & 0x0F
    length = raw[1] & 0x7F
    pos = 2
    if length == 126:
        length = struct.unpack(">H", raw[2:4])[0]
        pos = 4
    elif length == 127:
        length = struct.unpack(">Q", raw[2:10])[0]
        pos = 10
    mask_key = raw[pos:pos + 4]
    pos += 4
    payload = bytes(b ^ mask_key[i % 4] for i, b in enumerate(raw[pos:pos + length]))
    return opcode, payload


class _FakeObsServer(threading.Thread):
    """Full obs-websocket v5 flow over a real TCP socket."""

    def __init__(self, password, salt="s1", challenge="c1"):
        super().__init__(daemon=True)
        self.password = password
        self.salt = salt
        self.challenge = challenge
        self.seen_identify = None
        self.seen_request = None
        listener = socket.socket()
        listener.bind(("127.0.0.1", 0))
        listener.listen(1)
        self.port = listener.getsockname()[1]
        self.listener = listener

    def _read_frame(self):
        head = self.conn.recv(2)
        length = head[1] & 0x7F
        pos = 2
        if length == 126:
            length = struct.unpack(">H", self.conn.recv(2))[0]
            pos += 2
        elif length == 127:
            length = struct.unpack(">Q", self.conn.recv(8))[0]
            pos += 10
        mask = self.conn.recv(4)
        payload = self.conn.recv(length) if length else b""
        payload = bytes(b ^ mask[i % 4] for i, b in enumerate(payload))
        return head[0] & 0x0F, payload

    def _send_msg(self, obj):
        self.conn.sendall(encode_frame(json.dumps(obj).encode(), mask_key=b"\0\0\0\0"))

    def _read_msg(self):
        while True:
            opcode, payload = self._read_frame()
            if opcode == 0x1:
                return json.loads(payload.decode())

    def run(self):
        self.conn, _ = self.listener.accept()
        request = b""
        while b"\r\n\r\n" not in request:
            request += self.conn.recv(4096)
        key = [l for l in request.decode().split("\r\n") if "Sec-WebSocket-Key" in l][0].split(":", 1)[1].strip()
        accept = compute_accept(key)
        self.conn.sendall((
            "HTTP/1.1 101 Switching Protocols\r\n"
            "Upgrade: websocket\r\n"
            "Connection: Upgrade\r\n"
            f"Sec-WebSocket-Accept: {accept}\r\n\r\n"
        ).encode())
        self._send_msg({"op": 0, "d": {
            "obsWebSocketVersion": "5.4.2-fake", "rpcVersion": 1,
            "salt": self.salt, "challenge": self.challenge}})
        self.seen_identify = self._read_msg()
        self._send_msg({"op": 2, "d": {"negotiatedRpcVersion": 1}})
        self.seen_request = self._read_msg()
        d = self.seen_request["d"]
        self._send_msg({"op": 7, "d": {
            "requestType": d["requestType"], "requestId": d["requestId"],
            "requestStatus": {"result": True, "code": 100},
            "responseData": {"outputPath": "C:/video/out.mp4"}}})
        self.conn.close()

    def stop(self):
        self.listener.close()
        self.join(timeout=2)


class TestObsClient(unittest.TestCase):
    def test_full_flow(self):
        server = _FakeObsServer(password="pw123", salt="SALT", challenge="CH")
        server.start()
        client = ObsClient("127.0.0.1", server.port, password="pw123")
        try:
            client.connect()
            data = client.stop_record()
            self.assertEqual(data["outputPath"], "C:/video/out.mp4")
        finally:
            client.close()
            server.stop()

        identify = server.seen_identify
        self.assertEqual(identify["op"], 1)
        self.assertEqual(identify["d"]["rpcVersion"], 1)
        self.assertEqual(identify["d"]["authentication"],
                         compute_auth("pw123", "SALT", "CH"))
        req = server.seen_request
        self.assertEqual(req["op"], 6)
        self.assertEqual(req["d"]["requestType"], "StopRecord")


if __name__ == "__main__":
    unittest.main()
