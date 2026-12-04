# Aster | A S T E R
# Playground/tools/single_frame.py | 2026-11-15
# @link: https://shezw.com
# @author: shezw
# @email: hello@shezw.com
"""Fresh-process, single-frame comparison plus an identical-input reuse control."""
import argparse
import datetime
import hashlib
import json
import pathlib
import platform
import subprocess

ROOT = pathlib.Path(__file__).resolve().parents[2]
ENGINES = ("thorvg", "cairo")


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def heap(sample, stage):
    return next(s["heap"] for s in sample["stages"] if s["name"] == stage)


def check(sample, mode, passes):
    assert sample["warmup"] == 0 and sample["render_passes"] == passes
    assert sample["windowed"] is False and sample["workers"] == 0 and not sample["simd"]
    assert sample["first_hash"] == sample["final_hash"], "Input changed during fixed-frame experiment"
    assert sample["single_frame"] == (mode == "fresh")
    assert sample["fixed_frame"] == (mode == "retained")
    assert sample["frames"] == passes - 1
    assert len(sample["render_ns"]) == len(sample["mutation_ns"]) == passes - 1
    assert not any(sample["mutation_ns"])
    baseline = heap(sample, "library_startup" if "cairo" in sample else "sdl_baseline")
    final = heap(sample, "engine_term")
    assert final["failures"] == 0
    for field in ("live_bytes", "live_blocks"):
        assert final[field] == baseline[field], (sample["scene"], field)
    assert heap(sample, "host_buffers") == baseline
    assert heap(sample, "cold_frame") == heap(sample, "warm")
    if mode == "fresh":
        assert heap(sample, "cold_frame") == heap(sample, "steady"), "Unexpected work after first frame"
        assert sample["harness_timing_bytes"] == 0
        assert sample["steady_allocation_calls"] == sample["steady_realloc_calls"] == 0
    if sample["variant"] == "native":
        assert final["peak_bytes"] == 0
    execution=sample.get("execution",{})
    if execution.get("required_single_cpu"):
        assert execution["display_backend"]=="none"
        for position in ("before","after"):
            assert execution["threads_"+position]==execution["affinity_count_"+position]==1
            assert execution["cpu_"+position]==execution["affinity_cpu_before"]==execution["affinity_cpu_"+position]


def binary(build, engine, variant):
    return build / "Playground" / ("ThorVG" if engine == "thorvg" else "Cairo") / (engine + "_play_" + variant)


def run(build, engine, variant, scene, mode, passes, width, height, require_single_cpu=False):
    command = [str(binary(build, engine, variant)), "--headless", "--scene", scene,
               "--width", str(width), "--height", str(height)]
    if require_single_cpu:
        command += ["--require-single-cpu"]
    if mode == "fresh":
        command += ["--single-frame"]
    else:
        command += ["--fixed-frame", "--warmup", "0", "--frames", str(passes - 1)]
    result = subprocess.run(command, capture_output=True, text=True, timeout=30, check=True)
    sample = json.loads(result.stdout)
    check(sample, mode, passes)
    return sample


def specs(build):
    scenes = []
    for engine in ENGINES:
        output = subprocess.check_output([str(binary(build, engine, "native")), "--list"], text=True)
        scenes.append([line.split("\t")[0] for line in output.splitlines()])
    assert scenes[0] == scenes[1]
    return scenes[0]


def verify(build, require_single_cpu=False):
    for scene in specs(build):
        for engine in ENGINES:
            samples = [run(build, engine, variant, scene, mode, 1 if mode == "fresh" else 4, 320, 240, require_single_cpu)
                       for mode in ("fresh", "retained") for variant in ("native", "profiled")]
            assert len({s["first_hash"] for s in samples}) == 1, (engine, scene)
            # Verify a full rendered frame, not just equal blank-buffer hashes.
            if scene != "empty":
                blank = run(build, engine, "native", "empty", "fresh", 1, 320, 240, require_single_cpu)
                assert samples[0]["first_hash"] != blank["first_hash"]
        print("PASS fresh/reused input and attribution:", scene, flush=True)
    for engine in ENGINES:
        for args in (["--single-frame"], ["--headless", "--single-frame", "--fixed-frame"],
                     ["--headless", "--single-frame", "--view-seconds", "1"]):
            result = subprocess.run([str(binary(build, engine, "native"))] + args, capture_output=True)
            assert result.returncode == 2, args
    print("PASS single-frame mode: no warmup/extra draws; retained input fixed; native/profiled pixels equal")


