# Aster | Declarative Shadow DOM, CSS Nesting and tree-scoped keyframes | 2026-11-28
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Exercise Declarative Shadow DOM, CSS Nesting, tree-scoped @keyframes and pseudo styles."""
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

PAGE = r"""<!doctype html>
<style>
.outer {
  color: rgb(10, 20, 30);
  & .inner { color: rgb(20, 40, 60); }
  > .direct { color: rgb(30, 60, 90); }
  @media (min-width: 1px) {
    background-color: rgb(240, 241, 242);
    &.active { background-color: rgb(200, 210, 220); }
  }
  color: rgb(11, 22, 33);
}
.a, .b {
  & .item { color: rgb(5, 10, 15); }
}
@keyframes doc-green {
  from { background-color: rgb(0, 128, 0); }
  to { background-color: rgb(0, 128, 0); }
}
#part-anim::part(box) {
  animation: doc-green 1s linear infinite;
}
#part-anim::part(box)::backdrop {
  color: rgb(12, 34, 56);
}
#part-anim::part(box)::selection {
  color: rgb(65, 43, 21);
}
</style>
<div class="outer active" id="nest-root">
  <span class="direct" id="nest-direct"><em class="inner" id="nest-inner">ok</em></span>
</div>
<div class="b"><span class="item" id="comma-item">ok</span></div>

<div id="dsd-open">
  <template shadowrootmode="open" shadowrootdelegatesfocus shadowrootclonable shadowrootserializable>
    <style>
      :host {
        &::part(p) { color: rgb(0, 255, 0); }
      }
      @keyframes host-blue {
        from { background-color: rgb(0, 0, 255); }
        to { background-color: rgb(0, 0, 255); }
      }
      :host { animation: host-blue 1s linear infinite; }
    </style>
    <div id="inner-host">
      <template shadowrootmode="open">
        <span part="leaf" id="nested-leaf">nested</span>
      </template>
    </div>
    <p part="p" id="dsd-part">hello</p>
  </template>
</div>

<div id="dsd-closed">
  <template shadowrootmode="closed"><span id="secret">closed</span></template>
</div>

<div id="dsd-dup">
  <template shadowrootmode="open"><span id="first">first</span></template>
  <template shadowrootmode="open"><span id="second">second</span></template>
</div>

<div id="part-anim">
  <template shadowrootmode="open">
    <style>div { width: 16px; height: 16px; background-color: rgb(255, 0, 0); }</style>
    <div part="box" id="anim-box"></div>
  </template>
</div>

<ul id="invalid-host">
  <template id="inert-tpl" shadowrootmode="OPEN" shadowrootdelegatesfocus shadowrootclonable>
    <div id="tpl-host"><template shadowrootmode="open"><p>inside</p></template></div>
  </template>
</ul>

<script>
const checks = [];
function check(label, ok) { checks.push([label, Boolean(ok)]); }

// 1. Declarative Shadow DOM parsing and flags
const openHost = document.getElementById('dsd-open');
const openRoot = openHost.shadowRoot;
check('dsd open root attached', Boolean(openRoot));
check('dsd template removed from host', openHost.children.length === 0);
check('dsd flags reflected on ShadowRoot',
  openRoot.mode === 'open' && openRoot.delegatesFocus === true &&
  openRoot.clonable === true && openRoot.serializable === true);
const innerHost = openRoot.getElementById('inner-host');
check('nested dsd attached', Boolean(innerHost && innerHost.shadowRoot && innerHost.shadowRoot.getElementById('nested-leaf')));

// 2. Closed declarative shadow root + attachShadow reuse / mode mismatch
const closedHost = document.getElementById('dsd-closed');
check('dsd closed hides shadowRoot', closedHost.shadowRoot === null && closedHost.children.length === 0);
let mismatchThrew = false;
try { closedHost.attachShadow({ mode: 'open' }); } catch (e) { mismatchThrew = e.name === 'NotSupportedError'; }
check('attachShadow mode mismatch throws NotSupportedError', mismatchThrew);
const reclaimed = closedHost.attachShadow({ mode: 'closed' });
check('attachShadow matching mode clears and returns declarative root', Boolean(reclaimed) && reclaimed.childNodes.length === 0);
let secondAttachThrew = false;
try { closedHost.attachShadow({ mode: 'closed' }); } catch (e) { secondAttachThrew = e.name === 'NotSupportedError'; }
check('second attachShadow after reclaim throws', secondAttachThrew);

// 3. Duplicate declarative template stays as ordinary template child
const dupHost = document.getElementById('dsd-dup');
check('duplicate dsd template remains in light DOM',
  Boolean(dupHost.shadowRoot && dupHost.shadowRoot.getElementById('first')) &&
  dupHost.children.length === 1 && dupHost.children[0].tagName === 'TEMPLATE');

// 4. cloneNode preserves clonable declarative shadow root
const cloned = openHost.cloneNode(false);
check('cloneNode clones clonable dsd shadowRoot',
  Boolean(cloned.shadowRoot && cloned.shadowRoot !== openRoot && cloned.shadowRoot.getElementById('dsd-part')));

