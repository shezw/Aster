/*
 * Aster | A S T E R
 * Modular Media Core: Per-Module Registry, Priority Decoder Routing,
 * Video Surface/Hole-Punch Sync, Event Queue & aster.emb Projection | 2026-12-09
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 */
#include "media_internal.h"
#include "internal.h"
#include "aster/resource.h"
#if EMB_ENABLE
#include "aster/emb.h"
#endif
#include <math.h>
#include <string.h>

enum {
    MEDIA_EVENT_QUEUE_CAP = 64,
    MEDIA_MAX_LISTENERS   = 16,
    MEDIA_TEXT_BUF_MAX    = 512
};

typedef struct {
    AsterMediaEvent ev;
    char            text_copy[MEDIA_TEXT_BUF_MAX];
} QueuedMediaEvent;

typedef struct {
    uint64_t             id;
    AsterMediaListenerFn fn;
    void                *opaque;
} MediaListener;

typedef struct MediaVideoEntry {
    struct MediaVideoEntry  *next;
    void                    *dom_node;
    uint64_t                 session_id;
    AsterMediaSession       *session;
    AsterMediaVideoSurface  *surface;
    const AsterMediaDecoder *decoder;
    const AsterMediaCamera  *camera;
    char                     live_stream_id[64];
    uint32_t                 video_w;
    uint32_t                 video_h;
    AsterMediaViewport       last_vp;
    bool                     has_last_vp;
    bool                     seen_in_paint;
} MediaVideoEntry;

enum { MEDIA_LIVE_MAX_SESSIONS = 8 };

typedef struct MediaLiveStream {
    struct MediaLiveStream  *next;
    char                     stream_id[64];
    char                     label[64];
    AsterMediaLiveStreamDesc desc;
    bool                     video_enabled;
    bool                     audio_enabled;
    bool                     muted;
    float                    volume;
    uint32_t                 width;
    uint32_t                 height;
    uint32_t                *frame_buf;
    size_t                   frame_buf_bytes;
    uint32_t                 frame_w;
    uint32_t                 frame_h;
    bool                     has_frame;
    AsterMediaAudioTrack    *audio_track;
    uint32_t                 audio_track_rate;
    uint8_t                  audio_track_ch;
    uint64_t                 sessions[MEDIA_LIVE_MAX_SESSIONS];
    size_t                   session_count;
} MediaLiveStream;

typedef struct MediaControlEntry {
    struct MediaControlEntry *next;
    void                     *dom_node;
    AsterMediaControlState    state;
} MediaControlEntry;

typedef struct {
    Aster *owner;

    /* 7 Independent Registered Media Modules */
    bool                  has_audio_out;
    AsterMediaAudioOut    audio_out;
    AsterMediaAudioTrack *emb_out_track;
    uint32_t              emb_out_rate;
    uint8_t               emb_out_channels;

    bool                  has_audio_in;
    AsterMediaAudioIn     audio_in;
    AsterMediaAudioTrack *emb_in_track;
    AsterRing            *emb_in_ring;
    uint8_t               emb_in_channels;

    bool               has_video_out;
    AsterMediaVideoOut video_out;
    uint16_t           active_surfaces;

    AsterMediaDecoder  decoders[ASTER_MEDIA_MAX_DECODERS];
    size_t             decoder_count;

    bool               has_camera;
    AsterMediaCamera   camera;

    bool               has_tts;
    AsterMediaTts      tts;

    bool               has_asr;
    AsterMediaAsr      asr;

    /* Thread-safe event ring (any module -> Aster main loop). */
    AsterLock        lock;
    bool             lock_ready;
    QueuedMediaEvent queue[MEDIA_EVENT_QUEUE_CAP];
    uint32_t         q_head;
    uint32_t         q_tail;
    uint32_t         q_count;

    uint64_t                  next_id;
    MediaListener             listeners[MEDIA_MAX_LISTENERS];
    MediaVideoEntry          *videos;
    MediaLiveStream          *live_streams;
    MediaControlEntry        *controls;
    AsterMediaControlActionFn control_handler;
    void                     *control_handler_opaque;
    AsterMediaStreamOpenFn    stream_opener;
    void                     *stream_opener_opaque;

#if EMB_ENABLE
    bool emb_umbrella_bound;
    bool emb_audio_out_bound;
    bool emb_audio_in_bound;
    bool emb_video_out_bound;
    bool emb_camera_bound;
    bool emb_tts_bound;
    bool emb_asr_bound;
    bool emb_stream_bound;
#endif
} MediaCore;

/* =========================================================================
 * Build Profile (USE_AUDIO_SOLUTION / USE_VIDEO_SOLUTION)
 * ========================================================================= */

static const char *tier_name(uint8_t tier)
{
    switch (tier) {
    case ASTER_MEDIA_TIER_TINY: return "tiny";
    case ASTER_MEDIA_TIER_MID:  return "mid";
    case ASTER_MEDIA_TIER_FULL: return "full";
    default:                    return "none";
    }
}

void aster_media_get_build_profile(AsterMediaBuildProfile *out_profile)
{
    if (!out_profile) return;
    memset(out_profile, 0, sizeof(*out_profile));
    out_profile->audio_tier = (uint8_t)ASTER_AUDIO_SOLUTION;
    out_profile->video_tier = (uint8_t)ASTER_VIDEO_SOLUTION;
    out_profile->audio_multitrack_reserved = (ASTER_AUDIO_SOLUTION >= ASTER_MEDIA_TIER_MID);
    out_profile->video_multisurf_reserved  = (ASTER_VIDEO_SOLUTION >= ASTER_MEDIA_TIER_MID);
    out_profile->max_audio_tracks          = (uint16_t)ASTER_MEDIA_MAX_AUDIO_TRACKS;
    out_profile->max_video_surfaces        = (uint16_t)ASTER_MEDIA_MAX_VIDEO_SURFACES;
    out_profile->audio_tier_name           = tier_name(out_profile->audio_tier);
    out_profile->video_tier_name           = tier_name(out_profile->video_tier);
}

/* =========================================================================
 * Thread-Safe Event Sink & Core Lifecycle
 * ========================================================================= */

static void media_sink_emit(void *ctx, const AsterMediaEvent *ev)
{
    MediaCore *mc = (MediaCore *)ctx;
    if (!mc || !ev || !mc->lock_ready) return;

    aster_lock_acquire(mc->owner, &mc->lock);
    if (mc->q_count < MEDIA_EVENT_QUEUE_CAP) {
        QueuedMediaEvent *slot = &mc->queue[mc->q_tail];
        slot->ev = *ev;
        if (ev->text && ev->text_len > 0u) {
            size_t n = ev->text_len < (MEDIA_TEXT_BUF_MAX - 1u)
                ? ev->text_len : (MEDIA_TEXT_BUF_MAX - 1u);
            memcpy(slot->text_copy, ev->text, n);
            slot->text_copy[n] = '\0';
            slot->ev.text = slot->text_copy;
            slot->ev.text_len = n;
        } else {
            slot->text_copy[0] = '\0';
            slot->ev.text = NULL;
            slot->ev.text_len = 0u;
        }
        mc->q_tail = (mc->q_tail + 1u) % MEDIA_EVENT_QUEUE_CAP;
        ++mc->q_count;
    }
    aster_lock_release(mc->owner, &mc->lock);
}

static AsterMediaEventSink media_make_sink(MediaCore *mc)
{
    AsterMediaEventSink sink = { .context = mc, .emit = media_sink_emit };
    return sink;
}

static bool media_pending_core(void *media_core)
{
    MediaCore *mc = (MediaCore *)media_core;
    if (!mc || !mc->lock_ready) return false;
    aster_lock_acquire(mc->owner, &mc->lock);
    bool has = (mc->q_count > 0u);
    aster_lock_release(mc->owner, &mc->lock);
    return has;
}

void aster_media_pump_core(void *media_core)
{
    MediaCore *mc = (MediaCore *)media_core;
    if (!mc || !mc->lock_ready) return;

    for (unsigned budget = 0; budget < MEDIA_EVENT_QUEUE_CAP; ++budget) {
        QueuedMediaEvent item;
        bool has_item = false;
        aster_lock_acquire(mc->owner, &mc->lock);
        if (mc->q_count > 0u) {
            item = mc->queue[mc->q_head];
            if (item.ev.text) item.ev.text = item.text_copy;
            mc->q_head = (mc->q_head + 1u) % MEDIA_EVENT_QUEUE_CAP;
            --mc->q_count;
            has_item = true;
        }
        aster_lock_release(mc->owner, &mc->lock);
        if (!has_item) break;

        for (size_t i = 0; i < MEDIA_MAX_LISTENERS; ++i) {
            if (mc->listeners[i].id != 0u && mc->listeners[i].fn) {
                mc->listeners[i].fn(mc->listeners[i].opaque, &item.ev);
            }
        }
    }
}

#if EMB_ENABLE
static void emb_unbind_name(Aster *owner, bool *bound_flag, const char *name)
{
    if (*bound_flag) {
        (void)aster_emb_unregister(owner, name);
        *bound_flag = false;
    }
}
static void emb_bind_umbrella(MediaCore *mc);
#if ASTER_AUDIO_SOLUTION != ASTER_MEDIA_TIER_NONE
static void emb_bind_audio_out(MediaCore *mc);
static void emb_bind_audio_in(MediaCore *mc);
#endif
#if ASTER_VIDEO_SOLUTION != ASTER_MEDIA_TIER_NONE
static void emb_bind_video_out(MediaCore *mc);
static void emb_bind_camera(MediaCore *mc);
#endif
static void emb_bind_tts(MediaCore *mc);
static void emb_bind_asr(MediaCore *mc);
static void emb_bind_stream(MediaCore *mc);
#endif

static void free_live_stream(MediaCore *mc, MediaLiveStream *ls)
{
    if (!mc || !ls) return;
    if (ls->audio_track && mc->has_audio_out && mc->audio_out.close_track) {
        if (mc->audio_out.stop) (void)mc->audio_out.stop(mc->audio_out.context, ls->audio_track);
        mc->audio_out.close_track(mc->audio_out.context, ls->audio_track);
        ls->audio_track = NULL;
    }
    if (ls->frame_buf) {
        aster_free(mc->owner, ls->frame_buf);
        ls->frame_buf = NULL;
        ls->frame_buf_bytes = 0u;
    }
    aster_free(mc->owner, ls);
}

static void media_core_close(void *media_core)
{
    MediaCore *mc = (MediaCore *)media_core;
    if (!mc) return;
    Aster *owner = mc->owner;

#if EMB_ENABLE
    emb_unbind_name(owner, &mc->emb_stream_bound, "media.stream");
    emb_unbind_name(owner, &mc->emb_asr_bound, "media.asr");
    emb_unbind_name(owner, &mc->emb_tts_bound, "media.tts");
    emb_unbind_name(owner, &mc->emb_camera_bound, "media.camera");
    emb_unbind_name(owner, &mc->emb_video_out_bound, "media.videoOut");
    emb_unbind_name(owner, &mc->emb_audio_in_bound, "media.audioIn");
    emb_unbind_name(owner, &mc->emb_audio_out_bound, "media.audioOut");
    emb_unbind_name(owner, &mc->emb_umbrella_bound, "media");
#endif

    while (mc->controls) {
        MediaControlEntry *c = mc->controls;
        mc->controls = c->next;
        aster_free(owner, c);
    }
    mc->control_handler = NULL;
    mc->control_handler_opaque = NULL;
    mc->stream_opener = NULL;
    mc->stream_opener_opaque = NULL;

    while (mc->videos) {
        MediaVideoEntry *v = mc->videos;
        mc->videos = v->next;
        if (v->surface && mc->has_video_out && mc->video_out.destroy_surface) {
            mc->video_out.destroy_surface(mc->video_out.context, v->surface);
        }
        aster_free(owner, v);
    }
    mc->active_surfaces = 0u;

    while (mc->live_streams) {
        MediaLiveStream *ls = mc->live_streams;
        mc->live_streams = ls->next;
        free_live_stream(mc, ls);
    }

    if (mc->has_asr && mc->asr.shutdown) mc->asr.shutdown(mc->asr.context);
    mc->has_asr = false;

    if (mc->has_tts && mc->tts.shutdown) mc->tts.shutdown(mc->tts.context);
    mc->has_tts = false;

    if (mc->has_camera && mc->camera.shutdown) mc->camera.shutdown(mc->camera.context);
    mc->has_camera = false;

    for (size_t i = 0; i < mc->decoder_count; ++i) {
        if (mc->decoders[i].shutdown) mc->decoders[i].shutdown(mc->decoders[i].context);
    }
    mc->decoder_count = 0u;

    if (mc->has_video_out && mc->video_out.shutdown) mc->video_out.shutdown(mc->video_out.context);
    mc->has_video_out = false;

    if (mc->has_audio_in && mc->audio_in.shutdown) mc->audio_in.shutdown(mc->audio_in.context);
    mc->has_audio_in = false;

    if (mc->has_audio_out && mc->audio_out.shutdown) mc->audio_out.shutdown(mc->audio_out.context);
    mc->has_audio_out = false;

    if (mc->lock_ready) {
        aster_lock_destroy(owner, &mc->lock);
        mc->lock_ready = false;
    }
    owner->media = NULL;
    owner->media_close = NULL;
    owner->media_pump = NULL;
    owner->media_pending = NULL;
    aster_free(owner, mc);
}

static MediaCore *ensure_media(Aster *owner)
{
    if (!owner) return NULL;
    if (owner->media) return (MediaCore *)owner->media;
    MediaCore *mc = (MediaCore *)aster_allocate(owner, sizeof(*mc));
    if (!mc) return NULL;
    memset(mc, 0, sizeof(*mc));
    mc->owner = owner;
    mc->next_id = 1u;
    if (!aster_lock_init(owner, &mc->lock, ASTER_LOCK_MUTEX)) {
        aster_free(owner, mc);
        return NULL;
    }
    mc->lock_ready = true;
    owner->media = mc;
    owner->media_close = media_core_close;
    owner->media_pump = aster_media_pump_core;
    owner->media_pending = media_pending_core;
    return mc;
}

/* =========================================================================
 * Per-Module Registration & Lookup APIs (7 Independent Modules)
 * ========================================================================= */

AsterStatus aster_media_register_audio_out(Aster *owner, const AsterMediaAudioOut *mod)
{
    if (!owner || !mod) return ASTER_INVALID;
    if (mod->struct_size != sizeof(AsterMediaAudioOut) ||
        mod->abi_version != ASTER_MEDIA_ABI_VERSION || !mod->name || !*mod->name) {
        return ASTER_INVALID;
    }
#if ASTER_AUDIO_SOLUTION == ASTER_MEDIA_TIER_NONE
    return ASTER_UNSUPPORTED;
#else
    MediaCore *mc = ensure_media(owner);
    if (!mc) return ASTER_NOMEM;
    aster_media_unregister_audio_out(owner);

    mc->audio_out = *mod;
    if (mc->audio_out.max_tracks == 0u) mc->audio_out.max_tracks = 1u;
    if (mc->audio_out.max_tracks > ASTER_MEDIA_MAX_AUDIO_TRACKS) {
        mc->audio_out.max_tracks = (uint16_t)ASTER_MEDIA_MAX_AUDIO_TRACKS;
    }
    if (mc->audio_out.init) {
        AsterStatus st = mc->audio_out.init(mc->audio_out.context, media_make_sink(mc));
        if (st != ASTER_OK) {
            memset(&mc->audio_out, 0, sizeof(mc->audio_out));
            return st;
        }
    }
    mc->has_audio_out = true;
#if EMB_ENABLE
    emb_bind_umbrella(mc);
    emb_bind_audio_out(mc);
#endif
    return ASTER_OK;
#endif
}

