/*
 * Aster | A S T E R
 * Modular Media ABI v1 (AudioOut, AudioIn, VideoOut, Decoder, Camera, TTS, ASR) | 2026-12-09
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 *
 * Architecture Contract:
 *   - Aster Core owns the Web control plane (<audio>, <video>, practical Web Audio subset,
 *     getUserMedia/MediaStream, Web Speech API), compositor geometry / rounded hole-punching,
 *     and modular capability negotiation + aster.emb projection.
 *   - Platform / Satellite adapters register ONLY the independent media modules they provide:
 *       1. AsterMediaAudioOut  (raw PCM track: ALSA, TinyALSA, OSS, I2S DMA, CoreAudio, etc.)
 *       2. AsterMediaAudioIn   (raw capture track: ALSA/TinyALSA capture, I2S MEMS mic)
 *       3. AsterMediaVideoOut  (video underlay/overlay plane: DRM, RGA, DMA2D, SW)
 *       4. AsterMediaDecoder   (multi-instance priority-routed decoders: WAV/MP3/MJPEG/VPU/FFmpeg)
 *       5. AsterMediaCamera    (local camera capture: V4L2, DVP, UVC)
 *       6. AsterMediaTts       (speech synthesis: cloud/local streaming TTS)
 *       7. AsterMediaAsr       (speech recognition: local KWS/ASR or cloud streaming ASR)
 *   - Compile-time solution tiers control footprint & reserved multi-track capacities:
 *       USE_AUDIO_SOLUTION = NONE(0) | TINY(1) | MID(2) | FULL(3)
 *       USE_VIDEO_SOLUTION = NONE(0) | TINY(1) | MID(2) | FULL(3)
 */
#ifndef ASTER_MEDIA_H
#define ASTER_MEDIA_H

#include "aster.h"
#include "ring.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ASTER_MEDIA_ABI_VERSION 1u

/* =========================================================================
 * 0. Compile-Time Solution Tiers (USE_AUDIO_SOLUTION / USE_VIDEO_SOLUTION)
 * ========================================================================= */

#define ASTER_MEDIA_TIER_NONE 0
#define ASTER_MEDIA_TIER_TINY 1
#define ASTER_MEDIA_TIER_MID  2
#define ASTER_MEDIA_TIER_FULL 3

#ifndef ASTER_AUDIO_SOLUTION
#define ASTER_AUDIO_SOLUTION ASTER_MEDIA_TIER_TINY
#endif

#ifndef ASTER_VIDEO_SOLUTION
#define ASTER_VIDEO_SOLUTION ASTER_MEDIA_TIER_TINY
#endif

#if ASTER_AUDIO_SOLUTION >= ASTER_MEDIA_TIER_FULL
#define ASTER_MEDIA_MAX_AUDIO_TRACKS 16u
#elif ASTER_AUDIO_SOLUTION >= ASTER_MEDIA_TIER_MID
#define ASTER_MEDIA_MAX_AUDIO_TRACKS 4u
#elif ASTER_AUDIO_SOLUTION >= ASTER_MEDIA_TIER_TINY
#define ASTER_MEDIA_MAX_AUDIO_TRACKS 1u
#else
#define ASTER_MEDIA_MAX_AUDIO_TRACKS 0u
#endif

#if ASTER_VIDEO_SOLUTION >= ASTER_MEDIA_TIER_FULL
#define ASTER_MEDIA_MAX_VIDEO_SURFACES 8u
#elif ASTER_VIDEO_SOLUTION >= ASTER_MEDIA_TIER_MID
#define ASTER_MEDIA_MAX_VIDEO_SURFACES 4u
#elif ASTER_VIDEO_SOLUTION >= ASTER_MEDIA_TIER_TINY
#define ASTER_MEDIA_MAX_VIDEO_SURFACES 1u
#else
#define ASTER_MEDIA_MAX_VIDEO_SURFACES 0u
#endif

#define ASTER_MEDIA_MAX_DECODERS 16u

typedef struct {
    uint8_t     audio_tier;                /* ASTER_MEDIA_TIER_* */
    uint8_t     video_tier;                /* ASTER_MEDIA_TIER_* */
    bool        audio_multitrack_reserved; /* True in MID/FULL (slot reservation). */
    bool        video_multisurf_reserved;  /* True in MID/FULL (multi-surface reservation). */
    uint16_t    max_audio_tracks;          /* Compile-time ceiling for audio tracks. */
    uint16_t    max_video_surfaces;        /* Compile-time ceiling for video surfaces. */
    const char *audio_tier_name;           /* "none" | "tiny" | "mid" | "full" */
    const char *video_tier_name;           /* "none" | "tiny" | "mid" | "full" */
} AsterMediaBuildProfile;

