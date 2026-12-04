# Aster | A S T E R | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Compare public declaration and computed color on the same element in three engines."""
import argparse
from hashlib import sha256
import json
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[2]
EXTRA = [
    'oklch(97% 0.032 155deg)', 'oklch(88.9% 0.07 155deg)', 'oklab(62% -0.12 0.09 / 40%)',
    'oklch(none 0.1 none / none)', 'oklab(50% none 0.03)', 'oklch(0.6 0.15 -0.5turn)',
    'oklch(120% -0.2 100grad)', 'oklab(-10% 100% -100% / 200%)',
    'oklch(0.5 0.1 1rad)', 'oklch(0.5, 0.1, 2)', 'oklab(red 2 3)',
    'oklch(20% 0.1 35%)', 'oklch(0.5 0.1 1em)', 'oklab(1 0 0 / 1 2)',
]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('runner', type=Path, help='aster_document')
    parser.add_argument('corpus', type=Path, help='pinned css-parsing-tests directory')
    parser.add_argument('output', type=Path)
    parser.add_argument('--reference', type=Path, help='capture the same inputs with the named browser')
    parser.add_argument('--engine', choices=['webkit', 'blink'])
    parser.add_argument('--expect-digest', help='SHA-256 of the reference input and result pairs')
    args = parser.parse_args()
    out = args.output.resolve()
    out.mkdir(parents=True, exist_ok=True)
    inputs = list(EXTRA)
    for space in ('oklab', 'oklch'):
        cases = json.loads((args.corpus / f'color_{space}_4.json').read_text())
        inputs.extend(cases[::2])
    results = []
    for start in range(0, len(inputs), 200):
        chunk = json.dumps(inputs[start:start+200])
        page = out/'index.html'
        page.write_text("""<!doctype html><body><i id="probe"></i><script>
        const e=document.querySelector('#probe'), answers=INPUT.map(color=>{
          e.style.color='';
          e.style.color=color;
          return [e.style.color,getComputedStyle(e).color];
        });
        globalThis.__wptResults=answers; globalThis.__wptFinished=true;
        console.log(JSON.stringify(answers));
        </script>""".replace('INPUT', chunk))
        if args.reference:
            binary = str(args.reference.resolve())
            cmd = ([binary] if args.engine == 'webkit' else ['node',ROOT/'tools/chromium_reference.mjs',binary]) + [page.as_uri()]
        else:
            cmd = [args.runner.resolve(),'--app',out,'--memory-limit','67108864','--run-ms','0']
        run = subprocess.run(cmd, check=True, capture_output=True, text=True, timeout=55)
        if args.reference:
            rows = json.loads(run.stdout)['results']
        else:
            records = list(map(json.loads,run.stdout.splitlines()))
            rows = json.loads(next(r['message'] for r in records if r['kind']=='console'))
        if len(rows) != len(inputs[start:start+200]):
            raise ValueError('incomplete color batch')
        results.extend(rows)
    serialized = json.dumps(list(zip(inputs,results)), separators=(',',':'))
    (out/'results.json').write_text(serialized)
    digest = sha256(serialized.encode()).hexdigest()
    if args.expect_digest and digest != args.expect_digest:
        raise AssertionError(f'CSSOM reference differs: {digest}, see {out}/results.json')
    print(len(results), 'declaration and computed-property pairs')


if __name__ == '__main__':
    main()
