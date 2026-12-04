# Aster | A S T E R | 2026-11-21
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Compare independent incremental and forced-rebuild dashboard processes."""
import argparse
import contextlib
import os
import subprocess


def launch(stack, command):
    read_fd, write_fd = os.pipe()
    reader = stack.enter_context(os.fdopen(read_fd, "rb"))
    try:
        child = subprocess.Popen(command + ["--frames-pipe", str(write_fd)],
                                 pass_fds=(write_fd,), stdout=subprocess.DEVNULL)
    finally:
        os.close(write_fd)
    stack.callback(child.wait)
    stack.callback(lambda: child.kill() if child.poll() is None else None)
    return reader, child


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("probe")
    parser.add_argument("app")
    parser.add_argument("backend", choices=["cairo", "thorvg"])
    parser.add_argument("budget", choices=["8", "16"])
    parser.add_argument("iterations", type=int)
    args = parser.parse_args()
    cmd = [args.probe, args.app, args.backend, args.budget, str(args.iterations)]
    size = 800 * 480 * 4
    frames = 0
    with contextlib.ExitStack() as stack:
        actual, incremental = launch(stack, cmd)
        expected, full = launch(stack, cmd + ["--full"])
        while True:
            step, oracle = actual.readline(), expected.readline()
            if step != oracle:
                raise RuntimeError(f"Replay diverged at {frames}: {step!r} / {oracle!r}")
            if not step:
                break
            a, b = actual.read(size), expected.read(size)
            if len(a) != size or len(b) != size:
                raise RuntimeError(f"Short frame at {step!r}")
            if a != b:
                offset = next(i for i, (x, y) in enumerate(zip(a, b)) if x != y) // 4
                raise RuntimeError(f"{step.decode().strip()} differs at ({offset % 800}, {offset // 800})")
            frames += 1
        if incremental.wait() or full.wait() or not frames:
            raise RuntimeError("Incomplete dashboard replay")
    print(f"{args.backend} {args.budget} MiB: {frames} frames, exact pixel equality")


if __name__ == "__main__":
    main()
