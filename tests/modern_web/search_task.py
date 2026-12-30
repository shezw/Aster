# Aster | A S T E R | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Drive a native GET-form task and check the actual request at the destination."""
import argparse
import html
import json
import os
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import struct
import subprocess
import tempfile
import threading
from urllib.parse import parse_qsl, urlencode, urlsplit


HERE = Path(__file__).resolve().parent
TERM = "标准 Web & C++"
EXPECTED = [("lang", "zh"), ("q", TERM), ("action", "Search")]


class Site(BaseHTTPRequestHandler):
    def do_GET(self):
        url = urlsplit(self.path)
        if url.path == "/search":
            body = (HERE / "search.html").read_bytes()
        elif url.path == "/results":
            query = parse_qsl(url.query, keep_blank_values=True)
            self.server.results.append(query)
            term = dict(query).get("q", "")
            payload = json.dumps({"query": query}, ensure_ascii=True).replace("<", "\\u003c")
            body = ('<!doctype html><meta charset=utf-8><style>body{margin:0;background:white}'
                    '#result{margin:0;padding:8px 16px;height:48px;font:24px sans-serif;'
                    'line-height:48px;color:#111;background:#cef0de}</style>'
                    f'<h1 id="result">{html.escape(term)}</h1>'
                    f'<a id="article" href="/article?{urlencode({"q": term})}">Read result</a>'
                    f'<script>globalThis.__wptResults={payload};'
                    'console.log("SEARCH_RESULT "+document.getElementById("result").textContent);'
                    'globalThis.__wptFinished=true;</script>').encode()
        elif url.path == "/article":
            term = dict(parse_qsl(url.query)).get("q", "")
            body = ('<!doctype html><meta charset=utf-8><title>Search article</title>'
                    '<style>body{margin:0;background:white}h1{margin:0;padding:8px 16px;'
                    'height:48px;font:24px/48px sans-serif;color:#111;background:#f8deaa}</style>'
                    f'<h1>Article / {html.escape(term)}</h1>').encode()
        else:
            self.send_error(404)
            return
        self.send_response(200)
        self.send_header("Content-Type", "text/html; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *_):
        pass


def actions(submit):
    steps = [("down", 32, 32), ("up", 32, 32), ("text", TERM)]
    if submit == "click":
        return steps + [("down", 240, 32), ("up", 240, 32)]
    return steps + [("keydown", "Enter"), ("keyup", "Enter")]


def aster_record(steps):
    kinds = {"down": 0, "up": 2, "text": 7, "keydown": 5, "keyup": 6}
    stream = bytearray()
    for kind, *values in steps:
        text = values[0].encode() if kind == "text" else b""
        packet = bytearray(156 + len(text))
        packet[:4] = b"AIN1"
        struct.pack_into("<IIIQQIIi", packet, 4, len(packet), kinds[kind], 0, 0, 1, 0, int(kind == "down"), 0)
        if kind in ("down", "up"):
            struct.pack_into("<ff", packet, 44, *values)
        if kind in ("keydown", "keyup"):
            key = values[0].encode()
            packet[92:92 + len(key)] = key
        struct.pack_into("<I", packet, 88, len(text))
        packet[156:] = text
        stream.extend(packet)
    return stream


def chromium_actions(steps):
    driver = []
    for kind, *values in steps:
        if kind in ("down", "up"):
            command = "Input.dispatchMouseEvent"
            params = dict(type="mousePressed" if kind == "down" else "mouseReleased", x=values[0],
                          y=values[1], button="left", buttons=int(kind == "down"), clickCount=1)
        elif kind == "text":
            command, params = "Input.insertText", {"text": values[0]}
        else:
            command = "Input.dispatchKeyEvent"
            params = dict(type="keyDown" if kind == "keydown" else "keyUp", key="Enter", code="Enter",
                          windowsVirtualKeyCode=13, text="\r" if kind == "keydown" else "")
        driver.append(dict(method=command, params=params))
    return driver


def run(args, site, mode, work):
    from PIL import Image
    url = f"http://127.0.0.1:{site.server_port}/search"
    site.results.clear()
    steps = actions(mode)
    image_path = work / (mode + ".png")
    if args.engine == "aster":
        replay = work / "input.ainp"
        replay.write_bytes(aster_record(steps))
        command = [args.binary, "--app", args.app, "--entry", url, "--backend", args.backend,
                   "--deny-remote-local", "--budget-mib", "unlimited", "--run-ms", "1500",
                   "--replay", replay, "--dump", work / (mode + ".argb")]
        if not args.window:
            command.append("--meditation")
    elif args.engine == "blink":
        driver = work / "actions.json"
        driver.write_text(json.dumps(chromium_actions(steps)))
        command = ["node", HERE.parents[1] / "tools/chromium_reference.mjs", args.binary, url, driver]
    else:
        driver = work / "actions.json"
        driver.write_text(json.dumps(steps))
        command = [args.binary, url, "--actions", driver]
    env = dict(os.environ, ASTER_REFERENCE_VIEWPORT="800x480", ASTER_REFERENCE_PNG=str(image_path))
    process = subprocess.run(command, capture_output=True, text=True, env=env, timeout=45)
    records = [json.loads(line.removeprefix("SEARCH_EVENT ")) for line in process.stderr.splitlines()
               if line.startswith("SEARCH_EVENT ")]
    if args.engine == "aster":
        reached = ("SEARCH_RESULT " + TERM) in process.stderr.splitlines()
        raster = work / (mode + ".argb")
        if raster.is_file() and raster.stat().st_size == 800 * 480 * 4:
            Image.frombytes("RGBA", (800,480), raster.read_bytes(), "raw", "BGRA").save(image_path)
    else:
        reached = process.returncode == 0 and json.loads(process.stdout)["results"]["query"] == [list(p) for p in EXPECTED]
    painted = False
    if image_path.exists():
        with Image.open(image_path) as image:
            # WebKit's window backing store may have a different device scale.
            frame = image.convert("RGB").resize((800,480))
            ink = sum(max(pixel) < 128 for pixel in frame.crop((12,4,300,60)).getdata())
            painted = frame.getpixel((500,32)) == (206,240,222) and frame.getpixel((500,100)) == (255,255,255) and ink > 40
            if args.frames:
                args.frames.mkdir(parents=True,exist_ok=True)
                image.save(args.frames / f"{args.engine}-{args.backend if args.engine == 'aster' else 'reference'}-{mode}.png")
    return dict(engine=args.engine, backend=args.backend if args.engine == "aster" else None,
                host=process.stdout.strip() if args.engine == "aster" else None,
                mode=mode, runner=process.returncode, requests=list(site.results), result_document=reached,
                input_trace=records, result_painted=painted,
                passed=process.returncode == 0 and site.results == [EXPECTED] and reached and painted,
                diagnostics=process.stderr[-1000:] if process.returncode else None)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("engine", choices=("aster", "blink", "webkit"))
    parser.add_argument("binary", type=Path)
    parser.add_argument("--app", type=Path, help="mounted app providing Aster host fonts")
    parser.add_argument("--backend", choices=("roman","cairo","thorvg"), default="cairo")
    parser.add_argument("--window", action="store_true", help="present Aster frames through the SDL window")
    parser.add_argument("--output", type=Path)
    parser.add_argument("--frames", type=Path, help="keep the actual result-page images")
    args = parser.parse_args()
    if args.engine == "aster" and not args.app:
        parser.error("Aster requires --app")
    with ThreadingHTTPServer(("127.0.0.1", 0), Site) as site, tempfile.TemporaryDirectory() as temp:
        site.results = []
        thread = threading.Thread(target=site.serve_forever, daemon=True)
        thread.start()
        try:
            results = [run(args, site, mode, Path(temp)) for mode in ("click", "enter")]
        finally:
            site.shutdown()
            thread.join()
    report = json.dumps(results, indent=2, ensure_ascii=False) + "\n"
    if args.output:
        args.output.write_text(report)
    print(report, end="")
    return int(any(not row["passed"] for row in results))


if __name__ == "__main__":
    raise SystemExit(main())
