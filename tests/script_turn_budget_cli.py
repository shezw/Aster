#!/usr/bin/env python3
# Aster | A S T E R | Per-turn script scheduling budget CLI verification | 2026-12-16
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""CLI-level acceptance tests for aster_document --turn-* budgeted scheduling."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile

binary = Path(sys.argv[1]).resolve()

PENDING_MICROTASKS = 1 << 0
PENDING_TASKS = 1 << 1
PENDING_RENDER = 1 << 2


def run_doc(root: Path, html: str, extra_args):
    (root / "index.html").write_text(html, encoding="utf-8")
    cmd = [str(binary), "--app", str(root), *sys.argv[2:], *extra_args]
    proc = subprocess.run(cmd, capture_output=True, text=True, timeout=30)
    records = {}
    for line in proc.stdout.splitlines():
        line = line.strip()
        if not line:
            continue
        item = json.loads(line)
        records[item["kind"]] = item
    return proc, records


def main():
    with tempfile.TemporaryDirectory(prefix="aster-turn-cli-") as tmp:
        base = Path(tmp)

        # 1. Two 0ms timers: first sets 'incomplete' via Promise.then, second sets 'complete'.
        # Budget mode with --run-ms 0 yields with ready tasks remaining and MUST NOT report ok/0.
        two_timers = (
            "<!doctype html><div id='out'>init</div><script>"
            "const out=document.getElementById('out');"
            "setTimeout(()=>{Promise.resolve().then(()=>{out.textContent='incomplete';});},0);"
            "setTimeout(()=>{out.textContent='complete';},0);"
            "</script>"
        )
        d1 = base / "case1"
        d1.mkdir()
        proc, rec = run_doc(d1, two_timers, ["--turn-max-microtasks", "1", "--run-ms", "0"])
        assert proc.returncode != 0, f"expected non-zero exit on yielded ready tasks: {rec}"
        assert rec["turn_summary"]["last_state"] == "yielded", rec
        assert (rec["turn_summary"]["pending"] & PENDING_TASKS) != 0, rec
        assert rec["result"]["status"] == "timed out", rec
        assert "dom" not in rec, f"incomplete DOM must not be emitted on timeout: {rec}"

        proc, rec = run_doc(d1, two_timers, ["--turn-max-microtasks", "1", "--run-ms", "200"])
        assert proc.returncode == 0, f"expected success with sufficient run-ms: {rec} {proc.stderr}"
        assert rec["turn_summary"]["last_state"] == "complete", rec
        assert rec["turn_summary"]["pending"] == 0, rec
        assert rec["turn_summary"]["turns"] >= 2 and rec["turn_summary"]["yields"] >= 1, rec
        assert rec["result"]["status"] == "ok", rec
        assert ">complete<" in rec["dom"]["html"], rec

        # Default mode without --turn-* preserves legacy contract.
        proc, rec = run_doc(d1, two_timers, ["--run-ms", "0"])
        assert proc.returncode == 0, f"legacy default mode failed: {rec} {proc.stderr}"
        assert "turn_summary" not in rec, rec
        assert rec["result"]["status"] == "ok", rec
        assert ">complete<" in rec["dom"]["html"], rec

        # 2. Unfinished microtasks at --run-ms 0 must fail as timed out, then pass with 200ms.
        micro_chain = (
            "<!doctype html><div id='out'>init</div><script>"
            "const out=document.getElementById('out');"
            "setTimeout(()=>{"
            "  let p=Promise.resolve();"
            "  for(let i=0;i<10;i++)p=p.then(()=>{out.textContent='step-'+i;});"
            "  p.then(()=>{out.textContent='done';});"
            "},0);"
            "</script>"
        )
        d2 = base / "case2"
        d2.mkdir()
        proc, rec = run_doc(d2, micro_chain, ["--turn-max-microtasks", "2", "--run-ms", "0"])
        assert proc.returncode != 0, rec
        assert rec["turn_summary"]["last_state"] == "yielded", rec
        assert (rec["turn_summary"]["pending"] & PENDING_MICROTASKS) != 0, rec
        assert rec["result"]["status"] == "timed out", rec
        assert "dom" not in rec, rec

        proc, rec = run_doc(d2, micro_chain, ["--turn-max-microtasks", "2", "--run-ms", "200"])
        assert proc.returncode == 0, f"{rec} {proc.stderr}"
        assert rec["turn_summary"]["last_state"] == "complete", rec
        assert rec["turn_summary"]["pending"] == 0, rec
        assert rec["result"]["status"] == "ok", rec
        assert ">done<" in rec["dom"]["html"], rec

        # 3. Unfinished due render (requestAnimationFrame) at --run-ms 0 must fail as timed out.
        pending_render = (
            "<!doctype html><div id='out'>init</div><script>"
            "const out=document.getElementById('out');"
            "requestAnimationFrame(()=>{out.textContent='framed';});"
            "setTimeout(()=>{Promise.resolve().then(()=>{out.textContent='timer-only';});},0);"
            "</script>"
        )
        d3 = base / "case3"
        d3.mkdir()
        proc, rec = run_doc(d3, pending_render, ["--turn-max-microtasks", "1", "--run-ms", "0"])
        assert proc.returncode != 0, rec
        assert rec["turn_summary"]["last_state"] == "yielded", rec
        assert (rec["turn_summary"]["pending"] & PENDING_RENDER) != 0, rec
        assert rec["result"]["status"] == "timed out", rec
        assert "dom" not in rec, rec

        proc, rec = run_doc(d3, pending_render, ["--turn-max-microtasks", "1", "--run-ms", "200"])
        assert proc.returncode == 0, f"{rec} {proc.stderr}"
        assert rec["turn_summary"]["last_state"] == "complete", rec
        assert rec["turn_summary"]["pending"] == 0, rec
        assert rec["result"]["status"] == "ok", rec
        assert ">framed<" in rec["dom"]["html"], rec

        # 4. Future-only timer (due > now) completes cleanly in budget mode.
        future_only = (
            "<!doctype html><div id='out'>ready</div><script>"
            "setTimeout(()=>{document.getElementById('out').textContent='future';},5000);"
            "</script>"
        )
        d4 = base / "case4"
        d4.mkdir()
        for run_ms in ("0", "20"):
            proc, rec = run_doc(d4, future_only, ["--turn-max-microtasks", "1", "--run-ms", run_ms])
            assert proc.returncode == 0, f"future-only timer failed at run-ms={run_ms}: {rec} {proc.stderr}"
            assert rec["turn_summary"]["last_state"] == "complete", rec
            assert rec["turn_summary"]["pending"] == 0, rec
            assert rec["result"]["status"] == "ok", rec
            assert ">ready<" in rec["dom"]["html"], rec

        # 5. Hard execution limit inside Promise reaction reports limit exceeded once.
        hard_limit = (
            "<!doctype html><script>"
            "setTimeout(()=>{Promise.resolve().then(()=>{while(true){}});},0);"
            "</script>"
        )
        d5 = base / "case5"
        d5.mkdir()
        proc, rec = run_doc(
            d5,
            hard_limit,
            ["--execution-limit-ms", "30", "--turn-max-microtasks", "1", "--run-ms", "500"],
        )
        assert proc.returncode != 0, rec
        assert rec["turn_summary"]["last_state"] == "limit exceeded", rec
        assert rec["result"]["status"] == "limit exceeded", rec
        assert rec["result"]["exceptions"] == 1, rec

    print("ALL SCRIPT TURN BUDGET CLI TESTS PASSED")


if __name__ == "__main__":
    main()
