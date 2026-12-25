/*
 * Aster | A S T E R
 * Portable Built-In C11 WebRTC Engine (ICE + DTLS-SRTP + SCTP/DCEP + Opus) | 2026-12-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 */
#include "rtc_stack.h"
#include "rtc_internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct RtcBuiltinEngine RtcBuiltinEngine;
typedef struct RtcBuiltinPeer   RtcBuiltinPeer;
typedef struct RtcBuiltinDc     RtcBuiltinDc;

struct RtcBuiltinDc {
    RtcBuiltinPeer         *peer;
    uint64_t                dc_id;
    AsterRtcDataChannelInit init_copy;
    char                    label[64];
    char                    protocol[64];
    RtcSctpChannel         *sctp_ch;
    bool                    open_emitted;
    bool                    closed;
};

struct RtcBuiltinPeer {
    RtcBuiltinEngine *eng;
    uint64_t          peer_id;
    bool              closed;
    bool              is_offerer;

    /* UDP socket + local/remote candidates */
    void             *udp_sock;
    AsterUdpAddr      local_addr;
    RtcCandidate      local_cands[RTC_MAX_CANDIDATES];
    size_t            local_cand_count;
    AsterUdpAddr      stun_servers[RTC_MAX_ICE_SERVERS];
    size_t            stun_server_count;
    uint8_t           stun_gather_txid[12];
    bool              stun_gather_sent;
    uint64_t          gather_start_ns;
    bool              gather_complete;

    /* ICE state */
    char              local_ufrag[16];
    char              local_pwd[32];
    uint64_t          ice_tie_breaker;
    RtcSdpInfo        remote_sdp;
    bool              has_remote_sdp;
    bool              has_local_sdp;
    AsterRtcSdpType   local_sdp_type;
    AsterUdpAddr      selected_remote;
    bool              ice_connected;
    uint64_t          last_ice_check_ns;

    /* Tracks & transceivers */
    bool              has_local_audio;
    bool              has_local_dc;
    AsterRtcDirection audio_dir;
    uint32_t          local_audio_ssrc;
    uint16_t          rtp_seq;
    uint32_t          rtp_ts;
    bool              remote_track_emitted;
    char              remote_stream_id[64];

    /* Protocol layers */
    RtcDtls           dtls;
    RtcSrtp           srtp;
    bool              srtp_ready;
    RtcSctp           sctp;
    bool              sctp_started;
    RtcAudioBridge   *audio;

    /* Pending/active DataChannels */
    RtcBuiltinDc     *dcs[RTC_MAX_CHANNELS];
    size_t            dc_count;

    /* States for deduped event emission */
    AsterRtcSignalingState     sig_state;
    AsterRtcIceGatheringState  gather_state;
    AsterRtcIceConnectionState ice_state;
    AsterRtcConnectionState    conn_state;

    /* Stats */
    uint64_t packets_sent;
    uint64_t packets_recv;
    uint64_t bytes_sent;
    uint64_t bytes_recv;
};

struct RtcBuiltinEngine {
    Aster            *owner;
    AsterRtcEventSink sink;
    RtcBuiltinPeer   *peers[RTC_MAX_PEERS];
    uint64_t          tick_timer_id;
};

static void emit_ev(RtcBuiltinEngine *eng, const AsterRtcEvent *ev)
{
    if (eng && eng->sink.emit) eng->sink.emit(eng->sink.context, ev);
}

static void emit_state(RtcBuiltinPeer *p, AsterRtcEventKind kind, int32_t state, const char *str1)
{
    AsterRtcEvent ev;
    memset(&ev, 0, sizeof(ev));
    ev.kind = kind;
    ev.peer_id = p->peer_id;
    ev.state = state;
    ev.str1 = str1;
    ev.str1_len = str1 ? strlen(str1) : 0u;
    emit_ev(p->eng, &ev);
}

static void set_sig_state(RtcBuiltinPeer *p, AsterRtcSignalingState st)
{
    if (p->sig_state == st) return;
    p->sig_state = st;
    emit_state(p, ASTER_RTC_EVT_SIGNALING_STATE, (int32_t)st, NULL);
}

static void set_ice_state(RtcBuiltinPeer *p, AsterRtcIceConnectionState st)
{
    if (p->ice_state == st) return;
    p->ice_state = st;
    emit_state(p, ASTER_RTC_EVT_ICE_CONNECTION_STATE, (int32_t)st, NULL);
}

static void set_conn_state(RtcBuiltinPeer *p, AsterRtcConnectionState st)
{
    if (p->conn_state == st) return;
    p->conn_state = st;
    emit_state(p, ASTER_RTC_EVT_CONNECTION_STATE, (int32_t)st, NULL);
}

static void add_local_candidate(RtcBuiltinPeer *p, const AsterUdpAddr *addr, RtcCandType type)
{
    if (!p || !addr || addr->family != 4u || addr->port == 0u) return;
    for (size_t i = 0; i < p->local_cand_count; ++i) {
        if (rtc_udp_addr_equal(&p->local_cands[i].addr, addr)) return;
    }
    if (p->local_cand_count >= RTC_MAX_CANDIDATES) return;
    RtcCandidate *c = &p->local_cands[p->local_cand_count++];
    memset(c, 0, sizeof(*c));
    c->addr = *addr;
    c->type = type;
    c->priority = (type == RTC_CAND_HOST) ? 2122260223u : 1686052607u;
    snprintf(c->foundation, sizeof(c->foundation), "%u", (unsigned)p->local_cand_count);

    char attr[160];
    if (rtc_sdp_format_candidate_attr(c, attr, sizeof(attr)) > 0u) {
        AsterRtcEvent ev;
        memset(&ev, 0, sizeof(ev));
        ev.kind = ASTER_RTC_EVT_ICE_CANDIDATE;
        ev.peer_id = p->peer_id;
        ev.state = 0;
        ev.str1 = attr;
        ev.str1_len = strlen(attr);
        ev.str2 = "0";
        ev.str2_len = 1u;
        ev.str3 = p->local_ufrag;
        ev.str3_len = strlen(p->local_ufrag);
        emit_ev(p->eng, &ev);
    }
}

