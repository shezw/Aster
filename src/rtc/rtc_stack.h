/*
 * Aster | A S T E R
 * Portable Built-In C11 WebRTC Stack Shared Internal Header | 2026-12-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 */
#ifndef ASTER_RTC_STACK_H
#define ASTER_RTC_STACK_H

#include "aster/rtc.h"
#include "aster/net.h"
#include "aster/media.h"
#include "internal.h"
#include "tls_internal.h"
#include "mbedtls/ssl.h"
#include "mbedtls/x509_crt.h"
#include "mbedtls/pk.h"
#include "psa/crypto.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* =========================================================================
 * Common Constants & Limits (MCU-friendly bounded budgets)
 * ========================================================================= */

enum {
    RTC_MAX_PEERS            = 4,
    RTC_MAX_CANDIDATES       = 16,
    RTC_MAX_ICE_SERVERS      = 4,
    RTC_MAX_CHANNELS         = 8,
    RTC_MAX_DATAGRAM         = 1500,
    RTC_DTLS_RX_QUEUE        = 16,
    RTC_SCTP_MAX_MSG         = 65536,
    RTC_SCTP_MTU             = 1120,
    RTC_SCTP_TX_QUEUE        = 16,
    RTC_SDP_MAX_LEN          = 8192,
    RTC_FINGERPRINT_STR_LEN  = 96,   /* "AA:BB:..." 32*3 = 96 bytes incl NUL */
    RTC_AUDIO_OPUS_PT        = 111,
    RTC_AUDIO_OPUS_RATE      = 48000,
    RTC_AUDIO_FRAME_MS       = 20
};

typedef enum {
    RTC_DTLS_ROLE_ACTPASS = 0,
    RTC_DTLS_ROLE_ACTIVE  = 1, /* DTLS client */
    RTC_DTLS_ROLE_PASSIVE = 2  /* DTLS server */
} RtcDtlsRole;

typedef enum {
    RTC_CAND_HOST  = 0,
    RTC_CAND_SRFLX = 1,
    RTC_CAND_PRFLX = 2
} RtcCandType;

typedef struct {
    AsterUdpAddr addr;
    RtcCandType  type;
    uint32_t     priority;
    char         foundation[16];
    bool         nominated;
    bool         succeeded;
    uint64_t     last_check_ns;
    uint8_t      stun_txid[12];
} RtcCandidate;

typedef struct {
    char     ufrag[64];
    char     pwd[128];
    char     fingerprint[RTC_FINGERPRINT_STR_LEN]; /* uppercase hex with colons */
    uint8_t  fingerprint_bin[32];
    bool     has_fingerprint;
    RtcDtlsRole setup;

    bool     has_audio;
    char     audio_mid[16];
    uint8_t  audio_pt;
    uint32_t audio_clock_rate;
    uint8_t  audio_channels;
    AsterRtcDirection audio_dir;
    uint32_t remote_audio_ssrc;

    bool     has_video;
    char     video_mid[16];
    uint8_t  video_pt;
    AsterRtcDirection video_dir;

    bool     has_application;
    char     app_mid[16];
    uint16_t sctp_port;

    RtcCandidate candidates[RTC_MAX_CANDIDATES];
    size_t       candidate_count;
} RtcSdpInfo;

/* =========================================================================
 * Byte-Order, Random & Checksum Helpers
 * ========================================================================= */

static inline uint16_t rtc_be16_read(const uint8_t *p)
{
    return (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
}

static inline uint32_t rtc_be32_read(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8)  | (uint32_t)p[3];
}

static inline uint64_t rtc_be64_read(const uint8_t *p)
{
    return ((uint64_t)rtc_be32_read(p) << 32) | (uint64_t)rtc_be32_read(p + 4);
}

static inline void rtc_be16_write(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v >> 8);
    p[1] = (uint8_t)(v & 0xFFu);
}

static inline void rtc_be32_write(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)((v >> 16) & 0xFFu);
    p[2] = (uint8_t)((v >> 8) & 0xFFu);
    p[3] = (uint8_t)(v & 0xFFu);
}

static inline void rtc_be64_write(uint8_t *p, uint64_t v)
{
    rtc_be32_write(p, (uint32_t)(v >> 32));
    rtc_be32_write(p + 4, (uint32_t)(v & 0xFFFFFFFFu));
}

