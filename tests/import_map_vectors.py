# Aster | Upstream import map resolver vectors through a real document | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Exercise every resolution in the 11 JSON variants listed by WPT resolving.html."""
import hashlib
import html
import json
from pathlib import Path
import subprocess
import sys
import tempfile


def leaves(node, inherited, label):
    values = {**inherited, **node}
    if 'tests' in node:
        for name, child in node['tests'].items():
            yield from leaves(child, values, [*label, name])
    else:
        yield label, values


def script_json(value):
    return json.dumps(value, ensure_ascii=True).replace('<', r'\u003c')


def main():
    binary, cache, output = map(Path, sys.argv[1:])
    manifest = json.loads(Path(__file__).with_name('import-maps-vectors-corpus.json').read_text())
    rows = []
    with tempfile.TemporaryDirectory() as temp:
        root = Path(temp)
        for item in manifest['files']:
            path = cache / Path(item['path']).name
            data = path.read_bytes()
            assert hashlib.sha1(b'blob ' + str(len(data)).encode() + b'\0' + data).hexdigest() == item['git_blob_sha']
            for label, case in leaves(json.loads(data), {}, [path.name]):
                expected = case['expectedResults']
                # The upstream helper sets the base once before registering the map,
                # then independently sets the referring module's base before resolving.
                (root/'index.html').write_text(
                    '<!doctype html><base href="' + html.escape(case['importMapBaseURL'], quote=True) + '">'
                    '<script type="importmap">' + script_json(case['importMap']) + '</script>'
                    '<script>document.querySelector("base").href=' + script_json(case['baseURL']) + ';</script>'
                    '<script type="module">const results=' + script_json(list(expected)) + '.map(name=>{'
                    'try{return import.meta.resolve(name)}catch(e){return e.name==="TypeError"?null:"!"+e.name}});'
                    'console.log("RESOLVE="+JSON.stringify(results))</script>')
                proc = subprocess.run([str(binary.resolve()), '--app', str(root), '--run-ms', '60', '--stack-limit', '4194304'],
                                      capture_output=True, text=True, check=True, timeout=15)
                records = [json.loads(line) for line in proc.stdout.splitlines()]
                outcomes = [json.loads(r['message'][8:]) for r in records if r['kind']=='console' and r['message'].startswith('RESOLVE=')]
                if len(outcomes) != 1 or len(outcomes[0]) != len(expected):
                    raise RuntimeError((label, proc.stdout[-1500:]))
                for (key, value), actual in zip(expected.items(), outcomes[0]):
                    rows.append(dict(group=label, specifier=key, expected=value, actual=actual))
    failures = [r for r in rows if r['actual'] != r['expected']]
    output.write_text(json.dumps(dict(total=len(rows), failures=failures), indent=2) + '\n')
    print(f'{len(rows)-len(failures)}/{len(rows)} import map resolutions')
    return bool(failures)


if __name__ == '__main__':
    sys.exit(main())