void aster_media_get_build_profile(AsterMediaBuildProfile *out_profile);

/* Opaque provider-owned handles. */
typedef struct AsterMediaAudioTrack   AsterMediaAudioTrack;
typedef struct AsterMediaVideoSurface AsterMediaVideoSurface;
typedef struct AsterMediaSession      AsterMediaSession;
typedef struct AsterAudioClip         AsterAudioClip;

/* =========================================================================
 * 1. Shared Primitives, Formats, Byte Source & Compositor Viewport
 * ========================================================================= */

typedef enum {
    ASTER_MEDIA_PLAY_NONE     = 0, /* HTMLMediaElement.canPlayType() -> "" */
    ASTER_MEDIA_PLAY_MAYBE    = 1, /* HTMLMediaElement.canPlayType() -> "maybe" */
    ASTER_MEDIA_PLAY_PROBABLY = 2  /* HTMLMediaElement.canPlayType() -> "probably" */
} AsterMediaCanPlay;

typedef enum {
    ASTER_MEDIA_KIND_AUDIO  = 1,
    ASTER_MEDIA_KIND_VIDEO  = 2,
    ASTER_MEDIA_KIND_CAMERA = 3,
    ASTER_MEDIA_KIND_MIC    = 4
} AsterMediaKind;

typedef enum {
    ASTER_AUDIO_FMT_PCM_S16LE = 1u << 0, /* Interleaved signed 16-bit LE PCM. */
    ASTER_AUDIO_FMT_PCM_S24LE = 1u << 1, /* Packed 24-bit LE PCM. */
    ASTER_AUDIO_FMT_PCM_F32LE = 1u << 2, /* Interleaved 32-bit float PCM. */
    ASTER_AUDIO_FMT_IMA_ADPCM = 1u << 3  /* 4-bit IMA-ADPCM blocks (4:1 Flash savings). */
} AsterAudioFormat;

typedef struct {
    uint32_t sample_rate_hz;
    uint8_t  channels;       /* 1 = mono, 2 = stereo */
    uint8_t  reserved[3];
    uint32_t format;         /* Single bit from AsterAudioFormat. */
    uint32_t period_frames;  /* Hint for buffer period size (0 = provider default). */
    uint32_t track_slot;     /* Reserved for MID/FULL multi-track slot index (0 in TINY). */
} AsterMediaAudioTrackConfig;

typedef enum {
    ASTER_VIDEO_FMT_ARGB8888 = 1u << 0,
    ASTER_VIDEO_FMT_XRGB8888 = 1u << 1,
    ASTER_VIDEO_FMT_RGB565   = 1u << 2,
    ASTER_VIDEO_FMT_NV12     = 1u << 3,
    ASTER_VIDEO_FMT_YUV420P  = 1u << 4,
    ASTER_VIDEO_FMT_MJPEG    = 1u << 5,
    ASTER_VIDEO_FMT_DMA_BUF  = 1u << 6
} AsterVideoFormat;

typedef struct {
    uint32_t    width;
    uint32_t    height;
    uint32_t    format;     /* Single bit from AsterVideoFormat. */
    int32_t     dma_fd;     /* >= 0 when backed by DMA-BUF, else -1. */
    const void *planes[3];  /* Plane pointers (or compressed MJPEG payload in planes[0]). */
    uint32_t    strides[3]; /* Bytes per row (or payload size in strides[0] for MJPEG). */
    double      pts_ms;
} AsterMediaVideoFrame;

/* Optional CPU-readable RGBA/ARGB still snapshot (drawImage / capture). */
typedef struct {
    uint32_t        width;
    uint32_t        height;
    uint32_t        stride_bytes;
    const uint32_t *argb8888; /* Premultiplied ARGB8888 pixels. */
    void           *release_ctx;
    void          (*release)(void *release_ctx);
} AsterMediaSnapshot;

typedef enum {
    ASTER_MEDIA_SRC_SEEKABLE = 1u << 0,
    ASTER_MEDIA_SRC_LIVE     = 1u << 1,
    ASTER_MEDIA_SRC_XIP      = 1u << 2
} AsterMediaSourceFlags;

