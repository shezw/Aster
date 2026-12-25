/*
 * Aster | A S T E R
 * Protocol-Identical End-to-End Test:
 *   1. Alibaba Cloud Bailian Qwen-Omni-Realtime WebSocket (VAD mode + Authorization header + PCM + barge-in)
 *   2. Google Gemini Live API (BidiGenerateContent WebSocket + 16k/24k PCM + interrupted barge-in)
 *   3. OpenAI Realtime GA WebRTC (/v1/realtime/client_secrets -> /v1/realtime/calls + real UDP ICE/DTLS/SRTP/SCTP/Opus)
 *   4. Alibaba Cloud Bailian WebRTC (/api/v1/webrtc/realtime + real UDP ICE/DTLS/SRTP/SCTP/Opus)
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 */
#include "aster/rtc.h"
#include "aster/media.h"
#include "aster/net.h"
#include "aster/websocket.h"
#if EMB_ENABLE
#include "aster/emb.h"
#endif
#include "aster/view.h"
#include "aster/script.h"
#include "posix.h"
#include "net.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        exit(1); \
    } \
} while (0)

struct AsterMediaAudioTrack {
    uint32_t   rate;
    uint8_t    ch;
    AsterRing *ring;
};

typedef struct {
    uint64_t frames_written;
    int64_t  abs_energy_sum;
    uint32_t flush_count;
} CaptureAudioOut;

static AsterStatus ao_open(void *ctx, const AsterMediaAudioTrackConfig *cfg,
                           AsterMediaAudioPullFn pull_cb, void *pull_opaque,
                           AsterMediaAudioTrack **out_track)
{
    (void)ctx; (void)pull_cb; (void)pull_opaque;
    AsterMediaAudioTrack *t = (AsterMediaAudioTrack *)calloc(1u, sizeof(*t));
    if (!t) return ASTER_NOMEM;
    t->rate = cfg->sample_rate_hz;
    t->ch = cfg->channels;
    *out_track = t;
    return ASTER_OK;
}
static AsterStatus ao_start(void *ctx, AsterMediaAudioTrack *t) { (void)ctx; (void)t; return ASTER_OK; }
static AsterStatus ao_stop(void *ctx, AsterMediaAudioTrack *t)
{
    (void)t;
    ++((CaptureAudioOut *)ctx)->flush_count;
    return ASTER_OK;
}
static void ao_close(void *ctx, AsterMediaAudioTrack *t) { (void)ctx; free(t); }
static AsterStatus ao_write(void *ctx, AsterMediaAudioTrack *t, const void *data,
                            uint32_t frames, uint32_t *out_written)
{
    (void)t;
    CaptureAudioOut *m = (CaptureAudioOut *)ctx;
    const int16_t *pcm = (const int16_t *)data;
    for (uint32_t i = 0; i < frames; ++i) {
        int32_t v = pcm[i];
        m->abs_energy_sum += (v < 0 ? -v : v);
    }
    m->frames_written += frames;
    if (out_written) *out_written = frames;
    return ASTER_OK;
}

typedef struct {
    AsterRing *ring;
    bool       started;
} SynthAudioIn;

static AsterStatus ai_open(void *ctx, const AsterMediaAudioTrackConfig *cfg,
                           AsterRing *out_ring, AsterMediaAudioTrack **out_track)
{
    SynthAudioIn *s = (SynthAudioIn *)ctx;
    AsterMediaAudioTrack *t = (AsterMediaAudioTrack *)calloc(1u, sizeof(*t));
    if (!t) return ASTER_NOMEM;
    t->rate = cfg->sample_rate_hz;
    t->ch = cfg->channels;
    t->ring = out_ring;
    s->ring = out_ring;
    *out_track = t;
    return ASTER_OK;
}
static AsterStatus ai_start(void *ctx, AsterMediaAudioTrack *t) { (void)t; ((SynthAudioIn *)ctx)->started = true; return ASTER_OK; }
static AsterStatus ai_stop(void *ctx, AsterMediaAudioTrack *t)  { (void)t; ((SynthAudioIn *)ctx)->started = false; return ASTER_OK; }
static void ai_close(void *ctx, AsterMediaAudioTrack *t)
{
    SynthAudioIn *s = (SynthAudioIn *)ctx;
    if (t && s->ring == t->ring) s->ring = NULL;
    free(t);
}

