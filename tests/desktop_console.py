# Aster | Live desktop console regression | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import os
import selectors
import subprocess
import sys
import tempfile
from pathlib import Path

binary = Path(sys.argv[1]).resolve()
if sys.argv[2:3] == ["--disabled"]:
    # The normal launcher still works and a console request is a CLI error.
    app = sys.argv[3]
    ordinary = [str(binary), "--app", app, "--frames", "1", "--headless"]
    plain = subprocess.run(ordinary, capture_output=True, text=True, timeout=10, check=True)
    assert "status=ok exceptions=0" in plain.stdout, plain
    rejected = subprocess.run(ordinary + ["--console"], input="1+2\n", text=True,
                              capture_output=True, timeout=10)
    assert rejected.returncode == 2 and "aster>" not in rejected.stdout, rejected
    assert not (binary.parent / "console-app" / "index.html").exists()
    sys.exit(0)

command = [str(binary), "--console", "--headless"]


def run(commands, *options):
    result = subprocess.run(command + list(options), input=commands, text=True,
                            capture_output=True, timeout=15, check=True)
    assert "status=ok exceptions=0" in result.stdout, (result.stdout, result.stderr)
    return result.stdout, result.stderr


out, err = run("""document.title
const button = document.createElement('button')
button.id='probe';document.body.appendChild(button)
let n=0;button.addEventListener('click',()=>n++)
button.click()
({clicks:n, found:document.querySelector('#probe')===button})
({get danger(){throw Error('inspector invoked a getter')}})
throw new Error('console probe')
let =
.multi
globalThis.calc = (x) => {
  return x*7
}
.end
Promise.resolve().then(()=>globalThis.answer=calc(6))
answer
.multi
throw new Error('cancelled')
.cancel
.exit
throw 'read beyond exit'
""")
for expected in ('"Aster Console"', '<button id="probe">', 'clicks: 1', 'found: true',
                 '[Getter]', 'Uncaught Error: console probe', 'SyntaxError:', '\n42\n'):
    assert expected in out, out
assert not err and "cancelled" not in out and "read beyond" not in out, (out, err)

out, err = run("0;" + "a"*70000 + "\r\n4+4")
assert 'discarded oversized' in err and '\n8\n' in '\n'+out and 'ReferenceError' not in out
out, err = run(".multi\nconsole.log('SHOULD NOT RUN')\n")
assert 'incomplete multiline' in err and 'SHOULD NOT RUN' not in err

with tempfile.TemporaryDirectory() as name:
    app = Path(name)
    for font in (binary.parent / "console-app").glob("*.[ot]tf"):
        (app / font.name).symlink_to(font)
    (app / "index.html").write_text("<title>Original</title><a href='second.html'>Go</a>")
    (app / "second.html").write_bytes(b"\xef\xbb\xbf<title>Second</title><script src='run.js'></script><p>Tail</p>")
    (app / "run.js").write_text("globalThis.loadedScript = document.title")
    out, err = run("const kept = document.body; const beforeHref = location.href; const entries = history.length\n"
                   "location.href = 'https://example.invalid/'\n"
                   "location.href = 'missing.html'\n"
                   "({same:kept===document.body,url:beforeHref===location.href,history:entries===history.length})\n"
                   "document.querySelector('a').click()\n"
                   "({script:loadedScript,tail:document.querySelector('p').textContent})\n",
                   "--app", name, "--deny-network")
    assert "Uncaught SecurityError" in out and "target=file:///missing.html" in err, (out, err)
    assert "same: true, url: true, history: true" in out and 'script: "Second", tail: "Tail"' in out, out
    out, err = run("let originalScope = 1\ndocument.querySelector('a').click()\n"
                   "document.title\ntypeof originalScope\n", "--app", name)
    assert '"Second"' in out and '"undefined"' in out, (out, err)

# A partly written pipe must not stall JS timers or the UI thread.
proc = subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
try:
    proc.stdin.write(b"setTimeout(()=>console.log('TIMER OK'),80)\n4+")
    proc.stdin.flush()
    with selectors.DefaultSelector() as selector:
        selector.register(proc.stderr, selectors.EVENT_READ)
        assert selector.select(8), "Page timer blocked on an unfinished console command"
        assert os.read(proc.stderr.fileno(), 1000).strip() == b"TIMER OK"
    out, err = proc.communicate(b"5\n.exit\n", timeout=8)
    assert proc.returncode == 0 and b"\n9\n" in out, (out, err)
finally:
    if proc.poll() is None:
        proc.kill()
        proc.wait()
