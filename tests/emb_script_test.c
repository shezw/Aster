/*
 * Aster | A S T E R
 * Tier 0 QuickJS end-to-end tests for aster.emb, AsterRing, i24_le & AbortSignal | 2026-12-06
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 */
#include "aster/emb_mock.h"
#include "aster/script.h"
#include "posix.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        exit(1); \
    } \
} while (0)

static const char *k_test_script_1 =
"(async () => {\n"
"  const assert = (c, m) => { if (!c) throw new Error('ASSERT: ' + m); };\n"
"  assert(globalThis.aster && globalThis.aster.emb, 'aster.emb missing');\n"
"  assert(aster.emb.list().length >= 15, 'mock providers missing');\n"
"  assert(aster.emb.mic === undefined, 'standard aster.emb.mic must be removed (media layer)');\n"
"  assert(aster.emb.BleEvent.WriteReq === 'writeReq' && Object.isFrozen(aster.emb.BleEvent), 'BleEvent enum missing/mutable');\n"
"  assert(aster.emb.ErrorCode.PinConflict === 'PIN_CONFLICT' && aster.emb.RingFormat.I24Le === 'i24_le', 'global enums missing');\n"
"\n"
"  let ble = aster.emb.ble;\n"
"  let notified = 0, writeReqs = 0, subEvents = 0;\n"
"  let lastNotifyChar = '';\n"
"  const unsubBle = ble.on(aster.emb.BleEvent.Notify, (p) => {\n"
"    if (p && p.data && p.data.length === 4) { notified++; lastNotifyChar = p.charUuid || ''; }\n"
"  });\n"
"  const unsubWr = ble.on(aster.emb.BleEvent.WriteReq, (p) => {\n"
"    if (p && p.charUuid === 'FFE2' && p.data && p.data.length === 4) writeReqs++;\n"
"  });\n"
"  const unsubSub = ble.on(aster.emb.BleEvent.SubscribeChanged, (p) => {\n"
"    if (p && p.charUuid === 'FFE3' && p.notify === true) subEvents++;\n"
"  });\n"
"  const srv = await ble.gattServe({\n"
"    services: [\n"
"      { uuid: '180A', characteristics: [{ uuid: '2A29', properties: [aster.emb.BleProperty.Read], value: new Uint8Array([86, 75]) }] },\n"
"      { uuid: 'FFE0', characteristics: [\n"
"          { uuid: 'FFE2', properties: [aster.emb.BleProperty.Read, aster.emb.BleProperty.Write] },\n"
"          { uuid: 'FFE3', properties: [aster.emb.BleProperty.Notify] }\n"
"      ] }\n"
"    ]\n"
"  });\n"
"  assert(srv.ok === true && srv.serviceCount === 2 && srv.charCount === 3, 'ble.gattServe failed');\n"
"  const advRes = await ble.adv('Dew-Test');\n"
"  assert(advRes.advertising === true && advRes.name === 'Dew-Test', 'ble.adv failed');\n"
"  const found = await ble.scan();\n"
"  assert(Array.isArray(found) && found.length === 1, 'ble.scan failed');\n"
"  const conn = await ble.connect('AA:BB:CC:DD:EE:01');\n"
"  assert(conn.connected === true && conn.mtu === 247, 'ble.connect failed');\n"
"  const svcs = await ble.discover();\n"
"  assert(Array.isArray(svcs) && svcs.length === 2, 'ble.discover failed');\n"
"  const mfg = await ble.read({ charUuid: '2A29' });\n"
"  assert(mfg.length === 2 && mfg[0] === 86 && mfg[1] === 75, 'ble.read initial char value failed');\n"
"  await ble.setCharValue({ charUuid: '2A29', data: new Uint8Array([65, 83, 84]) });\n"
"  const mfg2 = await ble.read({ charUuid: '2A29' });\n"
"  assert(mfg2.length === 3 && mfg2[2] === 84, 'ble.setCharValue failed');\n"
"  await ble.write({ charUuid: 'FFE2', data: new Uint8Array([1, 2, 3, 4]) });\n"
"  const rd = await ble.read({ charUuid: 'FFE2' });\n"
"  assert(rd instanceof Uint8Array && rd.length === 4 && rd[3] === 4, 'ble.read FFE2 mismatch');\n"
"  await ble.subscribe({ charUuid: 'FFE3', enable: true });\n"
"  await ble.notify({ charUuid: 'FFE3', data: new Uint8Array([9, 8, 7, 6]) });\n"
"  await ble.setMtu(185);\n"
"  await new Promise(r => setTimeout(r, 15));\n"
"  assert(notified === 1 && lastNotifyChar === 'FFE3', 'ble.notify UUID event missed');\n"
"  assert(writeReqs === 1 && subEvents === 1, 'ble.writeReq/subscribeChanged missed');\n"
"  unsubBle(); unsubWr(); unsubSub();\n"
"  await ble.disconnect();\n"
"  globalThis.__EMB_PART1A = true;\n"
"})().catch(e => { globalThis.__EMB_TEST_ERR = String(e && e.stack ? e.stack : e); });\n";