typedef struct {
    char   lines[128][256];
    size_t count;
    bool   had_error;
} LogCapture;

static void on_log(void *ctx, bool error, const char *text, size_t len)
{
    LogCapture *lc = (LogCapture *)ctx;
    if (error) {
        lc->had_error = true;
        fprintf(stderr, "[JS ERROR] %.*s\n", (int)len, text);
    } else {
        fprintf(stdout, "[JS] %.*s\n", (int)len, text);
    }
    if (lc->count < 128u) {
        size_t n = len < 255u ? len : 255u;
        memcpy(lc->lines[lc->count], text, n);
        lc->lines[lc->count][n] = '\0';
        ++lc->count;
    }
}

static bool has_log_prefix(const LogCapture *lc, const char *prefix)
{
    size_t plen = strlen(prefix);
    for (size_t i = 0; i < lc->count; ++i) {
        if (strncmp(lc->lines[i], prefix, plen) == 0) return true;
    }
    return false;
}

static const char *PROTOCOLS_JS_PART1 =
    "function bytesToB64(u8) {\n"
    "  let s = '';\n"
    "  for (let i = 0; i < u8.length; i++) s += String.fromCharCode(u8[i]);\n"
    "  return btoa(s);\n"
    "}\n"
    "function b64ToBytes(b64) {\n"
    "  const s = atob(b64);\n"
    "  const u8 = new Uint8Array(s.length);\n"
    "  for (let i = 0; i < s.length; i++) u8[i] = s.charCodeAt(i);\n"
    "  return u8;\n"
    "}\n"
    "function waitGatherComplete(pc) {\n"
    "  if (pc.iceGatheringState === 'complete') return Promise.resolve();\n"
    "  return new Promise(res => {\n"
    "    pc.addEventListener('icegatheringstatechange', () => {\n"
    "      if (pc.iceGatheringState === 'complete') res();\n"
    "    });\n"
    "  });\n"
    "}\n"
    "async function testBailianWsVad(wsPort) {\n"
    "  const mic = aster.emb.custom('media.audioIn');\n"
    "  const spk = aster.emb.custom('media.audioOut');\n"
    "  mic.callSync('start', { sampleRate: 16000, channels: 1 });\n"
    "  spk.callSync('open', { sampleRate: 24000, channels: 1 });\n"
    "  await new Promise((resolve, reject) => {\n"
    "    const ws = new WebSocket('ws://127.0.0.1:' + wsPort + '/api-ws/v1/realtime?model=qwen-omni-turbo-realtime', {\n"
    "      headers: { Authorization: 'Bearer sk-bailian-local-test' }\n"
    "    });\n"
    "    let timer = null;\n"
    "    let gotSpeechStart = false, gotTranscript = false, gotAudio = false;\n"
    "    ws.onerror = () => reject(new Error('Bailian WS error'));\n"
    "    ws.onopen = () => {\n"
    "      ws.send(JSON.stringify({\n"
    "        type: 'session.update',\n"
    "        session: {\n"
    "          modalities: ['text', 'audio'],\n"
    "          input_audio_format: 'pcm16',\n"
    "          output_audio_format: 'pcm16',\n"
    "          turn_detection: { type: 'server_vad', threshold: 0.5, silence_duration_ms: 800 }\n"
    "        }\n"
    "      }));\n"
    "      timer = setInterval(() => {\n"
    "        const pcm = mic.callSync('read', { maxBytes: 1600 });\n"
    "        if (pcm && pcm.byteLength > 0 && ws.readyState === 1) {\n"
    "          ws.send(JSON.stringify({ type: 'input_audio_buffer.append', audio: bytesToB64(new Uint8Array(pcm)) }));\n"
    "        }\n"
    "      }, 20);\n"
    "    };\n"
    "    ws.onmessage = (ev) => {\n"
    "      const msg = JSON.parse(ev.data);\n"
    "      if (msg.type === 'input_audio_buffer.speech_started') {\n"
    "        gotSpeechStart = true;\n"
    "        spk.callSync('flush');\n"
    "      } else if (msg.type === 'response.audio_transcript.delta') {\n"
    "        if (msg.delta === 'Bailian VAD OK') gotTranscript = true;\n"
    "      } else if (msg.type === 'response.audio.delta') {\n"
    "        const bytes = b64ToBytes(msg.delta);\n"
    "        spk.callSync('write', { pcm: bytes });\n"
    "        if (bytes.byteLength > 0) gotAudio = true;\n"
    "      } else if (msg.type === 'response.done') {\n"
    "        clearInterval(timer);\n"
    "        ws.close();\n"
    "        mic.callSync('stop'); spk.callSync('close');\n"
    "        if (!gotSpeechStart || !gotTranscript || !gotAudio) reject(new Error('Bailian WS incomplete'));\n"
    "        else { console.log('BAILIAN_WS_VAD_OK=true'); resolve(); }\n"
    "      }\n"
    "    };\n"
    "  });\n"
    "}\n";