void aster_media_unregister_audio_out(Aster *owner)
{
    MediaCore *mc = owner ? (MediaCore *)owner->media : NULL;
    if (!mc || !mc->has_audio_out) return;
    if (mc->emb_out_track) {
        if (mc->audio_out.stop) (void)mc->audio_out.stop(mc->audio_out.context, mc->emb_out_track);
        if (mc->audio_out.close_track) mc->audio_out.close_track(mc->audio_out.context, mc->emb_out_track);
        mc->emb_out_track = NULL;
    }
#if EMB_ENABLE
    emb_unbind_name(owner, &mc->emb_audio_out_bound, "media.audioOut");
#endif
    if (mc->audio_out.shutdown) mc->audio_out.shutdown(mc->audio_out.context);
    memset(&mc->audio_out, 0, sizeof(mc->audio_out));
    mc->has_audio_out = false;
}

const AsterMediaAudioOut *aster_media_get_audio_out(Aster *owner)
{
    MediaCore *mc = owner ? (MediaCore *)owner->media : NULL;
    return (mc && mc->has_audio_out) ? &mc->audio_out : NULL;
}

AsterStatus aster_media_register_audio_in(Aster *owner, const AsterMediaAudioIn *mod)
{
    if (!owner || !mod) return ASTER_INVALID;
    if (mod->struct_size != sizeof(AsterMediaAudioIn) ||
        mod->abi_version != ASTER_MEDIA_ABI_VERSION || !mod->name || !*mod->name) {
        return ASTER_INVALID;
    }
#if ASTER_AUDIO_SOLUTION == ASTER_MEDIA_TIER_NONE
    return ASTER_UNSUPPORTED;
#else
    MediaCore *mc = ensure_media(owner);
    if (!mc) return ASTER_NOMEM;
    aster_media_unregister_audio_in(owner);

    mc->audio_in = *mod;
    if (mc->audio_in.init) {
        AsterStatus st = mc->audio_in.init(mc->audio_in.context, media_make_sink(mc));
        if (st != ASTER_OK) {
            memset(&mc->audio_in, 0, sizeof(mc->audio_in));
            return st;
        }
    }
    mc->has_audio_in = true;
#if EMB_ENABLE
    emb_bind_umbrella(mc);
    emb_bind_audio_in(mc);
#endif
    return ASTER_OK;
#endif
}

void aster_media_unregister_audio_in(Aster *owner)
{
    MediaCore *mc = owner ? (MediaCore *)owner->media : NULL;
    if (!mc || !mc->has_audio_in) return;
    if (mc->emb_in_track) {
        if (mc->audio_in.stop) (void)mc->audio_in.stop(mc->audio_in.context, mc->emb_in_track);
        if (mc->audio_in.close_track) mc->audio_in.close_track(mc->audio_in.context, mc->emb_in_track);
        mc->emb_in_track = NULL;
    }
    if (mc->emb_in_ring) {
        aster_ring_destroy(mc->emb_in_ring);
        mc->emb_in_ring = NULL;
    }
#if EMB_ENABLE
    emb_unbind_name(owner, &mc->emb_audio_in_bound, "media.audioIn");
#endif
    if (mc->audio_in.shutdown) mc->audio_in.shutdown(mc->audio_in.context);
    memset(&mc->audio_in, 0, sizeof(mc->audio_in));
    mc->has_audio_in = false;
}

const AsterMediaAudioIn *aster_media_get_audio_in(Aster *owner)
{
    MediaCore *mc = owner ? (MediaCore *)owner->media : NULL;
    return (mc && mc->has_audio_in) ? &mc->audio_in : NULL;
}

AsterStatus aster_media_register_video_out(Aster *owner, const AsterMediaVideoOut *mod)
{
    if (!owner || !mod) return ASTER_INVALID;
    if (mod->struct_size != sizeof(AsterMediaVideoOut) ||
        mod->abi_version != ASTER_MEDIA_ABI_VERSION || !mod->name || !*mod->name) {
        return ASTER_INVALID;
    }
#if ASTER_VIDEO_SOLUTION == ASTER_MEDIA_TIER_NONE
    return ASTER_UNSUPPORTED;
#else
    MediaCore *mc = ensure_media(owner);
    if (!mc) return ASTER_NOMEM;
    aster_media_unregister_video_out(owner);

    mc->video_out = *mod;
    if (mc->video_out.max_surfaces == 0u) mc->video_out.max_surfaces = 1u;
    if (mc->video_out.max_surfaces > ASTER_MEDIA_MAX_VIDEO_SURFACES) {
        mc->video_out.max_surfaces = (uint16_t)ASTER_MEDIA_MAX_VIDEO_SURFACES;
    }
    if (mc->video_out.init) {
        AsterStatus st = mc->video_out.init(mc->video_out.context, media_make_sink(mc));
        if (st != ASTER_OK) {
            memset(&mc->video_out, 0, sizeof(mc->video_out));
            return st;
        }
    }
    mc->has_video_out = true;
#if EMB_ENABLE
    emb_bind_umbrella(mc);
    emb_bind_video_out(mc);
#endif
    return ASTER_OK;
#endif
}

void aster_media_unregister_video_out(Aster *owner)
{
    MediaCore *mc = owner ? (MediaCore *)owner->media : NULL;
    if (!mc || !mc->has_video_out) return;
#if EMB_ENABLE
    emb_unbind_name(owner, &mc->emb_video_out_bound, "media.videoOut");
#endif
    if (mc->video_out.shutdown) mc->video_out.shutdown(mc->video_out.context);
    memset(&mc->video_out, 0, sizeof(mc->video_out));
    mc->has_video_out = false;
    mc->active_surfaces = 0u;
}

const AsterMediaVideoOut *aster_media_get_video_out(Aster *owner)
{
    MediaCore *mc = owner ? (MediaCore *)owner->media : NULL;
    return (mc && mc->has_video_out) ? &mc->video_out : NULL;
}

AsterStatus aster_media_register_decoder(Aster *owner, const AsterMediaDecoder *mod)
{
    if (!owner || !mod) return ASTER_INVALID;
    if (mod->struct_size != sizeof(AsterMediaDecoder) ||
        mod->abi_version != ASTER_MEDIA_ABI_VERSION || !mod->name || !*mod->name) {
        return ASTER_INVALID;
    }
    bool wants_audio = (mod->caps & ASTER_DECODER_CAP_AUDIO) != 0u;
    bool wants_video = (mod->caps & ASTER_DECODER_CAP_VIDEO) != 0u;
    if (wants_audio && !wants_video && ASTER_AUDIO_SOLUTION == ASTER_MEDIA_TIER_NONE) {
        return ASTER_UNSUPPORTED;
    }
    if (wants_video && !wants_audio && ASTER_VIDEO_SOLUTION == ASTER_MEDIA_TIER_NONE) {
        return ASTER_UNSUPPORTED;
    }
    if (!wants_audio && !wants_video &&
        ASTER_AUDIO_SOLUTION == ASTER_MEDIA_TIER_NONE &&
        ASTER_VIDEO_SOLUTION == ASTER_MEDIA_TIER_NONE) {
        return ASTER_UNSUPPORTED;
    }

    MediaCore *mc = ensure_media(owner);
    if (!mc) return ASTER_NOMEM;

    /* Replace if same name already exists, otherwise append up to limit. */
    for (size_t i = 0; i < mc->decoder_count; ++i) {
        if (strcmp(mc->decoders[i].name, mod->name) == 0) {
            (void)aster_media_unregister_decoder(owner, mod->name);
            break;
        }
    }
    if (mc->decoder_count >= ASTER_MEDIA_MAX_DECODERS) return ASTER_NOMEM;

    AsterMediaDecoder copy = *mod;
    if (ASTER_AUDIO_SOLUTION == ASTER_MEDIA_TIER_NONE) copy.caps &= ~ASTER_DECODER_CAP_AUDIO;
    if (ASTER_VIDEO_SOLUTION == ASTER_MEDIA_TIER_NONE) copy.caps &= ~ASTER_DECODER_CAP_VIDEO;

    if (copy.init) {
        AsterStatus st = copy.init(copy.context, media_make_sink(mc));
        if (st != ASTER_OK) return st;
    }

    /* Insert sorted by descending priority. */
    size_t pos = mc->decoder_count;
    while (pos > 0u && mc->decoders[pos - 1u].priority < copy.priority) {
        mc->decoders[pos] = mc->decoders[pos - 1u];
        --pos;
    }
    mc->decoders[pos] = copy;
    ++mc->decoder_count;
#if EMB_ENABLE
    emb_bind_umbrella(mc);
#endif
    return ASTER_OK;
}

AsterStatus aster_media_unregister_decoder(Aster *owner, const char *name)
{
    MediaCore *mc = owner ? (MediaCore *)owner->media : NULL;
    if (!mc || !name || !*name) return ASTER_INVALID;
    for (size_t i = 0; i < mc->decoder_count; ++i) {
        if (strcmp(mc->decoders[i].name, name) == 0) {
            if (mc->decoders[i].shutdown) mc->decoders[i].shutdown(mc->decoders[i].context);
            for (size_t j = i + 1u; j < mc->decoder_count; ++j) {
                mc->decoders[j - 1u] = mc->decoders[j];
            }
            --mc->decoder_count;
            memset(&mc->decoders[mc->decoder_count], 0, sizeof(mc->decoders[0]));
            return ASTER_OK;
        }
    }
    return ASTER_NOT_FOUND;
}

size_t aster_media_decoder_count(Aster *owner)
{
    MediaCore *mc = owner ? (MediaCore *)owner->media : NULL;
    return mc ? mc->decoder_count : 0u;
}

const AsterMediaDecoder *aster_media_get_decoder(Aster *owner, size_t index)
{
    MediaCore *mc = owner ? (MediaCore *)owner->media : NULL;
    if (!mc || index >= mc->decoder_count) return NULL;
    return &mc->decoders[index];
}

AsterStatus aster_media_register_camera(Aster *owner, const AsterMediaCamera *mod)
{
    if (!owner || !mod) return ASTER_INVALID;
    if (mod->struct_size != sizeof(AsterMediaCamera) ||
        mod->abi_version != ASTER_MEDIA_ABI_VERSION || !mod->name || !*mod->name) {
        return ASTER_INVALID;
    }
#if ASTER_VIDEO_SOLUTION == ASTER_MEDIA_TIER_NONE
    return ASTER_UNSUPPORTED;
#else
    MediaCore *mc = ensure_media(owner);
    if (!mc) return ASTER_NOMEM;
    aster_media_unregister_camera(owner);

    mc->camera = *mod;
    if (mc->camera.init) {
        AsterStatus st = mc->camera.init(mc->camera.context, media_make_sink(mc));
        if (st != ASTER_OK) {
            memset(&mc->camera, 0, sizeof(mc->camera));
            return st;
        }
    }
    mc->has_camera = true;
#if EMB_ENABLE
    emb_bind_umbrella(mc);
    emb_bind_camera(mc);
#endif
    return ASTER_OK;
#endif
}

void aster_media_unregister_camera(Aster *owner)
{
    MediaCore *mc = owner ? (MediaCore *)owner->media : NULL;
    if (!mc || !mc->has_camera) return;
#if EMB_ENABLE
    emb_unbind_name(owner, &mc->emb_camera_bound, "media.camera");
#endif
    if (mc->camera.shutdown) mc->camera.shutdown(mc->camera.context);
    memset(&mc->camera, 0, sizeof(mc->camera));
    mc->has_camera = false;
}

const AsterMediaCamera *aster_media_get_camera(Aster *owner)
{
    MediaCore *mc = owner ? (MediaCore *)owner->media : NULL;
    return (mc && mc->has_camera) ? &mc->camera : NULL;
}

AsterStatus aster_media_register_tts(Aster *owner, const AsterMediaTts *mod)
{
    if (!owner || !mod) return ASTER_INVALID;
    if (mod->struct_size != sizeof(AsterMediaTts) ||
        mod->abi_version != ASTER_MEDIA_ABI_VERSION || !mod->name || !*mod->name) {
        return ASTER_INVALID;
    }
    MediaCore *mc = ensure_media(owner);
    if (!mc) return ASTER_NOMEM;
    aster_media_unregister_tts(owner);

    mc->tts = *mod;
    if (mc->tts.init) {
        AsterStatus st = mc->tts.init(mc->tts.context, media_make_sink(mc));
        if (st != ASTER_OK) {
            memset(&mc->tts, 0, sizeof(mc->tts));
            return st;
        }
    }
    mc->has_tts = true;
#if EMB_ENABLE
    emb_bind_umbrella(mc);
    emb_bind_tts(mc);
#endif
    return ASTER_OK;
}

void aster_media_unregister_tts(Aster *owner)
{
    MediaCore *mc = owner ? (MediaCore *)owner->media : NULL;
    if (!mc || !mc->has_tts) return;
#if EMB_ENABLE
    emb_unbind_name(owner, &mc->emb_tts_bound, "media.tts");
#endif
    if (mc->tts.shutdown) mc->tts.shutdown(mc->tts.context);
    memset(&mc->tts, 0, sizeof(mc->tts));
    mc->has_tts = false;
}

const AsterMediaTts *aster_media_get_tts(Aster *owner)
{
    MediaCore *mc = owner ? (MediaCore *)owner->media : NULL;
    return (mc && mc->has_tts) ? &mc->tts : NULL;
}

AsterStatus aster_media_register_asr(Aster *owner, const AsterMediaAsr *mod)
{
    if (!owner || !mod) return ASTER_INVALID;
    if (mod->struct_size != sizeof(AsterMediaAsr) ||
        mod->abi_version != ASTER_MEDIA_ABI_VERSION || !mod->name || !*mod->name) {
        return ASTER_INVALID;
    }
    MediaCore *mc = ensure_media(owner);
    if (!mc) return ASTER_NOMEM;
    aster_media_unregister_asr(owner);

    mc->asr = *mod;
    if (mc->asr.init) {
        AsterStatus st = mc->asr.init(mc->asr.context, media_make_sink(mc));
        if (st != ASTER_OK) {
            memset(&mc->asr, 0, sizeof(mc->asr));
            return st;
        }
    }
    mc->has_asr = true;
#if EMB_ENABLE
    emb_bind_umbrella(mc);
    emb_bind_asr(mc);
#endif
    return ASTER_OK;
}

void aster_media_unregister_asr(Aster *owner)
{
    MediaCore *mc = owner ? (MediaCore *)owner->media : NULL;
    if (!mc || !mc->has_asr) return;
#if EMB_ENABLE
    emb_unbind_name(owner, &mc->emb_asr_bound, "media.asr");
#endif
    if (mc->asr.shutdown) mc->asr.shutdown(mc->asr.context);
    memset(&mc->asr, 0, sizeof(mc->asr));
    mc->has_asr = false;
}

const AsterMediaAsr *aster_media_get_asr(Aster *owner)
{
    MediaCore *mc = owner ? (MediaCore *)owner->media : NULL;
    return (mc && mc->has_asr) ? &mc->asr : NULL;
}

/* =========================================================================
 * Routing & Listener Helpers
 * ========================================================================= */

uint64_t aster_media_next_id(Aster *owner)
{
    MediaCore *mc = ensure_media(owner);
    if (!mc) return 0u;
    return mc->next_id++;
}

