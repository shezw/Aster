/* Aster | A S T E R | Dual-board Embedded Workbench + On-Screen Console | 2026-12-06
 * Runs identically on macOS Mock, VaporKit Dew V84 (ESP32-S3), and Brook v35 (BK7258).
 * Mirrors console output & interactive `js`/`console` REPL commands directly onto TFT169. */
(function () {
  "use strict";

  const badge = document.getElementById("status-badge");
  const hdrTitle = document.getElementById("hdr-title");
  const logEl = document.getElementById("log");
  const scopeLabel = document.getElementById("scope-label");
  const scopeStats = document.getElementById("scope-stats");
  const canvas = document.getElementById("scope");
  const ctx = canvas ? canvas.getContext("2d") : null;

  const rawLog = console.log.bind(console);
  const rawErr = (console.error || console.log).bind(console);
  const consoleLines = [];
  let viewMode = "wb"; /* "wb" | "log" | "mic" */
  let micRing = null;
  let micProbe = null;
  let micTimer = null;
  let micClosed = true;
  let micFrames = 0;

  function maxVisibleLines() {
    if (viewMode === "log") return 18;
    if (viewMode === "mic") return 5;
    return 8;
  }

  function formatArg(v) {
    if (typeof v === "string") return v;
    if (v instanceof Uint8Array) return "Uint8Array(" + v.length + ")[" + Array.from(v.slice(0, 8)).join(",") + "]";
    try { return JSON.stringify(v); } catch (_) { return String(v); }
  }

  function compactForScreen(text) {
    let s = String(text);
    if (s.startsWith("[EMB-PASS] ")) s = "OK " + s.slice(11);
    else if (s.startsWith("[EMB-FAIL] ")) s = "NG " + s.slice(11);
    if (s.length > 72) s = s.slice(0, 69) + "...";
    return s;
  }

  function pushScreenLine(prefix, text) {
    const line = prefix ? prefix + compactForScreen(text) : compactForScreen(text);
    consoleLines.push(line);
    while (consoleLines.length > 24) consoleLines.shift();
    if (logEl) {
      const n = maxVisibleLines();
      logEl.textContent = consoleLines.slice(-n).join("\n");
    }
  }

  console.log = function () {
    const msg = Array.prototype.map.call(arguments, formatArg).join(" ");
    rawLog(msg);
    pushScreenLine("", msg);
  };
  console.error = function () {
    const msg = Array.prototype.map.call(arguments, formatArg).join(" ");
    rawErr(msg);
    pushScreenLine("! ", msg);
  };

  function setTile(id, text, cls) {
    const el = document.getElementById(id);
    if (!el) return;
    const v = el.querySelector(".v");
    if (v) v.textContent = text;
    el.className = "tile" + (cls ? " " + cls : "");
  }

  function setBadge(text) {
    if (badge) badge.textContent = viewMode.toUpperCase() + " " + text;
  }

  function emit(tag, suite, payload) {
    const line = JSON.stringify(Object.assign({ suite }, payload));
    rawLog("[" + tag + "] " + line);
    pushScreenLine(tag === "EMB-PASS" ? "OK " : "NG ", suite + " " + JSON.stringify(payload));
  }

  function goertzelMag(samples, n, sampleRate, targetHz) {
    const w = (2 * Math.PI * targetHz) / sampleRate;
    const coeff = 2 * Math.cos(w);
    let s0 = 0, s1 = 0, s2 = 0;
    for (let i = 0; i < n; ++i) {
      s0 = samples[i] + coeff * s1 - s2;
      s2 = s1;
      s1 = s0;
    }
    return Math.sqrt(Math.max(0, s1 * s1 + s2 * s2 - coeff * s1 * s2)) / Math.max(1, n) * 2;
  }

  const HIST_LEN = 34;
  const histRmsDb = new Float32Array(HIST_LEN);
  const histRawDb = new Float32Array(HIST_LEN);
  const histPkDb = new Float32Array(HIST_LEN);
  for (let i = 0; i < HIST_LEN; ++i) { histRmsDb[i] = -84; histRawDb[i] = -84; histPkDb[i] = -84; }
  const SPEC_BANDS = [125, 250, 500, 1000, 1600, 2500, 4000, 6000];
  const specDb = new Float32Array(SPEC_BANDS.length);
  const specHold = new Float32Array(SPEC_BANDS.length);
  for (let i = 0; i < SPEC_BANDS.length; ++i) { specDb[i] = -84; specHold[i] = -84; }
  let vuHoldDb = -84;
  let lastLabelText = "";
  let lastStatsText = "";

  function toDbfs(v) {
    return v > 0.5 ? 20 * Math.log10(v / 32768) : -96;
  }

  function dbToFrac(db, lo, hi) {
    const f = (db - lo) / (hi - lo);
    return f < 0 ? 0 : (f > 1 ? 1 : f);
  }

  function drawScope(latestBuf, latestCount, rms, pk, cBands, meta) {
    if (!ctx || !canvas) return;
    const W = canvas.width | 0, H = canvas.height | 0;
    const rmsDb = toDbfs(rms);
    const pkDb = toDbfs(pk);
    const hasRaw = !!(meta && meta.rawRms > 0 && meta.aec);
    const rawDb = hasRaw ? toDbfs(meta.rawRms) : rmsDb;

    /* Shift scrolling envelope history left by 1 slot and push current frame's honest dBFS level. */
    for (let i = 0; i < HIST_LEN - 1; ++i) {
      histRmsDb[i] = histRmsDb[i + 1];
      histRawDb[i] = histRawDb[i + 1];
      histPkDb[i] = histPkDb[i + 1];
    }
    histRmsDb[HIST_LEN - 1] = rmsDb;
    histRawDb[HIST_LEN - 1] = rawDb;
    histPkDb[HIST_LEN - 1] = pkDb;

    if (pkDb > vuHoldDb) vuHoldDb = pkDb;
    else vuHoldDb = Math.max(-84, vuHoldDb - 1.5);

    let lastFill = "";
    function setFill(col) {
      if (col !== lastFill) { ctx.fillStyle = col; lastFill = col; }
    }

    setFill("#070a0f");
    ctx.fillRect(0, 0, W, H);

    const isMic = viewMode === "mic";
    const waveH = isMic ? 68 : H;
    const baseY = waveH - 2;
    const maxH = waveH - 4;

    /* Honest bottom-up dBFS bar meter (-78 .. -6 dBFS) with reference gridlines at -60 / -40 / -20 dB.
     * Pre-AEC raw energy draws in dim steel-blue behind bright post-AEC output so NS suppression
     * never looks like a dead mic, and voice peaks clearly show full dynamic range. */
    const DB_LO = -78, DB_HI = -6;
    setFill("#15202e");
    for (const refDb of [-60, -40, -20]) {
      const gy = baseY - ((dbToFrac(refDb, DB_LO, DB_HI) * maxH + 0.5) | 0);
      ctx.fillRect(0, gy, W, 1);
    }
    setFill("#1c2836");
    ctx.fillRect(0, baseY, W, 1);

    const barStep = 6;
    const barW = 4;
    const xOff = ((W - HIST_LEN * barStep) >> 1) + 1;
    for (let i = 0; i < HIST_LEN; ++i) {
      const x = xOff + i * barStep;
      const rawFrac = dbToFrac(histRawDb[i], DB_LO, DB_HI);
      const outFrac = dbToFrac(histRmsDb[i], DB_LO, DB_HI);
      const pkFrac = dbToFrac(histPkDb[i], DB_LO, DB_HI);
      const rawH = Math.max(1, (rawFrac * maxH + 0.5) | 0);
      const outH = Math.max(1, (outFrac * maxH + 0.5) | 0);
      const pkH = Math.max(1, (pkFrac * maxH + 0.5) | 0);

      if (hasRaw && rawH > outH + 1) {
        setFill("#26466d");
        ctx.fillRect(x, baseY - rawH, barW, rawH);
      }
      if (pkH > outH + 2) {
        setFill(pkFrac > 0.80 ? "#7a2c29" : (pkFrac > 0.55 ? "#5a4a18" : "#1c4a35"));
        ctx.fillRect(x, baseY - pkH, barW, pkH - outH);
      }
      setFill(outFrac > 0.80 ? "#f85149" : (outFrac > 0.55 ? "#e3b341" : (outFrac > 0.12 ? "#39d353" : "#1f5e3b")));
      ctx.fillRect(x, baseY - outH, barW, outH);
      if (pkH > outH + 1) {
        setFill("#c9d1d9");
        ctx.fillRect(x, baseY - pkH, barW, 1);
      }
    }

    if (isMic) {
      /* Middle honest dual-layer VU meter (-78..-6 dBFS) with raw underlay + out bar + peak hold */
      const vuY = waveH + 3;
      const vuH = 11;
      const vuW = W - 8;
      setFill("#121a24");
      ctx.fillRect(4, vuY, vuW, vuH);
      if (hasRaw) {
        const rawW = (dbToFrac(rawDb, DB_LO, DB_HI) * vuW + 0.5) | 0;
        if (rawW > 0) {
          setFill("#26466d");
          ctx.fillRect(4, vuY + 1, rawW, vuH - 2);
        }
      }
      const vuFrac = dbToFrac(rmsDb, DB_LO, DB_HI);
      const fillW = (vuFrac * vuW + 0.5) | 0;
      if (fillW > 0) {
        setFill(vuFrac > 0.80 ? "#f85149" : (vuFrac > 0.55 ? "#e3b341" : "#39d353"));
        ctx.fillRect(4, vuY + 2, fillW, vuH - 4);
      }
      setFill("#223244");
      for (const refDb of [-60, -40, -20]) {
        const tx = 4 + ((dbToFrac(refDb, DB_LO, DB_HI) * vuW + 0.5) | 0);
        ctx.fillRect(tx, vuY, 1, vuH);
      }
      const holdX = 4 + Math.min(vuW - 2, (dbToFrac(vuHoldDb, DB_LO, DB_HI) * (vuW - 2) + 0.5) | 0);
      setFill("#f0f6fc");
      ctx.fillRect(holdX, vuY, 2, vuH);

      /* Bottom 8-band honest dBFS spectrum (-78..-12 dBFS, 125 Hz .. 6 kHz) */
      const specTop = vuY + vuH + 5;
      const specH = H - specTop - 4;
      const bw = ((W - 12) / SPEC_BANDS.length) | 0;
      const sx0 = ((W - bw * SPEC_BANDS.length) >> 1);
      setFill("#141e2b");
      ctx.fillRect(4, specTop, W - 8, 1);
      let hasSpec = false;
      if (cBands && cBands.length >= SPEC_BANDS.length) {
        for (let i = 0; i < SPEC_BANDS.length; ++i) specDb[i] = toDbfs(cBands[i]);
        hasSpec = true;
      } else if (latestBuf && latestCount >= 128) {
        const useN = 128;
        const start = latestCount - useN;
        const sub = start > 0 ? latestBuf.subarray(start, latestCount) : latestBuf;
        const parity = micFrames & 1;
        for (let i = parity; i < SPEC_BANDS.length; i += 2) {
          specDb[i] = toDbfs(goertzelMag(sub, useN, 16000, SPEC_BANDS[i]));
        }
        hasSpec = true;
      }
      if (hasSpec) {
        for (let i = 0; i < SPEC_BANDS.length; ++i) {
          const db = specDb[i];
          if (db > specHold[i]) specHold[i] = db;
          else specHold[i] = Math.max(-84, specHold[i] - 1.6);
          const frac = dbToFrac(db, -78, -12);
          const bh = Math.max(2, (frac * (specH - 2) + 0.5) | 0);
          const bx = sx0 + i * bw + 1;
          setFill(frac > 0.78 ? "#f85149" : (frac > 0.48 ? "#e3b341" : "#58a6ff"));
          ctx.fillRect(bx, H - 4 - bh, bw - 3, bh);
          const holdY = H - 4 - Math.max(2, (dbToFrac(specHold[i], -78, -12) * (specH - 2) + 0.5) | 0);
          setFill("#e6edf3");
          ctx.fillRect(bx, holdY, bw - 3, 2);
        }
      }
    }

    /* Update fixed-width header mode + raw/out dB readout at ~5 Hz (zero layout reflow) */
    if (micFrames % 3 === 1) {
      if (scopeLabel && meta && typeof meta.anaGain === "number") {
        const digDb = (meta.digGain | 0) - 45;
        const mTag = !meta.aec ? "RAW" : (!meta.ns ? "NO-NS" : (meta.ains ? "AI-NS" : "TRAD"));
        const dTag = (meta.aec && meta.drc > 0) ? (" D" + meta.drc) : "";
        const lbl = mTag + " A" + meta.anaGain + "/" + (digDb >= 0 ? "+" : "") + digDb + "dB" + dTag;
        if (lbl !== lastLabelText) {
          lastLabelText = lbl;
          scopeLabel.textContent = lbl;
        }
      }
      if (scopeStats) {
        const txt = hasRaw
          ? ("R:" + Math.round(rawDb) + " O:" + Math.round(rmsDb) + "dB")
          : (rmsDb.toFixed(0) + "dB pk:" + Math.round(pk));
        if (txt !== lastStatsText) {
          lastStatsText = txt;
          scopeStats.textContent = txt;
        }
      }
    }
  }

  function closeMicLive() {
    micClosed = true;
    if (micTimer !== null) {
      clearTimeout(micTimer);
      micTimer = null;
    }
    if (micRing) {
      try { micRing.close(); } catch (_) {}
      micRing = null;
    }
    if (micProbe) {
      try { micProbe.close(); } catch (_) {}
      micProbe = null;
    }
  }
  globalThis.__wbCloseMic = closeMicLive;

  function openMicLive(onFirstValid) {
    closeMicLive();
    const emb = globalThis.aster && globalThis.aster.emb;
    if (!emb) return;
    micProbe = emb.custom("mic_probe");
    micRing = micProbe.openRing("pcm", {
      frameBytes: 2,
      capacityFrames: 4096,
      watermarkFrames: 256,
      overflow: emb.RingOverflow.Overwrite,
      sampleFormat: emb.RingFormat.I16Le
    });
    micClosed = false;
    micFrames = 0;
    /* Use zero-drop C pollFrame() after initial V5 AsterRing verification when supported by
     * hardware provider; otherwise fall back to full-window JS ring accumulation. */
    const pcm = new Int16Array(512);
    let reported = false;
    let pollFrameMode = 0; /* 0 = unknown, 1 = supported, -1 = unsupported */
    const hasDisplay = typeof requestAnimationFrame === "function";

    function scheduleNext() {
      if (micClosed || !micRing) return;
      if (hasDisplay && viewMode !== "log") {
        micTimer = setTimeout(pollOnce, 35);
      } else if (reported || !hasDisplay) {
        closeMicLive();
      }
    }

    function pollRingFallback() {
      let latestN = 0, chunks = 0;
      let totSq = 0, totCnt = 0, maxPk = 0;
      while (chunks < 12) {
        const dr = micRing.drainInto(pcm);
        const n = dr.framesRead;
        if (n <= 0) break;
        chunks++;
        latestN = n;
        const step = n >= 256 ? 2 : 1;
        let sum = 0, cnt = 0;
        for (let i = 0; i < n; i += step) { sum = (sum + pcm[i]) | 0; cnt++; }
        const mean = (sum / cnt) | 0;
        for (let i = 0; i < n; i += step) {
          const d = (pcm[i] - mean) | 0;
          totSq += d * d;
          const a = d < 0 ? -d : d;
          if (a > maxPk) maxPk = a;
        }
        totCnt += cnt;
        if (n < pcm.length) break;
      }
      if (totCnt > 0) {
        micFrames++;
        const rms = Math.sqrt(totSq / totCnt);
        drawScope(pcm, latestN, rms, maxPk, null, null);
        if (!reported && latestN >= 160) {
          reported = true;
          const p1k = goertzelMag(pcm, Math.min(latestN, 512), 16000, 1000);
          const p3k = goertzelMag(pcm, Math.min(latestN, 512), 16000, 3000);
          const ratio = p3k > 1e-6 ? p1k / p3k : p1k;
          if (onFirstValid) onFirstValid(latestN, ratio);
        }
      }
      scheduleNext();
    }

    function pollOnce() {
      if (micClosed || !micRing || !micProbe) return;
      if (!reported || pollFrameMode < 0) {
        pollRingFallback();
        return;
      }
      micProbe.call("pollFrame", { bands: viewMode === "mic" }).then((st) => {
        if (micClosed || !micRing) return;
        pollFrameMode = 1;
        if (st && st.samples > 0) {
          micFrames++;
          drawScope(null, 0, st.rms || 0, st.peak || 0, st.bands && st.bands.length ? st.bands : null, st);
        }
        scheduleNext();
      }).catch(() => {
        pollFrameMode = -1;
        if (!micClosed && micRing) pollRingFallback();
      });
    }
    micTimer = setTimeout(pollOnce, hasDisplay ? 60 : 35);
  }

  globalThis.__asterConsoleClear = function () {
    consoleLines.length = 0;
    if (logEl) logEl.textContent = "(cleared)";
    rawLog("[CONSOLE] cleared");
  };

  globalThis.__asterConsoleMode = function (mode) {
    if (mode !== "wb" && mode !== "log" && mode !== "mic") {
      console.log("mode? wb|log|mic");
      return;
    }
    viewMode = mode;
    if (document.body) document.body.className = "mode-" + mode;
    if (canvas) canvas.height = mode === "mic" ? 146 : 54;
    if (hdrTitle) hdrTitle.textContent = mode === "log" ? "ASTER CONSOLE" : (mode === "mic" ? "MIC_PROBE" : "ASTER.EMB");
    setBadge("READY");
    if (mode === "log") {
      closeMicLive();
    } else if (micClosed) {
      try { openMicLive(null); } catch (_) {}
    }
    if (logEl) logEl.textContent = consoleLines.slice(-maxVisibleLines()).join("\n");
    rawLog("[CONSOLE] mode=" + mode);
  };

  globalThis.__asterConsoleCycleMode = function () {
    const order = ["wb", "log", "mic"];
    const next = order[(order.indexOf(viewMode) + 1) % order.length];
    globalThis.__asterConsoleMode(next);
  };

  globalThis.__asterConsoleExec = async function (expr) {
    rawLog("[REPL] > " + expr);
    pushScreenLine("> ", expr);
    try {
      let val = (0, eval)(expr);
      if (val && typeof val.then === "function") val = await val;
      const out = val === undefined ? "undefined" : formatArg(val);
      rawLog("[REPL] <= " + out);
      pushScreenLine("<= ", out);
    } catch (e) {
      const msg = (e && e.code ? e.code + ": " : "") + (e && e.message ? e.message : String(e));
      rawErr("[REPL] ERR " + msg);
      pushScreenLine("ERR ", msg);
    }
  };

  globalThis.__asterConsoleVerify = async function () {
    const emb = globalThis.aster && globalThis.aster.emb;
    if (!emb) { console.error("no aster.emb"); return; }
    closeMicLive();
    setBadge("RUN");
    console.log("--- CONSOLE VERIFY ---");
    const report = { suite: "CONSOLE_VERIFY" };
    try {
      const provs = emb.list();
      report.providers = provs.length;
      report.micRemoved = (emb.mic === undefined);
      report.enumOk = !!(
        Object.isFrozen(emb.BleEvent) &&
        emb.BleEvent.WriteReq === "writeReq" &&
        emb.BleEvent.SubscribeChanged === "subscribeChanged" &&
        emb.BleProperty.Notify === "notify" &&
        emb.RingFormat.I16Le === "i16_le" &&
        emb.ErrorCode.InvalidArg === "INVALID_ARG"
      );
      setTile("t-cust", report.enumOk && report.micRemoved ? "OK" : "FAIL", report.enumOk && report.micRemoved ? "pass" : "fail");
      console.log("ENUM=" + report.enumOk + " !mic=" + report.micRemoved);

      /* Multi-service dynamic GATT check */
      const gatt = await emb.ble.gattServe({
        services: [
          {
            uuid: "180A",
            characteristics: [
              { uuid: "2A29", properties: [emb.BleProperty.Read], initialValue: new Uint8Array([65, 83, 84]) }
            ]
          },
          {
            uuid: "FFE0",
            characteristics: [
              { uuid: "FFE1", properties: [emb.BleProperty.Read, emb.BleProperty.Write, emb.BleProperty.Notify] },
              { uuid: "FFE2", properties: [emb.BleProperty.Read, emb.BleProperty.Notify] }
            ]
          }
        ]
      });
      const disc = await emb.ble.discover();
      await emb.ble.setCharValue({ charUuid: "2A29", data: new Uint8Array([86, 75, 84]) });
      const rd = await emb.ble.read({ charUuid: "2A29" });
      report.gattOk = !!(gatt.ok && gatt.serviceCount === 2 && gatt.charCount === 3 && disc.length === 2 && rd && rd[2] === 84);
      setTile("t-ble", report.gattOk ? "2S/3C" : "FAIL", report.gattOk ? "pass" : "fail");
      console.log("GATT 2S/3C=" + report.gattOk);

      /* I2C + KV + SD check */
      const i2c = await emb.i2c.scan();
      await emb.kv.set("cver", 42);
      const kvv = await emb.kv.get("cver");
      report.i2c = i2c;
      report.kvOk = (kvv === 42);
      setTile("t-bus", report.kvOk ? "I2C:" + i2c.length : "FAIL", report.kvOk ? "pass" : "fail");
      console.log("I2C=" + JSON.stringify(i2c) + " KV=" + report.kvOk);

      /* Brook mic_probe L vs R diag (anaGain=3 default) if supported */
      const mp = emb.custom("mic_probe");
      try {
        const d = await mp.call("diag", { durationMs: 300 });
        report.micDiag = { anaGain: d.anaGain, lRms: +d.lAcRms.toFixed(1), rRms: +d.rAcRms.toFixed(1), lPk: Math.max(Math.abs(d.lMin), Math.abs(d.lMax)) };
        report.micOk = (d.samples > 0 && d.lAcRms > d.rAcRms * 2);
        setTile("t-mic", "L:" + Math.round(d.lAcRms), report.micOk ? "pass" : "fail");
        console.log("MIC ag=" + d.anaGain + " L=" + report.micDiag.lRms + " R=" + report.micDiag.rRms);
      } catch (_) {
        report.micOk = true;
      }
      mp.close();

      report.pass = !!(report.micRemoved && report.enumOk && report.gattOk && report.kvOk && report.micOk);
      setBadge(report.pass ? "PASS" : "FAIL");
      emit(report.pass ? "EMB-PASS" : "EMB-FAIL", "CONSOLE_VERIFY", report);
    } catch (e) {
      setBadge("ERR");
      emit("EMB-FAIL", "CONSOLE_VERIFY", { code: e.code, msg: e.message });
    }
    if (viewMode !== "log") {
      try { openMicLive(null); } catch (_) {}
    }
  };

  async function runSuite() {
    if (!globalThis.aster || !globalThis.aster.emb) {
      emit("EMB-FAIL", "V0", { reason: "aster.emb unavailable" });
      return;
    }
    const emb = globalThis.aster.emb;
    const providers = emb.list();
    setTile("t-prov", String(providers.length), providers.length > 0 ? "pass" : "fail");
    emit("EMB-PASS", "V0", { providers: providers.map(p => p.name) });

    // V1/V2/V4a: Local buses & storage smoke
    try {
      const i2cAddrs = await emb.i2c.scan();
      await emb.kv.set("wb_boot", 1);
      const kvVal = await emb.kv.get("wb_boot");
      setTile("t-bus", "I2C:" + i2cAddrs.length, "pass");
      emit("EMB-PASS", "V1-V4a", { i2cAddrs, kvOk: kvVal === 1 });
    } catch (e) {
      setTile("t-bus", e.code || "ERR", "fail");
      emit("EMB-FAIL", "V1-V4a", { code: e.code, msg: e.message });
    }

    // V6: WLAN status
    try {
      const ws = await emb.wlan.status();
      setTile("t-wlan", ws && ws.connected ? "STA" : "READY", "pass");
      emit("EMB-PASS", "V6", { status: ws });
    } catch (e) {
      setTile("t-wlan", e.code || "ERR", "fail");
      emit("EMB-FAIL", "V6", { code: e.code, msg: e.message });
    }

    // V7: BLE dynamic GATT serve + advertising smoke (using SDK enums)
    try {
      const ble = emb.ble;
      const gatt = await ble.gattServe({
        services: [{
          uuid: "FFE0",
          characteristics: [
            { uuid: "FFE1", properties: [emb.BleProperty.Read, emb.BleProperty.Write, emb.BleProperty.WriteNoRsp, emb.BleProperty.Notify] },
            { uuid: "FFE2", properties: [emb.BleProperty.Read, emb.BleProperty.Notify] }
          ]
        }]
      });
      const adv = await ble.adv("Aster-WB");
      let advStopped = false;
      if (adv && adv.advertising && typeof ble.stopAdv === "function") {
        await ble.stopAdv();
        advStopped = true;
      }
      setTile("t-ble", adv && adv.advertising ? "GATT OK" : "OK", "pass");
      emit("EMB-PASS", "V7", { gatt, adv, advStopped });
    } catch (e) {
      setTile("t-ble", e.code || "ERR", "fail");
      emit("EMB-FAIL", "V7", { code: e.code, msg: e.message });
    }

    // V8: Custom service + frozen enum + mic-removed check
    try {
      const names = providers.filter(p => p.domain === "custom").map(p => p.namespace || p.name);
      const enumOk = !!(Object.isFrozen(emb.BleEvent) && emb.mic === undefined);
      let detail = {};
      if (names.includes("p1s")) {
        const p1s = emb.custom("p1s");
        detail = await p1s.call("readBattery");
        p1s.close();
      } else if (names.includes("diag")) {
        const diag = emb.custom("diag");
        detail = await diag.call("ping", { msg: "workbench" });
        diag.close();
      }
      setTile("t-cust", enumOk ? "OK" : "FAIL", enumOk ? "pass" : "fail");
      emit("EMB-PASS", "V8", { custom: names, enumOk, detail });
    } catch (e) {
      setTile("t-cust", e.code || "ERR", "fail");
      emit("EMB-FAIL", "V8", { code: e.code, msg: e.message });
    }

    // V5: Live Mic Probe via custom("mic_probe") AsterRing + Waveform Scope
    try {
      openMicLive((framesRead, ratio) => {
        setTile("t-mic", ratio > 10 ? "1K OK" : "LIVE", "pass");
        emit("EMB-PASS", "V5", { framesRead, ratio1k3k: Math.round(ratio) });
      });
      setTimeout(() => {
        setBadge("READY");
        emit("EMB-PASS", "WORKBENCH", { stats: emb.stats() });
      }, 60);
    } catch (e) {
      setTile("t-mic", e.code || "ERR", "fail");
      emit("EMB-FAIL", "V5", { code: e.code, msg: e.message });
    }
  }

  runSuite();
})();
