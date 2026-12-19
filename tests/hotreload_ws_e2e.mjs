#!/usr/bin/env node
/* Aster | A S T E R | Pure WebSocket (zero-Python) file-level HotReload E2E test | 2026-12-14
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import crypto from 'node:crypto';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';

const demoBin = process.argv[2];
const backend = process.argv[3] || 'cairo';
if (!demoBin) {
  console.error('Usage: node tests/hotreload_ws_e2e.mjs <aster_view_demo> [cairo|thorvg]');
  process.exit(2);
}

function makeStoredZip(entries) {
  /* Minimal deterministic ZIP (STORE) writer so we can test .astp without Python/external zip. */
  const locals = [];
  const centrals = [];
  let offset = 0;

  const crcTable = new Uint32Array(256);
  for (let n = 0; n < 256; ++n) {
    let c = n;
    for (let k = 0; k < 8; ++k) c = (c & 1) ? (0xedb88320 ^ (c >>> 1)) : (c >>> 1);
    crcTable[n] = c >>> 0;
  }
  const crc32 = (buf) => {
    let c = 0xffffffff;
    for (let i = 0; i < buf.length; ++i) c = crcTable[(c ^ buf[i]) & 0xff] ^ (c >>> 8);
    return (c ^ 0xffffffff) >>> 0;
  };

  for (const [name, content] of entries) {
    const nameBuf = Buffer.from(name, 'utf8');
    const dataBuf = Buffer.isBuffer(content) ? content : Buffer.from(content, 'utf8');
    const crc = crc32(dataBuf);

    const lh = Buffer.alloc(30);
    lh.writeUInt32LE(0x04034b50, 0);
    lh.writeUInt16LE(20, 4);
    lh.writeUInt16LE(0, 6);
    lh.writeUInt16LE(0, 8);
    lh.writeUInt16LE(0, 10);
    lh.writeUInt16LE(0, 12);
    lh.writeUInt32LE(crc, 14);
    lh.writeUInt32LE(dataBuf.length, 18);
    lh.writeUInt32LE(dataBuf.length, 22);
    lh.writeUInt16LE(nameBuf.length, 26);
    lh.writeUInt16LE(0, 28);
    locals.push(lh, nameBuf, dataBuf);

    const ch = Buffer.alloc(46);
    ch.writeUInt32LE(0x02014b50, 0);
    ch.writeUInt16LE(20, 4);
    ch.writeUInt16LE(20, 6);
    ch.writeUInt16LE(0, 8);
    ch.writeUInt16LE(0, 10);
    ch.writeUInt16LE(0, 12);
    ch.writeUInt16LE(0, 14);
    ch.writeUInt32LE(crc, 16);
    ch.writeUInt32LE(dataBuf.length, 20);
    ch.writeUInt32LE(dataBuf.length, 24);
    ch.writeUInt16LE(nameBuf.length, 28);
    ch.writeUInt16LE(0, 30);
    ch.writeUInt16LE(0, 32);
    ch.writeUInt16LE(0, 34);
    ch.writeUInt16LE(0, 36);
    ch.writeUInt32LE(0, 38);
    ch.writeUInt32LE(offset, 42);
    centrals.push(ch, nameBuf);

    offset += lh.length + nameBuf.length + dataBuf.length;
  }

  const cdBuf = Buffer.concat(centrals);
  const eocd = Buffer.alloc(22);
  eocd.writeUInt32LE(0x06054b50, 0);
  eocd.writeUInt16LE(0, 4);
  eocd.writeUInt16LE(0, 6);
  eocd.writeUInt16LE(entries.length, 8);
  eocd.writeUInt16LE(entries.length, 10);
  eocd.writeUInt32LE(cdBuf.length, 12);
  eocd.writeUInt32LE(offset, 16);
  eocd.writeUInt16LE(0, 20);
  return Buffer.concat([...locals, cdBuf, eocd]);
}

function startAster(appPath) {
  return new Promise((resolve, reject) => {
    const proc = spawn(demoBin, [
      '--app', appPath,
      '--backend', backend,
      '--headless',
      '--inspector', 'tcp://127.0.0.1:0',
    ], { stdio: ['ignore', 'pipe', 'pipe'] });

    let stderrBuf = '';
    const timer = setTimeout(() => {
      proc.kill('SIGKILL');
      reject(new Error(`Timed out waiting for inspector endpoint. stderr:\n${stderrBuf}`));
    }, 10000);

    proc.stderr.on('data', (chunk) => {
      stderrBuf += chunk.toString('utf8');
      const m = stderrBuf.match(/inspector=tcp:\/\/([^\s]+)/);
      if (m) {
        clearTimeout(timer);
        resolve({ proc, wsUrl: `ws://${m[1]}/` });
      }
    });
    proc.on('exit', (code) => {
      clearTimeout(timer);
      reject(new Error(`aster_view_demo exited early (${code}). stderr:\n${stderrBuf}`));
    });
  });
}

