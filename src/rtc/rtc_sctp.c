/*
 * Aster | A S T E R
 * Portable C11 Lightweight SCTP-over-DTLS (RFC 4960) + DCEP (RFC 8832) | 2026-12-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 */
#include "rtc_stack.h"
#include <string.h>

enum {
    SCTP_CHUNK_DATA          = 0,
    SCTP_CHUNK_INIT          = 1,
    SCTP_CHUNK_INIT_ACK      = 2,
    SCTP_CHUNK_SACK          = 3,
    SCTP_CHUNK_HEARTBEAT     = 4,
    SCTP_CHUNK_HEARTBEAT_ACK = 5,
    SCTP_CHUNK_ABORT         = 6,
    SCTP_CHUNK_SHUTDOWN      = 7,
    SCTP_CHUNK_SHUTDOWN_ACK  = 8,
    SCTP_CHUNK_COOKIE_ECHO   = 10,
    SCTP_CHUNK_COOKIE_ACK    = 11,
    SCTP_CHUNK_SHUTDOWN_COMP = 14,

    SCTP_PARAM_STATE_COOKIE  = 7,

    SCTP_DATA_FLAG_E         = 0x01u,
    SCTP_DATA_FLAG_B         = 0x02u,
    SCTP_DATA_FLAG_U         = 0x04u,

    DCEP_PPID_CONTROL        = 50u,
    DCEP_PPID_STRING         = 51u,
    DCEP_PPID_BINARY         = 53u,
    DCEP_PPID_STRING_EMPTY   = 56u,
    DCEP_PPID_BINARY_EMPTY   = 57u,

    DCEP_MSG_ACK             = 0x02u,
    DCEP_MSG_OPEN            = 0x03u
};

static inline bool tsn_le(uint32_t a, uint32_t b)
{
    return (int32_t)(a - b) <= 0;
}

static void sctp_send_raw(RtcSctp *s, uint32_t vtag, const uint8_t *chunks, size_t chunks_len)
{
    if (!s || !s->cb.send_packet || 12u + chunks_len > RTC_MAX_DATAGRAM) return;
    uint8_t pkt[RTC_MAX_DATAGRAM];
    rtc_be16_write(pkt + 0, s->local_port);
    rtc_be16_write(pkt + 2, s->remote_port);
    rtc_be32_write(pkt + 4, vtag);
    rtc_be32_write(pkt + 8, 0u);
    if (chunks_len > 0u) memcpy(pkt + 12, chunks, chunks_len);
    /* RFC 4960 / RFC 3309: CRC-32C stored in little-endian byte order! */
    uint32_t crc = rtc_crc32c(pkt, 12u + chunks_len);
    pkt[8]  = (uint8_t)(crc & 0xFFu);
    pkt[9]  = (uint8_t)((crc >> 8) & 0xFFu);
    pkt[10] = (uint8_t)((crc >> 16) & 0xFFu);
    pkt[11] = (uint8_t)((crc >> 24) & 0xFFu);
    (void)s->cb.send_packet(s->cb_ctx, pkt, 12u + chunks_len);
}

static void sctp_send_init(RtcSctp *s)
{
    uint8_t chunk[20];
    chunk[0] = SCTP_CHUNK_INIT;
    chunk[1] = 0u;
    rtc_be16_write(chunk + 2, 20u);
    rtc_be32_write(chunk + 4, s->local_vtag);
    rtc_be32_write(chunk + 8, 131072u); /* a_rwnd */
    rtc_be16_write(chunk + 12, 64u);    /* OS */
    rtc_be16_write(chunk + 14, 64u);    /* MIS */
    rtc_be32_write(chunk + 16, s->next_tsn);
    sctp_send_raw(s, 0u, chunk, sizeof(chunk));
}

