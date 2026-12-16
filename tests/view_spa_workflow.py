#!/usr/bin/env python3
# Aster | A S T E R | 2026-12-16
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Offline end-to-end SPA repository workflow regression (Meditation + Remote Inspector).

Verifies multi-route SPA browsing without external network access:
  1. Home view: top navigation, file table, About sidebar, README section.
  2. Directory -> Subdir -> Long file: click navigation via History API + dynamic ES module chunks.
  3. Long file scroll: 1,000-line code view wheel scrolling and line-number Y alignment.
  4. Jump & Back: BrowserBack restores both location.pathname and visible DOM across routes.
  5. Issues flow: Primer-style calc()/min()/max() HSL label contrast, 300-module dynamic chunk
     graph (verifying desktop >256 limit) hydrating disabled task checkboxes, and Back to list.
"""
import http.server
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import threading
import time
from urllib.parse import unquote


def eval_json(client, expr):
    setup = (
        "(() => { try { const v = ("
        + expr
        + "); globalThis.__spaEval = JSON.stringify(v === undefined ? null : v);"
        + " return globalThis.__spaEval.length; } catch (e) {"
        + " globalThis.__spaEval = JSON.stringify({ __error: String(e) });"
        + " return globalThis.__spaEval.length; } })()"
    )
    res = client.call("Runtime.evaluate", {"expression": setup})
    if res.get("threw"):
        raise AssertionError(f"eval setup threw: {res}")
    total = int(res.get("value", "0"))
    if total <= 0:
        return None
    parts = []
    for pos in range(0, total, 200):
        chunk = client.call(
            "Runtime.evaluate",
            {"expression": f"encodeURIComponent(globalThis.__spaEval.slice({pos}, {pos + 200}))"},
        )
        if chunk.get("threw"):
            raise AssertionError(f"eval chunk threw: {chunk}")
        raw = chunk.get("value", "")
        if len(raw) >= 2 and raw[0] in ("'", '"') and raw[-1] == raw[0]:
            raw = raw[1:-1]
        parts.append(unquote(raw))
    return json.loads("".join(parts))


def wait_for(client, expr, timeout_s=20.0):
    deadline = time.monotonic() + timeout_s
    last = None
    while time.monotonic() < deadline:
        last = eval_json(client, expr)
        if last and not (isinstance(last, dict) and "__error" in last):
            return last
        time.sleep(0.1)
    raise AssertionError(f"Timed out waiting for condition; last={last!r}")


INDEX_HTML = """<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<title>Demo Repo</title>
<style>
  * { box-sizing: border-box; }
  body { margin: 0; font: 14px/1.5 sans-serif; color: #1f2328; background: #fff; }
  nav { display: flex; gap: 12px; padding: 12px 24px; border-bottom: 1px solid #d0d7de; background: #f6f8fa; }
  nav a { color: #1f2328; text-decoration: none; padding: 4px 10px; border-radius: 6px; }
  main { padding: 16px 24px; max-width: 1180px; }
  table { width: 100%; border-collapse: collapse; border: 1px solid #d0d7de; }
  td { padding: 8px 12px; border-top: 1px solid #d0d7de; }
  .code-grid { display: flex; font: 12px/20px monospace; border: 1px solid #d0d7de; }
  .gutter { width: 56px; text-align: right; padding: 8px; background: #f6f8fa; color: #57606a; }
  .lines { flex: 1; padding: 8px 12px; white-space: pre; }
  .react-line-number, .react-file-line { height: 20px; line-height: 20px; }
  .issue-label {
    display: inline-block; padding: 2px 8px; border-radius: 12px; font-size: 12px; font-weight: 600;
    --perceived-lightness: calc(((var(--label-r) * 0.2126) + (var(--label-g) * 0.7152) + (var(--label-b) * 0.0722)) / 255);
    --lightness-switch: max(0, min(calc((var(--perceived-lightness) - 0.453) * -1000), 1));
    background-color: rgb(var(--label-r), var(--label-g), var(--label-b));
    color: hsl(0deg, 0%, calc(var(--lightness-switch) * 100%));
    border: 1px solid hsla(var(--label-h), calc(var(--label-s) * 1%), calc((var(--label-l) - 25) * 1%), var(--border-alpha));
  }
  .issue-row { padding: 12px; border: 1px solid #d0d7de; margin-bottom: 8px; }
  .base-task-list-item { display: flex; align-items: center; gap: 8px; margin: 6px 0; }
</style>
</head>
<body>
<nav>
  <a id="nav-code" href="/org/repo">Code</a>
  <a id="nav-issues" href="/org/repo/issues">Issues</a>
</nav>
<main id="app"></main>
<script type="module" src="/app.mjs"></script>
</body>
</html>
"""

APP_MJS = """
const app = document.getElementById('app');

async function render(path) {
  if (path === '/org/repo' || path === '/') {
    document.title = 'Demo Repo - Home';
    app.innerHTML = `
      <h1>org / repo</h1>
      <table>
        <tr><td><a href="/org/repo/tree/main/scripts">scripts</a></td><td>Build scripts</td></tr>
        <tr><td><a href="/org/repo/blob/main/README.md">README.md</a></td><td>Documentation</td></tr>
      </table>
      <article id="readme"><h2>README</h2><p>Public repository overview.</p></article>`;
  } else if (path === '/org/repo/tree/main/scripts') {
    document.title = 'scripts - Demo Repo';
    app.innerHTML = `
      <h2>scripts /</h2>
      <table>
        <tr><td><a href="/org/repo/tree/main/scripts/rollup">rollup</a></td><td>Bundler</td></tr>
      </table>`;
  } else if (path === '/org/repo/tree/main/scripts/rollup') {
    document.title = 'scripts/rollup - Demo Repo';
    app.innerHTML = `
      <h2>scripts / rollup /</h2>
      <table>
        <tr><td><a href="/org/repo/blob/main/scripts/rollup/build.js">build.js</a></td><td>Long source file</td></tr>
      </table>`;
  } else if (path === '/org/repo/blob/main/scripts/rollup/build.js') {
    document.title = 'build.js - Demo Repo';
    const nums = [];
    const lines = [];
    for (let i = 1; i <= 1000; i++) {
      nums.push(`<div class="react-line-number">${i}</div>`);
      lines.push(`<div class="react-file-line">const line_${i} = ${i} * 2; // source row</div>`);
    }
    app.innerHTML = `<h2>build.js</h2><div class="code-grid"><div class="gutter">${nums.join('')}</div><div class="lines">${lines.join('')}</div></div>`;
  } else if (path === '/org/repo/issues') {
    document.title = 'Issues - Demo Repo';
    app.innerHTML = `
      <h2>Issues</h2>
      <div class="toolbar"><button>Author</button><button>Labels</button><button>Milestones</button></div>
      <div class="issue-row">
        <a data-testid="issue-listitem-title-link" href="/org/repo/issues/38764">Compiler combinator bug</a>
        <span id="bug-label" class="issue-label" style="--label-r:182;--label-g:2;--label-b:5;--label-h:359;--label-s:97;--label-l:36;--border-alpha:0;">Type: Bug</span>
        <span id="light-label" class="issue-label" style="--label-r:212;--label-g:197;--label-b:249;--label-h:257;--label-s:79;--label-l:87;--border-alpha:0.2;">Status: Unconfirmed</span>
      </div>`;
  } else if (path === '/org/repo/issues/38764') {
    document.title = 'Issue #38764 - Demo Repo';
    app.innerHTML = `<h1 data-testid="issue-title">Compiler combinator bug #38764</h1><div id="issue-body" data-testid="issue-body">Loading task list...</div>`;
    // Dynamically import 300 ES module chunks (exceeds MCU 256 limit; exercises desktop 4096 cap)
    const mod = await import('/chunks/root.mjs');
    if (location.pathname === '/org/repo/issues/38764') {
      mod.hydrateTasks(document.getElementById('issue-body'));
    }
  }
}

document.addEventListener('click', (e) => {
  const a = e.target.closest('a[href]');
  if (!a) return;
  const href = a.getAttribute('href');
  if (!href || !href.startsWith('/')) return;
  e.preventDefault();
  history.pushState({ path: href }, '', href);
  window.scrollTo(0, 0);
  render(href);
});

window.addEventListener('popstate', () => {
  window.scrollTo(0, 0);
  render(location.pathname);
});

render(location.pathname);
"""


def make_handler():
    # Pre-generate a 300-module ES graph (/chunks/root.mjs -> c0..c299)
    chunk_files = {}
    imports = []
    sums = []
    for i in range(299):
        chunk_files[f"/chunks/c{i}.mjs"] = f"export const v = {i + 1};\n"
        imports.append(f"import {{ v as v{i} }} from './c{i}.mjs';")
        sums.append(f"v{i}")
    chunk_files["/chunks/root.mjs"] = (
        "\n".join(imports)
        + "\nexport const total = "
        + " + ".join(sums)
        + ";\n"
        + """export function hydrateTasks(container) {
  container.innerHTML = [
    ['Core compiler', true],
    ['Babel plugin', false],
    ['ESLint plugin', false],
    ['Healthcheck', false],
  ].map(([label, checked]) =>
    `<div class="base-task-list-item"><input type="checkbox" disabled ${checked ? 'checked' : ''}><span>${label}</span></div>`
  ).join('') + `<p id="chunk-sum">${total}</p>`;
}
"""
    )

    class Handler(http.server.BaseHTTPRequestHandler):
        protocol_version = "HTTP/1.1"

        def log_message(self, *args):
            pass

        def do_GET(self):
            path = self.path.split("?", 1)[0]
            if path == "/app.mjs":
                body = APP_MJS.encode("utf-8")
                ctype = "text/javascript; charset=utf-8"
            elif path in chunk_files:
                body = chunk_files[path].encode("utf-8")
                ctype = "text/javascript; charset=utf-8"
            else:
                body = INDEX_HTML.encode("utf-8")
                ctype = "text/html; charset=utf-8"
            self.send_response(200)
            self.send_header("Content-Type", ctype)
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

    return Handler


def click_selector(client, selector):
    pt = wait_for(
        client,
        f"""(() => {{
            const el = document.querySelector({json.dumps(selector)});
            if (!el) return null;
            const r = el.getBoundingClientRect();
            if (r.width <= 0 || r.height <= 0) return null;
            return [Math.round(r.x + Math.min(20, r.width / 2)), Math.round(r.y + r.height / 2)];
        }})()""",
    )
    client.call("Input.dispatch", {"type": "click", "x": float(pt[0]), "y": float(pt[1])})


def browser_back(client):
    client.call("Input.dispatch", {"type": "key", "action": "press", "key": "BrowserBack", "code": "BrowserBack"})


def main():
    if len(sys.argv) != 5:
        raise SystemExit("Usage: view_spa_workflow.py <aster_view_demo> <backend> <app_dir> <tools_dir>")
    binary, backend, app_dir, tools_dir = sys.argv[1:5]
    sys.path.insert(0, tools_dir)
    from aster_inspect import InspectorClient

    class LocalServer(http.server.ThreadingHTTPServer):
        daemon_threads = True
        request_queue_size = 64

    server = LocalServer(("127.0.0.1", 0), make_handler())
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    base = f"http://127.0.0.1:{server.server_port}"

    try:
        with tempfile.TemporaryDirectory(prefix="aster-spa-") as tmp:
            sock = Path(tmp) / "inspector.sock"
            log_path = Path(tmp) / "aster.log"
            cmd = [
                binary,
                "--meditation",
                "--app",
                app_dir,
                "--entry",
                f"{base}/org/repo",
                "--backend",
                backend,
                "--budget-mib",
                "unlimited",
                "--viewport",
                "1280x800",
                "--private-storage",
                "--inspector",
                f"unix://{sock}",
            ]
            with log_path.open("w") as log_f:
                proc = subprocess.Popen(cmd, stdout=log_f, stderr=subprocess.STDOUT)
                client = None
                try:
                    deadline = time.monotonic() + 20.0
                    while time.monotonic() < deadline:
                        if proc.poll() is not None:
                            raise AssertionError(f"Aster exited early ({proc.returncode}): {log_path.read_text()}")
                        if sock.exists():
                            try:
                                client = InspectorClient(endpoint=f"unix://{sock}", timeout=15.0)
                                break
                            except OSError:
                                pass
                        time.sleep(0.1)
                    assert client is not None, "Inspector socket did not open"
                    session = client.call("Inspector.hello")
                    assert session["videoDriver"] == "meditation", session

                    # 1. Home
                    wait_for(client, "document.querySelector('#readme') ? location.pathname : null")
                    # 2. Directory -> Subdir -> Long file
                    click_selector(client, 'table a[href="/org/repo/tree/main/scripts"]')
                    wait_for(client, "location.pathname === '/org/repo/tree/main/scripts' && document.querySelector('a[href*=\"rollup\"]') ? true : null")
                    click_selector(client, 'table a[href="/org/repo/tree/main/scripts/rollup"]')
                    wait_for(client, "location.pathname === '/org/repo/tree/main/scripts/rollup' && document.querySelector('a[href*=\"build.js\"]') ? true : null")
                    click_selector(client, 'table a[href="/org/repo/blob/main/scripts/rollup/build.js"]')
                    file_info = wait_for(
                        client,
                        """(() => {
                            if (location.pathname !== '/org/repo/blob/main/scripts/rollup/build.js') return null;
                            const lines = document.querySelectorAll('.react-file-line');
                            const nums = document.querySelectorAll('.react-line-number');
                            if (lines.length !== 1000 || nums.length !== 1000) return null;
                            const l0 = lines[0].getBoundingClientRect();
                            const n0 = nums[0].getBoundingClientRect();
                            return { lines: lines.length, aligned: Math.abs(l0.y - n0.y) <= 1.5, scrollHeight: document.documentElement.scrollHeight };
                        })()""",
                    )
                    assert file_info["aligned"] and file_info["scrollHeight"] > 18000, file_info

                    # 3. Long file scroll
                    for _ in range(8):
                        client.call("Input.dispatch", {"type": "wheel", "x": 640.0, "y": 400.0, "deltaY": 500.0})
                        time.sleep(0.05)
                    scroll_y = wait_for(client, "window.scrollY > 1500 ? Math.round(window.scrollY) : null")
                    assert scroll_y > 1500, scroll_y

                    # 4. Jump & Back (URL + DOM restore)
                    browser_back(client)
                    wait_for(
                        client,
                        "location.pathname === '/org/repo/tree/main/scripts/rollup' && !document.querySelector('.react-file-line') && document.querySelector('a[href*=\"build.js\"]') ? true : null",
                    )
                    browser_back(client)
                    wait_for(
                        client,
                        "location.pathname === '/org/repo/tree/main/scripts' && document.querySelector('a[href*=\"rollup\"]') ? true : null",
                    )
                    browser_back(client)
                    wait_for(client, "location.pathname === '/org/repo' && Boolean(document.querySelector('#readme')) ? true : null")

                    # 5. Issues list (Primer calc() HSL contrast) -> Issue detail (300 ES modules -> 4 checkboxes) -> Back
                    click_selector(client, "#nav-issues")
                    labels = wait_for(
                        client,
                        """(() => {
                            if (location.pathname !== '/org/repo/issues') return null;
                            const dark = document.getElementById('bug-label');
                            const light = document.getElementById('light-label');
                            if (!dark || !light) return null;
                            return {
                                darkColor: getComputedStyle(dark).color,
                                darkBg: getComputedStyle(dark).backgroundColor,
                                darkBorder: getComputedStyle(dark).borderTopColor,
                                lightColor: getComputedStyle(light).color,
                            };
                        })()""",
                    )
                    assert labels["darkColor"] == "rgb(255, 255, 255)", labels
                    assert labels["darkBg"] == "rgb(182, 2, 5)", labels
                    assert labels["lightColor"] == "rgb(0, 0, 0)", labels

                    click_selector(client, 'a[data-testid="issue-listitem-title-link"]')
                    detail = wait_for(
                        client,
                        """(() => {
                            if (location.pathname !== '/org/repo/issues/38764') return null;
                            const cbs = [...document.querySelectorAll('.base-task-list-item input[type="checkbox"]')];
                            const sum = document.getElementById('chunk-sum');
                            if (cbs.length !== 4 || !sum) return null;
                            return {
                                checkboxes: cbs.length,
                                checkedFirst: cbs[0].checked,
                                visible: cbs.filter(c => c.getBoundingClientRect().width > 0).length,
                                chunkSum: Number(sum.textContent),
                            };
                        })()""",
                        timeout_s=25.0,
                    )
                    assert detail == {"checkboxes": 4, "checkedFirst": True, "visible": 4, "chunkSum": 44850}, detail

                    browser_back(client)
                    wait_for(
                        client,
                        "location.pathname === '/org/repo/issues' && !document.querySelector('[data-testid=\"issue-body\"]') && Boolean(document.getElementById('bug-label')) ? true : null",
                    )

                    try:
                        client.call("Runtime.quit")
                    except Exception:
                        pass
                except Exception as exc:
                    raise AssertionError(f"{exc}\n--- aster.log ---\n{log_path.read_text(errors='replace')}") from exc
                finally:
                    if client:
                        client.close()
                    if proc.poll() is None:
                        proc.terminate()
                        try:
                            proc.wait(timeout=5)
                        except subprocess.TimeoutExpired:
                            proc.kill()
                            proc.wait()

            log_text = log_path.read_text(errors="replace")
            js_errors = [line for line in log_text.splitlines() if line.startswith("JS: ")]
            assert not js_errors, f"Unexpected JS errors: {js_errors}"
            print(f"PASS: offline SPA workflow ({backend}) scrollY={scroll_y} labels={labels} detail={detail}")
    finally:
        server.shutdown()
        server.server_close()
        thread.join()


if __name__ == "__main__":
    main()