static size_t build_local_sdp_str(RtcBuiltinPeer *p, RtcDtlsRole role, char *buf, size_t cap)
{
    RtcSdpBuildParams sp;
    memset(&sp, 0, sizeof(sp));
    sp.ufrag = p->local_ufrag;
    sp.pwd = p->local_pwd;
    sp.fingerprint = p->dtls.local_fp_str;
    sp.setup = role;
    sp.include_audio = p->has_local_audio || (p->has_remote_sdp && p->remote_sdp.has_audio);
    sp.audio_mid = (p->has_remote_sdp && p->remote_sdp.audio_mid[0]) ? p->remote_sdp.audio_mid : "0";
    sp.audio_dir = p->audio_dir;
    sp.audio_ssrc = p->local_audio_ssrc;
    sp.audio_pt = (p->has_remote_sdp && p->remote_sdp.audio_pt) ? p->remote_sdp.audio_pt : RTC_AUDIO_OPUS_PT;
    sp.include_application = p->has_local_dc || (p->has_remote_sdp && p->remote_sdp.has_application) || !sp.include_audio;
    sp.app_mid = (p->has_remote_sdp && p->remote_sdp.app_mid[0]) ? p->remote_sdp.app_mid : (sp.include_audio ? "1" : "0");
    sp.sctp_port = (p->has_remote_sdp && p->remote_sdp.sctp_port) ? p->remote_sdp.sctp_port : 5000u;
    sp.candidates = p->local_cands;
    sp.candidate_count = p->local_cand_count;
    return rtc_sdp_generate(&sp, buf, cap);
}

static void finish_ice_gathering(RtcBuiltinPeer *p)
{
    if (p->gather_complete) return;
    p->gather_complete = true;
    p->gather_state = ASTER_RTC_ICE_GATHER_COMPLETE;

    /* Emit final NULL icecandidate (end-of-candidates) */
    AsterRtcEvent end_ev;
    memset(&end_ev, 0, sizeof(end_ev));
    end_ev.kind = ASTER_RTC_EVT_ICE_CANDIDATE;
    end_ev.peer_id = p->peer_id;
    emit_ev(p->eng, &end_ev);

    /* Rebuild complete SDP containing all gathered candidates so non-trickle
     * callers (like Bailian WebRTC) can POST pc.localDescription.sdp directly! */
    char sdp[RTC_SDP_MAX_LEN];
    RtcDtlsRole role = p->is_offerer ? RTC_DTLS_ROLE_ACTPASS :
                       (p->remote_sdp.setup == RTC_DTLS_ROLE_ACTIVE ? RTC_DTLS_ROLE_PASSIVE : RTC_DTLS_ROLE_ACTIVE);
    size_t n = build_local_sdp_str(p, role, sdp, sizeof(sdp));
    emit_state(p, ASTER_RTC_EVT_ICE_GATHERING_STATE, (int32_t)ASTER_RTC_ICE_GATHER_COMPLETE, n > 0u ? sdp : NULL);
}

static int peer_dtls_send(void *ctx, const uint8_t *data, size_t len)
{
    RtcBuiltinPeer *p = (RtcBuiltinPeer *)ctx;
    if (!p || !p->udp_sock || !p->ice_connected) return -1;
    const AsterUdpTransport *udp = aster_udp_get(p->eng->owner);
    if (!udp || !udp->sendto) return -1;
    AsterStatus st = udp->sendto(udp->context, p->udp_sock, data, len, &p->selected_remote);
    if (st == ASTER_OK) {
        ++p->packets_sent;
        p->bytes_sent += len;
        return (int)len;
    }
    return -1;
}

static int peer_sctp_send_over_dtls(void *ctx, const uint8_t *data, size_t len)
{
    RtcBuiltinPeer *p = (RtcBuiltinPeer *)ctx;
    if (!p || !p->dtls.handshake_done) return -1;
    return rtc_dtls_write_app(&p->dtls, data, len);
}

static void on_sctp_established(void *ctx)
{
    RtcBuiltinPeer *p = (RtcBuiltinPeer *)ctx;
    if (!p) return;
    for (size_t i = 0; i < p->dc_count; ++i) {
        RtcBuiltinDc *dc = p->dcs[i];
        if (dc && !dc->closed && !dc->sctp_ch) {
            dc->sctp_ch = rtc_sctp_create_channel(&p->sctp, dc->dc_id, &dc->init_copy);
        }
    }
}

static void on_sctp_remote_channel(void *ctx, RtcSctpChannel *ch)
{
    RtcBuiltinPeer *p = (RtcBuiltinPeer *)ctx;
    if (!p || !ch || p->dc_count >= RTC_MAX_CHANNELS) return;

    RtcBuiltinDc *dc = (RtcBuiltinDc *)aster_allocate(p->eng->owner, sizeof(*dc));
    if (!dc) return;
    memset(dc, 0, sizeof(*dc));
    dc->peer = p;
    dc->dc_id = aster_rtc_next_id(p->eng->owner);
    dc->sctp_ch = ch;
    dc->open_emitted = true;
    ch->dc_id = dc->dc_id;
    snprintf(dc->label, sizeof(dc->label), "%s", ch->label);
    snprintf(dc->protocol, sizeof(dc->protocol), "%s", ch->protocol);
    p->dcs[p->dc_count++] = dc;

    AsterRtcEvent ev;
    memset(&ev, 0, sizeof(ev));
    ev.kind = ASTER_RTC_EVT_DATA_CHANNEL;
    ev.peer_id = p->peer_id;
    ev.dc_id = dc->dc_id;
    ev.state = (int32_t)ch->stream_id;
    ev.flag = ch->ordered;
    ev.str1 = dc->label;
    ev.str1_len = strlen(dc->label);
    ev.str2 = dc->protocol;
    ev.str2_len = strlen(dc->protocol);
    ev.dc_handle = (AsterRtcDataChannel *)dc;
    emit_ev(p->eng, &ev);
}

static void on_sctp_channel_open(void *ctx, RtcSctpChannel *ch)
{
    RtcBuiltinPeer *p = (RtcBuiltinPeer *)ctx;
    if (!p || !ch) return;
    for (size_t i = 0; i < p->dc_count; ++i) {
        if (p->dcs[i] && p->dcs[i]->sctp_ch == ch && !p->dcs[i]->open_emitted) {
            p->dcs[i]->open_emitted = true;
            AsterRtcEvent ev;
            memset(&ev, 0, sizeof(ev));
            ev.kind = ASTER_RTC_EVT_DC_OPEN;
            ev.peer_id = p->peer_id;
            ev.dc_id = p->dcs[i]->dc_id;
            emit_ev(p->eng, &ev);
            break;
        }
    }
}

static void on_sctp_channel_message(void *ctx, RtcSctpChannel *ch, bool binary,
                                    const uint8_t *data, size_t len)
{
    RtcBuiltinPeer *p = (RtcBuiltinPeer *)ctx;
    if (!p || !ch) return;
    AsterRtcEvent ev;
    memset(&ev, 0, sizeof(ev));
    ev.kind = ASTER_RTC_EVT_DC_MESSAGE;
    ev.peer_id = p->peer_id;
    ev.dc_id = ch->dc_id;
    ev.flag = binary;
    if (binary) {
        ev.bytes = data;
        ev.bytes_len = len;
    } else {
        ev.str1 = (const char *)data;
        ev.str1_len = len;
    }
    emit_ev(p->eng, &ev);
}