static void sctp_send_init_ack(RtcSctp *s)
{
    uint8_t chunk[32];
    chunk[0] = SCTP_CHUNK_INIT_ACK;
    chunk[1] = 0u;
    rtc_be16_write(chunk + 2, 32u);
    rtc_be32_write(chunk + 4, s->local_vtag);
    rtc_be32_write(chunk + 8, 131072u);
    rtc_be16_write(chunk + 12, 64u);
    rtc_be16_write(chunk + 14, 64u);
    rtc_be32_write(chunk + 16, s->next_tsn);
    /* State Cookie parameter (type 7, len 12, 8-byte cookie) */
    rtc_be16_write(chunk + 20, SCTP_PARAM_STATE_COOKIE);
    rtc_be16_write(chunk + 22, 12u);
    rtc_be32_write(chunk + 24, s->local_vtag);
    rtc_be32_write(chunk + 28, s->remote_vtag);
    sctp_send_raw(s, s->remote_vtag, chunk, sizeof(chunk));
}

static void sctp_send_cookie_echo(RtcSctp *s)
{
    if (s->cookie_len == 0u || 4u + s->cookie_len > 1032u) return;
    uint8_t chunk[1036];
    memset(chunk, 0, sizeof(chunk));
    chunk[0] = SCTP_CHUNK_COOKIE_ECHO;
    chunk[1] = 0u;
    rtc_be16_write(chunk + 2, (uint16_t)(4u + s->cookie_len));
    memcpy(chunk + 4, s->cookie_buf, s->cookie_len);
    size_t padded = (4u + s->cookie_len + 3u) & ~3u;
    sctp_send_raw(s, s->remote_vtag, chunk, padded);
}

static void sctp_send_cookie_ack(RtcSctp *s)
{
    uint8_t chunk[4] = { SCTP_CHUNK_COOKIE_ACK, 0u, 0u, 4u };
    sctp_send_raw(s, s->remote_vtag, chunk, sizeof(chunk));
}

static void sctp_send_sack(RtcSctp *s)
{
    uint8_t chunk[16];
    chunk[0] = SCTP_CHUNK_SACK;
    chunk[1] = 0u;
    rtc_be16_write(chunk + 2, 16u);
    rtc_be32_write(chunk + 4, s->peer_cum_tsn);
    rtc_be32_write(chunk + 8, 131072u);
    rtc_be16_write(chunk + 12, 0u);
    rtc_be16_write(chunk + 14, 0u);
    sctp_send_raw(s, s->remote_vtag, chunk, sizeof(chunk));
}

static void sctp_transmit_data_chunk(RtcSctp *s, const RtcSctpTxChunk *tx)
{
    uint8_t buf[RTC_MAX_DATAGRAM];
    size_t chunk_len = 16u + tx->len;
    size_t padded = (chunk_len + 3u) & ~3u;
    if (padded + 12u > sizeof(buf)) return;
    buf[0] = SCTP_CHUNK_DATA;
    buf[1] = tx->flags;
    rtc_be16_write(buf + 2, (uint16_t)chunk_len);
    rtc_be32_write(buf + 4, tx->tsn);
    rtc_be16_write(buf + 8, tx->stream_id);
    rtc_be16_write(buf + 10, tx->ssn);
    rtc_be32_write(buf + 12, tx->ppid);
    if (tx->len > 0u && tx->payload) memcpy(buf + 16, tx->payload, tx->len);
    if (padded > chunk_len) memset(buf + chunk_len, 0, padded - chunk_len);
    sctp_send_raw(s, s->remote_vtag, buf, padded);
}

static AsterStatus sctp_queue_chunk(RtcSctp *s, uint16_t stream_id, uint16_t ssn,
                                    uint32_t ppid, uint8_t flags,
                                    const uint8_t *payload, size_t len)
{
    RtcSctpTxChunk *slot = NULL;
    for (size_t i = 0; i < RTC_SCTP_TX_QUEUE; ++i) {
        if (!s->tx_queue[i].used) { slot = &s->tx_queue[i]; break; }
    }
    if (!slot) return ASTER_BUSY;

    uint8_t *copy = NULL;
    if (len > 0u) {
        copy = (uint8_t *)aster_allocate(s->owner, len);
        if (!copy) return ASTER_NOMEM;
        memcpy(copy, payload, len);
    }

    slot->used = true;
    slot->tsn = s->next_tsn++;
    slot->stream_id = stream_id;
    slot->ssn = ssn;
    slot->ppid = ppid;
    slot->flags = flags;
    slot->payload = copy;
    slot->len = len;
    slot->last_sent_ns = aster_now_ns(s->owner);
    slot->retries = 0u;

    sctp_transmit_data_chunk(s, slot);
    return ASTER_OK;
}