/* Zero-copy C byte stream handed by Aster Core to Decoders for Web-domain URLs. */
typedef struct AsterMediaByteSource {
    void          *context;
    const char    *uri;
    const char    *mime_type;
    uint64_t       total_size; /* UINT64_MAX if unknown/live. */
    uint32_t       flags;      /* Bitmask of AsterMediaSourceFlags. */
    const uint8_t *xip_data;   /* Non-NULL when ASTER_MEDIA_SRC_XIP is set. */
    AsterRing     *ring;       /* Optional lock-free ring fed by Aster net task. */

    AsterStatus (*read)(void *context, uint8_t *dst, size_t max_len, size_t *out_read);
    AsterStatus (*seek)(void *context, uint64_t offset);
    void        (*close)(void *context);
    /* Optional: contiguous cached byte end starting at `from_offset` (0 if unknown/unsupported). */
    uint64_t    (*buffered_end)(void *context, uint64_t from_offset);
    /* Optional: unblock any in-flight read/seek immediately during close/cancel. */
    void        (*abort)(void *context);
} AsterMediaByteSource;

/* Optional host/platform opener for network URLs (e.g. HTTP/1.1 Range byte stream). */
typedef AsterStatus (*AsterMediaStreamOpenFn)(void *context, const char *uri,
                                              const char *mime_hint,
                                              AsterMediaByteSource **out_source);

AsterStatus aster_media_set_stream_opener(Aster *owner, AsterMediaStreamOpenFn fn, void *context);

typedef enum {
    ASTER_MEDIA_VP_VISIBLE    = 1u << 0,
    ASTER_MEDIA_VP_HOLE_PUNCH = 1u << 1, /* Aster UI cleared an AA alpha=0 hole via DEST_OUT. */
    ASTER_MEDIA_VP_MIRROR_X   = 1u << 2,
    ASTER_MEDIA_VP_HAS_RADIUS = 1u << 3
} AsterMediaViewportFlags;

typedef struct {
    int32_t  dst_x, dst_y, dst_w, dst_h;
    int32_t  clip_x, clip_y, clip_w, clip_h;
    int32_t  src_x, src_y, src_w, src_h;
    float    corner_radius[4]; /* TL, TR, BR, BL radii in display pixels. */
    float    opacity;
    int32_t  z_order;
    uint32_t flags;            /* Bitmask of AsterMediaViewportFlags. */
} AsterMediaViewport;

/* =========================================================================
 * 2. Thread-Safe Event Channel (Any Module -> Aster Main Loop)
 * ========================================================================= */

typedef enum {
    ASTER_MEDIA_EVT_LOADED_METADATA = 1,
    ASTER_MEDIA_EVT_CAN_PLAY        = 2,
    ASTER_MEDIA_EVT_BUFFERING       = 3,
    ASTER_MEDIA_EVT_TIME_UPDATE     = 4,
    ASTER_MEDIA_EVT_ENDED           = 5,
    ASTER_MEDIA_EVT_ERROR           = 6,
    ASTER_MEDIA_EVT_VIDEO_FRAME     = 7,
    ASTER_MEDIA_EVT_VOICE_ENDED     = 8,
    ASTER_MEDIA_EVT_SPEECH_START    = 9,
    ASTER_MEDIA_EVT_SPEECH_BOUNDARY = 10,
    ASTER_MEDIA_EVT_SPEECH_END      = 11,
    ASTER_MEDIA_EVT_SPEECH_ERROR    = 12,
    ASTER_MEDIA_EVT_ASR_START       = 13,
    ASTER_MEDIA_EVT_ASR_SPEECH_START = 14,
    ASTER_MEDIA_EVT_ASR_SPEECH_END  = 15,
    ASTER_MEDIA_EVT_ASR_RESULT      = 16,
    ASTER_MEDIA_EVT_ASR_END         = 17,
    ASTER_MEDIA_EVT_ASR_ERROR       = 18
} AsterMediaEventKind;

typedef struct {
    AsterMediaEventKind kind;
    uint64_t            target_id;
    AsterStatus         error_status;
    const char         *text;
    size_t              text_len;
    union {
        struct {
            double   duration_ms;
            uint32_t video_width;
            uint32_t video_height;
            uint32_t audio_rate_hz;
            uint8_t  audio_channels;
            bool     has_audio;
            bool     has_video;
        } metadata;
        struct {
            double position_ms;
            double buffered_ms;
        } time;
        struct {
            uint32_t char_index;
            uint32_t char_length;
            double   elapsed_ms;
        } speech_boundary;
        struct {
            float confidence;
            bool  is_final;
        } asr;
    } u;
} AsterMediaEvent;

typedef struct {
    void *context;
    void (*emit)(void *context, const AsterMediaEvent *event);
} AsterMediaEventSink;

/* =========================================================================
 * 3. Audio Clip & Speech Parameter Types
 * ========================================================================= */

typedef enum {
    ASTER_AUDIO_CLIP_BORROWED = 1u << 0,
    ASTER_AUDIO_CLIP_PRELOOP  = 1u << 1
} AsterAudioClipFlags;