static const char *k_test_script_1b =
"(async () => {\n"
"  const assert = (c, m) => { if (!c) throw new Error('ASSERT: ' + m); };\n"
"  const ap = await aster.emb.wlan.startAP({ ssid: 'VaporKit-AP' });\n"
"  assert(ap.apActive === true, 'wlan.startAP failed');\n"
"  const sta = await aster.emb.wlan.connect({ ssid: 'VaporKit-AP', password: 'secret' });\n"
"  assert(sta.connected === true && sta.ip === '192.168.4.2', 'wlan.connect failed');\n"
"\n"
"  const u1 = aster.emb.open('uart1');\n"
"  const uRing = u1.openRing('rx', { frameBytes: 1, capacityFrames: 16, overflow: 'backpressure', sampleFormat: 'raw_u8' });\n"
"  const tx = new Uint8Array([0x55, 0xAA, 0x10, 0x20, 0x30]);\n"
"  await u1.write(tx);\n"
"  const rx = new Uint8Array(16);\n"
"  const udr = uRing.drainInto(rx);\n"
"  assert(udr.framesRead === 5 && rx[0] === 0x55 && rx[4] === 0x30, 'uart ring loopback failed');\n"
"  uRing.close(); u1.close();\n"
"  const u2 = aster.emb.open('uart2');\n"
"  let conflictCaught = false;\n"
"  try { await u2.write(tx); } catch (e) { conflictCaught = (e.code === 'PIN_CONFLICT'); }\n"
"  assert(conflictCaught, 'uart2 PIN_CONFLICT not raised');\n"
"  u2.close();\n"
"  globalThis.__EMB_PART1 = true;\n"
"})().catch(e => { globalThis.__EMB_TEST_ERR = String(e && e.stack ? e.stack : e); });\n";

static const char *k_test_script_2 =
"(async () => {\n"
"  const assert = (c, m) => { if (!c) throw new Error('ASSERT: ' + m); };\n"
"  const addrs = await aster.emb.i2c.scan();\n"
"  assert(addrs.includes(0x18) && addrs.includes(0x63), 'i2c.scan failed');\n"
"  await aster.emb.i2c.writeReg({ addr: 0x18, reg: 0x10, data: new Uint8Array([0x42, 0x99]) });\n"
"  const i2cRd = await aster.emb.i2c.readReg({ addr: 0x18, reg: 0x10, len: 2 });\n"
"  assert(i2cRd[0] === 0x42 && i2cRd[1] === 0x99, 'i2c reg rw failed');\n"
"  const spiRx = await aster.emb.spi.transfer(new Uint8Array([7, 8, 9]));\n"
"  assert(spiRx.length === 3 && spiRx[2] === 9, 'spi loopback failed');\n"
"  aster.emb.gpio.writeSync(45, 1);\n"
"  assert(aster.emb.gpio.readSync(45) === 1, 'gpio sync failed');\n"
"  await aster.emb.kv.set('bootCount', 42);\n"
"  assert((await aster.emb.kv.get('bootCount')) === 42, 'kv failed');\n"
"  await aster.emb.storage.write('/test.bin', new Uint8Array([11, 22, 33]));\n"
"  const fbytes = await aster.emb.storage.read('/test.bin');\n"
"  assert(fbytes.length === 3 && fbytes[1] === 22, 'storage rw failed');\n"
"\n"
"  const micProbe = aster.emb.custom('mic_probe');\n"
"  await micProbe.call('configure', { sampleRate: 16000, bits: 24 });\n"
"  let micWakes = 0;\n"
"  const micRing = micProbe.openRing('pcm', {\n"
"    frameBytes: 3, capacityFrames: 1024, watermarkFrames: 160,\n"
"    overflow: aster.emb.RingOverflow.Overwrite, sampleFormat: aster.emb.RingFormat.I24Le,\n"
"    onWatermark() { micWakes++; }\n"
"  });\n"
"  assert(micRing.capacityBytes === 3072, 'i24_le compact RAM check failed');\n"
"  const pcm = new Int32Array(512);\n"
"  let got = 0;\n"
"  for (let i = 0; i < 12 && got < 256; ++i) {\n"
"    await new Promise(r => setTimeout(r, 15));\n"
"    const tmp = new Int32Array(256);\n"
"    const d = micRing.drainInto(tmp);\n"
"    for (let k = 0; k < d.framesRead && got < pcm.length; ++k) pcm[got++] = tmp[k];\n"
"  }\n"
"  assert(got >= 256 && micWakes >= 1, 'custom mic_probe i24_le ring did not stream');\n"
"  function goertzel(buf, n, sr, hz) {\n"
"    const w = 2 * Math.PI * hz / sr, c = 2 * Math.cos(w);\n"
"    let s0 = 0, s1 = 0, s2 = 0;\n"
"    for (let i = 0; i < n; ++i) { s0 = buf[i] + c * s1 - s2; s2 = s1; s1 = s0; }\n"
"    return s1 * s1 + s2 * s2 - c * s1 * s2;\n"
"  }\n"
"  const p1k = goertzel(pcm, 256, 16000, 1000);\n"
"  const p3k = goertzel(pcm, 256, 16000, 3000);\n"
"  assert(p1k > p3k * 50, '1kHz Goertzel peak failed: ' + p1k + ' vs ' + p3k);\n"
"  micRing.close();\n"
"  micProbe.close();\n"
"\n"
"  const imuRing = aster.emb.imu.openRing('samples', {\n"
"    frameBytes: 12, capacityFrames: 64, watermarkFrames: 4,\n"
"    overflow: 'overwrite', sampleFormat: 'i16_le'\n"
"  });\n"
"  await new Promise(r => setTimeout(r, 50));\n"
"  const imuBuf = new Int16Array(64 * 6);\n"
"  const idr = imuRing.drainInto(imuBuf);\n"
"  assert(idr.framesRead >= 4 && imuBuf[2] === 16384, 'imu ring drain failed');\n"
"  imuRing.close();\n"
"\n"
"  const p1s = aster.emb.custom('p1s');\n"
"  const bat = p1s.callSync('readBattery');\n"
"  assert(bat.voltageMv === 4120 && bat.soc === 92, 'custom p1s failed');\n"
"  p1s.close();\n"
"  const ac = new AbortController();\n"
"  const pCancel = aster.emb.ble.scan({}, { signal: ac.signal });\n"
"  ac.abort();\n"
"  let aborted = false;\n"
"  try { await pCancel; } catch (e) { aborted = (e.code === 'CANCELLED'); }\n"
"  assert(aborted, 'AbortSignal cancel failed');\n"
"\n"
"  globalThis.__EMB_TEST_OK = true;\n"
"})().catch(e => { globalThis.__EMB_TEST_ERR = String(e && e.stack ? e.stack : e); });\n";