static void sctp_send_dcep_open(RtcSctp *s, RtcSctpChannel *ch)
{
    size_t label_len = strlen(ch->label);
    size_t proto_len = strlen(ch->protocol);
    uint8_t buf[256];
    if (12u + label_len + proto_len > sizeof(buf)) return;
    buf[0] = DCEP_MSG_OPEN;
    buf[1] = ch->ordered ? 0x00u : 0x80u; /* DATA_CHANNEL_RELIABLE / UNORDERED */
    rtc_be16_write(buf + 2, 0u);          /* priority */
    rtc_be32_write(buf + 4, 0u);          /* reliability parameter */
    rtc_be16_write(buf + 8, (uint16_t)label_len);
    rtc_be16_write(buf + 10, (uint16_t)proto_len);
    if (label_len > 0u) memcpy(buf + 12, ch->label, label_len);
    if (proto_len > 0u) memcpy(buf + 12 + label_len, ch->protocol, proto_len);

    uint16_t ssn = ch->next_ssn++;
    if (sctp_queue_chunk(s, ch->stream_id, ssn, DCEP_PPID_CONTROL,
                         SCTP_DATA_FLAG_B | SCTP_DATA_FLAG_E,
                         buf, 12u + label_len + proto_len) == ASTER_OK) {
        ch->open_sent = true;
    }
}

static void sctp_send_dcep_ack(RtcSctp *s, RtcSctpChannel *ch)
{
    uint8_t ack = DCEP_MSG_ACK;
    uint16_t ssn = ch->next_ssn++;
    (void)sctp_queue_chunk(s, ch->stream_id, ssn, DCEP_PPID_CONTROL,
                           SCTP_DATA_FLAG_B | SCTP_DATA_FLAG_E, &ack, 1u);
}

static void sctp_on_established_internal(RtcSctp *s)
{
    if (s->state == RTC_SCTP_ESTABLISHED) return;
    s->state = RTC_SCTP_ESTABLISHED;
    if (s->cb.on_established) s->cb.on_established(s->cb_ctx);
    for (size_t i = 0; i < RTC_MAX_CHANNELS; ++i) {
        RtcSctpChannel *ch = &s->channels[i];
        if (ch->used && !ch->is_remote && !ch->open_sent) {
            sctp_send_dcep_open(s, ch);
        }
    }
}

static RtcSctpChannel *find_channel_by_stream(RtcSctp *s, uint16_t stream_id)
{
    for (size_t i = 0; i < RTC_MAX_CHANNELS; ++i) {
        if (s->channels[i].used && s->channels[i].stream_id == stream_id) {
            return &s->channels[i];
        }
    }
    return NULL;
}

