# Aster | Input delivery during a backlog of timer tasks | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Compare the OS-to-SDL and timed replay paths with identical application work."""
import argparse
import json
from math import isqrt
from pathlib import Path
import re
import shutil
import subprocess
from tempfile import TemporaryDirectory
import time

from govuk_task import packet

PAGE = """<!doctype html><style>
body{margin:0;background:#ededed}button{width:120px;height:60px}
</style><button>Open</button><script>
const b=document.querySelector("button");
let completed=0,checked=0,start,up=null,clicks=0;
b.onpointerdown=()=>{
    start=performance.now();
    for(let i=0;i<32;i++)setTimeout(()=>{
        if(checked!==i || completed!==i)throw Error("timer order");
        const until=performance.now()+18;
        while(performance.now()<until){}
        completed++;
        Promise.resolve().then(()=>{
            checked++;
            if(checked===32)report();
        });
    },0);
};
b.onpointerup=()=>{
    if(checked!==completed)throw Error("input interrupted microtasks");
    up={timers:completed,ms:Math.round(performance.now()-start)};
};
b.onclick=()=>{
    clicks++;
    document.body.style.backgroundColor="#2c8054";
    report();
};
function report(){
    if(up && checked===32 && clicks)
        console.log("BATCH "+JSON.stringify({up,completed,checked,clicks}));
}
</script>"""


def click_x11(process):
    deadline = time.monotonic() + 3
    while time.monotonic() < deadline and process.poll() is None:
        found = subprocess.run(["xdotool", "search", "--onlyvisible", "--pid", str(process.pid)],
                               capture_output=True, text=True)
        if found.returncode == 0 and found.stdout.splitlines():
            window = found.stdout.splitlines()[-1]
            subprocess.run(["xdotool", "windowfocus", "--sync", window,
                            "mousemove", "--window", window, "50", "25",
                            "sleep", "0.25", "mousedown", "1", "sleep", "0.10", "mouseup", "1"],
                           check=True, timeout=4)
            return
        time.sleep(.025)
    raise RuntimeError("Aster window did not appear")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("binary")
    parser.add_argument("fonts", type=Path)
    parser.add_argument("backend", choices=("roman","cairo","thorvg"))
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--window", action="store_true", help="timed replay in an SDL window")
    mode.add_argument("--x11-input", action="store_true", help="send a real X11 input to SDL")
    args = parser.parse_args()
    with TemporaryDirectory() as folder:
        root = Path(folder)
        for f in args.fonts.iterdir():
            if f.suffix in (".ttf", ".otf"):
                shutil.copyfile(f, root / f.name)
        (root / "index.html").write_text(PAGE)
        events, frame = root / "click.ainp", root / "frame.argb"
        events.write_bytes(packet(0, 50, 25, 0) + packet(2, 50, 25, 100))
        command = [args.binary, "--app", folder, "--backend", args.backend,
                   "--budget-mib", "8", "--viewport", "160x90", "--dump", str(frame),
                   "--run-ms", "4000" if args.x11_input else "2500"]
        if not args.x11_input:
            command.extend(["--timed-replay", str(events)])
            if not args.window:
                command.append("--headless")
        with subprocess.Popen(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                              text=True) as process:
            try:
                if args.x11_input:
                    click_x11(process)
                log = process.communicate(timeout=12)[0]
            finally:
                if process.poll() is None:
                    process.kill()
        match = re.search(r"^(?:JS: )?BATCH (\{.*\})$", log, re.M)
        if process.returncode or not match or "exceptions=0" not in log or "closed_blocks=1" not in log:
            raise SystemExit(log)
        data = json.loads(match[1])
        pixels = frame.read_bytes()
        scale = isqrt(len(pixels)//(4*160*90))
        assert scale and len(pixels) == 4*160*90*scale**2
        i = 4*(80*scale*160*scale+140*scale)
        data["pixel"] = pixels[i:i+4].hex()
        print(json.dumps(data), flush=True)
        assert data["pixel"] == "54802cff"
        assert data["clicks"] == 1 and data["checked"] == data["completed"] == 32
        assert data["up"]["timers"] < 32, "all timer callbacks ran ahead of pointerup"


if __name__ == "__main__":
    main()
