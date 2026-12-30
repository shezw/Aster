/*
 * Aster | A S T E R
 * WebRTC 1.0 Web SDK Ecosystem Acceptance Suite (ASTER_RTC_ENABLE=1) | 2026-12-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 *
 * Simulates a real-world third-party Web RTC / Digital Human / AI Voice SDK
 * (Alibaba Cloud AICall / ARTC / Digital Human / LiveKit pattern) end-to-end
 * against an in-process full-duplex loopback AsterRtcEngine C provider:
 *   1. Capability & device probing (RTCRtpSender/Receiver.getCapabilities, enumerateDevices, getUserMedia)
 *   2. Web Audio AnalyserNode + createMediaStreamSource for voice waveform UI
 *   3. Full SDP Offer/Answer + ICE candidate trickle + 4 WebRTC state machines
 *   4. Bidirectional RTCDataChannel (UTF-8 JSON ASR/TTS/barge-in + binary Uint8Array/ArrayBuffer visemes)
 *   5. Remote ontrack (audio + video grouped into one MediaStream) -> <video>.srcObject
 *      with real framebuffer pixel verification + AudioOut PCM delivery
 *   6. Mid-call replaceTrack, addTransceiver(recvonly), restartIce, getStats() Map, EMB media.rtc info
 */
#include "aster/rtc.h"
#include "aster/media.h"
#if EMB_ENABLE
#include "aster/emb.h"
#endif
#include "aster/view.h"
#include "aster/script.h"
#include "posix.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        exit(1); \
    } \
} while (0)

struct AsterMediaAudioTrack { uint32_t rate; uint8_t ch; };

typedef struct {
    uint32_t frames_written;
    int16_t  last_sample;
} MockAudioOut;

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
static AsterStatus ao_write(void *ctx, AsterMediaAudioTrack *t, const void *data, uint32_t frames, uint32_t *out_written)
{
    (void)t;
    MockAudioOut *m = (MockAudioOut *)ctx;
    if (frames > 0u) m->last_sample = ((const int16_t *)data)[0];
    m->frames_written += frames;
    if (out_written) *out_written = frames;
    return ASTER_OK;
}

typedef struct { unsigned inits; } MockAudioIn;
static AsterStatus ai_init(void *ctx, AsterMediaEventSink sink) { (void)sink; ++((MockAudioIn *)ctx)->inits; return ASTER_OK; }

typedef struct { unsigned opens; } MockCam;
static size_t cam_list(void *ctx, AsterMediaCameraInfo *out, size_t cap)
{
    (void)ctx;
    if (!out || !cap) return 0u;
    out[0] = (AsterMediaCameraInfo){
        .device_id = "cam-front-0", .label = "Aster Front UVC",
        .default_width = 640u, .default_height = 480u, .default_fps = 30u, .is_front_facing = true
    };
    return 1u;
}

/* =========================================================================
 * Full-Duplex Loopback AsterRtcEngine Provider (connects Peer 0 <-> Peer 1)
 * ========================================================================= */

typedef struct LoopbackEngine LoopbackEngine;

struct AsterRtcDataChannel {
    LoopbackEngine *eng;
    AsterRtcPeer   *owner_peer;
    AsterRtcDataChannel *remote_dc;
    uint64_t        dc_id;
    char            label[64];
    char            protocol[64];
    bool            ordered;
    bool            open;
    bool            closed;
};

struct AsterRtcPeer {
    LoopbackEngine *eng;
    uint64_t        peer_id;
    AsterRtcPeer   *remote;
    unsigned        mid_seq;
    bool            has_local_desc;
    bool            has_remote_desc;
    bool            connected;
    bool            closed;
    unsigned        ice_restarts;
    unsigned        replaced_tracks;
    AsterRtcDataChannel *pending_dc;
};

struct LoopbackEngine {
    Aster            *owner;
    AsterRtcEventSink sink;
    AsterRtcPeer     *peers[4];
    size_t            peer_count;
    unsigned          ice_candidates_added;
    unsigned          dc_messages_routed;
};

static AsterStatus lb_init(void *ctx, AsterRtcEventSink sink)
{
    ((LoopbackEngine *)ctx)->sink = sink;
    return ASTER_OK;
}

static size_t lb_get_capabilities(void *ctx, const char *kind, bool is_sender,
                                  AsterRtcCodecCapability *out, size_t cap)
{
    (void)ctx; (void)is_sender;
    if (!kind || !out || !cap) return 0u;
    if (strcmp(kind, "video") == 0) {
        size_t n = 0u;
        if (n < cap) out[n++] = (AsterRtcCodecCapability){
            .mime_type = "video/H264", .clock_rate = 90000u, .channels = 0u,
            .sdp_fmtp_line = "level-asymmetry-allowed=1;packetization-mode=1;profile-level-id=42e01f"
        };
        if (n < cap) out[n++] = (AsterRtcCodecCapability){
            .mime_type = "video/VP8", .clock_rate = 90000u, .channels = 0u, .sdp_fmtp_line = ""
        };
        return n;
    }
    if (strcmp(kind, "audio") == 0) {
        out[0] = (AsterRtcCodecCapability){
            .mime_type = "audio/opus", .clock_rate = 48000u, .channels = 2u,
            .sdp_fmtp_line = "minptime=10;useinbandfec=1"
        };
        return 1u;
    }
    return 0u;
}