static void deliver_complete_message(RtcSctp *s, uint16_t stream_id, uint32_t ppid,
                                     const uint8_t *payload, size_t len)
{
    if (ppid == DCEP_PPID_CONTROL) {
        if (len >= 1u && payload[0] == DCEP_MSG_OPEN && len >= 12u) {
            uint8_t ch_type = payload[1];
            uint16_t llen = rtc_be16_read(payload + 8);
            uint16_t plen = rtc_be16_read(payload + 10);
            if (12u + (size_t)llen + (size_t)plen > len) return;

            RtcSctpChannel *ch = find_channel_by_stream(s, stream_id);
            if (!ch) {
                for (size_t i = 0; i < RTC_MAX_CHANNELS; ++i) {
                    if (!s->channels[i].used) { ch = &s->channels[i]; break; }
                }
                if (!ch) return;
                memset(ch, 0, sizeof(*ch));
                ch->used = true;
                ch->is_remote = true;
                ch->stream_id = stream_id;
                ch->ordered = ((ch_type & 0x80u) == 0u);
                size_t cl = llen < sizeof(ch->label) - 1u ? llen : sizeof(ch->label) - 1u;
                size_t cp = plen < sizeof(ch->protocol) - 1u ? plen : sizeof(ch->protocol) - 1u;
                if (cl > 0u) memcpy(ch->label, payload + 12, cl);
                if (cp > 0u) memcpy(ch->protocol, payload + 12 + llen, cp);
                ch->is_open = true;
                sctp_send_dcep_ack(s, ch);
                if (s->cb.on_remote_channel) s->cb.on_remote_channel(s->cb_ctx, ch);
            } else {
                sctp_send_dcep_ack(s, ch);
            }
        } else if (len >= 1u && payload[0] == DCEP_MSG_ACK) {
            RtcSctpChannel *ch = find_channel_by_stream(s, stream_id);
            if (ch && !ch->is_open) {
                ch->is_open = true;
                if (s->cb.on_channel_open) s->cb.on_channel_open(s->cb_ctx, ch);
            }
        }
        return;
    }

    RtcSctpChannel *ch = find_channel_by_stream(s, stream_id);
    if (!ch) return;
    if (!ch->is_open) {
        ch->is_open = true;
        if (s->cb.on_channel_open) s->cb.on_channel_open(s->cb_ctx, ch);
    }

    if (ppid == DCEP_PPID_STRING || ppid == DCEP_PPID_STRING_EMPTY) {
        size_t out_len = (ppid == DCEP_PPID_STRING_EMPTY) ? 0u : len;
        if (s->cb.on_channel_message) {
            s->cb.on_channel_message(s->cb_ctx, ch, false, payload, out_len);
        }
    } else if (ppid == DCEP_PPID_BINARY || ppid == DCEP_PPID_BINARY_EMPTY) {
        size_t out_len = (ppid == DCEP_PPID_BINARY_EMPTY) ? 0u : len;
        if (s->cb.on_channel_message) {
            s->cb.on_channel_message(s->cb_ctx, ch, true, payload, out_len);
        }
    }
}

static void handle_data_chunk(RtcSctp *s, uint8_t flags, const uint8_t *body, size_t body_len)
{
    if (body_len < 12u) return;
    uint32_t tsn = rtc_be32_read(body + 0);
    uint16_t stream_id = rtc_be16_read(body + 4);
    uint32_t ppid = rtc_be32_read(body + 8);
    const uint8_t *payload = body + 12;
    size_t plen = body_len - 12u;

    bool dup = false;
    if (!s->has_peer_tsn) {
        s->peer_cum_tsn = tsn;
        s->has_peer_tsn = true;
    } else if (tsn_le(tsn, s->peer_cum_tsn)) {
        dup = true;
    } else {
        s->peer_cum_tsn = tsn;
    }
    sctp_send_sack(s);
    if (dup) return;

    bool is_b = (flags & SCTP_DATA_FLAG_B) != 0u;
    bool is_e = (flags & SCTP_DATA_FLAG_E) != 0u;

    if (is_b && is_e) {
        deliver_complete_message(s, stream_id, ppid, payload, plen);
        return;
    }

    RtcSctpChannel *ch = find_channel_by_stream(s, stream_id);
    if (!ch) return;

    if (is_b) {
        ch->reasm_len = 0u;
        ch->reasm_ppid = ppid;
        ch->reasm_active = true;
    }
    if (!ch->reasm_active) return;

    if (ch->reasm_len + plen > RTC_SCTP_MAX_MSG) {
        ch->reasm_active = false;
        ch->reasm_len = 0u;
        return;
    }
    if (ch->reasm_len + plen > ch->reasm_cap) {
        size_t new_cap = ch->reasm_cap ? ch->reasm_cap * 2u : 2048u;
        while (new_cap < ch->reasm_len + plen) new_cap *= 2u;
        if (new_cap > RTC_SCTP_MAX_MSG) new_cap = RTC_SCTP_MAX_MSG;
        uint8_t *nb = (uint8_t *)aster_allocate(s->owner, new_cap);
        if (!nb) {
            ch->reasm_active = false;
            ch->reasm_len = 0u;
            return;
        }
        if (ch->reasm_buf && ch->reasm_len > 0u) memcpy(nb, ch->reasm_buf, ch->reasm_len);
        if (ch->reasm_buf) aster_free(s->owner, ch->reasm_buf);
        ch->reasm_buf = nb;
        ch->reasm_cap = new_cap;
    }
    if (plen > 0u) {
        memcpy(ch->reasm_buf + ch->reasm_len, payload, plen);
        ch->reasm_len += plen;
    }
    if (is_e) {
        ch->reasm_active = false;
        deliver_complete_message(s, stream_id, ch->reasm_ppid, ch->reasm_buf, ch->reasm_len);
        ch->reasm_len = 0u;
    }
}