static void on_sctp_channel_close(void *ctx, RtcSctpChannel *ch)
{
    RtcBuiltinPeer *p = (RtcBuiltinPeer *)ctx;
    if (!p || !ch) return;
    AsterRtcEvent ev;
    memset(&ev, 0, sizeof(ev));
    ev.kind = ASTER_RTC_EVT_DC_CLOSE;
    ev.peer_id = p->peer_id;
    ev.dc_id = ch->dc_id;
    emit_ev(p->eng, &ev);
}

static void maybe_start_dtls(RtcBuiltinPeer *p)
{
    if (!p || p->dtls.started || !p->ice_connected || !p->has_remote_sdp) return;

    /* RFC 8122 DTLS role resolution:
     * - If remote is active -> we MUST be passive (server)
     * - If remote is passive -> we MUST be active (client)
     * - If remote is actpass -> answerer chooses active (client) by convention */
    bool is_client = true;
    if (p->remote_sdp.setup == RTC_DTLS_ROLE_ACTIVE) is_client = false;
    else if (p->remote_sdp.setup == RTC_DTLS_ROLE_PASSIVE) is_client = true;
    else is_client = !p->is_offerer;

    if (rtc_dtls_start(&p->dtls, is_client,
                       p->remote_sdp.fingerprint_bin, p->remote_sdp.has_fingerprint,
                       peer_dtls_send, p) == ASTER_OK) {
        set_conn_state(p, ASTER_RTC_CONN_CONNECTING);
    } else {
        set_conn_state(p, ASTER_RTC_CONN_FAILED);
    }
}

static void on_dtls_connected(RtcBuiltinPeer *p)
{
    if (p->dtls.has_srtp_keys && !p->srtp_ready) {
        if (rtc_srtp_init(&p->srtp, p->dtls.tls_ctx,
                          p->dtls.srtp_tx_key, p->dtls.srtp_tx_salt,
                          p->dtls.srtp_rx_key, p->dtls.srtp_rx_salt) == ASTER_OK) {
            p->srtp_ready = true;
        }
    }

    if (!p->sctp_started && (p->has_local_dc || p->remote_sdp.has_application)) {
        RtcSctpCallbacks cb;
        memset(&cb, 0, sizeof(cb));
        cb.on_established = on_sctp_established;
        cb.on_remote_channel = on_sctp_remote_channel;
        cb.on_channel_open = on_sctp_channel_open;
        cb.on_channel_message = on_sctp_channel_message;
        cb.on_channel_close = on_sctp_channel_close;
        cb.send_packet = peer_sctp_send_over_dtls;

        uint16_t rport = p->remote_sdp.sctp_port ? p->remote_sdp.sctp_port : 5000u;
        rtc_sctp_init(&p->sctp, p->eng->owner, p->dtls.is_client, 5000u, rport, cb, p);
        p->sctp_started = true;
        rtc_sctp_start(&p->sctp);
    }

    if (p->has_local_audio || p->remote_sdp.has_audio) {
        if (!p->audio) p->audio = rtc_audio_create(p->eng->owner, 16000u, 1u);
        if (p->audio) {
            if (p->audio_dir == ASTER_RTC_DIR_SENDRECV || p->audio_dir == ASTER_RTC_DIR_SENDONLY) {
                (void)rtc_audio_start_capture(p->audio);
            }
            if (p->remote_sdp.has_audio && !p->remote_track_emitted) {
                p->remote_track_emitted = true;
                snprintf(p->remote_stream_id, sizeof(p->remote_stream_id),
                         "rtc-remote-%llu", (unsigned long long)p->peer_id);
                (void)rtc_audio_start_playback(p->audio, p->remote_stream_id);

                AsterMediaLiveStreamDesc ls;
                memset(&ls, 0, sizeof(ls));
                ls.stream_id = p->remote_stream_id;
                ls.label = "WebRTC Remote Audio";
                ls.flags = ASTER_LIVE_STREAM_AUDIO | ASTER_LIVE_STREAM_REMOTE;
                ls.audio_rate_hz = 16000u;
                ls.audio_channels = 1u;
                (void)aster_media_live_stream_register(p->eng->owner, &ls);

                AsterRtcEvent tev;
                memset(&tev, 0, sizeof(tev));
                tev.kind = ASTER_RTC_EVT_TRACK;
                tev.peer_id = p->peer_id;
                char tid[64];
                snprintf(tid, sizeof(tid), "rtc-audio-%llu", (unsigned long long)p->peer_id);
                tev.str1 = tid;
                tev.str1_len = strlen(tid);
                tev.str2 = p->remote_stream_id;
                tev.str2_len = strlen(p->remote_stream_id);
                tev.str3 = "audio";
                tev.str3_len = 5u;
                tev.str4 = p->remote_sdp.audio_mid[0] ? p->remote_sdp.audio_mid : "0";
                tev.str4_len = strlen(tev.str4);
                emit_ev(p->eng, &tev);
            }
        }
    }

    set_conn_state(p, ASTER_RTC_CONN_CONNECTED);
}

static void send_ice_checks(RtcBuiltinPeer *p, uint64_t now_ns)
{
    if (!p->has_remote_sdp || !p->udp_sock || p->remote_sdp.candidate_count == 0u) return;
    /* RFC 5389 §7.2.1: retransmit STUN checks every 200 ms using the SAME transaction ID
     * so high-RTT WAN responses (e.g. trans-Pacific OpenAI ICE-lite) match cleanly! */
    if (p->last_ice_check_ns != 0u && now_ns - p->last_ice_check_ns < UINT64_C(200000000)) return;
    p->last_ice_check_ns = now_ns;

    const AsterUdpTransport *udp = aster_udp_get(p->eng->owner);
    if (!udp || !udp->sendto) return;

    char uname[128];
    snprintf(uname, sizeof(uname), "%s:%s", p->remote_sdp.ufrag, p->local_ufrag);

    for (size_t i = 0; i < p->remote_sdp.candidate_count; ++i) {
        RtcCandidate *rc = &p->remote_sdp.candidates[i];
        if (rc->succeeded && p->ice_connected) continue;
        if (rc->last_check_ns == 0u) {
            (void)rtc_random_bytes(p->eng->owner, rc->stun_txid, 12u);
        }
        rc->last_check_ns = now_ns;
        uint8_t pkt[256];
        size_t n = rtc_stun_build_binding_request(
            p->dtls.tls_ctx, pkt, sizeof(pkt), rc->stun_txid,
            uname, p->remote_sdp.pwd, 1853824767u,
            p->is_offerer, p->ice_tie_breaker, p->is_offerer);
        if (n > 0u) {
            (void)udp->sendto(udp->context, p->udp_sock, pkt, n, &rc->addr);
        }
    }
    if (p->ice_state == ASTER_RTC_ICE_NEW) {
        set_ice_state(p, ASTER_RTC_ICE_CHECKING);
    }
}

