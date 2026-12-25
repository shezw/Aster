/*
 * Aster | A S T E R
 * Built-In Portable C11 WebRTC Real-UDP End-to-End Test | 2026-12-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 *
 * Verifies Aster's built-in portable WebRTC stack with ZERO protocol mocks:
 *   - Two independent RTCPeerConnection instances communicating over REAL POSIX UDP sockets
 *   - Built-in engine auto-fallback when aster_posix_udp_install() is configured
 *   - Non-trickle SDP gathering (Bailian Qwen-Audio-Realtime WebRTC pattern: wait iceGatheringState === "complete")
 *   - Real STUN/ICE connectivity checks (HMAC-SHA1 MESSAGE-INTEGRITY + CRC-32 FINGERPRINT)
 *   - Real MbedTLS 4.1.2 DTLS 1.2 client/server handshake + SHA-256 certificate fingerprint check
 *   - Real DTLS-SRTP keying material export ("EXTRACTOR-dtls_srtp") + RFC 3711 AES_CM_128_HMAC_SHA1_80
 *   - Real Xiph Opus audio encode -> SRTP -> UDP -> SRTP -> Opus decode -> AudioOut PCM verification
 *   - Real RFC 4960 SCTP-over-DTLS + RFC 8832 DCEP "oai-events" DataChannel (large fragmented JSON + binary)
 */
#include "aster/rtc.h"
#include "aster/media.h"
#include "aster/net.h"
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
static AsterStatus ai_start(void *ctx, AsterMediaAudioTrack *t)
{
    (void)t;
    ((SynthAudioIn *)ctx)->started = true;
    return ASTER_OK;
}
static AsterStatus ai_stop(void *ctx, AsterMediaAudioTrack *t)
{
    (void)t;
    ((SynthAudioIn *)ctx)->started = false;
    return ASTER_OK;
}
static void ai_close(void *ctx, AsterMediaAudioTrack *t)
{
    SynthAudioIn *s = (SynthAudioIn *)ctx;
    if (t && s->ring == t->ring) s->ring = NULL;
    free(t);
}

