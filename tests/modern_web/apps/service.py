# Aster | Controlled local weather and streamed readings | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import base64
import hashlib
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
from threading import Thread
import time
from contextlib import contextmanager


class Service(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def do_GET(self):
        if self.path.startswith("/weather/"):
            name = self.path.rsplit("/", 1)[1]
            if name not in ("Oslo", "Bern"):
                self.send_error(404)
                return
            delay = 0.32 if name == "Oslo" else 0.035
            received = time.monotonic()
            time.sleep(delay)
            body = json.dumps(
                dict(city=name, temperature=9 if name == "Oslo" else 18)
            ).encode()
            self.server.requests.append(
                dict(city=name, wait_ms=round(1000 * (time.monotonic() - received), 2))
            )
            try:
                self.send_response(200)
                self.send_header("Content-Type", "application/json")
                self.send_header("Access-Control-Allow-Origin", "*")
                self.send_header("Cache-Control", "no-store")
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)
            except (BrokenPipeError, ConnectionResetError):
                pass
        elif (
            self.path == "/readings"
            and self.headers.get("Upgrade", "").lower() == "websocket"
        ):
            accept = hashlib.sha1(
                (
                    self.headers["Sec-WebSocket-Key"]
                    + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"
                ).encode()
            ).digest()
            self.protocol_version = "HTTP/1.1"
            self.send_response(101)
            self.send_header("Upgrade", "websocket")
            self.send_header("Connection", "Upgrade")
            self.send_header("Sec-WebSocket-Accept", base64.b64encode(accept).decode())
            self.end_headers()
            for start in (1, 7, 13, 19):
                data = json.dumps(
                    [f"Sample {i:03}" for i in range(start, start + 6)]
                ).encode()
                self.wfile.write(bytes((0x81, len(data))) + data)
                self.wfile.flush()
                self.server.batches += 1
                time.sleep(0.06)
            self.wfile.write(b"\x88\x02\x03\xe8")
            self.close_connection = True
        else:
            self.send_error(404)


@contextmanager
def serving(port):
    with ThreadingHTTPServer(("127.0.0.1", port), Service) as server:
        server.requests = []
        server.batches = 0
        thread = Thread(target=server.serve_forever, daemon=True)
        thread.start()
        try:
            yield server
        finally:
            server.shutdown()
            thread.join()
