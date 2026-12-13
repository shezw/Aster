/* Aster | A S T E R | Structured per-frame profiler hooks | 2026-12-12
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_PROF_INTERNAL_H
#define ASTER_PROF_INTERNAL_H
#include "aster/aster.h"
#include "aster/graphics.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#if ASTER_INSPECTOR_ENABLE

enum { ASTER_PROF_RING_SIZE = 64, ASTER_NET_RING_SIZE = 128 };

typedef enum AsterNetPhase {
    ASTER_NET_PHASE_QUEUED = 0,
    ASTER_NET_PHASE_CONNECTING,
    ASTER_NET_PHASE_TLS,
    ASTER_NET_PHASE_SENDING,
    ASTER_NET_PHASE_WAITING,
    ASTER_NET_PHASE_RECEIVING,
    ASTER_NET_PHASE_DONE,
    ASTER_NET_PHASE_FAILED
} AsterNetPhase;

typedef enum AsterNetEventKind {
    ASTER_NET_EVT_STARTED = 0,
    ASTER_NET_EVT_UPDATED,
    ASTER_NET_EVT_FINISHED
} AsterNetEventKind;

static inline const char *aster_prof_net_phase_name(AsterNetPhase p)
{
    switch (p) {
    case ASTER_NET_PHASE_QUEUED:     return "queued";
    case ASTER_NET_PHASE_CONNECTING: return "connecting";
    case ASTER_NET_PHASE_TLS:        return "tls";
    case ASTER_NET_PHASE_SENDING:    return "sending";
    case ASTER_NET_PHASE_WAITING:    return "waiting";
    case ASTER_NET_PHASE_RECEIVING:  return "receiving";
    case ASTER_NET_PHASE_DONE:       return "done";
    case ASTER_NET_PHASE_FAILED:     return "failed";
    default:                         return "pending";
    }
}

typedef struct AsterNetRecord {
    uint64_t id;
    uint64_t start_ns;
    uint64_t end_ns;
    uint64_t connect_ns;
    uint64_t tls_ns;
    uint64_t ttfb_ns;
    uint64_t download_ns;
    size_t bytes;
    size_t encoded_bytes;
    uint64_t expected_bytes;
    uint32_t http_status;
    uint32_t redirects;
    AsterStatus status;
    AsterNetPhase phase;
    bool finished;
    bool remote;
    bool cached;
    bool validated;
    char method[12];
    char kind[16];
    char content_type[64];
    char url[256];
} AsterNetRecord;

typedef struct AsterFrameProf {
    uint64_t frame_seq;
    uint64_t timestamp_ns;
    uint64_t total_ns;
    AsterPixelRect rect;
    uint32_t region_count;
    uint32_t cluster_count;
    bool damage_all;
    bool ui_partial;
    char damage_reason[32];
    char build_reason[32];
    char render_reason[32];

    /* [PROF:view] top-level stages */
    uint64_t update_ns;
    uint64_t prepare_ns;
    uint64_t render_ns;

    /* [PROF:inc_patch] & [inc_patch_detail] */
    bool inc_attempted;
    bool inc_handled;
    bool inc_text_changed;
    uint32_t inc_ops;
    uint32_t inc_subtrees;
    uint32_t inc_boundaries;
    uint32_t inc_motion_sizes;
    uint32_t inc_dirty_z;
    uint32_t inc_mounted;
    int32_t inc_bail;
    uint64_t inc_total_ns;
    uint64_t inc_style_ns;
    uint64_t inc_reflow_ns;
    uint64_t inc_order_ns;
    uint64_t inc_repaint_ns;
    uint64_t inc_transform_ns;
    uint64_t inc_hit_ns;
    uint64_t inc_pm_ns;

    /* [PROF:rebuild] */
    bool rebuilt;
    bool rebuild_can_diff;
    bool rebuild_img_dirty;
    uint64_t rebuild_style_ns;
    uint64_t rebuild_tree_ns;
    uint64_t rebuild_layout_ns;
    uint64_t rebuild_post_ns;
    uint64_t rebuild_total_ns;

    /* [PROF:style] */
    bool style_recorded;
    bool style_scoped_only;
    uint32_t style_fallback_mask;
    uint32_t style_scope_count;
    uint32_t style_visited;
    uint32_t style_fast;
    uint32_t style_reused;
    uint32_t style_resolved;
    uint32_t style_unaffected;
    uint64_t style_motion1_ns;
    uint64_t style_sources_ns;
    uint64_t style_loop_ns;
    uint64_t style_motion2_ns;

    /* [PROF:paint] & canvas inplace */
    uint64_t paint_box_ns;
    uint64_t paint_text_ns;
    uint64_t paint_img_ns;
    uint64_t paint_svg_ns;
    uint64_t paint_other_ns;
    uint64_t paint_canvas_inplace_ns;
    uint32_t paint_box_cnt;
    uint32_t paint_text_cnt;
    uint32_t paint_img_cnt;
    uint32_t paint_svg_cnt;
    uint32_t paint_other_cnt;
    uint32_t paint_canvas_inplace_cnt;

    /* [PROF:aster_cache] */
    uint32_t cache_captures;
    uint32_t cache_card_hits;
    uint32_t cache_policy_fast_hits;
    uint32_t cache_static_hits;
    uint32_t cache_hw_fallbacks;
    size_t cache_live_bytes;

    /* [PROF:layer_comp] */
    bool layer_comp_handled;
    bool layer_comp_restore_base;
    uint64_t layer_comp_ns;
    uint32_t layer_count;
    uint32_t layer_solid;
    uint32_t layer_direct;
    uint32_t layer_scroll_window;
    uint32_t layer_scroll_hits;
    uint32_t layer_scroll_strips;
    uint32_t layer_surface_hits;
    uint32_t layer_surface_renders;
    uint32_t layer_fast_base_snaps;
    uint32_t layer_occluded_skips;
    uint32_t layer_policy_forced;
    uint32_t layer_policy_blocked;
    size_t layer_live_bytes;

    /* [PROF:gfx] / [PROF:cvs] + per-frame Acc2D deltas */
    uint64_t gfx_path_ns;
    uint64_t gfx_fill_solid_ns;
    uint64_t gfx_fill_grad_ns;
    uint64_t gfx_stroke_solid_ns;
    uint64_t gfx_stroke_grad_ns;
    uint64_t gfx_backdrop_ns;
    uint64_t gfx_persp_ns;
    uint64_t gfx_raster_ns;
    uint64_t gfx_img_hw_ns;
    uint64_t gfx_img_cpu_ns;
    uint64_t gfx_opgrp_hw_ns;
    uint64_t gfx_sync_cpu_ns;
    uint32_t gfx_path_cnt;
    uint32_t gfx_fill_solid_cnt;
    uint32_t gfx_fill_grad_cnt;
    uint32_t gfx_stroke_solid_cnt;
    uint32_t gfx_stroke_grad_cnt;
    uint32_t gfx_backdrop_cnt;
    uint32_t gfx_persp_cnt;
    uint32_t gfx_raster_cnt;
    uint32_t gfx_img_hw_cnt;
    uint32_t gfx_img_cpu_cnt;
    uint32_t gfx_opgrp_cnt;
    uint32_t gfx_sync_cpu_cnt;
    uint64_t acc2d_hw_fills;
    uint64_t acc2d_hw_blits;
    uint64_t acc2d_hw_scaled_blits;
    uint64_t acc2d_hw_blurs;
    uint64_t acc2d_hw_mask_fills;
    uint64_t acc2d_cpu_fallbacks;
    uint64_t acc2d_sync_hw;
    uint64_t acc2d_sync_cpu;
    char acc2d_skip_reason[24];

    /* Optional JS hotpath frame delta */
    bool has_hotpath;
    uint64_t js_dom_mut_cnt;
    uint64_t js_style_set_cnt;
    uint64_t js_geom_read_cnt;
    uint64_t js_gc_ns;
    uint64_t js_event_ns;

    /* End-of-frame memory watermark */
    size_t heap_live_bytes;
    size_t hw_surface_live_bytes;
} AsterFrameProf;

