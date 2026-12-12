#!/usr/bin/env python3
# Aster | A S T E R | Remote Inspector end-to-end test (Meditation + TCP/WS/UDS/stdio) | 2026-12-12
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""End-to-end verification for Aster Remote Inspector across transports & backends."""
import base64
import hashlib
import json
import os
from pathlib import Path
import socket
import struct
import subprocess
import sys
import tempfile
import time
import zlib

ROOT = Path(__file__).resolve().parents[1]
CLI_TOOL = ROOT / "tools" / "aster_inspect.py"


def decode_png_rgba(data):
    assert data.startswith(b"\x89PNG\r\n\x1a\n"), "invalid PNG signature"
    pos = 8
    w = h = 0
    comp = bytearray()
    while pos < len(data):
        size, = struct.unpack_from(">I", data, pos)
        kind = data[pos + 4:pos + 8]
        chunk = data[pos + 8:pos + 8 + size]
        pos += 12 + size
        if kind == b"IHDR":
            w, h, depth, ctype, _, _, _ = struct.unpack(">IIBBBBB", chunk)
            assert depth == 8 and ctype == 6
        elif kind == b"IDAT":
            comp.extend(chunk)
        elif kind == b"IEND":
            break
    raw = zlib.decompress(comp)
    stride = w * 4 + 1
    assert len(raw) == h * stride
    pixels = b"".join(raw[y * stride + 1:(y + 1) * stride] for y in range(h))
    return w, h, pixels


class NdjsonSession:
    def __init__(self, rfile, wfile):
        self.rfile = rfile
        self.wfile = wfile
        self.next_id = 1
        self.events = []

    def call(self, method, params=None):
        req_id = self.next_id
        self.next_id += 1
        msg = {"jsonrpc": "2.0", "id": req_id, "method": method}
        if params is not None:
            msg["params"] = params
        self.wfile.write((json.dumps(msg, separators=(",", ":")) + "\n").encode("utf-8"))
        self.wfile.flush()
        while True:
            line = self.rfile.readline()
            assert line, f"EOF waiting for reply to {method}"
            obj = json.loads(line.decode("utf-8"))
            if "id" not in obj:
                self.events.append(obj)
                continue
            if obj["id"] == req_id:
                assert "error" not in obj, f"{method} failed: {obj['error']}"
                return obj["result"]


def wait_endpoint(proc):
    deadline = time.monotonic() + 10.0
    while time.monotonic() < deadline:
        line = proc.stderr.readline()
        if not line:
            break
        text = line.decode("utf-8", errors="replace").strip()
        if text.startswith("inspector="):
            return text.split("=", 1)[1]
    raise RuntimeError("did not receive inspector=<endpoint> line from host")


def test_ws_handshake_and_rpc(host, port):
    # 1. Built-in Web DevTools HTML UI at GET /
    with socket.create_connection((host, port), timeout=5) as s:
        s.sendall(b"GET / HTTP/1.1\r\nHost: localhost\r\n\r\n")
        resp = b""
        while True:
            chunk = s.recv(8192)
            if not chunk:
                break
            resp += chunk
    assert b"200 OK" in resp and b"text/html" in resp and b"Aster DevTools" in resp, resp[:400]

    # 2. JSON discovery at GET /json
    with socket.create_connection((host, port), timeout=5) as s:
        s.sendall(b"GET /json HTTP/1.1\r\nHost: localhost\r\n\r\n")
        resp = b""
        while True:
            chunk = s.recv(4096)
            if not chunk:
                break
            resp += chunk
    assert b"200 OK" in resp and b'"inspector":"aster"' in resp, resp

    # 2. RFC 6455 WebSocket upgrade + masked text frame RPC
    key = base64.b64encode(os.urandom(16)).decode("ascii")
    expected_accept = base64.b64encode(
        hashlib.sha1((key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11").encode("ascii")).digest()
    ).decode("ascii")
    with socket.create_connection((host, port), timeout=5) as s:
        req = (
            f"GET / HTTP/1.1\r\n"
            f"Host: {host}:{port}\r\n"
            f"Upgrade: websocket\r\n"
            f"Connection: Upgrade\r\n"
            f"Sec-WebSocket-Key: {key}\r\n"
            f"Sec-WebSocket-Version: 13\r\n\r\n"
        ).encode("ascii")
        s.sendall(req)
        hdr = b""
        while b"\r\n\r\n" not in hdr:
            hdr += s.recv(1024)
        assert b"101 Switching Protocols" in hdr and expected_accept.encode("ascii") in hdr, hdr

        # Send masked WebSocket text frame
        payload = json.dumps({"jsonrpc": "2.0", "id": 99, "method": "Inspector.hello"}).encode("utf-8")
        mask = b"\x12\x34\x56\x78"
        masked = bytes(payload[i] ^ mask[i & 3] for i in range(len(payload)))
        assert len(payload) < 126
        frame = bytes([0x81, 0x80 | len(payload)]) + mask + masked
        s.sendall(frame)

        # Read server unmasked frame
        b01 = s.recv(2)
        assert len(b01) == 2 and (b01[0] & 0x0F) == 0x1
        plen = b01[1] & 0x7F
        if plen == 126:
            plen, = struct.unpack(">H", s.recv(2))
        elif plen == 127:
            plen, = struct.unpack(">Q", s.recv(8))
        body = b""
        while len(body) < plen:
            body += s.recv(plen - len(body))
        obj = json.loads(body.decode("utf-8"))
        assert obj["id"] == 99 and obj["result"]["protocolVersion"] == "1.0", obj


def make_test_app(root, font_src):
    for f in Path(font_src).glob("*.[ot]tf"):
        (root / f.name).symlink_to(f)
    (root / "extra.css").write_text(".panel { border-radius: 4px; }\n")
    (root / "index.html").write_text("""<!doctype html>