AsterStatus rtc_random_bytes(Aster *owner, uint8_t *dst, size_t len);
void        rtc_random_alnum(Aster *owner, char *dst, size_t len);
uint32_t    rtc_crc32(const uint8_t *data, size_t len);
uint32_t    rtc_crc32c(const uint8_t *data, size_t len);
bool        rtc_udp_addr_equal(const AsterUdpAddr *a, const AsterUdpAddr *b);
void        rtc_format_ip(const AsterUdpAddr *addr, char *out, size_t cap);
bool        rtc_parse_ipv4(const char *str, uint8_t out_ip[4]);

/* =========================================================================
 * DTLS 1.2 + DTLS-SRTP Context (rtc_dtls.c)
 * ========================================================================= */

typedef struct {
    uint8_t data[RTC_MAX_DATAGRAM];
    size_t  len;
} RtcDatagram;

typedef int (*RtcDtlsSendFn)(void *ctx, const uint8_t *data, size_t len);

typedef struct {
    Aster            *owner;
    NetTLS           *tls_ctx;        /* Isolated PSA + allocator realm */
    mbedtls_ssl_context ssl;
    mbedtls_ssl_config  conf;
    mbedtls_x509_crt    cert;
    mbedtls_pk_context  pk;
    psa_key_id_t        psa_key;

    bool              initialized;
    bool              started;
    bool              is_client;
    bool              handshake_done;
    bool              failed;
    bool              peer_fp_verified;

    char              local_fp_str[RTC_FINGERPRINT_STR_LEN];
    uint8_t           local_fp_bin[32];
    uint8_t           expected_remote_fp[32];
    bool              has_expected_remote_fp;

    /* Exported DTLS-SRTP keying material (RFC 5764):
     * client_key(16) | server_key(16) | client_salt(14) | server_salt(14) */
    uint8_t           srtp_tx_key[16];
    uint8_t           srtp_tx_salt[14];
    uint8_t           srtp_rx_key[16];
    uint8_t           srtp_rx_salt[14];
    bool              has_srtp_keys;

    /* Non-blocking BIO send callback + RX ring */
    RtcDtlsSendFn     send_fn;
    void             *send_ctx;
    RtcDatagram       rx_queue[RTC_DTLS_RX_QUEUE];
    size_t            rx_head;
    size_t            rx_count;

    /* MbedTLS DTLS timer state */
    uint64_t          timer_start_ms;
    uint32_t          timer_int_ms;
    uint32_t          timer_fin_ms;
} RtcDtls;

AsterStatus rtc_dtls_init(RtcDtls *dtls, Aster *owner);
void        rtc_dtls_destroy(RtcDtls *dtls);
AsterStatus rtc_dtls_start(RtcDtls *dtls, bool is_client,
                           const uint8_t *expected_remote_fp, bool has_remote_fp,
                           RtcDtlsSendFn send_fn, void *send_ctx);
void        rtc_dtls_feed_packet(RtcDtls *dtls, const uint8_t *data, size_t len);
AsterStatus rtc_dtls_step(RtcDtls *dtls);
int         rtc_dtls_read_app(RtcDtls *dtls, uint8_t *buf, size_t cap);
int         rtc_dtls_write_app(RtcDtls *dtls, const uint8_t *buf, size_t len);

/* =========================================================================
 * Pure C11 SRTP / SRTCP (AES_CM_128_HMAC_SHA1_80, rtc_srtp.c)
 * ========================================================================= */

typedef struct {
    bool         ready;
    uint8_t      cipher_key[16];
    uint8_t      auth_key[20];
    uint8_t      salt[14];
    uint8_t      srtcp_cipher_key[16];
    uint8_t      srtcp_auth_key[20];
    uint8_t      srtcp_salt[14];
    psa_key_id_t cipher_key_id;
    psa_key_id_t auth_key_id;
    uint32_t     roc;
    uint16_t     s_l;
    bool         has_s_l;
    uint32_t     srtcp_index;
} RtcSrtpDir;

typedef struct {
    NetTLS    *tls_ctx; /* Borrowed from RtcDtls for PSA crypto ops */
    RtcSrtpDir tx;
    RtcSrtpDir rx;
} RtcSrtp;

AsterStatus rtc_srtp_init(RtcSrtp *srtp, NetTLS *tls_ctx,
                          const uint8_t tx_key[16], const uint8_t tx_salt[14],
                          const uint8_t rx_key[16], const uint8_t rx_salt[14]);
