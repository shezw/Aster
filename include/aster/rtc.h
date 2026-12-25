/*
 * Aster | A S T E R
 * Modular WebRTC Control Plane ABI v1 | 2026-12-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 *
 * Architecture Contract:
 *   - Aster Core owns the standard WebRTC JS control plane (RTCPeerConnection,
 *     RTCSessionDescription, RTCIceCandidate, RTCDataChannel, RTCRtpSender,
 *     RTCRtpReceiver, RTCRtpTransceiver, RTCStatsReport) and binds tracks to
 *     MediaStream / <video> / <audio>.
 *   - Compiled only when ASTER_RTC_ENABLE=1. When NET_ENABLE=ON && TLS_ENABLE=ON,
 *     Aster can also compile its optional portable built-in C11 WebRTC engine
 *     (ASTER_RTC_BUILTIN_ENABLE=1: ICE/STUN/DTLS-SRTP/SCTP/Opus) over AsterUdpTransport;
 *     otherwise hosts register an external AsterRtcEngine provider (e.g.
 *     libdatachannel, libwebrtc, GStreamer webrtcbin, esp-webrtc, or vendor SDK).
 */
#ifndef ASTER_RTC_H
#define ASTER_RTC_H

#include "aster.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ASTER_RTC_ABI_VERSION 1u

/* Opaque provider-owned handles. */
typedef struct AsterRtcPeer        AsterRtcPeer;
typedef struct AsterRtcDataChannel AsterRtcDataChannel;

/* =========================================================================
 * 1. Standard WebRTC State Enums & Capabilities
 * ========================================================================= */

typedef enum {
    ASTER_RTC_CAP_VIDEO        = 1u << 0,
    ASTER_RTC_CAP_AUDIO        = 1u << 1,
    ASTER_RTC_CAP_DATA_CHANNEL = 1u << 2,
    ASTER_RTC_CAP_ICE_RESTART  = 1u << 3,
    ASTER_RTC_CAP_STATS        = 1u << 4,
    ASTER_RTC_CAP_SIMULCAST    = 1u << 5
} AsterRtcEngineCaps;

typedef enum {
    ASTER_RTC_SIG_STABLE               = 0,
    ASTER_RTC_SIG_HAVE_LOCAL_OFFER     = 1,
    ASTER_RTC_SIG_HAVE_REMOTE_OFFER    = 2,
    ASTER_RTC_SIG_HAVE_LOCAL_PRANSWER  = 3,
    ASTER_RTC_SIG_HAVE_REMOTE_PRANSWER = 4,
    ASTER_RTC_SIG_CLOSED               = 5
} AsterRtcSignalingState;

typedef enum {
    ASTER_RTC_ICE_GATHER_NEW       = 0,
    ASTER_RTC_ICE_GATHER_GATHERING = 1,
    ASTER_RTC_ICE_GATHER_COMPLETE  = 2
} AsterRtcIceGatheringState;

typedef enum {
    ASTER_RTC_ICE_NEW          = 0,
    ASTER_RTC_ICE_CHECKING     = 1,
    ASTER_RTC_ICE_CONNECTED    = 2,
    ASTER_RTC_ICE_COMPLETED    = 3,
    ASTER_RTC_ICE_FAILED       = 4,
    ASTER_RTC_ICE_DISCONNECTED = 5,
    ASTER_RTC_ICE_CLOSED       = 6
} AsterRtcIceConnectionState;

typedef enum {
    ASTER_RTC_CONN_NEW          = 0,
    ASTER_RTC_CONN_CONNECTING   = 1,
    ASTER_RTC_CONN_CONNECTED    = 2,
    ASTER_RTC_CONN_DISCONNECTED = 3,
    ASTER_RTC_CONN_FAILED       = 4,
    ASTER_RTC_CONN_CLOSED       = 5
} AsterRtcConnectionState;

typedef enum {
    ASTER_RTC_SDP_OFFER    = 0,
    ASTER_RTC_SDP_PRANSWER = 1,
    ASTER_RTC_SDP_ANSWER   = 2,
    ASTER_RTC_SDP_ROLLBACK = 3
} AsterRtcSdpType;

typedef enum {
    ASTER_RTC_DIR_SENDRECV = 0,
    ASTER_RTC_DIR_SENDONLY = 1,
    ASTER_RTC_DIR_RECVONLY = 2,
    ASTER_RTC_DIR_INACTIVE = 3,
    ASTER_RTC_DIR_STOPPED  = 4
} AsterRtcDirection;

typedef enum {
    ASTER_RTC_DC_CONNECTING = 0,
    ASTER_RTC_DC_OPEN       = 1,
    ASTER_RTC_DC_CLOSING    = 2,
    ASTER_RTC_DC_CLOSED     = 3
} AsterRtcDcState;