static const char *PROTOCOLS_JS_PART2 =
    "async function testGeminiLiveWs(wsPort) {\n"
    "  const mic = aster.emb.custom('media.audioIn');\n"
    "  const spk = aster.emb.custom('media.audioOut');\n"
    "  mic.callSync('start', { sampleRate: 16000, channels: 1 });\n"
    "  spk.callSync('open', { sampleRate: 24000, channels: 1 });\n"
    "  await new Promise((resolve, reject) => {\n"
    "    const ws = new WebSocket('ws://127.0.0.1:' + wsPort + '/ws/google.ai.generativelanguage.v1beta.GenerativeService.BidiGenerateContent?key=AIza-gemini-local-test');\n"
    "    let timer = null;\n"
    "    let gotInterrupted = false, gotText = false, gotAudio = false;\n"
    "    ws.onerror = () => reject(new Error('Gemini WS error'));\n"
    "    ws.onopen = () => {\n"
    "      ws.send(JSON.stringify({\n"
    "        setup: {\n"
    "          model: 'models/gemini-2.5-flash-native-audio-preview-12-2025',\n"
    "          generationConfig: { responseModalities: ['AUDIO'] }\n"
    "        }\n"
    "      }));\n"
    "    };\n"
    "    ws.onmessage = (ev) => {\n"
    "      const msg = JSON.parse(ev.data);\n"
    "      if (msg.setupComplete) {\n"
    "        timer = setInterval(() => {\n"
    "          const pcm = mic.callSync('read', { maxBytes: 1600 });\n"
    "          if (pcm && pcm.byteLength > 0 && ws.readyState === 1) {\n"
    "            ws.send(JSON.stringify({\n"
    "              realtimeInput: { mediaChunks: [{ mimeType: 'audio/pcm;rate=16000', data: bytesToB64(new Uint8Array(pcm)) }] }\n"
    "            }));\n"
    "          }\n"
    "        }, 20);\n"
    "      } else if (msg.serverContent) {\n"
    "        const sc = msg.serverContent;\n"
    "        if (sc.interrupted) { gotInterrupted = true; spk.callSync('flush'); }\n"
    "        if (sc.modelTurn && Array.isArray(sc.modelTurn.parts)) {\n"
    "          for (const part of sc.modelTurn.parts) {\n"
    "            if (part.inlineData && part.inlineData.data) {\n"
    "              const bytes = b64ToBytes(part.inlineData.data);\n"
    "              spk.callSync('write', { pcm: bytes });\n"
    "              if (bytes.byteLength > 0) gotAudio = true;\n"
    "            }\n"
    "            if (part.text === 'Gemini Live OK') gotText = true;\n"
    "          }\n"
    "        }\n"
    "        if (sc.turnComplete) {\n"
    "          clearInterval(timer);\n"
    "          ws.close();\n"
    "          mic.callSync('stop'); spk.callSync('close');\n"
    "          if (!gotInterrupted || !gotText || !gotAudio) reject(new Error('Gemini Live incomplete'));\n"
    "          else { console.log('GEMINI_LIVE_WS_OK=true'); resolve(); }\n"
    "        }\n"
    "      }\n"
    "    };\n"
    "  });\n"
    "}\n";

