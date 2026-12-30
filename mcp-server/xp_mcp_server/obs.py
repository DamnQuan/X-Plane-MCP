"""Minimal OBS WebSocket v5 client (stdlib only): handshake, auth, frames,
request/response. Enough for record start/stop and record chapters."""

import base64
import hashlib
import json
import os
import socket
import struct


class ObsError(Exception):
    def __init__(self, message: str, code: int | None = None):
        super().__init__(message)
        self.code = code


GUID = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"


def compute_accept(key: str) -> str:
    return base64.b64encode(hashlib.sha1((key + GUID).encode()).digest()).decode()


def compute_auth(password: str, salt: str, challenge: str) -> str:
    secret = base64.b64encode(hashlib.sha256((password + salt).encode()).digest()).decode()
    return base64.b64encode(hashlib.sha256((secret + challenge).encode()).digest()).decode()


def encode_frame(payload: bytes, opcode: int = 0x1, mask_key: bytes | None = None) -> bytes:
    """Client frames must be masked."""
    if mask_key is None:
        mask_key = os.urandom(4)
    header = bytearray([0x80 | opcode])
    length = len(payload)
    if length < 126:
        header.append(0x80 | length)
    elif length < 65536:
        header.append(0x80 | 126)
        header += struct.pack(">H", length)
    else:
        header.append(0x80 | 127)
        header += struct.pack(">Q", length)
    masked = bytes(b ^ mask_key[i % 4] for i, b in enumerate(payload))
    return bytes(header) + mask_key + masked


def decode_frame(sock) -> tuple[int, bytes]:
    """Returns (opcode, payload). Handles ping by replying pong."""
    head = _recv_exact(sock, 2)
    opcode = head[0] & 0x0F
    length = head[1] & 0x7F
    masked = bool(head[1] & 0x80)
    if length == 126:
        length = struct.unpack(">H", _recv_exact(sock, 2))[0]
    elif length == 127:
        length = struct.unpack(">Q", _recv_exact(sock, 8))[0]
    mask_key = _recv_exact(sock, 4) if masked else None
    payload = _recv_exact(sock, length)
    if mask_key:
        payload = bytes(b ^ mask_key[i % 4] for i, b in enumerate(payload))
    return opcode, payload


def _recv_exact(sock, n: int) -> bytes:
    chunks = bytearray()
    while len(chunks) < n:
        chunk = sock.recv(n - len(chunks))
        if not chunk:
            raise ObsError("connection closed by peer")
        chunks += chunk
    return bytes(chunks)


class ObsClient:
    """Blocking single-connection client. Requests are serialized."""

    def __init__(self, host: str, port: int, password: str = ""):
        self.host = host
        self.port = port
        self.password = password
        self._sock = None
        self._req_seq = 0

    def connect(self):
        self._sock = socket.create_connection((self.host, self.port), timeout=5.0)
        key = base64.b64encode(os.urandom(16)).decode()
        handshake = (
            f"GET / HTTP/1.1\r\n"
            f"Host: {self.host}:{self.port}\r\n"
            "Upgrade: websocket\r\n"
            "Connection: Upgrade\r\n"
            f"Sec-WebSocket-Key: {key}\r\n"
            "Sec-WebSocket-Version: 13\r\n\r\n"
        )
        self._sock.sendall(handshake.encode())
        response = b""
        while b"\r\n\r\n" not in response:
            chunk = self._sock.recv(4096)
            if not chunk:
                raise ObsError("handshake failed: connection closed")
            response += chunk
        head, _, rest = response.partition(b"\r\n\r\n")
        lines = head.decode("latin-1").split("\r\n")
        if "101" not in lines[0]:
            raise ObsError(f"handshake rejected: {lines[0]}")
        accept = compute_accept(key)
        got = None
        for line in lines[1:]:
            name, _, value = line.partition(":")
            if name.strip().lower() == "sec-websocket-accept":
                got = value.strip()
                break
        if got != accept:
            raise ObsError("handshake accept mismatch")

        hello = self._read_msg()
        if hello.get("op") != 0:
            raise ObsError(f"expected Hello (op 0), got op {hello.get('op')}")
        d = hello.get("d") or {}
        identify = {"op": 1, "d": {"rpcVersion": 1, "eventSubscriptions": 0}}
        if d.get("challenge"):
            identify["d"]["authentication"] = compute_auth(
                self.password, d["salt"], d["challenge"])
        self._send_msg(identify)
        identified = self._read_msg()
        if identified.get("op") != 2:
            raise ObsError(f"identify rejected: {identified}")

    def close(self):
        if self._sock:
            try:
                self._sock.sendall(encode_frame(b"", opcode=0x8))
                self._sock.close()
            except OSError:
                pass
            self._sock = None

    def _send_msg(self, obj: dict):
        self._sock.sendall(encode_frame(json.dumps(obj).encode("utf-8")))

    def _read_msg(self) -> dict:
        while True:
            opcode, payload = decode_frame(self._sock)
            if opcode == 0x1:
                return json.loads(payload.decode("utf-8"))
            if opcode == 0x9:  # ping -> pong
                self._sock.sendall(encode_frame(payload, opcode=0xA))
                continue
            if opcode == 0x8:
                raise ObsError("server closed connection")
            # ignore binary/pong frames

    def request(self, request_type: str, request_data: dict | None = None) -> dict:
        self._req_seq += 1
        req_id = f"xp-{self._req_seq}"
        self._send_msg({"op": 6, "d": {
            "requestType": request_type,
            "requestId": req_id,
            "requestData": request_data or {},
        }})
        while True:
            msg = self._read_msg()
            if msg.get("op") != 7:
                continue
            d = msg.get("d") or {}
            if d.get("requestId") != req_id:
                continue
            status = d.get("requestStatus") or {}
            if not status.get("result"):
                raise ObsError(
                    f"{request_type} failed: {status.get('comment', 'unknown')}",
                    code=status.get("code"),
                )
            return d.get("responseData") or {}

    # --- record control ---------------------------------------------------
    def start_record(self) -> dict:
        return self.request("StartRecord")

    def stop_record(self) -> dict:
        return self.request("StopRecord")

    def create_record_chapter(self, name: str) -> dict:
        # obs-websocket >= 30.2; older versions fail with an explicit error.
        return self.request("CreateRecordChapter", {"chapterName": name})
