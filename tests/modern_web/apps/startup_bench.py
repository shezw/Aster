# Aster | Cross-engine cold/warm startup and 20->200 row scaling benchmark | 2026-12-01
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Measure cold/warm startup, FMP/TTI, CPU time, peak RSS, and 20->200 row scaling across Aster, Blink, and WebKit."""
import argparse
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import math
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import threading
import time

IS_MAC = sys.platform == "darwin"

CSS = """
* { box-sizing: border-box; }
body { margin: 0; font: 14px/1.4 'Noto Sans', sans-serif; background: #f6f7f9; color: #18202c; }
header { padding: 12px 16px; background: #1e293b; color: #fff; display: flex; justify-content: space-between; align-items: center; }
main { padding: 12px 16px; display: grid; grid-template-columns: repeat(2, minmax(0, 1fr)); gap: 10px; }
.row { background: #fff; border: 1px solid #d8dee9; border-radius: 8px; padding: 10px 12px; display: flex; justify-content: space-between; align-items: center; }
.tag { font-size: 12px; padding: 2px 8px; border-radius: 999px; background: #e2e8f0; color: #0f172a; }
.row.active { border-color: #0b5fff; background: #eef4ff; }
button { border: 1px solid #cbd5e1; background: #fff; border-radius: 6px; padding: 4px 10px; font: inherit; }
"""

JS = """
(() => {
  const list = document.getElementById('list');
  const status = document.getElementById('status');
  const rows = Number(document.body.dataset.rows || '20');
  const frag = document.createDocumentFragment();
  for (let i = 1; i <= rows; i++) {
    const card = document.createElement('div');
    card.className = 'row' + (i === 1 ? ' active' : '');
    const title = document.createElement('span');
    title.textContent = 'Item #' + i + ' — Aster Benchmark Row';
    const tag = document.createElement('span');
    tag.className = 'tag';
    tag.textContent = i % 2 ? 'Ready' : 'Cached';
    const btn = document.createElement('button');
    btn.type = 'button';
    btn.textContent = 'Open';
    btn.addEventListener('click', () => {
      status.textContent = 'Selected #' + i;
    });
    card.append(title, tag, btn);
    frag.appendChild(card);
  }
  list.appendChild(frag);
  status.textContent = 'Loaded ' + rows + ' rows';
  requestAnimationFrame(() => requestAnimationFrame(() => {
    window.__asterBenchReady = performance.now();
    window.__wptResults = [{ ready: window.__asterBenchReady }];
    window.__wptFinished = true;
    document.body.dataset.ready = '1';
  }));
})();
"""


def make_html(rows):
    return (
        f"<!doctype html><html lang='en'><head><meta charset='utf-8'>"
        f"<title>Startup Bench {rows}</title>"
        f"<link rel='stylesheet' href='/assets/style.css'>"
        f"</head><body data-rows='{rows}'>"
        f"<header><strong>Aster Startup Bench ({rows})</strong><span id='status'>Booting</span></header>"
        f"<main id='list'></main>"
        f"<script src='/assets/app.js'></script>"
        f"</body></html>"
    ).encode("utf-8")


class BenchServer:
    def __init__(self, delay_ms=0):
        self.delay_s = delay_ms / 1000.0
        self.hits = 0
        self.lock = threading.Lock()
        self.pages = {20: make_html(20), 200: make_html(200)}
        self.css = CSS.encode("utf-8")
        self.js = JS.encode("utf-8")
        outer = self

        class Handler(BaseHTTPRequestHandler):
            def log_message(self, fmt, *args):
                pass

            def do_GET(self):
                if outer.delay_s > 0:
                    time.sleep(outer.delay_s)
                with outer.lock:
                    outer.hits += 1
                if self.path == "/app-20/index.html":
                    body, ctype = outer.pages[20], "text/html; charset=utf-8"
                elif self.path == "/app-200/index.html":
                    body, ctype = outer.pages[200], "text/html; charset=utf-8"
                elif self.path == "/assets/style.css":
                    body, ctype = outer.css, "text/css; charset=utf-8"
                elif self.path == "/assets/app.js":
                    body, ctype = outer.js, "application/javascript; charset=utf-8"
                else:
                    self.send_response(404)
                    self.end_headers()
                    return
                self.send_response(200)
                self.send_header("Content-Type", ctype)
                self.send_header("Content-Length", str(len(body)))
                self.send_header("Cache-Control", "public, max-age=3600")
                self.end_headers()
                self.wfile.write(body)

        self.httpd = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
        self.port = self.httpd.server_address[1]
        self.thread = threading.Thread(target=self.httpd.serve_forever, daemon=True)
        self.thread.start()

    def reset_hits(self):
        with self.lock:
            self.hits = 0

    def get_hits(self):
        with self.lock:
            return self.hits

    def close(self):
        self.httpd.shutdown()
        self.httpd.server_close()


def pct(vals, p):
    if not vals:
        return 0.0
    s = sorted(vals)
    idx = max(0, min(len(s) - 1, math.ceil(len(s) * p) - 1))
    return round(s[idx], 2)


def summarize(samples):
    walls = [x["wall_ms"] for x in samples]
    cpus = [x["cpu_ms"] for x in samples]
    rss = [x["rss_mib"] for x in samples]
    hits = [x["http_hits"] for x in samples]
    out = {
        "n": len(samples),
        "wall_p50_ms": pct(walls, 0.5),
        "wall_p95_ms": pct(walls, 0.95),
        "wall_max_ms": pct(walls, 1.0),
        "cpu_p50_ms": pct(cpus, 0.5),
        "cpu_p95_ms": pct(cpus, 0.95),
        "rss_p50_mib": pct(rss, 0.5),
        "rss_max_mib": pct(rss, 1.0),
        "http_hits_p50": pct(hits, 0.5),
    }
    if any(x.get("heap_mib") is not None for x in samples):
        heaps = [x["heap_mib"] for x in samples if x.get("heap_mib") is not None]
        out["heap_p50_mib"] = pct(heaps, 0.5)
    if any(x.get("doc_ready_ms") is not None for x in samples):
        docs = [x["doc_ready_ms"] for x in samples if x.get("doc_ready_ms") is not None]
        out["doc_ready_p50_ms"] = pct(docs, 0.5)
    return out


def spawn_wait4(cmd, env=None):
    t0 = time.perf_counter()
    proc = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, env=env)
    out_buf, err_buf = [], []

    def drain(stream, sink):
        sink.append(stream.read())

    t_out = threading.Thread(target=drain, args=(proc.stdout, out_buf))
    t_err = threading.Thread(target=drain, args=(proc.stderr, err_buf))
    t_out.start()
    t_err.start()
    _, status, ru = os.wait4(proc.pid, 0)
    wall_ms = (time.perf_counter() - t0) * 1000.0
    t_out.join()
    t_err.join()
    proc.stdout.close()
    proc.stderr.close()
    rc = os.waitstatus_to_exitcode(status)
    cpu_ms = (ru.ru_utime + ru.ru_stime) * 1000.0
    rss_mib = ru.ru_maxrss / (1024.0 * 1024.0) if IS_MAC else ru.ru_maxrss / 1024.0
    stdout = b"".join(out_buf).decode("utf-8", "replace")
    stderr = b"".join(err_buf).decode("utf-8", "replace")
    return rc, stdout, stderr, wall_ms, cpu_ms, rss_mib


def run_aster_once(binary, app, backend, url, cache_dir):
    cmd = [
        str(binary), "--app", str(app), "--entry", url,
        "--budget-mib", "unlimited", "--backend", backend,
        "--viewport", "800x480", "--meditation", "--frames", "2",
        "--cache-dir", str(cache_dir),
    ]
    rc, stdout, stderr, wall_ms, cpu_ms, ru_rss_mib = spawn_wait4(cmd)
    if rc != 0 or "status=ok exceptions=0" not in stdout:
        raise RuntimeError(f"Aster bench failed rc={rc}\n{stdout}\n{stderr}")
    m_rss = re.search(r"rss_peak=(\d+)", stdout)
    m_heap = re.search(r"heap_peak=(\d+)", stdout)
    rss_mib = int(m_rss.group(1)) / (1024.0 * 1024.0) if m_rss else ru_rss_mib
    heap_mib = int(m_heap.group(1)) / (1024.0 * 1024.0) if m_heap else None
    return {"wall_ms": wall_ms, "cpu_ms": cpu_ms, "rss_mib": rss_mib, "heap_mib": heap_mib}


BLINK_DRIVER = r"""
import {spawn, execFileSync} from 'node:child_process';
const [binary, url, profile] = process.argv.slice(2);
const t0 = performance.now();
const browser = spawn(binary, [
  '--headless=new', '--disable-gpu', '--no-first-run',
  '--disable-background-networking', '--disable-background-timer-throttling',
  '--disable-renderer-backgrounding', '--remote-debugging-port=0',
  '--user-data-dir=' + profile, '--window-size=800,480', 'about:blank'
], {stdio: ['ignore', 'ignore', 'pipe']});
let socket;
try {
  const wsUrl = await new Promise((resolve, reject) => {
    let err = '';
    browser.stderr.on('data', d => {
      err += d;
      const m = err.match(/DevTools listening on (ws:\/\/\S+)/);
      if (m) resolve(m[1]);
    });
    browser.once('exit', c => reject(new Error('chrome exit ' + c + ' ' + err)));
  });
  socket = new WebSocket(wsUrl);
  await new Promise((res, rej) => { socket.onopen = res; socket.onerror = rej; });
  let id = 0;
  const pending = new Map();
  socket.onmessage = ev => {
    const msg = JSON.parse(ev.data);
    if (pending.has(msg.id)) {
      const p = pending.get(msg.id); pending.delete(msg.id);
      msg.error ? p.rej(new Error(JSON.stringify(msg.error))) : p.res(msg.result);
    }
  };
  const call = (method, params = {}, sessionId) => new Promise((res, rej) => {
    const cur = ++id;
    pending.set(cur, {res, rej});
    const req = {id: cur, method, params};
    if (sessionId) req.sessionId = sessionId;
    socket.send(JSON.stringify(req));
  });
  const {targetInfos} = await call('Target.getTargets');
  const page = targetInfos.find(t => t.type === 'page') || {targetId: (await call('Target.createTarget', {url: 'about:blank'})).targetId};
  const {sessionId} = await call('Target.attachToTarget', {targetId: page.targetId, flatten: true});
  await call('Page.enable', {}, sessionId);
  await call('Emulation.setDeviceMetricsOverride', {width: 800, height: 480, deviceScaleFactor: 1, mobile: false}, sessionId);
  const navStart = performance.now();
  await call('Page.navigate', {url}, sessionId);
  let docReady = 0;
  for (let i = 0; i < 400; i++) {
    const r = await call('Runtime.evaluate', {expression: 'window.__asterBenchReady || 0', returnByValue: true}, sessionId);
    if (r.result && r.result.value > 0) { docReady = r.result.value; break; }
    await new Promise(r => setTimeout(r, 5));
  }
  const wallMs = performance.now() - t0;
  const navMs = performance.now() - navStart;
  let rssKb = 0;
  try {
    const out = execFileSync('ps', ['-ax', '-o', 'rss=,command='], {encoding: 'utf8'});
    for (const line of out.split('\n')) {
      if (line.includes(profile)) {
        const m = line.trim().match(/^(\d+)/);
        if (m) rssKb += Number(m[1]);
      }
    }
  } catch {}
  console.log(JSON.stringify({wall_ms: wallMs, nav_ms: navMs, doc_ready_ms: docReady, rss_mib: rssKb / 1024.0}));
} finally {
  if (socket) socket.close();
  browser.kill('SIGTERM');
}
"""


def run_blink_once(chrome_bin, url, profile_dir, driver_js):
    rc, stdout, stderr, wall_ms, cpu_ms, ru_rss_mib = spawn_wait4(
        ["node", str(driver_js), str(chrome_bin), url, str(profile_dir)]
    )
    if rc != 0:
        raise RuntimeError(f"Blink bench failed rc={rc}\n{stdout}\n{stderr}")
    data = json.loads(stdout.strip().splitlines()[-1])
    return {
        "wall_ms": data["wall_ms"],
        "doc_ready_ms": data["doc_ready_ms"],
        "cpu_ms": cpu_ms,
        "rss_mib": max(data["rss_mib"], ru_rss_mib),
    }


def run_webkit_once(webkit_bin, url, actions_file, png_path):
    env = dict(os.environ, ASTER_REFERENCE_VIEWPORT="800x480", ASTER_REFERENCE_PNG=str(png_path))
    rc, stdout, stderr, wall_ms, cpu_ms, ru_rss_mib = spawn_wait4(
        [str(webkit_bin), url, "--window", "--background"], env=env
    )
    if rc != 0:
        raise RuntimeError(f"WebKit bench failed rc={rc}\n{stdout}\n{stderr}")
    doc_ready = None
    try:
        parsed = json.loads(stdout.strip().splitlines()[-1])
        doc_ready = parsed["results"][0]["ready"]
    except Exception:
        pass
    return {"wall_ms": wall_ms, "doc_ready_ms": doc_ready, "cpu_ms": cpu_ms, "rss_mib": ru_rss_mib}


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--engine", choices=("aster", "blink", "webkit"), required=True)
    p.add_argument("--binary", type=Path, required=True)
    p.add_argument("--app", type=Path)
    p.add_argument("--backend", choices=("cairo", "thorvg"), default="cairo")
    p.add_argument("--repeats", type=int, default=8)
    p.add_argument("--delay-ms", type=int, default=0)
    p.add_argument("--output", type=Path, required=True)
    args = p.parse_args()

    srv = BenchServer(delay_ms=args.delay_ms)
    results = {
        "engine": args.engine,
        "backend": args.backend if args.engine == "aster" else args.engine,
        "platform": sys.platform,
        "delay_ms": args.delay_ms,
        "repeats": args.repeats,
        "cases": {},
    }
    try:
        with tempfile.TemporaryDirectory() as td:
            tmp = Path(td)
            driver_js = tmp / "blink_bench.mjs"
            driver_js.write_text(BLINK_DRIVER)
            wk_actions = tmp / "wk_actions.json"
            wk_actions.write_text(json.dumps([["at", 50], ["snapshot", "ready"]]))

            for rows in (20, 200):
                url = f"http://127.0.0.1:{srv.port}/app-{rows}/index.html"
                for mode in ("cold", "warm"):
                    warm_dir = tmp / f"warm-{rows}"
                    warm_dir.mkdir(exist_ok=True)
                    samples = []
                    if mode == "warm":
                        # Prime cache once before timing warm runs
                        if args.engine == "aster":
                            run_aster_once(args.binary, args.app, args.backend, url, warm_dir)
                        elif args.engine == "blink":
                            run_blink_once(args.binary, url, warm_dir, driver_js)
                        else:
                            run_webkit_once(args.binary, url, wk_actions, tmp / "wk_prime.png")

                    for i in range(args.repeats):
                        srv.reset_hits()
                        if mode == "cold":
                            run_dir = tmp / f"cold-{rows}-{i}"
                            run_dir.mkdir(exist_ok=True)
                        else:
                            run_dir = warm_dir
                        if args.engine == "aster":
                            rec = run_aster_once(args.binary, args.app, args.backend, url, run_dir)
                        elif args.engine == "blink":
                            rec = run_blink_once(args.binary, url, run_dir, driver_js)
                        else:
                            rec = run_webkit_once(args.binary, url, wk_actions, tmp / f"wk-{rows}-{mode}-{i}.png")
                        rec["http_hits"] = srv.get_hits()
                        samples.append(rec)
                    key = f"{mode}-{rows}"
                    results["cases"][key] = summarize(samples)
                    st = results["cases"][key]
                    print(
                        f"[{args.engine}/{results['backend']} delay={args.delay_ms}ms] {key:8s}: "
                        f"wall p50={st['wall_p50_ms']:6.1f}ms p95={st['wall_p95_ms']:6.1f}ms | "
                        f"cpu p50={st['cpu_p50_ms']:5.1f}ms | rss p50={st['rss_p50_mib']:5.1f}MiB | "
                        f"http_hits={st['http_hits_p50']}",
                        flush=True,
                    )
        c = results["cases"]
        results["scaling_200_vs_20"] = {
            "cold_wall_ratio": round(c["cold-200"]["wall_p50_ms"] / max(0.1, c["cold-20"]["wall_p50_ms"]), 2),
            "warm_wall_ratio": round(c["warm-200"]["wall_p50_ms"] / max(0.1, c["warm-20"]["wall_p50_ms"]), 2),
        }
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(json.dumps(results, indent=2) + "\n")
    finally:
        srv.close()


if __name__ == "__main__":
    main()