static const char *PROTOCOLS_JS_PART3 =
    "function startLocalAnswererLoop(httpPort) {\n"
    "  let busy = false;\n"
    "  globalThis._answerPeers = [];\n"
    "  return setInterval(async () => {\n"
    "    if (busy) return;\n"
    "    busy = true;\n"
    "    try {\n"
    "      const r = await fetch('http://127.0.0.1:' + httpPort + '/_answerer/next-offer');\n"
    "      if (r.status === 200) {\n"
    "        const job = await r.json();\n"
    "        const pcS = new RTCPeerConnection({});\n"
    "        globalThis._answerPeers.push(pcS);\n"
    "        pcS.ondatachannel = (ev) => {\n"
    "          const dc = ev.channel;\n"
    "          dc.onmessage = (m) => {\n"
    "            const req = JSON.parse(m.data);\n"
    "            dc.send(JSON.stringify({ type: 'session.created', provider: job.provider, echo: req.type }));\n"
    "          };\n"
    "        };\n"
    "        await pcS.setRemoteDescription({ type: 'offer', sdp: job.sdp });\n"
    "        const ans = await pcS.createAnswer();\n"
    "        await pcS.setLocalDescription(ans);\n"
    "        await waitGatherComplete(pcS);\n"
    "        await fetch('http://127.0.0.1:' + httpPort + '/_answerer/answer', {\n"
    "          method: 'POST',\n"
    "          headers: { 'Content-Type': 'application/sdp' },\n"
    "          body: pcS.localDescription.sdp\n"
    "        });\n"
    "      }\n"
    "    } catch (_) {}\n"
    "    busy = false;\n"
    "  }, 15);\n"
    "}\n"
    "async function testWebRtcCall(httpPort, mode) {\n"
    "  let url = '', auth = '';\n"
    "  if (mode === 'openai') {\n"
    "    const secResp = await fetch('http://127.0.0.1:' + httpPort + '/v1/realtime/client_secrets', {\n"
    "      method: 'POST',\n"
    "      headers: { Authorization: 'Bearer sk-openai-local-test', 'Content-Type': 'application/json' },\n"
    "      body: JSON.stringify({ session: { type: 'realtime', model: 'gpt-realtime' } })\n"
    "    });\n"
    "    const sec = await secResp.json();\n"
    "    url = 'http://127.0.0.1:' + httpPort + '/v1/realtime/calls?model=gpt-realtime';\n"
    "    auth = 'Bearer ' + sec.value;\n"
    "  } else {\n"
    "    url = 'http://127.0.0.1:' + httpPort + '/api/v1/webrtc/realtime?model=qwen-omni-turbo-realtime';\n"
    "    auth = 'Bearer sk-bailian-local-test';\n"
    "  }\n"
    "  const pc = new RTCPeerConnection({});\n"
    "  const dc = pc.createDataChannel('oai-events');\n"
    "  pc.addTransceiver('audio', { direction: 'sendrecv' });\n"
    "  const gotReply = new Promise((res, rej) => {\n"
    "    dc.onopen = () => dc.send(JSON.stringify({ type: 'session.update' }));\n"
    "    dc.onmessage = (ev) => {\n"
    "      const msg = JSON.parse(ev.data);\n"
    "      if (msg.type === 'session.created' && msg.provider === mode) res();\n"
    "      else rej(new Error('unexpected dc msg: ' + ev.data));\n"
    "    };\n"
    "  });\n"
    "  const offer = await pc.createOffer();\n"
    "  await pc.setLocalDescription(offer);\n"
    "  await waitGatherComplete(pc);\n"
    "  const sdpResp = await fetch(url, {\n"
    "    method: 'POST',\n"
    "    headers: { Authorization: auth, 'Content-Type': 'application/sdp' },\n"
    "    body: pc.localDescription.sdp\n"
    "  });\n"
    "  if (!sdpResp.ok) throw new Error(mode + ' SDP POST failed: ' + sdpResp.status);\n"
    "  const answerSdp = await sdpResp.text();\n"
    "  await pc.setRemoteDescription({ type: 'answer', sdp: answerSdp });\n"
    "  await gotReply;\n"
    "  pc.close();\n"
    "  console.log((mode === 'openai' ? 'OPENAI_WEBRTC_OK' : 'BAILIAN_WEBRTC_OK') + '=true');\n"
    "}\n";