function connectWs(wsUrl) {
  return new Promise((resolve, reject) => {
    const ws = new WebSocket(wsUrl);
    let nextId = 1;
    const pending = new Map();
    const events = [];
    const waiters = [];

    const checkWaiters = () => {
      for (let i = waiters.length - 1; i >= 0; --i) {
        const w = waiters[i];
        const idx = events.findIndex(w.pred);
        if (idx >= 0) {
          const ev = events.splice(idx, 1)[0];
          clearTimeout(w.timer);
          waiters.splice(i, 1);
          w.res(ev);
        }
      }
    };

    ws.addEventListener('open', () => resolve({
      rpc(method, params = {}) {
        return new Promise((res, rej) => {
          const id = nextId++;
          pending.set(id, { res, rej });
          ws.send(JSON.stringify({ jsonrpc: '2.0', id, method, params }));
        });
      },
      waitEvent(pred, timeoutMs = 5000) {
        const idx = events.findIndex(pred);
        if (idx >= 0) return Promise.resolve(events.splice(idx, 1)[0]);
        return new Promise((res, rej) => {
          const timer = setTimeout(() => rej(new Error('Timed out waiting for WS event')), timeoutMs);
          waiters.push({ pred, res, rej, timer });
        });
      },
      close() { ws.close(); }
    }));
    ws.addEventListener('error', (e) => reject(e?.error || new Error('WS error')));
    ws.addEventListener('message', (ev) => {
      const msg = JSON.parse(String(ev.data));
      if (msg.id !== undefined && pending.has(msg.id)) {
        const { res, rej } = pending.get(msg.id);
        pending.delete(msg.id);
        if (msg.error) rej(Object.assign(new Error(msg.error.message), { code: msg.error.code }));
        else res(msg.result);
      } else if (msg.method) {
        events.push(msg);
        checkWaiters();
      }
    });
  });
}

