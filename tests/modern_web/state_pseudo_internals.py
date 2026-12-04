# Aster | CSS state pseudo-classes, ElementInternals/:state(), and Popover API | 2026-11-28
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

PAGE = """<!doctype html>
<style>
html, body { margin: 0; background: #ffffff; }
details { color: rgb(10, 10, 10); }
details:open { color: rgb(20, 140, 60); }
input:in-range { color: rgb(10, 120, 10); }
input:out-of-range { color: rgb(200, 20, 20); }
button:default, input:default, option:default { color: rgb(30, 80, 210); }
audio:paused { color: rgb(120, 40, 160); }
audio:playing { color: rgb(220, 110, 10); }
input:user-valid { border-color: rgb(10, 160, 40); }
input:user-invalid { border-color: rgb(210, 30, 30); }
state-box { display: block; position: absolute; left: 10px; top: 10px; width: 60px; height: 40px; background: rgb(180, 180, 180); }
state-box:state(ready) { background: rgb(30, 150, 70); }
#pop {
  width: 80px; height: 50px; padding: 0; border: 0;
  background: rgb(20, 90, 200);
}
#pop::backdrop { background: rgba(200, 30, 30, 1); }
#pop:popover-open { outline: 0; }
#pop2 { width: 40px; height: 40px; background: rgb(40, 160, 80); }
#det-dc::details-content { height: 60px; background: rgb(11, 22, 33); }
#li-mk::marker { font-size: 40px; line-height: 1; content: "X"; color: rgb(44, 55, 66); }
#dc-host::part(mypart)::details-content { height: 70px; background: rgb(77, 88, 99); }
#mk-host::part(mypart)::marker { font-size: 50px; line-height: 1; content: "Y"; color: rgb(12, 34, 56); }
</style>
<details id="det"><summary>S</summary>Body</details>
<details id="det-dc"><summary style="height:20px">Sum</summary>Content</details>
<ul><li id="li-mk" style="list-style-position:inside"></li></ul>
<div id="dc-host"></div>
<div id="mk-host"></div>
<form id="f">
  <button id="sub1" type="submit">First</button>
  <button id="sub2" type="submit">Second</button>
  <input id="num" type="number" min="1" max="10" value="5">
  <input id="nolim" type="number" value="5">
  <input id="chk" type="checkbox" checked>
  <select id="sel"><option id="opt1" selected>A</option><option id="opt2">B</option></select>
</form>
<audio id="aud"></audio>
<state-box id="sb"></state-box>
<div id="pop" popover="auto"></div>
<div id="pop2" popover="auto"></div>
<div id="popm" popover="manual"></div>
<button id="popbtn" popovertarget="pop" popovertargetaction="show">Open</button>
<div id="vis-ok" style="width:10px;height:10px"></div>
<div id="vis-none" style="display:none"></div>
<div id="vis-contents" style="display:contents"></div>
<div id="vis-op0" style="opacity:0;width:10px;height:10px"></div>
<div id="vis-hid" style="visibility:hidden;width:10px;height:10px"></div>
<div id="vis-cv" style="content-visibility:hidden"><span id="vis-cv-child">x</span></div>
<div id="inert-box"><button id="inert-btn">Inert</button></div>
<script>
const failed = [];
function check(name, cond, detail) {
  if (!cond) failed.push(name + (detail !== undefined ? ' => ' + JSON.stringify(detail) : ''));
}
const g = (el, p) => getComputedStyle(el, p);

// 1. :open on details
const det = document.getElementById('det');
check('details-closed', !det.matches(':open') && g(det).color === 'rgb(10, 10, 10)');
det.open = true;
check('details-open', det.matches(':open') && g(det).color === 'rgb(20, 140, 60)');

// 2. :in-range / :out-of-range
const num = document.getElementById('num');
const nolim = document.getElementById('nolim');
check('num-in-range', num.matches(':in-range') && !num.matches(':out-of-range') && g(num).color === 'rgb(10, 120, 10)');
num.value = '99';
check('num-out-of-range', !num.matches(':in-range') && num.matches(':out-of-range') && g(num).color === 'rgb(200, 20, 20)');
check('num-no-limit', !nolim.matches(':in-range') && !nolim.matches(':out-of-range'));

// 3. :default
check('default-first-submit', document.getElementById('sub1').matches(':default'));
check('not-default-second-submit', !document.getElementById('sub2').matches(':default'));
check('default-checkbox', document.getElementById('chk').matches(':default'));
check('default-option', document.getElementById('opt1').matches(':default') && !document.getElementById('opt2').matches(':default'));

// 4. :paused / :playing
const aud = document.getElementById('aud');
check('audio-paused-initial', aud.matches(':paused') && !aud.matches(':playing') && g(aud).color === 'rgb(120, 40, 160)');
const playPromise = aud.play();
if (playPromise && playPromise.catch) playPromise.catch(() => {});
check('audio-playing', aud.matches(':playing') && !aud.matches(':paused') && g(aud).color === 'rgb(220, 110, 10)');
aud.pause();
check('audio-paused-again', aud.matches(':paused') && !aud.matches(':playing'));

// 5. :user-valid / :user-invalid
const chk = document.getElementById('chk');
check('user-valid-before-interaction', !chk.matches(':user-valid') && !chk.matches(':user-invalid'));
chk.required = true;
chk.click(); // unchecked -> user interacted & invalid
check('user-invalid-after-interaction', chk.matches(':user-invalid') && !chk.matches(':user-valid'));
document.getElementById('f').reset();
check('user-invalid-cleared-on-reset', !chk.matches(':user-invalid') && !chk.matches(':user-valid'));

// 6. attachInternals(), ElementInternals, closed shadowRoot access, CustomStateSet & :state()
let sbInternals = null;
class StateBox extends HTMLElement {
  static formAssociated = true;
  constructor() {
    super();
    this.attachShadow({ mode: 'closed' }).innerHTML = '<span part="inner">hi</span>';
    this.internals = this.attachInternals();
    sbInternals = this.internals;
  }
}
customElements.define('state-box', StateBox);
const sb = document.getElementById('sb');
check('internals-instance', sbInternals instanceof ElementInternals);
check('internals-closed-shadow', sb.shadowRoot === null && sbInternals.shadowRoot !== null);
check('internals-double-throws', (() => { try { sb.attachInternals(); return false; } catch (e) { return e.name === 'NotSupportedError'; } })());
check('internals-builtin-throws', (() => { try { document.createElement('div').attachInternals(); return false; } catch (e) { return e.name === 'NotSupportedError'; } })());
check('internals-states-initial', sbInternals.states instanceof CustomStateSet && sbInternals.states.size === 0 && !sb.matches(':state(ready)'));
sbInternals.states.add('ready');
check('internals-state-matches', sbInternals.states.has('ready') && sb.matches(':state(ready)') && g(sb).backgroundColor === 'rgb(30, 150, 70)');
sbInternals.setValidity({ valueMissing: true }, 'Missing value');
check('internals-validity', !sbInternals.validity.valid && sbInternals.validity.valueMissing && sbInternals.validationMessage === 'Missing value');
sbInternals.setValidity({});
check('internals-validity-cleared', sbInternals.validity.valid && sbInternals.validationMessage === '');
sbInternals.ariaLabel = 'status box';
check('internals-aria', sbInternals.ariaLabel === 'status box');

class DisabledInternals extends HTMLElement {
  static disabledFeatures = ['internals'];
}
customElements.define('no-internals', DisabledInternals);
check('internals-disabled-throws', (() => {
  try { document.createElement('no-internals').attachInternals(); return false; }
  catch (e) { return e.name === 'NotSupportedError'; }
})());

// 7. Popover API: reflection, showPopover/hidePopover/togglePopover, :popover-open, :open, beforetoggle/toggle, auto dismiss, ::backdrop
const pop = document.getElementById('pop');
const pop2 = document.getElementById('pop2');
const popm = document.getElementById('popm');
check('popover-attr-reflect', pop.popover === 'auto' && popm.popover === 'manual' && document.body.popover === null);
check('popover-closed-display', !pop.matches(':popover-open') && !pop.matches(':open') && g(pop).display === 'none');
const events = [];
pop.addEventListener('beforetoggle', e => events.push('before:' + e.oldState + '->' + e.newState));
pop.addEventListener('toggle', e => events.push('toggle:' + e.oldState + '->' + e.newState));
pop.showPopover();
check('popover-open-state', pop.matches(':popover-open') && pop.matches(':open') && g(pop).display === 'block');
check('popover-backdrop-style', g(pop, '::backdrop').backgroundColor === 'rgb(200, 30, 30)');
pop2.showPopover(); // auto popover closes sibling auto popover
check('popover-auto-closes-sibling', !pop.matches(':popover-open') && pop2.matches(':popover-open'));
popm.showPopover(); // manual popover does not close auto popover
check('popover-manual-coexists', pop2.matches(':popover-open') && popm.matches(':popover-open'));
pop2.hidePopover();
popm.hidePopover();
check('popover-toggle-return', pop.togglePopover() === true && pop.matches(':popover-open'));
check('popover-toggle-force-false', pop.togglePopover(false) === false && !pop.matches(':popover-open'));
// Leave #pop open so pixel test verifies top-layer rendering + ::backdrop + :state(ready) green box underneath/backdrop!
pop.showPopover();

// 8. popoverTargetElement & popoverTargetAction
const popbtn = document.getElementById('popbtn');
check('popover-target-element', popbtn.popoverTargetElement === pop);
check('popover-target-action', popbtn.popoverTargetAction === 'show');
popbtn.popoverTargetAction = 'invalid-action';
check('popover-target-action-default', popbtn.popoverTargetAction === 'toggle');

// 9. Element.prototype.checkVisibility()
const vOk = document.getElementById('vis-ok');
const vNone = document.getElementById('vis-none');
const vCont = document.getElementById('vis-contents');
const vOp0 = document.getElementById('vis-op0');
const vHid = document.getElementById('vis-hid');
const vCvChild = document.getElementById('vis-cv-child');
check('checkvis-visible', vOk.checkVisibility() === true);
check('checkvis-disconnected', document.createElement('div').checkVisibility() === false);
check('checkvis-display-none', vNone.checkVisibility() === false);
check('checkvis-display-contents', vCont.checkVisibility() === false);
check('checkvis-opacity-default', vOp0.checkVisibility() === true);
check('checkvis-opacity-checked', vOp0.checkVisibility({ opacityProperty: true }) === false && vOp0.checkVisibility({ checkOpacity: true }) === false);
check('checkvis-visibility-default', vHid.checkVisibility() === true);
check('checkvis-visibility-checked', vHid.checkVisibility({ visibilityProperty: true }) === false && vHid.checkVisibility({ checkVisibilityCSS: true }) === false);
check('checkvis-content-visibility-hidden', vCvChild.checkVisibility() === false);

// 10. HTMLElement.prototype.inert reflection & focus blocking
const inertBox = document.getElementById('inert-box');
const inertBtn = document.getElementById('inert-btn');
check('inert-default-false', inertBox.inert === false);
inertBox.inert = true;
check('inert-reflected-true', inertBox.inert === true && inertBox.hasAttribute('inert'));
inertBtn.focus();
check('inert-blocks-focus', document.activeElement !== inertBtn);
inertBox.inert = false;
check('inert-reflected-false', inertBox.inert === false && !inertBox.hasAttribute('inert'));

// 11. requestIdleCallback / cancelIdleCallback / IdleDeadline
let ricRan = false, ricCancelledRan = false;
const cancelId = requestIdleCallback(() => { ricCancelledRan = true; });
cancelIdleCallback(cancelId);
requestIdleCallback(deadline => {
  ricRan = deadline instanceof IdleDeadline && typeof deadline.didTimeout === 'boolean' && deadline.timeRemaining() >= 0 && deadline.timeRemaining() <= 50;
});

// 12. CSS ::details-content & ::marker (direct + ::part() + CSS.supports + getComputedStyle + layout)
check('supports-details-content', CSS.supports('selector(::details-content)') && CSS.supports('selector(::part(p)::details-content)'));
check('supports-marker', CSS.supports('selector(::marker)') && CSS.supports('selector(::part(p)::marker)'));
const detDc = document.getElementById('det-dc');
check('details-content-computed', g(detDc, '::details-content').backgroundColor === 'rgb(11, 22, 33)' && g(detDc, '::details-content').height === '60px', g(detDc, '::details-content').backgroundColor + '/' + g(detDc, '::details-content').height);
check('details-content-layout-height', Math.round(detDc.getBoundingClientRect().height) === 80, detDc.getBoundingClientRect().height);
const liMk = document.getElementById('li-mk');
check('marker-computed', g(liMk, '::marker').color === 'rgb(44, 55, 66)' && g(liMk, '::marker').fontSize === '40px', g(liMk, '::marker').color + '/' + g(liMk, '::marker').fontSize);
check('marker-layout-height', Math.round(liMk.getBoundingClientRect().height) === 40, liMk.getBoundingClientRect().height);
const dcHost = document.getElementById('dc-host');
dcHost.attachShadow({ mode: 'open' }).innerHTML = '<details part="mypart"><summary style="height:25px">S</summary>D</details>';
const dcPart = dcHost.shadowRoot.firstElementChild;
check('part-details-content-computed', g(dcPart, '::details-content').backgroundColor === 'rgb(77, 88, 99)');
check('part-details-content-height', Math.round(dcHost.getBoundingClientRect().height) === 95, dcHost.getBoundingClientRect().height);
const mkHost = document.getElementById('mk-host');
mkHost.attachShadow({ mode: 'open' }).innerHTML = '<li part="mypart" style="list-style-position:inside"></li>';
const mkPart = mkHost.shadowRoot.firstElementChild;
check('part-marker-computed', g(mkPart, '::marker').color === 'rgb(12, 34, 56)');
check('part-marker-height', Math.round(mkHost.getBoundingClientRect().height) === 50, mkHost.getBoundingClientRect().height);

setTimeout(() => {
  check('popover-events-fired', events.includes('before:closed->open') && events.includes('toggle:closed->open'), events);
  check('ric-ran-and-cancelled', ricRan && !ricCancelledRan, { ricRan, ricCancelledRan });
  console.log(failed.length ? 'FAIL:' + JSON.stringify(failed) : 'STATE_INTERNALS_POPOVER_PASS');
}, 60);
</script>
"""