<html>
<head>
<title>Inspector E2E</title>
<link rel="stylesheet" href="extra.css">
<style>
  html, body { margin: 0; padding: 0; width: 100%; height: 100%; background: #102030; color: #ddeeff; }
  #card {
    position: absolute; left: 20px; top: 20px; width: 120px; height: 60px;
    background: #2080c0;
    --aster-layer: force;
    --aster-item: card;
  }
  #btn {
    position: absolute; left: 20px; top: 100px; width: 100px; height: 40px;
    background: #30a050; border: 0; color: #fff;
  }
</style>
</head>
<body>
  <div id="card" class="panel">Card</div>
  <button id="btn">Click</button>
  <div id="scratch"><span>old</span></div>
  <script>
    globalThis.clicks = 0;
    globalThis.drags = 0;
    globalThis.tickCount = 0;
    const btn = document.getElementById('btn');
    btn.addEventListener('click', () => {
      globalThis.clicks++;
      document.getElementById('card').style.backgroundColor = '#cc4422';
    });
    document.addEventListener('pointermove', (e) => {
      if (e.buttons & 1) globalThis.drags++;
    });
    function pulse() {
      globalThis.tickCount++;
      const c = document.getElementById('card');
      c.style.left = (20 + (globalThis.tickCount % 5)) + 'px';
      if (globalThis.tickCount < 4) setTimeout(pulse, 15);
    }
    setTimeout(pulse, 15);
  </script>