typedef struct {
    const uint8_t *data;
    size_t         data_bytes;
    uint32_t       sample_rate_hz;
    uint32_t       frame_count;
    uint16_t       block_align;
    uint8_t        channels;
    uint8_t        format; /* Single bit from AsterAudioFormat. */
    uint32_t       flags;  /* AsterAudioClipFlags. */
} AsterAudioClipDesc;

typedef struct {
    float    gain;
    float    pan;
    float    playback_rate;
    bool     loop;
    uint8_t  priority;
    uint16_t reserved;
    uint64_t user_tag;
} AsterAudioPlayParams;

typedef struct {
    const char *voice_id;
    const char *name;
    const char *lang;
    bool        is_local;
    bool        is_default;
} AsterSpeechVoiceInfo;

typedef struct {
    const char *text;
    size_t      text_len;
    const char *voice_id;
    const char *lang;
    float       rate;
    float       pitch;
    float       volume;
} AsterSpeechSpeakParams;

typedef struct {
    const char *lang;
    bool        continuous;
    bool        interim_results;
    uint8_t     max_alternatives;
} AsterSpeechAsrParams;

/* =========================================================================
 * 4. Module 1: AsterMediaAudioOut (Raw Audio Output Track)
 *    Adapts ALSA, TinyALSA (/dev/snd/pcm*), OSS, MCU I2S DMA, CoreAudio, etc.
 * ========================================================================= */

typedef enum {
    ASTER_AUDIO_OUT_CAP_PUSH          = 1u << 0, /* Supports write_frames(). */
    ASTER_AUDIO_OUT_CAP_PULL_CALLBACK = 1u << 1, /* Invokes pull_cb from audio/DMA thread. */
    ASTER_AUDIO_OUT_CAP_HW_VOLUME     = 1u << 2,
    ASTER_AUDIO_OUT_CAP_MULTI_TRACK   = 1u << 3, /* Reserved for MID/FULL multi-track sinks. */
    ASTER_AUDIO_OUT_CAP_CLIP_PLAY     = 1u << 4, /* Optional direct clip/SFX fast-path. */
    ASTER_AUDIO_OUT_CAP_ADPCM         = 1u << 5
} AsterMediaAudioOutCaps;

typedef uint32_t (*AsterMediaAudioPullFn)(void *opaque, void *dst_pcm, uint32_t frames);

typedef struct AsterMediaAudioOut {
    uint32_t    struct_size;
    uint32_t    abi_version;
    const char *name;              /* e.g. "tinyalsa", "alsa", "esp32-i2s", "raw-pcm" */
    void       *context;
    uint32_t    caps;              /* Bitmask of AsterMediaAudioOutCaps. */
    uint32_t    supported_formats; /* Bitmask of AsterAudioFormat. */
    uint32_t    preferred_rate_hz;
    uint8_t     preferred_channels;
    uint8_t     reserved[3];
    uint16_t    max_tracks;        /* 1 in TINY; >1 reserved for MID/FULL. */
    uint16_t    max_sfx_voices;    /* 0 if clip fast-path unused. */

    AsterStatus (*init)(void *ctx, AsterMediaEventSink sink);
    void        (*shutdown)(void *ctx);

    /* Raw audio track lifecycle (required for raw track / ALSA / TinyALSA / I2S). */
    AsterStatus (*open_track)(void *ctx, const AsterMediaAudioTrackConfig *cfg,
                              AsterMediaAudioPullFn pull_cb, void *pull_opaque,
                              AsterMediaAudioTrack **out_track);
    void        (*close_track)(void *ctx, AsterMediaAudioTrack *track);
    AsterStatus (*write_frames)(void *ctx, AsterMediaAudioTrack *track,
                                const void *data, uint32_t frames, uint32_t *out_written);
    AsterStatus (*start)(void *ctx, AsterMediaAudioTrack *track);
    AsterStatus (*stop)(void *ctx, AsterMediaAudioTrack *track);
    AsterStatus (*drain)(void *ctx, AsterMediaAudioTrack *track);
    AsterStatus (*set_volume)(void *ctx, AsterMediaAudioTrack *track, float volume);
    AsterStatus (*set_muted)(void *ctx, AsterMediaAudioTrack *track, bool muted);

    /* Optional low-latency clip fast-path (if provider owns a mixer / DSP). */
    AsterStatus (*clip_create_raw)(void *ctx, const AsterAudioClipDesc *desc, AsterAudioClip **out_clip);
    void        (*clip_destroy)(void *ctx, AsterAudioClip *clip);
    AsterStatus (*clip_play)(void *ctx, AsterAudioClip *clip, const AsterAudioPlayParams *params,
                             uint64_t *out_voice_id);
    void        (*voice_stop)(void *ctx, uint64_t voice_id);
    void        (*voice_set_gain)(void *ctx, uint64_t voice_id, float gain);
} AsterMediaAudioOut;

