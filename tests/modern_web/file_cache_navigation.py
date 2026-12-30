# Aster | Meditation HTTP cache navigation benchmark | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Report click-to-content-ready times. Request counts and final pixels are assertions."""
import argparse
from pathlib import Path
import re
from statistics import median
import subprocess
from tempfile import TemporaryDirectory
import time

from file_cache import Site, origin, page
from govuk_task import packet


class DelayedSite(Site):
    def do_GET(self):
        time.sleep(0.080)
        super().do_GET()

    @staticmethod
    def document(name):
        return page(name) + b"""<script>
document.querySelector('a').addEventListener('click', () => console.log('BENCH_CLICK=' + Date.now()));
if (document.title === 'two') {
    function ready() {
        if (document.getElementById('light').style.backgroundColor && document.querySelector('img').complete) {
            requestAnimationFrame(() => console.log('BENCH_READY=' + Date.now()));
        } else requestAnimationFrame(ready);
    }
    requestAnimationFrame(ready);
}
</script>"""


def measure(server, args, directory, replay, mode):
    frame = directory / (mode + '.argb')
    url = f'http://127.0.0.1:{server.server_port}/one'
    command = [args.binary, '--app', args.app, '--entry', url, '--meditation',
               '--viewport', '120x88', '--backend', args.backend, '--run-ms', '1450',
               '--timed-replay', replay, '--dump', frame]
    if mode == 'disabled':
        command.extend(['--cache-dir', ''])
    before = server.counts.copy()
    process = subprocess.run(command, cwd=directory, capture_output=True, text=True, timeout=15)
    log = process.stdout + process.stderr
    click = re.search(r'BENCH_CLICK=(\d+)', log)
    ready = re.search(r'BENCH_READY=(\d+)', log)
    assert process.returncode == 0 and click and ready, log
    shared = ('/ui.css', '/script.js', '/data', '/dot.png')
    expected = {} if mode == 'warm' else {'/one': 1, '/two': 1,
        **dict.fromkeys(shared, 2 if mode == 'disabled' else 1)}
    assert server.counts - before == expected, (server.counts - before, expected)
    return int(ready[1]) - int(click[1])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('binary', type=lambda path: Path(path).resolve(strict=True))
    parser.add_argument('app', type=lambda path: Path(path).resolve(strict=True))
    parser.add_argument('backend', choices=['roman','cairo','thorvg'])
    args = parser.parse_args()
    with TemporaryDirectory() as tmp, origin(DelayedSite) as server:
        root = Path(tmp)
        replay = root / 'input'
        replay.write_bytes(packet(0, 12, 12, 620) + packet(2, 12, 12, 670))
        samples = {'disabled': [], 'first': [], 'warm': []}
        for i in range(5):
            directory = root / str(i)
            directory.mkdir()
            modes = ('first', 'warm', 'disabled') if i % 2 else ('disabled', 'first', 'warm')
            for mode in modes:
                samples[mode].append(measure(server, args, directory, replay, mode))
            frames = [(directory / (mode + '.argb')).read_bytes() for mode in modes]
            assert len(frames[0]) == 120 * 88 * 4 and frames[0] == frames[1] == frames[2]
        for mode, times in samples.items():
            print(f'{args.backend} {mode}: {times} ms, median {median(times)} ms')


if __name__ == '__main__':
    main()