uint64_t aster_media_add_listener(Aster *owner, AsterMediaListenerFn fn, void *opaque)
{
    MediaCore *mc = ensure_media(owner);
    if (!mc || !fn) return 0u;
    for (size_t i = 0; i < MEDIA_MAX_LISTENERS; ++i) {
        if (mc->listeners[i].id == 0u) {
            uint64_t id = mc->next_id++;
            mc->listeners[i].id = id;
            mc->listeners[i].fn = fn;
            mc->listeners[i].opaque = opaque;
            return id;
        }
    }
    return 0u;
}

static void maybe_free_idle_media(MediaCore *mc)
{
    if (!mc) return;
    if (mc->has_audio_out || mc->has_audio_in || mc->has_video_out ||
        mc->decoder_count > 0u || mc->has_camera || mc->has_tts || mc->has_asr ||
        mc->videos || mc->live_streams || mc->controls || mc->control_handler || mc->stream_opener) {
        return;
    }
    for (size_t i = 0; i < MEDIA_MAX_LISTENERS; ++i) {
        if (mc->listeners[i].id != 0u) return;
    }
    media_core_close(mc);
}

void aster_media_remove_listener(Aster *owner, uint64_t listener_id)
{
    MediaCore *mc = owner ? (MediaCore *)owner->media : NULL;
    if (!mc || !listener_id) return;
    for (size_t i = 0; i < MEDIA_MAX_LISTENERS; ++i) {
        if (mc->listeners[i].id == listener_id) {
            mc->listeners[i].id = 0u;
            mc->listeners[i].fn = NULL;
            mc->listeners[i].opaque = NULL;
            maybe_free_idle_media(mc);
            return;
        }
    }
}

bool aster_media_has_playback_backend(Aster *owner)
{
    MediaCore *mc = owner ? (MediaCore *)owner->media : NULL;
    if (!mc) return false;
    return mc->decoder_count > 0u || mc->has_camera || mc->live_streams != NULL;
}

AsterMediaCanPlay aster_media_can_play_type(Aster *owner, const char *mime_type)
{
    MediaCore *mc = owner ? (MediaCore *)owner->media : NULL;
    if (!mc || !mime_type || !*mime_type) return ASTER_MEDIA_PLAY_NONE;
    if (ASTER_AUDIO_SOLUTION == ASTER_MEDIA_TIER_NONE && strncmp(mime_type, "audio/", 6) == 0) {
        return ASTER_MEDIA_PLAY_NONE;
    }
    if (ASTER_VIDEO_SOLUTION == ASTER_MEDIA_TIER_NONE && strncmp(mime_type, "video/", 6) == 0) {
        return ASTER_MEDIA_PLAY_NONE;
    }
    AsterMediaCanPlay best = ASTER_MEDIA_PLAY_NONE;
    for (size_t i = 0; i < mc->decoder_count; ++i) {
        const AsterMediaDecoder *d = &mc->decoders[i];
        if (!d->can_play_type) continue;
        AsterMediaCanPlay r = d->can_play_type(d->context, mime_type);
        if (r > best) best = r;
        if (best == ASTER_MEDIA_PLAY_PROBABLY) break;
    }
    return best;
}

const AsterMediaDecoder *aster_media_match_decoder(Aster *owner, AsterMediaKind kind,
                                                   const char *scheme, const char *mime_type)
{
    MediaCore *mc = owner ? (MediaCore *)owner->media : NULL;
    if (!mc) return NULL;
    bool need_video = (kind == ASTER_MEDIA_KIND_VIDEO || kind == ASTER_MEDIA_KIND_CAMERA);
    bool need_audio = (kind == ASTER_MEDIA_KIND_AUDIO || kind == ASTER_MEDIA_KIND_MIC);

    /* Pass 1: exact scheme match for native URIs (e.g. rtsp://). */
    if (scheme && *scheme) {
        for (size_t i = 0; i < mc->decoder_count; ++i) {
            const AsterMediaDecoder *d = &mc->decoders[i];
            if (need_video && !(d->caps & ASTER_DECODER_CAP_VIDEO)) continue;
            if (need_audio && !(d->caps & ASTER_DECODER_CAP_AUDIO)) continue;
            if (d->supports_uri_scheme && d->supports_uri_scheme(d->context, scheme)) {
                return d;
            }
        }
    }
    /* Pass 2: MIME match when MIME is known. */
    if (mime_type && *mime_type) {
        const AsterMediaDecoder *maybe = NULL;
        for (size_t i = 0; i < mc->decoder_count; ++i) {
            const AsterMediaDecoder *d = &mc->decoders[i];
            if (need_video && !(d->caps & ASTER_DECODER_CAP_VIDEO)) continue;
            if (need_audio && !(d->caps & ASTER_DECODER_CAP_AUDIO)) continue;
            if (!d->can_play_type) continue;
            AsterMediaCanPlay cp = d->can_play_type(d->context, mime_type);
            if (cp == ASTER_MEDIA_PLAY_PROBABLY) return d;
            if (cp == ASTER_MEDIA_PLAY_MAYBE && !maybe) maybe = d;
        }
        if (maybe) return maybe;
    }
    /* Pass 3: highest-priority decoder supporting the requested kind. */
    for (size_t i = 0; i < mc->decoder_count; ++i) {
        const AsterMediaDecoder *d = &mc->decoders[i];
        if (need_video && !(d->caps & ASTER_DECODER_CAP_VIDEO)) continue;
        if (need_audio && !(d->caps & ASTER_DECODER_CAP_AUDIO)) continue;
        return d;
    }
    return NULL;
}

/* =========================================================================
 * Zero-Copy Mounted / Local Resource ByteSource
 * ========================================================================= */

typedef struct {
    Aster               *owner;
    AsterResource       *res;
    AsterMediaByteSource iface;
    char                *uri_copy;
    char                *mime_copy;
} ResourceByteSource;

static AsterStatus res_src_read(void *ctx, uint8_t *dst, size_t max_len, size_t *out_read)
{
    ResourceByteSource *s = (ResourceByteSource *)ctx;
    if (!s || !s->res || !dst || !out_read) return ASTER_INVALID;
    return aster_resource_read(s->res, dst, max_len, out_read);
}

static AsterStatus res_src_seek(void *ctx, uint64_t offset)
{
    ResourceByteSource *s = (ResourceByteSource *)ctx;
    if (!s || !s->res) return ASTER_INVALID;
    return aster_resource_seek(s->res, offset);
}

static void res_src_close(void *ctx)
{
    ResourceByteSource *s = (ResourceByteSource *)ctx;
    if (!s) return;
    Aster *owner = s->owner;
    if (s->res) aster_resource_close(s->res);
    if (s->uri_copy) aster_free(owner, s->uri_copy);
    if (s->mime_copy) aster_free(owner, s->mime_copy);
    aster_free(owner, s);
}

AsterStatus aster_media_open_resource_source(Aster *owner, const char *path,
                                             const char *mime_hint,
                                             AsterMediaByteSource **out_source)
{
    if (!owner || !path || !*path || !out_source) return ASTER_INVALID;
    *out_source = NULL;
    AsterResource *res = NULL;
    AsterStatus st = aster_resource_open(owner, path, &res);
    if (st != ASTER_OK) return st;

    ResourceByteSource *s = (ResourceByteSource *)aster_allocate(owner, sizeof(*s));
    if (!s) {
        aster_resource_close(res);
        return ASTER_NOMEM;
    }
    memset(s, 0, sizeof(*s));
    s->owner = owner;
    s->res = res;

    size_t plen = strlen(path);
    s->uri_copy = (char *)aster_allocate(owner, plen + 1u);
    if (!s->uri_copy) { res_src_close(s); return ASTER_NOMEM; }
    memcpy(s->uri_copy, path, plen + 1u);

    if (mime_hint && *mime_hint) {
        size_t mlen = strlen(mime_hint);
        s->mime_copy = (char *)aster_allocate(owner, mlen + 1u);
        if (!s->mime_copy) { res_src_close(s); return ASTER_NOMEM; }
        memcpy(s->mime_copy, mime_hint, mlen + 1u);
    }

    s->iface.context    = s;
    s->iface.uri        = s->uri_copy;
    s->iface.mime_type  = s->mime_copy;
    s->iface.total_size = aster_resource_size(res);
    s->iface.flags      = ASTER_MEDIA_SRC_SEEKABLE;
    s->iface.read       = res_src_read;
    s->iface.seek       = res_src_seek;
    s->iface.close      = res_src_close;

    *out_source = &s->iface;
    return ASTER_OK;
}

AsterStatus aster_media_set_stream_opener(Aster *owner, AsterMediaStreamOpenFn fn, void *context)
{
    if (!owner) return ASTER_INVALID;
    if (!fn) {
        MediaCore *mc = (MediaCore *)owner->media;
        if (mc) {
            mc->stream_opener = NULL;
            mc->stream_opener_opaque = NULL;
            maybe_free_idle_media(mc);
        }
        return ASTER_OK;
    }
    MediaCore *mc = ensure_media(owner);
    if (!mc) return ASTER_NOMEM;
    mc->stream_opener = fn;
    mc->stream_opener_opaque = context;
    return ASTER_OK;
}

AsterStatus aster_media_open_stream_source(Aster *owner, const char *uri,
                                           const char *mime_hint,
                                           AsterMediaByteSource **out_source)
{
    if (!owner || !uri || !*uri || !out_source) return ASTER_INVALID;
    *out_source = NULL;
    MediaCore *mc = (MediaCore *)owner->media;
    if (!mc || !mc->stream_opener) return ASTER_UNSUPPORTED;
    return mc->stream_opener(mc->stream_opener_opaque, uri, mime_hint, out_source);
}

/* =========================================================================
 * VideoOut Surface Management & Active <video> Node Registry
 * ========================================================================= */

AsterStatus aster_media_video_surface_alloc(Aster *owner, uint64_t surface_id,
                                            AsterMediaVideoSurface **out_surface)
{
    if (!out_surface) return ASTER_INVALID;
    *out_surface = NULL;
#if ASTER_VIDEO_SOLUTION == ASTER_MEDIA_TIER_NONE
    (void)owner; (void)surface_id;
    return ASTER_UNSUPPORTED;
#else
    MediaCore *mc = owner ? (MediaCore *)owner->media : NULL;
    if (!mc || !mc->has_video_out || !mc->video_out.create_surface) return ASTER_UNSUPPORTED;
    uint16_t cap = mc->video_out.max_surfaces;
    if (cap > ASTER_MEDIA_MAX_VIDEO_SURFACES) cap = (uint16_t)ASTER_MEDIA_MAX_VIDEO_SURFACES;
    if (mc->active_surfaces >= cap) return ASTER_BUSY;
    AsterStatus st = mc->video_out.create_surface(mc->video_out.context, surface_id, out_surface);
    if (st == ASTER_OK && *out_surface) ++mc->active_surfaces;
    return st;
#endif
}

void aster_media_video_surface_free(Aster *owner, AsterMediaVideoSurface *surface)
{
    MediaCore *mc = owner ? (MediaCore *)owner->media : NULL;
    if (!mc || !surface) return;
    if (mc->has_video_out && mc->video_out.destroy_surface) {
        mc->video_out.destroy_surface(mc->video_out.context, surface);
    }
    if (mc->active_surfaces > 0u) --mc->active_surfaces;
}

static MediaVideoEntry *find_video_entry(MediaCore *mc, void *dom_node)
{
    for (MediaVideoEntry *e = mc ? mc->videos : NULL; e; e = e->next) {
        if (e->dom_node == dom_node) return e;
    }
    return NULL;
}

AsterStatus aster_media_video_attach(Aster *owner, void *dom_node, uint64_t session_id,
                                     AsterMediaSession *session,
                                     AsterMediaVideoSurface *surface,
                                     const AsterMediaDecoder *decoder,
                                     const AsterMediaCamera *camera)
{
    if (!owner || !dom_node || !session) return ASTER_INVALID;
#if ASTER_VIDEO_SOLUTION == ASTER_MEDIA_TIER_NONE
    (void)session_id; (void)surface; (void)decoder; (void)camera;
    return ASTER_UNSUPPORTED;
#else
    MediaCore *mc = ensure_media(owner);
    if (!mc) return ASTER_NOMEM;
    MediaVideoEntry *e = find_video_entry(mc, dom_node);
    if (!e) {
        e = (MediaVideoEntry *)aster_allocate(owner, sizeof(*e));
        if (!e) return ASTER_NOMEM;
        memset(e, 0, sizeof(*e));
        e->dom_node = dom_node;
        e->next = mc->videos;
        mc->videos = e;
    }
    e->session_id = session_id;
    e->session = session;
    e->surface = surface;
    e->decoder = decoder;
    e->camera = camera;
    e->live_stream_id[0] = '\0';
    e->has_last_vp = false;
    return ASTER_OK;
#endif
}

static MediaLiveStream *find_live_stream_locked(MediaCore *mc, const char *stream_id)
{
    if (!mc || !stream_id || !*stream_id) return NULL;
    for (MediaLiveStream *ls = mc->live_streams; ls; ls = ls->next) {
        if (strcmp(ls->stream_id, stream_id) == 0) return ls;
    }
    return NULL;
}

AsterStatus aster_media_video_attach_live_stream(Aster *owner, void *dom_node, uint64_t session_id,
                                                 const char *stream_id,
                                                 AsterMediaVideoSurface *surface)
{
    if (!owner || !dom_node || !stream_id || !*stream_id) return ASTER_INVALID;
#if ASTER_VIDEO_SOLUTION == ASTER_MEDIA_TIER_NONE
    (void)session_id; (void)surface;
    return ASTER_UNSUPPORTED;
#else
    MediaCore *mc = ensure_media(owner);
    if (!mc) return ASTER_NOMEM;
    MediaVideoEntry *e = find_video_entry(mc, dom_node);
    if (!e) {
        e = (MediaVideoEntry *)aster_allocate(owner, sizeof(*e));
        if (!e) return ASTER_NOMEM;
        memset(e, 0, sizeof(*e));
        e->dom_node = dom_node;
        e->next = mc->videos;
        mc->videos = e;
    }
    e->session_id = session_id;
    e->session = NULL;
    e->surface = surface;
    e->decoder = NULL;
    e->camera = NULL;
    size_t slen = strlen(stream_id);
    if (slen >= sizeof(e->live_stream_id)) slen = sizeof(e->live_stream_id) - 1u;
    memcpy(e->live_stream_id, stream_id, slen);
    e->live_stream_id[slen] = '\0';
    e->has_last_vp = false;
    aster_lock_acquire(owner, &mc->lock);
    MediaLiveStream *ls = find_live_stream_locked(mc, e->live_stream_id);
    if (ls && ls->width > 0u && ls->height > 0u) {
        e->video_w = ls->width;
        e->video_h = ls->height;
    }
    aster_lock_release(owner, &mc->lock);
    return ASTER_OK;
#endif
}

static void push_viewport(MediaCore *mc, MediaVideoEntry *e, const AsterMediaViewport *vp)
{
    if (e->surface && mc->has_video_out && mc->video_out.set_viewport) {
        (void)mc->video_out.set_viewport(mc->video_out.context, e->surface, vp);
    }
    if (e->live_stream_id[0]) {
        aster_lock_acquire(mc->owner, &mc->lock);
        MediaLiveStream *ls = find_live_stream_locked(mc, e->live_stream_id);
        AsterStatus (*fn)(void *, const char *, const AsterMediaViewport *) = ls ? ls->desc.set_viewport : NULL;
        void *lctx = ls ? ls->desc.context : NULL;
        aster_lock_release(mc->owner, &mc->lock);
        if (fn) (void)fn(lctx, e->live_stream_id, vp);
    } else if (e->decoder && e->decoder->set_viewport && e->session) {
        (void)e->decoder->set_viewport(e->decoder->context, e->session, vp);
    } else if (e->camera && e->camera->set_viewport && e->session) {
        (void)e->camera->set_viewport(e->camera->context, e->session, vp);
    }
}