/* =========================================================================
 * 5. Module 2: AsterMediaAudioIn (Raw Audio Capture / Mic Track)
 * ========================================================================= */

typedef enum {
    ASTER_AUDIO_IN_CAP_RING_CAPTURE = 1u << 0,
    ASTER_AUDIO_IN_CAP_HW_GAIN      = 1u << 1,
    ASTER_AUDIO_IN_CAP_AEC          = 1u << 2,
    ASTER_AUDIO_IN_CAP_NS           = 1u << 3
} AsterMediaAudioInCaps;

typedef struct AsterMediaAudioIn {
    uint32_t    struct_size;
    uint32_t    abi_version;
    const char *name;
    void       *context;
    uint32_t    caps;              /* Bitmask of AsterMediaAudioInCaps. */
    uint32_t    supported_formats; /* Bitmask of AsterAudioFormat. */
    uint32_t    preferred_rate_hz;
    uint8_t     preferred_channels;
    uint8_t     reserved[3];

    AsterStatus (*init)(void *ctx, AsterMediaEventSink sink);
    void        (*shutdown)(void *ctx);

    AsterStatus (*open_track)(void *ctx, const AsterMediaAudioTrackConfig *cfg,
                              AsterRing *out_ring, AsterMediaAudioTrack **out_track);
    AsterStatus (*start)(void *ctx, AsterMediaAudioTrack *track);
    AsterStatus (*stop)(void *ctx, AsterMediaAudioTrack *track);
    void        (*close_track)(void *ctx, AsterMediaAudioTrack *track);
    AsterStatus (*set_gain)(void *ctx, AsterMediaAudioTrack *track, float gain);
} AsterMediaAudioIn;

/* =========================================================================
 * 6. Module 3: AsterMediaVideoOut (Video Plane & Hole-Punch Compositor)
 * ========================================================================= */

typedef enum {
    ASTER_VIDEO_OUT_CAP_HOLE_PUNCH    = 1u << 0, /* Underlay/overlay hole-punch path. */
    ASTER_VIDEO_OUT_CAP_ROUNDED_CLIP  = 1u << 1, /* Optional HW rounded clip. */
    ASTER_VIDEO_OUT_CAP_DMA_BUF       = 1u << 2,
    ASTER_VIDEO_OUT_CAP_SNAPSHOT      = 1u << 3,
    ASTER_VIDEO_OUT_CAP_MULTI_SURFACE = 1u << 4  /* Reserved for MID/FULL PiP/multi-layer. */
} AsterMediaVideoOutCaps;

typedef struct AsterMediaVideoOut {
    uint32_t    struct_size;
    uint32_t    abi_version;
    const char *name;              /* e.g. "rk-rga-fbdev", "drm-plane", "bk-dma2d" */
    void       *context;
    uint32_t    caps;              /* Bitmask of AsterMediaVideoOutCaps. */
    uint32_t    supported_formats; /* Bitmask of AsterVideoFormat. */
    uint16_t    max_surfaces;
    uint16_t    reserved;

    AsterStatus (*init)(void *ctx, AsterMediaEventSink sink);
    void        (*shutdown)(void *ctx);

    AsterStatus (*create_surface)(void *ctx, uint64_t surface_id, AsterMediaVideoSurface **out_surface);
    void        (*destroy_surface)(void *ctx, AsterMediaVideoSurface *surface);
    AsterStatus (*set_viewport)(void *ctx, AsterMediaVideoSurface *surface, const AsterMediaViewport *vp);
    AsterStatus (*present_frame)(void *ctx, AsterMediaVideoSurface *surface, const AsterMediaVideoFrame *frame);
    AsterStatus (*snapshot)(void *ctx, AsterMediaVideoSurface *surface, AsterMediaSnapshot *out_snapshot);
} AsterMediaVideoOut;

/* =========================================================================
 * 7. Module 4: AsterMediaDecoder (Multi-Instance Priority-Routed Decoders)
 *    Decoders stay decoupled from ALSA/TinyALSA/RGA/DRM via AsterMediaDecoderHost.
 * ========================================================================= */

