/* Aster | HTML media selection & provider-backed playback (<audio>/<video>) | 2026-12-09
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "document_style.h"
#include "media_internal.h"
#include "../resource/resource_internal.h"
#include <math.h>
#include <string.h>

/* Only audio/video wrappers carry these slots. The media task source pins a
 * wrapper while it has work; an idle detached element can be collected. */
typedef struct PlayPromise {
    struct PlayPromise *next;
    JSValue resolve;
    JSValue reject;
} PlayPromise;
typedef struct Playback {
    ScriptNode binding;
    struct Playback *next_media, *prev_media;
    JSValue current_src,error,tracks,src_object;
    PlayPromise *pending,*tail;
    AsterNode *cursor; /* Child preceding the selection pointer, updated before unlink. */
    AsterNode *candidate; /* Held by the pending resource task, cleared on removal. */
    uint64_t session_id;
    AsterMediaSession *session;
    AsterMediaVideoSurface *video_surface;
    const AsterMediaDecoder *decoder;
    const AsterMediaCamera *camera;
    char live_stream_id[64];
    uint32_t generation;
    uint32_t video_width, video_height;
    unsigned network, ready_state;
    bool selecting,waiting,delaying,unpaused,muted,muted_set,ended,seeking,buffering;
    double position,volume,duration,buffered_end,playback_rate,seek_target;
    uint64_t seek_guard_until_ns;
    uint64_t spinner_timer;
} Playback;
typedef enum { ABORT,EMPTIED,PLAY,WAITING,TIMEUPDATE,PAUSE,LOADSTART,DIRECT_ERROR,SOURCE_ERROR,SKIPPED_SOURCE,VOLUME_CHANGE } TaskKind;
typedef struct PlaybackTask {
    struct PlaybackTask *next,*prev;
    Playback *media;
    JSValue hold,source;
    PlayPromise *promises;
    uint64_t id;
    AsterResourceLoad *resource;
    TaskKind kind;
    bool delays_load;
} PlaybackTask;
static JSClassID error_class,ranges_class;
static const char *const events[]={"abort","emptied","play","waiting","timeupdate","pause","loadstart","error","error","error","volumechange"};

static void sync_control_state(Playback *m, bool notify_dom)
{
    if (!m || !m->binding.node || !m->binding.script) return;
    Aster *owner = m->binding.script->owner;
    if (!owner || owner->closed) return;
    bool has_backend = (m->session != NULL) || (m->live_stream_id[0] != '\0') || aster_media_has_playback_backend(owner);
    if (!has_backend) return;
    AsterNode *n = m->binding.node;
    bool muted_attr = false;
    (void)dom_control_attr(n, "muted", &muted_attr);
    AsterMediaControlState cs = {
        .position_sec  = isfinite(m->position) ? m->position : 0.0,
        .duration_sec  = (isfinite(m->duration) && m->duration > 0.0) ? m->duration : 0.0,
        .buffered_sec  = isfinite(m->buffered_end) ? m->buffered_end : 0.0,
        .volume        = m->volume,
        .playback_rate = m->playback_rate,
        .playing       = m->unpaused,
        .muted         = m->muted_set ? m->muted : muted_attr,
        .ended         = m->ended,
        .buffering     = m->buffering,
        .has_backend   = true
    };
    aster_media_control_sync(owner, n, &cs);
    if (notify_dom && n->document) {
        if (n->document->view_paint_changed) {
            n->document->view_paint_changed(n->document->view, n);
            aster_wake(owner);
        } else {
            dom_changed(n->document);
        }
    }
}

static void spinner_tick(Aster *owner, void *opaque)
{
    Playback *m = (Playback *)opaque;
    if (!m || !owner || owner->closed || !m->buffering || !m->binding.node || !m->binding.node->document) {
        if (m && m->spinner_timer && owner) {
            aster_timer_cancel(owner, m->spinner_timer);
            m->spinner_timer = 0u;
        }
        return;
    }
    uint64_t interval = aster_get_frame_interval_ns(owner);
    if (interval == UINT64_MAX || (interval > UINT64_C(55000000) && !aster_view_frame_due(owner))) return;
    AsterNode *n = m->binding.node;
    if (n->document->view_paint_changed) {
        n->document->view_paint_changed(n->document->view, n);
        if (interval > UINT64_C(55000000)) aster_view_frame_mark(owner, aster_now_ns(owner));
        aster_wake(owner);
    }
}

static void set_buffering(Playback *m, bool on)
{
    if (!m || !m->binding.script || !m->binding.script->owner) return;
    Aster *owner = m->binding.script->owner;
    m->buffering = on;
    if (on) {
        if (!m->spinner_timer && !owner->closed && m->binding.node && dom_is(m->binding.node, "video")) {
            (void)aster_timer_start(owner, UINT64_C(55000000), UINT64_C(55000000),
                                    spinner_tick, m, &m->spinner_timer);
        }
    } else if (m->spinner_timer) {
        aster_timer_cancel(owner, m->spinner_timer);
        m->spinner_timer = 0u;
    }
}

static void close_media_session(Playback *m)
{
    if (!m) return;
    Aster *owner = m->binding.script->owner;
    set_buffering(m, false);
    if (dom_is(m->binding.node, "video")) aster_media_video_detach(owner, m->binding.node);
    if (m->live_stream_id[0]) {
        aster_media_live_stream_detach_session(owner, m->live_stream_id, m->session_id);
        m->live_stream_id[0] = '\0';
    }
    if (m->session) {
        if (m->decoder && m->decoder->close_session) {
            m->decoder->close_session(m->decoder->context, m->session);
        } else if (m->camera && m->camera->close_device) {
            m->camera->close_device(m->camera->context, m->session);
        }
        m->session = NULL;
    }
    if (m->video_surface) {
        aster_media_video_surface_free(owner, m->video_surface);
        m->video_surface = NULL;
    }
    m->decoder = NULL;
    m->camera = NULL;
    m->session_id = 0;
    m->ready_state = 0;
    m->video_width = 0;
    m->video_height = 0;
    m->duration = NAN;
    m->buffered_end = 0.0;
    m->ended = false;
    m->seeking = false;
    m->buffering = false;
    m->seek_guard_until_ns = 0u;
}

