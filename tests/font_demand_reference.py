#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-18
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Development-only WebKit/Blink witness for native font_demand_test cases."""
import argparse
import http.server
import json
from pathlib import Path
import subprocess
import threading

ROOT = Path(__file__).resolve().parents[1]
HTML = """<!doctype html><style>
span{display:inline-block;font-size:40px}
@font-face{font-family:Root;src:url(/root.ttf)}
html{font-family:Root;font-size:40px}body{font-family:serif;font-size:16px}
@font-face{font-family:Empty;src:url(/empty.ttf)}
@font-face{font-family:Hidden;src:url(/hidden.ttf)}
@font-face{font-family:Visibility;src:url(/visibility.ttf)}
@font-face{font-family:Visible;src:url(/visible.ttf)}
@font-face{font-family:Metric;src:url(/metric.ttf)}
@font-face{font-family:Fallback;src:url(/fallback.ttf)}
@font-face{font-family:Split;src:url(/split-pua.ttf);unicode-range:U+E000-E002}
@font-face{font-family:Split;src:url(/split-latin.ttf);unicode-range:U+00-7F}
#empty{font-family:Empty}#hidden{display:none;font-family:Hidden;width:10ch}
#visibility{visibility:hidden;font-family:Visibility}#visible{font-family:Visible}
#metric{font-family:Metric;font-size:40px;width:10ch;height:1px}
#fallback{font-family:serif,Fallback}#split{font-family:Split}
</style><div id=empty></div><div id=hidden>home</div><div id=visibility>home</div>
<div id=visible>home</div><div id=metric></div><div id=fallback>home</div><div id=split>home</div>
<span id=parent style="font-family:Metric;font-size:40px"><span id=child style="font-size:2ex;width:1em"></span></span>
<span id=root style="width:1rlh"></span>
<span id=calc style="font-family:Metric;--step:3ch;width:calc(var(--step)*2)"></span>
<div id=lhparent style="font-family:Metric;font-size:40px"><span id=lhchild style="font-family:serif;font-size:16px;line-height:2lh"></span></div>
<script>
function measure(){return [...document.querySelectorAll('div,span')].map(n=>({
  id:n.id,width:n.getBoundingClientRect().width,css:getComputedStyle(n).width,
  line:getComputedStyle(n).lineHeight}));}
(async()=>{measure();await document.fonts.ready;measure();await document.fonts.ready;
  globalThis.__wptResults=measure();globalThis.__wptFinished=true;})();
</script>"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--webkit", required=True, type=Path,
                        help="Built tools/webkit_reference.m runner")
    parser.add_argument("--chrome", required=True, type=Path)
    args = parser.parse_args()
    trace = []
    font = (ROOT / "tests/assets/icon-fonts/AsterIcons.ttf").read_bytes()

    class Handler(http.server.BaseHTTPRequestHandler):
        def log_message(self, *_):
            pass

        def do_GET(self):
            trace.append(self.path)
            if self.path == "/":
                data, mime = HTML.encode(), "text/html; charset=utf-8"
            elif self.path.endswith(".ttf"):
                data, mime = font, "font/ttf"
            else:
                self.send_error(404)
                return
            self.send_response(200)
            self.send_header("Content-Type", mime)
            self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            self.wfile.write(data)

    server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler)
    worker = threading.Thread(target=server.serve_forever, daemon=True)
    worker.start()
    url = f"http://127.0.0.1:{server.server_port}/"
    commands = [
        ("blink", ["node", str(ROOT / "tools/chromium_reference.mjs"),
                   str(args.chrome.resolve()), url]),
        ("webkit", [str(args.webkit.resolve()), url]),
    ]
    try:
        for name, command in commands:
            trace.clear()
            result = subprocess.run(command, text=True, capture_output=True, timeout=40)
            record = dict(browser=name, code=result.returncode, trace=list(trace),
                          stdout=result.stdout, stderr=result.stderr)
            print(json.dumps(record), flush=True)
            assert result.returncode == 0, record
            values = {item["id"]: item for item in json.loads(result.stdout)["results"]}
            for node, expected in {"metric": 200, "child": 40, "root": 40, "calc": 120}.items():
                assert abs(values[node]["width"] - expected) < 0.01, (name, node, values)
            assert values["hidden"]["width"] == 0 and values["hidden"]["css"] == "80px", values
            assert values["lhchild"]["line"] == "80px", values
            for unused in ["/empty.ttf", "/fallback.ttf", "/split-pua.ttf"]:
                assert unused not in trace, (name, trace)
            # Invisible text can affect geometry. A computed-style query on
            # display:none also needs the font when resolving its ch width.
            for needed in ["/root.ttf", "/hidden.ttf", "/visibility.ttf", "/visible.ttf",
                           "/metric.ttf", "/split-latin.ttf"]:
                assert trace.count(needed) == 1, (name, needed, trace)
    finally:
        server.shutdown()
        server.server_close()
        worker.join()
    print("PASS: WebKit/Blink font demand, computed metric units and unused fallback resources")


if __name__ == "__main__":
    main()