typedef enum {
    ASTER_DECODER_CAP_AUDIO      = 1u << 0,
    ASTER_DECODER_CAP_VIDEO      = 1u << 1,
    ASTER_DECODER_CAP_NATIVE_URI = 1u << 2, /* Direct non-HTTP schemes (rtsp://, etc.). */
    ASTER_DECODER_CAP_SEEKABLE   = 1u << 3,
    ASTER_DECODER_CAP_LIVE       = 1u << 4,
    ASTER_DECODER_CAP_HOLE_PUNCH = 1u << 5, /* Decoder handles hole-punching directly if no VideoOut. */
    ASTER_DECODER_CAP_SNAPSHOT   = 1u << 6
} AsterMediaDecoderCaps;

/* Borrowed host bridges passed to Decoders / Cameras at open time. */
typedef struct {
    const AsterMediaAudioOut *audio_out;     /* Registered AudioOut (may be NULL). */
    const AsterMediaVideoOut *video_out;     /* Registered VideoOut (may be NULL). */
    AsterMediaVideoSurface   *video_surface; /* Allocated surface on video_out (may be NULL). */
} AsterMediaDecoderHost;

typedef struct AsterMediaDecoder {
    uint32_t    struct_size;
    uint32_t    abi_version;
    const char *name;       /* Unique module name, e.g. "wav-pcm", "dr-mp3", "mjpeg-turbo", "vpu-h264" */
    void       *context;
    int32_t     priority;   /* Higher priority wins when multiple decoders match. */
    uint32_t    caps;       /* Bitmask of AsterMediaDecoderCaps. */

    AsterStatus (*init)(void *ctx, AsterMediaEventSink sink);
    void        (*shutdown)(void *ctx);

    AsterMediaCanPlay (*can_play_type)(void *ctx, const char *mime_type);
    bool              (*supports_uri_scheme)(void *ctx, const char *scheme);

    AsterStatus (*open_stream)(void *ctx, uint64_t session_id, AsterMediaKind kind,
                               AsterMediaByteSource *source, const AsterMediaDecoderHost *host,
                               AsterMediaSession **out_session);
    AsterStatus (*open_uri)(void *ctx, uint64_t session_id, AsterMediaKind kind,
                            const char *uri, const AsterMediaDecoderHost *host,
                            AsterMediaSession **out_session);
    void        (*close_session)(void *ctx, AsterMediaSession *session);

    AsterStatus (*play)(void *ctx, AsterMediaSession *session);
    AsterStatus (*pause)(void *ctx, AsterMediaSession *session);
    AsterStatus (*seek)(void *ctx, AsterMediaSession *session, double position_ms);
    AsterStatus (*set_volume)(void *ctx, AsterMediaSession *session, float volume);
    AsterStatus (*set_muted)(void *ctx, AsterMediaSession *session, bool muted);
    AsterStatus (*set_loop)(void *ctx, AsterMediaSession *session, bool loop);
    AsterStatus (*set_playback_rate)(void *ctx, AsterMediaSession *session, float rate);

    /* Optional direct viewport/snapshot hooks when decoder manages its own display plane. */
    AsterStatus (*set_viewport)(void *ctx, AsterMediaSession *session, const AsterMediaViewport *vp);
    AsterStatus (*snapshot)(void *ctx, AsterMediaSession *session, AsterMediaSnapshot *out_snapshot);
} AsterMediaDecoder;

/* =========================================================================
 * 8. Module 5: AsterMediaCamera (Local Camera Capture: V4L2 / DVP / UVC)
 * ========================================================================= */

typedef enum {
    ASTER_CAMERA_CAP_PREVIEW    = 1u << 0,
    ASTER_CAMERA_CAP_SNAPSHOT   = 1u << 1,
    ASTER_CAMERA_CAP_MIRROR_X   = 1u << 2,
    ASTER_CAMERA_CAP_HOLE_PUNCH = 1u << 3
} AsterMediaCameraCaps;

typedef struct {
    const char *device_id; /* e.g. "0", "/dev/video0", "dvp0" */
    const char *label;     /* e.g. "Front UVC Camera" */
    uint32_t    default_width;
    uint32_t    default_height;
    uint32_t    default_fps;
    bool        is_front_facing;
} AsterMediaCameraInfo;

typedef struct {
    uint32_t width;
    uint32_t height;
    uint32_t fps;
    bool     mirror_x;
} AsterMediaCameraConfig;