void        rtc_srtp_reset(RtcSrtp *srtp);
AsterStatus rtc_srtp_protect(RtcSrtp *srtp, uint8_t *pkt, size_t rtp_len,
                             size_t cap, size_t *out_len);
AsterStatus rtc_srtp_unprotect(RtcSrtp *srtp, uint8_t *pkt, size_t srtp_len,
                               size_t *out_rtp_len);

/* =========================================================================
 * Pure C11 STUN / ICE (rtc_ice.c)
 * ========================================================================= */

typedef enum {
    RTC_PKT_UNKNOWN = 0,
    RTC_PKT_STUN    = 1,
    RTC_PKT_DTLS    = 2,
    RTC_PKT_RTP     = 3,
    RTC_PKT_RTCP    = 4
} RtcPacketClass;

RtcPacketClass rtc_demux_packet(const uint8_t *data, size_t len);

size_t rtc_stun_build_binding_request(NetTLS *tls_ctx, uint8_t *out, size_t cap,
                                      const uint8_t txid[12],
                                      const char *username,
                                      const char *password,
                                      uint32_t priority,
                                      bool controlling,
                                      uint64_t tie_breaker,
                                      bool use_candidate);

size_t rtc_stun_build_binding_response(NetTLS *tls_ctx, uint8_t *out, size_t cap,
                                       const uint8_t txid[12],
                                       const AsterUdpAddr *mapped_addr,
                                       const char *password);

typedef struct {
    uint16_t     msg_type;
    uint8_t      txid[12];
    bool         has_mapped_addr;
    AsterUdpAddr mapped_addr;
    bool         has_username;
    char         username[96];
    bool         use_candidate;
    bool         has_priority;
    uint32_t     priority;
    bool         integrity_ok;
} RtcStunParsed;

bool rtc_stun_parse(NetTLS *tls_ctx, const uint8_t *data, size_t len,
                    const char *verify_password, RtcStunParsed *out);

/* =========================================================================
 * SDP Generator & Parser (rtc_sdp.c)
 * ========================================================================= */

typedef struct {
    const char         *ufrag;
    const char         *pwd;
    const char         *fingerprint;
    RtcDtlsRole         setup;
    bool                include_audio;
    const char         *audio_mid;
    AsterRtcDirection   audio_dir;
    uint32_t            audio_ssrc;
    uint8_t             audio_pt;
    bool                include_application;
    const char         *app_mid;
    uint16_t            sctp_port;
    const RtcCandidate *candidates;
    size_t              candidate_count;
} RtcSdpBuildParams;

size_t rtc_sdp_generate(const RtcSdpBuildParams *p, char *out, size_t cap);
bool   rtc_sdp_parse(const char *sdp, size_t len, RtcSdpInfo *out);
bool   rtc_sdp_parse_candidate_attr(const char *attr, RtcCandidate *out);
size_t rtc_sdp_format_candidate_attr(const RtcCandidate *cand, char *out, size_t cap);

/* =========================================================================
 * Lightweight SCTP-over-DTLS + DCEP (rtc_sctp.c)
 * ========================================================================= */

typedef enum {
    RTC_SCTP_CLOSED      = 0,
    RTC_SCTP_COOKIE_WAIT = 1,
    RTC_SCTP_COOKIE_ECHO = 2,
    RTC_SCTP_ESTABLISHED = 3
} RtcSctpState;

typedef struct {
    bool     used;
    uint64_t dc_id;
    uint16_t stream_id;
    uint16_t next_ssn;
    bool     ordered;
    bool     open_sent;
    bool     is_open;
    bool     is_remote;
    char     label[64];
    char     protocol[64];
    /* Reassembly buffer for fragmented incoming messages on this stream */
    uint8_t *reasm_buf;
    size_t   reasm_len;
    size_t   reasm_cap;
    uint32_t reasm_ppid;
    bool     reasm_active;
} RtcSctpChannel;

typedef struct {
    bool     used;
    uint32_t tsn;
    uint16_t stream_id;
    uint16_t ssn;
    uint32_t ppid;
    uint8_t  flags;
    uint8_t *payload;
    size_t   len;
    uint64_t last_sent_ns;
    uint8_t  retries;
} RtcSctpTxChunk;