void aster_media_video_detach(Aster *owner, void *dom_node)
{
    MediaCore *mc = owner ? (MediaCore *)owner->media : NULL;
    if (!mc || !dom_node) return;
    MediaVideoEntry **pp = &mc->videos;
    while (*pp) {
        MediaVideoEntry *e = *pp;
        if (e->dom_node == dom_node) {
            if (e->has_last_vp && (e->last_vp.flags & ASTER_MEDIA_VP_VISIBLE)) {
                AsterMediaViewport hidden = e->last_vp;
                hidden.flags &= ~ASTER_MEDIA_VP_VISIBLE;
                push_viewport(mc, e, &hidden);
            }
            *pp = e->next;
            aster_free(owner, e);
            return;
        }
        pp = &e->next;
    }
}

void aster_media_video_set_size(Aster *owner, void *dom_node, uint32_t w, uint32_t h)
{
    MediaCore *mc = owner ? (MediaCore *)owner->media : NULL;
    MediaVideoEntry *e = find_video_entry(mc, dom_node);
    if (!e) return;
    e->video_w = w;
    e->video_h = h;
}

bool aster_media_has_hole_punch_video(Aster *owner)
{
    MediaCore *mc = owner ? (MediaCore *)owner->media : NULL;
    if (!mc || !mc->videos) return false;
    for (MediaVideoEntry *e = mc->videos; e; e = e->next) {
        bool hp = false;
        if (aster_media_video_query(owner, e->dom_node, NULL, NULL, &hp) && hp) return true;
    }
    return false;
}

bool aster_media_video_query(Aster *owner, void *dom_node,
                             uint32_t *out_w, uint32_t *out_h, bool *out_hole_punch)
{
    MediaCore *mc = owner ? (MediaCore *)owner->media : NULL;
    MediaVideoEntry *e = find_video_entry(mc, dom_node);
    if (!e) return false;
    if (out_w) *out_w = e->video_w;
    if (out_h) *out_h = e->video_h;
    if (out_hole_punch) {
        bool hp = false;
        if (e->live_stream_id[0]) {
            aster_lock_acquire(owner, &mc->lock);
            MediaLiveStream *ls = find_live_stream_locked(mc, e->live_stream_id);
            if (ls) {
                if (ls->desc.flags & ASTER_LIVE_STREAM_HOLE_PUNCH) {
                    hp = true;
                } else if (!(ls->desc.flags & ASTER_LIVE_STREAM_SNAPSHOT) &&
                           e->surface && mc->has_video_out &&
                           (mc->video_out.caps & ASTER_VIDEO_OUT_CAP_HOLE_PUNCH)) {
                    hp = true;
                }
            }
            aster_lock_release(owner, &mc->lock);
        } else {
            if (e->surface && mc->has_video_out && (mc->video_out.caps & ASTER_VIDEO_OUT_CAP_HOLE_PUNCH)) hp = true;
            if (e->decoder && (e->decoder->caps & ASTER_DECODER_CAP_HOLE_PUNCH)) hp = true;
            if (e->camera && (e->camera->caps & ASTER_CAMERA_CAP_HOLE_PUNCH)) hp = true;
        }
        *out_hole_punch = hp;
    }
    return true;
}

static bool vp_equal(const AsterMediaViewport *a, const AsterMediaViewport *b)
{
    return a->dst_x == b->dst_x && a->dst_y == b->dst_y &&
           a->dst_w == b->dst_w && a->dst_h == b->dst_h &&
           a->clip_x == b->clip_x && a->clip_y == b->clip_y &&
           a->clip_w == b->clip_w && a->clip_h == b->clip_h &&
           a->src_x == b->src_x && a->src_y == b->src_y &&
           a->src_w == b->src_w && a->src_h == b->src_h &&
           a->z_order == b->z_order && a->flags == b->flags &&
           fabsf(a->opacity - b->opacity) < 1e-4f &&
           fabsf(a->corner_radius[0] - b->corner_radius[0]) < 0.05f &&
           fabsf(a->corner_radius[1] - b->corner_radius[1]) < 0.05f &&
           fabsf(a->corner_radius[2] - b->corner_radius[2]) < 0.05f &&
           fabsf(a->corner_radius[3] - b->corner_radius[3]) < 0.05f;
}

void aster_media_video_update_viewport(Aster *owner, void *dom_node,
                                       const AsterMediaViewport *vp)
{
    MediaCore *mc = owner ? (MediaCore *)owner->media : NULL;
    MediaVideoEntry *e = find_video_entry(mc, dom_node);
    if (!e || !vp) return;
    e->seen_in_paint = true;
    if (!e->has_last_vp || !vp_equal(&e->last_vp, vp)) {
        e->last_vp = *vp;
        e->has_last_vp = true;
        push_viewport(mc, e, vp);
    }
}

typedef struct {
    Aster    *owner;
    uint32_t *pixels;
} LiveSnapBuf;

static void live_snap_release(void *ctx)
{
    LiveSnapBuf *b = (LiveSnapBuf *)ctx;
    if (!b) return;
    Aster *owner = b->owner;
    if (b->pixels) aster_free(owner, b->pixels);
    aster_free(owner, b);
}

bool aster_media_video_snapshot(Aster *owner, void *dom_node, AsterMediaSnapshot *out_snap)
{
    static const uint32_t k_disabled_black[4] = {
        0xFF000000u, 0xFF000000u, 0xFF000000u, 0xFF000000u
    };
    MediaCore *mc = owner ? (MediaCore *)owner->media : NULL;
    MediaVideoEntry *e = find_video_entry(mc, dom_node);
    if (!e || !out_snap) return false;
    memset(out_snap, 0, sizeof(*out_snap));
    if (e->live_stream_id[0]) {
        aster_lock_acquire(owner, &mc->lock);
        MediaLiveStream *ls = find_live_stream_locked(mc, e->live_stream_id);
        if (!ls) {
            aster_lock_release(owner, &mc->lock);
            return false;
        }
        if (!ls->video_enabled) {
            aster_lock_release(owner, &mc->lock);
            out_snap->width = 2u;
            out_snap->height = 2u;
            out_snap->stride_bytes = 8u;
            out_snap->argb8888 = k_disabled_black;
            out_snap->release_ctx = NULL;
            out_snap->release = NULL;
            return true;
        }
        if (ls->has_frame && ls->frame_buf && ls->frame_w > 0u && ls->frame_h > 0u) {
            size_t bytes = (size_t)ls->frame_w * (size_t)ls->frame_h * sizeof(uint32_t);
            LiveSnapBuf *b = (LiveSnapBuf *)aster_allocate(owner, sizeof(*b));
            uint32_t *copy = b ? (uint32_t *)aster_allocate(owner, bytes) : NULL;
            if (b && copy) {
                memcpy(copy, ls->frame_buf, bytes);
                b->owner = owner;
                b->pixels = copy;
                out_snap->width = ls->frame_w;
                out_snap->height = ls->frame_h;
                out_snap->stride_bytes = ls->frame_w * (uint32_t)sizeof(uint32_t);
                out_snap->argb8888 = copy;
                out_snap->release_ctx = b;
                out_snap->release = live_snap_release;
                aster_lock_release(owner, &mc->lock);
                return true;
            }
            if (copy) aster_free(owner, copy);
            if (b) aster_free(owner, b);
            aster_lock_release(owner, &mc->lock);
            return false;
        }
        AsterStatus (*snap_fn)(void *, const char *, AsterMediaSnapshot *) = ls->desc.snapshot;
        void *lctx = ls->desc.context;
        aster_lock_release(owner, &mc->lock);
        if (snap_fn) {
            return snap_fn(lctx, e->live_stream_id, out_snap) == ASTER_OK &&
                   out_snap->argb8888 != NULL;
        }
    }
    if (e->surface && mc->has_video_out && mc->video_out.snapshot &&
        (mc->video_out.caps & ASTER_VIDEO_OUT_CAP_SNAPSHOT)) {
        return mc->video_out.snapshot(mc->video_out.context, e->surface, out_snap) == ASTER_OK &&
               out_snap->argb8888 != NULL;
    }
    if (e->decoder && e->decoder->snapshot && (e->decoder->caps & ASTER_DECODER_CAP_SNAPSHOT)) {
        return e->decoder->snapshot(e->decoder->context, e->session, out_snap) == ASTER_OK &&
               out_snap->argb8888 != NULL;
    }
    if (e->camera && e->camera->snapshot && (e->camera->caps & ASTER_CAMERA_CAP_SNAPSHOT)) {
        return e->camera->snapshot(e->camera->context, e->session, out_snap) == ASTER_OK &&
               out_snap->argb8888 != NULL;
    }
    return false;
}

/* =========================================================================
 * External Live Stream Registry Implementation
 * ========================================================================= */

static void live_stream_emit_to_sessions(MediaCore *mc, const uint64_t *sids, size_t count,
                                         const AsterMediaEvent *tpl)
{
    for (size_t i = 0; i < count; ++i) {
        if (!sids[i]) continue;
        AsterMediaEvent ev = *tpl;
        ev.target_id = sids[i];
        media_sink_emit(mc, &ev);
    }
}

AsterStatus aster_media_live_stream_register(Aster *owner, const AsterMediaLiveStreamDesc *desc)
{
    if (!owner || !desc || !desc->stream_id || !*desc->stream_id) return ASTER_INVALID;
    MediaCore *mc = ensure_media(owner);
    if (!mc) return ASTER_NOMEM;

    aster_lock_acquire(owner, &mc->lock);
    MediaLiveStream *ls = find_live_stream_locked(mc, desc->stream_id);
    bool created = false;
    if (!ls) {
        ls = (MediaLiveStream *)aster_allocate(owner, sizeof(*ls));
        if (!ls) {
            aster_lock_release(owner, &mc->lock);
            return ASTER_NOMEM;
        }
        memset(ls, 0, sizeof(*ls));
        ls->video_enabled = true;
        ls->audio_enabled = true;
        ls->volume = 1.0f;
        created = true;
    }
    size_t slen = strlen(desc->stream_id);
    if (slen >= sizeof(ls->stream_id)) slen = sizeof(ls->stream_id) - 1u;
    memcpy(ls->stream_id, desc->stream_id, slen);
    ls->stream_id[slen] = '\0';

    if (desc->label && *desc->label) {
        size_t llen = strlen(desc->label);
        if (llen >= sizeof(ls->label)) llen = sizeof(ls->label) - 1u;
        memcpy(ls->label, desc->label, llen);
        ls->label[llen] = '\0';
    } else {
        memcpy(ls->label, ls->stream_id, slen + 1u);
    }
    ls->desc = *desc;
    ls->desc.stream_id = ls->stream_id;
    ls->desc.label = ls->label;
    if (desc->width > 0u) ls->width = desc->width;
    if (desc->height > 0u) ls->height = desc->height;
    if (created) {
        ls->next = mc->live_streams;
        mc->live_streams = ls;
    }
    aster_lock_release(owner, &mc->lock);

#if EMB_ENABLE
    emb_bind_umbrella(mc);
    emb_bind_stream(mc);
#endif
    return ASTER_OK;
}

AsterStatus aster_media_live_stream_unregister(Aster *owner, const char *stream_id)
{
    if (!owner || !stream_id || !*stream_id) return ASTER_INVALID;
    MediaCore *mc = (MediaCore *)owner->media;
    if (!mc) return ASTER_NOT_FOUND;

    uint64_t sids[MEDIA_LIVE_MAX_SESSIONS];
    size_t scount = 0u;
    MediaLiveStream *removed = NULL;

    aster_lock_acquire(owner, &mc->lock);
    MediaLiveStream **pp = &mc->live_streams;
    while (*pp) {
        if (strcmp((*pp)->stream_id, stream_id) == 0) {
            removed = *pp;
            *pp = removed->next;
            scount = removed->session_count;
            if (scount > MEDIA_LIVE_MAX_SESSIONS) scount = MEDIA_LIVE_MAX_SESSIONS;
            if (scount > 0u) memcpy(sids, removed->sessions, scount * sizeof(uint64_t));
            break;
        }
        pp = &(*pp)->next;
    }
    aster_lock_release(owner, &mc->lock);

    if (!removed) return ASTER_NOT_FOUND;

    if (scount > 0u) {
        AsterMediaEvent ev;
        memset(&ev, 0, sizeof(ev));
        ev.kind = ASTER_MEDIA_EVT_ENDED;
        live_stream_emit_to_sessions(mc, sids, scount, &ev);
        aster_wake(owner);
    }
    free_live_stream(mc, removed);
    return ASTER_OK;
}

AsterStatus aster_media_live_stream_push_video_argb(Aster *owner, const char *stream_id,
                                                    uint32_t width, uint32_t height,
                                                    uint32_t stride_bytes,
                                                    const uint32_t *argb8888)
{
    if (!owner || !stream_id || !*stream_id || !argb8888 || !width || !height) return ASTER_INVALID;
    if (stride_bytes < width * sizeof(uint32_t)) return ASTER_INVALID;
    MediaCore *mc = (MediaCore *)owner->media;
    if (!mc) return ASTER_NOT_FOUND;

    size_t row_bytes = (size_t)width * sizeof(uint32_t);
    size_t total_bytes = row_bytes * (size_t)height;
    uint64_t sids[MEDIA_LIVE_MAX_SESSIONS];
    size_t scount = 0u;
    bool dim_changed = false;
    bool first_frame = false;
    bool has_audio = false;
    uint32_t arate = 0u;
    uint8_t ach = 0u;

    aster_lock_acquire(owner, &mc->lock);
    MediaLiveStream *ls = find_live_stream_locked(mc, stream_id);
    if (!ls) {
        aster_lock_release(owner, &mc->lock);
        return ASTER_NOT_FOUND;
    }
    if (ls->frame_buf_bytes < total_bytes) {
        uint32_t *nb = (uint32_t *)aster_allocate(owner, total_bytes);
        if (!nb) {
            aster_lock_release(owner, &mc->lock);
            return ASTER_NOMEM;
        }
        if (ls->frame_buf) aster_free(owner, ls->frame_buf);
        ls->frame_buf = nb;
        ls->frame_buf_bytes = total_bytes;
    }
    const uint8_t *src = (const uint8_t *)argb8888;
    uint8_t *dst = (uint8_t *)ls->frame_buf;
    if (stride_bytes == row_bytes) {
        memcpy(dst, src, total_bytes);
    } else {
        for (uint32_t y = 0; y < height; ++y) {
            memcpy(dst + (size_t)y * row_bytes, src + (size_t)y * stride_bytes, row_bytes);
        }
    }
    first_frame = !ls->has_frame;
    dim_changed = (ls->width != width || ls->height != height || first_frame);
    ls->frame_w = width;
    ls->frame_h = height;
    ls->width = width;
    ls->height = height;
    ls->has_frame = true;
    ls->desc.flags |= (ASTER_LIVE_STREAM_VIDEO | ASTER_LIVE_STREAM_SNAPSHOT);
    has_audio = (ls->desc.flags & ASTER_LIVE_STREAM_AUDIO) != 0u;
    arate = ls->desc.audio_rate_hz;
    ach = ls->desc.audio_channels;
    scount = ls->session_count;
    if (scount > MEDIA_LIVE_MAX_SESSIONS) scount = MEDIA_LIVE_MAX_SESSIONS;
    if (scount > 0u) memcpy(sids, ls->sessions, scount * sizeof(uint64_t));
    aster_lock_release(owner, &mc->lock);

    if (scount > 0u) {
        if (dim_changed) {
            AsterMediaEvent meta;
            memset(&meta, 0, sizeof(meta));
            meta.kind = ASTER_MEDIA_EVT_LOADED_METADATA;
            meta.u.metadata.duration_ms = -1.0;
            meta.u.metadata.video_width = width;
            meta.u.metadata.video_height = height;
            meta.u.metadata.audio_rate_hz = arate;
            meta.u.metadata.audio_channels = ach;
            meta.u.metadata.has_video = true;
            meta.u.metadata.has_audio = has_audio;
            live_stream_emit_to_sessions(mc, sids, scount, &meta);
        }
        if (first_frame) {
            AsterMediaEvent cp;
            memset(&cp, 0, sizeof(cp));
            cp.kind = ASTER_MEDIA_EVT_CAN_PLAY;
            live_stream_emit_to_sessions(mc, sids, scount, &cp);
        }
        AsterMediaEvent vf;
        memset(&vf, 0, sizeof(vf));
        vf.kind = ASTER_MEDIA_EVT_VIDEO_FRAME;
        live_stream_emit_to_sessions(mc, sids, scount, &vf);
        aster_wake(owner);
    }
    return ASTER_OK;
}

