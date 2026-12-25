/*
 * Aster | A S T E R
 * Internal Media Registry, Decoder Routing, Video Surface Tracking & Event Queue | 2026-12-09
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 */
#ifndef ASTER_MEDIA_INTERNAL_H
#define ASTER_MEDIA_INTERNAL_H

#include "aster/media.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*AsterMediaListenerFn)(void *opaque, const AsterMediaEvent *ev);

/* Pump queued thread-safe media events on the Aster main loop. */
void aster_media_pump_core(void *media_core);

/* Generate monotonically increasing IDs for sessions, utterances, ASR jobs, surfaces. */
uint64_t aster_media_next_id(Aster *owner);

/* Subscribe/unsubscribe internal listeners (script playback, Web Audio, Web Speech). */
uint64_t aster_media_add_listener(Aster *owner, AsterMediaListenerFn fn, void *opaque);
void     aster_media_remove_listener(Aster *owner, uint64_t listener_id);

/* Build a zero-copy AsterMediaByteSource from an Aster mounted / .astp / local resource. */
AsterStatus aster_media_open_resource_source(Aster *owner, const char *path,
                                             const char *mime_hint,
                                             AsterMediaByteSource **out_source);

AsterStatus aster_media_open_stream_source(Aster *owner, const char *uri,
                                           const char *mime_hint,
                                           AsterMediaByteSource **out_source);

/* Check if at least one playback-capable module (decoder/camera) is registered. */
bool aster_media_has_playback_backend(Aster *owner);

/* Query canPlayType across all registered decoders in descending priority order. */
AsterMediaCanPlay aster_media_can_play_type(Aster *owner, const char *mime_type);

/* Find best registered decoder matching kind + optional scheme/mime. */
const AsterMediaDecoder *aster_media_match_decoder(Aster *owner, AsterMediaKind kind,
                                                   const char *scheme, const char *mime_type);

/* Allocate/release a VideoOut surface respecting ASTER_MEDIA_MAX_VIDEO_SURFACES. */
AsterStatus aster_media_video_surface_alloc(Aster *owner, uint64_t surface_id,
                                            AsterMediaVideoSurface **out_surface);
void        aster_media_video_surface_free(Aster *owner, AsterMediaVideoSurface *surface);

/* Active <video> DOM node registry for compositor viewport sync & rounded hole-punching. */
AsterStatus aster_media_video_attach(Aster *owner, void *dom_node, uint64_t session_id,
                                     AsterMediaSession *session,
                                     AsterMediaVideoSurface *surface,
                                     const AsterMediaDecoder *decoder,
                                     const AsterMediaCamera *camera);
AsterStatus aster_media_video_attach_live_stream(Aster *owner, void *dom_node, uint64_t session_id,
                                                 const char *stream_id,
                                                 AsterMediaVideoSurface *surface);
void        aster_media_video_detach(Aster *owner, void *dom_node);

/* Live stream session subscription & control hooks (called by playback.c / media_apis.c). */
AsterStatus aster_media_live_stream_attach_session(Aster *owner, const char *stream_id,
                                                   uint64_t session_id,
                                                   const AsterMediaDecoderHost *host);
void        aster_media_live_stream_detach_session(Aster *owner, const char *stream_id,
                                                   uint64_t session_id);
void        aster_media_live_stream_set_muted(Aster *owner, const char *stream_id, bool muted);
void        aster_media_live_stream_set_volume(Aster *owner, const char *stream_id, float volume);
void        aster_media_live_stream_set_track_enabled(Aster *owner, const char *stream_id,
                                                      bool is_video, bool enabled);
void        aster_media_video_set_size(Aster *owner, void *dom_node, uint32_t w, uint32_t h);
bool        aster_media_video_query(Aster *owner, void *dom_node,
                                    uint32_t *out_w, uint32_t *out_h, bool *out_hole_punch);
bool        aster_media_has_hole_punch_video(Aster *owner);
void        aster_media_video_update_viewport(Aster *owner, void *dom_node,
                                              const AsterMediaViewport *vp);
bool        aster_media_video_snapshot(Aster *owner, void *dom_node, AsterMediaSnapshot *out_snap);
void        aster_media_video_begin_paint(Aster *owner);
void        aster_media_video_end_paint(Aster *owner);

/* =========================================================================
 * Native UI (<audio controls> / <video controls>) <-> Playback Live Bridge
 * Keeps aster_view completely decoupled from aster_script.
 * ========================================================================= */

typedef struct {
    double position_sec;
    double duration_sec;
    double buffered_sec;
    double volume;
    double playback_rate;
    bool   playing;
    bool   muted;
    bool   ended;
    bool   buffering;
    bool   has_backend;
} AsterMediaControlState;

typedef enum {
    ASTER_MEDIA_ACT_TOGGLE_PLAY = 1,
    ASTER_MEDIA_ACT_PLAY        = 2,
    ASTER_MEDIA_ACT_PAUSE       = 3,
    ASTER_MEDIA_ACT_SEEK        = 4,
    ASTER_MEDIA_ACT_SET_VOLUME  = 5,
    ASTER_MEDIA_ACT_SET_MUTED   = 6,
    ASTER_MEDIA_ACT_SET_RATE    = 7
} AsterMediaControlAction;

typedef bool (*AsterMediaControlActionFn)(void *opaque, void *dom_node,
                                          AsterMediaControlAction action, double value);

void aster_media_set_control_handler(Aster *owner, AsterMediaControlActionFn fn, void *opaque);
void aster_media_control_sync(Aster *owner, void *dom_node, const AsterMediaControlState *state);
bool aster_media_control_query(Aster *owner, void *dom_node, AsterMediaControlState *out_state);
void aster_media_control_detach(Aster *owner, void *dom_node);
bool aster_media_control_dispatch(Aster *owner, void *dom_node,
                                  AsterMediaControlAction action, double value);

#ifdef __cplusplus
}
#endif

#endif /* ASTER_MEDIA_INTERNAL_H */