static void peer_pump_udp(RtcBuiltinPeer *p, uint64_t now_ns)
{
    if (!p || p->closed || !p->udp_sock) return;
    const AsterUdpTransport *udp = aster_udp_get(p->eng->owner);
    if (!udp || !udp->recvfrom) return;

    /* 1. STUN srflx gathering timeout (500ms if STUN configured, immediate if no STUN servers) */
    if (!p->gather_complete && p->has_local_sdp) {
        if (p->stun_server_count == 0u) {
            finish_ice_gathering(p);
        } else {
            if (!p->stun_gather_sent) {
                p->stun_gather_sent = true;
                (void)rtc_random_bytes(p->eng->owner, p->stun_gather_txid, 12u);
                uint8_t req[64];
                size_t n = rtc_stun_build_binding_request(NULL, req, sizeof(req),
                                                          p->stun_gather_txid,
                                                          NULL, NULL, 0u, false, 0u, false);
                for (size_t i = 0; i < p->stun_server_count; ++i) {
                    (void)udp->sendto(udp->context, p->udp_sock, req, n, &p->stun_servers[i]);
                }
            }
            if (now_ns - p->gather_start_ns >= UINT64_C(600000000)) {
                finish_ice_gathering(p);
            }
        }
    }

    /* 2. Outbound ICE checks until connected */
    if (!p->ice_connected && p->has_remote_sdp) {
        send_ice_checks(p, now_ns);
    }

    /* 3. Drain incoming UDP datagrams (up to 64 per tick so bursts never overflow lwIP mailbox) */
    uint8_t buf[RTC_MAX_DATAGRAM];
    for (unsigned budget = 0; budget < 64u; ++budget) {
        size_t n = 0u;
        AsterUdpAddr from;
        memset(&from, 0, sizeof(from));
        AsterStatus st = udp->recvfrom(udp->context, p->udp_sock, buf, sizeof(buf), &n, &from);
        if (st != ASTER_OK || n == 0u) break;

        ++p->packets_recv;
        p->bytes_recv += n;
        RtcPacketClass cls = rtc_demux_packet(buf, n);

        if (cls == RTC_PKT_STUN) {
            RtcStunParsed sp;
            const char *pw = NULL;
            if (n >= 2u && rtc_be16_read(buf) == 0x0001u) pw = p->local_pwd;
            else if (p->has_remote_sdp) pw = p->remote_sdp.pwd;

            if (rtc_stun_parse(p->dtls.tls_ctx, buf, n, pw, &sp)) {
                if (sp.msg_type == 0x0001u) {
                    /* Incoming ICE Binding Request -> reply with Binding Response */
                    uint8_t resp[256];
                    size_t rlen = rtc_stun_build_binding_response(
                        p->dtls.tls_ctx, resp, sizeof(resp), sp.txid, &from, p->local_pwd);
                    if (rlen > 0u) {
                        (void)udp->sendto(udp->context, p->udp_sock, resp, rlen, &from);
                    }
                    /* Learn remote address (peer-reflexive / nominated) */
                    if (!p->ice_connected && p->has_remote_sdp) {
                        p->selected_remote = from;
                        p->ice_connected = true;
                        set_ice_state(p, ASTER_RTC_ICE_CONNECTED);
                        maybe_start_dtls(p);
                    }
                } else if (sp.msg_type == 0x0101u) {
                    /* STUN Binding Response: either srflx gathering or ICE check response */
                    if (p->stun_gather_sent && !p->gather_complete &&
                        memcmp(sp.txid, p->stun_gather_txid, 12u) == 0 && sp.has_mapped_addr) {
                        add_local_candidate(p, &sp.mapped_addr, RTC_CAND_SRFLX);
                        finish_ice_gathering(p);
                    } else if (p->has_remote_sdp) {
                        for (size_t i = 0; i < p->remote_sdp.candidate_count; ++i) {
                            if (memcmp(sp.txid, p->remote_sdp.candidates[i].stun_txid, 12u) == 0) {
                                p->remote_sdp.candidates[i].succeeded = true;
                                if (!p->ice_connected) {
                                    p->selected_remote = from;
                                    p->ice_connected = true;
                                    set_ice_state(p, ASTER_RTC_ICE_CONNECTED);
                                    maybe_start_dtls(p);
                                }
                                break;
                            }
                        }
                    }
                }
            }
        } else if (cls == RTC_PKT_DTLS) {
            if (!p->ice_connected && p->has_remote_sdp) {
                p->selected_remote = from;
                p->ice_connected = true;
                set_ice_state(p, ASTER_RTC_ICE_CONNECTED);
                maybe_start_dtls(p);
            }
            if (p->dtls.started) {
                rtc_dtls_feed_packet(&p->dtls, buf, n);
            }
        } else if (cls == RTC_PKT_RTP && p->srtp_ready) {
            size_t rtp_len = 0u;
            if (rtc_srtp_unprotect(&p->srtp, buf, n, &rtp_len) == ASTER_OK && rtp_len > 12u) {
                uint8_t pt = buf[1] & 0x7Fu;
                uint16_t rtp_seq = rtc_be16_read(buf + 2u);
                uint8_t cc = buf[0] & 0x0Fu;
                size_t hlen = 12u + (size_t)cc * 4u;
                if ((buf[0] & 0x10u) && hlen + 4u <= rtp_len) {
                    hlen += 4u + (size_t)rtc_be16_read(buf + hlen + 2u) * 4u;
                }
                if (hlen < rtp_len && p->audio) {
                    (void)rtc_audio_decode_and_play(p->audio, pt, rtp_seq, buf + hlen, rtp_len - hlen);
                }
            }
        }
    }

    /* 4. Step DTLS handshake & read SCTP packets from DTLS */
    if (p->dtls.started && !p->dtls.failed) {
        if (!p->dtls.handshake_done) {
            AsterStatus dst = rtc_dtls_step(&p->dtls);
            if (dst == ASTER_OK && p->dtls.handshake_done) {
                on_dtls_connected(p);
            } else if (dst != ASTER_BUSY && dst != ASTER_OK) {
                set_conn_state(p, ASTER_RTC_CONN_FAILED);
            }
        }
        if (p->dtls.handshake_done) {
            for (unsigned i = 0; i < 16u; ++i) {
                int r = rtc_dtls_read_app(&p->dtls, buf, sizeof(buf));
                if (r <= 0) break;
                if (p->sctp_started) {
                    rtc_sctp_input(&p->sctp, buf, (size_t)r);
                }
            }
        }
    }

    /* 5. Tick SCTP retransmissions */
    if (p->sctp_started) {
        rtc_sctp_tick(&p->sctp, now_ns);
    }

    /* 6. Poll audio capture -> Opus encode -> SRTP protect -> UDP send */
    if (p->srtp_ready && p->audio && p->ice_connected &&
        (p->audio_dir == ASTER_RTC_DIR_SENDRECV || p->audio_dir == ASTER_RTC_DIR_SENDONLY)) {
        for (unsigned frames = 0; frames < 4u; ++frames) {
            uint8_t rtp[512];
            uint32_t ts_delta = 0u;
            size_t plen = rtc_audio_poll_encode(p->audio, rtp + 12, sizeof(rtp) - 24u, &ts_delta);
            if (plen == 0u) break;

            uint8_t pt = p->remote_sdp.audio_pt ? p->remote_sdp.audio_pt : RTC_AUDIO_OPUS_PT;
            rtp[0] = 0x80u; /* V=2 */
            rtp[1] = pt;
            rtc_be16_write(rtp + 2, p->rtp_seq++);
            rtc_be32_write(rtp + 4, p->rtp_ts);
            rtc_be32_write(rtp + 8, p->local_audio_ssrc);
            p->rtp_ts += ts_delta;

            size_t srtp_len = 0u;
            if (rtc_srtp_protect(&p->srtp, rtp, 12u + plen, sizeof(rtp), &srtp_len) == ASTER_OK) {
                if (udp->sendto(udp->context, p->udp_sock, rtp, srtp_len, &p->selected_remote) == ASTER_OK) {
                    ++p->packets_sent;
                    p->bytes_sent += srtp_len;
                }
            }
        }
    }
}

