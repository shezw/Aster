/* Aster | Web Crypto SubtleCrypto.digest, random & secure-context native tests | 2026-12-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "test_memory.h"
#include "navigation_source.h"
#ifdef ASTER_MODULE_DIGEST
#error "internal consumers must share AsterScript layout without ASTER_MODULE_DIGEST"
#endif

static AsterScript *start_url(TestMemory *memory, const char *url)
{
    Aster *a = test_instance(memory);
    AsterDocument *d = NULL;
    AsterScript *s = NULL;
    OK(aster_document_create(a, &d));
    OK(dom_address_install(d, url, NULL));
    AsterScriptConfig config = {.stack_limit = 1048576};
    OK(aster_script_create(d, &config, &s));
    return s;
}

static void finish(AsterScript *s, TestMemory *m)
{
    Aster *a = s->owner;
    aster_close(a);
    OK(aster_destroy(a));
    CHECK(!m->bytes && !m->blocks);
}

static JSValue eval_raw(AsterScript *s, const char *source)
{
    script_enter(s);
    JSValue value = JS_Eval(s->context, source, strlen(source), "<crypto-test>", JS_EVAL_TYPE_GLOBAL);
    script_leave(s);
    return value;
}

static void check_js(AsterScript *s, const char *source)
{
    JSValue value = eval_raw(s, source);
    if (JS_IsException(value)) {
        JSValue ex = JS_GetException(s->context);
        const char *str = JS_ToCString(s->context, ex);
        fprintf(stderr, "crypto test JS error: %s\n", str ? str : "exception");
        JS_FreeCString(s->context, str);
        JS_FreeValue(s->context, ex);
    }
    CHECK(!JS_IsException(value));
    JS_FreeValue(s->context, value);
}

#if ASTER_TEST_DIGEST
static void pump(Aster *a)
{
    uint64_t delay;
    for (int i = 0; i < 8; ++i)
        OK(aster_pump(a, 32, &delay));
}
#endif

static AsterStatus partial_fail_random(void *context, void *output, size_t length)
{
    (void)context;
    if (length) memset(output, 0xaa, length > 4 ? 4 : length);
    return ASTER_IO;
}

static void test_script_layout_consistency(void)
{
    size_t history_offset = 0;
    CHECK(script_crypto_layout_check(&history_offset) == sizeof(AsterScript));
    CHECK(history_offset == offsetof(AsterScript, history_state));
}

static void test_context_switching_and_exposure(void)
{
    TestMemory m = {0};
    AsterScript *s = start_url(&m, "https://site.test/start");
    AsterDocument *d = s->document;

    check_js(s,
        "globalThis.hex = buf => Array.from(new Uint8Array(buf), b => b.toString(16).padStart(2, '0')).join('');"
        "globalThis.ok = (cond, msg) => { if (!cond) throw Error(msg); };");

#if ASTER_TEST_DIGEST
    check_js(s,
        "ok(isSecureContext === true, 'initial secure');"
        "ok(Object.hasOwn(Crypto.prototype, 'randomUUID'), 'initial randomUUID');"
        "ok(Object.hasOwn(Crypto.prototype, 'subtle'), 'initial subtle');"
        "ok(typeof SubtleCrypto === 'function' && SubtleCrypto.name === 'SubtleCrypto' && SubtleCrypto.length === 0, 'SubtleCrypto ctor');"
        "ok(crypto.subtle instanceof SubtleCrypto, 'instanceof SubtleCrypto');"
        "ok(crypto.subtle === crypto.subtle, 'singleton');"
        "ok(Object.prototype.toString.call(crypto.subtle) === '[object SubtleCrypto]', 'toStringTag');"
        "const names = Object.getOwnPropertyNames(SubtleCrypto.prototype).sort().join(',');"
        "ok(names === 'constructor,digest', 'only digest exposed: ' + names);"
        "ok(SubtleCrypto.prototype.digest.length === 2 && SubtleCrypto.prototype.digest.name === 'digest', 'digest metadata');"
        "globalThis.savedSubtle = crypto.subtle;"
        "globalThis.savedCtor = SubtleCrypto;"
        "globalThis.savedGetter = Object.getOwnPropertyDescriptor(Crypto.prototype, 'subtle').get;");
#else
    check_js(s,
        "ok(isSecureContext === true, 'initial secure');"
        "ok(Object.hasOwn(Crypto.prototype, 'randomUUID'), 'initial randomUUID');"
        "ok(!('subtle' in crypto) && crypto.subtle === undefined, 'no subtle without backend');"
        "ok(!('SubtleCrypto' in globalThis) && typeof SubtleCrypto === 'undefined', 'no SubtleCrypto without backend');");
#endif

    static const struct { const char *url; bool secure; } cases[] = {
        {"http://example.org/page", false},
        {"http://localhost.:8123/", true},
        {"http://localhost.example.org/", false},
        {"http://dev.localhost/", true},
        {"http://0x7f000001/", true},
        {"http://127.0.20.3/", true},
        {"http://[::1]:8000/", true},
        {"http://192.0.2.1/", false},
        {"index.html", true},
        {"about:blank", false},
        {"https://example.org/", true}
    };

    for (size_t i = 0; i < sizeof(cases) / sizeof(*cases); ++i) {
        OK(dom_address_install(d, cases[i].url, NULL));
        CHECK(d->secure_context == cases[i].secure);
        if (cases[i].secure) {
            check_js(s,
                "ok(isSecureContext === true, 'secure flag');"
                "ok(Object.hasOwn(Crypto.prototype, 'randomUUID'), 'secure randomUUID');"
                "ok(/^[0-9a-f]{8}-[0-9a-f]{4}-4[0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}$/.test(crypto.randomUUID()), 'uuid format');");
#if ASTER_TEST_DIGEST
            check_js(s,
                "ok(Object.hasOwn(Crypto.prototype, 'subtle'), 'secure subtle');"
                "ok(crypto.subtle === savedSubtle && SubtleCrypto === savedCtor, 'identity preserved');"
                "globalThis.probe = null;"
                "crypto.subtle.digest('SHA-256', new Uint8Array(0)).then(b => { globalThis.probe = hex(b); });");
            pump(s->owner);
            check_js(s,
                "ok(probe === 'e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855', 'secure digest');");
#else
            check_js(s,
                "ok(!('subtle' in crypto) && typeof SubtleCrypto === 'undefined', 'no subtle without backend');");
#endif
        } else {
            check_js(s,
                "ok(isSecureContext === false, 'insecure flag');"
                "ok(!('randomUUID' in crypto) && typeof crypto.getRandomValues === 'function', 'insecure random');"
                "ok(!('subtle' in crypto) && typeof SubtleCrypto === 'undefined', 'insecure subtle hidden');");
#if ASTER_TEST_DIGEST
            check_js(s,
                "ok(savedGetter.call(crypto) === undefined, 'cached getter blocked when insecure');"
                "globalThis.secErr = null;"
                "savedSubtle.digest('SHA-256', new Uint8Array(0)).then(() => { globalThis.secErr = 'resolved'; }, e => { globalThis.secErr = e && e.name; });");
            pump(s->owner);
            check_js(s, "ok(secErr === 'SecurityError', 'cached subtle rejected with SecurityError: ' + secErr);");
#endif
        }
    }

    /* Verify about:blank inherits creator secure_context for both trusted and untrusted creators. */
    for (int trusted = 0; trusted <= 1; ++trusted) {
        TestMemory bm = {0};
        Aster *ba = test_instance(&bm);
        AsterDocument *blank = NULL;
        AsterScript *bs = NULL;
        OK(aster_document_create(ba, &blank));
        const char *creator = trusted ? "https://creator.example/a" : "http://creator.example/a";
        OK(dom_navigation_blank(blank, &(AsterResourceLoadOptions){.base = creator, .referrer = creator}));
        CHECK(blank->secure_context == (trusted != 0));
        AsterScriptConfig bcfg = {.stack_limit = 1048576};
        OK(aster_script_create(blank, &bcfg, &bs));
        if (trusted) {
            check_js(bs,
                "if (!isSecureContext || !('randomUUID' in crypto)) throw Error('trusted blank');"
#if ASTER_TEST_DIGEST
                "if (!('subtle' in crypto) || typeof SubtleCrypto !== 'function') throw Error('trusted blank subtle');"
#else
                "if ('subtle' in crypto || typeof SubtleCrypto !== 'undefined') throw Error('trusted blank no backend');"
#endif
            );
        } else {
            check_js(bs,
                "if (isSecureContext || 'randomUUID' in crypto || 'subtle' in crypto || typeof SubtleCrypto !== 'undefined') throw Error('untrusted blank');");
        }
        finish(bs, &bm);
    }

    finish(s, &m);
}