/* =========================================================================
 * 2. Configuration, SDP, ICE, DataChannel & Capability Descriptors
 * ========================================================================= */

typedef struct {
    const char *const *urls;
    size_t             url_count;
    const char        *username;
    const char        *credential;
} AsterRtcIceServer;

typedef struct {
    const AsterRtcIceServer *ice_servers;
    size_t                   ice_server_count;
    const char              *bundle_policy;        /* "balanced" | "max-compat" | "max-bundle" */
    const char              *rtcp_mux_policy;      /* "require" | "negotiate" */
    const char              *ice_transport_policy; /* "all" | "relay" */
} AsterRtcPeerConfig;

typedef struct {
    AsterRtcSdpType type;
    const char     *sdp;
    size_t          sdp_len;
} AsterRtcSdp;

typedef struct {
    const char *candidate;
    const char *sdp_mid;
    int32_t     sdp_mline_index; /* < 0 if omitted */
    const char *username_fragment;
} AsterRtcIceCandidate;

typedef struct {
    const char *label;
    const char *protocol;
    bool        ordered;
    bool        negotiated;
    int32_t     max_packet_life_time; /* < 0 if unset */
    int32_t     max_retransmits;      /* < 0 if unset */
    int32_t     id;                   /* < 0 if unset */
} AsterRtcDataChannelInit;

typedef struct {
    const char *mime_type;     /* e.g. "video/H264", "video/VP8", "audio/opus" */
    uint32_t    clock_rate;    /* e.g. 90000, 48000 */
    uint16_t    channels;      /* 0 for video, 1/2 for audio */
    uint16_t    reserved;
    const char *sdp_fmtp_line; /* Optional, e.g. "level-asymmetry-allowed=1;packetization-mode=1" */
} AsterRtcCodecCapability;

/* =========================================================================
 * 3. Thread-Safe Event Channel (Provider -> Aster Main Loop)
 * ========================================================================= */

typedef enum {
    ASTER_RTC_EVT_ASYNC_RESULT         = 1,  /* Completion for req_id (SDP / void / stats JSON) */
    ASTER_RTC_EVT_ICE_CANDIDATE        = 2,  /* Local ICE candidate (NULL candidate = end-of-candidates) */
    ASTER_RTC_EVT_ICE_GATHERING_STATE  = 3,
    ASTER_RTC_EVT_ICE_CONNECTION_STATE = 4,
    ASTER_RTC_EVT_CONNECTION_STATE     = 5,
    ASTER_RTC_EVT_SIGNALING_STATE      = 6,
    ASTER_RTC_EVT_NEGOTIATION_NEEDED   = 7,
    ASTER_RTC_EVT_TRACK                = 8,  /* Remote media track arrived -> binds to MediaStream */
    ASTER_RTC_EVT_TRACK_MUTE           = 9,
    ASTER_RTC_EVT_TRACK_UNMUTE         = 10,
    ASTER_RTC_EVT_TRACK_ENDED          = 11,
    ASTER_RTC_EVT_DATA_CHANNEL         = 12, /* Remote DataChannel created */
    ASTER_RTC_EVT_DC_OPEN              = 13,
    ASTER_RTC_EVT_DC_MESSAGE           = 14, /* UTF-8 text or binary payload */
    ASTER_RTC_EVT_DC_CLOSING           = 15,
    ASTER_RTC_EVT_DC_CLOSE             = 16,
    ASTER_RTC_EVT_DC_ERROR             = 17,
    ASTER_RTC_EVT_DC_BUFFERED_LOW      = 18
} AsterRtcEventKind;

typedef struct {
    AsterRtcEventKind kind;
    uint64_t          peer_id;
    uint64_t          req_id;  /* Used by ASTER_RTC_EVT_ASYNC_RESULT */
    uint64_t          dc_id;   /* Used by ASTER_RTC_EVT_DC_* and ASTER_RTC_EVT_DATA_CHANNEL */
    AsterStatus       status;  /* ASTER_OK or error for ASYNC_RESULT / DC_ERROR */
    int32_t           state;   /* State enum value or sdp_mline_index / sdp_type / dc_stream_id */
    bool              flag;    /* binary for DC_MESSAGE, ordered for DATA_CHANNEL */
    const char       *str1;    /* sdp / candidate / track_id / dc label / error_name */
    size_t            str1_len;
    const char       *str2;    /* sdp_mid / stream_id / dc protocol / error_msg */
    size_t            str2_len;
    const char       *str3;    /* username_fragment / track kind ("audio"|"video") */
    size_t            str3_len;
    const char       *str4;    /* mid / track label */
    size_t            str4_len;
    const uint8_t    *bytes;   /* Binary payload for DC_MESSAGE or stats JSON bytes */
    size_t            bytes_len;
    AsterRtcDataChannel *dc_handle; /* Non-NULL for remote ASTER_RTC_EVT_DATA_CHANNEL */
} AsterRtcEvent;