ScriptNode *script_playback_node(AsterScript *s)
{
    Playback *m=aster_allocate(s->owner,sizeof(*m));
    if(!m)return NULL;
    *m=(Playback){.current_src=JS_UNDEFINED,.error=JS_NULL,.tracks=JS_UNDEFINED,
                  .src_object=JS_NULL,.volume=1,.duration=NAN,.playback_rate=1.0};
    m->next_media = s->playback_nodes;
    if (s->playback_nodes) s->playback_nodes->prev_media = m;
    s->playback_nodes = m;
    return &m->binding;
}
JSValue *script_text_track_slot(ScriptNode *b){return &((Playback *)b)->tracks;}
static void clear_promises(JSRuntime *rt,Aster *a,PlayPromise *p)
{
    while(p){
        PlayPromise *next=p->next;
        JS_FreeValueRT(rt,p->resolve);
        JS_FreeValueRT(rt,p->reject);aster_free(a,p);p=next;
    }
}
void script_playback_free(JSRuntime *rt,ScriptNode *b)
{
    Playback *m=(Playback *)b;
    AsterScript *s = b->script;
    close_media_session(m);
    if (s && b->node) aster_media_control_detach(s->owner, b->node);
    if (m->prev_media) m->prev_media->next_media = m->next_media;
    else if (s && s->playback_nodes == m) s->playback_nodes = m->next_media;
    if (m->next_media) m->next_media->prev_media = m->prev_media;
    if(m->delaying)--b->script->playback_delays;
    clear_promises(rt,b->script->owner,m->pending);
    JS_FreeValueRT(rt,m->tracks);JS_FreeValueRT(rt,m->current_src);JS_FreeValueRT(rt,m->error);JS_FreeValueRT(rt,m->src_object);
}
void script_playback_mark(JSRuntime *rt,ScriptNode *b,JS_MarkFunc *mark)
{
    Playback *m=(Playback *)b;
    JS_MarkValue(rt,m->tracks,mark);JS_MarkValue(rt,m->current_src,mark);JS_MarkValue(rt,m->error,mark);JS_MarkValue(rt,m->src_object,mark);
    for(PlayPromise *p=m->pending;p;p=p->next){JS_MarkValue(rt,p->resolve,mark);JS_MarkValue(rt,p->reject,mark);}
}
static void delay_load(Playback *m,bool delay)
{
    if(m->delaying==delay)return;
    if(delay)++m->binding.script->playback_delays;
    else --m->binding.script->playback_delays;
    m->delaying=delay;
}
static PlayPromise *take(Playback *m)
{
    PlayPromise *p=m->pending;
    m->pending=m->tail=NULL;return p;
}
static void resolve_promises(AsterScript *s,PlayPromise *p)
{
    if(!p)return;
    JSContext *ctx=s->context;
    for(PlayPromise *it=p;it;it=it->next){
        JSValue r=JS_Call(ctx,it->resolve,JS_UNDEFINED,0,NULL);
        if(JS_IsException(r))script_report_exception(s);
        JS_FreeValue(ctx,r);
    }
    clear_promises(s->runtime,s->owner,p);
}
static void reject(AsterScript *s,PlayPromise *p,const char *name)
{
    if(!p)return;
    JSContext *ctx=s->context;
    script_dom_error(ctx,name,name);
    JSValue error=JS_GetException(ctx);
    for(PlayPromise *it=p;it;it=it->next){
        JSValue result=JS_Call(ctx,it->reject,JS_UNDEFINED,1,&error);
        if(JS_IsException(result))script_report_exception(s);
        JS_FreeValue(ctx,result);
    }
    JS_FreeValue(ctx,error);clear_promises(s->runtime,s->owner,p);
}
static void unlink_task(AsterScript *s,PlaybackTask *t)
{
    if(t->prev)t->prev->next=t->next;else s->playback_tasks=t->next;
    if(t->next)t->next->prev=t->prev;else s->playback_tail=t->prev;
}
static void free_task(AsterScript *s,PlaybackTask *t)
{
    if(t->resource)aster_resource_load_release(t->resource);
    if(t->delays_load)--s->playback_delays;
    clear_promises(s->runtime,s->owner,t->promises);
    JS_FreeValue(s->context,t->source);JS_FreeValue(s->context,t->hold);
    aster_free(s->owner,t);
}
static void cancel_tasks(AsterScript *s,Playback *m)
{
    for(PlaybackTask *t=s->playback_tasks,*next;t;t=next){
        next=t->next;
        if(m && t->media!=m)continue;
        if(t->id)aster_timer_cancel(s->owner,t->id);
        unlink_task(s,t);
        if(m && t->promises){
            reject(s,t->promises,t->kind==DIRECT_ERROR?"NotSupportedError":"AbortError");
            t->promises=NULL;
        }
        free_task(s,t);
    }
}
static void on_playback_media_event(void *opaque, const AsterMediaEvent *ev)
{
    AsterScript *s = (AsterScript *)opaque;
    if (!s || !ev || s->owner->closed) return;
    Playback *m = NULL;
    for (Playback *it = s->playback_nodes; it; it = it->next_media) {
        if (it->session_id && it->session_id == ev->target_id) { m = it; break; }
    }
    if (!m) return;
    AsterNode *n = m->binding.node;
    JSContext *ctx = s->context;
    script_enter(s);
    switch (ev->kind) {
    case ASTER_MEDIA_EVT_LOADED_METADATA: {
        uint32_t prev_w = m->video_width, prev_h = m->video_height;
        m->duration = (ev->u.metadata.duration_ms >= 0.0) ? (ev->u.metadata.duration_ms / 1000.0) : INFINITY;
        m->video_width = ev->u.metadata.video_width;
        m->video_height = ev->u.metadata.video_height;
        if (m->ready_state < 1u) m->ready_state = 1u;
        if (dom_is(n, "video")) {
            aster_media_video_set_size(s->owner, n, m->video_width, m->video_height);
            dom_changed(n->document);
        }
        sync_control_state(m, true);
        (void)aster_script_dispatch_event(s, n, "loadedmetadata", false, false, NULL);
        if (dom_is(n, "video") && (prev_w != m->video_width || prev_h != m->video_height)) {
            (void)aster_script_dispatch_event(s, n, "resize", false, false, NULL);
        }
        break;
    }
    case ASTER_MEDIA_EVT_CAN_PLAY:
        m->ready_state = 4u;
        m->network = 1u;
        set_buffering(m, false);
        delay_load(m, false);
        sync_control_state(m, true);
        (void)aster_script_dispatch_event(s, n, "canplay", false, false, NULL);
        if (m->unpaused) {
            resolve_promises(s, take(m));
            (void)aster_script_dispatch_event(s, n, "playing", false, false, NULL);
        }
        break;
    case ASTER_MEDIA_EVT_BUFFERING:
        if (m->ready_state > 2u) m->ready_state = 2u;
        set_buffering(m, true);
        sync_control_state(m, true);
        (void)aster_script_dispatch_event(s, n, "waiting", false, false, NULL);
        break;
    case ASTER_MEDIA_EVT_TIME_UPDATE: {
        double next_pos = ev->u.time.position_ms / 1000.0;
        if (ev->u.time.buffered_ms >= 0.0) m->buffered_end = ev->u.time.buffered_ms / 1000.0;
        if (m->seek_guard_until_ns) {
            if (fabs(next_pos - m->seek_target) <= 0.65 || aster_now_ns(s->owner) >= m->seek_guard_until_ns) {
                m->seek_guard_until_ns = 0u;
            } else {
                sync_control_state(m, true);
                break;
            }
        }
        m->position = next_pos;
        m->ended = false;
        sync_control_state(m, true);
        (void)aster_script_dispatch_event(s, n, "timeupdate", false, false, NULL);
        break;
    }
    case ASTER_MEDIA_EVT_ENDED:
        m->seek_guard_until_ns = 0u;
        set_buffering(m, false);
        if (isfinite(m->duration) && m->duration > 0.0) {
            m->position = m->duration;
            if (m->buffered_end < m->duration) m->buffered_end = m->duration;
        }
        m->ended = true;
        m->unpaused = false;
        n->media_playing = false;
        sync_control_state(m, true);
        (void)aster_script_dispatch_event(s, n, "timeupdate", false, false, NULL);
        (void)aster_script_dispatch_event(s, n, "ended", false, false, NULL);
        break;
    case ASTER_MEDIA_EVT_ERROR: {
        JSValue error = JS_NewObjectClass(ctx, error_class);
        if (!JS_IsException(error)) { JS_FreeValue(ctx, m->error); m->error = error; }
        m->network = 3u;
        set_buffering(m, false);
        delay_load(m, false);
        sync_control_state(m, true);
        reject(s, take(m), "NotSupportedError");
        (void)aster_script_dispatch_event(s, n, "error", false, false, NULL);
        break;
    }
    case ASTER_MEDIA_EVT_VIDEO_FRAME:
        if (dom_is(n, "video")) {
            bool hp = false;
            (void)aster_media_video_query(s->owner, n, NULL, NULL, &hp);
            if (!hp && n->document) {
                if (n->document->view_paint_changed) {
                    n->document->view_paint_changed(n->document->view, n);
                    aster_wake(s->owner);
                } else {
                    dom_changed(n->document);
                }
            }
        }
        break;
    default:
        break;
    }
    script_leave(s);
}
static bool uri_has_ext_ci(const char *uri, const char *ext)
{
    if (!uri || !ext) return false;
    size_t ulen = strlen(uri);
    for (size_t i = 0; i < ulen; ++i) {
        if (uri[i] == '?' || uri[i] == '#') { ulen = i; break; }
    }
    size_t elen = strlen(ext);
    if (ulen < elen) return false;
    const char *tail = uri + (ulen - elen);
    for (size_t i = 0; i < elen; ++i) {
        char a = tail[i], b = ext[i];
        if (a >= 'A' && a <= 'Z') a = (char)(a + 32);
        if (b >= 'A' && b <= 'Z') b = (char)(b + 32);
        if (a != b) return false;
    }
    return true;
}