static void test_context_switch_oom_atomicity(void)
{
    TestMemory m = {0};
    AsterScript *s = start_url(&m, "http://example.org/start");
    AsterDocument *d = s->document;
    const char *check_consistent =
        "{ const want = isSecureContext;"
        "if (('randomUUID' in crypto) !== want) throw Error('uuid mismatch');"
#if ASTER_TEST_DIGEST
        "if (('subtle' in crypto) !== want || ('SubtleCrypto' in globalThis) !== want) throw Error('subtle mismatch');"
#else
        "if (('subtle' in crypto) || ('SubtleCrypto' in globalThis)) throw Error('unexpected subtle');"
#endif
        "}";

    static const struct { const char *from; const char *to; bool from_sec; bool to_sec; } dirs[] = {
        {"http://example.org/a", "https://example.org/b", false, true},
        {"https://example.org/b", "http://example.org/a", true, false}
    };

    for (size_t k = 0; k < 2; ++k) {
        size_t allocs = 0;
        for (size_t fail = 0; ; ++fail) {
            OK(dom_address_install(d, dirs[k].from, NULL));
            CHECK(d->secure_context == dirs[k].from_sec);
            size_t before = m.calls;
            if (fail) m.fail_at = before + fail;
            AsterStatus st = dom_address_install(d, dirs[k].to, NULL);
            m.fail_at = 0;
            CHECK(!JS_HasException(s->context));
            if (!fail) {
                CHECK(st == ASTER_OK && d->secure_context == dirs[k].to_sec);
                allocs = m.calls - before;
                check_js(s, check_consistent);
            } else {
                CHECK(st == ASTER_NOMEM && d->secure_context == dirs[k].from_sec);
                check_js(s, check_consistent);
            }
            if (fail == allocs) break;
        }
    }

    finish(s, &m);
}