static void engine_tick_cb(Aster *owner, void *ctx)
{
    RtcBuiltinEngine *eng = (RtcBuiltinEngine *)ctx;
    if (!eng || owner->closed) return;
    uint64_t now = aster_now_ns(owner);
    bool any_active = false;
    for (size_t i = 0; i < RTC_MAX_PEERS; ++i) {
        if (eng->peers[i] && !eng->peers[i]->closed) {
            any_active = true;
            peer_pump_udp(eng->peers[i], now);
        }
    }
    if (!any_active && eng->tick_timer_id != 0u) {
        (void)aster_timer_cancel(owner, eng->tick_timer_id);
        eng->tick_timer_id = 0u;
    }
}

static void ensure_tick_timer(RtcBuiltinEngine *eng)
{
    if (!eng || eng->tick_timer_id != 0u) return;
    /* 10 ms cooperative poll timer while at least one WebRTC peer is alive. */
    (void)aster_timer_start(eng->owner, UINT64_C(5000000), UINT64_C(10000000),
                            engine_tick_cb, eng, &eng->tick_timer_id);
}

/* =========================================================================
 * AsterRtcEngine Vtable Implementation
 * ========================================================================= */

static AsterStatus builtin_init(void *ctx, AsterRtcEventSink sink)
{
    RtcBuiltinEngine *eng = (RtcBuiltinEngine *)ctx;
    if (!eng) return ASTER_INVALID;
    eng->sink = sink;
    return ASTER_OK;
}

static void builtin_shutdown(void *ctx)
{
    RtcBuiltinEngine *eng = (RtcBuiltinEngine *)ctx;
    if (!eng) return;
    if (eng->tick_timer_id != 0u) {
        (void)aster_timer_cancel(eng->owner, eng->tick_timer_id);
        eng->tick_timer_id = 0u;
    }
    Aster *owner = eng->owner;
    aster_free(owner, eng);
}

static size_t builtin_get_capabilities(void *ctx, const char *kind, bool is_sender,
                                       AsterRtcCodecCapability *out_codecs, size_t capacity)
{
    (void)ctx; (void)is_sender;
    if (!kind || !out_codecs || capacity == 0u) return 0u;
    if (strcmp(kind, "audio") == 0) {
        out_codecs[0] = (AsterRtcCodecCapability){
            .mime_type = "audio/opus",
            .clock_rate = 48000u,
            .channels = 2u,
            .sdp_fmtp_line = "minptime=10;useinbandfec=1"
        };
        return 1u;
    }
    return 0u;
}

static void parse_stun_url(const AsterUdpTransport *udp, const char *url,
                           AsterUdpAddr *out_addr, bool *ok)
{
    *ok = false;
    if (!udp || !udp->resolve || !url) return;
    const char *p = url;
    if (strncmp(p, "stun:", 5) == 0) p += 5;
    else return;
    if (strncmp(p, "//", 2) == 0) p += 2;

    char host[128] = {0};
    uint16_t port = 3478u;
    const char *colon = strchr(p, ':');
    if (colon) {
        size_t hlen = (size_t)(colon - p);
        if (hlen >= sizeof(host)) hlen = sizeof(host) - 1u;
        memcpy(host, p, hlen);
        unsigned prt = (unsigned)strtoul(colon + 1, NULL, 10);
        if (prt > 0u && prt <= 65535u) port = (uint16_t)prt;
    } else {
        size_t hlen = strlen(p);
        if (hlen >= sizeof(host)) hlen = sizeof(host) - 1u;
        memcpy(host, p, hlen);
    }
    if (host[0] && udp->resolve(udp->context, host, port, out_addr) == ASTER_OK) {
        *ok = true;
    }
}

static AsterStatus builtin_peer_create(void *ctx, uint64_t peer_id,
                                       const AsterRtcPeerConfig *config,
                                       AsterRtcPeer **out_peer)
{
    RtcBuiltinEngine *eng = (RtcBuiltinEngine *)ctx;
    if (!eng || !out_peer) return ASTER_INVALID;
    const AsterUdpTransport *udp = aster_udp_get(eng->owner);
    if (!udp || !udp->open) return ASTER_UNSUPPORTED;

    size_t slot = RTC_MAX_PEERS;
    for (size_t i = 0; i < RTC_MAX_PEERS; ++i) {
        if (!eng->peers[i]) { slot = i; break; }
    }
    if (slot == RTC_MAX_PEERS) return ASTER_LIMIT;

    RtcBuiltinPeer *p = (RtcBuiltinPeer *)aster_allocate(eng->owner, sizeof(*p));
    if (!p) return ASTER_NOMEM;
    memset(p, 0, sizeof(*p));
    p->eng = eng;
    p->peer_id = peer_id;
    p->audio_dir = ASTER_RTC_DIR_SENDRECV;

    rtc_random_alnum(eng->owner, p->local_ufrag, 8u);
    rtc_random_alnum(eng->owner, p->local_pwd, 24u);
    uint8_t rnd[16];
    (void)rtc_random_bytes(eng->owner, rnd, sizeof(rnd));
    p->ice_tie_breaker = rtc_be64_read(rnd);
    p->local_audio_ssrc = rtc_be32_read(rnd + 8);
    if (p->local_audio_ssrc == 0u) p->local_audio_ssrc = 0x41535452u;
    p->rtp_seq = rtc_be16_read(rnd + 12);
    p->rtp_ts = rtc_be32_read(rnd + 12);

    AsterStatus st = rtc_dtls_init(&p->dtls, eng->owner);
    if (st != ASTER_OK) {
        aster_free(eng->owner, p);
        return st;
    }

    st = udp->open(udp->context, eng->owner, 0u, &p->udp_sock, &p->local_addr);
    if (st != ASTER_OK) {
        rtc_dtls_destroy(&p->dtls);
        aster_free(eng->owner, p);
        return st;
    }

    /* Parse optional STUN servers from config->ice_servers */
    if (config && config->ice_servers) {
        for (size_t i = 0; i < config->ice_server_count && p->stun_server_count < RTC_MAX_ICE_SERVERS; ++i) {
            for (size_t j = 0; j < config->ice_servers[i].url_count && p->stun_server_count < RTC_MAX_ICE_SERVERS; ++j) {
                AsterUdpAddr addr;
                bool ok = false;
                parse_stun_url(udp, config->ice_servers[i].urls[j], &addr, &ok);
                if (ok) p->stun_servers[p->stun_server_count++] = addr;
            }
        }
    }

    eng->peers[slot] = p;
    ensure_tick_timer(eng);
    *out_peer = (AsterRtcPeer *)p;
    return ASTER_OK;
}

