# Aster | A S T E R
# Playground/ThorVG/tools/check_window.py | 2026-11-15
# @link: https://shezw.com
# @author: shezw
# @email: hello@shezw.com
"""Verify SDL window creation does not contaminate the engine's heap accounting."""
import argparse
import json
import pathlib
import subprocess

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--build", default="build/Playground/ThorVG")
    parser.add_argument("--output", default="Playground/ThorVG/reports/local/windowed")
    parser.add_argument("--seconds", type=int, default=3)
    args = parser.parse_args()
    out = pathlib.Path(args.output).resolve()
    out.mkdir(parents=True, exist_ok=True)
    binary = pathlib.Path(args.build).resolve() / "thorvg_play_profiled"
    checks = []
    for name in ("empty", "gradients", "curves_morph", "alpha_groups", "blur"):
        pair = {}
        for mode in ("headless", "windowed"):
            dest = out / (name + "-" + mode + ".json")
            cmd = [str(binary), "--scene", name, "--frames", "120", "--warmup", "12", "--json", str(dest)]
            if mode == "headless":
                cmd.append("--headless")
            else:
                cmd += ["--view-seconds", str(args.seconds)]
            run = subprocess.run(cmd, capture_output=True, text=True)
            (out / (name + "-" + mode + ".log")).write_text(run.stdout + run.stderr)
            if run.returncode:
                raise RuntimeError(run.stderr)
            pair[mode] = json.loads(dest.read_text())
        stages = {m: {s["name"]: s for s in d["stages"]} for m, d in pair.items()}
        heap = stages["headless"]["steady"]["heap"]
        assert heap == stages["windowed"]["steady"]["heap"], name
        assert pair["headless"]["first_hash"] == pair["windowed"]["first_hash"], name
        assert pair["headless"]["final_hash"] == pair["windowed"]["final_hash"], name
        checks.append({
            "scene": name, "engine_heap_matches_headless": True, "pixels_match_headless": True,
            "sdl_headless_rss_bytes": stages["headless"]["sdl_baseline"]["rss_bytes"],
            "sdl_windowed_rss_bytes": stages["windowed"]["sdl_baseline"]["rss_bytes"],
            "engine_peak_bytes": heap["peak_bytes"]
        })
        print("PASS window isolation", name, flush=True)
    (out / "verification.json").write_text(json.dumps(checks, indent=2) + "\n")

if __name__ == "__main__":
    main()
