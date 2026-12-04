# Aster | Trace region stride and bounds regression | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import os
from pathlib import Path
import shutil
import sys
import subprocess
from tempfile import TemporaryDirectory


def cropped_trace(binary, backend, root, env, fonts):
    full, trace = root / "full.argb", root / "region.trace"
    app = root / "app"
    app.mkdir()
    for font in (
        "NotoSans-Regular.ttf",
        "NotoNaskhArabic-Regular.ttf",
        "NotoSansCJKsc-Regular.otf",
    ):
        shutil.copyfile(fonts / font, app / font)
    (app / "index.html").write_text(
        "<!doctype html><style>body{margin:0;background:#132843}div{position:absolute;left:23px;top:18px;width:9px;height:5px;background:#fb9036}</style><div></div>"
    )
    cmd = [
        binary,
        "--meditation",
        "--app",
        app,
        "--frames",
        "2",
        "--backend",
        backend,
        "--viewport",
        "83x47",
    ]
    run = subprocess.run(
        [
            *cmd,
            "--frame-trace",
            str(trace),
            "--frame-trace-region",
            "20,15,16,12",
            "--dump",
            str(full),
        ],
        cwd=root,
        env=env,
        text=True,
        capture_output=True,
        check=True,
        timeout=20,
    )
    assert "video=meditation" in run.stdout
    data = full.read_bytes()
    expected = b"".join(
        data[4 * (83 * y + 20) : 4 * (83 * y + 36)] for y in range(15, 27)
    )
    assert len({expected[i : i + 4] for i in range(0, len(expected), 4)}) >= 2
    last = None
    with trace.open("rb") as stream:
        while header := stream.readline():
            tag, _, w, h = header.split()
            assert tag == b"F" and (int(w), int(h)) == (16, 12)
            last = stream.read(16 * 12 * 4)
    assert last == expected
    for bounds in ("-1,0,1,1", "0,0,0,1", "83,0,1,1", "4294967296,0,1,1"):
        run = subprocess.run(
            [*cmd, "--frame-trace", str(trace), "--frame-trace-region", bounds],
            cwd=root,
            text=True,
            capture_output=True,
            env=env,
            timeout=10,
        )
        assert run.returncode != 0, bounds


if __name__ == "__main__":
    with TemporaryDirectory() as tmp:
        cropped_trace(
            Path(sys.argv[1]).resolve(),
            sys.argv[2],
            Path(tmp),
            dict(os.environ, SDL_VIDEODRIVER="disabled"),
            Path(sys.argv[3]).resolve(),
        )