static AsterStatus lb_peer_create(void *ctx, uint64_t peer_id,
                                  const AsterRtcPeerConfig *config,
                                  AsterRtcPeer **out_peer)
{
    (void)config;
    LoopbackEngine *e = (LoopbackEngine *)ctx;
    if (e->peer_count >= 4u) return ASTER_LIMIT;
    AsterRtcPeer *p = (AsterRtcPeer *)calloc(1u, sizeof(*p));
    if (!p) return ASTER_NOMEM;
    p->eng = e;
    p->peer_id = peer_id;
    e->peers[e->peer_count++] = p;
    /* Automatically pair peer[0] <-> peer[1] for in-process loopback. */
    if (e->peer_count == 2u) {
        e->peers[0]->remote = e->peers[1];
        e->peers[1]->remote = e->peers[0];
    }
    *out_peer = p;
    return ASTER_OK;
}

static void lb_peer_close(void *ctx, AsterRtcPeer *p)
{
    (void)ctx;
    if (!p) return;
    p->closed = true;
    p->connected = false;
}

static void lb_peer_destroy(void *ctx, AsterRtcPeer *p)
{
    LoopbackEngine *e = (LoopbackEngine *)ctx;
    if (!p) return;
    for (size_t i = 0; i < e->peer_count; ++i) {
        if (e->peers[i] == p) e->peers[i] = NULL;
    }
    free(p);
}

static void emit_state(LoopbackEngine *e, uint64_t pid, AsterRtcEventKind kind, int32_t state)
{
    AsterRtcEvent ev;
    memset(&ev, 0, sizeof(ev));
    ev.kind = kind;
    ev.peer_id = pid;
    ev.state = state;
    e->sink.emit(e->sink.context, &ev);
}

static void maybe_complete_loopback_connection(AsterRtcPeer *p)
{
    LoopbackEngine *e = p->eng;
    AsterRtcPeer *r = p->remote;
    if (!r || p->connected || !p->has_local_desc || !p->has_remote_desc ||
        !r->has_local_desc || !r->has_remote_desc) {
        return;
    }
    p->connected = true;
    r->connected = true;

    /* Transition both peers to connected + stable */
    AsterRtcPeer *both[2] = { p, r };
    for (int i = 0; i < 2; ++i) {
        emit_state(e, both[i]->peer_id, ASTER_RTC_EVT_SIGNALING_STATE, ASTER_RTC_SIG_STABLE);
        emit_state(e, both[i]->peer_id, ASTER_RTC_EVT_ICE_CONNECTION_STATE, ASTER_RTC_ICE_CHECKING);
        emit_state(e, both[i]->peer_id, ASTER_RTC_EVT_CONNECTION_STATE, ASTER_RTC_CONN_CONNECTING);
        emit_state(e, both[i]->peer_id, ASTER_RTC_EVT_ICE_CONNECTION_STATE, ASTER_RTC_ICE_CONNECTED);
        emit_state(e, both[i]->peer_id, ASTER_RTC_EVT_CONNECTION_STATE, ASTER_RTC_CONN_CONNECTED);
    }

    /* Wire any pending DataChannel to remote peer */
    for (int i = 0; i < 2; ++i) {
        AsterRtcPeer *a = both[i];
        AsterRtcPeer *b = both[1 - i];
        if (a->pending_dc && !a->pending_dc->remote_dc) {
            AsterRtcDataChannel *local_dc = a->pending_dc;
            AsterRtcDataChannel *remote_dc = (AsterRtcDataChannel *)calloc(1u, sizeof(*remote_dc));
            if (remote_dc) {
                remote_dc->eng = e;
                remote_dc->owner_peer = b;
                remote_dc->remote_dc = local_dc;
                remote_dc->dc_id = local_dc->dc_id + 10000u;
                snprintf(remote_dc->label, sizeof(remote_dc->label), "%s", local_dc->label);
                snprintf(remote_dc->protocol, sizeof(remote_dc->protocol), "%s", local_dc->protocol);
                remote_dc->ordered = local_dc->ordered;
                remote_dc->open = true;
                local_dc->remote_dc = remote_dc;
                local_dc->open = true;

                AsterRtcEvent rdc_ev;
                memset(&rdc_ev, 0, sizeof(rdc_ev));
                rdc_ev.kind = ASTER_RTC_EVT_DATA_CHANNEL;
                rdc_ev.peer_id = b->peer_id;
                rdc_ev.dc_id = remote_dc->dc_id;
                rdc_ev.state = 1;
                rdc_ev.flag = remote_dc->ordered;
                rdc_ev.str1 = remote_dc->label;
                rdc_ev.str2 = remote_dc->protocol;
                rdc_ev.dc_handle = remote_dc;
                e->sink.emit(e->sink.context, &rdc_ev);

                AsterRtcEvent open_ev;
                memset(&open_ev, 0, sizeof(open_ev));
                open_ev.kind = ASTER_RTC_EVT_DC_OPEN;
                open_ev.peer_id = a->peer_id;
                open_ev.dc_id = local_dc->dc_id;
                e->sink.emit(e->sink.context, &open_ev);
            }
        }
    }

    /* Register remote Digital Human stream on Aster Core and emit ontrack (video + audio) on peer[0]! */
    AsterMediaLiveStreamDesc dh_desc;
    memset(&dh_desc, 0, sizeof(dh_desc));
    dh_desc.stream_id = "rtc-dh-stream";
    dh_desc.label = "Remote Digital Human RTC";
    dh_desc.flags = ASTER_LIVE_STREAM_VIDEO | ASTER_LIVE_STREAM_AUDIO |
                    ASTER_LIVE_STREAM_REMOTE | ASTER_LIVE_STREAM_SNAPSHOT;
    dh_desc.width = 320u;
    dh_desc.height = 180u;
    dh_desc.audio_rate_hz = 48000u;
    dh_desc.audio_channels = 1u;
    CHECK(aster_media_live_stream_register(e->owner, &dh_desc) == ASTER_OK);

    AsterRtcPeer *client_peer = e->peers[0];
    if (client_peer) {
        AsterRtcEvent vt;
        memset(&vt, 0, sizeof(vt));
        vt.kind = ASTER_RTC_EVT_TRACK;
        vt.peer_id = client_peer->peer_id;
        vt.str1 = "rtc-dh-video-0";
        vt.str2 = "rtc-dh-stream";
        vt.str3 = "video";
        vt.str4 = "2";
        e->sink.emit(e->sink.context, &vt);

        AsterRtcEvent at;
        memset(&at, 0, sizeof(at));
        at.kind = ASTER_RTC_EVT_TRACK;
        at.peer_id = client_peer->peer_id;
        at.str1 = "rtc-dh-audio-0";
        at.str2 = "rtc-dh-stream";
        at.str3 = "audio";
        at.str4 = "3";
        e->sink.emit(e->sink.context, &at);
    }
}