typedef struct {
    char   lines[64][256];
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
    if (lc->count < 64u) {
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

static const char *TEST_JS =
    "globalThis._done = false;\n"
    "globalThis._err = '';\n"
    "function waitGatherComplete(pc) {\n"
    "  if (pc.iceGatheringState === 'complete') return Promise.resolve();\n"
    "  return new Promise(res => {\n"
    "    pc.addEventListener('icegatheringstatechange', () => {\n"
    "      if (pc.iceGatheringState === 'complete') res();\n"
    "    });\n"
    "  });\n"
    "}\n"
    "(async () => {\n"
    "  const rtcInfo = aster.emb.custom('media.rtc').callSync('info');\n"
    "  console.log('ENGINE=' + rtcInfo.engine);\n"
    "  const pcA = new RTCPeerConnection({});\n"
    "  const pcB = new RTCPeerConnection({});\n"
    "  globalThis._pcA = pcA; globalThis._pcB = pcB;\n"
    "  const dcA = pcA.createDataChannel('oai-events', { ordered: true });\n"
    "  pcA.addTransceiver('audio', { direction: 'sendrecv' });\n"
    "  let gotRemoteTrackB = false;\n"
    "  pcB.ontrack = (ev) => { if (ev.track && ev.track.kind === 'audio') gotRemoteTrackB = true; };\n"
    "  let dcB = null;\n"
    "  const gotTextOnB = new Promise(res => {\n"
    "    pcB.ondatachannel = (ev) => {\n"
    "      dcB = ev.channel;\n"
    "      console.log('REMOTE_DC=' + dcB.label);\n"
    "      let gotLarge = false, gotBin = false;\n"
    "      dcB.onmessage = (m) => {\n"
    "        if (typeof m.data === 'string') {\n"
    "          const j = JSON.parse(m.data);\n"
    "          if (j.type === 'session.update' && j.pad && j.pad.length === 2200) {\n"
    "            gotLarge = true;\n"
    "            console.log('B_GOT_LARGE_JSON=' + j.pad.length);\n"
    "            dcB.send(JSON.stringify({ type: 'session.created', ok: true }));\n"
    "          }\n"
    "        } else if (m.data instanceof ArrayBuffer) {\n"
    "          const u8 = new Uint8Array(m.data);\n"
    "          if (u8.length === 4 && u8[0] === 0xDE && u8[1] === 0xAD && u8[2] === 0xBE && u8[3] === 0xEF) {\n"
    "            gotBin = true;\n"
    "            console.log('B_GOT_BIN=' + u8.length);\n"
    "          }\n"
    "        }\n"
    "        if (gotLarge && gotBin) res();\n"
    "      };\n"
    "    };\n"
    "  });\n"
    "  const gotReplyOnA = new Promise(res => {\n"
    "    dcA.onmessage = (m) => {\n"
    "      const j = JSON.parse(m.data);\n"
    "      if (j.type === 'session.created' && j.ok) {\n"
    "        console.log('A_GOT_REPLY=session.created');\n"
    "        res();\n"
    "      }\n"
    "    };\n"
    "  });\n"
    "  dcA.onopen = () => {\n"
    "    console.log('DC_A_OPEN=true');\n"
    "    const big = JSON.stringify({ type: 'session.update', session: { modalities: ['audio','text'] }, pad: 'A'.repeat(2200) });\n"
    "    dcA.send(big);\n"
    "    dcA.send(new Uint8Array([0xDE, 0xAD, 0xBE, 0xEF]));\n"
    "  };\n"
    "  const offer = await pcA.createOffer();\n"
    "  await pcA.setLocalDescription(offer);\n"
    "  await waitGatherComplete(pcA);\n"
    "  const fullOfferSdp = pcA.localDescription.sdp;\n"
    "  if (!fullOfferSdp.includes('a=candidate:') || !fullOfferSdp.includes('a=fingerprint:sha-256 ')) {\n"
    "    throw new Error('Non-trickle offer SDP missing candidate or fingerprint');\n"
    "  }\n"
    "  console.log('OFFER_NON_TRICKLE_OK=true');\n"
    "  await pcB.setRemoteDescription({ type: 'offer', sdp: fullOfferSdp });\n"
    "  const answer = await pcB.createAnswer();\n"
    "  await pcB.setLocalDescription(answer);\n"
    "  await waitGatherComplete(pcB);\n"
    "  await pcA.setRemoteDescription({ type: 'answer', sdp: pcB.localDescription.sdp });\n"
    "  await Promise.all([gotTextOnB, gotReplyOnA]);\n"
    "  const statsA = await pcA.getStats();\n"
    "  const tr = statsA.get('transport-0');\n"
    "  console.log('STATS_DTLS=' + (tr ? tr.dtlsState : 'none') + ',PKTS=' + (tr ? tr.packetsSent : 0));\n"
    "  console.log('REMOTE_TRACK_B=' + gotRemoteTrackB);\n"
    "  globalThis._done = true;\n"
    "  console.log('ALL_OK=true');\n"
    "})().catch(e => {\n"
    "  globalThis._err = String(e && e.stack ? e.stack : e);\n"
    "  console.error('TEST_FAIL: ' + globalThis._err);\n"
    "});\n";

int main(int argc, char **argv)
{
    const char *app_dir = (argc > 1) ? argv[1] : ".";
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

    /* Install REAL POSIX UDP transport (NO external AsterRtcEngine registered!). */
    CHECK(aster_posix_udp_install(aster) == ASTER_OK);

    /* Register synth mic (AudioIn) and capture speaker (AudioOut) to prove real Opus+SRTP audio! */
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
        .preferred_rate_hz = 16000u, .preferred_channels = 1u,
        .open_track = ao_open, .close_track = ao_close, .write_frames = ao_write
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

    /* Verify built-in engine auto-resolves */
    const AsterRtcEngine *eng = aster_rtc_get_engine(aster);
    CHECK(eng != NULL);
    CHECK(strcmp(eng->name, "aster-builtin-rtc") == 0);

    CHECK(aster_script_evaluate(script, TEST_JS, strlen(TEST_JS), "rtc_builtin_udp_e2e.js", false) == ASTER_OK);

    /* Feed real 440Hz sine wave into AudioIn while pumping both peers over real UDP */
    int16_t sine_frame[320]; /* 20 ms @ 16 kHz */
    for (int i = 0; i < 320; ++i) {
        double t = (double)i / 16000.0;
        sine_frame[i] = (int16_t)(12000.0 * sin(2.0 * 3.141592653589793 * 440.0 * t));
    }

    uint64_t deadline = aster_now_ns(aster) + UINT64_C(5000000000); /* 5s max */
    bool done_logged = false;
    int extra_audio_ticks = 0;
    while (aster_now_ns(aster) < deadline) {
        if (ain_ctx.started && ain_ctx.ring) {
            (void)aster_ring_write(ain_ctx.ring, sine_frame, 320u);
        }
        uint64_t next_delay = UINT64_MAX;
        CHECK(aster_pump(aster, 64u, &next_delay) == ASTER_OK);
        if (logs.had_error) break;
        if (!done_logged && has_log_prefix(&logs, "ALL_OK=true")) {
            done_logged = true;
        }
        if (done_logged && aout_ctx.frames_written >= 640u && ++extra_audio_ticks >= 5) {
            break;
        }
        usleep(5000); /* 5 ms real wall-clock tick for UDP/DTLS/Opus */
    }

    CHECK(!logs.had_error);
    CHECK(has_log_prefix(&logs, "ENGINE=aster-builtin-rtc"));
    CHECK(has_log_prefix(&logs, "OFFER_NON_TRICKLE_OK=true"));
    CHECK(has_log_prefix(&logs, "REMOTE_DC=oai-events"));
    CHECK(has_log_prefix(&logs, "DC_A_OPEN=true"));
    CHECK(has_log_prefix(&logs, "B_GOT_LARGE_JSON=2200"));
    CHECK(has_log_prefix(&logs, "B_GOT_BIN=4"));
    CHECK(has_log_prefix(&logs, "A_GOT_REPLY=session.created"));
    CHECK(has_log_prefix(&logs, "STATS_DTLS=connected,"));
    CHECK(has_log_prefix(&logs, "REMOTE_TRACK_B=true"));
    CHECK(has_log_prefix(&logs, "ALL_OK=true"));
    CHECK(aout_ctx.frames_written >= 640u);
    CHECK(aout_ctx.abs_energy_sum > 100000);

    printf("PASS rtc_builtin_udp_e2e: decoded_frames=%llu audio_energy=%lld\n",
           (unsigned long long)aout_ctx.frames_written,
           (long long)aout_ctx.abs_energy_sum);

    aster_destroy(aster);
    return 0;
}