void rtc_sctp_init(RtcSctp *s, Aster *owner, bool is_client,
                   uint16_t local_port, uint16_t remote_port,
                   RtcSctpCallbacks cb, void *cb_ctx)
{
    if (!s) return;
    memset(s, 0, sizeof(*s));
    s->owner = owner;
    s->is_client = is_client;
    s->local_port = local_port ? local_port : 5000u;
    s->remote_port = remote_port ? remote_port : 5000u;
    s->cb = cb;
    s->cb_ctx = cb_ctx;

    uint8_t rnd[8];
    (void)rtc_random_bytes(owner, rnd, sizeof(rnd));
    s->local_vtag = rtc_be32_read(rnd);
    if (s->local_vtag == 0u) s->local_vtag = 0x13572468u;
    s->next_tsn = rtc_be32_read(rnd + 4);
    /* RFC 8832: DTLS client uses even stream IDs (0, 2, ...), server uses odd (1, 3, ...). */
    s->next_local_stream = is_client ? 0u : 1u;
}

void rtc_sctp_destroy(RtcSctp *s)
{
    if (!s) return;
    for (size_t i = 0; i < RTC_MAX_CHANNELS; ++i) {
        if (s->channels[i].reasm_buf) {
            aster_free(s->owner, s->channels[i].reasm_buf);
            s->channels[i].reasm_buf = NULL;
        }
    }
    for (size_t i = 0; i < RTC_SCTP_TX_QUEUE; ++i) {
        if (s->tx_queue[i].payload) {
            aster_free(s->owner, s->tx_queue[i].payload);
            s->tx_queue[i].payload = NULL;
        }
        s->tx_queue[i].used = false;
    }
    s->state = RTC_SCTP_CLOSED;
}

void rtc_sctp_start(RtcSctp *s)
{
    if (!s || s->state != RTC_SCTP_CLOSED) return;
    if (s->is_client) {
        s->state = RTC_SCTP_COOKIE_WAIT;
        s->last_ctrl_ns = aster_now_ns(s->owner);
        s->ctrl_retries = 0u;
        sctp_send_init(s);
    }
}

void rtc_sctp_tick(RtcSctp *s, uint64_t now_ns)
{
    if (!s) return;
    if (s->state == RTC_SCTP_COOKIE_WAIT && now_ns - s->last_ctrl_ns >= UINT64_C(250000000)) {
        if (s->ctrl_retries < 15u) {
            s->last_ctrl_ns = now_ns;
            ++s->ctrl_retries;
            sctp_send_init(s);
        }
    } else if (s->state == RTC_SCTP_COOKIE_ECHO && now_ns - s->last_ctrl_ns >= UINT64_C(250000000)) {
        if (s->ctrl_retries < 15u) {
            s->last_ctrl_ns = now_ns;
            ++s->ctrl_retries;
            sctp_send_cookie_echo(s);
        }
    } else if (s->state == RTC_SCTP_ESTABLISHED) {
        for (size_t i = 0; i < RTC_SCTP_TX_QUEUE; ++i) {
            RtcSctpTxChunk *tx = &s->tx_queue[i];
            if (tx->used && now_ns - tx->last_sent_ns >= UINT64_C(300000000)) {
                if (tx->retries < 8u) {
                    tx->last_sent_ns = now_ns;
                    ++tx->retries;
                    sctp_transmit_data_chunk(s, tx);
                }
            }
        }
    }
}

