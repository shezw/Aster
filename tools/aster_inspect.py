#!/usr/bin/env python3
# Aster | A S T E R | Remote Inspector CLI for Developers & AI | 2026-12-12
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Zero-dependency CLI client for the Aster Remote Inspector protocol.

Supports TCP NDJSON (`tcp://host:port`), Unix Domain Sockets (`unix:///path`),
and direct stdio spawning (`--spawn ./aster --app ...`).
"""
import argparse
import base64
import json
from pathlib import Path
import socket
import subprocess
import sys


class InspectorClient:
    def __init__(self, endpoint=None, spawn_cmd=None, timeout=10.0):
        self.sock = None
        self.proc = None
        self.rfile = None
        self.wfile = None
        self.next_id = 1
        self.timeout = timeout
        if spawn_cmd:
            self.proc = subprocess.Popen(
                spawn_cmd + ["--inspector", "stdio"],
                stdin=subprocess.PIPE,
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
            )
            self.rfile = self.proc.stdout
            self.wfile = self.proc.stdin
        elif endpoint.startswith("unix://"):
            path = endpoint[7:]
            self.sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
            self.sock.settimeout(timeout)
            self.sock.connect(path)
            self.rfile = self.sock.makefile("rb")
            self.wfile = self.sock.makefile("wb")
        else:
            hp = endpoint[6:] if endpoint.startswith("tcp://") else endpoint
            if ":" in hp:
                host, port_s = hp.rsplit(":", 1)
                host = host or "127.0.0.1"
            else:
                host, port_s = "127.0.0.1", hp
            self.sock = socket.create_connection((host, int(port_s)), timeout=timeout)
            self.sock.settimeout(timeout)
            self.rfile = self.sock.makefile("rb")
            self.wfile = self.sock.makefile("wb")

    def close(self):
        for f in (self.wfile, self.rfile):
            if f:
                try:
                    f.close()
                except OSError:
                    pass
        if self.sock:
            try:
                self.sock.close()
            except OSError:
                pass
        if self.proc:
            try:
                self.proc.wait(timeout=3)
            except subprocess.TimeoutExpired:
                self.proc.kill()
                self.proc.wait()

    def call(self, method, params=None):
        req_id = self.next_id
        self.next_id += 1
        msg = {"jsonrpc": "2.0", "id": req_id, "method": method}
        if params is not None:
            msg["params"] = params
        line = (json.dumps(msg, separators=(",", ":")) + "\n").encode("utf-8")
        self.wfile.write(line)
        self.wfile.flush()
        while True:
            raw = self.rfile.readline()
            if not raw:
                raise EOFError("Remote Inspector closed connection")
            resp = json.loads(raw.decode("utf-8"))
            if "id" not in resp:
                # Ignore unsolicited notifications while awaiting synchronous RPC reply
                continue
            if resp.get("id") != req_id:
                continue
            if "error" in resp:
                err = resp["error"]
                raise RuntimeError(f"RPC error {err.get('code')}: {err.get('message')}")
            return resp.get("result")

    def read_event(self):
        raw = self.rfile.readline()
        if not raw:
            return None
        return json.loads(raw.decode("utf-8"))


def fmt_bytes(n):
    if n >= 1024 * 1024:
        return f"{n / (1024 * 1024):.2f} MiB"
    if n >= 1024:
        return f"{n / 1024:.1f} KiB"
    return f"{n} B"


def print_dom(node, indent=0):
    pad = "  " * indent
    tag = node.get("tag")
    nid = node.get("nodeId")
    if tag:
        attrs = node.get("attributes") or {}
        id_part = f"#{attrs['id']}" if "id" in attrs else ""
        cls_part = ""
        if "class" in attrs and attrs["class"].strip():
            cls_part = "." + ".".join(attrs["class"].split()[:2])
        box = node.get("box")
        box_s = f" [{box['x']:.0f},{box['y']:.0f} {box['width']:.0f}x{box['height']:.0f}]" if box else ""
        hints = node.get("asterHints")
        hint_s = f" aster={json.dumps(hints, separators=(',', ':'))}" if hints else ""
        print(f"{pad}({nid}) <{tag}{id_part}{cls_part}>{box_s}{hint_s}")
    else:
        txt = (node.get("text") or "").strip().replace("\n", "\\n")
        if txt:
            print(f"{pad}({nid}) \"{txt[:60]}\"")
    for ch in node.get("children") or []:
        print_dom(ch, indent + 1)


def resolve_node_arg(client, target):
    if target.isdigit():
        return int(target)
    res = client.call("DOM.querySelector", {"selector": target})
    if not res or not res.get("nodeId"):
        raise RuntimeError(f"No element matches selector: {target}")
    return int(res["nodeId"])


def main():
    parser = argparse.ArgumentParser(description="Aster Remote Inspector CLI (Developer + AI)")
    parser.add_argument("--endpoint", default="tcp://127.0.0.1:9229",
                        help="tcp://host:port, unix:///path, or port")
    parser.add_argument("--spawn", nargs=argparse.REMAINDER,
                        help="Spawn aster_view_demo directly over stdio (must come last)")
    parser.add_argument("--json", action="store_true", help="Emit compact machine-readable JSON")
    parser.add_argument("--timeout", type=float, default=10.0)

    sub = parser.add_subparsers(dest="cmd", required=True)
    sub.add_parser("hello")
    sub.add_parser("summary")

    p_dom = sub.add_parser("dom")
    p_dom.add_argument("--depth", type=int, default=4)
    p_dom.add_argument("--selector", default=None)
    p_dom.add_argument("--text", action="store_true")

    p_style = sub.add_parser("style")
    p_style.add_argument("target", help="nodeId or CSS selector")
    p_style.add_argument("--props", default=None, help="Comma-separated CSS property names")
    p_style.add_argument("--non-default", action="store_true")

    p_set = sub.add_parser("set-style")
    p_set.add_argument("target", help="nodeId or CSS selector")
    p_set.add_argument("prop")
    p_set.add_argument("value")

    sub.add_parser("layers")

    p_mem = sub.add_parser("memory")
    p_mem.add_argument("--trim", action="store_true")

    p_prof = sub.add_parser("prof")
    p_prof.add_argument("--frames", type=int, default=16)
    p_prof.add_argument("--enable", action="store_true")
    p_prof.add_argument("--disable", action="store_true")
    p_prof.add_argument("--hotpath", action="store_true")
    p_prof.add_argument("--watch", action="store_true")

    p_cap = sub.add_parser("capture")
    p_cap.add_argument("output", type=Path)
    p_cap.add_argument("--region", default=None, help="x,y,w,h in physical pixels")

    p_res = sub.add_parser("resize")
    p_res.add_argument("width", type=int)
    p_res.add_argument("height", type=int)
    p_res.add_argument("--dpr", type=float, default=None)

    p_eval = sub.add_parser("eval")
    p_eval.add_argument("expression")

    p_click = sub.add_parser("click")
    p_click.add_argument("x", type=float)
    p_click.add_argument("y", type=float)

    p_ai = sub.add_parser("ai-bundle")
    p_ai.add_argument("--frames", type=int, default=16)

    sub.add_parser("resume")
    sub.add_parser("quit")

    args = parser.parse_args()
    client = InspectorClient(endpoint=args.endpoint, spawn_cmd=args.spawn, timeout=args.timeout)
    try:
        if args.cmd == "hello":
            res = client.call("Inspector.hello")
            if args.json:
                print(json.dumps(res, separators=(",", ":")))
            else:
                vp = res["viewport"]
                print(f"{res['runtime']} | backend={res['backend']} video={res['videoDriver']} "
                      f"viewport={vp['width']}x{vp['height']}@{vp['dpr']}x "
                      f"acc2d={res['features']['acc2dActive']} prof={res['profilerActive']}")
        elif args.cmd == "summary" or args.cmd == "ai-bundle":
            frames = getattr(args, "frames", 16)
            res = client.call("Inspector.aiSnapshot", {"frames": frames})
            if args.json or args.cmd == "ai-bundle":
                print(json.dumps(res, separators=(",", ":")))
            else:
                sess = res["session"]
                heap = res["memory"]["heap"]
                vram = res["memory"]["vram"]
                ltel = res["layers"]["telemetry"]
                psum = res["profiler"]["summary"]
                print(f"Target:  {sess['runtime']} ({sess['backend']}/{sess['videoDriver']}) "
                      f"{sess['viewport']['width']}x{sess['viewport']['height']}")
                print(f"Page:    {res['page']['url']} (dom={res['page']['domNodeCount']} view={res['page']['viewNodeCount']})")
                lim = "unlimited" if heap["unlimited"] else fmt_bytes(heap["limitBytes"])
                print(f"Heap:    {fmt_bytes(heap['liveBytes'])} / {lim} (peak={fmt_bytes(heap['peakBytes'])}, {heap['utilizationPct']:.1f}%)")
                print(f"VRAM:    {fmt_bytes(vram['liveBytes'])} (peak={fmt_bytes(vram['peakBytes'])}, acc2d={vram['acc2dActive']})")
                print(f"Layers:  count={ltel['layerCount']} hits={ltel['surfaceHits']} renders={ltel['surfaceRenders']} live={fmt_bytes(ltel['liveBytes'])}")
                if psum.get("sampleCount", 0) > 0:
                    print(f"Frames:  n={psum['sampleCount']} avg={psum['avgMs']:.2f}ms p95={psum['p95Ms']:.2f}ms max={psum['maxMs']:.2f}ms estFps={psum['estFps']:.1f}")
                    for h in psum.get("hints") or []:
                        print(f"  [HINT] {h}")
        elif args.cmd == "dom":
            params = {"depth": args.depth, "includeText": args.text}
            if args.selector:
                params["rootNodeId"] = resolve_node_arg(client, args.selector)
            res = client.call("DOM.getDocument", params)
            if args.json:
                print(json.dumps(res, separators=(",", ":")))
            else:
                print_dom(res["root"])
        elif args.cmd == "style":
            nid = resolve_node_arg(client, args.target)
            params = {"nodeId": nid, "nonDefaultOnly": args.non_default}
            if args.props:
                params["properties"] = [p.strip() for p in args.props.split(",") if p.strip()]
            res = client.call("CSS.getComputedStyle", params)
            if args.json:
                print(json.dumps(res, separators=(",", ":")))
            else:
                print(f"Node ({nid}) {res['hint']} | asterHints={json.dumps(res['asterHints'])}")
                for k, v in res["properties"].items():
                    print(f"  {k}: {v}")
        elif args.cmd == "set-style":
            nid = resolve_node_arg(client, args.target)
            res = client.call("CSS.setInlineStyle", {"nodeId": nid, "property": args.prop, "value": args.value})
            print(json.dumps(res, separators=(",", ":")))
        elif args.cmd == "layers":
            res = client.call("Layers.getTree")
            if args.json:
                print(json.dumps(res, separators=(",", ":")))
            else:
                t = res["telemetry"]
                print(f"Layers={t['layerCount']} (solid={t['solidLayers']} direct={t['directLayers']} scroll={t['scrollWindowLayers']}) "
                      f"hits={t['surfaceHits']} renders={t['surfaceRenders']} live={fmt_bytes(t['liveBytes'])}/{fmt_bytes(t['budgetBytes'])}")
                for L in res["layers"]:
                    r = L["screenRect"]
                    print(f"  [{L['index']}] {L['kind']:14s} base={int(L['isBase'])} hit={int(L['surfaceHit'])} "
                          f"hw={int(L['hwBacked'])} rect={r['x']},{r['y']} {r['width']}x{r['height']} "
                          f"bytes={fmt_bytes(L['bytes'])} policy={L['policy']} owner={L['ownerHint']}")
                ac = res["asterCache"]
                print(f"AsterCache: entries={ac['totalEntries']} live={fmt_bytes(ac['liveBytes'])} "
                      f"| damage: build={res['damage']['buildReason']} render={res['damage']['renderReason']}")
        elif args.cmd == "memory":
            if args.trim:
                trim_res = client.call("Memory.trim")
                if not args.json:
                    print(f"Trimmed: reclaimed {fmt_bytes(trim_res['reclaimedBytes'])}")
            res = client.call("Memory.getBudget")
            if args.json:
                print(json.dumps(res, separators=(",", ":")))
            else:
                h = res["heap"]
                v = res["vram"]
                c = res["compositor"]
                e = res["external"]
                lim = "unlimited" if h["unlimited"] else fmt_bytes(h["limitBytes"])
                print(f"Heap:       live={fmt_bytes(h['liveBytes'])} peak={fmt_bytes(h['peakBytes'])} limit={lim} ({h['utilizationPct']:.1f}%) blocks={h['liveBlocks']} fail={h['allocationFailures']}")
                print(f"VRAM:       live={fmt_bytes(v['liveBytes'])} peak={fmt_bytes(v['peakBytes'])} surfaces={v['surfaceCount']} hwFills={v['ops']['hwFills']} hwBlits={v['ops']['hwBlits']} cpuFallback={v['ops']['cpuFallbacks']}")
                print(f"Compositor: live={fmt_bytes(c['liveBytes'])} layers={fmt_bytes(c['layerCompBytes'])} asterCache={fmt_bytes(c['asterCacheBytes'])} evictions={c['evictions']}")
                print(f"External:   framebuffer={fmt_bytes(e['displayTargetBytes'])} inspectorOverhead={fmt_bytes(e['inspectorOverheadBytes'])}")
        elif args.cmd == "prof":
            if args.enable:
                print(json.dumps(client.call("Profiler.enable", {"hotpath": args.hotpath})))
            elif args.disable:
                print(json.dumps(client.call("Profiler.disable")))
            elif args.watch:
                client.call("Profiler.enable", {"hotpath": args.hotpath})
                client.call("Inspector.subscribe", {"events": ["Profiler.frame"]})
                try:
                    while True:
                        ev = client.read_event()
                        if not ev:
                            break
                        if ev.get("method") != "Profiler.frame":
                            continue
                        fp = ev["params"]
                        if args.json:
                            print(json.dumps(fp, separators=(",", ":")), flush=True)
                        else:
                            st = fp["stagesMs"]
                            dm = fp["damage"]
                            print(f"#{fp['frameSeq']:4d} total={fp['totalMs']:6.2f}ms "
                                  f"(upd={st['update']:.2f} prep={st['prepare']:.2f} ren={st['render']:.2f}) "
                                  f"rect={dm['width']}x{dm['height']} all={int(dm['all'])} reason={dm['damageReason']} "
                                  f"layers={fp['layerComp']['layers']} heap={fmt_bytes(fp['memoryWatermark']['heapLiveBytes'])}",
                                  flush=True)
                except KeyboardInterrupt:
                    pass
            else:
                res = client.call("Profiler.getFrames", {"limit": args.frames})
                if args.json:
                    print(json.dumps(res, separators=(",", ":")))
                else:
                    s = res["summary"]
                    print(f"Profiler active={res['active']} captured={res['capturedFrames']} samples={s.get('sampleCount', 0)}")
                    if s.get("sampleCount", 0) > 0:
                        print(f"  avg={s['avgMs']:.2f}ms p50={s['p50Ms']:.2f}ms p95={s['p95Ms']:.2f}ms max={s['maxMs']:.2f}ms "
                              f"upd={s['updateSharePct']:.0f}% prep={s['prepareSharePct']:.0f}% ren={s['renderSharePct']:.0f}%")
                        for h in s.get("hints") or []:
                            print(f"  [HINT] {h}")
        elif args.cmd == "capture":
            params = {}
            if args.region:
                x, y, w, h = (int(p) for p in args.region.split(","))
                params["region"] = {"x": x, "y": y, "width": w, "height": h}
            res = client.call("Page.capture", params)
            args.output.write_bytes(base64.b64decode(res["dataBase64"]))
            if args.json:
                print(json.dumps({"path": str(args.output), "width": res["width"], "height": res["height"], "byteLength": res["byteLength"]}))
            else:
                print(f"Saved {res['width']}x{res['height']} PNG ({res['byteLength']} bytes) -> {args.output}")
        elif args.cmd == "resize":
            params = {"width": args.width, "height": args.height}
            if args.dpr is not None:
                params["dpr"] = args.dpr
            print(json.dumps(client.call("Page.resize", params)))
        elif args.cmd == "eval":
            res = client.call("Runtime.evaluate", {"expression": args.expression})
            if args.json:
                print(json.dumps(res, separators=(",", ":")))
            else:
                prefix = "Uncaught " if res["threw"] else ""
                print(f"{prefix}{res['value']}")
        elif args.cmd == "click":
            print(json.dumps(client.call("Input.dispatch", {"type": "click", "x": args.x, "y": args.y})))
        elif args.cmd == "resume":
            print(json.dumps(client.call("Runtime.resume")))
        elif args.cmd == "quit":
            print(json.dumps(client.call("Runtime.quit")))
    finally:
        client.close()


if __name__ == "__main__":
    main()
