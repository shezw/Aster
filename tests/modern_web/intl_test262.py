# Aster | A S T E R | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Replay complete pinned ECMA-402 suites in each applicable strictness mode."""
import argparse
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
from pathlib import Path
import re
import subprocess
import tarfile
from tempfile import TemporaryDirectory

COMMIT = '4db99ac4dc8924279ae07ed3246385924e878519'
SHA256 = '626be0e97efe3e6c4b6f2d92db0a3d68c6dda5b7eef42622e476c0a36da4b819'
SUITES = ('test/intl402/Intl/getCanonicalLocales/', 'test/intl402/DateTimeFormat/', 'test/intl402/NumberFormat/',
          'test/intl402/Collator/', 'test/intl402/String/prototype/localeCompare/', 'test/intl402/ListFormat/',
          'test/intl402/Locale/')


def meta_list(source, field):
    match = re.search(r'^' + field + r':\s*\[([^\]]*)\]', source, re.M)
    return [s.strip() for s in match[1].split(',') if s.strip()] if match else []


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('binary', 'archive', 'output'):
        parser.add_argument(name, type=Path)
    parser.add_argument('--jobs', type=int, default=4)
    parser.add_argument('--suite',action='append',choices=SUITES,help='Run a complete named suite (repeatable)')
    args = parser.parse_args()
    selected=tuple(args.suite or SUITES)
    if hashlib.sha256(args.archive.read_bytes()).hexdigest() != SHA256:
        parser.error('Unexpected Test262 archive digest')
    files = {}
    with tarfile.open(args.archive) as archive:
        for member in archive:
            name = member.name.partition('/')[2]
            if member.isfile() and name.endswith('.js') and name.startswith((*selected, 'harness/')):
                files[name] = archive.extractfile(member).read().decode()
    cases = []
    for name, code in sorted(files.items()):
        if not name.startswith(selected):
            continue
        flags = meta_list(code, 'flags')
        modes = ['sloppy'] if 'noStrict' in flags or 'raw' in flags else ['strict'] if 'onlyStrict' in flags else ['sloppy','strict']
        for mode in modes:
            cases.append((name, mode, flags))
    def run(case):
        name, mode, flags = case
        source = files[name]
        includes = ['sta.js', 'assert.js', *meta_list(source, 'includes')]
        with TemporaryDirectory() as app:
            app = Path(app)
            (app/'index.html').write_text('<!doctype html><script src=harness.js></script><script src=test.js></script>')
            (app/'harness.js').write_text('\n'.join(files['harness/'+n] for n in includes))
            (app/'test.js').write_text(('"use strict";\n' if mode == 'strict' else '') + source + '\nconsole.log("__TEST262_RETURNED__")')
            if 'async' in flags or 'module' in flags or re.search(r'^negative:',source,re.M):
                return [name,mode,'unexecuted','requires async/module/negative harness']
            try:
                p = subprocess.run([args.binary,'--app',app,'--memory-limit','unlimited','--stack-limit','2097152',
                                    '--execution-limit-ms','3000','--run-ms','0'],capture_output=True,text=True,timeout=12)
                records = [json.loads(row) for row in p.stdout.splitlines() if row.startswith('{')]
                messages = [r.get('message','') for r in records if r.get('kind')=='exception']
                passed = p.returncode == 0 and not messages and any(r.get('message')=='__TEST262_RETURNED__' for r in records)
                if passed:
                    return [name,mode,'pass','']
                return [name,mode,'fail',(messages or [p.stderr or 'No completion sentinel'])[0].split('\n')[0][:500]]
            except subprocess.TimeoutExpired:
                return [name,mode,'timeout','host exceeded time allowance']
    with ThreadPoolExecutor(args.jobs) as pool:
        rows = list(pool.map(run,cases))
    totals = Counter(r[2] for r in rows)
    result = dict(commit=COMMIT, files=len(set(r[0] for r in rows)), modes=len(rows), totals=dict(totals), cases=rows)
    args.output.write_text(json.dumps(result,ensure_ascii=False,indent=2)+'\n')
    print(result['files'], result['modes'], dict(totals))
    return int(totals['pass']!=len(rows))


if __name__=='__main__':
    raise SystemExit(main())
