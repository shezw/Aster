# Aster | Offline Web Crypto SubtleCrypto.digest & context regression | 2026-12-16
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Offline verification of SubtleCrypto.digest, random APIs, budget and page teardown."""
import hashlib
import json
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import zipfile

# Official NIST FIPS 180-4 test vectors (cross-checked against Python hashlib below).
NIST_VECTORS = {
    'empty': {
        'bytes': b'',
        'SHA-256': 'e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855',
        'SHA-384': '38b060a751ac96384cd9327eb1b1e36a21fdb71114be07434c0cc7bf63f6e1da274edebfe76f65fbd51ad2f14898b95b',
        'SHA-512': 'cf83e1357eefb8bdf1542850d66d8007d620e4050b5715dc83f4a921d36ce9ce47d0d13c5d85f2b0ff8318d2877eec2f63b931bd47417a81a538327af927da3e',
    },
    'abc': {
        'bytes': b'abc',
        'SHA-256': 'ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad',
        'SHA-384': 'cb00753f45a35e8bb5a03d699ac65007272c32ab0eded1631a8b605a43ff5bed8086072ba1e7cc2358baeca134c825a7',
        'SHA-512': 'ddaf35a193617abacc417349ae20413112e6fa4e89a97ea20a9eeee64b55d39a2192992a274fc1a836ba3c23a3feebbd454d4423643ce80e2a9ac94fa54ca49f',
    },
    'nist56': {
        'bytes': b'abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq',
        'SHA-256': '248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1',
    },
}


def build_expected():
    for label, entry in NIST_VECTORS.items():
        data = entry['bytes']
        for alg, pinned in entry.items():
            if alg == 'bytes':
                continue
            computed = hashlib.new(alg.lower().replace('-', ''), data).hexdigest()
            assert computed == pinned, (label, alg, computed, pinned)

    nist112 = (b'abcdefghbcdefghicdefghijdefghijkefghijklfghijklmghijklmnhijklmno'
               b'ijklmnopjklmnopqklmnopqrlmnopqrsmnopqrstnopqrstu')
    all256 = bytes(range(256))
    slice_sub = bytes(range(16, 48))
    mut_small = bytes((i * 17 + 3) & 0xff for i in range(64))
    mut_large = bytes((i * 31 + 7) & 0xff for i in range(512))
    bulk128k = bytes((i * 13 + 5) & 0xff for i in range(131072))

    return {
        'empty': {
            'SHA-256': NIST_VECTORS['empty']['SHA-256'],
            'SHA-384': NIST_VECTORS['empty']['SHA-384'],
            'SHA-512': NIST_VECTORS['empty']['SHA-512'],
        },
        'abc': {
            'SHA-256': NIST_VECTORS['abc']['SHA-256'],
            'SHA-384': NIST_VECTORS['abc']['SHA-384'],
            'SHA-512': NIST_VECTORS['abc']['SHA-512'],
        },
        'nist56': {
            'SHA-256': NIST_VECTORS['nist56']['SHA-256'],
            'SHA-384': hashlib.sha384(NIST_VECTORS['nist56']['bytes']).hexdigest(),
            'SHA-512': hashlib.sha512(NIST_VECTORS['nist56']['bytes']).hexdigest(),
        },
        'nist112': {
            'SHA-256': hashlib.sha256(nist112).hexdigest(),
            'SHA-384': hashlib.sha384(nist112).hexdigest(),
            'SHA-512': hashlib.sha512(nist112).hexdigest(),
        },
        'all256': {
            'SHA-256': hashlib.sha256(all256).hexdigest(),
            'SHA-384': hashlib.sha384(all256).hexdigest(),
            'SHA-512': hashlib.sha512(all256).hexdigest(),
        },
        'slice_sub': hashlib.sha256(slice_sub).hexdigest(),
        'mut_small': hashlib.sha256(mut_small).hexdigest(),
        'mut_large': hashlib.sha256(mut_large).hexdigest(),
        'bulk128k': hashlib.sha256(bulk128k).hexdigest(),
    }


WEB_SCRIPT = r"""
const EXPECTED = __EXPECTED__;
const HAS_DIGEST = __HAS_DIGEST__;
const enc = new TextEncoder();

