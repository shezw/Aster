# Aster | A S T E R | 2026-11-16
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Run pinned, unmodified WPT assertions with synchronous host transport.

The original iframe wrapper is replaced by an equivalent standalone document
for the four selector contexts. Source files and every failed result are kept.
"""
import hashlib
from html.parser import HTMLParser
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import argparse

arguments = argparse.ArgumentParser()
arguments.add_argument('binary', type=Path)
arguments.add_argument('corpus', type=Path)
arguments.add_argument('output', type=Path)
arguments.add_argument('stack_limit', nargs='?', default='262144')
arguments.add_argument('--webkit', type=Path)
arguments.add_argument('--chromium', type=Path)
options = arguments.parse_args()
binary, corpus, output, stack_limit = options.binary, options.corpus, options.output, options.stack_limit
root = Path(__file__).resolve().parents[1]
manifest = json.loads((root / 'tests/selectors-corpus.json').read_text())
app = output.parent / 'selectors-wpt-app'
app.mkdir(exist_ok=True)
for spec in manifest['files']:
    source = corpus / Path(spec['path']).name
    data = source.read_bytes()
    assert hashlib.sha1(b'blob ' + str(len(data)).encode() + b'\0' + data).hexdigest() == spec['git_blob_sha'], source
    shutil.copyfile(source, app / source.name)
shutil.copyfile(root / 'tests/wpt_sync_harness.js', app / 'harness.js')
(app / 'report.js').write_text('''
globalThis.__wptReport = () => {
globalThis.__wptFinished = true;
console.log('__WPT__' + JSON.stringify(__wptResults));
if (typeof navigator !== 'undefined') {
    const output = document.createElement('pre'); output.id = '__aster_wpt_output';
    output.textContent = JSON.stringify({results: __wptResults, userAgent: navigator.userAgent});
    (document.body || document.documentElement).appendChild(output);
}
};
if (!globalThis.__wptDeferred) __wptReport();
''')
(app / 'empty.js').write_text('')
launcher = '''
const root = document.getElementById('root');
setupSpecialElements(document, root);
const outside = root.cloneNode(true);
traverse(outside, node => node.setAttribute('data-clone', ''));
const detached = root.cloneNode(true);
const fragment = document.createDocumentFragment();
fragment.appendChild(root.cloneNode(true));
const contexts = [['Document', document], ['Detached Element', detached], ['Fragment', fragment], ['In-document Element', root]];
for (const [name, context] of contexts) {
    interfaceCheck(name, context);
    runSpecialSelectorTests(name, context);
    verifyStaticList(name, document, context);
    runInvalidSelectorTest(name, context, invalidSelectors);
}
runInvalidSelectorTest('Empty Element', document.createElement('div'), invalidSelectors);
for (const [name, context] of contexts) {
    if (name === 'In-document Element') document.body.appendChild(outside);
    runValidSelectorTest(name, context, validSelectors, TEST_QSA, 'html');
}
'''
(app / 'launch.js').write_text('''
globalThis.__wptDeferred = true;
addEventListener('load', () => {
    const run = () => {
''' + launcher + '''
        __wptReport();
    };
    // Hidden WebKit views suppress requestAnimationFrame. Cross the load-task
    // boundary and flush layout before the same upstream :target assertions.
    if (typeof requestAnimationFrame === 'function') setTimeout(() => {
        document.documentElement.getBoundingClientRect(); run();
    }, 0);
    else run();
});
''')
cases = [p.name for p in corpus.glob('*.html') if p.name != 'ParentNode-querySelector-All-content.html']
reports = []
class BrowserResult(HTMLParser):
    def __init__(self):
        super().__init__(); self.active = False; self.value = ''
    def handle_starttag(self, tag, attrs):
        if tag == 'pre' and dict(attrs).get('id') == '__aster_wpt_output': self.active = True
    def handle_endtag(self, tag):
        if tag == 'pre': self.active = False
    def handle_data(self, data):
        if self.active: self.value += data

for name in ['selector-contexts', *sorted(cases)]:
    if name == 'selector-contexts':
        source = (corpus / 'ParentNode-querySelector-All-content.html').read_text()
        source += '<script src="harness.js"></script><script src="selectors.js"></script><script src="ParentNode-querySelector-All.js"></script><script src="launch.js"></script>'
    else:
        source = (corpus / name).read_text()
        source = source.replace('/resources/testharness.js', 'harness.js').replace('/resources/testharnessreport.js', 'empty.js')
    (app / 'index.html').write_text(source + '<script src="report.js"></script>')
    run = subprocess.run([str(binary), '--app', str(app), '--run-ms', '0', '--stack-limit', stack_limit,
                          '--execution-limit-ms', '30000', '--fragment', 'target'], text=True, capture_output=True)
    records = [json.loads(line) for line in run.stdout.splitlines()]
    results = []
    for record in records:
        if record['kind'] == 'console' and record['message'].startswith('__WPT__'):
            results = json.loads(record['message'][7:])
    exceptions = [r for r in records if r['kind'] == 'exception']
    failed = [r for r in results if not r['passed']]
    report = dict(file=name, tests=len(results), passed=len(results)-len(failed), failures=failed,
                  exceptions=exceptions, returncode=run.returncode, stderr=run.stderr,
                  stack_limit=int(stack_limit), memory=records[-1] if records else None)
    references = {}
    uri = (app / 'index.html').resolve().as_uri() + '#target'
    if options.webkit:
        reference = subprocess.run([str(options.webkit), uri], capture_output=True, text=True, timeout=40)
        if reference.returncode: raise RuntimeError(('WebKit', reference.stdout, reference.stderr))
        references['webkit'] = json.loads(reference.stdout)
    if options.chromium:
        with tempfile.TemporaryDirectory(prefix='aster-chromium-') as profile:
            reference = subprocess.run([str(options.chromium), '--headless=new', '--disable-gpu', '--no-first-run',
                '--disable-background-networking', '--user-data-dir=' + profile, '--virtual-time-budget=1000', '--dump-dom', uri], capture_output=True, text=True, timeout=40)
            if reference.returncode: raise RuntimeError(('Chromium', reference.stdout, reference.stderr))
            parsed = BrowserResult(); parsed.feed(reference.stdout)
            if not parsed.value: raise RuntimeError(('No Chromium result', reference.stdout[-1000:], reference.stderr))
            references['blink'] = json.loads(parsed.value)
    for engine, reference in references.items():
        reference_results = reference.pop('results')
        reference['tests'] = len(reference_results)
        reference['failures'] = [r for r in reference_results if not r['passed']]
        reference['passed'] = len(reference_results) - len(reference['failures'])
        reference['differences'] = [dict(native=a, reference=b) for a, b in zip(results, reference_results)
                                    if a['name'] != b['name'] or a['passed'] != b['passed']]
        reference['same_test_count'] = len(results) == len(reference_results)
    if references: report['references'] = references
    reports.append(report)
    output.write_text(json.dumps(reports, ensure_ascii=False, indent=2) + '\n')
    print(json.dumps({k: report[k] for k in ('file', 'tests', 'passed', 'returncode')}), flush=True)
output.write_text(json.dumps(reports, ensure_ascii=False, indent=2) + '\n')
sys.exit(any(r['returncode'] or r['failures'] or not r['tests'] for r in reports))