static void test_random_regression(void)
{
    TestMemory m = {0};
    AsterScript *s = start_url(&m, "https://site.test/random");
    check_js(s,
        "const ok = (c, m) => { if (!c) throw Error(m); };"
        "for (const T of [Int8Array, Uint8Array, Uint8ClampedArray, Int16Array, Uint16Array, Int32Array, Uint32Array, BigInt64Array, BigUint64Array]) {"
        "  const a = new T(4); ok(crypto.getRandomValues(a) === a, 'identity ' + T.name);"
        "}"
        "const raw = new Uint8Array(16); raw.fill(0x5a);"
        "const slice = new Uint8Array(raw.buffer, 4, 8);"
        "ok(crypto.getRandomValues(slice) === slice, 'slice identity');"
        "for (let i = 0; i < 4; ++i) ok(raw[i] === 0x5a && raw[12 + i] === 0x5a, 'slice bounds');"
        "const z = new Uint8Array(0); ok(crypto.getRandomValues(z) === z, 'zero length');"
        "const max = new Uint8Array(65536); ok(crypto.getRandomValues(max) === max, '65536 allowed');"
        "const expectErr = (fn, name, label) => { let got = null; try { fn(); } catch (e) { got = e && e.name; } ok(got === name, label + ': ' + got); };"
        "expectErr(() => crypto.getRandomValues(new Uint8Array(65537)), 'QuotaExceededError', '65537 quota');"
        "expectErr(() => crypto.getRandomValues(new Float32Array(2)), 'TypeMismatchError', 'float32');"
        "expectErr(() => crypto.getRandomValues(new Float64Array(2)), 'TypeMismatchError', 'float64');"
        "expectErr(() => crypto.getRandomValues(new DataView(new ArrayBuffer(8))), 'TypeMismatchError', 'dataview');"
        "expectErr(() => crypto.getRandomValues(new ArrayBuffer(8)), 'TypeError', 'arraybuffer');"
        "expectErr(() => crypto.getRandomValues(), 'TypeError', 'no args');"
        "expectErr(() => crypto.getRandomValues(new Uint8Array(new ArrayBuffer(4, { maxByteLength: 8 }))), 'TypeError', 'resizable');"
        "expectErr(() => Crypto.prototype.getRandomValues.call({}, new Uint8Array(4)), 'TypeError', 'bad receiver grv');"
        "expectErr(() => Crypto.prototype.randomUUID.call({}), 'TypeError', 'bad receiver uuid');"
        "const u1 = crypto.randomUUID(), u2 = crypto.randomUUID();"
        "const re = /^[0-9a-f]{8}-[0-9a-f]{4}-4[0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}$/;"
        "ok(re.test(u1) && re.test(u2) && u1 !== u2, 'uuid distinct');");

    /* Partial/failing provider must fail atomically without overwriting output. */
    s->owner->config.platform.random_bytes = partial_fail_random;
    check_js(s,
        "const buf = new Uint8Array([1, 2, 3, 4, 5, 6, 7, 8]);"
        "let err1 = null; try { crypto.getRandomValues(buf); } catch (e) { err1 = e && e.name; }"
        "if (err1 !== 'OperationError') throw Error('partial fail err: ' + err1);"
        "for (let i = 0; i < 8; ++i) if (buf[i] !== i + 1) throw Error('partial write leaked');"
        "let err2 = null; try { crypto.randomUUID(); } catch (e) { err2 = e && e.name; }"
        "if (err2 !== 'OperationError') throw Error('uuid fail err: ' + err2);");

    /* Missing provider: zero-length getRandomValues still succeeds, non-empty and randomUUID fail. */
    s->owner->config.platform.random_bytes = NULL;
    check_js(s,
        "const z2 = new Uint8Array(0); if (crypto.getRandomValues(z2) !== z2) throw Error('zero no provider');"
        "let e1 = null, e2 = null;"
        "try { crypto.getRandomValues(new Uint8Array(1)); } catch (e) { e1 = e && e.name; }"
        "try { crypto.randomUUID(); } catch (e) { e2 = e && e.name; }"
        "if (e1 !== 'OperationError' || e2 !== 'OperationError') throw Error('missing provider');");

    finish(s, &m);
}