void rtc_sctp_input(RtcSctp *s, const uint8_t *pkt, size_t len)
{
    if (!s || !pkt || len < 16u) return;

    /* Verify CRC-32C */
    uint8_t hdr[12];
    memcpy(hdr, pkt, 12u);
    uint32_t pkt_crc = (uint32_t)hdr[8] | ((uint32_t)hdr[9] << 8) |
                       ((uint32_t)hdr[10] << 16) | ((uint32_t)hdr[11] << 24);
    uint8_t verify_buf[RTC_MAX_DATAGRAM];
    if (len > sizeof(verify_buf)) return;
    memcpy(verify_buf, pkt, len);
    memset(verify_buf + 8, 0, 4u);
    if (rtc_crc32c(verify_buf, len) != pkt_crc) return;

    size_t pos = 12u;
    while (pos + 4u <= len) {
        uint8_t ctype = pkt[pos];
        uint8_t cflags = pkt[pos + 1];
        uint16_t clen = rtc_be16_read(pkt + pos + 2);
        if (clen < 4u || pos + clen > len) break;
        const uint8_t *body = pkt + pos + 4u;
        size_t body_len = (size_t)clen - 4u;

        switch (ctype) {
        case SCTP_CHUNK_INIT:
            if (s->state != RTC_SCTP_ESTABLISHED && body_len >= 16u) {
                s->remote_vtag = rtc_be32_read(body + 0);
                s->peer_cum_tsn = rtc_be32_read(body + 12) - 1u;
                s->has_peer_tsn = true;
                sctp_send_init_ack(s);
            }
            break;

        case SCTP_CHUNK_INIT_ACK:
            /* RFC 4960 §5.2.3: discard INIT-ACK unless in COOKIE-WAIT (prevents simultaneous-INIT vtag clobber) */
            if (s->state == RTC_SCTP_COOKIE_WAIT && body_len >= 16u) {
                s->remote_vtag = rtc_be32_read(body + 0);
                s->peer_cum_tsn = rtc_be32_read(body + 12) - 1u;
                s->has_peer_tsn = true;
                /* Extract State Cookie parameter */
                size_t p = 16u;
                while (p + 4u <= body_len) {
                    uint16_t ptype = rtc_be16_read(body + p);
                    uint16_t plen = rtc_be16_read(body + p + 2);
                    if (plen < 4u || p + plen > body_len) break;
                    if (ptype == SCTP_PARAM_STATE_COOKIE) {
                        size_t cl = (size_t)plen - 4u;
                        if (cl <= sizeof(s->cookie_buf)) {
                            memcpy(s->cookie_buf, body + p + 4u, cl);
                            s->cookie_len = cl;
                        }
                    }
                    p += ((size_t)plen + 3u) & ~3u;
                }
                s->state = RTC_SCTP_COOKIE_ECHO;
                s->last_ctrl_ns = aster_now_ns(s->owner);
                s->ctrl_retries = 0u;
                sctp_send_cookie_echo(s);
            }
            break;

        case SCTP_CHUNK_COOKIE_ECHO:
            sctp_send_cookie_ack(s);
            sctp_on_established_internal(s);
            break;

        case SCTP_CHUNK_COOKIE_ACK:
            sctp_on_established_internal(s);
            break;

        case SCTP_CHUNK_DATA:
            handle_data_chunk(s, cflags, body, body_len);
            break;

        case SCTP_CHUNK_SACK:
            if (body_len >= 12u) {
                uint32_t cum_ack = rtc_be32_read(body + 0);
                for (size_t i = 0; i < RTC_SCTP_TX_QUEUE; ++i) {
                    RtcSctpTxChunk *tx = &s->tx_queue[i];
                    if (tx->used && tsn_le(tx->tsn, cum_ack)) {
                        if (tx->payload) {
                            aster_free(s->owner, tx->payload);
                            tx->payload = NULL;
                        }
                        tx->used = false;
                    }
                }
            }
            break;

        case SCTP_CHUNK_HEARTBEAT: {
            if (clen <= RTC_MAX_DATAGRAM - 16u) {
                uint8_t ack[RTC_MAX_DATAGRAM];
                size_t padded = ((size_t)clen + 3u) & ~3u;
                memset(ack, 0, padded);
                memcpy(ack, pkt + pos, clen);
                ack[0] = SCTP_CHUNK_HEARTBEAT_ACK;
                sctp_send_raw(s, s->remote_vtag, ack, padded);
            }
            break;
        }

        case SCTP_CHUNK_SHUTDOWN: {
            uint8_t ack[4] = { SCTP_CHUNK_SHUTDOWN_ACK, 0u, 0u, 4u };
            sctp_send_raw(s, s->remote_vtag, ack, sizeof(ack));
            s->state = RTC_SCTP_CLOSED;
            break;
        }

        default:
            break;
        }

        pos += ((size_t)clen + 3u) & ~3u;
    }
}