typedef struct {
    void (*on_established)(void *ctx);
    void (*on_remote_channel)(void *ctx, RtcSctpChannel *ch);
    void (*on_channel_open)(void *ctx, RtcSctpChannel *ch);
    void (*on_channel_message)(void *ctx, RtcSctpChannel *ch, bool binary,
                               const uint8_t *data, size_t len);
    void (*on_channel_close)(void *ctx, RtcSctpChannel *ch);
    int  (*send_packet)(void *ctx, const uint8_t *data, size_t len);
} RtcSctpCallbacks;

typedef struct {
    Aster            *owner;
    RtcSctpCallbacks  cb;
    void             *cb_ctx;
    RtcSctpState      state;
    bool              is_client;
    uint16_t          local_port;
    uint16_t          remote_port;
    uint32_t          local_vtag;
    uint32_t          remote_vtag;
    uint32_t          next_tsn;
    uint32_t          peer_cum_tsn;
    bool              has_peer_tsn;
    uint64_t          last_ctrl_ns;
    uint8_t           ctrl_retries;
    uint8_t           cookie_buf[1024];
    size_t            cookie_len;
    uint16_t          next_local_stream;

    RtcSctpChannel    channels[RTC_MAX_CHANNELS];
    RtcSctpTxChunk    tx_queue[RTC_SCTP_TX_QUEUE];
} RtcSctp;

void            rtc_sctp_init(RtcSctp *s, Aster *owner, bool is_client,
                              uint16_t local_port, uint16_t remote_port,
                              RtcSctpCallbacks cb, void *cb_ctx);
void            rtc_sctp_destroy(RtcSctp *s);
void            rtc_sctp_start(RtcSctp *s);
void            rtc_sctp_tick(RtcSctp *s, uint64_t now_ns);
void            rtc_sctp_input(RtcSctp *s, const uint8_t *pkt, size_t len);
RtcSctpChannel *rtc_sctp_create_channel(RtcSctp *s, uint64_t dc_id,
                                        const AsterRtcDataChannelInit *init);
AsterStatus     rtc_sctp_send_data(RtcSctp *s, RtcSctpChannel *ch,
                                   bool binary, const uint8_t *data, size_t len);
void            rtc_sctp_close_channel(RtcSctp *s, RtcSctpChannel *ch);
size_t          rtc_sctp_buffered_amount(const RtcSctp *s, const RtcSctpChannel *ch);

/* =========================================================================
 * Audio / Opus Codec Bridge (rtc_audio.c)
 * ========================================================================= */

typedef struct RtcAudioBridge RtcAudioBridge;

RtcAudioBridge *rtc_audio_create(Aster *owner, uint32_t codec_rate_hz, uint8_t channels);
void            rtc_audio_destroy(RtcAudioBridge *ab);
AsterStatus     rtc_audio_start_capture(RtcAudioBridge *ab);
void            rtc_audio_stop_capture(RtcAudioBridge *ab);
AsterStatus     rtc_audio_start_playback(RtcAudioBridge *ab, const char *remote_stream_id);
void            rtc_audio_stop_playback(RtcAudioBridge *ab);
/* Returns >0 encoded payload bytes ready to send as RTP (20ms frame), or 0 if not enough PCM yet. */
size_t          rtc_audio_poll_encode(RtcAudioBridge *ab, uint8_t *out_payload, size_t cap,
                                      uint32_t *out_ts_delta);
/* Decode incoming RTP Opus/PCM payload (with RTP seq gap FEC/PLC) and feed AudioOut / LiveStream. */
AsterStatus     rtc_audio_decode_and_play(RtcAudioBridge *ab, uint8_t payload_type,
                                          uint16_t rtp_seq,
                                          const uint8_t *payload, size_t len);
/* Allow tests or JS synthetic audio injection when no hardware AudioIn is registered. */
AsterStatus     rtc_audio_push_test_pcm(RtcAudioBridge *ab, const int16_t *pcm,
                                        uint32_t frames, uint32_t sample_rate_hz);
uint64_t        rtc_audio_decoded_frames(const RtcAudioBridge *ab);
uint64_t        rtc_audio_lost_packets(const RtcAudioBridge *ab);
uint64_t        rtc_audio_plc_frames(const RtcAudioBridge *ab);

/* =========================================================================
 * Built-in Engine Entry Point (rtc_engine.c -> rtc.c fallback)
 * ========================================================================= */

AsterStatus aster_rtc_builtin_get_engine(Aster *owner, AsterRtcEngine *out_engine);

#ifdef __cplusplus
}
#endif

#endif /* ASTER_RTC_STACK_H */