static void builtin_peer_close(void *ctx, AsterRtcPeer *peer)
{
    RtcBuiltinEngine *eng = (RtcBuiltinEngine *)ctx;
    RtcBuiltinPeer *p = (RtcBuiltinPeer *)peer;
    if (!eng || !p || p->closed) return;
    p->closed = true;

    if (p->remote_stream_id[0]) {
        (void)aster_media_live_stream_unregister(eng->owner, p->remote_stream_id);
        p->remote_stream_id[0] = '\0';
    }
    if (p->audio) {
        rtc_audio_destroy(p->audio);
        p->audio = NULL;
    }
    if (p->sctp_started) {
        rtc_sctp_destroy(&p->sctp);
        p->sctp_started = false;
    }
    rtc_srtp_reset(&p->srtp);
    rtc_dtls_destroy(&p->dtls);

    const AsterUdpTransport *udp = aster_udp_get(eng->owner);
    if (udp && udp->close && p->udp_sock) {
        udp->close(udp->context, p->udp_sock);
        p->udp_sock = NULL;
    }
    /* Release active peer slot immediately on close() so repeated calls never hit RTC_MAX_PEERS before JS GC */
    for (size_t i = 0; i < RTC_MAX_PEERS; ++i) {
        if (eng->peers[i] == p) { eng->peers[i] = NULL; break; }
    }
}

static void builtin_peer_destroy(void *ctx, AsterRtcPeer *peer)
{
    RtcBuiltinEngine *eng = (RtcBuiltinEngine *)ctx;
    RtcBuiltinPeer *p = (RtcBuiltinPeer *)peer;
    if (!eng || !p) return;
    builtin_peer_close(ctx, peer);
    for (size_t i = 0; i < p->dc_count; ++i) {
        if (p->dcs[i]) {
            p->dcs[i]->peer = NULL;
            p->dcs[i]->sctp_ch = NULL;
        }
    }
    for (size_t i = 0; i < RTC_MAX_PEERS; ++i) {
        if (eng->peers[i] == p) { eng->peers[i] = NULL; break; }
    }
    aster_free(eng->owner, p);
}

static void emit_async_sdp(RtcBuiltinPeer *p, uint64_t req_id, AsterRtcSdpType type,
                           const char *sdp, size_t len)
{
    AsterRtcEvent ev;
    memset(&ev, 0, sizeof(ev));
    ev.kind = ASTER_RTC_EVT_ASYNC_RESULT;
    ev.peer_id = p->peer_id;
    ev.req_id = req_id;
    ev.status = ASTER_OK;
    ev.state = (int32_t)type;
    ev.str1 = sdp;
    ev.str1_len = len;
    emit_ev(p->eng, &ev);
}

static void emit_async_ok(RtcBuiltinPeer *p, uint64_t req_id)
{
    AsterRtcEvent ev;
    memset(&ev, 0, sizeof(ev));
    ev.kind = ASTER_RTC_EVT_ASYNC_RESULT;
    ev.peer_id = p->peer_id;
    ev.req_id = req_id;
    ev.status = ASTER_OK;
    emit_ev(p->eng, &ev);
}

static AsterStatus builtin_create_offer(void *ctx, AsterRtcPeer *peer, uint64_t req_id, bool ice_restart)
{
    (void)ctx;
    RtcBuiltinPeer *p = (RtcBuiltinPeer *)peer;
    if (!p || p->closed) return ASTER_CLOSED;
    if (ice_restart) {
        rtc_random_alnum(p->eng->owner, p->local_ufrag, 8u);
        rtc_random_alnum(p->eng->owner, p->local_pwd, 24u);
    }
    p->is_offerer = true;
    /* Ensure host candidate is registered before SDP generation */
    if (p->local_cand_count == 0u && p->local_addr.port > 0u) {
        add_local_candidate(p, &p->local_addr, RTC_CAND_HOST);
    }
    char sdp[RTC_SDP_MAX_LEN];
    size_t n = build_local_sdp_str(p, RTC_DTLS_ROLE_ACTPASS, sdp, sizeof(sdp));
    emit_async_sdp(p, req_id, ASTER_RTC_SDP_OFFER, sdp, n);
    return ASTER_OK;
}

static AsterStatus builtin_create_answer(void *ctx, AsterRtcPeer *peer, uint64_t req_id)
{
    (void)ctx;
    RtcBuiltinPeer *p = (RtcBuiltinPeer *)peer;
    if (!p || p->closed) return ASTER_CLOSED;
    p->is_offerer = false;
    if (p->local_cand_count == 0u && p->local_addr.port > 0u) {
        add_local_candidate(p, &p->local_addr, RTC_CAND_HOST);
    }
    RtcDtlsRole ans_role = (p->remote_sdp.setup == RTC_DTLS_ROLE_ACTIVE)
                           ? RTC_DTLS_ROLE_PASSIVE : RTC_DTLS_ROLE_ACTIVE;
    char sdp[RTC_SDP_MAX_LEN];
    size_t n = build_local_sdp_str(p, ans_role, sdp, sizeof(sdp));
    emit_async_sdp(p, req_id, ASTER_RTC_SDP_ANSWER, sdp, n);
    return ASTER_OK;
}