RtcSctpChannel *rtc_sctp_create_channel(RtcSctp *s, uint64_t dc_id,
                                        const AsterRtcDataChannelInit *init)
{
    if (!s || !init) return NULL;
    RtcSctpChannel *ch = NULL;
    for (size_t i = 0; i < RTC_MAX_CHANNELS; ++i) {
        if (!s->channels[i].used) { ch = &s->channels[i]; break; }
    }
    if (!ch) return NULL;
    memset(ch, 0, sizeof(*ch));
    ch->used = true;
    ch->dc_id = dc_id;
    ch->ordered = init->ordered;
    ch->is_remote = false;
    if (init->id >= 0) {
        ch->stream_id = (uint16_t)init->id;
    } else {
        ch->stream_id = s->next_local_stream;
        s->next_local_stream = (uint16_t)(s->next_local_stream + 2u);
    }
    if (init->label) {
        size_t n = strlen(init->label);
        if (n >= sizeof(ch->label)) n = sizeof(ch->label) - 1u;
        memcpy(ch->label, init->label, n);
    }
    if (init->protocol) {
        size_t n = strlen(init->protocol);
        if (n >= sizeof(ch->protocol)) n = sizeof(ch->protocol) - 1u;
        memcpy(ch->protocol, init->protocol, n);
    }
    if (s->state == RTC_SCTP_ESTABLISHED) {
        sctp_send_dcep_open(s, ch);
    }
    return ch;
}

AsterStatus rtc_sctp_send_data(RtcSctp *s, RtcSctpChannel *ch,
                               bool binary, const uint8_t *data, size_t len)
{
    if (!s || !ch || !ch->used || s->state != RTC_SCTP_ESTABLISHED) return ASTER_INVALID;
    if (len == 0u) {
        uint8_t zero = 0u;
        uint32_t ppid = binary ? DCEP_PPID_BINARY_EMPTY : DCEP_PPID_STRING_EMPTY;
        uint8_t flags = (uint8_t)(SCTP_DATA_FLAG_B | SCTP_DATA_FLAG_E | (ch->ordered ? 0u : SCTP_DATA_FLAG_U));
        uint16_t ssn = ch->ordered ? ch->next_ssn++ : 0u;
        return sctp_queue_chunk(s, ch->stream_id, ssn, ppid, flags, &zero, 1u);
    }

    uint32_t ppid = binary ? DCEP_PPID_BINARY : DCEP_PPID_STRING;
    uint16_t ssn = ch->ordered ? ch->next_ssn++ : 0u;
    size_t offset = 0u;
    while (offset < len) {
        size_t frag = len - offset;
        if (frag > RTC_SCTP_MTU) frag = RTC_SCTP_MTU;
        uint8_t flags = ch->ordered ? 0u : SCTP_DATA_FLAG_U;
        if (offset == 0u) flags |= SCTP_DATA_FLAG_B;
        if (offset + frag >= len) flags |= SCTP_DATA_FLAG_E;
        AsterStatus st = sctp_queue_chunk(s, ch->stream_id, ssn, ppid, flags, data + offset, frag);
        if (st != ASTER_OK) return st;
        offset += frag;
    }
    return ASTER_OK;
}

void rtc_sctp_close_channel(RtcSctp *s, RtcSctpChannel *ch)
{
    if (!s || !ch || !ch->used) return;
    ch->is_open = false;
    ch->used = false;
    if (ch->reasm_buf) {
        aster_free(s->owner, ch->reasm_buf);
        ch->reasm_buf = NULL;
        ch->reasm_cap = 0u;
        ch->reasm_len = 0u;
    }
}

size_t rtc_sctp_buffered_amount(const RtcSctp *s, const RtcSctpChannel *ch)
{
    if (!s || !ch || !ch->used) return 0u;
    size_t total = 0u;
    for (size_t i = 0; i < RTC_SCTP_TX_QUEUE; ++i) {
        if (s->tx_queue[i].used && s->tx_queue[i].stream_id == ch->stream_id) {
            total += s->tx_queue[i].len;
        }
    }
    return total;
}