AsterStatus aster_media_live_stream_notify_frame(Aster *owner, const char *stream_id,
                                                 uint32_t width, uint32_t height)
{
    if (!owner || !stream_id || !*stream_id) return ASTER_INVALID;
    MediaCore *mc = (MediaCore *)owner->media;
    if (!mc) return ASTER_NOT_FOUND;

    uint64_t sids[MEDIA_LIVE_MAX_SESSIONS];
    size_t scount = 0u;
    bool dim_changed = false;
    bool has_audio = false;
    uint32_t cur_w = 0u, cur_h = 0u, arate = 0u;
    uint8_t ach = 0u;

    aster_lock_acquire(owner, &mc->lock);
    MediaLiveStream *ls = find_live_stream_locked(mc, stream_id);
    if (!ls) {
        aster_lock_release(owner, &mc->lock);
        return ASTER_NOT_FOUND;
    }
    if (width > 0u && height > 0u && (ls->width != width || ls->height != height)) {
        ls->width = width;
        ls->height = height;
        dim_changed = true;
    }
    cur_w = ls->width;
    cur_h = ls->height;
    has_audio = (ls->desc.flags & ASTER_LIVE_STREAM_AUDIO) != 0u;
    arate = ls->desc.audio_rate_hz;
    ach = ls->desc.audio_channels;
    scount = ls->session_count;
    if (scount > MEDIA_LIVE_MAX_SESSIONS) scount = MEDIA_LIVE_MAX_SESSIONS;
    if (scount > 0u) memcpy(sids, ls->sessions, scount * sizeof(uint64_t));
    aster_lock_release(owner, &mc->lock);

    if (scount > 0u) {
        if (dim_changed && cur_w > 0u && cur_h > 0u) {
            AsterMediaEvent meta;
            memset(&meta, 0, sizeof(meta));
            meta.kind = ASTER_MEDIA_EVT_LOADED_METADATA;
            meta.u.metadata.duration_ms = -1.0;
            meta.u.metadata.video_width = cur_w;
            meta.u.metadata.video_height = cur_h;
            meta.u.metadata.audio_rate_hz = arate;
            meta.u.metadata.audio_channels = ach;
            meta.u.metadata.has_video = true;
            meta.u.metadata.has_audio = has_audio;
            live_stream_emit_to_sessions(mc, sids, scount, &meta);
        }
        AsterMediaEvent vf;
        memset(&vf, 0, sizeof(vf));
        vf.kind = ASTER_MEDIA_EVT_VIDEO_FRAME;
        live_stream_emit_to_sessions(mc, sids, scount, &vf);
        aster_wake(owner);
    }
    return ASTER_OK;
}

AsterStatus aster_media_live_stream_push_audio_pcm(Aster *owner, const char *stream_id,
                                                   uint32_t sample_rate_hz, uint8_t channels,
                                                   const int16_t *pcm, uint32_t frames)
{
    if (!owner || !stream_id || !*stream_id || !pcm || !frames || !sample_rate_hz || !channels) {
        return ASTER_INVALID;
    }
    MediaCore *mc = (MediaCore *)owner->media;
    if (!mc) return ASTER_NOT_FOUND;

    aster_lock_acquire(owner, &mc->lock);
    MediaLiveStream *ls = find_live_stream_locked(mc, stream_id);
    if (!ls) {
        aster_lock_release(owner, &mc->lock);
        return ASTER_NOT_FOUND;
    }
    bool playable = ls->audio_enabled && !ls->muted;
    float vol = ls->volume;
    ls->desc.flags |= ASTER_LIVE_STREAM_AUDIO;
    ls->desc.audio_rate_hz = sample_rate_hz;
    ls->desc.audio_channels = channels;
    AsterMediaAudioTrack *track = ls->audio_track;
    bool need_open = playable && mc->has_audio_out && mc->audio_out.open_track &&
                     mc->audio_out.write_frames &&
                     (!track || ls->audio_track_rate != sample_rate_hz || ls->audio_track_ch != channels);
    if (need_open) {
        if (track && mc->audio_out.close_track) {
            if (mc->audio_out.stop) (void)mc->audio_out.stop(mc->audio_out.context, track);
            mc->audio_out.close_track(mc->audio_out.context, track);
            ls->audio_track = NULL;
            track = NULL;
        }
        AsterMediaAudioTrackConfig acfg = {
            .sample_rate_hz = sample_rate_hz,
            .channels = channels,
            .format = (uint32_t)ASTER_AUDIO_FMT_PCM_S16LE,
            .period_frames = 0u,
            .track_slot = 0u
        };
        if (mc->audio_out.open_track(mc->audio_out.context, &acfg, NULL, NULL, &track) == ASTER_OK && track) {
            ls->audio_track = track;
            ls->audio_track_rate = sample_rate_hz;
            ls->audio_track_ch = channels;
            if (mc->audio_out.set_volume) (void)mc->audio_out.set_volume(mc->audio_out.context, track, vol);
            if (mc->audio_out.start) (void)mc->audio_out.start(mc->audio_out.context, track);
        }
    }
    aster_lock_release(owner, &mc->lock);

    if (playable && track && mc->has_audio_out && mc->audio_out.write_frames) {
        uint32_t written = 0u;
        return mc->audio_out.write_frames(mc->audio_out.context, track, pcm, frames, &written);
    }
    return ASTER_OK;
}

size_t aster_media_live_stream_count(Aster *owner)
{
    MediaCore *mc = owner ? (MediaCore *)owner->media : NULL;
    if (!mc) return 0u;
    size_t n = 0u;
    aster_lock_acquire(owner, &mc->lock);
    for (MediaLiveStream *ls = mc->live_streams; ls; ls = ls->next) ++n;
    aster_lock_release(owner, &mc->lock);
    return n;
}

static void fill_live_stream_info(const MediaLiveStream *ls, AsterMediaLiveStreamInfo *out)
{
    out->stream_id = ls->stream_id;
    out->label = ls->label;
    out->flags = ls->desc.flags;
    out->width = ls->width;
    out->height = ls->height;
    out->audio_rate_hz = ls->desc.audio_rate_hz;
    out->audio_channels = ls->desc.audio_channels;
    out->video_enabled = ls->video_enabled;
    out->audio_enabled = ls->audio_enabled;
}

AsterStatus aster_media_live_stream_info(Aster *owner, size_t index, AsterMediaLiveStreamInfo *out_info)
{
    if (!owner || !out_info) return ASTER_INVALID;
    MediaCore *mc = (MediaCore *)owner->media;
    if (!mc) return ASTER_NOT_FOUND;
    aster_lock_acquire(owner, &mc->lock);
    size_t i = 0u;
    for (MediaLiveStream *ls = mc->live_streams; ls; ls = ls->next, ++i) {
        if (i == index) {
            fill_live_stream_info(ls, out_info);
            aster_lock_release(owner, &mc->lock);
            return ASTER_OK;
        }
    }
    aster_lock_release(owner, &mc->lock);
    return ASTER_NOT_FOUND;
}

bool aster_media_live_stream_find(Aster *owner, const char *stream_id, AsterMediaLiveStreamInfo *out_info)
{
    if (!owner || !stream_id || !*stream_id) return false;
    MediaCore *mc = (MediaCore *)owner->media;
    if (!mc) return false;
    aster_lock_acquire(owner, &mc->lock);
    MediaLiveStream *ls = find_live_stream_locked(mc, stream_id);
    if (ls && out_info) fill_live_stream_info(ls, out_info);
    bool found = (ls != NULL);
    aster_lock_release(owner, &mc->lock);
    return found;
}

AsterStatus aster_media_live_stream_attach_session(Aster *owner, const char *stream_id,
                                                   uint64_t session_id,
                                                   const AsterMediaDecoderHost *host)
{
    if (!owner || !stream_id || !*stream_id || !session_id) return ASTER_INVALID;
    MediaCore *mc = (MediaCore *)owner->media;
    if (!mc) return ASTER_NOT_FOUND;

    AsterStatus (*on_attach)(void *, const char *, const AsterMediaDecoderHost *) = NULL;
    void *lctx = NULL;
    uint32_t w = 0u, h = 0u, arate = 0u;
    uint8_t ach = 0u;
    bool has_v = false, has_a = false;

    aster_lock_acquire(owner, &mc->lock);
    MediaLiveStream *ls = find_live_stream_locked(mc, stream_id);
    if (!ls) {
        aster_lock_release(owner, &mc->lock);
        return ASTER_NOT_FOUND;
    }
    bool already = false;
    for (size_t i = 0; i < ls->session_count; ++i) {
        if (ls->sessions[i] == session_id) { already = true; break; }
    }
    if (!already) {
        if (ls->session_count >= MEDIA_LIVE_MAX_SESSIONS) {
            aster_lock_release(owner, &mc->lock);
            return ASTER_LIMIT;
        }
        ls->sessions[ls->session_count++] = session_id;
    }
    on_attach = ls->desc.on_attach;
    lctx = ls->desc.context;
    w = ls->width;
    h = ls->height;
    arate = ls->desc.audio_rate_hz;
    ach = ls->desc.audio_channels;
    has_v = (ls->desc.flags & ASTER_LIVE_STREAM_VIDEO) != 0u;
    has_a = (ls->desc.flags & ASTER_LIVE_STREAM_AUDIO) != 0u;
    aster_lock_release(owner, &mc->lock);

    if (on_attach) {
        AsterStatus st = on_attach(lctx, stream_id, host);
        if (st != ASTER_OK) {
            aster_media_live_stream_detach_session(owner, stream_id, session_id);
            return st;
        }
    }

    if (w > 0u && h > 0u) {
        AsterMediaEvent meta;
        memset(&meta, 0, sizeof(meta));
        meta.kind = ASTER_MEDIA_EVT_LOADED_METADATA;
        meta.target_id = session_id;
        meta.u.metadata.duration_ms = -1.0;
        meta.u.metadata.video_width = w;
        meta.u.metadata.video_height = h;
        meta.u.metadata.audio_rate_hz = arate;
        meta.u.metadata.audio_channels = ach;
        meta.u.metadata.has_video = has_v;
        meta.u.metadata.has_audio = has_a;
        media_sink_emit(mc, &meta);
    }
    AsterMediaEvent cp;
    memset(&cp, 0, sizeof(cp));
    cp.kind = ASTER_MEDIA_EVT_CAN_PLAY;
    cp.target_id = session_id;
    media_sink_emit(mc, &cp);
    aster_wake(owner);
    return ASTER_OK;
}

void aster_media_live_stream_detach_session(Aster *owner, const char *stream_id,
                                            uint64_t session_id)
{
    if (!owner || !stream_id || !*stream_id || !session_id) return;
    MediaCore *mc = (MediaCore *)owner->media;
    if (!mc) return;

    void (*on_detach)(void *, const char *) = NULL;
    void *lctx = NULL;
    aster_lock_acquire(owner, &mc->lock);
    MediaLiveStream *ls = find_live_stream_locked(mc, stream_id);
    if (ls) {
        for (size_t i = 0; i < ls->session_count; ++i) {
            if (ls->sessions[i] == session_id) {
                for (size_t j = i + 1u; j < ls->session_count; ++j) {
                    ls->sessions[j - 1u] = ls->sessions[j];
                }
                --ls->session_count;
                if (ls->session_count == 0u) {
                    on_detach = ls->desc.on_detach;
                    lctx = ls->desc.context;
                }
                break;
            }
        }
    }
    aster_lock_release(owner, &mc->lock);
    if (on_detach) on_detach(lctx, stream_id);
}

void aster_media_live_stream_set_muted(Aster *owner, const char *stream_id, bool muted)
{
    if (!owner || !stream_id || !*stream_id) return;
    MediaCore *mc = (MediaCore *)owner->media;
    if (!mc) return;
    AsterStatus (*fn)(void *, const char *, bool) = NULL;
    void *lctx = NULL;
    AsterMediaAudioTrack *track = NULL;
    aster_lock_acquire(owner, &mc->lock);
    MediaLiveStream *ls = find_live_stream_locked(mc, stream_id);
    if (ls) {
        ls->muted = muted;
        fn = ls->desc.set_muted;
        lctx = ls->desc.context;
        track = ls->audio_track;
    }
    aster_lock_release(owner, &mc->lock);
    if (track && mc->has_audio_out && mc->audio_out.set_muted) {
        (void)mc->audio_out.set_muted(mc->audio_out.context, track, muted);
    }
    if (fn) (void)fn(lctx, stream_id, muted);
}

void aster_media_live_stream_set_volume(Aster *owner, const char *stream_id, float volume)
{
    if (!owner || !stream_id || !*stream_id) return;
    MediaCore *mc = (MediaCore *)owner->media;
    if (!mc) return;
    AsterStatus (*fn)(void *, const char *, float) = NULL;
    void *lctx = NULL;
    AsterMediaAudioTrack *track = NULL;
    aster_lock_acquire(owner, &mc->lock);
    MediaLiveStream *ls = find_live_stream_locked(mc, stream_id);
    if (ls) {
        ls->volume = volume;
        fn = ls->desc.set_volume;
        lctx = ls->desc.context;
        track = ls->audio_track;
    }
    aster_lock_release(owner, &mc->lock);
    if (track && mc->has_audio_out && mc->audio_out.set_volume) {
        (void)mc->audio_out.set_volume(mc->audio_out.context, track, volume);
    }
    if (fn) (void)fn(lctx, stream_id, volume);
}

void aster_media_live_stream_set_track_enabled(Aster *owner, const char *stream_id,
                                               bool is_video, bool enabled)
{
    if (!owner || !stream_id || !*stream_id) return;
    MediaCore *mc = (MediaCore *)owner->media;
    if (!mc) return;
    AsterStatus (*fn)(void *, const char *, bool, bool) = NULL;
    void *lctx = NULL;
    uint64_t sids[MEDIA_LIVE_MAX_SESSIONS];
    size_t scount = 0u;
    aster_lock_acquire(owner, &mc->lock);
    MediaLiveStream *ls = find_live_stream_locked(mc, stream_id);
    if (ls) {
        if (is_video) ls->video_enabled = enabled;
        else ls->audio_enabled = enabled;
        fn = ls->desc.set_track_enabled;
        lctx = ls->desc.context;
        scount = ls->session_count;
        if (scount > MEDIA_LIVE_MAX_SESSIONS) scount = MEDIA_LIVE_MAX_SESSIONS;
        if (scount > 0u) memcpy(sids, ls->sessions, scount * sizeof(uint64_t));
    }
    aster_lock_release(owner, &mc->lock);
    if (fn) (void)fn(lctx, stream_id, is_video, enabled);
    if (is_video && scount > 0u) {
        AsterMediaEvent vf;
        memset(&vf, 0, sizeof(vf));
        vf.kind = ASTER_MEDIA_EVT_VIDEO_FRAME;
        live_stream_emit_to_sessions(mc, sids, scount, &vf);
        aster_wake(owner);
    }
}