def rgba_at(raw, width, x, y):
    i = (y * width + x) * 4
    return raw[i + 2], raw[i + 1], raw[i], raw[i + 3]


def main():
    binary, fonts, backend, *extra = sys.argv[1:]
    width, height = 200, 120
    with tempfile.TemporaryDirectory() as temp:
        app = Path(temp)
        for name in ('NotoSans-Regular.ttf', 'NotoNaskhArabic-Regular.ttf', 'NotoSansCJKsc-Regular.otf'):
            shutil.copyfile(Path(fonts) / name, app / name)
        (app / 'index.html').write_text(PAGE)
        dump = app / 'screen.argb'
        proc = subprocess.run(
            [binary, *extra, '--meditation', '--app', app, '--viewport', f'{width}x{height}',
             '--backend', backend, '--dump', dump, '--run-ms', '140'],
            capture_output=True, text=True, timeout=20,
        )
        output = proc.stdout + proc.stderr
        if proc.returncode or 'exceptions=0' not in output or 'STATE_INTERNALS_POPOVER_PASS' not in output:
            raise RuntimeError(output)
        raw = dump.read_bytes()
        assert len(raw) == width * height * 4
        # Center of 200x120 viewport must be the centered 80x50 top-layer #pop (rgb(20, 90, 200))
        center = rgba_at(raw, width, 100, 60)
        assert center == (20, 90, 200, 255), f'{backend}: expected centered popover blue at (100,60), got {center}'
        # Corner (5, 5) must be #pop::backdrop (rgb(200, 30, 30)) covering the viewport in top-layer
        corner = rgba_at(raw, width, 5, 5)
        assert corner == (200, 30, 30, 255), f'{backend}: expected popover ::backdrop red at (5,5), got {corner}'
    print(f'{backend} state/internals/popover passed: center={center} backdrop={corner}')


if __name__ == '__main__':
    main()