async function runSuite(label, appPath, expectPersist) {
  const { proc, wsUrl } = await startAster(appPath);
  const client = await connectWs(wsUrl);
  try {
    const hello = await client.rpc('Inspector.hello');
    assert.ok(hello.domains.includes('HotReload'), 'HotReload domain advertised');
    await client.rpc('Inspector.subscribe', { events: ['Page', 'HotReload'] });

    /* Verify initial JS state & CSS width */
    const initVal = await client.rpc('Runtime.evaluate', { expression: 'window.__ver' });
    assert.equal(initVal.value, '"v1"');
    await client.rpc('Runtime.evaluate', { expression: 'window.__state = 42' });

    const box = await client.rpc('DOM.querySelector', { selector: '#box' });
    const s1 = await client.rpc('CSS.getComputedStyle', { nodeId: box.nodeId, properties: ['width'] });
    assert.equal(s1.properties.width, '80px');

    /* 1. File-level CSS hot-swap: ZERO reload, preserves window.__state === 42! */
    const cssRes = await client.rpc('HotReload.putFile', {
      path: 'style.css',
      text: '#box { width: 220px; height: 40px; }',
      apply: 'auto',
    });
    assert.equal(cssRes.action, 'css-hot-swap');
    assert.equal(cssRes.reloaded, false);
    assert.equal(cssRes.matchedSheets, 1);

    const s2 = await client.rpc('CSS.getComputedStyle', { nodeId: box.nodeId, properties: ['width'] });
    assert.equal(s2.properties.width, '220px');
    const keptState = await client.rpc('Runtime.evaluate', { expression: 'window.__state' });
    assert.equal(keptState.value, '42', 'JS state must survive zero-refresh CSS hot-swap');

    /* 2. File-level JS hot-reload over the SAME WebSocket (keeps connection alive!) */
    const navPromise = client.waitEvent((e) => e.method === 'Page.navigated');
    const jsRes = await client.rpc('HotReload.putFile', {
      path: 'app.js',
      text: 'window.__ver = "v2-hot"; document.getElementById("label").textContent = "HOT_V2";',
      apply: 'auto',
      persist: expectPersist,
    });
    assert.equal(jsRes.action, 'page-reload');
    assert.equal(jsRes.reloaded, true);
    assert.equal(jsRes.persisted, expectPersist);

    await navPromise;
    /* Wait briefly for reloaded script to execute */
    let ver2 = '';
    for (let i = 0; i < 30; ++i) {
      const r = await client.rpc('Runtime.evaluate', { expression: 'window.__ver' });
      ver2 = r.value;
      if (ver2 === '"v2-hot"') break;
      await new Promise((r) => setTimeout(r, 25));
    }
    assert.equal(ver2, '"v2-hot"', 'Reloaded page must execute overlaid app.js');

    /* Verify style.css overlay STILL applies after full Page.reload! */
    const box2 = await client.rpc('DOM.querySelector', { selector: '#box' });
    const s3 = await client.rpc('CSS.getComputedStyle', { nodeId: box2.nodeId, properties: ['width'] });
    assert.equal(s3.properties.width, '220px', 'Overlaid style.css must survive Page.reload');

    /* 3. Chunked binary upload + SHA-256 verification */
    const payload = Buffer.from('binary-payload-0123456789-abcdef', 'utf8');
    const sha256 = crypto.createHash('sha256').update(payload).digest('hex');
    const { uploadId } = await client.rpc('HotReload.beginFile', {
      path: 'data/chunked.txt',
      totalBytes: payload.length,
      sha256,
    });
    await client.rpc('HotReload.writeChunk', { uploadId, dataBase64: payload.subarray(0, 12).toString('base64') });
    await client.rpc('HotReload.writeChunk', { uploadId, dataBase64: payload.subarray(12).toString('base64') });
    const committed = await client.rpc('HotReload.commitFile', { uploadId, apply: 'none' });
    assert.equal(committed.sha256, sha256);

    const readBack = await client.rpc('Resources.readFile', { path: 'data/chunked.txt' });
    assert.equal(readBack.text, payload.toString('utf8'));

    /* 4. Quit cleanly */
    await client.rpc('Runtime.quit');
    console.log(`PASS [${label}]: CSS zero-refresh hot-swap + JS WS reload + chunked SHA-256 + persist=${expectPersist}`);
  } finally {
    client.close();
    await new Promise((r) => {
      const t = setTimeout(() => { proc.kill('SIGKILL'); r(); }, 2000);
      proc.once('exit', () => { clearTimeout(t); r(); });
    });
  }
}

async function main() {
  const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'aster-hotreload-e2e-'));
  try {
    const html = `<!doctype html><html><head><link rel="stylesheet" href="style.css"></head><body><div id="box"><span id="label">INIT</span></div><script src="app.js"></script></body></html>`;
    const css = `#box { width: 80px; height: 20px; }`;
    const js = `window.__ver = "v1";`;

    /* Case A: Directory-backed app (with persist=true verification) */
    const dirApp = path.join(tmp, 'dir-app');
    fs.mkdirSync(dirApp, { recursive: true });
    fs.writeFileSync(path.join(dirApp, 'index.html'), html);
    fs.writeFileSync(path.join(dirApp, 'style.css'), css);
    fs.writeFileSync(path.join(dirApp, 'app.js'), js);

    await runSuite('dir-app', dirApp, true);
    assert.ok(fs.readFileSync(path.join(dirApp, 'app.js'), 'utf8').includes('v2-hot'),
      'persist=true must atomically update file on disk');

    /* Case B: Read-only .astp archive app (file-level hot update without touching .astp!) */
    const astpPath = path.join(tmp, 'sample.astp');
    const zipBytes = makeStoredZip([
      ['index.html', html],
      ['style.css', css],
      ['app.js', js],
    ]);
    fs.writeFileSync(astpPath, zipBytes);
    const astpHashBefore = crypto.createHash('sha256').update(fs.readFileSync(astpPath)).digest('hex');

    await runSuite('.astp-archive', astpPath, false);
    const astpHashAfter = crypto.createHash('sha256').update(fs.readFileSync(astpPath)).digest('hex');
    assert.equal(astpHashAfter, astpHashBefore, '.astp archive bytes must remain untouched');

    console.log('ALL WEBSOCKET HOT-RELOAD E2E TESTS PASSED');
  } finally {
    fs.rmSync(tmp, { recursive: true, force: true });
  }
}

main().catch((err) => {
  console.error('FAIL:', err);
  process.exit(1);
});
