#!/usr/bin/env node
/* Aster | A S T E R | Zero-dependency WebSocket file-level HotReload CLI | 2026-12-14
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 *
 * Usage:
 *   node tools/aster-hotreload.mjs ws://192.168.100.144:9222/ watch ./my-app [--persist]
 *   node tools/aster-hotreload.mjs ws://127.0.0.1:9222/ push ./my-app/style.css style.css [--persist] [--apply auto|css|reload|none]
 *   node tools/aster-hotreload.mjs ws://127.0.0.1:9222/ delete style.css [--tombstone] [--persist]
 *   node tools/aster-hotreload.mjs ws://127.0.0.1:9222/ list
 *   node tools/aster-hotreload.mjs ws://127.0.0.1:9222/ clear
 */
import crypto from 'node:crypto';
import fs from 'node:fs';
import path from 'node:path';

const CHUNK_THRESHOLD = 512 * 1024;
const CHUNK_SIZE = 256 * 1024;

function normalizeWsUrl(raw) {
  if (!raw) throw new Error('WebSocket URL required (e.g. ws://127.0.0.1:9222/)');
  if (raw.startsWith('ws://') || raw.startsWith('wss://')) return raw;
  if (raw.startsWith('http://')) return 'ws://' + raw.slice(7);
  if (raw.startsWith('tcp://')) return 'ws://' + raw.slice(6);
  if (/^\d+$/.test(raw)) return `ws://127.0.0.1:${raw}/`;
  return `ws://${raw}/`;
}

function connectRpc(wsUrl) {
  return new Promise((resolve, reject) => {
    const ws = new WebSocket(wsUrl);
    let nextId = 1;
    const pending = new Map();

    ws.addEventListener('open', () => resolve({
      rpc(method, params = {}) {
        return new Promise((res, rej) => {
          const id = nextId++;
          pending.set(id, { res, rej });
          ws.send(JSON.stringify({ jsonrpc: '2.0', id, method, params }));
        });
      },
      onEvent(fn) {
        ws.addEventListener('message', (ev) => {
          try {
            const msg = JSON.parse(String(ev.data));
            if (msg.method && msg.id === undefined) fn(msg.method, msg.params);
          } catch {}
        });
      },
      close() { ws.close(); }
    }));

    ws.addEventListener('error', (err) => reject(err?.error || new Error('WebSocket error')));
    ws.addEventListener('message', (ev) => {
      let msg;
      try { msg = JSON.parse(String(ev.data)); } catch { return; }
      if (msg.id !== undefined && pending.has(msg.id)) {
        const { res, rej } = pending.get(msg.id);
        pending.delete(msg.id);
        if (msg.error) rej(new Error(`${msg.error.code}: ${msg.error.message}`));
        else res(msg.result);
      }
    });
  });
}

function isTextPath(relPath) {
  return /\.(html?|css|m?js|json|svg|xml|txt|md|csv)$/i.test(relPath);
}

async function pushFile(client, localPath, relPath, { persist = false, apply = 'auto' } = {}) {
  const buf = fs.readFileSync(localPath);
  const sha256 = crypto.createHash('sha256').update(buf).digest('hex');
  const normRel = relPath.split(path.sep).join('/').replace(/^\/+/, '');

  if (buf.length <= CHUNK_THRESHOLD) {
    const params = { path: normRel, sha256, persist, apply };
    if (isTextPath(normRel) && !buf.includes(0)) {
      params.text = buf.toString('utf8');
    } else {
      params.dataBase64 = buf.toString('base64');
    }
    return client.rpc('HotReload.putFile', params);
  }

  const { uploadId } = await client.rpc('HotReload.beginFile', {
    path: normRel,
    totalBytes: buf.length,
    sha256,
  });
  for (let off = 0; off < buf.length; off += CHUNK_SIZE) {
    const slice = buf.subarray(off, Math.min(off + CHUNK_SIZE, buf.length));
    await client.rpc('HotReload.writeChunk', {
      uploadId,
      dataBase64: slice.toString('base64'),
    });
  }
  return client.rpc('HotReload.commitFile', { uploadId, persist, apply });
}

