# Aster | A S T E R | CSS logical box WPT in Meditation | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Run each original module and retain every assertion, including vertical writing."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory


REPORTER = """setup({output:false});
add_completion_callback((tests,status)=>{
    for(const t of tests)console.log('LOGICALCASE '+JSON.stringify([t.name,t.status,t.message]));
    console.log('LOGICALEND',status.status,tests.length);
});"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('binary', 'fonts', 'corpus', 'output'):
        parser.add_argument(name, type=Path)
    parser.add_argument('--backend', choices=('roman','cairo','thorvg'), default='cairo')
    args = parser.parse_args()
    manifest = json.loads(Path(__file__).parents[1].joinpath('logical-box-corpus.json').read_text())
    results = {}
    with TemporaryDirectory() as tmp:
        app = Path(tmp)
        (app/'index.html').write_text('<!doctype html><title>CSS logical box tests</title>')
        for font in args.fonts.glob('Noto*'):
            (app/font.name).symlink_to(font.resolve())
        for item in manifest['files'] + manifest['resources']:
            source = args.corpus/item['path']
            data = source.read_bytes()
            digest = hashlib.sha1(b'blob '+str(len(data)).encode()+b'\0'+data).hexdigest()
            if digest != item['git_blob_sha']:
                raise ValueError(f'WPT source mismatch: {source}')
            target = app/item['path']
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(source, target)
        (app/'resources/testharnessreport.js').write_text(REPORTER)
        for case in manifest['files']:
            proc = subprocess.run([args.binary.resolve(), '--meditation', '--app', app, '--backend', args.backend,
                                   '--entry', case['path'], '--budget-mib', 'unlimited', '--run-ms', '300'],
                                  capture_output=True, text=True, timeout=60)
            log = proc.stdout+proc.stderr
            rows = [json.loads(line[12:]) for line in log.splitlines() if line.startswith('LOGICALCASE ')]
            if (proc.returncode or 'status=ok exceptions=0 ' not in log or len(rows) < 44
                    or f'LOGICALEND 0 {len(rows)}' not in log.splitlines()):
                raise RuntimeError(f"{case['path']}: incomplete WPT run\n{log[-1600:]}")
            results[case['path']] = rows
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(results, ensure_ascii=False, indent=2)+'\n')
    rows = [row for case in results.values() for row in case]
    passed = sum(row[1] == 0 for row in rows)
    print(f'{passed}/{len(rows)} WPT passed')
    return int(passed != len(rows))


if __name__ == '__main__':
    raise SystemExit(main())