typedef struct AsterProfRecorder {
    bool active;
    bool stderr_mirror;
    bool track_hotpath;
    bool in_frame;
    uint64_t next_seq;
    uint32_t head;
    uint32_t count;
    AsterFrameProf current;
    AsterFrameProf frames[ASTER_PROF_RING_SIZE];
    uint64_t base_hw_fills;
    uint64_t base_hw_blits;
    uint64_t base_hw_scaled_blits;
    uint64_t base_hw_blurs;
    uint64_t base_hw_mask_fills;
    uint64_t base_cpu_fallbacks;
    uint64_t base_sync_hw;
    uint64_t base_sync_cpu;
    void (*on_frame_committed)(void *ctx, const AsterFrameProf *frame);
    void *on_frame_ctx;
    /* Network / resource load ring buffer (host-heap owned by inspector). */
    AsterNetRecord *net_ring;
    uint32_t net_cap;
    uint32_t net_head;
    uint32_t net_count;
    uint64_t net_next_id;
    bool suppress_net;
    void (*on_net_record)(void *ctx, const AsterNetRecord *rec);
    void (*on_net_event)(void *ctx, AsterNetEventKind kind, const AsterNetRecord *rec);
    void *on_net_ctx;
} AsterProfRecorder;

static inline void aster_prof_copy_str(char *dst, size_t cap, const char *src)
{
    if (!dst || !cap) return;
    if (!src) { dst[0] = '\0'; return; }
    size_t n = strlen(src);
    if (n >= cap) n = cap - 1;
    memcpy(dst, src, n);
    dst[n] = '\0';
}

