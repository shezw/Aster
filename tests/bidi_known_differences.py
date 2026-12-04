#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Run every Unicode vector and require exactly the reviewed ICU differences."""
import hashlib
import json
from pathlib import Path
import subprocess
import sys

binary, corpus, baseline_file = sys.argv[1:]
baseline = json.loads(Path(baseline_file).read_text())
if hashlib.sha256(Path(corpus).read_bytes()).hexdigest() != baseline["corpus_sha256"]:
    sys.exit("Unicode corpus changed: review the ICU difference baseline")
run = subprocess.run([binary, "characters", corpus, "--json"], capture_output=True, text=True)
if run.stderr:
    sys.stderr.write(run.stderr)
    sys.exit("Unexpected diagnostic from the ICU conformance runner")
rows = [json.loads(line) for line in run.stdout.splitlines()]
expected_summary = {"cases": baseline["cases"], "failures": len(baseline["differences"]),
                    "errors": 0, "conformant": False}
if run.returncode != 1 or not rows or rows[-1] != expected_summary:
    sys.exit(f"Unexpected ICU result: exit={run.returncode}, summary={rows[-1:]}")
if rows[:-1] != baseline["differences"]:
    sys.exit("ICU differences changed (new, fixed, or altered): review exact levels and order")
print(f"PASS regression baseline: {baseline['cases']} cases executed; "
      f"{len(baseline['differences'])} known ICU differences unchanged; "
      "0 API/allocation/lifetime errors. Full Unicode conformance: false.")