static AsterStatus lb_create_offer(void *ctx, AsterRtcPeer *p, uint64_t req_id, bool ice_restart)
{
    LoopbackEngine *e = (LoopbackEngine *)ctx;
    if (ice_restart) ++p->ice_restarts;
    const char *sdp =
        "v=0\r\n"
        "o=- 4611731400430051336 2 IN IP4 127.0.0.1\r\n"
        "s=AsterRTC\r\n"
        "t=0 0\r\n"
        "m=audio 9 UDP/TLS/RTP/SAVPF 111\r\n"
        "a=rtpmap:111 opus/48000/2\r\n"
        "m=video 9 UDP/TLS/RTP/SAVPF 96 97\r\n"
        "a=rtpmap:96 H264/90000\r\n"
        "a=rtpmap:97 VP8/90000\r\n"
        "m=application 9 UDP/DTLS/SCTP webrtc-datachannel\r\n";
    AsterRtcEvent ev;
    memset(&ev, 0, sizeof(ev));
    ev.kind = ASTER_RTC_EVT_ASYNC_RESULT;
    ev.peer_id = p->peer_id;
    ev.req_id = req_id;
    ev.status = ASTER_OK;
    ev.state = ASTER_RTC_SDP_OFFER;
    ev.str1 = sdp;
    ev.str1_len = strlen(sdp);
    e->sink.emit(e->sink.context, &ev);
    return ASTER_OK;
}

static AsterStatus lb_create_answer(void *ctx, AsterRtcPeer *p, uint64_t req_id)
{
    LoopbackEngine *e = (LoopbackEngine *)ctx;
    const char *sdp =
        "v=0\r\n"
        "o=- 9911731400430051336 2 IN IP4 127.0.0.1\r\n"
        "s=AsterDigitalHuman\r\n"
        "t=0 0\r\n"
        "m=audio 9 UDP/TLS/RTP/SAVPF 111\r\n"
        "a=rtpmap:111 opus/48000/2\r\n"
        "m=video 9 UDP/TLS/RTP/SAVPF 96\r\n"
        "a=rtpmap:96 H264/90000\r\n"
        "m=application 9 UDP/DTLS/SCTP webrtc-datachannel\r\n";
    AsterRtcEvent ev;
    memset(&ev, 0, sizeof(ev));
    ev.kind = ASTER_RTC_EVT_ASYNC_RESULT;
    ev.peer_id = p->peer_id;
    ev.req_id = req_id;
    ev.status = ASTER_OK;
    ev.state = ASTER_RTC_SDP_ANSWER;
    ev.str1 = sdp;
    ev.str1_len = strlen(sdp);
    e->sink.emit(e->sink.context, &ev);
    return ASTER_OK;
}