def capture(args):
    output, build = args.output.resolve(), args.build.resolve()
    if output.exists():
        raise SystemExit("Choose a new output directory; prior evidence is never overwritten")
    (output / "raw").mkdir(parents=True)
    scenes = specs(build)
    if args.scenes:
        assert set(args.scenes) <= set(scenes)
        scenes = args.scenes
    metadata = {
        "recorded_at": datetime.datetime.now(datetime.timezone.utc).isoformat(),
        "host": platform.platform(), "machine": platform.machine(),
        "width": 800, "height": 480, "fresh_repeats": args.repeats,
        "require_single_cpu":args.require_single_cpu,
        "allow_platform_hash_difference":args.allow_platform_hash_difference,
        "platform_hash_differences":{},
        "retained_repeats": 3, "retained_passes": 100, "scenes": scenes,
        "protocol": "fresh: one process, one init/build/render/destroy/term; retained: one process, same input, 1 cold + 99 reused draws, zero warmup",
        "ordering": "serial; native engine order alternates per repeat; profiled follows with reversed engine order; retained at start/middle/end of each case",
        "binaries": {engine: {variant: {"sha256": digest(binary(build,engine,variant)),
                                      "bytes": binary(build,engine,variant).stat().st_size}
                              for variant in ("native", "profiled")} for engine in ENGINES},
        "source_sha256": {str(p.relative_to(ROOT)): digest(p) for p in
            [ROOT/"Playground"/name/"src"/file for name in ("ThorVG","Cairo") for file in ("main.c","scenes.c")]
            + [ROOT/"Playground/ThorVG/src/profile.c", ROOT/"Playground/Cairo/src/blur.c"]},
        "provenance": {"thorvg":json.loads((build/"deps/provenance.json").read_text()),
                       "cairo":json.loads((build/"deps/cairo/provenance.json").read_text())},
    }
    (output/"metadata.json").write_text(json.dumps(metadata,ensure_ascii=False,indent=2)+"\n")
    controls = {0:0, args.repeats//2:1, args.repeats:2}
    for scene in scenes:
        hashes = {}
        def record(engine, variant, mode, repeat):
            sample = run(build,engine,variant,scene,mode,1 if mode=="fresh" else 100,800,480,args.require_single_cpu)
            hashes.setdefault(engine,sample["first_hash"])
            assert hashes[engine] == sample["first_hash"], (engine,scene,variant,mode)
            # The initial image must remain identical to the original playground.
            source = ROOT/"Playground"/("ThorVG" if engine=="thorvg" else "Cairo")/"reports/20261115-m4/raw"/(scene+"-800x480-native-0.json")
            reference=json.loads(source.read_text())["first_hash"]
            if sample["first_hash"] != reference:
                assert args.allow_platform_hash_difference, (scene,engine,"historical platform image differs")
                metadata["platform_hash_differences"][engine+"/"+scene]={"reference":reference,"current":sample["first_hash"]}
            entry = {"repeat":repeat, "sample":sample}
            with (output/"raw"/(scene+"-"+mode+"-"+engine+"-"+variant+".jsonl")).open("a") as f:
                f.write(json.dumps(entry,separators=(",",":"))+"\n")
        for repeat in range(args.repeats+1):
            order = ENGINES if repeat%2==0 else ENGINES[::-1]
            if repeat in controls:
                for variant in ("native","profiled"):
                    for engine in order:
                        record(engine,variant,"retained",controls[repeat])
            if repeat == args.repeats:
                break
            for engine in order:
                record(engine,"native","fresh",repeat)
            for engine in order[::-1]:
                record(engine,"profiled","fresh",repeat)
            if (repeat+1)%25==0:
                print(scene, "single frames", repeat+1, "/", args.repeats, flush=True)
        print("PASS sampled", scene, flush=True)
    metadata["finished_at"] = datetime.datetime.now(datetime.timezone.utc).isoformat()
    (output/"metadata.json").write_text(json.dumps(metadata,ensure_ascii=False,indent=2)+"\n")
    print("Samples saved:",output,flush=True)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build",type=pathlib.Path,default=ROOT/"build")
    parser.add_argument("--output",type=pathlib.Path)
    parser.add_argument("--repeats",type=int,default=100)
    parser.add_argument("--scenes",nargs="+")
    parser.add_argument("--verify",action="store_true")
    parser.add_argument("--require-single-cpu",action="store_true")
    parser.add_argument("--allow-platform-hash-difference",action="store_true")
    args=parser.parse_args()
    if args.verify:
        verify(args.build.resolve(), args.require_single_cpu)
    else:
        if args.output is None or args.repeats < 2:
            parser.error("--output and at least two repeats are required")
        capture(args)


if __name__ == "__main__":
    main()