typedef struct {
    void *context;
    void (*emit)(void *context, const AsterRtcEvent *event);
} AsterRtcEventSink;

/* =========================================================================
 * 4. Provider Vtable (AsterRtcEngine)
 * ========================================================================= */

typedef struct AsterRtcEngine {
    uint32_t    struct_size;
    uint32_t    abi_version;
    const char *name; /* e.g. "libdatachannel", "libwebrtc", "esp-webrtc", "mock-loopback" */
    void       *context;
    uint32_t    caps; /* Bitmask of AsterRtcEngineCaps */

    AsterStatus (*init)(void *ctx, AsterRtcEventSink sink);
    void        (*shutdown)(void *ctx);

    /* Query supported codecs for RTCRtpSender/RTCRtpReceiver.getCapabilities(kind). */
    size_t (*get_capabilities)(void *ctx, const char *kind, bool is_sender,
                               AsterRtcCodecCapability *out_codecs, size_t capacity);

    /* PeerConnection lifecycle */
    AsterStatus (*peer_create)(void *ctx, uint64_t peer_id,
                               const AsterRtcPeerConfig *config,
                               AsterRtcPeer **out_peer);
    void        (*peer_close)(void *ctx, AsterRtcPeer *peer);
    void        (*peer_destroy)(void *ctx, AsterRtcPeer *peer);

    /* SDP & ICE signaling (complete by emitting ASTER_RTC_EVT_ASYNC_RESULT with req_id,
     * either synchronously before returning ASTER_OK or asynchronously from worker thread). */
    AsterStatus (*create_offer)(void *ctx, AsterRtcPeer *peer, uint64_t req_id, bool ice_restart);
    AsterStatus (*create_answer)(void *ctx, AsterRtcPeer *peer, uint64_t req_id);
    AsterStatus (*set_local_description)(void *ctx, AsterRtcPeer *peer, uint64_t req_id,
                                         const AsterRtcSdp *desc);
    AsterStatus (*set_remote_description)(void *ctx, AsterRtcPeer *peer, uint64_t req_id,
                                          const AsterRtcSdp *desc);
    AsterStatus (*add_ice_candidate)(void *ctx, AsterRtcPeer *peer, uint64_t req_id,
                                     const AsterRtcIceCandidate *cand);
    AsterStatus (*restart_ice)(void *ctx, AsterRtcPeer *peer);

    /* Tracks & Transceivers */
    AsterStatus (*add_track)(void *ctx, AsterRtcPeer *peer, const char *track_id,
                             const char *stream_id, const char *kind,
                             char *out_mid, size_t out_mid_cap);
    AsterStatus (*remove_track)(void *ctx, AsterRtcPeer *peer, const char *track_id);
    AsterStatus (*replace_track)(void *ctx, AsterRtcPeer *peer, const char *old_track_id,
                                 const char *new_track_id, const char *new_stream_id);
    AsterStatus (*add_transceiver)(void *ctx, AsterRtcPeer *peer, const char *kind,
                                   AsterRtcDirection direction, const char *track_id,
                                   const char *stream_id, char *out_mid, size_t out_mid_cap);
    AsterStatus (*set_transceiver_direction)(void *ctx, AsterRtcPeer *peer,
                                             const char *mid, AsterRtcDirection direction);

    /* Stats: emit ASTER_RTC_EVT_ASYNC_RESULT with str1 = JSON array of RTCStats objects,
     * e.g. [{"id":"in-v","type":"inbound-rtp","timestamp":1234.5,"kind":"video",...}] */
    AsterStatus (*get_stats)(void *ctx, AsterRtcPeer *peer, uint64_t req_id,
                             const char *track_id);

    /* DataChannel */
    AsterStatus (*dc_create)(void *ctx, AsterRtcPeer *peer, uint64_t dc_id,
                             const AsterRtcDataChannelInit *init,
                             AsterRtcDataChannel **out_dc);
    AsterStatus (*dc_send)(void *ctx, AsterRtcDataChannel *dc, bool binary,
                           const uint8_t *data, size_t len);
    AsterStatus (*dc_close)(void *ctx, AsterRtcDataChannel *dc);
    void        (*dc_destroy)(void *ctx, AsterRtcDataChannel *dc);
    size_t      (*dc_buffered_amount)(void *ctx, AsterRtcDataChannel *dc);
} AsterRtcEngine;

/* =========================================================================
 * 5. Registration & Feature Queries
 * ========================================================================= */

bool aster_rtc_compiled(void);
AsterStatus aster_rtc_register_engine(Aster *owner, const AsterRtcEngine *engine);
void aster_rtc_unregister_engine(Aster *owner);
const AsterRtcEngine *aster_rtc_get_engine(Aster *owner);

#ifdef __cplusplus
}
#endif

#endif /* ASTER_RTC_H */
