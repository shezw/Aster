# Aster | A S T E R | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Check fragment navigation, screen position and session-history return with native input."""
import argparse
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
import json
import os
from pathlib import Path
import subprocess
import tempfile
import threading

from PIL import Image
from search_task import HERE, aster_record, chromium_actions


class DocumentSite(SimpleHTTPRequestHandler):
    def do_GET(self):
        if self.path in ("/document_task.html", "/nested_document.html"):
            self.server.documents += 1
        super().do_GET()

    def log_message(self, *_):
        pass


def run(args, server, work, stage):
    filename = "nested_document.html" if stage == "nested" else "document_task.html"
    url = f"http://127.0.0.1:{server.server_port}/{filename}"
    steps = [("down", 80, 72), ("up", 80, 72)]
    if stage == "back":
        steps += [("down", 60, 22), ("up", 60, 22)]
    before = server.documents
    png, raw = work / (stage + ".png"), work / (stage + ".argb")
    if args.engine == "aster":
        replay = work / "input.ainp"
        replay.write_bytes(aster_record(steps))
        command = [args.binary, "--app", args.app, "--entry", url, "--backend", args.backend,
                   "--budget-mib", "unlimited", "--deny-remote-local", "--dump", raw,
                   "--run-ms", "1000", "--replay", replay]
        if not args.window:
            command.append("--headless")
    else:
        actions = work / "actions.json"
        actions.write_text(json.dumps(chromium_actions(steps) if args.engine == "blink" else steps))
        command = (["node", HERE.parents[1] / "tools/chromium_reference.mjs", args.binary, url, actions]
                   if args.engine == "blink" else [args.binary, url, "--actions", actions])
    env = dict(os.environ, ASTER_REFERENCE_VIEWPORT="800x480", ASTER_REFERENCE_PNG=str(png))
    process = subprocess.run(command, env=env, capture_output=True, text=True, timeout=45)
    if args.engine == "aster":
        states = [json.loads(line[15:]) for line in process.stderr.splitlines() if line.startswith("DOCUMENT_STATE ")]
        state = states[-1] if states else {}
        if raw.is_file() and raw.stat().st_size == 800 * 480 * 4:
            Image.frombytes("RGBA", (800, 480), raw.read_bytes(), "raw", "BGRA").save(png)
    else:
        state = json.loads(process.stdout)["results"] if process.returncode == 0 else {}
    expected = ((255, 255, 255) if stage == "back" else (40, 171, 120))
    pixel = None
    if png.exists():
        with Image.open(png) as original:
            frame = original.convert("RGB").resize((800, 480))
            pixel = frame.getpixel((300, 145) if stage == "nested" else (410, 68))
            if args.frames:
                args.frames.mkdir(exist_ok=True, parents=True)
                renderer = args.backend if args.engine == "aster" else "reference"
                frame.save(args.frames / f"{args.engine}-{renderer}-{stage}.png")
    top, scroll = state.get("top"), state.get("scroll")
    arrived = (top is not None and abs(top - 48) <= 1 and scroll == 672
               and state.get("target") == "details" and state.get("hit") == "details")
    prior = state.get("beforeBack") or {}
    restored = (top == 720 and scroll == 0 and state.get("target") is None and
                abs(prior.get("top", -100) - 48) <= 1 and prior.get("target") == "details")
    nested = (top == 134 and scroll == 0 and state.get("paneScroll") == 570
              and state.get("target") == "章" and state.get("hit") == "章")
    positions = {"jump": arrived, "back": restored, "nested": nested}
    return dict(stage=stage, engine=args.engine, backend=args.backend if args.engine=="aster" else None,
                host=process.stdout.strip() if args.engine=="aster" else None,
                state=state, pixel=pixel, document_requests=server.documents-before,
                completed=process.returncode == 0, diagnostics=process.stderr[-600:] if process.returncode else None,
                passed=process.returncode == 0 and positions[stage]
                and pixel == expected and server.documents-before == 1)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("engine", choices=["aster","blink","webkit"])
    p.add_argument("binary", type=Path)
    p.add_argument("--app", type=Path)
    p.add_argument("--backend", default="cairo", choices=["roman","cairo","thorvg"])
    p.add_argument("--window", action="store_true")
    p.add_argument("--frames", type=Path)
    p.add_argument("--output", type=Path)
    args = p.parse_args()
    if args.engine == "aster" and not args.app:
        p.error("Aster needs --app for test fonts")
    with ThreadingHTTPServer(("127.0.0.1", 0), partial(DocumentSite, directory=HERE)) as server:
        server.documents = 0
        thread = threading.Thread(target=server.serve_forever, daemon=True)
        thread.start()
        try:
            with tempfile.TemporaryDirectory() as directory:
                rows = [run(args, server, Path(directory), stage) for stage in ("jump","back","nested")]
        finally:
            server.shutdown()
            thread.join()
    # A return to the initial state proves traversal only when the jump was observed.
    rows[1]["passed"] = rows[1]["passed"] and rows[0]["passed"]
    report = json.dumps(rows, ensure_ascii=False, indent=2)
    print(report)
    if args.output:
        args.output.write_text(report + "\n")
    return int(not all(row["passed"] for row in rows))


if __name__ == "__main__":
    raise SystemExit(main())