typedef struct AsterMediaCamera {
    uint32_t    struct_size;
    uint32_t    abi_version;
    const char *name;
    void       *context;
    uint32_t    caps; /* Bitmask of AsterMediaCameraCaps. */

    AsterStatus (*init)(void *ctx, AsterMediaEventSink sink);
    void        (*shutdown)(void *ctx);

    size_t      (*list_devices)(void *ctx, AsterMediaCameraInfo *out_devices, size_t capacity);
    AsterStatus (*open_device)(void *ctx, uint64_t session_id, const char *device_id,
                               const AsterMediaCameraConfig *cfg, const AsterMediaDecoderHost *host,
                               AsterMediaSession **out_session);
    void        (*close_device)(void *ctx, AsterMediaSession *session);
    AsterStatus (*start)(void *ctx, AsterMediaSession *session);
    AsterStatus (*stop)(void *ctx, AsterMediaSession *session);
    AsterStatus (*set_viewport)(void *ctx, AsterMediaSession *session, const AsterMediaViewport *vp);
    AsterStatus (*snapshot)(void *ctx, AsterMediaSession *session, AsterMediaSnapshot *out_snapshot);
} AsterMediaCamera;

/* =========================================================================
 * 9. Module 6: AsterMediaTts (Speech Synthesis)
 * ========================================================================= */

typedef enum {
    ASTER_TTS_CAP_STREAMING = 1u << 0,
    ASTER_TTS_CAP_LOCAL     = 1u << 1,
    ASTER_TTS_CAP_CLOUD     = 1u << 2,
    ASTER_TTS_CAP_PAUSE     = 1u << 3,
    ASTER_TTS_CAP_BOUNDARY  = 1u << 4
} AsterMediaTtsCaps;

typedef struct AsterMediaTts {
    uint32_t    struct_size;
    uint32_t    abi_version;
    const char *name;
    void       *context;
    uint32_t    caps; /* Bitmask of AsterMediaTtsCaps. */

    AsterStatus (*init)(void *ctx, AsterMediaEventSink sink);
    void        (*shutdown)(void *ctx);

    size_t      (*list_voices)(void *ctx, AsterSpeechVoiceInfo *out_voices, size_t capacity);
    AsterStatus (*speak)(void *ctx, uint64_t utterance_id, const AsterSpeechSpeakParams *params,
                         const AsterMediaAudioOut *audio_out);
    void        (*cancel)(void *ctx, uint64_t utterance_id);
    AsterStatus (*pause)(void *ctx);
    AsterStatus (*resume)(void *ctx);
} AsterMediaTts;

/* =========================================================================
 * 10. Module 7: AsterMediaAsr (Speech Recognition / KWS)
 * ========================================================================= */

typedef enum {
    ASTER_ASR_CAP_STREAMING = 1u << 0,
    ASTER_ASR_CAP_LOCAL     = 1u << 1,
    ASTER_ASR_CAP_CLOUD     = 1u << 2,
    ASTER_ASR_CAP_INTERIM   = 1u << 3,
    ASTER_ASR_CAP_WAKEWORD  = 1u << 4
} AsterMediaAsrCaps;

typedef struct AsterMediaAsr {
    uint32_t    struct_size;
    uint32_t    abi_version;
    const char *name;
    void       *context;
    uint32_t    caps; /* Bitmask of AsterMediaAsrCaps. */

    AsterStatus (*init)(void *ctx, AsterMediaEventSink sink);
    void        (*shutdown)(void *ctx);

    AsterStatus (*start)(void *ctx, uint64_t asr_id, const AsterSpeechAsrParams *params,
                         const AsterMediaAudioIn *audio_in);
    void        (*stop)(void *ctx, uint64_t asr_id);
    void        (*abort)(void *ctx, uint64_t asr_id);
} AsterMediaAsr;

/* =========================================================================
 * 10b. External Live Stream Registry (EMB / Vendor C SDK / WebRTC -> <video>/<audio>)
 *      Allows any native producer (vendor embedded RTC C SDK, RTMP/RTSP/WHEP
 *      receiver, local camera push preview, or WebRTC engine) to publish a
 *      named live stream and bind it to <video>/<audio> via MediaStream or
 *      "aster-stream://<stream_id>". Works even when ASTER_RTC_ENABLE=0.
 * ========================================================================= */

typedef enum {
    ASTER_LIVE_STREAM_VIDEO      = 1u << 0,
    ASTER_LIVE_STREAM_AUDIO      = 1u << 1,
    ASTER_LIVE_STREAM_LOCAL      = 1u << 2,
    ASTER_LIVE_STREAM_REMOTE     = 1u << 3,
    ASTER_LIVE_STREAM_HOLE_PUNCH = 1u << 4,
    ASTER_LIVE_STREAM_SNAPSHOT   = 1u << 5
} AsterMediaLiveStreamFlags;