static const char *infer_mime_from_uri(const char *uri)
{
    if (!uri) return NULL;
    if (uri_has_ext_ci(uri, ".mp4") || uri_has_ext_ci(uri, ".m4v")) return "video/mp4";
    if (uri_has_ext_ci(uri, ".mov")) return "video/quicktime";
    if (uri_has_ext_ci(uri, ".avi")) return "video/x-msvideo";
    if (uri_has_ext_ci(uri, ".wav")) return "audio/wav";
    if (uri_has_ext_ci(uri, ".mp3")) return "audio/mpeg";
    if (uri_has_ext_ci(uri, ".m4a")) return "audio/mp4";
    if (uri_has_ext_ci(uri, ".aac")) return "audio/aac";
    return NULL;
}

static AsterStatus try_decoder_open(Aster *owner, const AsterMediaDecoder *cand, uint64_t sid,
                                    AsterMediaKind kind, const char *scheme, const char *uri,
                                    const char *mime, const AsterMediaDecoderHost *host,
                                    AsterMediaSession **out_sess)
{
    AsterStatus st = ASTER_UNSUPPORTED;
    if (scheme[0] && cand->supports_uri_scheme && cand->supports_uri_scheme(cand->context, scheme) && cand->open_uri) {
        st = cand->open_uri(cand->context, sid, kind, uri, host, out_sess);
    } else if ((!scheme[0] || !strcmp(scheme, "file")) && cand->open_stream) {
        const char *rel = (!strcmp(scheme, "file") && !strncmp(uri, "file://", 7)) ? (uri + 7) : uri;
        if (rel[0] == '/') {
            const char *mp = aster_mounted_path(owner);
            if (mp && *mp) {
                size_t mpl = strlen(mp);
                if (!strncmp(rel, mp, mpl) && rel[mpl] == '/') rel += mpl + 1u;
            }
            while (*rel == '/') ++rel;
        }
        AsterMediaByteSource *src = NULL;
        if (aster_media_open_resource_source(owner, rel, mime, &src) == ASTER_OK && src) {
            st = cand->open_stream(cand->context, sid, kind, src, host, out_sess);
            if (st != ASTER_OK && src->close) src->close(src->context);
        }
    } else if ((!strcmp(scheme, "http") || !strcmp(scheme, "https")) && cand->open_stream) {
        AsterMediaByteSource *src = NULL;
        if (aster_media_open_stream_source(owner, uri, mime, &src) == ASTER_OK && src) {
            st = cand->open_stream(cand->context, sid, kind, src, host, out_sess);
            if (st != ASTER_OK && src->close) src->close(src->context);
        }
    }
    if (st != ASTER_OK && cand->open_uri) {
        st = cand->open_uri(cand->context, sid, kind, uri, host, out_sess);
    }
    return st;
}