static AsterStatus lb_set_local(void *ctx, AsterRtcPeer *p, uint64_t req_id, const AsterRtcSdp *desc)
{
    LoopbackEngine *e = (LoopbackEngine *)ctx;
    p->has_local_desc = true;
    emit_state(e, p->peer_id, ASTER_RTC_EVT_SIGNALING_STATE,
               desc->type == ASTER_RTC_SDP_OFFER ? ASTER_RTC_SIG_HAVE_LOCAL_OFFER : ASTER_RTC_SIG_STABLE);
    emit_state(e, p->peer_id, ASTER_RTC_EVT_ICE_GATHERING_STATE, ASTER_RTC_ICE_GATHER_GATHERING);

    AsterRtcEvent res;
    memset(&res, 0, sizeof(res));
    res.kind = ASTER_RTC_EVT_ASYNC_RESULT;
    res.peer_id = p->peer_id;
    res.req_id = req_id;
    res.status = ASTER_OK;
    e->sink.emit(e->sink.context, &res);

    /* Emit a realistic local ICE candidate + end-of-candidates */
    AsterRtcEvent cand;
    memset(&cand, 0, sizeof(cand));
    cand.kind = ASTER_RTC_EVT_ICE_CANDIDATE;
    cand.peer_id = p->peer_id;
    cand.state = 0;
    cand.str1 = "candidate:1 1 UDP 2122252543 127.0.0.1 54321 typ host";
    cand.str2 = "0";
    cand.str3 = "ufrag1";
    e->sink.emit(e->sink.context, &cand);

    AsterRtcEvent eoc;
    memset(&eoc, 0, sizeof(eoc));
    eoc.kind = ASTER_RTC_EVT_ICE_CANDIDATE;
    eoc.peer_id = p->peer_id;
    e->sink.emit(e->sink.context, &eoc);

    emit_state(e, p->peer_id, ASTER_RTC_EVT_ICE_GATHERING_STATE, ASTER_RTC_ICE_GATHER_COMPLETE);
    maybe_complete_loopback_connection(p);
    return ASTER_OK;
}

static AsterStatus lb_set_remote(void *ctx, AsterRtcPeer *p, uint64_t req_id, const AsterRtcSdp *desc)
{
    LoopbackEngine *e = (LoopbackEngine *)ctx;
    p->has_remote_desc = true;
    emit_state(e, p->peer_id, ASTER_RTC_EVT_SIGNALING_STATE,
               desc->type == ASTER_RTC_SDP_OFFER ? ASTER_RTC_SIG_HAVE_REMOTE_OFFER : ASTER_RTC_SIG_STABLE);

    AsterRtcEvent res;
    memset(&res, 0, sizeof(res));
    res.kind = ASTER_RTC_EVT_ASYNC_RESULT;
    res.peer_id = p->peer_id;
    res.req_id = req_id;
    res.status = ASTER_OK;
    e->sink.emit(e->sink.context, &res);

    maybe_complete_loopback_connection(p);
    return ASTER_OK;
}

static AsterStatus lb_add_ice(void *ctx, AsterRtcPeer *p, uint64_t req_id, const AsterRtcIceCandidate *c)
{
    (void)c;
    LoopbackEngine *e = (LoopbackEngine *)ctx;
    ++e->ice_candidates_added;
    AsterRtcEvent res;
    memset(&res, 0, sizeof(res));
    res.kind = ASTER_RTC_EVT_ASYNC_RESULT;
    res.peer_id = p->peer_id;
    res.req_id = req_id;
    res.status = ASTER_OK;
    e->sink.emit(e->sink.context, &res);
    return ASTER_OK;
}

static AsterStatus lb_restart_ice(void *ctx, AsterRtcPeer *p)
{
    (void)ctx;
    ++p->ice_restarts;
    return ASTER_OK;
}

static AsterStatus lb_add_track(void *ctx, AsterRtcPeer *p, const char *tid, const char *sid,
                                const char *kind, char *out_mid, size_t cap)
{
    (void)ctx; (void)tid; (void)sid; (void)kind;
    if (out_mid && cap) snprintf(out_mid, cap, "%u", p->mid_seq++);
    return ASTER_OK;
}

static AsterStatus lb_replace_track(void *ctx, AsterRtcPeer *p, const char *old_id,
                                    const char *new_id, const char *new_sid)
{
    (void)ctx; (void)old_id; (void)new_id; (void)new_sid;
    ++p->replaced_tracks;
    return ASTER_OK;
}

static AsterStatus lb_add_transceiver(void *ctx, AsterRtcPeer *p, const char *kind,
                                      AsterRtcDirection dir, const char *tid, const char *sid,
                                      char *out_mid, size_t cap)
{
    (void)ctx; (void)kind; (void)dir; (void)tid; (void)sid;
    if (out_mid && cap) snprintf(out_mid, cap, "%u", p->mid_seq++);
    return ASTER_OK;
}

static AsterStatus lb_get_stats(void *ctx, AsterRtcPeer *p, uint64_t req_id, const char *track_id)
{
    (void)track_id;
    LoopbackEngine *e = (LoopbackEngine *)ctx;
    const char *json =
        "["
        "{\"id\":\"in-video-1\",\"type\":\"inbound-rtp\",\"timestamp\":1000.5,\"kind\":\"video\",\"framesDecoded\":42,\"bytesReceived\":128000},"
        "{\"id\":\"out-audio-1\",\"type\":\"outbound-rtp\",\"timestamp\":1000.5,\"kind\":\"audio\",\"bytesSent\":16384},"
        "{\"id\":\"pair-1\",\"type\":\"candidate-pair\",\"timestamp\":1000.5,\"state\":\"succeeded\",\"currentRoundTripTime\":0.018}"
        "]";
    AsterRtcEvent res;
    memset(&res, 0, sizeof(res));
    res.kind = ASTER_RTC_EVT_ASYNC_RESULT;
    res.peer_id = p->peer_id;
    res.req_id = req_id;
    res.status = ASTER_OK;
    res.str1 = json;
    res.str1_len = strlen(json);
    e->sink.emit(e->sink.context, &res);
    return ASTER_OK;
}