int main(int argc, char **argv)
{
    if (argc < 4) {
        fprintf(stderr, "usage: %s <app_dir> <ws_port> <http_port>\n", argv[0]);
        return 2;
    }
    const char *app_dir = argv[1];
    int ws_port = atoi(argv[2]);
    int http_port = atoi(argv[3]);

    AsterConfig cfg;
    aster_config_init(&cfg);
    cfg.platform = aster_posix_platform();
    cfg.policy.emb = true;
    cfg.policy.network = true;

    Aster *aster = NULL;
    CHECK(aster_create(&cfg, &aster) == ASTER_OK);

#if EMB_ENABLE
    AsterEmbLimits emb_lim;
    aster_emb_limits_init(&emb_lim);
    CHECK(aster_emb_configure(aster, &emb_lim) == ASTER_OK);
#endif

    AsterNetLimits nlim;
    aster_net_limits_init(&nlim);
    AsterPosixNetOptions nopt;
    memset(&nopt, 0, sizeof(nopt));
    nopt.proxy_bypass_loopback = true;
    CHECK(aster_posix_network_install(aster, &nlim, &nopt) == ASTER_OK);
    CHECK(aster_posix_udp_install(aster) == ASTER_OK);

    SynthAudioIn ain_ctx = {0};
    AsterMediaAudioIn ain = {
        .struct_size = sizeof(ain), .abi_version = ASTER_MEDIA_ABI_VERSION,
        .name = "test-synth-mic", .context = &ain_ctx,
        .caps = ASTER_AUDIO_IN_CAP_RING_CAPTURE,
        .supported_formats = ASTER_AUDIO_FMT_PCM_S16LE,
        .preferred_rate_hz = 16000u, .preferred_channels = 1u,
        .open_track = ai_open, .start = ai_start, .stop = ai_stop, .close_track = ai_close
    };
    CHECK(aster_media_register_audio_in(aster, &ain) == ASTER_OK);

    CaptureAudioOut aout_ctx = {0};
    AsterMediaAudioOut aout = {
        .struct_size = sizeof(aout), .abi_version = ASTER_MEDIA_ABI_VERSION,
        .name = "test-capture-spk", .context = &aout_ctx,
        .caps = ASTER_AUDIO_OUT_CAP_PUSH,
        .supported_formats = ASTER_AUDIO_FMT_PCM_S16LE,
        .preferred_rate_hz = 24000u, .preferred_channels = 1u,
        .open_track = ao_open, .close_track = ao_close, .write_frames = ao_write,
        .start = ao_start, .stop = ao_stop
    };
    CHECK(aster_media_register_audio_out(aster, &aout) == ASTER_OK);

    CHECK(aster_mount(aster, app_dir) == ASTER_OK);
    AsterDocument *doc = NULL;
    CHECK(aster_document_create(aster, &doc) == ASTER_OK);

    LogCapture logs;
    memset(&logs, 0, sizeof(logs));
    AsterScriptConfig scfg = { .log = on_log, .context = &logs, .stack_limit = 256 * 1024 };
    AsterScript *script = NULL;
    CHECK(aster_script_create(doc, &scfg, &script) == ASTER_OK);

    CHECK(aster_script_evaluate(script, PROTOCOLS_JS_PART1, strlen(PROTOCOLS_JS_PART1), "p1.js", false) == ASTER_OK);
    CHECK(aster_script_evaluate(script, PROTOCOLS_JS_PART2, strlen(PROTOCOLS_JS_PART2), "p2.js", false) == ASTER_OK);
    CHECK(aster_script_evaluate(script, PROTOCOLS_JS_PART3, strlen(PROTOCOLS_JS_PART3), "p3.js", false) == ASTER_OK);

    char runner[512];
    int rn = snprintf(runner, sizeof(runner),
                      "(async () => {\n"
                      "  await testBailianWsVad(%d);\n"
                      "  await testGeminiLiveWs(%d);\n"
                      "  const ansTimer = startLocalAnswererLoop(%d);\n"
                      "  await testWebRtcCall(%d, 'openai');\n"
                      "  await testWebRtcCall(%d, 'bailian');\n"
                      "  clearInterval(ansTimer);\n"
                      "  for (const p of globalThis._answerPeers) p.close();\n"
                      "  console.log('ALL_PROTOCOLS_OK=true');\n"
                      "})().catch(e => console.error('PROTO_FAIL: ' + (e && e.stack ? e.stack : e)));\n",
                      ws_port, ws_port, http_port, http_port, http_port);
    CHECK(rn > 0);
    CHECK(aster_script_evaluate(script, runner, (size_t)rn, "run.js", false) == ASTER_OK);

    int16_t sine_frame[320];
    for (int i = 0; i < 320; ++i) {
        double t = (double)i / 16000.0;
        sine_frame[i] = (int16_t)(12000.0 * sin(2.0 * 3.141592653589793 * 440.0 * t));
    }

    uint64_t deadline = aster_now_ns(aster) + UINT64_C(15000000000);
    while (aster_now_ns(aster) < deadline) {
        if (ain_ctx.started && ain_ctx.ring) {
            (void)aster_ring_write(ain_ctx.ring, sine_frame, 320u);
        }
        uint64_t next_delay = UINT64_MAX;
        CHECK(aster_pump(aster, 64u, &next_delay) == ASTER_OK);
        if (logs.had_error || has_log_prefix(&logs, "ALL_PROTOCOLS_OK=true")) break;
        usleep(5000);
    }

    CHECK(!logs.had_error);
    CHECK(has_log_prefix(&logs, "BAILIAN_WS_VAD_OK=true"));
    CHECK(has_log_prefix(&logs, "GEMINI_LIVE_WS_OK=true"));
    CHECK(has_log_prefix(&logs, "OPENAI_WEBRTC_OK=true"));
    CHECK(has_log_prefix(&logs, "BAILIAN_WEBRTC_OK=true"));
    CHECK(has_log_prefix(&logs, "ALL_PROTOCOLS_OK=true"));
    CHECK(aout_ctx.frames_written >= 1920u);
    CHECK(aout_ctx.abs_energy_sum > 100000);
    CHECK(aout_ctx.flush_count >= 2u); /* Both Bailian speech_started AND Gemini interrupted triggered barge-in flush! */

    printf("PASS realtime_protocols_e2e_test: spk_frames=%llu energy=%lld barge_in_flushes=%u\n",
           (unsigned long long)aout_ctx.frames_written,
           (long long)aout_ctx.abs_energy_sum,
           (unsigned)aout_ctx.flush_count);

    aster_destroy(aster);
    return 0;
}
