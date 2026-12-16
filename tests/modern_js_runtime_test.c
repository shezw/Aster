/* Aster | Modern JS runtime compatibility tests (Animation.startTime, captureStackTrace, Intl, Navigator) | 2026-12-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "test_memory.h"

static void run_script(AsterScript *s, const char *code)
{
    JSValue v = JS_Eval(s->context, code, strlen(code), "<modern-js-test>", JS_EVAL_TYPE_GLOBAL);
    if (JS_IsException(v))
        script_report_exception(s);
    CHECK(!JS_IsException(v));
    JS_FreeValue(s->context, v);
}

static void test_runtime_apis(void)
{
    TestMemory mem = {0};
    Aster *a = test_instance(&mem);
    AsterDocument *doc = NULL;
    AsterScript *s = NULL;
    OK(aster_document_create(a, &doc));
    AsterScriptConfig cfg = {.stack_limit = 1048576};
    OK(aster_script_create(doc, &cfg, &s));

    /* HTML root for element.animate() and commitStyles(). */
    AsterHTMLParser *parser = NULL;
    AsterHTMLOptions opts = {.scripting = true};
    const char html[] = "<!doctype html><html><body><div id='box' style='opacity:0'></div></body></html>";
    OK(aster_html_parser_create(doc, NULL, &opts, &parser));
    OK(aster_html_parser_feed(parser, html, sizeof(html) - 1, true));
    OK(aster_html_parser_destroy(parser));

    run_script(s,
        "const box = document.getElementById('box');"
        "const anim = box.animate({ opacity: [0, 1] }, { duration: 1000, fill: 'both' });"
        "const t0 = document.timeline.currentTime;"
        "anim.startTime = t0;"
        "if (typeof anim.startTime !== 'number' || Math.abs(anim.startTime - t0) > 1)"
        "  throw Error('startTime round-trip failed: ' + anim.startTime + ' vs ' + t0);"
        "anim.startTime = t0 - 500;"
        "if (anim.currentTime < 450 || anim.currentTime > 600)"
        "  throw Error('startTime seek currentTime failed: ' + anim.currentTime);"
        "anim.startTime = null;"
        "if (anim.playState !== 'paused') throw Error('startTime=null should pause: ' + anim.playState);"
        "let badStart = false; try { anim.startTime = NaN; } catch (e) { badStart = e instanceof TypeError; }"
        "if (!badStart) throw Error('NaN startTime accepted');"
        "anim.commitStyles();"
        "anim.timeline = null; if (anim.timeline !== null) throw Error('timeline setter failed');"
        "anim.effect = null; if (anim.effect !== null) throw Error('effect setter failed');"
        "anim.cancel();"
        "function MyError(msg) { this.message = msg; Error.captureStackTrace(this, MyError); }"
        "const err = new MyError('boom');"
        "if (typeof err.stack !== 'string' || err.stack.includes('MyError')) throw Error('captureStackTrace failed: ' + err.stack);"
        "let badCap = false; try { Error.captureStackTrace(null); } catch (e) { badCap = e instanceof TypeError; }"
        "if (!badCap) throw Error('captureStackTrace accepted null');"
        "if (typeof navigator.hardwareConcurrency !== 'number' || navigator.hardwareConcurrency < 1)"
        "  throw Error('bad hardwareConcurrency');"
        "if (window.crossOriginIsolated !== false) throw Error('bad crossOriginIsolated');"
        "let badBeacon = false; try { navigator.sendBeacon('javascript:void(0)'); } catch (e) { badBeacon = e instanceof TypeError; }"
        "if (!badBeacon) throw Error('sendBeacon accepted non-http URL');"
        "if (navigator.sendBeacon('https://example.invalid/ping', new Uint8Array(70000)) !== false)"
        "  throw Error('sendBeacon should reject payload > 64KiB');"
    );

    aster_close(a);
    CHECK(aster_memory_stats(a).live_bytes == sizeof(Aster));
    OK(aster_destroy(a));
    CHECK(!mem.bytes && !mem.blocks);
}

#if ASTER_SYSTEM_INTL
static void test_intl_desktop(void)
{
    AsterConfig cfg = {.platform = aster_posix_platform(), .memory_limit = SIZE_MAX, .preferred_language = "en-US"};
    Aster *a = NULL;
    OK(aster_create(&cfg, &a));
    AsterDocument *doc = NULL;
    AsterScript *s = NULL;
    OK(aster_document_create(a, &doc));
    AsterScriptConfig scfg = {.stack_limit = 1048576};
    OK(aster_script_create(doc, &scfg, &s));

    run_script(s,
        "const pr = new Intl.PluralRules('en-US');"
        "if (pr.select(1) !== 'one' || pr.select(2) !== 'other') throw Error('cardinal plural mismatch');"
        "const cats = pr.resolvedOptions().pluralCategories;"
        "if (!cats.includes('one') || !cats.includes('other')) throw Error('pluralCategories missing');"
        "const ord = new Intl.PluralRules('en-US', { type: 'ordinal' });"
        "if (ord.select(1) !== 'one' || ord.select(2) !== 'two' || ord.select(3) !== 'few' || ord.select(4) !== 'other')"
        "  throw Error('ordinal plural mismatch');"
        "const rtf = new Intl.RelativeTimeFormat('en-US', { numeric: 'auto' });"
        "const yday = rtf.format(-1, 'day');"
        "if (yday !== 'yesterday') throw Error('relative auto mismatch: ' + yday);"
        "const rtfNum = new Intl.RelativeTimeFormat('en-US', { numeric: 'always', style: 'long' });"
        "const ago = rtfNum.format(-3, 'days');"
        "if (!ago.includes('3') || !ago.includes('day')) throw Error('relative numeric mismatch: ' + ago);"
        "const parts = rtfNum.formatToParts(-3, 'day');"
        "if (!parts.some(p => p.type === 'integer' && p.value === '3' && p.unit === 'day')) throw Error('formatToParts mismatch');"
        "let badUnit = false; try { rtf.format(1, 'fortnight'); } catch (e) { badUnit = e instanceof RangeError; }"
        "if (!badUnit) throw Error('invalid relative unit accepted');"
    );

    aster_close(a);
    CHECK(aster_memory_stats(a).live_bytes == sizeof(Aster));
    OK(aster_destroy(a));
}
#endif

int main(void)
{
    test_runtime_apis();
#if ASTER_SYSTEM_INTL
    test_intl_desktop();
#endif
    puts("PASS modern JS runtime APIs (Animation.startTime, captureStackTrace, Navigator, Intl PluralRules/RelativeTimeFormat)");
    return 0;
}