static AsterStatus lb_dc_create(void *ctx, AsterRtcPeer *p, uint64_t dc_id,
                                const AsterRtcDataChannelInit *init,
                                AsterRtcDataChannel **out_dc)
{
    LoopbackEngine *e = (LoopbackEngine *)ctx;
    AsterRtcDataChannel *dc = (AsterRtcDataChannel *)calloc(1u, sizeof(*dc));
    if (!dc) return ASTER_NOMEM;
    dc->eng = e;
    dc->owner_peer = p;
    dc->dc_id = dc_id;
    snprintf(dc->label, sizeof(dc->label), "%s", init->label ? init->label : "");
    snprintf(dc->protocol, sizeof(dc->protocol), "%s", init->protocol ? init->protocol : "");
    dc->ordered = init->ordered;
    p->pending_dc = dc;
    *out_dc = dc;
    return ASTER_OK;
}

static AsterStatus lb_dc_send(void *ctx, AsterRtcDataChannel *dc, bool binary,
                              const uint8_t *data, size_t len)
{
    LoopbackEngine *e = (LoopbackEngine *)ctx;
    if (!dc || !dc->remote_dc || dc->closed) return ASTER_CLOSED;
    ++e->dc_messages_routed;
    AsterRtcEvent ev;
    memset(&ev, 0, sizeof(ev));
    ev.kind = ASTER_RTC_EVT_DC_MESSAGE;
    ev.peer_id = dc->remote_dc->owner_peer->peer_id;
    ev.dc_id = dc->remote_dc->dc_id;
    ev.flag = binary;
    if (binary) {
        ev.bytes = data;
        ev.bytes_len = len;
    } else {
        ev.str1 = (const char *)data;
        ev.str1_len = len;
    }
    e->sink.emit(e->sink.context, &ev);
    return ASTER_OK;
}

static AsterStatus lb_dc_close(void *ctx, AsterRtcDataChannel *dc)
{
    (void)ctx;
    if (dc) dc->closed = true;
    return ASTER_OK;
}

static void lb_dc_destroy(void *ctx, AsterRtcDataChannel *dc)
{
    (void)ctx;
    if (!dc) return;
    if (dc->remote_dc) dc->remote_dc->remote_dc = NULL;
    free(dc);
}

static size_t lb_dc_buffered(void *ctx, AsterRtcDataChannel *dc)
{
    (void)ctx; (void)dc;
    return 0u;
}

static size_t g_js_errors = 0;
static void log_cb(void *ctx, bool is_err, const char *msg, size_t len)
{
    (void)ctx;
    if (is_err) {
        ++g_js_errors;
        fprintf(stderr, "[JS ERR] %.*s\n", (int)len, msg);
    }
}

static bool pixel_close_rgb(uint32_t px, uint8_t er, uint8_t eg, uint8_t eb, int tol)
{
    uint8_t a = (uint8_t)((px >> 24) & 0xFFu);
    uint8_t r = (uint8_t)((px >> 16) & 0xFFu);
    uint8_t g = (uint8_t)((px >> 8) & 0xFFu);
    uint8_t b = (uint8_t)(px & 0xFFu);
    int dr = (int)r - (int)er; if (dr < 0) dr = -dr;
    int dg = (int)g - (int)eg; if (dg < 0) dg = -dg;
    int db = (int)b - (int)eb; if (db < 0) db = -db;
    return a >= 250u && dr <= tol && dg <= tol && db <= tol;
}