#if ASTER_TEST_DIGEST
static void test_digest_lifecycle_and_page_switch(void)
{
    /* 1. Destroy script/document with pending digests, then navigate to a new page on same Aster. */
    TestMemory m = {0};
    Aster *a = test_instance(&m);
    AsterDocument *d1 = NULL;
    AsterScript *s1 = NULL;
    OK(aster_document_create(a, &d1));
    OK(dom_address_install(d1, "https://site.test/page1", NULL));
    AsterScriptConfig cfg = {.stack_limit = 1048576};
    OK(aster_script_create(d1, &cfg, &s1));
    check_js(s1,
        "const p = new Uint8Array([97, 98, 99]);"
        "crypto.subtle.digest('SHA-256', p);"
        "crypto.subtle.digest({ name: 'SHA-384' }, p);"
        "crypto.subtle.digest('SHA-512', p);"
        "crypto.subtle.digest({ get name() { return 'sha-256'; } }, p);");
    CHECK(script_crypto_has_pending(s1) && a->deferred_head != NULL);
    OK(aster_script_destroy(s1));
    OK(aster_document_destroy(d1));
    CHECK(a->deferred_head == NULL);
    pump(a); /* Must not crash or fire stale tasks. */

    AsterDocument *d2 = NULL;
    AsterScript *s2 = NULL;
    OK(aster_document_create(a, &d2));
    OK(dom_address_install(d2, "https://site.test/page2", NULL));
    OK(aster_script_create(d2, &cfg, &s2));
    check_js(s2,
        "globalThis.out = '';"
        "crypto.subtle.digest('SHA-256', new Uint8Array([97, 98, 99])).then(b => {"
        "  globalThis.out = Array.from(new Uint8Array(b), x => x.toString(16).padStart(2, '0')).join('');"
        "});");
    pump(a);
    check_js(s2,
        "if (out !== 'ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad') throw Error('page2: ' + out);");
    aster_close(a);
    OK(aster_destroy(a));
    CHECK(!m.bytes && !m.blocks);

    /* 2. Close instance directly while digests are queued. */
    TestMemory m2 = {0};
    AsterScript *s3 = start_url(&m2, "file:///index.html");
    check_js(s3,
        "const d = new Uint8Array(64);"
        "crypto.subtle.digest('SHA-256', d);"
        "crypto.subtle.digest('SHA-384', d);"
        "crypto.subtle.digest('SHA-512', d);");
    CHECK(script_crypto_has_pending(s3));
    finish(s3, &m2);
}