void aster_media_video_begin_paint(Aster *owner)
{
    MediaCore *mc = owner ? (MediaCore *)owner->media : NULL;
    if (!mc) return;
    for (MediaVideoEntry *e = mc->videos; e; e = e->next) e->seen_in_paint = false;
}

void aster_media_video_end_paint(Aster *owner)
{
    MediaCore *mc = owner ? (MediaCore *)owner->media : NULL;
    if (!mc) return;
    for (MediaVideoEntry *e = mc->videos; e; e = e->next) {
        if (!e->seen_in_paint && e->has_last_vp && (e->last_vp.flags & ASTER_MEDIA_VP_VISIBLE)) {
            e->last_vp.flags &= ~ASTER_MEDIA_VP_VISIBLE;
            push_viewport(mc, e, &e->last_vp);
        }
    }
}

/* =========================================================================
 * Native UI (<audio controls> / <video controls>) <-> Playback Live Bridge
 * ========================================================================= */

void aster_media_set_control_handler(Aster *owner, AsterMediaControlActionFn fn, void *opaque)
{
    if (!owner) return;
    if (!fn) {
        MediaCore *mc = (MediaCore *)owner->media;
        if (mc) {
            mc->control_handler = NULL;
            mc->control_handler_opaque = NULL;
            maybe_free_idle_media(mc);
        }
        return;
    }
    MediaCore *mc = ensure_media(owner);
    if (!mc) return;
    mc->control_handler = fn;
    mc->control_handler_opaque = opaque;
}

void aster_media_control_sync(Aster *owner, void *dom_node, const AsterMediaControlState *state)
{
    if (!owner || !dom_node || !state) return;
    MediaCore *mc = ensure_media(owner);
    if (!mc) return;
    for (MediaControlEntry *c = mc->controls; c; c = c->next) {
        if (c->dom_node == dom_node) {
            c->state = *state;
            return;
        }
    }
    MediaControlEntry *c = (MediaControlEntry *)aster_allocate(owner, sizeof(*c));
    if (!c) return;
    c->next = mc->controls;
    c->dom_node = dom_node;
    c->state = *state;
    mc->controls = c;
}

bool aster_media_control_query(Aster *owner, void *dom_node, AsterMediaControlState *out_state)
{
    MediaCore *mc = owner ? (MediaCore *)owner->media : NULL;
    if (!mc || !dom_node || !out_state) return false;
    for (MediaControlEntry *c = mc->controls; c; c = c->next) {
        if (c->dom_node == dom_node) {
            *out_state = c->state;
            return true;
        }
    }
    return false;
}

void aster_media_control_detach(Aster *owner, void *dom_node)
{
    MediaCore *mc = owner ? (MediaCore *)owner->media : NULL;
    if (!mc || !dom_node) return;
    MediaControlEntry **pp = &mc->controls;
    while (*pp) {
        MediaControlEntry *c = *pp;
        if (c->dom_node == dom_node) {
            *pp = c->next;
            aster_free(owner, c);
            return;
        }
        pp = &c->next;
    }
}

bool aster_media_control_dispatch(Aster *owner, void *dom_node,
                                  AsterMediaControlAction action, double value)
{
    MediaCore *mc = owner ? (MediaCore *)owner->media : NULL;
    if (!mc || !dom_node || !mc->control_handler) return false;
    return mc->control_handler(mc->control_handler_opaque, dom_node, action, value);
}

/* =========================================================================
 * Per-Module aster.emb Projection ("一体两面" Modular Bridge)
 * ========================================================================= */
#if EMB_ENABLE

static AsterEmbValue emb_str_or_null(const char *s)
{
    return s ? aster_emb_val_str(s) : aster_emb_val_null();
}

/* --- 1. Umbrella "media" custom domain --- */
static AsterStatus emb_media_call(void *ctx, AsterEmbHandle *handle, const char *method,
                                  const AsterEmbValue *args, AsterEmbValue *out_res,
                                  AsterEmbError *err)
{
    (void)handle;
    MediaCore *mc = (MediaCore *)ctx;
    if (!mc || !method) return ASTER_INVALID;

    if (strcmp(method, "capabilities") == 0) {
        AsterMediaBuildProfile prof;
        aster_media_get_build_profile(&prof);

        AsterEmbValue dec_arr = aster_emb_val_null();
        if (mc->decoder_count > 0u) {
            AsterEmbValue *items = (AsterEmbValue *)aster_allocate(mc->owner,
                mc->decoder_count * sizeof(AsterEmbValue));
            if (!items) return ASTER_NOMEM;
            for (size_t i = 0; i < mc->decoder_count; ++i) {
                items[i] = aster_emb_val_str(mc->decoders[i].name);
            }
            dec_arr.type = ASTER_EMB_VAL_ARRAY;
            dec_arr.as.arr.items = items;
            dec_arr.as.arr.count = mc->decoder_count;
        } else {
            dec_arr.type = ASTER_EMB_VAL_ARRAY;
            dec_arr.as.arr.items = NULL;
            dec_arr.as.arr.count = 0u;
        }

        AsterEmbField fields[] = {
            { "audioSolution",           aster_emb_val_str(prof.audio_tier_name) },
            { "videoSolution",           aster_emb_val_str(prof.video_tier_name) },
            { "maxAudioTracks",          aster_emb_val_u64(prof.max_audio_tracks) },
            { "maxVideoSurfaces",        aster_emb_val_u64(prof.max_video_surfaces) },
            { "audioMultiTrackReserved", aster_emb_val_bool(prof.audio_multitrack_reserved) },
            { "videoMultiSurfReserved",  aster_emb_val_bool(prof.video_multisurf_reserved) },
            { "audioOut",                emb_str_or_null(mc->has_audio_out ? mc->audio_out.name : NULL) },
            { "audioIn",                 emb_str_or_null(mc->has_audio_in  ? mc->audio_in.name  : NULL) },
            { "videoOut",                emb_str_or_null(mc->has_video_out ? mc->video_out.name : NULL) },
            { "camera",                  emb_str_or_null(mc->has_camera    ? mc->camera.name    : NULL) },
            { "tts",                     emb_str_or_null(mc->has_tts       ? mc->tts.name       : NULL) },
            { "asr",                     emb_str_or_null(mc->has_asr       ? mc->asr.name       : NULL) },
            { "decoders",                dec_arr }
        };
        AsterEmbValue obj = { .type = ASTER_EMB_VAL_OBJECT,
                              .as.obj = { .fields = fields, .count = sizeof(fields) / sizeof(fields[0]) } };
        AsterStatus st = aster_emb_value_clone(mc->owner, &obj, out_res);
        if (dec_arr.as.arr.items) aster_free(mc->owner, dec_arr.as.arr.items);
        return st;
    }
    if (strcmp(method, "canPlayType") == 0) {
        const char *mime = NULL;
        if (!aster_emb_obj_get_str(args, "mime", &mime, NULL) || !mime) {
            aster_emb_error_set(err, ASTER_EMB_ERR_INVALID_ARG, 0, "mime required");
            return ASTER_INVALID;
        }
        AsterMediaCanPlay cp = aster_media_can_play_type(mc->owner, mime);
        const char *s = (cp == ASTER_MEDIA_PLAY_PROBABLY) ? "probably"
                      : (cp == ASTER_MEDIA_PLAY_MAYBE ? "maybe" : "");
        AsterEmbValue v = aster_emb_val_str(s);
        return aster_emb_value_clone(mc->owner, &v, out_res);
    }
    aster_emb_error_set(err, ASTER_EMB_ERR_UNSUPPORTED, 0, "unknown media method");
    return ASTER_UNSUPPORTED;
}

#if ASTER_AUDIO_SOLUTION != ASTER_MEDIA_TIER_NONE
/* --- 2. "media.audioOut" custom domain --- */
static size_t media_b64_decode(const char *src, size_t src_len, uint8_t *dst, size_t dst_cap)
{
    static const int8_t lut[128] = {
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,62,-1,62,-1,63,
        52,53,54,55,56,57,58,59,60,61,-1,-1,-1,-1,-1,-1,
        -1, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9,10,11,12,13,14,
        15,16,17,18,19,20,21,22,23,24,25,-1,-1,-1,-1,63,
        -1,26,27,28,29,30,31,32,33,34,35,36,37,38,39,40,
        41,42,43,44,45,46,47,48,49,50,51,-1,-1,-1,-1,-1
    };
    size_t out = 0u;
    uint32_t acc = 0u;
    int bits = 0;
    for (size_t i = 0; i < src_len; ++i) {
        unsigned char c = (unsigned char)src[i];
        if (c == '=' || c == '\r' || c == '\n' || c == ' ') continue;
        if (c >= 128u) continue;
        int8_t v = lut[c];
        if (v < 0) continue;
        acc = (acc << 6) | (uint32_t)v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            if (out < dst_cap) dst[out++] = (uint8_t)((acc >> bits) & 0xFFu);
        }
    }
    return out;
}

static AsterStatus emb_audio_out_call(void *ctx, AsterEmbHandle *handle, const char *method,
                                      const AsterEmbValue *args, AsterEmbValue *out_res,
                                      AsterEmbError *err)
{
    (void)handle;
    MediaCore *mc = (MediaCore *)ctx;
    if (!mc || !mc->has_audio_out) {
        aster_emb_error_set(err, ASTER_EMB_ERR_UNSUPPORTED, 0, "audioOut not registered");
        return ASTER_UNSUPPORTED;
    }
    if (strcmp(method, "info") == 0) {
        AsterEmbField fields[] = {
            { "name",              aster_emb_val_str(mc->audio_out.name) },
            { "caps",              aster_emb_val_u64(mc->audio_out.caps) },
            { "supportedFormats",  aster_emb_val_u64(mc->audio_out.supported_formats) },
            { "preferredRateHz",   aster_emb_val_u64(mc->audio_out.preferred_rate_hz) },
            { "preferredChannels", aster_emb_val_u64(mc->audio_out.preferred_channels) },
            { "maxTracks",         aster_emb_val_u64(mc->audio_out.max_tracks) },
            { "maxSfxVoices",      aster_emb_val_u64(mc->audio_out.max_sfx_voices) }
        };
        AsterEmbValue obj = { .type = ASTER_EMB_VAL_OBJECT,
                              .as.obj = { .fields = fields, .count = sizeof(fields) / sizeof(fields[0]) } };
        return aster_emb_value_clone(mc->owner, &obj, out_res);
    }
    if (strcmp(method, "open") == 0) {
        if (!mc->audio_out.open_track || !mc->audio_out.write_frames) {
            aster_emb_error_set(err, ASTER_EMB_ERR_UNSUPPORTED, 0, "audioOut streaming unsupported");
            return ASTER_UNSUPPORTED;
        }
        if (mc->emb_out_track) {
            if (mc->audio_out.stop) (void)mc->audio_out.stop(mc->audio_out.context, mc->emb_out_track);
            if (mc->audio_out.close_track) mc->audio_out.close_track(mc->audio_out.context, mc->emb_out_track);
            mc->emb_out_track = NULL;
        }
        uint64_t rate = mc->audio_out.preferred_rate_hz ? mc->audio_out.preferred_rate_hz : 24000u;
        uint64_t ch = 1u;
        (void)aster_emb_obj_get_u64(args, "sampleRate", &rate);
        (void)aster_emb_obj_get_u64(args, "channels", &ch);
        if (rate < 8000u || rate > 96000u) rate = 24000u;
        if (ch < 1u || ch > 2u) ch = 1u;

        AsterMediaAudioTrackConfig cfg;
        memset(&cfg, 0, sizeof(cfg));
        cfg.sample_rate_hz = (uint32_t)rate;
        cfg.channels = (uint8_t)ch;
        cfg.format = ASTER_AUDIO_FMT_PCM_S16LE;
        cfg.period_frames = (uint32_t)((rate * 20u) / 1000u);
        AsterStatus st = mc->audio_out.open_track(mc->audio_out.context, &cfg, NULL, NULL, &mc->emb_out_track);
        if (st != ASTER_OK) {
            aster_emb_error_set(err, aster_emb_error_from_status(st), 0, "audioOut open failed");
            return st;
        }
        if (mc->audio_out.start) (void)mc->audio_out.start(mc->audio_out.context, mc->emb_out_track);
        mc->emb_out_rate = (uint32_t)rate;
        mc->emb_out_channels = (uint8_t)ch;
        *out_res = aster_emb_val_bool(true);
        return ASTER_OK;
    }
    if (strcmp(method, "writeB64") == 0) {
        if (!mc->emb_out_track || !mc->audio_out.write_frames) {
            aster_emb_error_set(err, ASTER_EMB_ERR_INVALID_ARG, 0, "audioOut track not open");
            return ASTER_INVALID;
        }
        const char *b64 = NULL;
        size_t b64_len = 0u;
        if (!aster_emb_obj_get_str(args, "b64", &b64, &b64_len) || !b64) {
            aster_emb_error_set(err, ASTER_EMB_ERR_INVALID_ARG, 0, "b64 string required");
            return ASTER_INVALID;
        }
        size_t max_bytes = (b64_len / 4u + 1u) * 3u;
        uint8_t *tmp = (uint8_t *)aster_allocate(mc->owner, max_bytes > 0u ? max_bytes : 4u);
        if (!tmp) return ASTER_NOMEM;
        size_t pcm_len = media_b64_decode(b64, b64_len, tmp, max_bytes);
        size_t frame_bytes = (size_t)mc->emb_out_channels * sizeof(int16_t);
        uint32_t frames = frame_bytes ? (uint32_t)(pcm_len / frame_bytes) : 0u;
        uint32_t written = 0u;
        /* Fast peak-abs level calculation in C for zero-cost JS waveform meter */
        double peak = 0.0;
        if (frames > 0u) {
            const int16_t *samples = (const int16_t *)tmp;
            uint32_t step = frames > 64u ? (frames / 64u) : 1u;
            int32_t max_abs = 0;
            for (uint32_t i = 0; i < frames; i += step) {
                int32_t v = samples[i * mc->emb_out_channels];
                if (v < 0) v = -v;
                if (v > max_abs) max_abs = v;
            }
            peak = (double)max_abs / 32768.0;
            AsterStatus st = mc->audio_out.write_frames(mc->audio_out.context, mc->emb_out_track,
                                                        tmp, frames, &written);
            aster_free(mc->owner, tmp);
            if (st != ASTER_OK) {
                aster_emb_error_set(err, aster_emb_error_from_status(st), 0, "audioOut writeB64 failed");
                return st;
            }
        } else {
            aster_free(mc->owner, tmp);
        }
        AsterEmbField fields[] = {
            { "written", aster_emb_val_u64(written) },
            { "bytes",   aster_emb_val_u64((uint64_t)pcm_len) },
            { "peak",    aster_emb_val_f64(peak) }
        };
        AsterEmbValue obj = { .type = ASTER_EMB_VAL_OBJECT,
                              .as.obj = { .fields = fields, .count = 3u } };
        return aster_emb_value_clone(mc->owner, &obj, out_res);
    }
    if (strcmp(method, "write") == 0) {
        if (!mc->emb_out_track || !mc->audio_out.write_frames) {
            aster_emb_error_set(err, ASTER_EMB_ERR_INVALID_ARG, 0, "audioOut track not open");
            return ASTER_INVALID;
        }
        const uint8_t *pcm = NULL;
        size_t pcm_len = 0u;
        if (!aster_emb_obj_get_bytes(args, "pcm", &pcm, &pcm_len) || !pcm) {
            aster_emb_error_set(err, ASTER_EMB_ERR_INVALID_ARG, 0, "pcm bytes required");
            return ASTER_INVALID;
        }
        size_t frame_bytes = (size_t)mc->emb_out_channels * sizeof(int16_t);
        uint32_t frames = frame_bytes ? (uint32_t)(pcm_len / frame_bytes) : 0u;
        uint32_t written = 0u;
        if (frames > 0u) {
            AsterStatus st = mc->audio_out.write_frames(mc->audio_out.context, mc->emb_out_track,
                                                        pcm, frames, &written);
            if (st != ASTER_OK) {
                aster_emb_error_set(err, aster_emb_error_from_status(st), 0, "audioOut write failed");
                return st;
            }
        }
        *out_res = aster_emb_val_u64(written);
        return ASTER_OK;
    }
    if (strcmp(method, "flush") == 0) {
        if (mc->emb_out_track) {
            /* Instant barge-in flush: stop & restart stream track to drop queued audio */
            if (mc->audio_out.stop) (void)mc->audio_out.stop(mc->audio_out.context, mc->emb_out_track);
            if (mc->audio_out.start) (void)mc->audio_out.start(mc->audio_out.context, mc->emb_out_track);
        } else if (mc->audio_out.stop) {
            /* Flush active provider playback buffer (e.g. WebRTC barge-in) without closing track */
            (void)mc->audio_out.stop(mc->audio_out.context, NULL);
        }
        *out_res = aster_emb_val_bool(true);
        return ASTER_OK;
    }
    if (strcmp(method, "close") == 0) {
        if (mc->emb_out_track) {
            if (mc->audio_out.stop) (void)mc->audio_out.stop(mc->audio_out.context, mc->emb_out_track);
            if (mc->audio_out.close_track) mc->audio_out.close_track(mc->audio_out.context, mc->emb_out_track);
            mc->emb_out_track = NULL;
        }
        *out_res = aster_emb_val_bool(true);
        return ASTER_OK;
    }
    aster_emb_error_set(err, ASTER_EMB_ERR_UNSUPPORTED, 0, "unknown media.audioOut method");
    return ASTER_UNSUPPORTED;
}

