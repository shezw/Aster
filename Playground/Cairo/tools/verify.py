# Aster | A S T E R
# Playground/Cairo/tools/verify.py | 2026-11-15
# @link: https://shezw.com
# @author: shezw
# @email: hello@shezw.com
"""Check allocation ownership, cleanup, and native/profiled pixel equivalence."""
import json
import pathlib
import subprocess
import sys
import tempfile

bindir = pathlib.Path(sys.argv[1]).resolve()
native = bindir / "cairo_play_native"
profiled = bindir / "cairo_play_profiled"
scenes = [line.split("\t")[0] for line in subprocess.check_output([str(native), "--list"], text=True).splitlines()]
with tempfile.TemporaryDirectory(prefix="aster-cairo-check-") as directory:
    directory = pathlib.Path(directory)
    results = {}
    for scene in scenes:
        pair = []
        for binary in (native, profiled):
            dest = directory / (scene + binary.name + ".json")
            image = dest.with_suffix(".ppm")
            run = subprocess.run([str(binary), "--headless", "--scene", scene, "--width", "320",
                "--height", "240", "--frames", "5", "--warmup", "3", "--json", str(dest),
                "--image", str(image)], capture_output=True, text=True)
            if run.returncode:
                raise RuntimeError(run.stderr)
            data = json.loads(dest.read_text())
            pixels = image.read_bytes().split(b"\n", 3)[3]
            assert len(pixels) == 320 * 240 * 3, scene
            if scene != "empty":
                assert len(set(pixels[i:i+3] for i in range(0, len(pixels), 3))) > 4, scene
            stages = {s["name"]: s for s in data["stages"]}
            startup = stages["library_startup"]["heap"]
            for name in ("sdl_baseline", "host_buffers"):
                assert stages[name]["heap"] == startup, (scene, name)
            for field in ("live_bytes", "live_blocks"):
                assert stages["engine_term"]["heap"][field] == startup[field], (scene, field)
            assert stages["engine_term"]["heap"]["failures"] == 0, scene
            if data["variant"] == "profiled":
                assert startup["live_bytes"] > 0, "Pixman constructor was not counted"
                assert stages["engine_init"]["heap"]["live_bytes"] > startup["live_bytes"], scene
                results[scene] = data
            else:
                assert stages["steady"]["heap"]["peak_bytes"] == 0, scene
            if scene in ("curves_recolor", "curves_morph", "bitmap_update"):
                assert data["first_hash"] != data["final_hash"], scene
            else:
                assert data["first_hash"] == data["final_hash"], scene
            pair.append((data["first_hash"], data["final_hash"], pixels))
        assert pair[0] == pair[1], "Instrumentation changes pixels: " + scene
        print("PASS", scene)
print("PASS all scenes: isolated heap, mutation, identical native/profiled pixels")