function parseFlags(args) {
  const positional = [];
  const flags = { persist: false, tombstone: false, apply: 'auto' };
  for (let i = 0; i < args.length; ++i) {
    const a = args[i];
    if (a === '--persist') flags.persist = true;
    else if (a === '--tombstone') flags.tombstone = true;
    else if (a === '--apply' && args[i + 1]) flags.apply = args[++i];
    else positional.push(a);
  }
  return { positional, flags };
}

async function main() {
  const { positional, flags } = parseFlags(process.argv.slice(2));
  const [rawUrl, cmd, arg1, arg2] = positional;
  if (!rawUrl || !cmd) {
    console.error('Usage: node tools/aster-hotreload.mjs <ws-url> <watch|push|delete|list|clear> ...');
    process.exit(2);
  }

  const wsUrl = normalizeWsUrl(rawUrl);
  const client = await connectRpc(wsUrl);

  if (cmd === 'list') {
    const res = await client.rpc('HotReload.list');
    console.log(JSON.stringify(res, null, 2));
    client.close();
    return;
  }

  if (cmd === 'clear') {
    const res = await client.rpc('HotReload.clear', { apply: flags.apply });
    console.log(JSON.stringify(res, null, 2));
    client.close();
    return;
  }

  if (cmd === 'delete') {
    if (!arg1) throw new Error('delete requires <rel-path>');
    const res = await client.rpc('HotReload.deleteFile', {
      path: arg1,
      tombstone: flags.tombstone,
      persist: flags.persist,
      apply: flags.apply,
    });
    console.log(JSON.stringify(res, null, 2));
    client.close();
    return;
  }

  if (cmd === 'push') {
    if (!arg1) throw new Error('push requires <local-file> [rel-path]');
    const rel = arg2 || path.basename(arg1);
    const res = await pushFile(client, arg1, rel, flags);
    console.log(JSON.stringify(res, null, 2));
    client.close();
    return;
  }

  if (cmd === 'watch') {
    if (!arg1) throw new Error('watch requires <app-dir>');
    const rootDir = path.resolve(arg1);
    const hello = await client.rpc('Inspector.hello');
    await client.rpc('Inspector.subscribe', { events: ['HotReload', 'Page'] });
    console.log(`[aster-hotreload] connected to ${wsUrl} (${hello.runtime} / ${hello.backend})`);
    console.log(`[aster-hotreload] watching ${rootDir} (persist=${flags.persist}) ...`);

    const timers = new Map();
    const watcher = fs.watch(rootDir, { recursive: true }, (_eventType, filename) => {
      if (!filename) return;
      const rel = String(filename).split(path.sep).join('/');
      if (rel.startsWith('.') || rel.includes('/.') || rel.endsWith('.tmp') || rel.includes('.aster_hot_')) return;

      clearTimeout(timers.get(rel));
      timers.set(rel, setTimeout(async () => {
        timers.delete(rel);
        const full = path.join(rootDir, rel);
        try {
          if (fs.existsSync(full) && fs.statSync(full).isFile()) {
            const t0 = performance.now();
            const r = await pushFile(client, full, rel, flags);
            const dt = (performance.now() - t0).toFixed(1);
            console.log(`[hot] ${rel} (${r.size} B) -> ${r.action} in ${dt} ms`);
          } else if (!fs.existsSync(full)) {
            const r = await client.rpc('HotReload.deleteFile', {
              path: rel,
              tombstone: true,
              persist: flags.persist,
              apply: flags.apply,
            });
            console.log(`[del] ${rel} -> ${r.action}`);
          }
        } catch (err) {
          console.error(`[err] ${rel}: ${err.message}`);
        }
      }, 40));
    });

    process.on('SIGINT', () => {
      watcher.close();
      client.close();
      process.exit(0);
    });
    return;
  }

  throw new Error(`Unknown command: ${cmd}`);
}

main().catch((err) => {
  console.error('ERROR:', err.message);
  process.exit(1);
});