static void run_oom_sweep(const char *setup_js, const char *call_js)
{
    TestMemory m = {0};
    AsterScript *s = start_url(&m, "https://site.test/oom");
    check_js(s, setup_js);
    size_t before = m.calls;
    JSValue probe = eval_raw(s, call_js);
    CHECK(!JS_IsException(probe));
    JS_FreeValue(s->context, probe);
    pump(s->owner);
    size_t allocs = m.calls - before;
    CHECK(allocs > 0);
    for (size_t fail = 1; fail <= allocs; ++fail) {
        m.fail_at = m.calls + fail;
        JSValue r = eval_raw(s, call_js);
        if (JS_IsException(r))
            JS_FreeValue(s->context, JS_GetException(s->context));
        else
            JS_FreeValue(s->context, r);
        uint64_t delay;
        (void)aster_pump(s->owner, 32, &delay);
        m.fail_at = 0;
        for (int p = 0; p < 4; ++p)
            (void)aster_pump(s->owner, 32, &delay);
    }
    /* Confirm runtime still functions cleanly after all injected OOM points. */
    check_js(s,
        "globalThis.afterOom = '';"
        "crypto.subtle.digest('SHA-256', new Uint8Array([97, 98, 99])).then(b => {"
        "  globalThis.afterOom = Array.from(new Uint8Array(b), x => x.toString(16).padStart(2, '0')).join('');"
        "});");
    pump(s->owner);
    check_js(s,
        "if (afterOom !== 'ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad') throw Error('post-oom');");
    finish(s, &m);
}

static void test_digest_oom_and_8mib_budget(void)
{
    /* Exhaustive OOM fault injection across string, plain object, and getter+heap-snapshot paths. */
    run_oom_sweep(
        "globalThis.buf = new Uint8Array(32);",
        "crypto.subtle.digest('SHA-256', buf).then(() => {}, () => {});");
    run_oom_sweep(
        "globalThis.buf = new Uint8Array(512); globalThis.alg = { get name() { return 'SHA-384'; } };",
        "crypto.subtle.digest(alg, buf).then(() => {}, () => {});");

    /* Delivery-specific OOM (digest() succeeds, deliver_digest hits OOM on JS_NewArrayBufferCopy). */
    TestMemory dm = {0};
    AsterScript *ds = start_url(&dm, "https://site.test/deliver-oom");
    check_js(ds, "globalThis.buf = new Uint8Array(16);");
    for (size_t fail = 1; fail <= 8; ++fail) {
        check_js(ds, "crypto.subtle.digest('SHA-512', buf).then(() => {}, () => {});");
        dm.fail_at = dm.calls + fail;
        uint64_t delay;
        (void)aster_pump(ds->owner, 32, &delay);
        dm.fail_at = 0;
        for (int p = 0; p < 4; ++p)
            (void)aster_pump(ds->owner, 32, &delay);
    }
    check_js(ds,
        "globalThis.recovered = '';"
        "crypto.subtle.digest('SHA-256', new Uint8Array(0)).then(b => {"
        "  globalThis.recovered = Array.from(new Uint8Array(b), x => x.toString(16).padStart(2, '0')).join('');"
        "});");
    pump(ds->owner);
    check_js(ds,
        "if (recovered !== 'e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855') throw Error('deliver post-oom');");
    finish(ds, &dm);

    /* Strict 8 MiB budget test with 1,000,000-byte NIST vector and zero-copy verification. */
    TestMemory bm = {0};
    AsterScript *bs = start_url(&bm, "https://site.test/budget");
    CHECK(aster_memory_stats(bs->owner).limit_bytes == 8u * 1024u * 1024u);
    check_js(bs,
        "globalThis.big = new Uint8Array(1000000);"
        "big.fill(0x61);"
        "globalThis.hex = b => Array.from(new Uint8Array(b), x => x.toString(16).padStart(2, '0')).join('');"
        "globalThis.h1 = ''; globalThis.h2 = '';");
    size_t peak_before = aster_memory_stats(bs->owner).peak_bytes;
    check_js(bs,
        "crypto.subtle.digest('SHA-256', big).then(b => { globalThis.h1 = hex(b); });"
        "crypto.subtle.digest({ name: 'SHA-256' }, big).then(b => { globalThis.h2 = hex(b); });");
    pump(bs->owner);
    AsterMemoryStats stats = aster_memory_stats(bs->owner);
    CHECK(stats.peak_bytes <= 8u * 1024u * 1024u);
    /* Neither string nor plain { name } may heap-copy the 1,000,000-byte input. */
    CHECK(stats.peak_bytes <= peak_before + 262144u);
    check_js(bs,
        "const want = 'cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0';"
        "if (h1 !== want || h2 !== want) throw Error('1M digest mismatch: ' + h1 + ' / ' + h2);");
    finish(bs, &bm);
}
#endif

int main(void)
{
    test_script_layout_consistency();
    test_context_switching_and_exposure();
    test_context_switch_oom_atomicity();
    test_random_regression();
#if ASTER_TEST_DIGEST
    test_digest_lifecycle_and_page_switch();
    test_digest_oom_and_8mib_budget();
#endif
    return 0;
}