static bool script_done = false;
static char last_log[512];

static void on_console(void *ctx, bool is_error, const char *text, size_t len)
{
    (void)ctx;
    if (is_error) {
        fprintf(stderr, "[JS ERR] %.*s\n", (int)len, text);
    }
    if (len >= sizeof(last_log)) len = sizeof(last_log) - 1u;
    memcpy(last_log, text, len);
    last_log[len] = '\0';
    if (strstr(last_log, "EMB_SCRIPT_PASS")) script_done = true;
}

int main(void)
{
    AsterConfig cfg;
    aster_config_init(&cfg);
    cfg.platform = aster_posix_platform();
    cfg.memory_limit = 16u * 1024u * 1024u;
    cfg.policy.emb = true;

    Aster *a = NULL;
    CHECK(aster_create(&cfg, &a) == ASTER_OK);
    CHECK(aster_emb_mock_install(a, UINT64_C(2000000)) == ASTER_OK);

    AsterDocument *doc = NULL;
    CHECK(aster_document_create(a, &doc) == ASTER_OK);
    AsterScriptConfig sc = { .log = on_console, .stack_limit = 2u * 1024u * 1024u };
    AsterScript *script = NULL;
    CHECK(aster_script_create(doc, &sc, &script) == ASTER_OK);

    CHECK(aster_script_evaluate(script, k_test_script_1, strlen(k_test_script_1), "emb_test_1a.js", false) == ASTER_OK);
    CHECK(aster_script_evaluate(script, k_test_script_1b, strlen(k_test_script_1b), "emb_test_1b.js", false) == ASTER_OK);
    CHECK(aster_script_evaluate(script, k_test_script_2, strlen(k_test_script_2), "emb_test_2.js", false) == ASTER_OK);

    /* Pump up to 800 ms until async suite finishes */
    uint64_t start = aster_now_ns(a);
    while (aster_now_ns(a) - start < UINT64_C(800000000)) {
        uint64_t next = 0;
        CHECK(aster_pump(a, 64u, &next) == ASTER_OK);
        const char *probe =
            "if (globalThis.__EMB_TEST_ERR) { console.error(globalThis.__EMB_TEST_ERR); throw new Error(globalThis.__EMB_TEST_ERR); }"
            "if (globalThis.__EMB_PART1A && globalThis.__EMB_PART1 && globalThis.__EMB_TEST_OK) console.log('EMB_SCRIPT_PASS');";
        CHECK(aster_script_evaluate(script, probe, strlen(probe), "probe.js", false) == ASTER_OK);
        if (script_done) break;
        struct timespec ts = { .tv_sec = 0, .tv_nsec = 5000000 };
        nanosleep(&ts, NULL);
    }
    CHECK(script_done);

    /* Destroy script realm and verify 100% native resource cleanup */
    CHECK(aster_script_destroy(script) == ASTER_OK);
    AsterEmbStats st = aster_emb_stats(a);
    CHECK(st.active_handles == 0u);
    CHECK(st.active_rings == 0u);
    CHECK(st.active_subscriptions == 0u);
    CHECK(st.pending_requests == 0u);
    CHECK(st.ring_bytes == 0u);

    CHECK(aster_destroy(a) == ASTER_OK);
    puts("PASS emb_script_test");
    return 0;
}