static inline const char *aster_prof_infer_kind(const char *url, const char *content_type)
{
    if (content_type && content_type[0]) {
        if (strstr(content_type, "text/html")) return "document";
        if (strstr(content_type, "text/css")) return "stylesheet";
        if (strstr(content_type, "javascript")) return "script";
        if (strstr(content_type, "image/")) return "image";
        if (strstr(content_type, "font/") || strstr(content_type, "woff")) return "font";
        if (strstr(content_type, "json")) return "fetch";
    }
    if (url && url[0]) {
        const char *q = strpbrk(url, "?#");
        size_t len = q ? (size_t)(q - url) : strlen(url);
        const char *dot = NULL;
        for (size_t i = len; i > 0; --i) {
            if (url[i - 1] == '/') break;
            if (url[i - 1] == '.') { dot = url + i; break; }
        }
        if (dot) {
            size_t elen = (size_t)((url + len) - dot);
            if ((elen == 3 && memcmp(dot, "css", 3) == 0)) return "stylesheet";
            if ((elen == 2 && memcmp(dot, "js", 2) == 0) || (elen == 3 && memcmp(dot, "mjs", 3) == 0)) return "script";
            if ((elen == 4 && memcmp(dot, "html", 4) == 0) || (elen == 3 && memcmp(dot, "htm", 3) == 0)) return "document";
            if ((elen == 3 && (memcmp(dot, "png", 3) == 0 || memcmp(dot, "jpg", 3) == 0 || memcmp(dot, "gif", 3) == 0 || memcmp(dot, "svg", 3) == 0)) ||
                (elen == 4 && (memcmp(dot, "jpeg", 4) == 0 || memcmp(dot, "webp", 4) == 0))) return "image";
            if ((elen == 3 && (memcmp(dot, "ttf", 3) == 0 || memcmp(dot, "otf", 3) == 0)) ||
                (elen == 4 && memcmp(dot, "woff", 4) == 0) || (elen == 5 && memcmp(dot, "woff2", 5) == 0)) return "font";
            if (elen == 4 && memcmp(dot, "json", 4) == 0) return "fetch";
        }
    }
    return "resource";
}

static inline bool aster_prof_is_internal_cache_probe(const char *url)
{
    if (!url || !url[0]) return false;
    const char *q = strpbrk(url, "?#");
    size_t len = q ? (size_t)(q - url) : strlen(url);
    return (len >= 4 && (memcmp(url + len - 4, ".jsb", 4) == 0 || memcmp(url + len - 4, ".pbt", 4) == 0)) ||
           (len >= 5 && (memcmp(url + len - 5, ".cssb", 5) == 0 || memcmp(url + len - 5, ".astc", 5) == 0));
}

static inline AsterNetRecord *aster_prof_find_net(AsterProfRecorder *rec, uint64_t id)
{
    if (!rec || !rec->net_ring || !rec->net_cap || !id) return NULL;
    uint32_t start = (rec->net_count < rec->net_cap) ? 0u : rec->net_head;
    for (uint32_t i = rec->net_count; i > 0; --i) {
        uint32_t idx = (start + i - 1u) % rec->net_cap;
        if (rec->net_ring[idx].id == id) return &rec->net_ring[idx];
    }
    return NULL;
}