/* --- 3. "media.audioIn" custom domain --- */
static AsterStatus emb_audio_in_call(void *ctx, AsterEmbHandle *handle, const char *method,
                                     const AsterEmbValue *args, AsterEmbValue *out_res,
                                     AsterEmbError *err)
{
    (void)handle;
    MediaCore *mc = (MediaCore *)ctx;
    if (!mc || !mc->has_audio_in) {
        aster_emb_error_set(err, ASTER_EMB_ERR_UNSUPPORTED, 0, "audioIn not registered");
        return ASTER_UNSUPPORTED;
    }
    if (strcmp(method, "info") == 0) {
        AsterEmbField fields[] = {
            { "name",              aster_emb_val_str(mc->audio_in.name) },
            { "caps",              aster_emb_val_u64(mc->audio_in.caps) },
            { "supportedFormats",  aster_emb_val_u64(mc->audio_in.supported_formats) },
            { "preferredRateHz",   aster_emb_val_u64(mc->audio_in.preferred_rate_hz) },
            { "preferredChannels", aster_emb_val_u64(mc->audio_in.preferred_channels) }
        };
        AsterEmbValue obj = { .type = ASTER_EMB_VAL_OBJECT,
                              .as.obj = { .fields = fields, .count = sizeof(fields) / sizeof(fields[0]) } };
        return aster_emb_value_clone(mc->owner, &obj, out_res);
    }
    if (strcmp(method, "start") == 0) {
        if (!mc->audio_in.open_track) {
            aster_emb_error_set(err, ASTER_EMB_ERR_UNSUPPORTED, 0, "audioIn capture unsupported");
            return ASTER_UNSUPPORTED;
        }
        if (mc->emb_in_track) {
            if (mc->audio_in.stop) (void)mc->audio_in.stop(mc->audio_in.context, mc->emb_in_track);
            if (mc->audio_in.close_track) mc->audio_in.close_track(mc->audio_in.context, mc->emb_in_track);
            mc->emb_in_track = NULL;
        }
        uint64_t rate = mc->audio_in.preferred_rate_hz ? mc->audio_in.preferred_rate_hz : 16000u;
        uint64_t ch = 1u;
        (void)aster_emb_obj_get_u64(args, "sampleRate", &rate);
        (void)aster_emb_obj_get_u64(args, "channels", &ch);
        if (rate < 8000u || rate > 48000u) rate = 16000u;
        if (ch < 1u || ch > 2u) ch = 1u;

        if (mc->emb_in_ring) {
            aster_ring_destroy(mc->emb_in_ring);
            mc->emb_in_ring = NULL;
        }
        AsterRingConfig rcfg;
        aster_ring_config_init(&rcfg);
        rcfg.frame_bytes = (uint32_t)(ch * sizeof(int16_t));
        rcfg.capacity_frames = 4096u;
        rcfg.overflow_policy = ASTER_RING_OVERWRITE;
        rcfg.sample_format = ASTER_RING_FMT_I16_LE;
        AsterStatus rst = aster_ring_create(mc->owner, &rcfg, &mc->emb_in_ring);
        if (rst != ASTER_OK) return rst;
        mc->emb_in_channels = (uint8_t)ch;

        AsterMediaAudioTrackConfig cfg;
        memset(&cfg, 0, sizeof(cfg));
        cfg.sample_rate_hz = (uint32_t)rate;
        cfg.channels = (uint8_t)ch;
        cfg.format = ASTER_AUDIO_FMT_PCM_S16LE;
        cfg.period_frames = (uint32_t)((rate * 20u) / 1000u);
        AsterStatus st = mc->audio_in.open_track(mc->audio_in.context, &cfg, mc->emb_in_ring, &mc->emb_in_track);
        if (st != ASTER_OK) {
            aster_emb_error_set(err, aster_emb_error_from_status(st), 0, "audioIn open failed");
            return st;
        }
        if (mc->audio_in.start) {
            st = mc->audio_in.start(mc->audio_in.context, mc->emb_in_track);
            if (st != ASTER_OK) {
                if (mc->audio_in.close_track) mc->audio_in.close_track(mc->audio_in.context, mc->emb_in_track);
                mc->emb_in_track = NULL;
                aster_emb_error_set(err, aster_emb_error_from_status(st), 0, "audioIn start failed");
                return st;
            }
        }
        *out_res = aster_emb_val_bool(true);
        return ASTER_OK;
    }
    if (strcmp(method, "read") == 0) {
        if (!mc->emb_in_ring) {
            AsterEmbValue empty = aster_emb_val_bytes(NULL, 0u);
            return aster_emb_value_clone(mc->owner, &empty, out_res);
        }
        uint64_t max_bytes = 3200u;
        (void)aster_emb_obj_get_u64(args, "maxBytes", &max_bytes);
        if (max_bytes > 8192u) max_bytes = 8192u;
        uint32_t fb = (uint32_t)((mc->emb_in_channels ? mc->emb_in_channels : 1u) * sizeof(int16_t));
        uint32_t max_frames = (uint32_t)(max_bytes / fb);
        uint32_t avail = aster_ring_available(mc->emb_in_ring);
        if (avail > max_frames) avail = max_frames;
        size_t bytes = (size_t)avail * (size_t)fb;
        uint8_t *buf = bytes ? (uint8_t *)aster_allocate(mc->owner, bytes) : NULL;
        if (bytes && !buf) return ASTER_NOMEM;
        uint32_t got_frames = avail ? aster_ring_read(mc->emb_in_ring, buf, avail, NULL) : 0u;
        AsterEmbValue bv = aster_emb_val_bytes(buf, (size_t)got_frames * (size_t)fb);
        AsterStatus st = aster_emb_value_clone(mc->owner, &bv, out_res);
        if (buf) aster_free(mc->owner, buf);
        return st;
    }
    if (strcmp(method, "readB64") == 0) {
        static const char B64_ENC[65] =
            "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        uint64_t max_bytes = 4800u;
        uint64_t target_rate = 16000u;
        (void)aster_emb_obj_get_u64(args, "maxBytes", &max_bytes);
        (void)aster_emb_obj_get_u64(args, "targetRate", &target_rate);
        if (max_bytes > 8192u) max_bytes = 8192u;

        uint32_t fb = (uint32_t)((mc->emb_in_channels ? mc->emb_in_channels : 1u) * sizeof(int16_t));
        uint32_t max_frames = (uint32_t)(max_bytes / fb);
        uint32_t avail = mc->emb_in_ring ? aster_ring_available(mc->emb_in_ring) : 0u;
        if (avail > max_frames) avail = max_frames;
        if (avail == 0u) {
            AsterEmbField ef[] = {
                { "b64",   aster_emb_val_str("") },
                { "bytes", aster_emb_val_u64(0u) },
                { "peak",  aster_emb_val_f64(0.0) }
            };
            AsterEmbValue eo = { .type = ASTER_EMB_VAL_OBJECT,
                                 .as.obj = { .fields = ef, .count = 3u } };
            return aster_emb_value_clone(mc->owner, &eo, out_res);
        }

        size_t raw_bytes = (size_t)avail * (size_t)fb;
        int16_t *raw = (int16_t *)aster_allocate(mc->owner, raw_bytes);
        if (!raw) return ASTER_NOMEM;
        uint32_t got_frames = aster_ring_read(mc->emb_in_ring, raw, avail, NULL);

        int32_t max_abs = 0;
        for (uint32_t i = 0; i < got_frames; i += 4u) {
            int32_t v = raw[i];
            if (v < 0) v = -v;
            if (v > max_abs) max_abs = v;
        }

        const uint8_t *enc_src = (const uint8_t *)raw;
        size_t enc_bytes = (size_t)got_frames * (size_t)fb;
        int16_t *up = NULL;
        if (target_rate == 24000u && mc->emb_in_channels == 1u && got_frames >= 2u) {
            /* Fast native C 16kHz -> 24kHz (2:3) linear upsampler for OpenAI Realtime WS */
            uint32_t pairs = got_frames / 2u;
            uint32_t up_frames = pairs * 3u;
            up = (int16_t *)aster_allocate(mc->owner, (size_t)up_frames * sizeof(int16_t));
            if (!up) { aster_free(mc->owner, raw); return ASTER_NOMEM; }
            uint32_t oi = 0u;
            for (uint32_t i = 0; i + 1u < got_frames; i += 2u) {
                int32_t s0 = raw[i];
                int32_t s1 = raw[i + 1u];
                int32_t s2 = (i + 2u < got_frames) ? raw[i + 2u] : s1;
                up[oi++] = (int16_t)s0;
                up[oi++] = (int16_t)((s0 + s1 * 2) / 3);
                up[oi++] = (int16_t)((s1 * 2 + s2) / 3);
            }
            enc_src = (const uint8_t *)up;
            enc_bytes = (size_t)oi * sizeof(int16_t);
        }

        size_t b64_len = ((enc_bytes + 2u) / 3u) * 4u;
        char *b64 = (char *)aster_allocate(mc->owner, b64_len + 1u);
        if (!b64) {
            if (up) aster_free(mc->owner, up);
            aster_free(mc->owner, raw);
            return ASTER_NOMEM;
        }
        size_t si = 0u, di = 0u;
        while (si + 3u <= enc_bytes) {
            uint32_t v = ((uint32_t)enc_src[si] << 16) |
                         ((uint32_t)enc_src[si + 1u] << 8) |
                         (uint32_t)enc_src[si + 2u];
            b64[di++] = B64_ENC[(v >> 18) & 63u];
            b64[di++] = B64_ENC[(v >> 12) & 63u];
            b64[di++] = B64_ENC[(v >> 6) & 63u];
            b64[di++] = B64_ENC[v & 63u];
            si += 3u;
        }
        if (si < enc_bytes) {
            uint32_t v = (uint32_t)enc_src[si] << 16;
            if (si + 1u < enc_bytes) v |= (uint32_t)enc_src[si + 1u] << 8;
            b64[di++] = B64_ENC[(v >> 18) & 63u];
            b64[di++] = B64_ENC[(v >> 12) & 63u];
            b64[di++] = (si + 1u < enc_bytes) ? B64_ENC[(v >> 6) & 63u] : '=';
            b64[di++] = '=';
        }
        b64[di] = '\0';

        AsterEmbField fields[] = {
            { "b64",   aster_emb_val_str(b64) },
            { "bytes", aster_emb_val_u64((uint64_t)enc_bytes) },
            { "peak",  aster_emb_val_f64((double)max_abs / 32768.0) }
        };
        AsterEmbValue obj = { .type = ASTER_EMB_VAL_OBJECT,
                              .as.obj = { .fields = fields, .count = 3u } };
        AsterStatus st = aster_emb_value_clone(mc->owner, &obj, out_res);
        aster_free(mc->owner, b64);
        if (up) aster_free(mc->owner, up);
        aster_free(mc->owner, raw);
        return st;
    }
    if (strcmp(method, "stop") == 0) {
        if (mc->emb_in_track) {
            if (mc->audio_in.stop) (void)mc->audio_in.stop(mc->audio_in.context, mc->emb_in_track);
            if (mc->audio_in.close_track) mc->audio_in.close_track(mc->audio_in.context, mc->emb_in_track);
            mc->emb_in_track = NULL;
        }
        *out_res = aster_emb_val_bool(true);
        return ASTER_OK;
    }
    aster_emb_error_set(err, ASTER_EMB_ERR_UNSUPPORTED, 0, "unknown media.audioIn method");
    return ASTER_UNSUPPORTED;
}
#endif /* ASTER_AUDIO_SOLUTION != ASTER_MEDIA_TIER_NONE */

#if ASTER_VIDEO_SOLUTION != ASTER_MEDIA_TIER_NONE
/* --- 4. "media.videoOut" custom domain --- */
static AsterStatus emb_video_out_call(void *ctx, AsterEmbHandle *handle, const char *method,
                                      const AsterEmbValue *args, AsterEmbValue *out_res,
                                      AsterEmbError *err)
{
    (void)handle; (void)args;
    MediaCore *mc = (MediaCore *)ctx;
    if (!mc || !mc->has_video_out) {
        aster_emb_error_set(err, ASTER_EMB_ERR_UNSUPPORTED, 0, "videoOut not registered");
        return ASTER_UNSUPPORTED;
    }
    if (strcmp(method, "info") == 0) {
        AsterEmbField fields[] = {
            { "name",             aster_emb_val_str(mc->video_out.name) },
            { "caps",             aster_emb_val_u64(mc->video_out.caps) },
            { "supportedFormats", aster_emb_val_u64(mc->video_out.supported_formats) },
            { "maxSurfaces",      aster_emb_val_u64(mc->video_out.max_surfaces) }
        };
        AsterEmbValue obj = { .type = ASTER_EMB_VAL_OBJECT,
                              .as.obj = { .fields = fields, .count = sizeof(fields) / sizeof(fields[0]) } };
        return aster_emb_value_clone(mc->owner, &obj, out_res);
    }
    aster_emb_error_set(err, ASTER_EMB_ERR_UNSUPPORTED, 0, "unknown media.videoOut method");
    return ASTER_UNSUPPORTED;
}