static bool open_provider_session(Playback *m, const char *uri, const char *mime)
{
    AsterScript *s = m->binding.script;
    Aster *owner = s->owner;
    if (!uri || !*uri || !aster_media_has_playback_backend(owner)) return false;

    close_media_session(m);
    AsterNode *n = m->binding.node;
    bool is_video_el = dom_is(n, "video");
    AsterMediaKind kind = is_video_el ? ASTER_MEDIA_KIND_VIDEO : ASTER_MEDIA_KIND_AUDIO;

    /* Extract scheme if present (e.g. "rtsp", "camera", "http", "file"). */
    char scheme[24] = {0};
    const char *colon = strchr(uri, ':');
    if (colon && colon > uri && (size_t)(colon - uri) < sizeof(scheme)) {
        bool valid_scheme = true;
        for (const char *c = uri; c < colon; ++c) {
            if (!((*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') ||
                  (*c >= '0' && *c <= '9') || *c == '+' || *c == '-' || *c == '.')) {
                valid_scheme = false; break;
            }
        }
        if (valid_scheme) {
            size_t sl = (size_t)(colon - uri);
            for (size_t i = 0; i < sl; ++i)
                scheme[i] = (char)((uri[i] >= 'A' && uri[i] <= 'Z') ? (uri[i] + 32) : uri[i]);
            scheme[sl] = '\0';
        }
    }
    if (!strcmp(scheme, "camera")) kind = ASTER_MEDIA_KIND_CAMERA;
    else if (!strcmp(scheme, "mic")) kind = ASTER_MEDIA_KIND_MIC;

    uint64_t sid = aster_media_next_id(owner);
    AsterMediaDecoderHost host = {
        .audio_out = aster_media_get_audio_out(owner),
        .video_out = aster_media_get_video_out(owner),
        .video_surface = NULL
    };
    if (is_video_el && host.video_out) {
        (void)aster_media_video_surface_alloc(owner, sid, &host.video_surface);
    }

    AsterMediaSession *sess = NULL;
    const AsterMediaDecoder *dec = NULL;
    const AsterMediaCamera *cam = NULL;
    AsterStatus st = ASTER_UNSUPPORTED;

    if (!strcmp(scheme, "aster-stream")) {
        const char *stream_id = uri + 15; /* strlen("aster-stream://") */
        AsterMediaLiveStreamInfo ls_info;
        if (!*stream_id || !aster_media_live_stream_find(owner, stream_id, &ls_info)) {
            if (host.video_surface) aster_media_video_surface_free(owner, host.video_surface);
            return false;
        }
        st = aster_media_live_stream_attach_session(owner, stream_id, sid, &host);
        if (st != ASTER_OK) {
            if (host.video_surface) aster_media_video_surface_free(owner, host.video_surface);
            return false;
        }
        size_t slen = strlen(stream_id);
        if (slen >= sizeof(m->live_stream_id)) slen = sizeof(m->live_stream_id) - 1u;
        memcpy(m->live_stream_id, stream_id, slen);
        m->live_stream_id[slen] = '\0';
        m->session_id = sid;
        m->session = NULL;
        m->video_surface = host.video_surface;
        m->decoder = NULL;
        m->camera = NULL;
        m->duration = INFINITY;
        m->video_width = ls_info.width;
        m->video_height = ls_info.height;
        bool muted_attr = false;
        (void)dom_control_attr(n, "muted", &muted_attr);
        aster_media_live_stream_set_muted(owner, m->live_stream_id, m->muted_set ? m->muted : muted_attr);
        aster_media_live_stream_set_volume(owner, m->live_stream_id, (float)m->volume);
        if (is_video_el) {
            (void)aster_media_video_attach_live_stream(owner, n, sid, m->live_stream_id, host.video_surface);
            if (ls_info.width && ls_info.height) aster_media_video_set_size(owner, n, ls_info.width, ls_info.height);
            dom_changed(n->document);
        }
        m->unpaused = true;
        n->media_playing = true;
        sync_control_state(m, true);
        return true;
    }

    if (kind == ASTER_MEDIA_KIND_CAMERA) {
        cam = aster_media_get_camera(owner);
        if (cam && cam->open_device) {
            const char *dev_id = !strncmp(uri, "camera://", 9) ? (uri + 9) : "0";
            AsterMediaCameraConfig ccfg = { .width = 0u, .height = 0u, .fps = 0u, .mirror_x = false };
            st = cam->open_device(cam->context, sid, dev_id, &ccfg, &host, &sess);
        }
    } else {
        const char *eff_mime = (mime && *mime) ? mime : infer_mime_from_uri(uri);
        const AsterMediaDecoder *first_cand = aster_media_match_decoder(owner, kind, scheme[0] ? scheme : NULL, eff_mime);
        if (first_cand) {
            st = try_decoder_open(owner, first_cand, sid, kind, scheme, uri, eff_mime, &host, &sess);
            if (st == ASTER_OK && sess) dec = first_cand;
        }
        if (st != ASTER_OK || !sess) {
            bool need_video = (kind == ASTER_MEDIA_KIND_VIDEO);
            bool need_audio = (kind == ASTER_MEDIA_KIND_AUDIO || kind == ASTER_MEDIA_KIND_MIC);
            size_t total = aster_media_decoder_count(owner);
            for (size_t i = 0; i < total; ++i) {
                const AsterMediaDecoder *cand = aster_media_get_decoder(owner, i);
                if (!cand || cand == first_cand) continue;
                if (need_video && !(cand->caps & ASTER_DECODER_CAP_VIDEO)) continue;
                if (need_audio && !(cand->caps & ASTER_DECODER_CAP_AUDIO)) continue;
                st = try_decoder_open(owner, cand, sid, kind, scheme, uri, eff_mime, &host, &sess);
                if (st == ASTER_OK && sess) { dec = cand; break; }
            }
        }
    }

    if (st != ASTER_OK || !sess) {
        if (host.video_surface) aster_media_video_surface_free(owner, host.video_surface);
        return false;
    }

    m->session_id = sid;
    m->session = sess;
    m->video_surface = host.video_surface;
    m->decoder = dec;
    m->camera = cam;

    if (dec) {
        if (dec->set_volume) (void)dec->set_volume(dec->context, sess, (float)m->volume);
        bool muted_attr = false;
        (void)dom_control_attr(n, "muted", &muted_attr);
        if (dec->set_muted) (void)dec->set_muted(dec->context, sess, m->muted_set ? m->muted : muted_attr);
        bool loop_attr = false;
        (void)dom_control_attr(n, "loop", &loop_attr);
        if (dec->set_loop) (void)dec->set_loop(dec->context, sess, loop_attr);
        if (dec->set_playback_rate) (void)dec->set_playback_rate(dec->context, sess, (float)m->playback_rate);
    }
    if (is_video_el) {
        (void)aster_media_video_attach(owner, n, sid, sess, host.video_surface, dec, cam);
        dom_changed(n->document);
    }
    bool autoplay_attr = false;
    (void)dom_control_attr(n, "autoplay", &autoplay_attr);
    if (m->unpaused || autoplay_attr || cam) {
        if (dec && dec->play) {
            m->unpaused = true;
            n->media_playing = true;
            (void)dec->play(dec->context, sess);
        } else if (cam && cam->start) {
            m->unpaused = true;
            n->media_playing = true;
            (void)cam->start(cam->context, sess);
        }
    }
    sync_control_state(m, true);
    return true;
}
void script_playback_close(AsterScript *s)
{
    aster_media_set_control_handler(s->owner, NULL, NULL);
    if (s->playback_listener_id) {
        aster_media_remove_listener(s->owner, s->playback_listener_id);
        s->playback_listener_id = 0;
    }
    for (Playback *it = s->playback_nodes; it; it = it->next_media)
        close_media_session(it);
    cancel_tasks(s,NULL);
}
static void fire(Aster *,void *);
static void probe_complete(Aster *owner,const AsterResourceLoadResult *result,void *opaque)
{
    /* No decoder accepts the representation. Failure is delivered on the media
     * task source after the load, including transport/size/policy failures. */
    (void)result;
    PlaybackTask *t=opaque;
    aster_resource_load_release(t->resource);t->resource=NULL;
    AsterScript *s=t->media->binding.script;
    AsterStatus st=aster_timer_start(owner,0,0,fire,t,&t->id);
    if(st!=ASTER_OK){
        t->media->candidate=NULL;delay_load(t->media,false);
        s->control_error=st;unlink_task(s,t);free_task(s,t);
    }
}
static bool keyword(AsterStringView,const char *);
static AsterStatus schedule(PlaybackTask *t)
{
    Playback *m=t->media;AsterScript *s=m->binding.script;AsterNode *n=m->binding.node;
    if((t->kind==DIRECT_ERROR || t->kind==SOURCE_ERROR) && JS_IsString(m->current_src) &&
       (t->kind==SOURCE_ERROR || dom_control_attr(n,"src",NULL).length)){
        const char *url=JS_ToCString(s->context,m->current_src);
        if(!url)return ASTER_NOMEM;
        bool remote=!strncmp(url,"https://",8) || !strncmp(url,"http://",7);
        AsterStatus st=ASTER_INVALID;
        if(remote){
            AsterDocument *d=n->document;
            const char *base=dom_resource_path(d);
            bool from_remote=!strncmp(base,"http://",7) || !strncmp(base,"https://",8);
            size_t limit=d->owner->config.resource_limit_bytes;
            AsterResourceLoadOptions options={.url=url,.remote_initiator=from_remote,
                .referrer=d->address,.referrer_policy=d->outgoing_policy,.max_bytes=limit<512?limit:512};
            st=dom_load_subresource(d,&options,dom_is(n,"video")?"video":"audio",probe_complete,t,&t->resource);
            bool cors;AsterStringView attr=dom_control_attr(n,"crossorigin",&cors);
            if(st==ASTER_OK && cors)resource_set_cors(t->resource,
                keyword(attr,"use-credentials"));
        }
        JS_FreeCString(s->context,url);
        if(st==ASTER_OK || st==ASTER_NOMEM)return st;
    }
    return aster_timer_start(s->owner,0,0,fire,t,&t->id);
}
static AsterStatus queue(Playback *m,TaskKind kind,AsterNode *child,PlayPromise **promises)
{
    AsterScript *s=m->binding.script;JSContext *ctx=s->context;
    PlaybackTask *t=aster_allocate(s->owner,sizeof(*t));
    if(!t)return ASTER_NOMEM;
    *t=(PlaybackTask){.media=m,.hold=JS_DupValue(ctx,m->binding.weak),
        .source=child?script_wrap_pending(s,child):JS_UNDEFINED,.kind=kind,.prev=s->playback_tail};
    AsterStatus st=JS_IsException(t->source)?ASTER_NOMEM:schedule(t);
    if(st!=ASTER_OK){free_task(s,t);return st;}
    if(t->prev)t->prev->next=t;else s->playback_tasks=t;
    s->playback_tail=t;
    if(kind==SKIPPED_SOURCE){t->delays_load=true;++s->playback_delays;}
    if(promises){t->promises=*promises;*promises=NULL;}
    return ASTER_OK;
}
/* Publish transitions in pairs so a failed second allocation cannot leave
 * an event for a state change that the caller never committed. */
static AsterStatus queue_pair(Playback *m,TaskKind first,TaskKind second,PlayPromise **promises)
{
    AsterScript *s=m->binding.script;
    AsterStatus st=queue(m,first,NULL,NULL);
    if(st!=ASTER_OK)return st;
    PlaybackTask *queued=s->playback_tail;
    st=queue(m,second,NULL,promises);
    if(st!=ASTER_OK){
        aster_timer_cancel(s->owner,queued->id);unlink_task(s,queued);free_task(s,queued);
    }
    return st;
}
static AsterStatus current_url(Playback *m,AsterNode *n,AsterStringView raw)
{
    JSContext *ctx=m->binding.script->context;
    JSValue url=script_media_url(ctx,n,raw,true,false);
    if(JS_IsException(url))return ASTER_NOMEM;
    JS_FreeValue(ctx,m->current_src);m->current_src=url;return ASTER_OK;
}
static AsterStatus next_candidate(Playback *);
static JSValue continue_candidates(JSContext *ctx,int argc,JSValueConst *argv)
{
    (void)argc;AsterScript *s=script_context(ctx);
    Playback *m=(Playback *)script_binding(s,argv[0]);
    uint32_t generation;
    if(JS_ToUint32(ctx,&generation,argv[1])<0)return JS_EXCEPTION;
    if(!m || m->generation!=generation || s->owner->closed)return JS_UNDEFINED;
    AsterStatus st=next_candidate(m);
    if(st!=ASTER_OK)delay_load(m,false);
    return script_status(ctx,st);
}
static AsterStatus selection_job(Playback *m,JSJobFunc *job)
{
    JSContext *ctx=m->binding.script->context;
    JSValue args[]={m->binding.weak,JS_NewUint32(ctx,m->generation)};
    int result=JS_EnqueueJob(ctx,job,2,args);JS_FreeValue(ctx,args[1]);
    return result<0?ASTER_NOMEM:ASTER_OK;
}
static AsterStatus next_candidate(Playback *m)
{
    AsterNode *n=m->cursor?m->cursor->next:m->binding.node->first;
    for(;n;n=n->next){
        m->cursor=n;
        if(!dom_is(n,"source"))continue;
        AsterStringView src=dom_control_attr(n,"src",NULL),type=dom_control_attr(n,"type",NULL);
        bool usable=src.length && !type.length;
        AsterStringView media=dom_control_attr(n,"media",NULL);
        if(usable && media.length){
            CssSyntax query={0};
            AsterStatus st=css_tokenize(n->document->owner,media.data,media.length,false,&query);
            if(st==ASTER_OK)usable=css_document_media_matches(n->document,&query);
            css_syntax_destroy(&query);
            if(st!=ASTER_OK)return st;
        }
        if(usable){
            JSContext *ctx=m->binding.script->context;
            JSValue url=script_media_url(ctx,n,src,true,false);
            if(JS_IsException(url))return ASTER_NOMEM;
            if(JS_ToBool(ctx,url)){
                JS_FreeValue(ctx,m->current_src);m->current_src=url;
                AsterStatus st=queue(m,SOURCE_ERROR,n,NULL);
                if(st==ASTER_OK)m->candidate=n;
                return st;
            }
            JS_FreeValue(ctx,url);
        }
        /* Skip invalid candidates at stable state. Their error events remain
         * queued even when script subsequently removes the source element. */
        AsterStatus st=queue(m,SKIPPED_SOURCE,n,NULL);
        return st==ASTER_OK?selection_job(m,continue_candidates):st;
    }
    m->network=3;m->waiting=true;delay_load(m,false);return ASTER_OK;
}
static AsterStatus select_source(Playback *m)
{
    AsterNode *n=m->binding.node;
    AsterScript *s=m->binding.script;
    bool has_backend = aster_media_has_playback_backend(s->owner);

    /* srcObject (MediaStream from getUserMedia) takes precedence over src / <source> */
    if (has_backend && !JS_IsNull(m->src_object) && !JS_IsUndefined(m->src_object)) {
        const char *uri = script_media_stream_uri(s, m->src_object, NULL);
        if (uri) {
            m->network = 2;
            AsterStatus st = queue(m, LOADSTART, NULL, NULL);
            if (st != ASTER_OK) return st;
            if (open_provider_session(m, uri, NULL)) return ASTER_OK;
            return queue(m, DIRECT_ERROR, NULL, NULL);
        }
    }

    bool has_src;AsterStringView src=dom_control_attr(n,"src",&has_src);
    if(!has_src){
        AsterNode *child=n->first;
        while(child && !dom_is(child,"source"))child=child->next;
        if(!child){m->network=0;delay_load(m,false);return ASTER_OK;}
    }
    m->network=2;
    AsterStatus st=queue(m,LOADSTART,NULL,NULL);
    if(st!=ASTER_OK)return st;
    if(!has_src){
        if(has_backend){
            for(AsterNode *c=n->first;c;c=c->next){
                if(!dom_is(c,"source"))continue;
                AsterStringView csrc=dom_control_attr(c,"src",NULL);
                AsterStringView ctype=dom_control_attr(c,"type",NULL);
                if(!csrc.length)continue;
                char mbuf[128] = {0};
                if(ctype.length){
                    size_t ml=ctype.length<sizeof(mbuf)-1?ctype.length:sizeof(mbuf)-1;
                    memcpy(mbuf,ctype.data,ml);mbuf[ml]='\0';
                    if(aster_media_can_play_type(s->owner,mbuf)==ASTER_MEDIA_PLAY_NONE)continue;
                }
                if(current_url(m,c,csrc)!=ASTER_OK)continue;
                const char *u=JS_ToCString(s->context,m->current_src);
                bool opened=u && open_provider_session(m,u,mbuf[0]?mbuf:NULL);
                if(u)JS_FreeCString(s->context,u);
                if(opened)return ASTER_OK;
            }
        }
        return next_candidate(m);
    }
    if(src.length && (st=current_url(m,n,src))!=ASTER_OK)return st;
    if(has_backend && src.length){
        const char *u=JS_ToCString(s->context,m->current_src);
        bool opened=u && open_provider_session(m,u,NULL);
        if(u)JS_FreeCString(s->context,u);
        if(opened)return ASTER_OK;
    }
    return queue(m,DIRECT_ERROR,NULL,NULL);
}
static JSValue stable_selection(JSContext *ctx,int argc,JSValueConst *argv)
{
    (void)argc;AsterScript *s=script_context(ctx);
    Playback *m=(Playback *)script_binding(s,argv[0]);
    uint32_t generation;
    if(JS_ToUint32(ctx,&generation,argv[1])<0)return JS_EXCEPTION;
    if(!m || !m->selecting || m->generation!=generation || s->owner->closed)return JS_UNDEFINED;
    m->selecting=false;
    AsterStatus st=select_source(m);
    if(st!=ASTER_OK)delay_load(m,false);
    return script_status(ctx,st);
}
static AsterStatus select_later(Playback *m)
{
    if(m->selecting)return ASTER_OK;
    AsterStatus st=selection_job(m,stable_selection);
    if(st!=ASTER_OK)return st;
    m->selecting=true;m->network=3;delay_load(m,true);return ASTER_OK;
}
static void fire(Aster *owner,void *opaque)
{
    PlaybackTask *t=opaque;Playback *m=t->media;AsterScript *s=m->binding.script;
    JSContext *ctx=s->context;uint32_t generation=m->generation;
    unlink_task(s,t);script_enter(s);
    AsterStatus st=ASTER_OK;
    if(t->kind==DIRECT_ERROR){
        JSValue error=JS_NewObjectClass(ctx,error_class);
        if(JS_IsException(error))st=ASTER_NOMEM;
        else {JS_FreeValue(ctx,m->error);m->error=error;m->network=3;}
        t->promises=take(m);
    }
    AsterNode *target=JS_IsUndefined(t->source)?m->binding.node:script_node(ctx,t->source);
    bool deliver=t->kind!=SOURCE_ERROR || m->candidate==target;
    if(t->kind==SOURCE_ERROR)m->candidate=NULL;
    if(st==ASTER_OK && deliver)st=aster_script_dispatch_event(s,target,events[t->kind],false,false,NULL);
    if(t->promises){reject(s,t->promises,t->kind==DIRECT_ERROR?"NotSupportedError":"AbortError");t->promises=NULL;}
    if(generation==m->generation && !owner->closed){
        if(t->kind==DIRECT_ERROR)delay_load(m,false);
        else if(t->kind==SOURCE_ERROR && st==ASTER_OK)st=selection_job(m,continue_candidates);
        if(st!=ASTER_OK)delay_load(m,false);
    }
    if(st!=ASTER_OK && st!=ASTER_CLOSED){
        s->control_error=st;
        if(JS_HasException(ctx))script_report_exception(s);
    }
    script_leave(s);free_task(s,t);
}
static AsterStatus load(Playback *m)
{
    AsterScript *s=m->binding.script;
    close_media_session(m);
    ++m->generation;m->selecting=m->waiting=false;m->cursor=m->candidate=NULL;
    cancel_tasks(s,m);delay_load(m,false);
    AsterStatus st=ASTER_OK;
    if(m->network==1 || m->network==2)st=queue(m,ABORT,NULL,NULL);
    if(m->network && st==ASTER_OK)st=queue(m,EMPTIED,NULL,NULL);
    if(m->unpaused){m->unpaused=false;m->binding.node->media_playing=false;dom_changed(m->binding.node->document);reject(s,take(m),"AbortError");}
    m->position=0;
    JS_FreeValue(s->context,m->error);m->error=JS_NULL;
    return st==ASTER_OK?select_later(m):st;
}
void script_playback_change(void *opaque,AsterNode *node,AsterNode *child,bool removing)
{
    AsterScript *s=opaque;
    if(!s || node->document!=s->document || s->owner->closed)return;
    if(removing){
        Playback *m=node->binding;
        if(m && m->cursor==child)m->cursor=child->prev;
        if(m && m->candidate==child)m->candidate=NULL;
        return;
    }
    JSValue hold=script_wrap_pending(s,node);Playback *m=node->binding;
    AsterStatus st=ASTER_OK;
    if(JS_IsException(hold))st=ASTER_NOMEM;
    else if(!child)st=load(m);
    else if(!m->network)st=select_later(m);
    else if(m->waiting){
        m->network=2;m->waiting=false;delay_load(m,true);st=selection_job(m,continue_candidates);
    }
    if(st!=ASTER_OK){if(m)delay_load(m,false);s->control_error=st;}
    JS_FreeValue(s->context,hold);
}

static Playback *receiver(JSContext *ctx,JSValueConst value)
{
    AsterNode *n=script_node(ctx,value);
    if(!n)return NULL;
    if(n->script_flags & DOM_MEDIA_ELEMENT)return n->binding;
    JS_ThrowTypeError(ctx,"HTMLMediaElement required");return NULL;
}
static JSValue play(JSContext *ctx,Playback *m)
{
    AsterScript *s=m->binding.script;
    PlayPromise *p=aster_allocate(s->owner,sizeof(*p));
    if(!p)return JS_ThrowOutOfMemory(ctx);
    JSValue funcs[2],promise=JS_NewPromiseCapability(ctx,funcs);
    if(JS_IsException(promise)){aster_free(s->owner,p);return promise;}
    *p=(PlayPromise){.resolve=funcs[0],.reject=funcs[1]};
    if(!JS_IsNull(m->error)){reject(s,p,"NotSupportedError");return promise;}
    AsterStatus st=m->network?ASTER_OK:select_later(m);
    if(st==ASTER_OK && !m->unpaused)st=queue_pair(m,PLAY,WAITING,NULL);
    if(st!=ASTER_OK){clear_promises(s->runtime,s->owner,p);JS_FreeValue(ctx,promise);return script_status(ctx,st);}
    bool restart_from_end = m->ended;
    m->unpaused=true;m->ended=false;m->binding.node->media_playing=true;dom_changed(m->binding.node->document);
    if(restart_from_end){
        m->position=0.0;
        m->seek_target=0.0;
        m->seek_guard_until_ns=aster_now_ns(s->owner)+UINT64_C(600000000);
        if(m->session && m->decoder && m->decoder->seek)
            (void)m->decoder->seek(m->decoder->context, m->session, 0.0);
    }
    if(m->tail)m->tail->next=p;else m->pending=p;
    m->tail=p;
    if(m->session){
        AsterStatus pst = ASTER_UNSUPPORTED;
        if(m->decoder && m->decoder->play) pst = m->decoder->play(m->decoder->context, m->session);
        else if(m->camera && m->camera->start) pst = m->camera->start(m->camera->context, m->session);
        if(pst == ASTER_OK && m->ready_state >= 3u){
            resolve_promises(s,take(m));
        }
    } else if (m->live_stream_id[0] && m->ready_state >= 3u) {
        resolve_promises(s, take(m));
    }
    sync_control_state(m, true);
    return promise;
}
static AsterStatus pause(Playback *m)
{
    AsterStatus st=m->network?ASTER_OK:select_later(m);
    if(!m->unpaused || st!=ASTER_OK)return st;
    if(m->session){
        if(m->decoder && m->decoder->pause)(void)m->decoder->pause(m->decoder->context,m->session);
        else if(m->camera && m->camera->stop)(void)m->camera->stop(m->camera->context,m->session);
    }
    st=queue_pair(m,TIMEUPDATE,PAUSE,&m->pending);
    if(st==ASTER_OK){m->tail=NULL;m->unpaused=false;m->binding.node->media_playing=false;sync_control_state(m,true);dom_changed(m->binding.node->document);}
    return st;
}
enum { M_LOAD,M_PLAY,M_PAUSE,M_TYPE };
static JSValue method(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv,int id)
{
    Playback *m=receiver(ctx,self);if(!m)return JS_EXCEPTION;
    if(id==M_TYPE){
        if(!argc)return JS_ThrowTypeError(ctx,"Media type required");
        JSValue type=JS_ToString(ctx,argv[0]);if(JS_IsException(type))return type;
        const char *res="";
        const char *s=JS_ToCString(ctx,type);
        if(s){
            AsterMediaCanPlay cp=aster_media_can_play_type(m->binding.script->owner,s);
            res=(cp==ASTER_MEDIA_PLAY_PROBABLY)?"probably":(cp==ASTER_MEDIA_PLAY_MAYBE?"maybe":"");
            JS_FreeCString(ctx,s);
        }
        JS_FreeValue(ctx,type);return JS_NewString(ctx,res);
    }
    if(id==M_PLAY)return play(ctx,m);
    return script_status(ctx,id==M_PAUSE?pause(m):load(m));
}
enum { SRC,POSTER,PRELOAD,CONTROLS,AUTOPLAY,LOOP,DEFAULT_MUTED,INLINE,CROSS_ORIGIN,ERROR_VALUE,CURRENT_SRC,
       NETWORK,READY,PAUSED,ENDED,SEEKING,DURATION,POSITION,VOLUME,MUTED,VIDEO_WIDTH,VIDEO_HEIGHT,RANGES,
       SRC_OBJECT,PLAYBACK_RATE };
static const char *const attrs[]={"src","poster","preload","controls","autoplay","loop","muted","playsinline","crossorigin"};
static bool keyword(AsterStringView v,const char *word)
{
    if(v.length!=strlen(word))return false;
    for(size_t i=0;i<v.length;++i)if(html_lower((unsigned char)v.data[i])!=(uint32_t)word[i])return false;
    return true;
}
static JSValue get(JSContext *ctx,JSValueConst self,int id)
{
    Playback *m=receiver(ctx,self);if(!m)return JS_EXCEPTION;
    AsterNode *n=m->binding.node;
    if(id<=CROSS_ORIGIN){
        if((id==POSTER || id==INLINE) && !dom_is(n,"video"))return JS_ThrowTypeError(ctx,"HTMLVideoElement required");
        bool present;AsterStringView v=dom_control_attr(n,attrs[id],&present);
        if(id==SRC || id==POSTER)return script_media_url(ctx,n,v,present,true);
        if(id==CROSS_ORIGIN)return present?JS_NewString(ctx,keyword(v,"use-credentials")?"use-credentials":"anonymous"):JS_NULL;
        if(id==PRELOAD){
            if(present && (!v.length || keyword(v,"auto")))return JS_NewString(ctx,"auto");
            if(present && keyword(v,"none"))return JS_NewString(ctx,"none");
            return JS_NewString(ctx,"metadata");
        }
        return JS_NewBool(ctx,present);
    }
    switch(id){
    case RANGES:return JS_NewObjectClass(ctx,ranges_class);
    case ERROR_VALUE:return JS_DupValue(ctx,m->error);
    case CURRENT_SRC:return JS_IsUndefined(m->current_src)?JS_NewString(ctx,""):JS_DupValue(ctx,m->current_src);
    case NETWORK:return JS_NewInt32(ctx,(int)m->network);
    case READY:return JS_NewInt32(ctx,(int)m->ready_state);
    case PAUSED:return JS_NewBool(ctx,!m->unpaused);
    case ENDED:return JS_NewBool(ctx,m->ended);
    case SEEKING:return JS_NewBool(ctx,m->seeking);
    case DURATION:return JS_NewFloat64(ctx,m->duration);
    case POSITION:return JS_NewFloat64(ctx,m->position);
    case VOLUME:return JS_NewFloat64(ctx,m->volume);
    case PLAYBACK_RATE:return JS_NewFloat64(ctx,m->playback_rate);
    case SRC_OBJECT:return JS_DupValue(ctx,m->src_object);
    case MUTED:{bool present;dom_control_attr(n,"muted",&present);return JS_NewBool(ctx,m->muted_set?m->muted:present);}
    case VIDEO_WIDTH:if(!dom_is(n,"video"))return JS_ThrowTypeError(ctx,"HTMLVideoElement required");return JS_NewUint32(ctx,m->video_width);
    case VIDEO_HEIGHT:if(!dom_is(n,"video"))return JS_ThrowTypeError(ctx,"HTMLVideoElement required");return JS_NewUint32(ctx,m->video_height);
    }
    return JS_NewInt32(ctx,0);
}
static JSValue set(JSContext *ctx,JSValueConst self,JSValueConst v,int id)
{
    Playback *m=receiver(ctx,self);if(!m)return JS_EXCEPTION;
    AsterNode *n=m->binding.node;AsterStatus st;
    const AsterMediaDecoder *dec=m->decoder;
    if((id==POSTER || id==INLINE) && !dom_is(n,"video"))return JS_ThrowTypeError(ctx,"HTMLVideoElement required");
    if(id==SRC_OBJECT){
        JS_FreeValue(ctx,m->src_object);
        m->src_object=JS_IsNull(v)||JS_IsUndefined(v)?JS_NULL:JS_DupValue(ctx,v);
        st=load(m);
    }else if(id==PLAYBACK_RATE){
        double rate;if(JS_ToFloat64(ctx,&rate,v)<0)return JS_EXCEPTION;
        if(!isfinite(rate))return JS_ThrowTypeError(ctx,"Finite playbackRate required");
        m->playback_rate=rate;
        if(m->session && dec && dec->set_playback_rate)(void)dec->set_playback_rate(dec->context,m->session,(float)rate);
        sync_control_state(m, true);
        return JS_UNDEFINED;
    }else if(id==CROSS_ORIGIN && JS_IsNull(v)){
        st=aster_node_remove_attribute(n,attrs[id]);if(st==ASTER_NOT_FOUND)st=ASTER_OK;
    }else if(id<=PRELOAD || id==CROSS_ORIGIN){
        size_t len;const char *str=JS_ToCStringLen(ctx,&len,v);if(!str)return JS_EXCEPTION;
        st=aster_node_set_attribute(n,attrs[id],str,len);JS_FreeCString(ctx,str);
    }else if(id<=INLINE){
        bool bval=JS_ToBool(ctx,v)!=0;
        st=bval?aster_node_set_attribute(n,attrs[id],"",0):aster_node_remove_attribute(n,attrs[id]);
        if(st==ASTER_NOT_FOUND)st=ASTER_OK;
        if(id==LOOP && m->session && dec && dec->set_loop)(void)dec->set_loop(dec->context,m->session,bval);
    }else if(id==MUTED || id==VOLUME){
        double value=0;
        if(id==VOLUME){
            if(JS_ToFloat64(ctx,&value,v)<0)return JS_EXCEPTION;
            if(!isfinite(value))return JS_ThrowTypeError(ctx,"Finite volume required");
            if(value<0 || value>1)return script_dom_error(ctx,"IndexSizeError","Volume outside [0,1]");
            if(value==m->volume)return JS_UNDEFINED;
        }else if(m->muted_set && (JS_ToBool(ctx,v)!=0)==m->muted)return JS_UNDEFINED;
        st=queue(m,VOLUME_CHANGE,NULL,NULL);
        if(st==ASTER_OK){
            if(id==VOLUME){
                m->volume=value;
                if(m->session && dec && dec->set_volume)(void)dec->set_volume(dec->context,m->session,(float)value);
                if(m->live_stream_id[0])aster_media_live_stream_set_volume(m->binding.script->owner,m->live_stream_id,(float)value);
            }else{
                m->muted=JS_ToBool(ctx,v)!=0;m->muted_set=true;
                if(m->session && dec && dec->set_muted)(void)dec->set_muted(dec->context,m->session,m->muted);
                if(m->live_stream_id[0])aster_media_live_stream_set_muted(m->binding.script->owner,m->live_stream_id,m->muted);
            }
            sync_control_state(m, true);
        }
    }else{
        double value;if(JS_ToFloat64(ctx,&value,v)<0)return JS_EXCEPTION;
        if(!isfinite(value))return JS_ThrowTypeError(ctx,"Finite playback time required");
        if(value<0.0)value=0.0;
        if(isfinite(m->duration) && m->duration>0.0 && value>m->duration)value=m->duration;
        m->position=value;
        m->ended=false;
        m->seek_target=value;
        m->seek_guard_until_ns=aster_now_ns(m->binding.script->owner)+UINT64_C(600000000);
        if(m->session && dec && dec->seek)(void)dec->seek(dec->context,m->session,value*1000.0);
        sync_control_state(m, true);
        return JS_UNDEFINED;
    }
    if(st==ASTER_OK)st=script_sync(m->binding.script);
    return script_status(ctx,st);
}
static JSValue illegal(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{(void)self;(void)argc;(void)argv;return JS_ThrowTypeError(ctx,"Illegal constructor");}
static JSValue error_value(JSContext *ctx,JSValueConst self,int id)
{
    if(JS_GetClassID(self)!=error_class)return JS_ThrowTypeError(ctx,"MediaError required");
    return id?JS_NewString(ctx,"No supported decoder"):JS_NewInt32(ctx,4);
}
static JSValue ranges_length(JSContext *ctx,JSValueConst self)
{
    if(JS_GetClassID(self)!=ranges_class)return JS_ThrowTypeError(ctx,"TimeRanges required");
    return JS_NewInt32(ctx,0);
}
static JSValue range_boundary(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv)
{
    if(JS_GetClassID(self)!=ranges_class || !argc)return JS_ThrowTypeError(ctx,"TimeRanges and index required");
    uint32_t index;if(JS_ToUint32(ctx,&index,argv[0])<0)return JS_EXCEPTION;
    return script_dom_error(ctx,"IndexSizeError","No buffered time range at this index");
}
static int install_value(JSContext *ctx,JSValueConst global,JSClassID *class_id,const char *name,
                         const JSCFunctionListEntry *props,int count)
{
    JS_NewClassID(class_id);
    JSClassDef def={.class_name=name};
    if(script_ensure_class(JS_GetRuntime(ctx),*class_id,&def)<0)return -1;
    JSValue proto=JS_NewObject(ctx),ctor=JS_NewCFunction2(ctx,illegal,name,0,JS_CFUNC_constructor,0);
    int status=-1;
    if(JS_IsException(proto)||JS_IsException(ctor) || JS_SetPropertyFunctionList(ctx,proto,props,count)<0)goto done;
    JS_SetConstructor(ctx,ctor,proto);
    if(class_id==&error_class){
        static const char *const names[]={"MEDIA_ERR_ABORTED","MEDIA_ERR_NETWORK","MEDIA_ERR_DECODE","MEDIA_ERR_SRC_NOT_SUPPORTED"};
        for(unsigned i=0;i<4;++i){
            if(JS_DefinePropertyValueStr(ctx,proto,names[i],JS_NewInt32(ctx,(int)i+1),JS_PROP_ENUMERABLE)<0 ||
               JS_DefinePropertyValueStr(ctx,ctor,names[i],JS_NewInt32(ctx,(int)i+1),JS_PROP_ENUMERABLE)<0)goto done;
        }
    }
    JS_SetClassProto(ctx,*class_id,JS_DupValue(ctx,proto));
    status=JS_DefinePropertyValueStr(ctx,global,name,JS_DupValue(ctx,ctor),JS_PROP_CONFIGURABLE|JS_PROP_WRITABLE);
done:
    JS_FreeValue(ctx,proto);JS_FreeValue(ctx,ctor);return status;
}
static JSValue audio(JSContext *ctx,JSValueConst target,int argc,JSValueConst *argv)
{
    AsterScript *s=script_context(ctx);AsterNode *node;
    JSValue src=argc && !JS_IsUndefined(argv[0])?JS_ToString(ctx,argv[0]):JS_UNDEFINED;
    if(JS_IsException(src))return src;
    AsterStatus st=aster_node_create(s->document,ASTER_NODE_ELEMENT,ASTER_NS_HTML,"audio",NULL,0,&node);
    if(st!=ASTER_OK){JS_FreeValue(ctx,src);return script_status(ctx,st);}
    JSValue result=script_wrap_pending(s,node);
    if(!JS_IsException(result)){
        st=aster_node_set_attribute(node,"preload","auto",4);
        if(st==ASTER_OK && !JS_IsUndefined(src)){
            size_t len;const char *text=JS_ToCStringLen(ctx,&len,src);
            if(!text)st=ASTER_NOMEM;
            else {st=aster_node_set_attribute(node,"src",text,len);JS_FreeCString(ctx,text);}
        }
        JSValue proto=JS_GetPropertyStr(ctx,target,"prototype");
        if(st==ASTER_OK && (JS_IsException(proto) || (JS_IsObject(proto) && JS_SetPrototype(ctx,result,proto)<0)))st=ASTER_NOMEM;
        JS_FreeValue(ctx,proto);
        if(st!=ASTER_OK){JS_FreeValue(ctx,result);result=script_status(ctx,st);}
    }
    aster_node_release(node);JS_FreeValue(ctx,src);return result;
}
static bool on_native_media_action(void *opaque, void *dom_node,
                                   AsterMediaControlAction action, double value)
{
    AsterScript *s = (AsterScript *)opaque;
    AsterNode *n = (AsterNode *)dom_node;
    if (!s || !n || s->owner->closed || !(n->script_flags & DOM_MEDIA_ELEMENT)) return false;
    if (!aster_media_has_playback_backend(s->owner)) return false;

    JSValue hold = JS_UNDEFINED;
    Playback *m = (Playback *)n->binding;
    if (!m) {
        hold = script_wrap_pending(s, n);
        if (JS_IsException(hold)) return false;
        m = (Playback *)n->binding;
    }
    if (!m) {
        if (!JS_IsUndefined(hold)) JS_FreeValue(s->context, hold);
        return false;
    }

    script_enter(s);
    const AsterMediaDecoder *dec = m->decoder;
    switch (action) {
    case ASTER_MEDIA_ACT_TOGGLE_PLAY:
        action = m->unpaused ? ASTER_MEDIA_ACT_PAUSE : ASTER_MEDIA_ACT_PLAY;
        /* fall through */
    case ASTER_MEDIA_ACT_PLAY:
        if (action == ASTER_MEDIA_ACT_PLAY) {
            JSValue p = play(s->context, m);
            JS_FreeValue(s->context, p);
            break;
        }
        /* fall through */
    case ASTER_MEDIA_ACT_PAUSE:
        (void)pause(m);
        break;
    case ASTER_MEDIA_ACT_SEEK: {
        double pos = isfinite(value) ? value : 0.0;
        if (pos < 0.0) pos = 0.0;
        if (isfinite(m->duration) && m->duration > 0.0 && pos > m->duration) pos = m->duration;
        m->position = pos;
        m->ended = false;
        m->seek_target = pos;
        m->seek_guard_until_ns = aster_now_ns(s->owner) + UINT64_C(600000000);
        if (m->session && dec && dec->seek) (void)dec->seek(dec->context, m->session, pos * 1000.0);
        sync_control_state(m, true);
        (void)aster_script_dispatch_event(s, n, "seeking", false, false, NULL);
        (void)aster_script_dispatch_event(s, n, "timeupdate", false, false, NULL);
        (void)aster_script_dispatch_event(s, n, "seeked", false, false, NULL);
        break;
    }
    case ASTER_MEDIA_ACT_SET_VOLUME: {
        double vol = isfinite(value) ? value : 1.0;
        if (vol < 0.0) vol = 0.0;
        if (vol > 1.0) vol = 1.0;
        m->volume = vol;
        m->muted = (vol <= 0.01);
        m->muted_set = true;
        if (m->session && dec) {
            if (dec->set_volume) (void)dec->set_volume(dec->context, m->session, (float)vol);
            if (dec->set_muted) (void)dec->set_muted(dec->context, m->session, m->muted);
        }
        if (m->live_stream_id[0]) {
            aster_media_live_stream_set_volume(s->owner, m->live_stream_id, (float)vol);
            aster_media_live_stream_set_muted(s->owner, m->live_stream_id, m->muted);
        }
        sync_control_state(m, true);
        (void)aster_script_dispatch_event(s, n, "volumechange", false, false, NULL);
        break;
    }
    case ASTER_MEDIA_ACT_SET_MUTED: {
        m->muted = (value != 0.0);
        m->muted_set = true;
        if (m->session && dec && dec->set_muted) (void)dec->set_muted(dec->context, m->session, m->muted);
        if (m->live_stream_id[0]) aster_media_live_stream_set_muted(s->owner, m->live_stream_id, m->muted);
        sync_control_state(m, true);
        (void)aster_script_dispatch_event(s, n, "volumechange", false, false, NULL);
        break;
    }
    case ASTER_MEDIA_ACT_SET_RATE: {
        double r = (isfinite(value) && value > 0.0) ? value : 1.0;
        m->playback_rate = r;
        if (m->session && dec && dec->set_playback_rate) (void)dec->set_playback_rate(dec->context, m->session, (float)r);
        sync_control_state(m, true);
        (void)aster_script_dispatch_event(s, n, "ratechange", false, false, NULL);
        break;
    }
    default:
        break;
    }
    script_leave(s);
    if (!JS_IsUndefined(hold)) JS_FreeValue(s->context, hold);
    return true;
}

#define RW(name,id) JS_CGETSET_MAGIC_DEF(name,get,set,id)
#define RO(name,id) JS_CGETSET_MAGIC_DEF(name,get,NULL,id)
int script_playback_init(AsterScript *s)
{
    JSContext *ctx=s->context;
    static const JSCFunctionListEntry props[]={
        JS_CFUNC_MAGIC_DEF("load",0,method,M_LOAD),JS_CFUNC_MAGIC_DEF("play",0,method,M_PLAY),
        JS_CFUNC_MAGIC_DEF("pause",0,method,M_PAUSE),JS_CFUNC_MAGIC_DEF("canPlayType",1,method,M_TYPE),
        RW("src",SRC),RW("crossOrigin",CROSS_ORIGIN),RW("preload",PRELOAD),RW("autoplay",AUTOPLAY),RW("controls",CONTROLS),RW("loop",LOOP),
        RW("defaultMuted",DEFAULT_MUTED),RW("muted",MUTED),RW("volume",VOLUME),RW("currentTime",POSITION),
        RW("srcObject",SRC_OBJECT),RW("playbackRate",PLAYBACK_RATE),
        RO("buffered",RANGES),RO("played",RANGES),RO("seekable",RANGES),RO("duration",DURATION),RO("ended",ENDED),RO("seeking",SEEKING),RO("paused",PAUSED),
        RO("networkState",NETWORK),RO("readyState",READY),RO("currentSrc",CURRENT_SRC),RO("error",ERROR_VALUE)};
    s->playback_listener_id = aster_media_add_listener(s->owner, on_playback_media_event, s);
    aster_media_set_control_handler(s->owner, on_native_media_action, s);
    static const JSCFunctionListEntry video[]={RW("playsInline",INLINE),RW("poster",POSTER),
        RO("videoWidth",VIDEO_WIDTH),RO("videoHeight",VIDEO_HEIGHT)};
    if(JS_SetPropertyFunctionList(ctx,s->prototypes[SCRIPT_MEDIA],props,sizeof(props)/sizeof(*props))<0 ||
       JS_SetPropertyFunctionList(ctx,s->prototypes[SCRIPT_VIDEO],video,sizeof(video)/sizeof(*video))<0)return -1;
    JSValue global=JS_GetGlobalObject(ctx);
    JSValue ctor=JS_GetPropertyStr(ctx,global,"HTMLMediaElement");
    static const JSCFunctionListEntry error_props[]={
        JS_CGETSET_MAGIC_DEF("code",error_value,NULL,0),JS_CGETSET_MAGIC_DEF("message",error_value,NULL,1)};
    static const JSCFunctionListEntry ranges_props[]={JS_CGETSET_DEF("length",ranges_length,NULL),
        JS_CFUNC_DEF("start",1,range_boundary),JS_CFUNC_DEF("end",1,range_boundary)};
    int result=JS_IsException(ctor)?-1:install_value(ctx,global,&error_class,"MediaError",error_props,2);
    if(result>=0)result=install_value(ctx,global,&ranges_class,"TimeRanges",ranges_props,3);
    if(result>=0){
        JSValue factory=JS_NewCFunction2(ctx,audio,"Audio",0,JS_CFUNC_constructor,0);
        if(JS_IsException(factory) || JS_DefinePropertyValueStr(ctx,factory,"prototype",JS_DupValue(ctx,s->prototypes[SCRIPT_AUDIO]),0)<0)result=-1;
        else result=JS_DefinePropertyValueStr(ctx,global,"Audio",JS_DupValue(ctx,factory),JS_PROP_CONFIGURABLE|JS_PROP_WRITABLE);
        JS_FreeValue(ctx,factory);
    }
    static const char *const constants[]={"NETWORK_EMPTY","NETWORK_IDLE","NETWORK_LOADING","NETWORK_NO_SOURCE",
        "HAVE_NOTHING","HAVE_METADATA","HAVE_CURRENT_DATA","HAVE_FUTURE_DATA","HAVE_ENOUGH_DATA"};
    for(unsigned i=0;i<9 && result>=0;++i){
        unsigned value=i<4?i:i-4;
        if(JS_DefinePropertyValueStr(ctx,ctor,constants[i],JS_NewUint32(ctx,value),JS_PROP_ENUMERABLE)<0 ||
           JS_DefinePropertyValueStr(ctx,s->prototypes[SCRIPT_MEDIA],constants[i],JS_NewUint32(ctx,value),JS_PROP_ENUMERABLE)<0)result=-1;
    }
    JS_FreeValue(ctx,ctor);JS_FreeValue(ctx,global);return result;
}
