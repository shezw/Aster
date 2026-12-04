# Aster | Related-document lifecycle and shared budget regression | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Exercise failed, nested and repeated navigations with a single application budget."""
from pathlib import Path
import re
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory

from govuk_task import packet

STYLE = '<style>*{margin:0;padding:0}a,button{display:block;width:130px;height:40px}</style>'
PARENT = ('<title>Source</title><base target="_blank"><a href="missing.html">Missing</a>'
          '<a id="story" href="child.html">Read</a><script>window.author=42;'
          "const link=document.querySelector('#story');let visits=0;link.click();"
          "link.addEventListener('click',()=>{document.title='Source visits '+(++visits)})</script>")
CHILD = ('<title>Article</title><a target="_blank" href="detail.html">Details</a>'
         '<button>Close</button><script>if(opener!==null||history.length!==1||window.author)throw Error("state");'
         "document.querySelector('button').addEventListener('click',()=>close())</script>")
DETAIL = ('<title>Details</title><button>Close</button><script>'
          "document.querySelector('button').addEventListener('click',()=>close())</script>")


def main():
    binary, fonts, backend = sys.argv[1:4]
    cycles = int(sys.argv[4]) if len(sys.argv) == 5 else 8
    moves = bytearray()
    at = 100

    def click(y):
        nonlocal at
        moves.extend(packet(0, 55, y, at) + packet(2, 55, y, at + 35))
        at += 110

    click(15)  # An unreadable child must leave the source and its controls intact.
    for _ in range(cycles):
        click(55)
        click(15)
        click(15)
        click(55)
    with TemporaryDirectory() as tmp:
        root = Path(tmp)
        for path in Path(fonts).iterdir():
            if path.suffix in ('.otf', '.ttf'):
                shutil.copy(path, root)
        for name, content in [('index', PARENT), ('child', CHILD), ('detail', DETAIL)]:
            (root / (name + '.html')).write_text('<!doctype html>' + STYLE + content)
        events = root / 'events.ainp'
        events.write_bytes(moves)
        proc = subprocess.run([binary, '--app', tmp, '--backend', backend, '--headless',
                               '--budget-mib', '8', '--viewport', '240x180', '--trace-navigation',
                               '--timed-replay', str(events), '--run-ms', str(at + 100)],
                              capture_output=True, text=True, timeout=90)
    log = proc.stderr + proc.stdout
    opens = re.findall(r'^navigation status=ok target=file:///(\w+)\.html context=isolated$', log, re.M)
    restored = [(int(size), int(blocks)) for size, blocks in
                re.findall(r'^restored application bytes=(\d+) blocks=(\d+)$', log, re.M)]
    parents = restored[1::2]
    if (proc.returncode or 'target=file:///missing.html context=isolated' not in log
            or opens != ['child', 'detail'] * cycles or len(parents) != cycles
            or len(set(parents[1:])) != 1 or f' title=Source visits {cycles}\n' not in log
            or 'status=ok exceptions=0' not in log or 'closed_blocks=1' not in log):
        raise SystemExit(log)
    print(f'{backend}: {cycles} nested open/close cycles. Retained bytes/blocks {parents[-1]}.')


if __name__ == '__main__':
    main()