// 5. Invalid host keeps template + HTMLTemplateElement IDL reflection
const invalidHost = document.getElementById('invalid-host');
const tpl = document.getElementById('inert-tpl');
check('invalid shadow host keeps declarative template in light DOM',
  invalidHost.shadowRoot === null && tpl && tpl.parentNode === invalidHost);
check('template shadowRootMode canonicalized', tpl.shadowRootMode === 'open');
check('template shadowRootDelegatesFocus/Clonable/Serializable',
  tpl.shadowRootDelegatesFocus === true && tpl.shadowRootClonable === true && tpl.shadowRootSerializable === false);
tpl.shadowRootSerializable = true;
tpl.shadowRootMode = 'invalid-value';
check('template invalid mode reflects empty string', tpl.shadowRootMode === '' && tpl.shadowRootSerializable === true);

// 6. setHTMLUnsafe / Document.parseHTMLUnsafe vs innerHTML / DOMParser
const container = document.createElement('div');
container.innerHTML = '<div id="x"><template shadowrootmode="open"><span>no</span></template></div>';
check('innerHTML does not attach dsd', container.firstChild.shadowRoot === null && container.firstChild.firstChild.tagName === 'TEMPLATE');
container.setHTMLUnsafe('<div id="y"><template shadowrootmode="open"><span>yes</span></template></div>');
check('setHTMLUnsafe attaches dsd', Boolean(container.firstChild.shadowRoot && container.firstChild.firstChild === null));
const parsed = Document.parseHTMLUnsafe('<div id="z"><template shadowrootmode="open"><p>ok</p></template></div>');
check('Document.parseHTMLUnsafe attaches dsd', Boolean(parsed.getElementById('z').shadowRoot));
if (typeof DOMParser === 'function') {
  const dp = new DOMParser().parseFromString('<div id="w"><template shadowrootmode="open"><p>no</p></template></div>', 'text/html');
  check('DOMParser does not attach dsd', dp.getElementById('w').shadowRoot === null);
}

// 7. CSS Nesting (&, combinators, comma list, nested @media, trailing declarations, :host::part)
const nestRoot = document.getElementById('nest-root');
const nestDirect = document.getElementById('nest-direct');
const nestInner = document.getElementById('nest-inner');
const commaItem = document.getElementById('comma-item');
check('nested trailing declaration wins', getComputedStyle(nestRoot).color === 'rgb(11, 22, 33)');
check('nested direct combinator matches', getComputedStyle(nestDirect).color === 'rgb(30, 60, 90)');
check('nested & descendant matches', getComputedStyle(nestInner).color === 'rgb(20, 40, 60)');
check('nested @media and &.active match', getComputedStyle(nestRoot).backgroundColor === 'rgb(200, 210, 220)');
check('nested comma parent list matches', getComputedStyle(commaItem).color === 'rgb(5, 10, 15)');
check(':host { &::part(p) } matches', getComputedStyle(openRoot.getElementById('dsd-part')).color === 'rgb(0, 255, 0)');

// 8. Tree-scoped @keyframes via ::part() and :host + pseudo-element getComputedStyle
const animBox = document.getElementById('part-anim').shadowRoot.getElementById('anim-box');
check('outer @keyframes applies to ::part()', getComputedStyle(animBox).backgroundColor === 'rgb(0, 128, 0)');
check('shadow @keyframes applies to :host', getComputedStyle(openHost).backgroundColor === 'rgb(0, 0, 255)');
check('getComputedStyle ::part()::backdrop works', getComputedStyle(animBox, '::backdrop').color === 'rgb(12, 34, 56)');
check('getComputedStyle ::part()::selection works', getComputedStyle(animBox, '::selection').color === 'rgb(65, 43, 21)');

console.log('ASTER_DSD_CHECKS=' + JSON.stringify(checks));
</script>
"""


def main():
    binary, fonts = map(Path, sys.argv[1:3])
    extra = sys.argv[3:]
    with tempfile.TemporaryDirectory() as temp:
        app = Path(temp)
        (app / 'index.html').write_text(PAGE)
        shutil.copyfile(fonts / 'NotoSans-Regular.ttf', app / 'NotoSans-Regular.ttf')
        run = subprocess.run([binary.resolve(), '--app', app, *extra], capture_output=True, text=True, timeout=15)
    records = [json.loads(s) for s in run.stdout.splitlines() if s]
    prefix = 'ASTER_DSD_CHECKS='
    results = [json.loads(r['message'][len(prefix):]) for r in records
               if r.get('kind') == 'console' and r.get('message', '').startswith(prefix)]
    if run.returncode != 0 or len(results) != 1:
        sys.stderr.write(run.stdout + run.stderr)
        raise SystemExit(1)
    failed = [name for name, ok in results[0] if not ok]
    print(f'{len(results[0]) - len(failed)}/{len(results[0])} declarative shadow / nesting checks passed')
    if failed:
        print('FAILED:', failed, file=sys.stderr)
        raise SystemExit(1)


if __name__ == '__main__':
    main()
