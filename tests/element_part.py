# Aster | Live Element.part on HTML and SVG nodes | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import json
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory

SCENE = """<script>
function check(test, why) {if (!test) throw Error(why)}
for (const node of [document.createElement('div'),
    new DOMParser().parseFromString('<svg><path/></svg>', 'text/html').body.firstElementChild]) {
    const parts = node.part;
    check(parts instanceof DOMTokenList && parts === node.part, 'live wrapper');
    parts.add('icon', 'filled', 'icon');
    check(node.getAttribute('part') === 'icon filled', 'deduplicate attribute');
    node.part = 'muted  icon';
    check(parts[0] === 'muted' && parts.contains('icon'), 'PutForwards value');
    node.setAttribute('part', 'visible');
    check(parts.length === 1 && parts.value === 'visible', 'external attribute mutation');
    let error;
    try {parts.add('two words')} catch(e) {error=e}
    check(error?.name === 'InvalidCharacterError' && parts.value==='visible','invalid token');
    check(document.adoptNode(node).part === parts,'adoption');
    const copy=node.cloneNode(true); copy.part.remove('visible');
    check(!copy.part.length && node.part.value==='visible','independent cloned tokens');
}
console.log('ELEMENT_PART_OK');
</script>"""
with TemporaryDirectory() as app:
    Path(app, 'index.html').write_text(SCENE)
    proc=subprocess.run([sys.argv[1],'--app',app,'--memory-limit','unlimited','--run-ms','0'],capture_output=True,text=True,timeout=20)
    entries=[json.loads(line) for line in proc.stdout.splitlines() if line.startswith('{')]
    errors=[row['message'] for row in entries if row.get('kind')=='exception']
    assert proc.returncode==0 and not errors and any(row.get('message')=='ELEMENT_PART_OK' for row in entries), (errors,proc.stderr)
