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
    uint32_t                 video_w;
    uint32_t                 video_h;
    AsterMediaViewport       last_vp;
    bool                     has_last_vp;
    bool                     seen_in_paint;
} MediaVideoEntry;

typedef struct MediaControlEntry {
    struct MediaControlEntry *next;
    void                     *dom_node;
    AsterMediaControlState    state;
} MediaControlEntry;

typedef struct {
    Aster *owner;

    /* 7 Independent Registered Media Modules */
    bool               has_audio_out;
    AsterMediaAudioOut audio_out;

    bool               has_audio_in;
    AsterMediaAudioIn  audio_in;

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
#endif

static void media_core_close(void *media_core)
{
    MediaCore *mc = (MediaCore *)media_core;
    if (!mc) return;
    Aster *owner = mc->owner;

#if EMB_ENABLE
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
        mc->videos || mc->controls || mc->control_handler || mc->stream_opener) {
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
    return mc->decoder_count > 0u || mc->has_camera;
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
    e->has_last_vp = false;
    return ASTER_OK;
#endif
}

static void push_viewport(MediaCore *mc, MediaVideoEntry *e, const AsterMediaViewport *vp)
{
    if (e->surface && mc->has_video_out && mc->video_out.set_viewport) {
        (void)mc->video_out.set_viewport(mc->video_out.context, e->surface, vp);
    }
    if (e->decoder && e->decoder->set_viewport && e->session) {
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
    if (!mc || !mc->videos || !mc->has_video_out) return false;
    return (mc->video_out.caps & ASTER_VIDEO_OUT_CAP_HOLE_PUNCH) != 0u;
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
        if (e->surface && mc->has_video_out && (mc->video_out.caps & ASTER_VIDEO_OUT_CAP_HOLE_PUNCH)) hp = true;
        if (e->decoder && (e->decoder->caps & ASTER_DECODER_CAP_HOLE_PUNCH)) hp = true;
        if (e->camera && (e->camera->caps & ASTER_CAMERA_CAP_HOLE_PUNCH)) hp = true;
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

bool aster_media_video_snapshot(Aster *owner, void *dom_node, AsterMediaSnapshot *out_snap)
{
    MediaCore *mc = owner ? (MediaCore *)owner->media : NULL;
    MediaVideoEntry *e = find_video_entry(mc, dom_node);
    if (!e || !out_snap) return false;
    memset(out_snap, 0, sizeof(*out_snap));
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
static AsterStatus emb_audio_out_call(void *ctx, AsterEmbHandle *handle, const char *method,
                                      const AsterEmbValue *args, AsterEmbValue *out_res,
                                      AsterEmbError *err)
{
    (void)handle; (void)args;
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
    aster_emb_error_set(err, ASTER_EMB_ERR_UNSUPPORTED, 0, "unknown media.audioOut method");
    return ASTER_UNSUPPORTED;
}

/* --- 3. "media.audioIn" custom domain --- */
static AsterStatus emb_audio_in_call(void *ctx, AsterEmbHandle *handle, const char *method,
                                     const AsterEmbValue *args, AsterEmbValue *out_res,
                                     AsterEmbError *err)
{
    (void)handle; (void)args;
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

#endif /* EMB_ENABLE */