function ok(cond, msg) {
  if (!cond) throw new Error('FAIL: ' + msg);
}

function toHex(buf) {
  ok(buf instanceof ArrayBuffer, 'result must be ArrayBuffer');
  ok(Object.prototype.toString.call(buf) === '[object ArrayBuffer]', 'ArrayBuffer toStringTag');
  return Array.from(new Uint8Array(buf), b => b.toString(16).padStart(2, '0')).join('');
}

async function expectReject(fn, wantName, label) {
  let promise;
  try {
    promise = fn();
  } catch (syncErr) {
    throw new Error(label + ': threw synchronously (' + syncErr + ') instead of returning rejected Promise');
  }
  ok(promise instanceof Promise, label + ': must return Promise');
  let rejected = false;
  let err = null;
  try {
    await promise;
  } catch (e) {
    rejected = true;
    err = e;
  }
  ok(rejected, label + ': unexpectedly resolved');
  if (typeof wantName === 'string') {
    ok(err && err.name === wantName, label + ': expected ' + wantName + ', got ' + (err && err.name) + ' (' + err + ')');
  } else {
    ok(err === wantName, label + ': expected exact thrown error object');
  }
}

(async () => {
  // 1. Existing Crypto identity, isSecureContext, randomUUID & getRandomValues regression.
  ok(isSecureContext === true, 'file:// app must be a secure context');
  ok(crypto === globalThis.crypto && crypto instanceof Crypto, 'crypto identity');
  ok(Object.hasOwn(Crypto.prototype, 'randomUUID'), 'randomUUID exposed in secure context');
  const u1 = crypto.randomUUID();
  const u2 = crypto.randomUUID();
  const uuidRe = /^[0-9a-f]{8}-[0-9a-f]{4}-4[0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}$/;
  ok(uuidRe.test(u1) && uuidRe.test(u2) && u1 !== u2, 'randomUUID v4 format');
  const rnd = new Uint8Array(16);
  ok(crypto.getRandomValues(rnd) === rnd, 'getRandomValues identity');
  let quotaErr = null;
  try { crypto.getRandomValues(new Uint8Array(65537)); } catch (e) { quotaErr = e && e.name; }
  ok(quotaErr === 'QuotaExceededError', 'getRandomValues quota');

  if (!HAS_DIGEST) {
    ok(!('subtle' in crypto) && crypto.subtle === undefined, 'subtle must be absent without digest backend');
    ok(!('SubtleCrypto' in globalThis) && typeof SubtleCrypto === 'undefined', 'SubtleCrypto absent without backend');
    console.log('SUBTLE_OK=' + JSON.stringify({ hasDigest: false, checks: 'absent_verified' }));
    return;
  }

  // 2. Surface exposure, Web IDL descriptors, constructor and object identity.
  ok(typeof SubtleCrypto === 'function' && SubtleCrypto.name === 'SubtleCrypto' && SubtleCrypto.length === 0, 'SubtleCrypto ctor');
  const ctorDesc = Object.getOwnPropertyDescriptor(globalThis, 'SubtleCrypto');
  ok(ctorDesc && ctorDesc.writable === true && ctorDesc.enumerable === false && ctorDesc.configurable === true, 'SubtleCrypto descriptor');
  const subtleDesc = Object.getOwnPropertyDescriptor(Crypto.prototype, 'subtle');
  ok(subtleDesc && typeof subtleDesc.get === 'function' && subtleDesc.set === undefined && subtleDesc.enumerable === true && subtleDesc.configurable === true, 'Crypto.prototype.subtle descriptor');
  let badGet = null;
  try { subtleDesc.get.call({}); } catch (e) { badGet = e && e.name; }
  ok(badGet === 'TypeError', 'subtle getter receiver brand check');
  let ctorNewErr = null;
  try { new SubtleCrypto(); } catch (e) { ctorNewErr = e && e.name; }
  ok(ctorNewErr === 'TypeError', 'new SubtleCrypto throws TypeError');
  let ctorCallErr = null;
  try { SubtleCrypto(); } catch (e) { ctorCallErr = e && e.name; }
  ok(ctorCallErr === 'TypeError', 'SubtleCrypto() throws TypeError');

  const subtle = crypto.subtle;
  ok(subtle === crypto.subtle, 'crypto.subtle singleton');
  ok(subtle instanceof SubtleCrypto, 'crypto.subtle instanceof SubtleCrypto');
  ok(Object.prototype.toString.call(subtle) === '[object SubtleCrypto]', 'SubtleCrypto toStringTag');
  const protoNames = Object.getOwnPropertyNames(SubtleCrypto.prototype).sort();
  ok(protoNames.join(',') === 'constructor,digest', 'only digest exposed on SubtleCrypto.prototype: ' + protoNames.join(','));
  const digestDesc = Object.getOwnPropertyDescriptor(SubtleCrypto.prototype, 'digest');
  ok(digestDesc && digestDesc.writable === true && digestDesc.enumerable === true && digestDesc.configurable === true, 'digest descriptor');
  ok(subtle.digest.name === 'digest' && subtle.digest.length === 2, 'digest function metadata');

  // 3. Asynchronous Promise semantics & distinct ArrayBuffer results.
  const order = [];
  const pAsync = subtle.digest('SHA-256', enc.encode('abc'));
  ok(pAsync instanceof Promise, 'digest returns Promise');
  pAsync.then(() => order.push('resolved'));
  order.push('sync');
  const bAsync = await pAsync;
  ok(order.join(',') === 'sync,resolved', 'digest must settle asynchronously: ' + order.join(','));
  ok(bAsync.byteLength === 32 && toHex(bAsync) === EXPECTED.abc['SHA-256'], 'async abc SHA-256');
  const bAsync2 = await subtle.digest('SHA-256', enc.encode('abc'));
  ok(bAsync !== bAsync2, 'each digest call returns a distinct ArrayBuffer');
  new Uint8Array(bAsync).fill(0);
  ok(toHex(await subtle.digest('SHA-256', enc.encode('abc'))) === EXPECTED.abc['SHA-256'], 'mutating returned buffer has no side effects');

  // 4. NIST & binary vectors across SHA-256, SHA-384, SHA-512 (string, object, case-insensitive, wide string).
  const nist56Bytes = enc.encode('abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq');
  const nist112Bytes = enc.encode('abcdefghbcdefghicdefghijdefghijkefghijklfghijklmghijklmnhijklmnoijklmnopjklmnopqklmnopqrlmnopqrsmnopqrstnopqrstu');
  const all256 = new Uint8Array(256);
  for (let i = 0; i < 256; ++i) all256[i] = i;

  for (const [alg, bytesLen] of [['SHA-256', 32], ['SHA-384', 48], ['SHA-512', 64]]) {
    const emptyBuf = await subtle.digest(alg, new Uint8Array(0));
    ok(emptyBuf.byteLength === bytesLen && toHex(emptyBuf) === EXPECTED.empty[alg], 'empty ' + alg);
    const abcBuf = await subtle.digest({ name: alg }, enc.encode('abc'));
    ok(abcBuf.byteLength === bytesLen && toHex(abcBuf) === EXPECTED.abc[alg], 'abc obj ' + alg);
    const n56Buf = await subtle.digest(alg.toLowerCase(), nist56Bytes);
    ok(n56Buf.byteLength === bytesLen && toHex(n56Buf) === EXPECTED.nist56[alg], 'nist56 lower ' + alg);
    const n112Buf = await subtle.digest({ name: alg[0].toLowerCase() + alg[1].toUpperCase() + alg.slice(2), extra: 1 }, nist112Bytes);
    ok(n112Buf.byteLength === bytesLen && toHex(n112Buf) === EXPECTED.nist112[alg], 'nist112 mixed ' + alg);
    const binBuf = await subtle.digest(alg, all256);
    ok(binBuf.byteLength === bytesLen && toHex(binBuf) === EXPECTED.all256[alg], 'all256 ' + alg);
  }

  // Wide UTF-16 sliced algorithm names, inherited name, toString() name, Proxy algorithm.
  const wideStr = ('\u{1F600}SHA-256').slice(2);
  const wideObj = { name: ('\u{1F600}sha-512').slice(2) };
  ok(toHex(await subtle.digest(wideStr, enc.encode('abc'))) === EXPECTED.abc['SHA-256'], 'wide string alg');
  ok(toHex(await subtle.digest(wideObj, enc.encode('abc'))) === EXPECTED.abc['SHA-512'], 'wide obj alg');
  ok(toHex(await subtle.digest(Object.create({ name: 'SHA-256' }), enc.encode('abc'))) === EXPECTED.abc['SHA-256'], 'inherited name');
  ok(toHex(await subtle.digest({ name: { toString() { return 'sHa-256'; } } }, enc.encode('abc'))) === EXPECTED.abc['SHA-256'], 'toString name');
  ok(toHex(await subtle.digest(new Proxy({ name: 'SHA-256' }, {}), enc.encode('abc'))) === EXPECTED.abc['SHA-256'], 'proxy alg');

  // 5. ArrayBuffer, all TypedArray views, DataView with byteOffset/byteLength, 0-length slice, detached buffers.
  const backing = new ArrayBuffer(64);
  const backingBytes = new Uint8Array(backing);
  for (let i = 0; i < 64; ++i) backingBytes[i] = i;
  const subBuf = backing.slice(16, 48);
  ok(toHex(await subtle.digest('SHA-256', subBuf)) === EXPECTED.slice_sub, 'ArrayBuffer direct');
  ok(toHex(await subtle.digest('SHA-256', new ArrayBuffer(0))) === EXPECTED.empty['SHA-256'], 'empty ArrayBuffer');

  const views = [
    new Uint8Array(backing, 16, 32),
    new Int8Array(backing, 16, 32),
    new Uint8ClampedArray(backing, 16, 32),
    new Uint16Array(backing, 16, 16),
    new Int16Array(backing, 16, 16),
    new Uint32Array(backing, 16, 8),
    new Int32Array(backing, 16, 8),
    new Float32Array(backing, 16, 8),
    new Float64Array(backing, 16, 4),
    new BigInt64Array(backing, 16, 4),
    new BigUint64Array(backing, 16, 4),
    new DataView(backing, 16, 32),
  ];
  for (const v of views) {
    ok(toHex(await subtle.digest('SHA-256', v)) === EXPECTED.slice_sub, 'offset view ' + v.constructor.name);
  }
  ok(toHex(await subtle.digest('SHA-256', new Uint8Array(backing, 20, 0))) === EXPECTED.empty['SHA-256'], '0-len Uint8Array slice');
  ok(toHex(await subtle.digest('SHA-256', new DataView(backing, 20, 0))) === EXPECTED.empty['SHA-256'], '0-len DataView slice');

  // Detached ArrayBuffer and detached view must hash as 0 bytes (Web IDL BufferSource semantics).
  const detBuf = new ArrayBuffer(16);
  new Uint8Array(detBuf).fill(0x42);
  const detView = new Uint8Array(detBuf, 4, 8);
  structuredClone(detBuf, { transfer: [detBuf] });
  ok(detBuf.byteLength === 0, 'buffer detached');
  ok(toHex(await subtle.digest('SHA-256', detBuf)) === EXPECTED.empty['SHA-256'], 'detached ArrayBuffer');
  ok(toHex(await subtle.digest('SHA-256', detView)) === EXPECTED.empty['SHA-256'], 'detached view');

  // 6. Immediate post-call mutation/detachment AND getter-time mutation/detachment (<=256B and >256B).
  const m1 = new Uint8Array(64);
  for (let i = 0; i < 64; ++i) m1[i] = (i * 17 + 3) & 0xff;
  const pm1 = subtle.digest('SHA-256', m1);
  m1.fill(0xff);
  ok(toHex(await pm1) === EXPECTED.mut_small, 'post-call mutation with string alg');

  const m2 = new Uint8Array(64);
  for (let i = 0; i < 64; ++i) m2[i] = (i * 17 + 3) & 0xff;
  const pm2 = subtle.digest({ name: 'SHA-256' }, m2);
  m2.fill(0x00);
  ok(toHex(await pm2) === EXPECTED.mut_small, 'post-call mutation with plain object alg');

  const m3Buf = new ArrayBuffer(64);
  const m3 = new Uint8Array(m3Buf);
  for (let i = 0; i < 64; ++i) m3[i] = (i * 17 + 3) & 0xff;
  const pm3 = subtle.digest('SHA-256', m3Buf);
  structuredClone(m3Buf, { transfer: [m3Buf] });
  ok(toHex(await pm3) === EXPECTED.mut_small, 'post-call detachment');

  // Getter mutates & detaches small (<=256B stack snapshot) and large (>256B heap snapshot) buffers.
  const gsBuf = new ArrayBuffer(64);
  const gs = new Uint8Array(gsBuf);
  for (let i = 0; i < 64; ++i) gs[i] = (i * 17 + 3) & 0xff;
  const gsRes = await subtle.digest({
    get name() {
      gs.fill(0xaa);
      structuredClone(gsBuf, { transfer: [gsBuf] });
      return 'SHA-256';
    }
  }, gs);
  ok(toHex(gsRes) === EXPECTED.mut_small, 'getter mutation+detach small');

  const glBuf = new ArrayBuffer(512);
  const gl = new Uint8Array(glBuf);
  for (let i = 0; i < 512; ++i) gl[i] = (i * 31 + 7) & 0xff;
  const glRes = await subtle.digest({
    get name() {
      gl.fill(0xbb);
      structuredClone(glBuf, { transfer: [glBuf] });
      return 'SHA-256';
    }
  }, gl);
  ok(toHex(glRes) === EXPECTED.mut_large, 'getter mutation+detach large');

  const tsBytes = new Uint8Array(64);
  for (let i = 0; i < 64; ++i) tsBytes[i] = (i * 17 + 3) & 0xff;
  const tsRes = await subtle.digest({
    name: { toString() { tsBytes.fill(0x33); return 'SHA-256'; } }
  }, tsBytes);
  ok(toHex(tsRes) === EXPECTED.mut_small, 'toString mutation');

  // Bulk 128 KiB input inside 8 MiB budget.
  const bulk = new Uint8Array(131072);
  for (let i = 0; i < bulk.length; ++i) bulk[i] = (i * 13 + 5) & 0xff;
  ok(toHex(await subtle.digest('SHA-256', bulk)) === EXPECTED.bulk128k, '128 KiB string alg');
  ok(toHex(await subtle.digest({ name: 'SHA-256' }, bulk)) === EXPECTED.bulk128k, '128 KiB plain object alg');

  // 7. Error arguments, unsupported algorithms (including SHA-1), argument ordering & custom getter errors.
  const z = new Uint8Array(0);
  for (const badAlg of ['SHA-1', 'sha-1', 'MD5', 'SHA256', 'SHA-224', 'SHA-256 ', ' SHA-256', 'SHA-256\0', '', 'SHA-512/256', null, undefined, 256, true]) {
    await expectReject(() => subtle.digest(badAlg, z), 'NotSupportedError', 'unsupported alg ' + String(badAlg));
  }
  for (const badObj of [{ name: 'SHA-1' }, { name: 'MD5' }, { name: null }, { name: 256 }]) {
    await expectReject(() => subtle.digest(badObj, z), 'NotSupportedError', 'unsupported obj ' + JSON.stringify(badObj));
  }

  await expectReject(() => subtle.digest(), 'TypeError', '0 args');
  await expectReject(() => subtle.digest('SHA-256'), 'TypeError', '1 arg');
  await expectReject(() => subtle.digest({}, z), 'TypeError', 'empty dict');
  await expectReject(() => subtle.digest({ name: undefined }, z), 'TypeError', 'undefined dict name');
  await expectReject(() => subtle.digest(new String('SHA-256'), z), 'TypeError', 'boxed String');
  await expectReject(() => subtle.digest(Symbol('SHA-256'), z), 'TypeError', 'Symbol alg');
  await expectReject(() => subtle.digest({ name: Symbol('SHA-256') }, z), 'TypeError', 'Symbol dict name');
  for (const badData of [null, undefined, 'abc', [1, 2, 3], {}, 123]) {
    await expectReject(() => subtle.digest('SHA-256', badData), 'TypeError', 'bad data ' + typeof badData);
  }
  const rab = new ArrayBuffer(8, { maxByteLength: 16 });
  await expectReject(() => subtle.digest('SHA-256', rab), 'TypeError', 'resizable ArrayBuffer');
  await expectReject(() => subtle.digest('SHA-256', new Uint8Array(rab)), 'TypeError', 'resizable view');
  await expectReject(() => SubtleCrypto.prototype.digest.call({}, 'SHA-256', z), 'TypeError', 'bad receiver {}');
  await expectReject(() => SubtleCrypto.prototype.digest.call(crypto, 'SHA-256', z), 'TypeError', 'bad receiver crypto');

  const boom = new RangeError('custom getter failure');
  await expectReject(() => subtle.digest({ get name() { throw boom; } }, z), boom, 'getter custom error');

  // Web IDL argument ordering: invalid data rejects before algorithm.name getter runs.
  let getterRan = false;
  await expectReject(() => subtle.digest({ get name() { getterRan = true; return 'SHA-256'; } }, 'not-buffer'), 'TypeError', 'arg order');
  ok(!getterRan, 'algorithm.name getter must not run when data is not a BufferSource');

  console.log('SUBTLE_OK=' + JSON.stringify({ hasDigest: true, checks: 'all_passed' }));
})().catch(e => {
  console.error('SUBTLE_FAIL=' + (e && e.stack ? e.stack : String(e)));
  throw e;
});
"""


def run_document_mode(binary: Path, has_digest: bool):
    expected = build_expected()
    script = (WEB_SCRIPT
              .replace('__EXPECTED__', json.dumps(expected))
              .replace('__HAS_DIGEST__', 'true' if has_digest else 'false'))
    html = f'<!doctype html><meta charset="utf-8"><title>SubtleDigest</title><script>{script}</script>'
    with tempfile.TemporaryDirectory() as directory:
        app = Path(directory) / 'app'
        app.mkdir()
        (app / 'index.html').write_text(html, encoding='utf-8')
        package = Path(directory) / 'app.astp'
        with zipfile.ZipFile(package, 'w', zipfile.ZIP_DEFLATED) as archive:
            archive.write(app / 'index.html', 'index.html')
        for mount in (app, package):
            proc = subprocess.run(
                [str(binary), '--app', str(mount), '--memory-limit', '8M',
                 '--deny-network', '--run-ms', '500', '--stack-limit', '4194304'],
                capture_output=True, text=True, timeout=30)
            records = [json.loads(line) for line in proc.stdout.splitlines() if line.strip()]
            ok_msgs = [json.loads(r['message'][10:]) for r in records
                       if r['kind'] == 'console' and r['message'].startswith('SUBTLE_OK=')]
            exceptions = [r for r in records if r['kind'] == 'exception']
            final = next((r for r in records if r['kind'] == 'result'), None)
            if (proc.returncode != 0 or not ok_msgs or exceptions or not final
                    or final['status'] != 'ok' or final['exceptions'] != 0
                    or final['heap_peak'] > 8 * 1024 * 1024
                    or final['closed_live'] != final['instance_live']):
                raise SystemExit(
                    f'mount={mount} rc={proc.returncode}\nstdout={proc.stdout}\nstderr={proc.stderr}')
            assert ok_msgs == [{'hasDigest': has_digest,
                                'checks': 'all_passed' if has_digest else 'absent_verified'}], ok_msgs
    print(f'Pass: SubtleCrypto.digest document mode (has_digest={has_digest}, directory + .astp, 8 MiB budget)')


def run_view_mode(binary: Path, fonts: Path, backend: str, has_digest: bool):
    expected = build_expected()
    if has_digest:
        page1_js = (
            "const b = new Uint8Array([97, 98, 99]);"
            "for (let i = 0; i < 4; ++i) crypto.subtle.digest('SHA-256', b);"
            "crypto.subtle.digest({ name: 'SHA-512' }, b);"
            "location.href = 'page2.html';"
        )
        page2_js = (
            "const hex = b => Array.from(new Uint8Array(b), x => x.toString(16).padStart(2, '0')).join('');"
            "(async () => {"
            "  const h256 = hex(await crypto.subtle.digest('SHA-256', new TextEncoder().encode('abc')));"
            "  const h512 = hex(await crypto.subtle.digest({ name: 'sha-512' }, new Uint8Array(0)));"
            f"  if (h256 !== '{expected['abc']['SHA-256']}' || h512 !== '{expected['empty']['SHA-512']}') throw Error('mismatch');"
            "  document.title = 'DIGEST_PAGE2_OK';"
            "})();"
        )
    else:
        page1_js = (
            "if ('subtle' in crypto || typeof SubtleCrypto !== 'undefined') throw Error('unexpected subtle p1');"
            "location.href = 'page2.html';"
        )
        page2_js = (
            "if (!isSecureContext || !('randomUUID' in crypto) || 'subtle' in crypto || typeof SubtleCrypto !== 'undefined') throw Error('unexpected p2');"
            "document.title = 'DIGEST_PAGE2_OK';"
        )

    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        for path in fonts.iterdir():
            if path.suffix in ('.otf', '.ttf'):
                shutil.copy(path, root)
        (root / 'index.html').write_text(
            f'<!doctype html><title>Page1</title><script>{page1_js}</script>', encoding='utf-8')
        (root / 'page2.html').write_text(
            f'<!doctype html><title>Page2</title><script>{page2_js}</script>', encoding='utf-8')
        proc = subprocess.run(
            [str(binary), '--app', str(root), '--backend', backend, '--meditation',
             '--deny-network', '--budget-mib', '8', '--viewport', '240x180',
             '--trace-navigation', '--run-ms', '600'],
            capture_output=True, text=True, timeout=60)
    log = proc.stdout + proc.stderr
    peak_match = re.search(r'heap_peak=(\d+)', log)
    if (proc.returncode != 0
            or 'video=meditation' not in log
            or 'status=ok exceptions=0' not in log
            or 'closed_blocks=1' not in log
            or 'document-url file:///page2.html' not in log
            or 'title=DIGEST_PAGE2_OK' not in log
            or not peak_match
            or int(peak_match.group(1)) > 8 * 1024 * 1024):
        raise SystemExit(log)
    print(f'Pass: SubtleCrypto.digest view navigation ({backend}, has_digest={has_digest}, heap_peak={peak_match.group(1)})')


def main():
    if len(sys.argv) >= 2 and sys.argv[1] == '--view':
        run_view_mode(Path(sys.argv[2]).resolve(), Path(sys.argv[3]).resolve(),
                      sys.argv[4], sys.argv[5] == 'ON')
    else:
        run_document_mode(Path(sys.argv[1]).resolve(), sys.argv[2] == 'ON')


if __name__ == '__main__':
    main()