static AsterStatus builtin_set_local_desc(void *ctx, AsterRtcPeer *peer, uint64_t req_id,
                                          const AsterRtcSdp *desc)
{
    (void)ctx;
    RtcBuiltinPeer *p = (RtcBuiltinPeer *)peer;
    if (!p || p->closed || !desc) return ASTER_INVALID;
    p->has_local_sdp = true;
    p->local_sdp_type = desc->type;
    p->is_offerer = (desc->type == ASTER_RTC_SDP_OFFER);

    if (desc->type == ASTER_RTC_SDP_OFFER) set_sig_state(p, ASTER_RTC_SIG_HAVE_LOCAL_OFFER);
    else if (desc->type == ASTER_RTC_SDP_ANSWER) set_sig_state(p, ASTER_RTC_SIG_STABLE);

    emit_async_ok(p, req_id);

    /* Begin ICE gathering */
    if (!p->gather_complete) {
        p->gather_start_ns = aster_now_ns(p->eng->owner);
        p->gather_state = ASTER_RTC_ICE_GATHER_GATHERING;
        emit_state(p, ASTER_RTC_EVT_ICE_GATHERING_STATE, (int32_t)ASTER_RTC_ICE_GATHER_GATHERING, NULL);
        if (p->local_cand_count == 0u && p->local_addr.port > 0u) {
            add_local_candidate(p, &p->local_addr, RTC_CAND_HOST);
        }
        if (p->stun_server_count == 0u) {
            finish_ice_gathering(p);
        }
    }
    return ASTER_OK;
}

static AsterStatus builtin_set_remote_desc(void *ctx, AsterRtcPeer *peer, uint64_t req_id,
                                           const AsterRtcSdp *desc)
{
    (void)ctx;
    RtcBuiltinPeer *p = (RtcBuiltinPeer *)peer;
    if (!p || p->closed || !desc || !desc->sdp) return ASTER_INVALID;

    if (!rtc_sdp_parse(desc->sdp, desc->sdp_len, &p->remote_sdp)) {
        AsterRtcEvent ev;
        memset(&ev, 0, sizeof(ev));
        ev.kind = ASTER_RTC_EVT_ASYNC_RESULT;
        ev.peer_id = p->peer_id;
        ev.req_id = req_id;
        ev.status = ASTER_CORRUPT;
        ev.str1 = "InvalidAccessError";
        ev.str2 = "Failed to parse remote SDP";
        emit_ev(p->eng, &ev);
        return ASTER_OK;
    }

    p->has_remote_sdp = true;
    if (desc->type == ASTER_RTC_SDP_OFFER) set_sig_state(p, ASTER_RTC_SIG_HAVE_REMOTE_OFFER);
    else if (desc->type == ASTER_RTC_SDP_ANSWER) set_sig_state(p, ASTER_RTC_SIG_STABLE);

    emit_async_ok(p, req_id);

    /* Immediately start ICE connectivity checks if remote candidates are present */
    if (p->remote_sdp.candidate_count > 0u) {
        p->last_ice_check_ns = 0u;
        send_ice_checks(p, aster_now_ns(p->eng->owner));
    }
    return ASTER_OK;
}

static AsterStatus builtin_add_ice_candidate(void *ctx, AsterRtcPeer *peer, uint64_t req_id,
                                             const AsterRtcIceCandidate *cand)
{
    (void)ctx;
    RtcBuiltinPeer *p = (RtcBuiltinPeer *)peer;
    if (!p || p->closed) return ASTER_CLOSED;
    if (cand && cand->candidate && cand->candidate[0]) {
        RtcCandidate rc;
        if (rtc_sdp_parse_candidate_attr(cand->candidate, &rc) &&
            p->remote_sdp.candidate_count < RTC_MAX_CANDIDATES) {
            bool dup = false;
            for (size_t i = 0; i < p->remote_sdp.candidate_count; ++i) {
                if (rtc_udp_addr_equal(&p->remote_sdp.candidates[i].addr, &rc.addr)) { dup = true; break; }
            }
            if (!dup) {
                p->remote_sdp.candidates[p->remote_sdp.candidate_count++] = rc;
                p->last_ice_check_ns = 0u;
            }
        }
    }
    emit_async_ok(p, req_id);
    return ASTER_OK;
}

static AsterStatus builtin_add_track(void *ctx, AsterRtcPeer *peer, const char *track_id,
                                     const char *stream_id, const char *kind,
                                     char *out_mid, size_t out_mid_cap)
{
    (void)ctx; (void)track_id; (void)stream_id;
    RtcBuiltinPeer *p = (RtcBuiltinPeer *)peer;
    if (!p || !kind) return ASTER_INVALID;
    if (strcmp(kind, "audio") == 0) {
        p->has_local_audio = true;
        p->audio_dir = ASTER_RTC_DIR_SENDRECV;
        if (out_mid && out_mid_cap > 1u) snprintf(out_mid, out_mid_cap, "0");
    } else if (out_mid && out_mid_cap > 1u) {
        snprintf(out_mid, out_mid_cap, "2");
    }
    return ASTER_OK;
}

static AsterStatus builtin_add_transceiver(void *ctx, AsterRtcPeer *peer, const char *kind,
                                           AsterRtcDirection direction, const char *track_id,
                                           const char *stream_id, char *out_mid, size_t out_mid_cap)
{
    (void)ctx; (void)track_id; (void)stream_id;
    RtcBuiltinPeer *p = (RtcBuiltinPeer *)peer;
    if (!p || !kind) return ASTER_INVALID;
    if (strcmp(kind, "audio") == 0) {
        p->has_local_audio = true;
        p->audio_dir = direction;
        if (out_mid && out_mid_cap > 1u) snprintf(out_mid, out_mid_cap, "0");
    } else if (out_mid && out_mid_cap > 1u) {
        snprintf(out_mid, out_mid_cap, "2");
    }
    return ASTER_OK;
}

static AsterStatus builtin_set_transceiver_dir(void *ctx, AsterRtcPeer *peer,
                                               const char *mid, AsterRtcDirection direction)
{
    (void)ctx; (void)mid;
    RtcBuiltinPeer *p = (RtcBuiltinPeer *)peer;
    if (!p) return ASTER_INVALID;
    p->audio_dir = direction;
    return ASTER_OK;
}