</body>
</html>
""")


def main():
    binary = str(Path(sys.argv[1]).resolve())
    backend = sys.argv[2]
    font_src = sys.argv[3]

    with tempfile.TemporaryDirectory() as tmp:
        app = Path(tmp) / "app"
        app.mkdir()
        make_test_app(app, font_src)

        # ---- 1. TCP NDJSON + WebSocket + Pause/Resume + Live Tuning + Profiler + CLI ----
        proc = subprocess.Popen(
            [binary, "--app", str(app), "--meditation", "--backend", backend,
             "--viewport", "200x160", "--budget-mib", "8",
             "--inspector", "tcp://127.0.0.1:0", "--inspector-pause"],
            stdout=subprocess.PIPE, stderr=subprocess.PIPE
        )
        try:
            ep = wait_endpoint(proc)
            assert ep.startswith("tcp://127.0.0.1:"), ep
            hp = ep[6:]
            host, port_s = hp.rsplit(":", 1)
            port = int(port_s)

            # Verify HTTP discovery + RFC 6455 WebSocket on the same TCP port
            test_ws_handshake_and_rpc(host, port)

            # Connect NDJSON client
            sock = socket.create_connection((host, port), timeout=5)
            sock.settimeout(8.0)
            sess = NdjsonSession(sock.makefile("rb"), sock.makefile("wb"))

            hello = sess.call("Inspector.hello")
            assert hello["backend"] == backend and hello["videoDriver"] == "meditation"
            assert hello["paused"] is True and hello["viewport"]["width"] == 200

            # Enable profiler + subscribe before resuming so we capture frames from frame 1
            sess.call("Profiler.enable", {"hotpath": True})
            sess.call("Inspector.subscribe", {"events": ["Profiler.frame", "Runtime.console"]})
            res_resume = sess.call("Runtime.resume")
            assert res_resume["paused"] is False

            # Wait briefly for initial pulse frames to commit
            time.sleep(0.2)

            # Verify DOM, CSS, BoxModel, HitTest
            doc = sess.call("DOM.getDocument", {"depth": 4})
            assert doc["totalNodes"] > 0 and doc["root"]["tag"] == "#document"

            qcard = sess.call("DOM.querySelector", {"selector": "#card"})
            card_id = qcard["nodeId"]
            assert card_id > 0

            box = sess.call("DOM.getBoxModel", {"nodeId": card_id})
            assert box["laidOut"] is True and box["content"]["width"] == 120

            hits = sess.call("DOM.hitTest", {"x": 50, "y": 115})
            assert hits["count"] >= 1 and any("btn" in (h.get("hint") or "") for h in hits["hits"]), hits

            style = sess.call("CSS.getComputedStyle", {"nodeId": card_id, "properties": ["width", "height", "background-color"]})
            assert style["properties"]["width"] == "120px"
            assert style["asterHints"]["layer"] == "force"
            assert style["asterHints"]["item"] == "card"

            # Live style & DOM attribute/text edit + Screencast + PNG capture verification
            sess.call("Page.startScreencast", {"maxFps": 20, "onlyWhenDirty": True})
            sess.call("DOM.setAttribute", {"nodeId": card_id, "name": "data-tuned", "value": "yes"})
            sess.call("DOM.setText", {"nodeId": card_id, "text": "Tuned"})
            sess.call("CSS.setInlineStyle", {"nodeId": card_id, "property": "background-color", "value": "#de5b28"})
            time.sleep(0.12)
            cap = sess.call("Page.capture", {"region": {"x": 30, "y": 30, "width": 16, "height": 16}})
            cw, ch, px = decode_png_rgba(base64.b64decode(cap["dataBase64"]))
            assert (cw, ch) == (16, 16)
            assert px[:4] == bytes([0xde, 0x5b, 0x28, 0xff]), f"unexpected pixel {list(px[:4])}"
            sc_events = [e for e in sess.events if e.get("method") == "Page.screencastFrame"]
            assert len(sc_events) >= 1 and sc_events[-1]["params"]["width"] == 200, sc_events
            sess.call("Page.stopScreencast")

            # Input dispatch click + drag pointer streaming -> JS handlers fire
            sess.call("Input.dispatch", {"type": "click", "x": 50, "y": 115})
            sess.call("Input.dispatch", {"type": "pointer", "action": "down", "pointerType": "mouse", "button": 0, "buttons": 1, "x": 30, "y": 30})
            sess.call("Input.dispatch", {"type": "pointer", "action": "move", "pointerType": "mouse", "buttons": 1, "x": 60, "y": 40})
            sess.call("Input.dispatch", {"type": "pointer", "action": "up", "pointerType": "mouse", "button": 0, "buttons": 0, "x": 60, "y": 40})
            sess.call("Input.dispatch", {"type": "key", "action": "press", "key": "a", "code": "KeyA", "modifiers": 1})
            time.sleep(0.08)
            ev_clicks = sess.call("Runtime.evaluate", {"expression": "globalThis.clicks"})
            assert ev_clicks["threw"] is False and ev_clicks["value"] == "1", ev_clicks
            ev_drags = sess.call("Runtime.evaluate", {"expression": "globalThis.drags"})
            assert ev_drags["threw"] is False and int(ev_drags["value"]) >= 1, ev_drags

            # Live HTML editing (getOuterHTML, setInnerHTML, setOuterHTML, removeNode)
            qscr = sess.call("DOM.querySelector", {"selector": "#scratch"})
            scr_id = qscr["nodeId"]
            assert scr_id > 0
            oh = sess.call("DOM.getOuterHTML", {"nodeId": scr_id})
            assert "old" in oh["html"], oh
            sess.call("DOM.setInnerHTML", {"nodeId": scr_id, "html": "<em id='edited'>new</em>"})
            qed = sess.call("DOM.querySelector", {"selector": "#edited"})
            assert qed["nodeId"] > 0
            rrep = sess.call("DOM.setOuterHTML", {"nodeId": qed["nodeId"], "html": "<b id='replaced'>ok</b>"})
            assert rrep["replaced"] is True and rrep["newNodeId"] > 0
            rrem = sess.call("DOM.removeNode", {"nodeId": rrep["newNodeId"]})
            assert rrem["removed"] is True
            assert sess.call("DOM.querySelector", {"selector": "#replaced"})["nodeId"] is None

            # HTML edit MUST preserve JS addEventListener bindings via in-place reconciliation
            qbtn = sess.call("DOM.querySelector", {"selector": "#btn"})
            btn_id = qbtn["nodeId"]
            assert btn_id > 0
            rbtn = sess.call("DOM.setOuterHTML", {"nodeId": btn_id, "html": '<button id="btn" data-edited="1">Click Edited</button>'})
            assert rbtn["newNodeId"] == btn_id, rbtn
            sess.call("Input.dispatch", {"type": "click", "x": 50, "y": 115})
            time.sleep(0.08)
            ev_clicks2 = sess.call("Runtime.evaluate", {"expression": "globalThis.clicks"})
            assert ev_clicks2["threw"] is False and ev_clicks2["value"] == "2", ev_clicks2

            # Console $0 (selectedNodeId) and $_ (last result)
            ev_d0 = sess.call("Runtime.evaluate", {"expression": "$0.id", "selectedNodeId": card_id})
            assert ev_d0["threw"] is False and ev_d0["value"] == '"card"', ev_d0
            ev_du = sess.call("Runtime.evaluate", {"expression": "$_.toUpperCase()"})
            assert ev_du["threw"] is False and ev_du["value"] == '"CARD"', ev_du

            # Live CSS editing (setInlineCssText, getStyleSheets, setStyleSheetText, getMatchedStyles, setRuleDeclarations)
            sess.call("CSS.setInlineCssText", {"nodeId": card_id, "cssText": "width: 140px; background-color: #2080c0;"})
            st2 = sess.call("CSS.getComputedStyle", {"nodeId": card_id, "properties": ["width"]})
            assert st2["properties"]["width"] == "140px", st2
            sheets = sess.call("CSS.getStyleSheets")
            assert sheets["count"] >= 2, sheets
            live_res = sess.call("CSS.setStyleSheetText", {"createLive": True, "text": "#card { height: 84px !important; }"})
            assert live_res["updated"] is True and live_res["nodeId"] > 0
            st3 = sess.call("CSS.getComputedStyle", {"nodeId": card_id, "properties": ["height"]})
            assert st3["properties"]["height"] == "84px", st3

            # Chrome/Safari Cascade Styles: element.style -> matchedRules -> inherited (child -> parent)
            ms = sess.call("CSS.getMatchedStyles", {"nodeId": card_id})
            assert any(d["name"] == "width" and d["value"] == "140px" for d in ms["inlineDeclarations"]), ms
            assert len(ms["matchedRules"]) >= 2, ms
            assert any("#card" in r["selector"] for r in ms["matchedRules"]), ms
            assert any(a["hint"] == "body" for a in ms["inherited"]), ms
            # Edit a matched rule live (disable height !important -> falls back to 60px)
            live_rule = next(r for r in ms["matchedRules"] if r["sheetNodeId"] == live_res["nodeId"])
            toggled = [{**d, "disabled": True} if d["name"] == "height" else d for d in live_rule["declarations"]]
            sess.call("CSS.setRuleDeclarations", {
                "sheetNodeId": live_rule["sheetNodeId"],
                "ruleIndex": live_rule["ruleIndex"],
                "declarations": toggled,
            })
            st4 = sess.call("CSS.getComputedStyle", {"nodeId": card_id, "properties": ["height"]})
            assert st4["properties"]["height"] == "60px", st4
            # Edit inherited body rule color while preserving body's non-inheritable background
            body_inh = next(a for a in ms["inherited"] if a["hint"] == "body")
            body_rule = body_inh["matchedRules"][0]
            patched_body = [{**d, "value": "#112233"} if d["name"] == "color" else d for d in body_rule["declarations"]]
            sess.call("CSS.setRuleDeclarations", {
                "sheetNodeId": body_rule["sheetNodeId"],
                "ruleIndex": body_rule["ruleIndex"],
                "declarations": patched_body,
            })
            st5 = sess.call("CSS.getComputedStyle", {"nodeId": card_id, "properties": ["color"]})
            assert "17, 34, 51" in st5["properties"]["color"] or "#112233" in st5["properties"]["color"], st5
            st_body = sess.call("CSS.getComputedStyle", {"nodeId": body_inh["nodeId"], "properties": ["background-color"]})
            assert "16, 32, 48" in st_body["properties"]["background-color"], st_body

            # Network & Files (Resources) verification
            nlog = sess.call("Network.getLog", {"limit": 64})
            assert nlog["count"] >= 2, nlog
            assert any("index.html" in e["url"] for e in nlog["entries"]), nlog
            assert any("extra.css" in e["url"] for e in nlog["entries"]), nlog
            npol = sess.call("Network.getPolicy")
            assert "localFilesAllowed" in npol and npol["localFilesAllowed"] is True
            flist = sess.call("Resources.listFiles")
            assert flist["fileCount"] >= 2 and any(f["path"] == "extra.css" for f in flist["files"]), flist
            assert flist["assetCount"] >= 2, flist
            fread = sess.call("Resources.readFile", {"path": "extra.css"})
            assert fread["encoding"] == "utf8" and "border-radius" in fread["text"], fread
            sess.call("Network.clear")
            assert sess.call("Network.getLog")["count"] == 0

            # Safe RT-only getter inspection (must NOT invoke throwing getter)
            ev_getter = sess.call("Runtime.evaluate", {"expression": "({get trap(){throw Error('boom')}})"})
            assert ev_getter["threw"] is False and "[Getter]" in ev_getter["value"], ev_getter

            # Layers + Memory + Profiler + AI Snapshot
            layers = sess.call("Layers.getTree")
            assert "telemetry" in layers and "layers" in layers and "asterCache" in layers

            mem = sess.call("Memory.getBudget")
            assert mem["heap"]["limitBytes"] == 8 * 1024 * 1024
            assert mem["heap"]["liveBytes"] > 0 and mem["external"]["displayTargetBytes"] == 200 * 160 * 4
            assert mem["external"]["inspectorOverheadBytes"] > 0
            sess.call("Memory.trim")

            prof = sess.call("Profiler.getFrames", {"limit": 16})
            assert prof["active"] is True and prof["capturedFrames"] >= 1
            assert prof["summary"]["sampleCount"] >= 1 and len(sess.events) >= 1

            ai = sess.call("Inspector.aiSnapshot", {"frames": 8})
            assert all(k in ai for k in ("session", "page", "memory", "layers", "profiler"))

            # Page.resize dynamic check
            rsz = sess.call("Page.resize", {"width": 160, "height": 120})
            assert rsz["width"] == 160 and rsz["height"] == 120
            cap2 = sess.call("Page.capture")
            assert cap2["width"] == 160 and cap2["height"] == 120

            # Test CLI tool against live TCP endpoint
            cli_out = subprocess.check_output(
                [sys.executable, str(CLI_TOOL), "--endpoint", ep, "ai-bundle", "--frames", "4"],
                text=True, timeout=10
            )
            cli_json = json.loads(cli_out)
            assert cli_json["session"]["backend"] == backend

            # Page.reload, Page.navigate & location.reload() (must NOT UAF on rebind, must record Network!)
            sess.call("Page.reload", {"clearNetwork": True})
            time.sleep(0.18)
            nrel = sess.call("Network.getLog", {"limit": 64})
            assert nrel["count"] >= 2 and any("index.html" in e["url"] for e in nrel["entries"]), nrel
            sess.call("Page.navigate", {"url": "index.html?nav=1"})
            time.sleep(0.18)
            pinfo_nav = sess.call("Page.getInfo")
            assert "nav=1" in pinfo_nav["url"], pinfo_nav
            sess.call("Runtime.evaluate", {"expression": "location.reload()"})
            time.sleep(0.18)
            assert sess.call("Network.getLog", {"limit": 64})["count"] >= 4

            # Graceful quit
            sess.call("Runtime.quit")
            sock.close()
            out, err = proc.communicate(timeout=10)
            assert proc.returncode == 0 and b"status=ok exceptions=0" in out, (proc.returncode, out, err)
        finally:
            if proc.poll() is None:
                proc.kill()
                proc.wait()

        # ---- 2. Unix Domain Socket transport ----
        uds_path = Path(tmp) / "aster.sock"
        proc_u = subprocess.Popen(
            [binary, "--app", str(app), "--meditation", "--backend", backend,
             "--viewport", "100x80", "--inspector", f"unix://{uds_path}"],
            stdout=subprocess.PIPE, stderr=subprocess.PIPE
        )
        try:
            ep_u = wait_endpoint(proc_u)
            assert ep_u == f"unix://{uds_path}", ep_u
            us = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
            us.settimeout(5.0)
            us.connect(str(uds_path))
            usess = NdjsonSession(us.makefile("rb"), us.makefile("wb"))
            info = usess.call("Page.getInfo")
            assert info["title"] == "Inspector E2E" and info["viewport"]["width"] == 100
            usess.call("Runtime.quit")
            us.close()
            out_u, err_u = proc_u.communicate(timeout=10)
            assert proc_u.returncode == 0 and b"status=ok" in out_u, (proc_u.returncode, out_u, err_u)
        finally:
            if proc_u.poll() is None:
                proc_u.kill()
                proc_u.wait()

        # ---- 3. stdio transport + ASTER_ACC2D_PROF=1 stderr compatibility ----
        env = {**os.environ, "ASTER_ACC2D_PROF": "1"}
        proc_s = subprocess.Popen(
            [binary, "--app", str(app), "--meditation", "--backend", backend,
             "--viewport", "100x80", "--inspector", "stdio"],
            stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE, env=env
        )
        try:
            ssess = NdjsonSession(proc_s.stdout, proc_s.stdin)
            h_s = ssess.call("Inspector.hello")
            assert h_s["profilerActive"] is True, "ASTER_ACC2D_PROF=1 must activate structured profiler"
            pf_s = ssess.call("Profiler.getFrames", {"limit": 8})
            assert pf_s["capturedFrames"] >= 1
            ssess.call("Runtime.quit")
            proc_s.stdin.close()
            _, err_s = proc_s.communicate(timeout=10)
            assert proc_s.returncode == 0, (proc_s.returncode, err_s)
            assert b"[PROF:view]" in err_s and b"status=ok" in err_s, err_s
        finally:
            if proc_s.poll() is None:
                proc_s.kill()
                proc_s.wait()

    print(f"PASS: remote_inspector E2E ({backend}: TCP/NDJSON, WS, HTTP, UDS, stdio, CLI, ASTER_ACC2D_PROF)")


if __name__ == "__main__":
    main()
