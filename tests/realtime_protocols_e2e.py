#!/usr/bin/env python3
# Aster | A S T E R | Protocol-Identical Local Realtime Server (Bailian + OpenAI + Gemini Live) | 2026-12-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""
Runs local protocol-identical servers for:
  1. Alibaba Cloud Bailian Qwen-Omni-Realtime WebSocket (VAD mode)
     - Verifies Authorization: Bearer <key> handshake header
     - Handles session.update (server_vad), input_audio_buffer.append (16kHz PCM16 base64)
     - Sends input_audio_buffer.speech_started (barge-in), response.audio.delta (24kHz PCM16), response.done
  2. Google Gemini Live API (BidiGenerateContent WebSocket)
     - Verifies ?key=<gemini_key> query parameter
     - Handles setup -> setupComplete, realtimeInput.mediaChunks (audio/pcm;rate=16000)
     - Sends serverContent.interrupted (barge-in), serverContent.modelTurn.parts[].inlineData (24kHz PCM16), turnComplete
  3. OpenAI Realtime GA WebRTC + Bailian WebRTC HTTP Signaling Relay
     - POST /v1/realtime/client_secrets -> ephemeral ek_... token
     - POST /v1/realtime/calls?model=gpt-realtime (Authorization: Bearer ek_..., Content-Type: application/sdp)
     - POST /api/v1/webrtc/realtime?model=qwen-omni-turbo-realtime (Authorization: Bearer sk-..., Content-Type: application/sdp)
     - Relays Offer/Answer SDP with the in-process Aster WebRTC answerer endpoint to exercise full fetch() + RTCPeerConnection flow!