typedef struct {
    const char *stream_id;  /* Unique stream identifier, e.g. "pub-preview", "rtc-remote-1" */
    const char *label;      /* Optional human-readable label */
    uint32_t    flags;      /* Bitmask of AsterMediaLiveStreamFlags */
    uint32_t    width;      /* Initial video width (0 if unknown yet) */
    uint32_t    height;     /* Initial video height (0 if unknown yet) */
    uint32_t    audio_rate_hz;
    uint8_t     audio_channels;
    uint8_t     reserved[3];
    void       *context;

    /* Optional provider hooks invoked when <video>/<audio> attaches/detaches or updates controls. */
    AsterStatus (*on_attach)(void *ctx, const char *stream_id, const AsterMediaDecoderHost *host);
    void        (*on_detach)(void *ctx, const char *stream_id);
    AsterStatus (*set_viewport)(void *ctx, const char *stream_id, const AsterMediaViewport *vp);
    AsterStatus (*snapshot)(void *ctx, const char *stream_id, AsterMediaSnapshot *out_snapshot);
    AsterStatus (*set_muted)(void *ctx, const char *stream_id, bool muted);
    AsterStatus (*set_volume)(void *ctx, const char *stream_id, float volume);
    AsterStatus (*set_track_enabled)(void *ctx, const char *stream_id, bool is_video, bool enabled);
} AsterMediaLiveStreamDesc;

typedef struct {
    const char *stream_id;
    const char *label;
    uint32_t    flags;
    uint32_t    width;
    uint32_t    height;
    uint32_t    audio_rate_hz;
    uint8_t     audio_channels;
    bool        video_enabled;
    bool        audio_enabled;
} AsterMediaLiveStreamInfo;

AsterStatus aster_media_live_stream_register(Aster *owner, const AsterMediaLiveStreamDesc *desc);
AsterStatus aster_media_live_stream_unregister(Aster *owner, const char *stream_id);
AsterStatus aster_media_live_stream_push_video_argb(Aster *owner, const char *stream_id,
                                                    uint32_t width, uint32_t height,
                                                    uint32_t stride_bytes,
                                                    const uint32_t *argb8888);
AsterStatus aster_media_live_stream_notify_frame(Aster *owner, const char *stream_id,
                                                 uint32_t width, uint32_t height);
AsterStatus aster_media_live_stream_push_audio_pcm(Aster *owner, const char *stream_id,
                                                   uint32_t sample_rate_hz, uint8_t channels,
                                                   const int16_t *pcm, uint32_t frames);
size_t      aster_media_live_stream_count(Aster *owner);
AsterStatus aster_media_live_stream_info(Aster *owner, size_t index, AsterMediaLiveStreamInfo *out_info);
bool        aster_media_live_stream_find(Aster *owner, const char *stream_id, AsterMediaLiveStreamInfo *out_info);

/* =========================================================================
 * 11. Per-Module Registration & Lookup APIs (Independent & Composable)
 * ========================================================================= */

AsterStatus aster_media_register_audio_out(Aster *owner, const AsterMediaAudioOut *mod);
void        aster_media_unregister_audio_out(Aster *owner);
const AsterMediaAudioOut *aster_media_get_audio_out(Aster *owner);

AsterStatus aster_media_register_audio_in(Aster *owner, const AsterMediaAudioIn *mod);
void        aster_media_unregister_audio_in(Aster *owner);
const AsterMediaAudioIn *aster_media_get_audio_in(Aster *owner);

AsterStatus aster_media_register_video_out(Aster *owner, const AsterMediaVideoOut *mod);
void        aster_media_unregister_video_out(Aster *owner);
const AsterMediaVideoOut *aster_media_get_video_out(Aster *owner);

AsterStatus aster_media_register_decoder(Aster *owner, const AsterMediaDecoder *mod);
AsterStatus aster_media_unregister_decoder(Aster *owner, const char *name);
size_t      aster_media_decoder_count(Aster *owner);
const AsterMediaDecoder *aster_media_get_decoder(Aster *owner, size_t index);

AsterStatus aster_media_register_camera(Aster *owner, const AsterMediaCamera *mod);
void        aster_media_unregister_camera(Aster *owner);
const AsterMediaCamera *aster_media_get_camera(Aster *owner);

AsterStatus aster_media_register_tts(Aster *owner, const AsterMediaTts *mod);
void        aster_media_unregister_tts(Aster *owner);
const AsterMediaTts *aster_media_get_tts(Aster *owner);

AsterStatus aster_media_register_asr(Aster *owner, const AsterMediaAsr *mod);
void        aster_media_unregister_asr(Aster *owner);
const AsterMediaAsr *aster_media_get_asr(Aster *owner);

#ifdef __cplusplus
}
#endif

#endif /* ASTER_MEDIA_H */