static inline uint64_t aster_prof_net_start(AsterProfRecorder *rec, const AsterNetRecord *in)
{
    if (!rec || !rec->net_ring || !rec->net_cap || !in) return 0u;
    if (aster_prof_is_internal_cache_probe(in->url)) return 0u;
    AsterNetRecord entry = *in;
    entry.id = ++rec->net_next_id;
    entry.finished = false;
    if (entry.end_ns < entry.start_ns) entry.end_ns = entry.start_ns;
    rec->net_ring[rec->net_head] = entry;
    rec->net_head = (rec->net_head + 1u) % rec->net_cap;
    if (rec->net_count < rec->net_cap) ++rec->net_count;
    if (rec->on_net_event) {
        rec->on_net_event(rec->on_net_ctx, ASTER_NET_EVT_STARTED, &entry);
    }
    return entry.id;
}

static inline void aster_prof_net_update(AsterProfRecorder *rec, uint64_t id, AsterNetPhase phase,
                                         uint32_t http_status, size_t bytes, uint64_t expected_bytes,
                                         const char *content_type, uint64_t now_ns)
{
    AsterNetRecord *slot = aster_prof_find_net(rec, id);
    if (!slot || slot->finished) return;
    slot->phase = phase;
    if (http_status) slot->http_status = http_status;
    slot->bytes = bytes;
    slot->encoded_bytes = bytes;
    if (expected_bytes) slot->expected_bytes = expected_bytes;
    if (content_type && content_type[0]) {
        aster_prof_copy_str(slot->content_type, sizeof(slot->content_type), content_type);
        aster_prof_copy_str(slot->kind, sizeof(slot->kind), aster_prof_infer_kind(slot->url, content_type));
    }
    if (now_ns >= slot->start_ns) slot->end_ns = now_ns;
    if (rec->on_net_event) {
        rec->on_net_event(rec->on_net_ctx, ASTER_NET_EVT_UPDATED, slot);
    }
}

static inline void aster_prof_net_finish(AsterProfRecorder *rec, uint64_t id, const AsterNetRecord *in)
{
    if (!rec || !rec->net_ring || !rec->net_cap || !in) return;
    if (in->status != ASTER_OK && aster_prof_is_internal_cache_probe(in->url)) return;
    AsterNetRecord entry = *in;
    entry.finished = true;
    bool ok = (entry.status == ASTER_OK && (entry.http_status == 0u || (entry.http_status >= 200u && entry.http_status < 400u)));
    entry.phase = ok ? ASTER_NET_PHASE_DONE : ASTER_NET_PHASE_FAILED;
    AsterNetRecord *slot = aster_prof_find_net(rec, id);
    if (slot) {
        entry.id = slot->id;
        if (!entry.start_ns) entry.start_ns = slot->start_ns;
        if (!entry.expected_bytes) entry.expected_bytes = slot->expected_bytes;
        *slot = entry;
    } else {
        entry.id = id ? id : ++rec->net_next_id;
        rec->net_ring[rec->net_head] = entry;
        rec->net_head = (rec->net_head + 1u) % rec->net_cap;
        if (rec->net_count < rec->net_cap) ++rec->net_count;
    }
    if (rec->on_net_event) {
        rec->on_net_event(rec->on_net_ctx, ASTER_NET_EVT_FINISHED, &entry);
    } else if (rec->on_net_record) {
        rec->on_net_record(rec->on_net_ctx, &entry);
    }
}

static inline void aster_prof_record_net_rec(AsterProfRecorder *rec, const AsterNetRecord *in)
{
    aster_prof_net_finish(rec, 0u, in);
}

#define ASTER_PROF_REC(owner) ((owner) ? (owner)->prof_recorder : NULL)
#define ASTER_PROF_ACTIVE(owner) ((owner) != NULL && (owner)->prof_recorder != NULL && (owner)->prof_recorder->active)
#define ASTER_PROF_CUR(owner) (ASTER_PROF_ACTIVE(owner) && (owner)->prof_recorder->in_frame ? &(owner)->prof_recorder->current : NULL)

#else

#define ASTER_PROF_REC(owner) ((void)(owner), (void *)0)
#define ASTER_PROF_ACTIVE(owner) ((void)(owner), false)
#define ASTER_PROF_CUR(owner) ((void)(owner), (void *)0)

#endif /* ASTER_INSPECTOR_ENABLE */
#endif /* ASTER_PROF_INTERNAL_H */
