# Aster | Pinned interactive number-field WPTs driven by native input
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
import hashlib
import json
from pathlib import Path
import re
from tempfile import TemporaryDirectory

from number_edit import Inputs, fixture, run

TESTS = Path(__file__).resolve().parents[1]
DRIVER = """
globalThis.test_driver = {
    click(element) {
        return new Promise(resolve => element.addEventListener('click', resolve, {once:true}));
    },
    send_keys(element, sequence) {
        element.focus();
        return new Promise((resolve,reject) => {
            let index=0;
            const observe = event => {
                const expected=sequence[index]==='\\uE012'?'ArrowLeft':sequence[index];
                if(event.key!==expected) {
                    element.removeEventListener('keyup',observe);
                    reject(Error('Expected native '+expected+'; received '+event.key));return;
                }
                if(++index===sequence.length) {
                    element.removeEventListener('keyup',observe);resolve();
                }
            };
            element.addEventListener('keyup',observe);
        });
    }
};
"""


def replay(name):
    keys = Inputs()
    targets = []
    def type_text(s):
        for char in s:
            keys.key(char, text=char)
    if name == 'maxlength-number':
        type_text('1234')
    elif name == 'number-constraint-validation':
        for selector, sequence in (('#input','1.e'), ('#input','1.'), ('#required','1.e')):
            targets.append(selector)
            keys.click(20, 20)
            type_text(sequence)
    elif name == 'number-invalid-scientific-key-events':
        for left, sign in ((2,'-'), (2,'+'), (4,'+'), (4,'-')):
            type_text('1e+1')
            for _ in range(left):
                keys.key('ArrowLeft', 37)
            type_text(sign)
    else:
        assert name == 'number-disabled'
    return keys, targets


def verify(binary, fonts, backend, corpus, work):
    app = work / 'app'
    fixture(app, fonts)
    report = {}
    scripts = [ (TESTS / f'wpt_{kind}_harness.js').read_text() for kind in ('sync','promise','async') ]
    for entry in json.loads((TESTS / 'number-edit-corpus.json').read_text())['files']:
        path = corpus / Path(entry['path']).name
        source = path.read_bytes()
        assert hashlib.sha1(b'blob '+str(len(source)).encode()+b'\0'+source).hexdigest() == entry['git_blob_sha']
        page = source.decode().replace('<script src="/resources/testharness.js"></script>',
                                       '<script>'+'\n'.join(scripts)+'</script>')
        page = page.replace('<script src="/resources/testdriver.js"></script>', '<script>'+DRIVER+'</script>')
        page = re.sub(r'<script src="/resources/(testharnessreport|testdriver-vendor|testdriver-actions)\.js"></script>', '', page)
        (app/'index.html').write_text(page + "<script>__wptPromiseTail.then(()=>console.log('RESULTS '+JSON.stringify(__wptResults)))</script>")
        keys, targets = replay(path.stem)
        options = ['--replay-click-targets', *targets] if targets else []
        log = run(binary, app, backend, keys, work, *options, duration=keys.time+450)
        line = next((s for s in log.splitlines() if s.startswith('RESULTS ')), None)
        assert line, (path,log)
        rows = json.loads(line[8:])
        assert len(rows) == entry['expected_tests'] and all(t['passed'] for t in rows), (path,rows,log)
        report[path.name] = rows
    total = sum(len(v) for v in report.values())
    (work/'wpt.json').write_text(json.dumps(report,indent=2)+'\n')
    print(f'{backend}: {total} interactive and disabled number-field WPT subtests passed')


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('binary', type=Path)
    parser.add_argument('fonts', type=Path)
    parser.add_argument('backend')
    parser.add_argument('corpus', type=Path)
    parser.add_argument('--output', type=Path)
    args = parser.parse_args()
    with TemporaryDirectory() as tmp:
        verify(args.binary.resolve(), args.fonts.resolve(), args.backend, args.corpus, args.output or Path(tmp))