/* --- 5. "media.camera" custom domain --- */
static AsterStatus emb_camera_call(void *ctx, AsterEmbHandle *handle, const char *method,
                                   const AsterEmbValue *args, AsterEmbValue *out_res,
                                   AsterEmbError *err)
{
    (void)handle; (void)args;
    MediaCore *mc = (MediaCore *)ctx;
    if (!mc || !mc->has_camera) {
        aster_emb_error_set(err, ASTER_EMB_ERR_UNSUPPORTED, 0, "camera not registered");
        return ASTER_UNSUPPORTED;
    }
    if (strcmp(method, "listDevices") == 0) {
        AsterMediaCameraInfo devs[8];
        size_t n = mc->camera.list_devices
            ? mc->camera.list_devices(mc->camera.context, devs, 8u) : 0u;
        AsterEmbValue *items = n ? (AsterEmbValue *)aster_allocate(mc->owner, n * sizeof(AsterEmbValue)) : NULL;
        if (n && !items) return ASTER_NOMEM;
        for (size_t i = 0; i < n; ++i) {
            AsterEmbField df[] = {
                { "deviceId",      emb_str_or_null(devs[i].device_id) },
                { "label",         emb_str_or_null(devs[i].label) },
                { "width",         aster_emb_val_u64(devs[i].default_width) },
                { "height",        aster_emb_val_u64(devs[i].default_height) },
                { "fps",           aster_emb_val_u64(devs[i].default_fps) },
                { "isFrontFacing", aster_emb_val_bool(devs[i].is_front_facing) }
            };
            AsterEmbValue dobj = { .type = ASTER_EMB_VAL_OBJECT,
                                   .as.obj = { .fields = df, .count = sizeof(df) / sizeof(df[0]) } };
            AsterStatus st = aster_emb_value_clone(mc->owner, &dobj, &items[i]);
            if (st != ASTER_OK) {
                for (size_t j = 0; j < i; ++j) aster_emb_value_free(mc->owner, &items[j]);
                aster_free(mc->owner, items);
                return st;
            }
        }
        out_res->type = ASTER_EMB_VAL_ARRAY;
        out_res->as.arr.items = items;
        out_res->as.arr.count = n;
        return ASTER_OK;
    }
    aster_emb_error_set(err, ASTER_EMB_ERR_UNSUPPORTED, 0, "unknown media.camera method");
    return ASTER_UNSUPPORTED;
}
#endif /* ASTER_VIDEO_SOLUTION != ASTER_MEDIA_TIER_NONE */

/* --- 6. "media.tts" custom domain --- */
static AsterStatus emb_tts_call(void *ctx, AsterEmbHandle *handle, const char *method,
                                const AsterEmbValue *args, AsterEmbValue *out_res,
                                AsterEmbError *err)
{
    (void)handle;
    MediaCore *mc = (MediaCore *)ctx;
    if (!mc || !mc->has_tts) {
        aster_emb_error_set(err, ASTER_EMB_ERR_UNSUPPORTED, 0, "tts not registered");
        return ASTER_UNSUPPORTED;
    }
    if (strcmp(method, "speak") == 0) {
        if (!mc->tts.speak) {
            aster_emb_error_set(err, ASTER_EMB_ERR_UNSUPPORTED, 0, "tts.speak unsupported");
            return ASTER_UNSUPPORTED;
        }
        const char *text = NULL;
        size_t text_len = 0;
        if (!aster_emb_obj_get_str(args, "text", &text, &text_len) || !text) {
            aster_emb_error_set(err, ASTER_EMB_ERR_INVALID_ARG, 0, "text required");
            return ASTER_INVALID;
        }
        const char *lang = NULL, *voice_id = NULL;
        (void)aster_emb_obj_get_str(args, "lang", &lang, NULL);
        (void)aster_emb_obj_get_str(args, "voice", &voice_id, NULL);
        AsterSpeechSpeakParams sp = {
            .text = text, .text_len = text_len, .voice_id = voice_id, .lang = lang,
            .rate = 1.0f, .pitch = 1.0f, .volume = 1.0f
        };
        const AsterEmbValue *rv = aster_emb_obj_get(args, "rate");
        if (rv && rv->type == ASTER_EMB_VAL_DOUBLE) sp.rate = (float)rv->as.f64;
        uint64_t uid = aster_media_next_id(mc->owner);
        AsterStatus st = mc->tts.speak(mc->tts.context, uid, &sp,
            mc->has_audio_out ? &mc->audio_out : NULL);
        if (st != ASTER_OK) {
            aster_emb_error_set(err, aster_emb_error_from_status(st), 0, "tts speak failed");
            return st;
        }
        *out_res = aster_emb_val_u64(uid);
        return ASTER_OK;
    }
    if (strcmp(method, "cancel") == 0) {
        uint64_t uid = 0u;
        (void)aster_emb_obj_get_u64(args, "id", &uid);
        if (mc->tts.cancel) mc->tts.cancel(mc->tts.context, uid);
        *out_res = aster_emb_val_bool(true);
        return ASTER_OK;
    }
    if (strcmp(method, "pause") == 0 && mc->tts.pause) {
        AsterStatus st = mc->tts.pause(mc->tts.context);
        *out_res = aster_emb_val_bool(st == ASTER_OK);
        return st;
    }
    if (strcmp(method, "resume") == 0 && mc->tts.resume) {
        AsterStatus st = mc->tts.resume(mc->tts.context);
        *out_res = aster_emb_val_bool(st == ASTER_OK);
        return st;
    }
    aster_emb_error_set(err, ASTER_EMB_ERR_UNSUPPORTED, 0, "unknown media.tts method");
    return ASTER_UNSUPPORTED;
}

/* --- 7. "media.asr" custom domain --- */
static AsterStatus emb_asr_call(void *ctx, AsterEmbHandle *handle, const char *method,
                                const AsterEmbValue *args, AsterEmbValue *out_res,
                                AsterEmbError *err)
{
    (void)handle;
    MediaCore *mc = (MediaCore *)ctx;
    if (!mc || !mc->has_asr) {
        aster_emb_error_set(err, ASTER_EMB_ERR_UNSUPPORTED, 0, "asr not registered");
        return ASTER_UNSUPPORTED;
    }
    if (strcmp(method, "start") == 0) {
        if (!mc->asr.start) {
            aster_emb_error_set(err, ASTER_EMB_ERR_UNSUPPORTED, 0, "asr.start unsupported");
            return ASTER_UNSUPPORTED;
        }
        const char *lang = NULL;
        (void)aster_emb_obj_get_str(args, "lang", &lang, NULL);
        AsterSpeechAsrParams ap = { .lang = lang, .continuous = false, .interim_results = true, .max_alternatives = 1u };
        uint64_t aid = aster_media_next_id(mc->owner);
        AsterStatus st = mc->asr.start(mc->asr.context, aid, &ap,
            mc->has_audio_in ? &mc->audio_in : NULL);
        if (st != ASTER_OK) {
            aster_emb_error_set(err, aster_emb_error_from_status(st), 0, "asr start failed");
            return st;
        }
        *out_res = aster_emb_val_u64(aid);
        return ASTER_OK;
    }
    if (strcmp(method, "stop") == 0) {
        uint64_t aid = 0u;
        (void)aster_emb_obj_get_u64(args, "id", &aid);
        if (mc->asr.stop) mc->asr.stop(mc->asr.context, aid);
        *out_res = aster_emb_val_bool(true);
        return ASTER_OK;
    }
    if (strcmp(method, "abort") == 0) {
        uint64_t aid = 0u;
        (void)aster_emb_obj_get_u64(args, "id", &aid);
        if (mc->asr.abort) mc->asr.abort(mc->asr.context, aid);
        else if (mc->asr.stop) mc->asr.stop(mc->asr.context, aid);
        *out_res = aster_emb_val_bool(true);
        return ASTER_OK;
    }
    aster_emb_error_set(err, ASTER_EMB_ERR_UNSUPPORTED, 0, "unknown media.asr method");
    return ASTER_UNSUPPORTED;
}

/* --- 8. "media.stream" custom domain (External Live Stream Bridge) --- */
static AsterStatus emb_stream_call(void *ctx, AsterEmbHandle *handle, const char *method,
                                   const AsterEmbValue *args, AsterEmbValue *out_res,
                                   AsterEmbError *err)
{
    (void)handle;
    MediaCore *mc = (MediaCore *)ctx;
    if (!mc || !method) return ASTER_INVALID;

    if (strcmp(method, "list") == 0) {
        size_t n = aster_media_live_stream_count(mc->owner);
        AsterEmbValue *items = n ? (AsterEmbValue *)aster_allocate(mc->owner, n * sizeof(AsterEmbValue)) : NULL;
        if (n && !items) return ASTER_NOMEM;
        size_t actual = 0u;
        for (size_t i = 0; i < n; ++i) {
            AsterMediaLiveStreamInfo info;
            if (aster_media_live_stream_info(mc->owner, i, &info) != ASTER_OK) break;
            AsterEmbField sf[] = {
                { "streamId",     emb_str_or_null(info.stream_id) },
                { "label",        emb_str_or_null(info.label) },
                { "hasVideo",     aster_emb_val_bool((info.flags & ASTER_LIVE_STREAM_VIDEO) != 0u) },
                { "hasAudio",     aster_emb_val_bool((info.flags & ASTER_LIVE_STREAM_AUDIO) != 0u) },
                { "isLocal",      aster_emb_val_bool((info.flags & ASTER_LIVE_STREAM_LOCAL) != 0u) },
                { "isRemote",     aster_emb_val_bool((info.flags & ASTER_LIVE_STREAM_REMOTE) != 0u) },
                { "holePunch",    aster_emb_val_bool((info.flags & ASTER_LIVE_STREAM_HOLE_PUNCH) != 0u) },
                { "width",        aster_emb_val_u64(info.width) },
                { "height",       aster_emb_val_u64(info.height) },
                { "videoEnabled", aster_emb_val_bool(info.video_enabled) },
                { "audioEnabled", aster_emb_val_bool(info.audio_enabled) }
            };
            AsterEmbValue sobj = { .type = ASTER_EMB_VAL_OBJECT,
                                   .as.obj = { .fields = sf, .count = sizeof(sf) / sizeof(sf[0]) } };
            AsterStatus st = aster_emb_value_clone(mc->owner, &sobj, &items[actual]);
            if (st != ASTER_OK) {
                for (size_t j = 0; j < actual; ++j) aster_emb_value_free(mc->owner, &items[j]);
                aster_free(mc->owner, items);
                return st;
            }
            ++actual;
        }
        out_res->type = ASTER_EMB_VAL_ARRAY;
        out_res->as.arr.items = items;
        out_res->as.arr.count = actual;
        return ASTER_OK;
    }
    if (strcmp(method, "info") == 0) {
        const char *sid = NULL;
        if (!aster_emb_obj_get_str(args, "streamId", &sid, NULL) || !sid) {
            aster_emb_error_set(err, ASTER_EMB_ERR_INVALID_ARG, 0, "streamId required");
            return ASTER_INVALID;
        }
        AsterMediaLiveStreamInfo info;
        if (!aster_media_live_stream_find(mc->owner, sid, &info)) {
            aster_emb_error_set(err, ASTER_EMB_ERR_NOT_FOUND, 0, "live stream not found");
            return ASTER_NOT_FOUND;
        }
        AsterEmbField sf[] = {
            { "streamId",     emb_str_or_null(info.stream_id) },
            { "label",        emb_str_or_null(info.label) },
            { "hasVideo",     aster_emb_val_bool((info.flags & ASTER_LIVE_STREAM_VIDEO) != 0u) },
            { "hasAudio",     aster_emb_val_bool((info.flags & ASTER_LIVE_STREAM_AUDIO) != 0u) },
            { "isLocal",      aster_emb_val_bool((info.flags & ASTER_LIVE_STREAM_LOCAL) != 0u) },
            { "isRemote",     aster_emb_val_bool((info.flags & ASTER_LIVE_STREAM_REMOTE) != 0u) },
            { "holePunch",    aster_emb_val_bool((info.flags & ASTER_LIVE_STREAM_HOLE_PUNCH) != 0u) },
            { "width",        aster_emb_val_u64(info.width) },
            { "height",       aster_emb_val_u64(info.height) },
            { "videoEnabled", aster_emb_val_bool(info.video_enabled) },
            { "audioEnabled", aster_emb_val_bool(info.audio_enabled) }
        };
        AsterEmbValue sobj = { .type = ASTER_EMB_VAL_OBJECT,
                               .as.obj = { .fields = sf, .count = sizeof(sf) / sizeof(sf[0]) } };
        return aster_emb_value_clone(mc->owner, &sobj, out_res);
    }
    if (strcmp(method, "setTrackEnabled") == 0) {
        const char *sid = NULL, *kind = NULL;
        bool enabled = true;
        if (!aster_emb_obj_get_str(args, "streamId", &sid, NULL) || !sid ||
            !aster_emb_obj_get_str(args, "kind", &kind, NULL) || !kind ||
            !aster_emb_obj_get_bool(args, "enabled", &enabled)) {
            aster_emb_error_set(err, ASTER_EMB_ERR_INVALID_ARG, 0, "streamId, kind, enabled required");
            return ASTER_INVALID;
        }
        aster_media_live_stream_set_track_enabled(mc->owner, sid, strcmp(kind, "video") == 0, enabled);
        *out_res = aster_emb_val_bool(true);
        return ASTER_OK;
    }
    aster_emb_error_set(err, ASTER_EMB_ERR_UNSUPPORTED, 0, "unknown media.stream method");
    return ASTER_UNSUPPORTED;
}

static void bind_custom_domain(MediaCore *mc, const char *name, bool *flag,
                               AsterStatus (*call_fn)(void *, AsterEmbHandle *, const char *,
                                                      const AsterEmbValue *, AsterEmbValue *,
                                                      AsterEmbError *))
{
    if (*flag) return;
    AsterEmbProvider p;
    memset(&p, 0, sizeof(p));
    p.name = name;
    p.domain = ASTER_EMB_DOMAIN_CUSTOM;
    p.custom_namespace = name;
    p.context = mc;
    p.ops.call_sync = call_fn;
    uint64_t reg_id = 0u;
    if (aster_emb_register_custom(mc->owner, name, &p, &reg_id) == ASTER_OK) {
        *flag = true;
    }
}

static void emb_bind_umbrella(MediaCore *mc)  { bind_custom_domain(mc, "media",          &mc->emb_umbrella_bound,  emb_media_call); }
#if ASTER_AUDIO_SOLUTION != ASTER_MEDIA_TIER_NONE
static void emb_bind_audio_out(MediaCore *mc) { bind_custom_domain(mc, "media.audioOut", &mc->emb_audio_out_bound, emb_audio_out_call); }
static void emb_bind_audio_in(MediaCore *mc)  { bind_custom_domain(mc, "media.audioIn",  &mc->emb_audio_in_bound,  emb_audio_in_call); }
#endif
#if ASTER_VIDEO_SOLUTION != ASTER_MEDIA_TIER_NONE
static void emb_bind_video_out(MediaCore *mc) { bind_custom_domain(mc, "media.videoOut", &mc->emb_video_out_bound, emb_video_out_call); }
static void emb_bind_camera(MediaCore *mc)    { bind_custom_domain(mc, "media.camera",   &mc->emb_camera_bound,    emb_camera_call); }
#endif
static void emb_bind_tts(MediaCore *mc)       { bind_custom_domain(mc, "media.tts",      &mc->emb_tts_bound,       emb_tts_call); }
static void emb_bind_asr(MediaCore *mc)       { bind_custom_domain(mc, "media.asr",      &mc->emb_asr_bound,       emb_asr_call); }
static void emb_bind_stream(MediaCore *mc)    { bind_custom_domain(mc, "media.stream",   &mc->emb_stream_bound,    emb_stream_call); }

#endif /* EMB_ENABLE */
