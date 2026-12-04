# Aster | MessageChannel, BroadcastChannel, FileReader, DOMPoint/DOMQuad & CSSOM rules | 2026-11-28
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

PAGE = """<!doctype html>
<style id="s">
@layer base, theme;
@layer theme { .a { color: red; } }
@media screen and (min-width: 100px) { .b { width: 10px; } }
@supports (display: grid) { .c { display: grid; } }
@keyframes fade { from { opacity: 0; } to { opacity: 1; } }
@font-face { font-family: Demo; src: local("Noto Sans"); }
.outer { color: blue; .inner { color: green; } }
</style>
<script>
const failed = [];
function check(name, cond, detail) {
  if (!cond) failed.push(name + (detail !== undefined ? ' => ' + JSON.stringify(detail) : ''));
}

// 1. DOMPointReadOnly, DOMPoint, DOMQuad, DOMMatrix.transformPoint
const pRo = new DOMPointReadOnly(3, 4, 5, 1);
check('dompoint-ro', pRo.x === 3 && pRo.y === 4 && pRo.z === 5 && pRo.w === 1);
const p = DOMPoint.fromPoint({ x: 10, y: 20 });
p.x = 15;
check('dompoint-mut', p instanceof DOMPoint && p instanceof DOMPointReadOnly && p.x === 15 && p.y === 20 && p.z === 0 && p.w === 1);
const m = new DOMMatrix().translate(5, -2).scale(2, 3);
const tp1 = p.matrixTransform(m);
const tp2 = m.transformPoint(p);
check('dompoint-transform', tp1.x === 35 && tp1.y === 58 && tp2.x === 35 && tp2.y === 58, [tp1.toJSON(), tp2.toJSON()]);
const q = DOMQuad.fromRect({ x: 10, y: 20, width: 30, height: 40 });
const qb = q.getBounds();
check('domquad-rect', q.p1.x === 10 && q.p2.x === 40 && q.p3.y === 60 && q.p4.x === 10 && qb.left === 10 && qb.top === 20 && qb.width === 30 && qb.height === 40, qb.toJSON());

// 2. CSSOM Rule Interfaces
const sheet = document.getElementById('s').sheet;
const rules = sheet.cssRules;
check('cssom-rule-count', rules.length === 8, rules.length);
check('cssom-layer-stmt', rules[0] instanceof CSSLayerStatementRule && rules[0].nameList.length === 2 && rules[0].nameList[0] === 'base' && rules[0].nameList[1] === 'theme', rules[0]?.nameList);
check('cssom-layer-block', rules[1] instanceof CSSLayerBlockRule && rules[1] instanceof CSSGroupingRule && rules[1].name === 'theme' && rules[1].cssRules.length === 1 && rules[1].cssRules[0].parentRule === rules[1]);
check('cssom-media', rules[2] instanceof CSSMediaRule && rules[2] instanceof CSSConditionRule && rules[2].conditionText.includes('min-width') && rules[2].media.mediaText === rules[2].conditionText && rules[2].cssRules.length === 1 && rules[2].cssRules[0].parentRule === rules[2]);
check('cssom-supports', rules[3] instanceof CSSSupportsRule && rules[3] instanceof CSSConditionRule && rules[3].conditionText.includes('display: grid') && rules[3].cssRules.length === 1);
check('cssom-keyframes', rules[4] instanceof CSSKeyframesRule && rules[4].name === 'fade' && rules[4].cssRules.length === 2 && rules[4].cssRules[0] instanceof CSSKeyframeRule && rules[4].cssRules[0].keyText === 'from' && rules[4].cssRules[0].style.opacity === '0');
const found0 = rules[4].findRule('0%');
check('cssom-keyframe-find', found0 instanceof CSSKeyframeRule && found0.style.opacity === '0');
check('cssom-fontface', rules[5] instanceof CSSFontFaceRule && rules[5].style.fontFamily === 'Demo', rules[5]?.style?.fontFamily);
check('cssom-nested-style', rules[6] instanceof CSSStyleRule && rules[7] instanceof CSSStyleRule && rules[6].parentRule === null);

// Mutating constructed stylesheet grouping & keyframes rules
const cs = new CSSStyleSheet();
cs.replaceSync('@media (min-width: 1px) { .x { color: red; } } @keyframes k { from { opacity: 0; } to { opacity: 1; } }');
cs.cssRules[0].insertRule('.y { color: blue; }', 1);
check('cssom-media-insert', cs.cssRules[0].cssRules.length === 2 && cs.cssRules[0].cssRules[1].selectorText === '.y');
cs.cssRules[0].deleteRule(0);
check('cssom-media-delete', cs.cssRules[0].cssRules.length === 1 && cs.cssRules[0].cssRules[0].selectorText === '.y');
cs.cssRules[1].appendRule('50% { opacity: 0.5; }');
check('cssom-kf-append', cs.cssRules[1].cssRules.length === 3 && cs.cssRules[1].findRule('50%')?.style.opacity === '0.5');
cs.cssRules[1].deleteRule('50%');
check('cssom-kf-delete', cs.cssRules[1].cssRules.length === 2 && cs.cssRules[1].findRule('50%') === null);

// 3. MessageChannel & MessagePort (including React 18 scheduler pattern)
check('messageport-illegal-ctor', (() => { try { new MessagePort(); return false; } catch (e) { return e instanceof TypeError; } })());
const mc = new MessageChannel();
const mcLog = [];
const payload = { step: 1, nested: [1, 2] };
mc.port1.onmessage = e => {
  mcLog.push({ isEvt: e instanceof MessageEvent, data: e.data });
};
mc.port2.postMessage(payload);
payload.step = 999; // structured clone must isolate sender mutation
mc.port2.postMessage('second');

// Buffered messages before start()
const mc2 = new MessageChannel();
const mc2Log = [];
mc2.port1.addEventListener('message', e => mc2Log.push(e.data));
mc2.port2.postMessage('queued-before-start');

// 4. BroadcastChannel
const bcA = new BroadcastChannel('room1');
const bcB = new BroadcastChannel('room1');
const bcOther = new BroadcastChannel('room2');
const bcClosed = new BroadcastChannel('room1');
bcClosed.close();
const bcLog = [];
bcA.onmessage = e => bcLog.push('A:' + e.data.msg);
bcB.onmessage = e => bcLog.push('B:' + e.data.msg);
bcOther.onmessage = e => bcLog.push('O:' + e.data.msg);
bcClosed.onmessage = e => bcLog.push('C:' + e.data.msg);
bcA.postMessage({ msg: 'hello' });
check('bc-closed-throws', (() => { try { bcClosed.postMessage('x'); return false; } catch (e) { return e.name === 'InvalidStateError'; } })());

// 5. FileReader
check('fr-constants', FileReader.EMPTY === 0 && FileReader.LOADING === 1 && FileReader.DONE === 2);
check('fr-nonblob-throws', (() => { try { new FileReader().readAsText('nope'); return false; } catch (e) { return e instanceof TypeError; } })());
const blob = new Blob(['Hello Aster'], { type: 'text/plain' });
const frText = new FileReader(), frBuf = new FileReader(), frUrl = new FileReader(), frBin = new FileReader(), frAbort = new FileReader();
const frEvents = [], frAbortEvents = [];
for (const t of ['loadstart', 'progress', 'load', 'loadend']) frText.addEventListener(t, e => frEvents.push(t + ':' + (e instanceof ProgressEvent) + ':' + e.loaded + '/' + e.total));
for (const t of ['abort', 'loadend']) frAbort.addEventListener(t, () => frAbortEvents.push(t));
frText.readAsText(blob);
check('fr-busy-throws', (() => { try { frText.readAsText(blob); return false; } catch (e) { return e.name === 'InvalidStateError'; } })());
frBuf.readAsArrayBuffer(new Blob([new Uint8Array([1, 2, 3, 4])]));
frUrl.readAsDataURL(new Blob(['Hi'], { type: 'text/plain' }));
frBin.readAsBinaryString(new Blob([new Uint8Array([65, 66, 255])]));
frAbort.readAsText(blob);
frAbort.abort();

setTimeout(() => {
  check('mc2-not-delivered-before-start', mc2Log.length === 0, mc2Log);
  mc2.port1.start();
  setTimeout(() => {
    check('mc-order-and-clone', mcLog.length === 2 && mcLog[0].isEvt && mcLog[0].data.step === 1 && mcLog[1].data === 'second', mcLog);
    check('mc2-delivered-after-start', mc2Log.length === 1 && mc2Log[0] === 'queued-before-start', mc2Log);
    check('bc-delivered-only-to-peer', bcLog.length === 1 && bcLog[0] === 'B:hello', bcLog);
    check('fr-text', frText.readyState === 2 && frText.result === 'Hello Aster' && frEvents.join(',') === 'loadstart:true:0/11,progress:true:11/11,load:true:11/11,loadend:true:11/11', [frText.result, frEvents]);
    check('fr-buf', frBuf.readyState === 2 && frBuf.result instanceof ArrayBuffer && new Uint8Array(frBuf.result).join(',') === '1,2,3,4');
    check('fr-url', frUrl.readyState === 2 && frUrl.result === 'data:text/plain;base64,SGk=', frUrl.result);
    check('fr-bin', frBin.readyState === 2 && frBin.result.length === 3 && frBin.result.charCodeAt(2) === 255);
    check('fr-abort', frAbort.readyState === 2 && frAbort.result === null && frAbortEvents.join(',') === 'abort,loadend', frAbortEvents);
    check('perf-timing', performance.timing instanceof PerformanceTiming && performance.timing.navigationStart > 0 && performance.timing.fetchStart >= performance.timing.navigationStart && performance.timing.responseEnd >= performance.timing.navigationStart && performance.timing.toJSON().navigationStart === performance.timing.navigationStart, performance.timing && performance.timing.toJSON());
    check('perf-nav', performance.navigation instanceof PerformanceNavigation && performance.navigation.type === PerformanceNavigation.TYPE_NAVIGATE && performance.navigation.redirectCount === 0 && performance.navigation.toJSON().type === 0);

    // 6. Legacy Document.createEvent + init*Event
    const ce = document.createEvent('HTMLEvents');
    ce.initEvent('aster-legacy', true, true);
    check('create-event-html', ce instanceof Event && ce.type === 'aster-legacy' && ce.bubbles && ce.cancelable && typeof ce.timeStamp === 'number');
    const cce = document.createEvent('CustomEvent');
    cce.initCustomEvent('aster-custom', true, false, { ok: 42 });
    check('create-event-custom', cce instanceof CustomEvent && cce.type === 'aster-custom' && cce.detail.ok === 42);
    const me = document.createEvent('MouseEvents');
    me.initMouseEvent('click', true, true);
    check('create-event-mouse', me instanceof MouseEvent && me.type === 'click');
    const ke = document.createEvent('KeyboardEvent');
    ke.initKeyboardEvent('keydown', true, true);
    check('create-event-key', ke instanceof KeyboardEvent && ke.type === 'keydown');
    check('create-event-invalid', (() => { try { document.createEvent('NoSuchEvent'); return false; } catch (e) { return e.name === 'NotSupportedError'; } })());

    // 7. Window frames & geometry methods
    check('window-frames', window.frames === window && window.length === 0 && window.outerWidth === window.innerWidth && window.outerHeight === window.innerHeight && window.screenX === 0 && window.screenY === 0 && window.screenLeft === 0 && window.screenTop === 0);
    window.moveTo(0, 0); window.moveBy(1, 1); window.resizeTo(800, 600); window.resizeBy(10, 10);
    check('window-geom-methods', typeof moveTo === 'function' && typeof resizeTo === 'function');

    // 8. HTMLImageElement.decode & WHATWG Streams API
    (async () => {
      const brokenImg = new Image();
      let imgErr = '';
      try { await brokenImg.decode(); } catch (e) { imgErr = e.name; }
      check('img-decode-broken', imgErr === 'EncodingError', imgErr);

      const rs = new ReadableStream({
        start(c) { c.enqueue('hello '); c.enqueue('streams'); c.close(); }
      }, new CountQueuingStrategy({ highWaterMark: 4 }));
      const [b1, b2] = rs.tee();
      let out1 = '';
      for await (const chunk of b1) out1 += chunk;
      check('stream-tee-iter', out1 === 'hello streams', out1);

      const upper = new TransformStream({
        transform(chunk, c) { c.enqueue(String(chunk).toUpperCase()); }
      });
      const collected = [];
      const ws = new WritableStream({ write(chunk) { collected.push(chunk); } });
      await b2.pipeThrough(upper).pipeTo(ws);
      check('stream-pipe', collected.join('') === 'HELLO STREAMS', collected);

      const respStream = new ReadableStream({
        start(c) { c.enqueue(new TextEncoder().encode('resp-body')); c.close(); }
      });
      const respText = await new Response(respStream).text();
      check('stream-response', respText === 'resp-body', respText);

      // 9. HTMLCanvasElement.toDataURL & toBlob
      const cv = document.createElement('canvas');
      cv.width = 2; cv.height = 2;
      const c2d = cv.getContext('2d');
      c2d.fillStyle = '#ff0000';
      c2d.fillRect(0, 0, 2, 2);
      const pngUrl = cv.toDataURL('image/png');
      const webpFallback = cv.toDataURL('image/webp');
      check('canvas-toDataURL', pngUrl.startsWith('data:image/png;base64,') && webpFallback === pngUrl && pngUrl.length > 60, pngUrl.slice(0, 40));
      const emptyCv = document.createElement('canvas');
      emptyCv.width = 0; emptyCv.height = 0;
      check('canvas-toDataURL-empty', emptyCv.toDataURL() === 'data:,');
      const blobRes = await new Promise(res => cv.toBlob(res, 'image/png'));
      const blobBytes = new Uint8Array(await blobRes.arrayBuffer());
      check('canvas-toBlob-png', blobRes instanceof Blob && blobRes.type === 'image/png' && blobBytes[0] === 137 && blobBytes[1] === 80 && blobBytes[2] === 78 && blobBytes[3] === 71, [blobRes && blobRes.type, blobBytes.slice(0, 4)]);
      console.log(failed.length ? 'FAIL:' + JSON.stringify(failed) : 'PLATFORM_MESSAGING_FILES_PASS');
    })();
  }, 40);
}, 40);
</script>
"""


def main():
    binary, fonts, *extra = sys.argv[1:]
    with tempfile.TemporaryDirectory() as temp:
        app = Path(temp)
        for name in ('NotoSans-Regular.ttf', 'NotoNaskhArabic-Regular.ttf', 'NotoSansCJKsc-Regular.otf'):
            shutil.copyfile(Path(fonts) / name, app / name)
        (app / 'index.html').write_text(PAGE)
        proc = subprocess.run(
            [binary, *extra, '--app', app, '--run-ms', '200'],
            capture_output=True, text=True, timeout=20,
        )
        output = proc.stdout + proc.stderr
        if proc.returncode or '"exceptions":0' not in output or 'PLATFORM_MESSAGING_FILES_PASS' not in output:
            raise RuntimeError(output)
    print('platform messaging/files/geometry/cssom passed')


if __name__ == '__main__':
    main()