static AsterStatus builtin_get_stats(void *ctx, AsterRtcPeer *peer, uint64_t req_id, const char *track_id)
{
    (void)ctx; (void)track_id;
    RtcBuiltinPeer *p = (RtcBuiltinPeer *)peer;
    if (!p) return ASTER_INVALID;
    char json[512];
    double ts = (double)(aster_now_ns(p->eng->owner) / UINT64_C(1000000));
    uint64_t decoded = rtc_audio_decoded_frames(p->audio);
    uint64_t lost = rtc_audio_lost_packets(p->audio);
    uint64_t plc = rtc_audio_plc_frames(p->audio);
    int n = snprintf(json, sizeof(json),
                     "[{\"id\":\"transport-0\",\"type\":\"transport\",\"timestamp\":%.1f,"
                     "\"packetsSent\":%llu,\"packetsReceived\":%llu,"
                     "\"bytesSent\":%llu,\"bytesReceived\":%llu,"
                     "\"dtlsState\":\"%s\",\"iceState\":\"%s\"},"
                     "{\"id\":\"inbound-audio-0\",\"type\":\"inbound-rtp\",\"kind\":\"audio\","
                     "\"timestamp\":%.1f,\"decodedFrames\":%llu,\"packetsLost\":%llu,\"plcFrames\":%llu}]",
                     ts,
                     (unsigned long long)p->packets_sent,
                     (unsigned long long)p->packets_recv,
                     (unsigned long long)p->bytes_sent,
                     (unsigned long long)p->bytes_recv,
                     p->dtls.handshake_done ? "connected" : "connecting",
                     p->ice_connected ? "connected" : "checking",
                     ts,
                     (unsigned long long)decoded,
                     (unsigned long long)lost,
                     (unsigned long long)plc);
    AsterRtcEvent ev;
    memset(&ev, 0, sizeof(ev));
    ev.kind = ASTER_RTC_EVT_ASYNC_RESULT;
    ev.peer_id = p->peer_id;
    ev.req_id = req_id;
    ev.status = ASTER_OK;
    ev.str1 = json;
    ev.str1_len = (n > 0) ? (size_t)n : 0u;
    emit_ev(p->eng, &ev);
    return ASTER_OK;
}

static AsterStatus builtin_dc_create(void *ctx, AsterRtcPeer *peer, uint64_t dc_id,
                                     const AsterRtcDataChannelInit *init,
                                     AsterRtcDataChannel **out_dc)
{
    RtcBuiltinEngine *eng = (RtcBuiltinEngine *)ctx;
    RtcBuiltinPeer *p = (RtcBuiltinPeer *)peer;
    if (!eng || !p || !init || !out_dc || p->dc_count >= RTC_MAX_CHANNELS) return ASTER_INVALID;

    RtcBuiltinDc *dc = (RtcBuiltinDc *)aster_allocate(eng->owner, sizeof(*dc));
    if (!dc) return ASTER_NOMEM;
    memset(dc, 0, sizeof(*dc));
    dc->peer = p;
    dc->dc_id = dc_id;
    dc->init_copy = *init;
    if (init->label) snprintf(dc->label, sizeof(dc->label), "%s", init->label);
    if (init->protocol) snprintf(dc->protocol, sizeof(dc->protocol), "%s", init->protocol);
    dc->init_copy.label = dc->label;
    dc->init_copy.protocol = dc->protocol;

    p->has_local_dc = true;
    p->dcs[p->dc_count++] = dc;
    if (p->sctp_started && p->sctp.state == RTC_SCTP_ESTABLISHED) {
        dc->sctp_ch = rtc_sctp_create_channel(&p->sctp, dc->dc_id, &dc->init_copy);
    }
    *out_dc = (AsterRtcDataChannel *)dc;
    return ASTER_OK;
}

static AsterStatus builtin_dc_send(void *ctx, AsterRtcDataChannel *dc_h, bool binary,
                                   const uint8_t *data, size_t len)
{
    (void)ctx;
    RtcBuiltinDc *dc = (RtcBuiltinDc *)dc_h;
    if (!dc || dc->closed || !dc->peer || !dc->sctp_ch) return ASTER_INVALID;
    return rtc_sctp_send_data(&dc->peer->sctp, dc->sctp_ch, binary, data, len);
}

static AsterStatus builtin_dc_close(void *ctx, AsterRtcDataChannel *dc_h)
{
    (void)ctx;
    RtcBuiltinDc *dc = (RtcBuiltinDc *)dc_h;
    if (!dc || dc->closed) return ASTER_OK;
    dc->closed = true;
    if (dc->peer && dc->sctp_ch) {
        rtc_sctp_close_channel(&dc->peer->sctp, dc->sctp_ch);
        dc->sctp_ch = NULL;
    }
    return ASTER_OK;
}

static void builtin_dc_destroy(void *ctx, AsterRtcDataChannel *dc_h)
{
    RtcBuiltinEngine *eng = (RtcBuiltinEngine *)ctx;
    RtcBuiltinDc *dc = (RtcBuiltinDc *)dc_h;
    if (!eng || !dc) return;
    if (dc->peer) {
        for (size_t i = 0; i < dc->peer->dc_count; ++i) {
            if (dc->peer->dcs[i] == dc) {
                dc->peer->dcs[i] = dc->peer->dcs[--dc->peer->dc_count];
                break;
            }
        }
    }
    aster_free(eng->owner, dc);
}

static size_t builtin_dc_buffered_amount(void *ctx, AsterRtcDataChannel *dc_h)
{
    (void)ctx;
    RtcBuiltinDc *dc = (RtcBuiltinDc *)dc_h;
    if (!dc || dc->closed || !dc->peer || !dc->sctp_ch) return 0u;
    return rtc_sctp_buffered_amount(&dc->peer->sctp, dc->sctp_ch);
}

AsterStatus aster_rtc_builtin_get_engine(Aster *owner, AsterRtcEngine *out_engine)
{
    if (!owner || !out_engine) return ASTER_INVALID;
    RtcBuiltinEngine *eng = (RtcBuiltinEngine *)aster_allocate(owner, sizeof(*eng));
    if (!eng) return ASTER_NOMEM;
    memset(eng, 0, sizeof(*eng));
    eng->owner = owner;

    memset(out_engine, 0, sizeof(*out_engine));
    out_engine->struct_size = sizeof(*out_engine);
    out_engine->abi_version = ASTER_RTC_ABI_VERSION;
    out_engine->name = "aster-builtin-rtc";
    out_engine->context = eng;
    out_engine->caps = ASTER_RTC_CAP_AUDIO | ASTER_RTC_CAP_DATA_CHANNEL |
                       ASTER_RTC_CAP_ICE_RESTART | ASTER_RTC_CAP_STATS;
    out_engine->init = builtin_init;
    out_engine->shutdown = builtin_shutdown;
    out_engine->get_capabilities = builtin_get_capabilities;
    out_engine->peer_create = builtin_peer_create;
    out_engine->peer_close = builtin_peer_close;
    out_engine->peer_destroy = builtin_peer_destroy;
    out_engine->create_offer = builtin_create_offer;
    out_engine->create_answer = builtin_create_answer;
    out_engine->set_local_description = builtin_set_local_desc;
    out_engine->set_remote_description = builtin_set_remote_desc;
    out_engine->add_ice_candidate = builtin_add_ice_candidate;
    out_engine->add_track = builtin_add_track;
    out_engine->add_transceiver = builtin_add_transceiver;
    out_engine->set_transceiver_direction = builtin_set_transceiver_dir;
    out_engine->get_stats = builtin_get_stats;
    out_engine->dc_create = builtin_dc_create;
    out_engine->dc_send = builtin_dc_send;
    out_engine->dc_close = builtin_dc_close;
    out_engine->dc_destroy = builtin_dc_destroy;
    out_engine->dc_buffered_amount = builtin_dc_buffered_amount;
    return ASTER_OK;
}