"""
from __future__ import annotations

import base64
import hashlib
import json
import math
import socket
import struct
import subprocess
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlparse


WS_GUID = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"


def make_pcm16_sine(rate: int, freq: float, ms: int, amp: int = 10000) -> bytes:
    n = (rate * ms) // 1000
    return struct.pack(f"<{n}h", *[int(amp * math.sin(2.0 * math.pi * freq * i / rate)) for i in range(n)])


def pcm16_energy(raw: bytes) -> int:
    n = len(raw) // 2
    if n == 0:
        return 0
    samples = struct.unpack(f"<{n}h", raw[: n * 2])
    return sum(abs(s) for s in samples) // n


def ws_recv_frame(conn: socket.socket) -> tuple[int, bytes] | None:
    def recv_exact(n: int) -> bytes | None:
        buf = bytearray()
        while len(buf) < n:
            chunk = conn.recv(n - len(buf))
            if not chunk:
                return None
            buf.extend(chunk)
        return bytes(buf)

    hdr = recv_exact(2)
    if not hdr:
        return None
    opcode = hdr[0] & 0x0F
    masked = (hdr[1] & 0x80) != 0
    plen = hdr[1] & 0x7F
    if plen == 126:
        ext = recv_exact(2)
        if not ext:
            return None
        plen = struct.unpack("!H", ext)[0]
    elif plen == 127:
        ext = recv_exact(8)
        if not ext:
            return None
        plen = struct.unpack("!Q", ext)[0]
    mask = recv_exact(4) if masked else b""
    payload = recv_exact(plen) if plen > 0 else b""
    if payload is None:
        return None
    if masked and mask:
        payload = bytes(b ^ mask[i & 3] for i, b in enumerate(payload))
    return opcode, payload


def ws_send_text(conn: socket.socket, text: str) -> None:
    data = text.encode("utf-8")
    n = len(data)
    if n < 126:
        hdr = bytes([0x81, n])
    elif n < 65536:
        hdr = struct.pack("!BBH", 0x81, 126, n)
    else:
        hdr = struct.pack("!BBQ", 0x81, 127, n)
    conn.sendall(hdr + data)


class LocalWsServer:
    def __init__(self) -> None:
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        self.sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        self.sock.bind(("127.0.0.1", 0))
        self.port = self.sock.getsockname()[1]
        self.sock.listen(8)
        self.sock.settimeout(0.5)
        self.running = True
        self.bailian_auth_ok = False
        self.bailian_vad_ok = False
        self.bailian_audio_rx_bytes = 0
        self.gemini_key_ok = False
        self.gemini_setup_ok = False
        self.gemini_audio_rx_bytes = 0
        self.thread = threading.Thread(target=self._accept_loop, daemon=True)
        self.thread.start()

    def _accept_loop(self) -> None:
        while self.running:
            try:
                conn, _ = self.sock.accept()
            except socket.timeout:
                continue
            except OSError:
                break
            threading.Thread(target=self._handle_conn, args=(conn,), daemon=True).start()

    def _handle_conn(self, conn: socket.socket) -> None:
        try:
            conn.settimeout(5.0)
            req = b""
            while b"\r\n\r\n" not in req and len(req) < 16384:
                chunk = conn.recv(4096)
                if not chunk:
                    return
                req += chunk
            header_text = req.split(b"\r\n\r\n", 1)[0].decode("latin1")
            lines = header_text.split("\r\n")
            req_line = lines[0].split(" ")
            target = req_line[1] if len(req_line) >= 2 else "/"
            headers: dict[str, str] = {}
            for line in lines[1:]:
                if ":" in line:
                    k, v = line.split(":", 1)
                    headers[k.strip().lower()] = v.strip()

            ws_key = headers.get("sec-websocket-key", "")
            if not ws_key:
                conn.sendall(b"HTTP/1.1 400 Bad Request\r\n\r\n")
                return
            accept = base64.b64encode(hashlib.sha1((ws_key + WS_GUID).encode("ascii")).digest()).decode("ascii")
            parsed = urlparse(target)
            qs = parse_qs(parsed.query)

            if parsed.path.startswith("/api-ws/v1/realtime"):
                auth = headers.get("authorization", "")
                if auth != "Bearer sk-bailian-local-test":
                    conn.sendall(b"HTTP/1.1 401 Unauthorized\r\n\r\n")
                    return
                self.bailian_auth_ok = True
                conn.sendall(
                    (
                        "HTTP/1.1 101 Switching Protocols\r\n"
                        "Upgrade: websocket\r\n"
                        "Connection: Upgrade\r\n"
                        f"Sec-WebSocket-Accept: {accept}\r\n\r\n"
                    ).encode("ascii")
                )
                self._serve_bailian(conn)
            elif "BidiGenerateContent" in parsed.path:
                if qs.get("key", [""])[0] != "AIza-gemini-local-test":
                    conn.sendall(b"HTTP/1.1 401 Unauthorized\r\n\r\n")
                    return
                self.gemini_key_ok = True
                conn.sendall(
                    (
                        "HTTP/1.1 101 Switching Protocols\r\n"
                        "Upgrade: websocket\r\n"
                        "Connection: Upgrade\r\n"
                        f"Sec-WebSocket-Accept: {accept}\r\n\r\n"
                    ).encode("ascii")
                )
                self._serve_gemini(conn)
            else:
                conn.sendall(b"HTTP/1.1 404 Not Found\r\n\r\n")
        except Exception as exc:
            sys.stderr.write(f"[WS Server Error] {exc}\n")
        finally:
            try:
                conn.close()
            except OSError:
                pass

    def _serve_bailian(self, conn: socket.socket) -> None:
        ws_send_text(conn, json.dumps({"type": "session.created", "session": {"id": "sess_bailian_1"}}))
        replied = False
        while self.running:
            fr = ws_recv_frame(conn)
            if not fr:
                break
            op, payload = fr
            if op == 8:
                break
            if op != 1:
                continue
            msg = json.loads(payload.decode("utf-8"))
            mtype = msg.get("type", "")
            if mtype == "session.update":
                td = msg.get("session", {}).get("turn_detection", {})
                if td.get("type") == "server_vad":
                    self.bailian_vad_ok = True
                ws_send_text(conn, json.dumps({"type": "session.updated", "session": msg.get("session", {})}))
            elif mtype == "input_audio_buffer.append":
                raw = base64.b64decode(msg.get("audio", ""))
                if pcm16_energy(raw) > 500:
                    self.bailian_audio_rx_bytes += len(raw)
                if not replied and self.bailian_audio_rx_bytes >= 640:
                    replied = True
                    # 1) Barge-in speech_started event
                    ws_send_text(conn, json.dumps({"type": "input_audio_buffer.speech_started", "audio_start_ms": 120}))
                    # 2) Transcript + 24kHz PCM16 audio delta + response.done
                    ws_send_text(conn, json.dumps({"type": "response.audio_transcript.delta", "delta": "Bailian VAD OK"}))
                    tone_b64 = base64.b64encode(make_pcm16_sine(24000, 880.0, 40)).decode("ascii")
                    ws_send_text(conn, json.dumps({"type": "response.audio.delta", "delta": tone_b64}))
                    ws_send_text(conn, json.dumps({"type": "response.done", "response": {"status": "completed"}}))

    def _serve_gemini(self, conn: socket.socket) -> None:
        replied = False
        while self.running:
            fr = ws_recv_frame(conn)
            if not fr:
                break
            op, payload = fr
            if op == 8:
                break
            if op != 1:
                continue
            msg = json.loads(payload.decode("utf-8"))
            if "setup" in msg:
                model = msg["setup"].get("model", "")
                if "gemini-2.5-flash-native-audio" in model:
                    self.gemini_setup_ok = True
                ws_send_text(conn, json.dumps({"setupComplete": {}}))
            elif "realtimeInput" in msg:
                chunks = msg["realtimeInput"].get("mediaChunks", [])
                for c in chunks:
                    raw = base64.b64decode(c.get("data", ""))
                    if pcm16_energy(raw) > 500:
                        self.gemini_audio_rx_bytes += len(raw)
                if not replied and self.gemini_audio_rx_bytes >= 640:
                    replied = True
                    # 1) Interrupted barge-in
                    ws_send_text(conn, json.dumps({"serverContent": {"interrupted": True}}))
                    # 2) Native 24kHz PCM16 audio + text turnComplete
                    tone_b64 = base64.b64encode(make_pcm16_sine(24000, 660.0, 40)).decode("ascii")
                    ws_send_text(
                        conn,
                        json.dumps(
                            {
                                "serverContent": {
                                    "modelTurn": {
                                        "parts": [
                                            {"inlineData": {"mimeType": "audio/pcm;rate=24000", "data": tone_b64}},
                                            {"text": "Gemini Live OK"},
                                        ]
                                    },
                                    "turnComplete": True,
                                }
                            }
                        ),
                    )

    def close(self) -> None:
        self.running = False
        try:
            self.sock.close()
        except OSError:
            pass


class SignalingState:
    def __init__(self) -> None:
        self.lock = threading.Lock()
        self.cond = threading.Condition(self.lock)
        self.pending_offer: dict | None = None
        self.pending_answer: str | None = None
        self.openai_secret_issued = False
        self.openai_call_ok = False
        self.bailian_rtc_ok = False


def start_http_signaling(state: SignalingState) -> tuple[ThreadingHTTPServer, int]:
    class Handler(BaseHTTPRequestHandler):
        def log_message(self, fmt: str, *args) -> None:
            return

        def do_GET(self) -> None:
            # Answerer polls GET /_answerer/next-offer
            if self.path == "/_answerer/next-offer":
                with state.cond:
                    if not state.pending_offer:
                        self.send_response(204)
                        self.end_headers()
                        return
                    payload = json.dumps(state.pending_offer).encode("utf-8")
                    state.pending_offer = None
                self.send_response(200)
                self.send_header("Content-Type", "application/json")
                self.send_header("Content-Length", str(len(payload)))
                self.end_headers()
                self.wfile.write(payload)
                return
            self.send_response(404)
            self.end_headers()

        def do_POST(self) -> None:
            n = int(self.headers.get("Content-Length", "0"))
            body = self.rfile.read(n) if n > 0 else b""
            auth = self.headers.get("Authorization", "")
            ctype = self.headers.get("Content-Type", "")
            parsed = urlparse(self.path)

            if parsed.path == "/v1/realtime/client_secrets":
                if auth != "Bearer sk-openai-local-test":
                    self.send_response(401)
                    self.end_headers()
                    return
                state.openai_secret_issued = True
                resp = json.dumps({"value": "ek_local_ephemeral_test_123", "expires_at": int(time.time()) + 60}).encode()
                self.send_response(200)
                self.send_header("Content-Type", "application/json")
                self.send_header("Content-Length", str(len(resp)))
                self.end_headers()
                self.wfile.write(resp)
                return

            if parsed.path == "/_answerer/answer":
                with state.cond:
                    state.pending_answer = body.decode("utf-8")
                    state.cond.notify_all()
                self.send_response(200)
                self.send_header("Content-Length", "2")
                self.end_headers()
                self.wfile.write(b"OK")
                return

            if parsed.path == "/v1/realtime/calls":
                if auth != "Bearer ek_local_ephemeral_test_123" or "application/sdp" not in ctype:
                    self.send_response(401)
                    self.end_headers()
                    return
                state.openai_call_ok = True
                self._exchange_sdp("openai", body.decode("utf-8"))
                return

            if parsed.path == "/api/v1/webrtc/realtime":
                if auth != "Bearer sk-bailian-local-test" or "application/sdp" not in ctype:
                    self.send_response(401)
                    self.end_headers()
                    return
                state.bailian_rtc_ok = True
                self._exchange_sdp("bailian", body.decode("utf-8"))
                return

            self.send_response(404)
            self.end_headers()

        def _exchange_sdp(self, provider: str, offer_sdp: str) -> None:
            with state.cond:
                state.pending_answer = None
                state.pending_offer = {"provider": provider, "sdp": offer_sdp}
                deadline = time.time() + 5.0
                while state.pending_answer is None and time.time() < deadline:
                    state.cond.wait(timeout=0.1)
                ans = state.pending_answer
            if not ans:
                self.send_response(504)
                self.end_headers()
                return
            data = ans.encode("utf-8")
            self.send_response(201 if provider == "openai" else 200)
            self.send_header("Content-Type", "application/sdp")
            if provider == "openai":
                self.send_header("Location", "/v1/realtime/calls/call_local_001")
            self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            self.wfile.write(data)

    srv = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
    port = srv.server_address[1]
    threading.Thread(target=srv.serve_forever, daemon=True).start()
    return srv, port


def main() -> int:
    if len(sys.argv) < 3:
        sys.stderr.write("usage: realtime_protocols_e2e.py <test_bin> <app_dir>\n")
        return 2
    test_bin, app_dir = sys.argv[1], sys.argv[2]

    ws = LocalWsServer()
    sig_state = SignalingState()
    http_srv, http_port = start_http_signaling(sig_state)

    try:
        proc = subprocess.run(
            [test_bin, app_dir, str(ws.port), str(http_port)],
            capture_output=True,
            text=True,
            timeout=25,
        )
        sys.stdout.write(proc.stdout)
        sys.stderr.write(proc.stderr)
        if proc.returncode != 0:
            return proc.returncode
        assert ws.bailian_auth_ok, "Bailian Authorization header was not verified"
        assert ws.bailian_vad_ok, "Bailian server_vad session.update was not verified"
        assert ws.bailian_audio_rx_bytes >= 640, f"Bailian rx audio too small: {ws.bailian_audio_rx_bytes}"
        assert ws.gemini_key_ok, "Gemini ?key= auth was not verified"
        assert ws.gemini_setup_ok, "Gemini setup model was not verified"
        assert ws.gemini_audio_rx_bytes >= 640, f"Gemini rx audio too small: {ws.gemini_audio_rx_bytes}"
        assert sig_state.openai_secret_issued, "OpenAI /v1/realtime/client_secrets not called"
        assert sig_state.openai_call_ok, "OpenAI /v1/realtime/calls SDP POST not called"
        assert sig_state.bailian_rtc_ok, "Bailian /api/v1/webrtc/realtime SDP POST not called"
        print(
            f"PASS realtime_protocols_e2e (Bailian WSS VAD + Gemini Live WSS + OpenAI GA WebRTC + Bailian WebRTC): "
            f"bailian_rx={ws.bailian_audio_rx_bytes}B gemini_rx={ws.gemini_audio_rx_bytes}B"
        )
        return 0
    finally:
        ws.close()
        http_srv.shutdown()
        http_srv.server_close()


if __name__ == "__main__":
    raise SystemExit(main())