int main(int argc, char **argv)
{
    CHECK(argc >= 2);
    CHECK(aster_rtc_compiled() == true);

    AsterConfig cfg;
    aster_config_init(&cfg);
    cfg.platform = aster_posix_platform();
    cfg.memory_limit = 32u * 1024u * 1024u;
    cfg.policy.emb = true;
    Aster *a = NULL;
    CHECK(aster_create(&cfg, &a) == ASTER_OK);
    CHECK(aster_mount(a, argv[1]) == ASTER_OK);

    /* Register AudioOut, AudioIn, Camera + Loopback AsterRtcEngine */
    MockAudioOut ao_ctx; memset(&ao_ctx, 0, sizeof(ao_ctx));
    AsterMediaAudioOut ao = {
        .struct_size = sizeof(ao), .abi_version = ASTER_MEDIA_ABI_VERSION,
        .name = "rtc-speaker", .context = &ao_ctx,
        .caps = ASTER_AUDIO_OUT_CAP_PUSH, .supported_formats = ASTER_AUDIO_FMT_PCM_S16LE,
        .preferred_rate_hz = 48000u, .preferred_channels = 1u, .max_tracks = 2u,
        .open_track = ao_open, .close_track = ao_close, .write_frames = ao_write
    };
    CHECK(aster_media_register_audio_out(a, &ao) == ASTER_OK);

    MockAudioIn ai_ctx; memset(&ai_ctx, 0, sizeof(ai_ctx));
    AsterMediaAudioIn ai = {
        .struct_size = sizeof(ai), .abi_version = ASTER_MEDIA_ABI_VERSION,
        .name = "rtc-mic", .context = &ai_ctx,
        .caps = ASTER_AUDIO_IN_CAP_AEC | ASTER_AUDIO_IN_CAP_NS,
        .supported_formats = ASTER_AUDIO_FMT_PCM_S16LE,
        .preferred_rate_hz = 48000u, .preferred_channels = 1u,
        .init = ai_init
    };
    CHECK(aster_media_register_audio_in(a, &ai) == ASTER_OK);

    MockCam cam_ctx; memset(&cam_ctx, 0, sizeof(cam_ctx));
    AsterMediaCamera cam = {
        .struct_size = sizeof(cam), .abi_version = ASTER_MEDIA_ABI_VERSION,
        .name = "rtc-cam", .context = &cam_ctx,
        .caps = ASTER_CAMERA_CAP_PREVIEW, .list_devices = cam_list
    };
    CHECK(aster_media_register_camera(a, &cam) == ASTER_OK);

    LoopbackEngine lb; memset(&lb, 0, sizeof(lb));
    lb.owner = a;
    AsterRtcEngine eng = {
        .struct_size = sizeof(eng),
        .abi_version = ASTER_RTC_ABI_VERSION,
        .name = "mock-loopback-rtc",
        .context = &lb,
        .caps = ASTER_RTC_CAP_VIDEO | ASTER_RTC_CAP_AUDIO | ASTER_RTC_CAP_DATA_CHANNEL |
                ASTER_RTC_CAP_ICE_RESTART | ASTER_RTC_CAP_STATS,
        .init = lb_init,
        .get_capabilities = lb_get_capabilities,
        .peer_create = lb_peer_create,
        .peer_close = lb_peer_close,
        .peer_destroy = lb_peer_destroy,
        .create_offer = lb_create_offer,
        .create_answer = lb_create_answer,
        .set_local_description = lb_set_local,
        .set_remote_description = lb_set_remote,
        .add_ice_candidate = lb_add_ice,
        .restart_ice = lb_restart_ice,
        .add_track = lb_add_track,
        .replace_track = lb_replace_track,
        .add_transceiver = lb_add_transceiver,
        .get_stats = lb_get_stats,
        .dc_create = lb_dc_create,
        .dc_send = lb_dc_send,
        .dc_close = lb_dc_close,
        .dc_destroy = lb_dc_destroy,
        .dc_buffered_amount = lb_dc_buffered
    };
    CHECK(aster_rtc_register_engine(a, &eng) == ASTER_OK);

    const char *html =
        "<!doctype html><html><body style='margin:0;background:#080808;'>"
        "<video id='dh-video' style='position:absolute;left:0px;top:0px;width:320px;height:180px;display:block;object-fit:fill;'></video>"
        "</body></html>";

    AsterDocument *doc = NULL;
    CHECK(aster_document_create(a, &doc) == ASTER_OK);
    AsterScriptConfig scfg = { .log = log_cb, .stack_limit = 4u * 1024u * 1024u };
    AsterScript *js = NULL;
    CHECK(aster_script_create(doc, &scfg, &js) == ASTER_OK);

    AsterViewFont font = { .path = "NotoSans-Regular.ttf", .family = "Test" };
    AsterViewConfig vcfg;
    aster_view_config_init(&vcfg);
#if ASTER_BACKEND_ROMAN_COMPILED
    vcfg.backend = ASTER_ROMAN;
#elif ASTER_BACKEND_CAIRO_COMPILED
    vcfg.backend = ASTER_CAIRO;
#else
    vcfg.backend = ASTER_THORVG;
#endif
    vcfg.width = 320;
    vcfg.height = 240;
    vcfg.fonts = &font;
    vcfg.font_count = 1u;
    AsterView *view = NULL;
    CHECK(aster_view_create(doc, &vcfg, &view) == ASTER_OK);

    AsterHTMLParser *parser = NULL;
    CHECK(aster_html_parser_create(doc, NULL, NULL, &parser) == ASTER_OK);
    CHECK(aster_html_parser_feed(parser, html, strlen(html), true) == ASTER_OK);
    aster_html_parser_destroy(parser);
    CHECK(aster_pump(a, 64, NULL) == ASTER_OK);

    uint32_t *px = (uint32_t *)calloc(320u * 240u, sizeof(uint32_t));
    CHECK(px != NULL);
    AsterDrawTarget tgt = { .pixels = px, .width = 320, .height = 240, .stride_pixels = 320 };

    /* Run realistic Third-Party Web RTC / Digital Human / AI Voice SDK flow (part 1: probes + capture) */
    const char *sdk_js_1 =
        "globalThis.SDK = {\n"
        "  phase: 'init', capsOk: false, devicesOk: false, analyserOk: false,\n"
        "  connected: false, dcOpen: false, asrText: '', visemeSum: 0,\n"
        "  remoteTracks: 0, sameRemoteStream: false, statsOk: false, embRtcOk: false,\n"
        "  metaFired: false, playingFired: false\n"
        "};\n"
        "globalThis.runSdkStep1 = async () => {\n"
        "  if (typeof RTCPeerConnection !== 'function' || typeof RTCDataChannel !== 'function') throw Error('missing WebRTC globals');\n"
        "  const vcaps = RTCRtpSender.getCapabilities('video');\n"
        "  const acaps = RTCRtpReceiver.getCapabilities('audio');\n"
        "  SDK.capsOk = !!(vcaps && vcaps.codecs.some(c => c.mimeType === 'video/H264') &&\n"
        "                  acaps && acaps.codecs.some(c => c.mimeType === 'audio/opus'));\n"
        "  const devs = await navigator.mediaDevices.enumerateDevices();\n"
        "  SDK.devicesOk = devs.some(d => d.kind === 'videoinput') &&\n"
        "                  devs.some(d => d.kind === 'audioinput') &&\n"
        "                  devs.some(d => d.kind === 'audiooutput');\n"
        "  const localStream = await navigator.mediaDevices.getUserMedia({\n"
        "    audio: { echoCancellation: true, noiseSuppression: true },\n"
        "    video: { width: 640, height: 480 }\n"
        "  });\n"
        "  if (localStream.getVideoTracks().length !== 1 || localStream.getAudioTracks().length !== 1) throw Error('bad gUM tracks');\n"
        "  const actx = new AudioContext();\n"
        "  const srcNode = actx.createMediaStreamSource(localStream);\n"
        "  const analyser = actx.createAnalyser();\n"
        "  analyser.fftSize = 256;\n"
        "  srcNode.connect(analyser);\n"
        "  const wave = new Uint8Array(analyser.frequencyBinCount);\n"
        "  analyser.getByteTimeDomainData(wave);\n"
        "  SDK.analyserOk = (wave.length === 128 && wave[0] === 128);\n"
        "  return localStream;\n"
        "};\n";

    /* Part 2: Full WebRTC handshake, DataChannel text+binary, remote ontrack->video, stats */
    const char *sdk_js_2 =
        "(async () => {\n"
        "  const localStream = await runSdkStep1();\n"
        "  const pcA = new RTCPeerConnection({ iceServers: [{ urls: 'stun:stun.example.com:3478' }], bundlePolicy: 'max-bundle' });\n"
        "  const pcB = new RTCPeerConnection({ iceServers: [{ urls: 'stun:stun.example.com:3478' }] });\n"
        "  globalThis._pcA = pcA; globalThis._pcB = pcB;\n"
        "  pcA.onicecandidate = e => { if (e.candidate) pcB.addIceCandidate(e.candidate); };\n"
        "  pcB.onicecandidate = e => { if (e.candidate) pcA.addIceCandidate(e.candidate); };\n"
        "  let firstRemoteStream = null;\n"
        "  const dhVideo = document.getElementById('dh-video');\n"
        "  dhVideo.addEventListener('loadedmetadata', () => { SDK.metaFired = true; });\n"
        "  dhVideo.addEventListener('playing', () => { SDK.playingFired = true; });\n"
        "  pcA.ontrack = e => {\n"
        "    SDK.remoteTracks++;\n"
        "    if (e.streams && e.streams[0]) {\n"
        "      if (!firstRemoteStream) { firstRemoteStream = e.streams[0]; dhVideo.srcObject = firstRemoteStream; }\n"
        "      else { SDK.sameRemoteStream = (firstRemoteStream === e.streams[0]); }\n"
        "    }\n"
        "  };\n"
        "  const dcA = pcA.createDataChannel('ai-control', { ordered: true, protocol: 'aicall-v1' });\n"
        "  pcB.ondatachannel = ev => {\n"
        "    const dcB = ev.channel;\n"
        "    dcB.onmessage = msg => {\n"
        "      const cmd = JSON.parse(msg.data);\n"
        "      if (cmd.type === 'user_barge_in') {\n"
        "        dcB.send(JSON.stringify({ type: 'asr_final', text: '帮我把屏幕调亮' }));\n"
        "        dcB.send(new Uint8Array([0x10, 0x20, 0x30, 0x40]));\n"
        "      }\n"
        "    };\n"
        "  };\n"
        "  dcA.onopen = () => { SDK.dcOpen = true; dcA.send(JSON.stringify({ type: 'user_barge_in', ts: 1001 })); };\n"
        "  dcA.onmessage = msg => {\n"
        "    if (typeof msg.data === 'string') { const p = JSON.parse(msg.data); if (p.type === 'asr_final') SDK.asrText = p.text; }\n"
        "    else if (msg.data instanceof ArrayBuffer) {\n"
        "      const u = new Uint8Array(msg.data); let sum = 0; for (let i = 0; i < u.length; ++i) sum += u[i]; SDK.visemeSum = sum;\n"
        "    }\n"
        "  };\n"
        "  const vSender = pcA.addTrack(localStream.getVideoTracks()[0], localStream);\n"
        "  pcA.addTrack(localStream.getAudioTracks()[0], localStream);\n"
        "  const rxTr = pcA.addTransceiver('video', { direction: 'recvonly' });\n"
        "  if (rxTr.direction !== 'recvonly') throw Error('transceiver direction');\n"
        "  const offer = await pcA.createOffer();\n"
        "  if (!offer.sdp.includes('H264') || !offer.sdp.includes('opus')) throw Error('bad offer sdp');\n"
        "  await pcA.setLocalDescription(offer);\n"
        "  await pcB.setRemoteDescription(offer);\n"
        "  const answer = await pcB.createAnswer();\n"
        "  await pcB.setLocalDescription(answer);\n"
        "  await pcA.setRemoteDescription(answer);\n"
        "  await vSender.replaceTrack(localStream.getVideoTracks()[0].clone());\n"
        "  pcA.restartIce();\n"
        "  const stats = await pcA.getStats();\n"
        "  SDK.statsOk = (stats instanceof Map) && stats.has('in-video-1') && stats.get('in-video-1').framesDecoded === 42;\n"
        "  if (globalThis.aster && aster.emb) {\n"
        "    const ri = await aster.emb.custom('media.rtc').call('info');\n"
        "    SDK.embRtcOk = (ri.compiled === true && ri.engine === 'mock-loopback-rtc');\n"
        "  }\n"
        "  SDK.connected = (pcA.connectionState === 'connected' && pcA.iceConnectionState === 'connected');\n"
        "  SDK.phase = 'ready';\n"
        "})().catch(e => { console.error('SDK_REJECT:', String(e), e && e.stack ? e.stack : ''); });\n";

    CHECK(aster_script_evaluate(js, sdk_js_1, strlen(sdk_js_1), "webrtc-sdk-1.js", false) == ASTER_OK);
    CHECK(aster_script_evaluate(js, sdk_js_2, strlen(sdk_js_2), "webrtc-sdk-2.js", false) == ASTER_OK);
    CHECK(aster_pump(a, 256, NULL) == ASTER_OK);

    /* Push real remote Digital Human ARGB video frame (cyan 0xFF22AAEE) + PCM voice audio */
    uint32_t *dh_frame = (uint32_t *)malloc(320u * 180u * sizeof(uint32_t));
    CHECK(dh_frame != NULL);
    for (size_t i = 0; i < 320u * 180u; ++i) dh_frame[i] = 0xFF22AAEEu;
    CHECK(aster_media_live_stream_push_video_argb(a, "rtc-dh-stream", 320u, 180u, 320u * 4u, dh_frame) == ASTER_OK);

    int16_t voice_pcm[480];
    for (size_t i = 0; i < 480u; ++i) voice_pcm[i] = (int16_t)(2048);
    CHECK(aster_media_live_stream_push_audio_pcm(a, "rtc-dh-stream", 48000u, 1u, voice_pcm, 480u) == ASTER_OK);

    CHECK(aster_pump(a, 256, NULL) == ASTER_OK);
    CHECK(aster_view_render(view, tgt) == ASTER_OK);

    /* Verify actual rendered pixels inside <video id="dh-video"> match pushed cyan frame! */
    CHECK(pixel_close_rgb(px[90 * 320 + 160], 0x22, 0xAA, 0xEE, 6));
    /* Verify AudioOut received remote WebRTC voice PCM */
    CHECK(ao_ctx.frames_written == 480u && ao_ctx.last_sample == 2048);
    /* Verify C Engine stats */
    CHECK(lb.ice_candidates_added >= 2u);
    CHECK(lb.dc_messages_routed == 3u);
    CHECK(lb.peers[0]->ice_restarts >= 1u && lb.peers[0]->replaced_tracks >= 1u);

    /* Verify all Web SDK assertions in JS + clean close */
    const char *verify_js =
        "(() => {\n"
        "  if (SDK.phase !== 'ready') throw Error('SDK did not finish: ' + SDK.phase);\n"
        "  if (!SDK.capsOk) throw Error('capsOk failed');\n"
        "  if (!SDK.devicesOk) throw Error('devicesOk failed');\n"
        "  if (!SDK.analyserOk) throw Error('analyserOk failed');\n"
        "  if (!SDK.connected) throw Error('not connected: ' + _pcA.connectionState);\n"
        "  if (!SDK.dcOpen) throw Error('DataChannel did not open');\n"
        "  if (SDK.asrText !== '帮我把屏幕调亮') throw Error('ASR DC text mismatch: ' + SDK.asrText);\n"
        "  if (SDK.visemeSum !== 0xA0) throw Error('Binary DC viseme sum mismatch: ' + SDK.visemeSum);\n"
        "  if (SDK.remoteTracks !== 2 || !SDK.sameRemoteStream) throw Error('remote tracks/stream grouping failed');\n"
        "  if (!SDK.statsOk) throw Error('RTCStatsReport Map failed');\n"
        "  if (!SDK.metaFired || !SDK.playingFired) throw Error('video events missing');\n"
        "  const v = document.getElementById('dh-video');\n"
        "  if (v.videoWidth !== 320 || v.videoHeight !== 180) throw Error('video dims: ' + v.videoWidth + 'x' + v.videoHeight);\n"
        "  if (globalThis.aster && aster.emb && !SDK.embRtcOk) throw Error('emb media.rtc info failed');\n"
        "  _pcA.close(); _pcB.close();\n"
        "  if (_pcA.signalingState !== 'closed' || _pcA.connectionState !== 'closed') throw Error('close state');\n"
        "})();\n";
    CHECK(aster_script_evaluate(js, verify_js, strlen(verify_js), "webrtc-verify.js", false) == ASTER_OK);
    CHECK(aster_pump(a, 64, NULL) == ASTER_OK);
    CHECK(g_js_errors == 0u);

    free(dh_frame);
    free(px);
    aster_view_destroy(view);
    aster_script_destroy(js);
    aster_document_destroy(doc);
    aster_close(a);
    CHECK(aster_destroy(a) == ASTER_OK);
    printf("[webrtc_sdk_e2e_test] Full WebRTC 1.0 SDK flow (SDP/ICE/DataChannel text+bin/ontrack->video pixels/Stats/Analyser) PASSED\n");
    return 0;
}
