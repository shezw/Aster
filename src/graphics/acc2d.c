/* Aster | A S T E R | 2026-12-01
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "gfx_internal.h"
#include "acc2d_internal.h"
#include "../core/internal.h"
#include "../image/bitmap_internal.h"
#include <string.h>

static inline bool is_coherent(const AsterGraphicsDomain *d, const Aster2DSurface *s)
{
    return (d->acc2d_caps.mem_caps & ASTER_2D_MEM_CACHE_COHERENT) != 0u ||
           (s->flags & ASTER_2D_SURFACE_CACHE_COHERENT) != 0u;
}

static inline bool aligned_px(uint32_t val, uint16_t align)
{
    return align <= 1u || (val % align) == 0u;
}

static inline bool rect_aligned(const Aster2DCaps *c, AsterPixelRect r)
{
    return aligned_px(r.x, c->rect_x_align) &&
           aligned_px(r.y, c->rect_y_align) &&
           aligned_px(r.width, c->rect_w_align) &&
           aligned_px(r.height, c->rect_h_align);
}

static inline bool dims_in_range(uint32_t w, uint32_t h, uint32_t min_w, uint32_t min_h,
                                 uint32_t max_w, uint32_t max_h)
{
    if (!w || !h) return false;
    if (min_w && w < min_w) return false;
    if (min_h && h < min_h) return false;
    if (max_w && w > max_w) return false;
    if (max_h && h > max_h) return false;
    return true;
}

static uint64_t bitmap_min_alloc_area(const Aster2DCaps *c)
{
    /* Allocate HW-backed surfaces for images >= 2048 px (~45x45) so tiny icons/glyphs
     * stay off CMA pools while all blitable/scaled UI bitmaps live in HW memory. */
    uint64_t a = 2048u;
    if (c->min_blend_area_px && c->min_blend_area_px < a) a = c->min_blend_area_px;
    if (a < 2048u) a = 2048u;
    return a;
}

static void unlink_owned(AsterAcc2DOwnedSurface *owned)
{
    AsterGraphicsDomain *d = owned->domain;
    if (!d) return;
    if (owned->prev) owned->prev->next = owned->next;
    else d->acc2d_owned_surfaces = owned->next;
    if (owned->next) owned->next->prev = owned->prev;
    if (d->acc2d_stats.hw_surface_live_bytes >= owned->surface.size_bytes)
        d->acc2d_stats.hw_surface_live_bytes -= owned->surface.size_bytes;
    else
        d->acc2d_stats.hw_surface_live_bytes = 0;
    owned->prev = owned->next = NULL;
    owned->domain = NULL;
}

static void free_owned_now(AsterAcc2DOwnedSurface *owned)
{
    if (!owned) return;
    unlink_owned(owned);
    if (owned->imported) {
        if (owned->release_import) owned->release_import(owned->driver_context, &owned->surface);
    } else {
        if (owned->free_surface) owned->free_surface(owned->driver_context, &owned->surface);
    }
    aster_free(owned->owner, owned);
}

void aster_acc2d_trim_pools(AsterGraphicsDomain *d)
{
    if (!d) return;
    for (int i = 0; i < 2; ++i) {
        if (d->acc2d_recycle_pool[i]) {
            free_owned_now(d->acc2d_recycle_pool[i]);
            d->acc2d_recycle_pool[i] = NULL;
        }
    }
    if (d->acc2d_a8_pool) {
        free_owned_now(d->acc2d_a8_pool);
        d->acc2d_a8_pool = NULL;
    }
}

void aster_acc2d_free_owned_surface(AsterAcc2DOwnedSurface *owned)
{
    if (!owned) return;
    AsterGraphicsDomain *d = owned->domain;
    if (d && (d->acc2d_in_batch || d->acc2d_pending_hw))
        (void)aster_acc2d_finish_batch(d);
    if (owned->recyclable && !owned->imported && d && d->acc2d_active) {
        unlink_owned(owned);
        if (!d->acc2d_recycle_pool[0]) {
            d->acc2d_recycle_pool[0] = owned;
            return;
        }
        if (!d->acc2d_recycle_pool[1]) {
            d->acc2d_recycle_pool[1] = owned;
            return;
        }
        free_owned_now(d->acc2d_recycle_pool[1]);
        d->acc2d_recycle_pool[1] = d->acc2d_recycle_pool[0];
        d->acc2d_recycle_pool[0] = owned;
        return;
    }
    free_owned_now(owned);
}

static void owned_free_cb(void *ctx, void *surf_ptr)
{
    (void)ctx;
    aster_acc2d_free_owned_surface((AsterAcc2DOwnedSurface *)surf_ptr);
}

static void owned_mark_dirty_cb(void *surf_ptr)
{
    AsterAcc2DOwnedSurface *owned = (AsterAcc2DOwnedSurface *)surf_ptr;
    if (owned) owned->surface.domain = ASTER_2D_DOMAIN_CPU_DIRTY;
}

static bool alloc_owned_surface(AsterGraphicsDomain *d,
                                uint32_t width,
                                uint32_t height,
                                uint32_t usage,
                                bool require_tight_stride,
                                AsterAcc2DOwnedSurface **out_owned)
{
    *out_owned = NULL;
    if (!d || !d->acc2d_active) return false;
    const Aster2DCaps *c = &d->acc2d_caps;
    if (!(c->mem_caps & ASTER_2D_MEM_ALLOC_SURFACE) || !d->acc2d.alloc_surface || !d->acc2d.free_surface)
        return false;
    if (!(c->src_formats & ASTER_2D_FMT_ARGB8888_PREMUL)) return false;
    if (!dims_in_range(width, height, c->min_width, c->min_height, c->max_src_width, c->max_src_height))
        return false;
    if ((uint64_t)width * (uint64_t)height < bitmap_min_alloc_area(c)) return false;

    bool recyclable = (usage & (ASTER_2D_USAGE_IMAGE | ASTER_2D_USAGE_STAGING)) ==
                      (ASTER_2D_USAGE_IMAGE | ASTER_2D_USAGE_STAGING);
    if (recyclable) {
        for (int i = 0; i < 2; ++i) {
            AsterAcc2DOwnedSurface *pooled = d->acc2d_recycle_pool[i];
            if (!pooled) continue;
            if (pooled->surface.width == width && pooled->surface.height == height &&
                (!require_tight_stride || pooled->surface.stride_bytes == width * 4u)) {
                d->acc2d_recycle_pool[i] = NULL;
                pooled->surface.usage = usage;
                pooled->surface.domain = ASTER_2D_DOMAIN_CPU_DIRTY;
                pooled->domain = d;
                pooled->prev = NULL;
                pooled->next = d->acc2d_owned_surfaces;
                if (d->acc2d_owned_surfaces) d->acc2d_owned_surfaces->prev = pooled;
                d->acc2d_owned_surfaces = pooled;
                d->acc2d_stats.hw_surface_live_bytes += pooled->surface.size_bytes;
                if (d->acc2d_stats.hw_surface_live_bytes > d->acc2d_stats.hw_surface_peak_bytes)
                    d->acc2d_stats.hw_surface_peak_bytes = d->acc2d_stats.hw_surface_live_bytes;
                *out_owned = pooled;
                return true;
            }
        }
    }

    AsterAcc2DOwnedSurface *owned = aster_allocate(d->owner, sizeof(*owned));
    if (!owned) return false;
    memset(owned, 0, sizeof(*owned));

    Aster2DSurface surf = {0};
    AsterStatus st = d->acc2d.alloc_surface(d->acc2d.context, width, height,
                                            ASTER_2D_FMT_ARGB8888_PREMUL, usage, &surf);
    if (st != ASTER_OK && (d->acc2d_recycle_pool[0] || d->acc2d_recycle_pool[1])) {
        aster_acc2d_trim_pools(d);
        st = d->acc2d.alloc_surface(d->acc2d.context, width, height,
                                    ASTER_2D_FMT_ARGB8888_PREMUL, usage, &surf);
    }
    if (st != ASTER_OK || !surf.vaddr || !surf.stride_bytes ||
        (require_tight_stride && surf.stride_bytes != width * 4u)) {
        if (st == ASTER_OK && d->acc2d.free_surface)
            d->acc2d.free_surface(d->acc2d.context, &surf);
        aster_free(d->owner, owned);
        return false;
    }

    surf.domain = ASTER_2D_DOMAIN_CPU_DIRTY;
    owned->owner = d->owner;
    owned->domain = d;
    owned->free_surface = d->acc2d.free_surface;
    owned->driver_context = d->acc2d.context;
    owned->surface = surf;
    owned->imported = false;
    owned->recyclable = recyclable;

    owned->next = d->acc2d_owned_surfaces;
    if (d->acc2d_owned_surfaces) d->acc2d_owned_surfaces->prev = owned;
    d->acc2d_owned_surfaces = owned;

    d->acc2d_stats.hw_surface_allocs++;
    d->acc2d_stats.hw_surface_live_bytes += surf.size_bytes;
    if (d->acc2d_stats.hw_surface_live_bytes > d->acc2d_stats.hw_surface_peak_bytes)
        d->acc2d_stats.hw_surface_peak_bytes = d->acc2d_stats.hw_surface_live_bytes;

    *out_owned = owned;
    return true;
}

static bool acc2d_alloc_bitmap_cb(void *state,
                                  uint32_t width,
                                  uint32_t height,
                                  uint32_t usage,
                                  uint32_t **out_pixels,
                                  void **out_surface,
                                  void (**out_free)(void *, void *),
                                  void **out_free_ctx,
                                  void (**out_mark_dirty)(void *))
{
    AsterGraphicsDomain *d = (AsterGraphicsDomain *)state;
    AsterAcc2DOwnedSurface *owned = NULL;
    if (!alloc_owned_surface(d, width, height, usage, true, &owned)) return false;
    *out_pixels = (uint32_t *)owned->surface.vaddr;
    *out_surface = owned;
    *out_free = owned_free_cb;
    *out_free_ctx = NULL;
    *out_mark_dirty = owned_mark_dirty_cb;
    return true;
}

static bool acc2d_decode_image_cb(void *state,
                                  unsigned format,
                                  const void *data,
                                  size_t size,
                                  uint32_t max_dim,
                                  uint8_t orientation,
                                  uint32_t **out_pixels,
                                  uint32_t *out_w,
                                  uint32_t *out_h,
                                  uint32_t *out_nat_w,
                                  uint32_t *out_nat_h,
                                  bool *out_downsampled,
                                  void **out_surface,
                                  void (**out_free)(void *, void *),
                                  void **out_free_ctx,
                                  void (**out_mark_dirty)(void *))
{
    AsterGraphicsDomain *d = (AsterGraphicsDomain *)state;
    if (!d || !d->acc2d_active || !d->acc2d.decode_image || !d->acc2d.free_surface || !data || !size)
        return false;
    uint64_t need_cap = (format == ASTER_2D_DECODE_JPEG) ? ASTER_2D_CAP_DECODE_JPEG
                      : (format == ASTER_2D_DECODE_PNG)  ? ASTER_2D_CAP_DECODE_PNG
                      : 0ull;
    if (!need_cap || !(d->acc2d_caps.op_caps & need_cap))
        return false;

    Aster2DDecodeOp op = {
        .data = data,
        .size = size,
        .format = (Aster2DDecodeFormat)format,
        .max_width = max_dim,
        .max_height = max_dim,
        .orientation = orientation,
        .dst_format = ASTER_2D_FMT_ARGB8888_PREMUL,
        .usage = ASTER_2D_USAGE_IMAGE,
    };
    Aster2DDecodeResult res = {0};
    AsterStatus st = d->acc2d.decode_image(d->acc2d.context, &op, &res);
    if (st != ASTER_OK) {
        if (st == ASTER_UNSUPPORTED) d->acc2d_stats.cpu_fallbacks++;
        return false;
    }
    if (!res.surface.vaddr || !res.surface.width || !res.surface.height ||
        res.surface.stride_bytes != res.surface.width * 4u) {
        d->acc2d.free_surface(d->acc2d.context, &res.surface);
        return false;
    }

    AsterAcc2DOwnedSurface *owned = aster_allocate(d->owner, sizeof(*owned));
    if (!owned) {
        d->acc2d.free_surface(d->acc2d.context, &res.surface);
        return false;
    }
    memset(owned, 0, sizeof(*owned));
    if (res.opaque) res.surface.flags |= ASTER_2D_SURFACE_OPAQUE;
    owned->owner = d->owner;
    owned->domain = d;
    owned->free_surface = d->acc2d.free_surface;
    owned->driver_context = d->acc2d.context;
    owned->surface = res.surface;
    owned->imported = false;
    owned->recyclable = false;

    owned->next = d->acc2d_owned_surfaces;
    if (d->acc2d_owned_surfaces) d->acc2d_owned_surfaces->prev = owned;
    d->acc2d_owned_surfaces = owned;

    d->acc2d_stats.hw_image_decodes++;
    d->acc2d_stats.hw_surface_allocs++;
    d->acc2d_stats.hw_surface_live_bytes += owned->surface.size_bytes;
    if (d->acc2d_stats.hw_surface_live_bytes > d->acc2d_stats.hw_surface_peak_bytes)
        d->acc2d_stats.hw_surface_peak_bytes = d->acc2d_stats.hw_surface_live_bytes;

    *out_pixels = (uint32_t *)owned->surface.vaddr;
    *out_w = owned->surface.width;
    *out_h = owned->surface.height;
    *out_nat_w = res.natural_width ? res.natural_width : owned->surface.width;
    *out_nat_h = res.natural_height ? res.natural_height : owned->surface.height;
    *out_downsampled = res.downsampled;
    *out_surface = owned;
    *out_free = owned_free_cb;
    *out_free_ctx = NULL;
    *out_mark_dirty = owned_mark_dirty_cb;
    return true;
}

bool aster_acc2d_alloc_image_surface(AsterGraphics *g,
                                     uint32_t width,
                                     uint32_t height,
                                     uint32_t usage,
                                     AsterAcc2DOwnedSurface **out_owned)
{
    if (!g || !g->domain) return false;
    return alloc_owned_surface(g->domain, width, height, usage, true, out_owned);
}

bool aster_acc2d_supports_opacity_group(AsterGraphics *g)
{
    if (!g || !g->domain || !g->domain->acc2d_active) return false;
    const Aster2DCaps *c = &g->domain->acc2d_caps;
    if (!(c->mem_caps & ASTER_2D_MEM_ALLOC_SURFACE) || !g->domain->acc2d.alloc_surface ||
        !g->domain->acc2d.free_surface || !g->domain->acc2d.blit)
        return false;
    const uint64_t need = ASTER_2D_CAP_MULTI_ALPHA | ASTER_2D_CAP_BLEND_PREMUL_SRCOVER;
    if ((c->op_caps & need) != need) return false;
    if (!(c->src_formats & ASTER_2D_FMT_ARGB8888_PREMUL) ||
        !(c->dst_formats & ASTER_2D_FMT_ARGB8888_PREMUL))
        return false;
    return true;
}

static uint32_t round_up_group_dim(uint32_t v, uint32_t max_v)
{
    uint32_t r = (v + 63u) & ~63u;
    if (r < 64u) r = 64u;
    if (max_v && r > max_v) r = max_v;
    return r < v ? v : r;
}

Aster2DSurface *aster_acc2d_acquire_group_surface(AsterGraphics *g, uint32_t width, uint32_t height)
{
    if (!aster_acc2d_supports_opacity_group(g) || !width || !height) return NULL;
    AsterGraphicsDomain *d = g->domain;
    const Aster2DCaps *c = &d->acc2d_caps;
    uint32_t max_w = c->max_src_width;
    uint32_t max_h = c->max_src_height;
    if (c->max_dst_width && (!max_w || c->max_dst_width < max_w)) max_w = c->max_dst_width;
    if (c->max_dst_height && (!max_h || c->max_dst_height < max_h)) max_h = c->max_dst_height;
    if (!dims_in_range(width, height, c->min_width, c->min_height, max_w, max_h))
        return NULL;

    /* 1. Reuse an already large-enough free slot (zero ioctl/mmap per frame). */
    int free_slot = -1;
    for (int i = 0; i < 2; ++i) {
        if (d->acc2d_group_in_use[i]) continue;
        AsterAcc2DOwnedSurface *o = d->acc2d_group_pool[i];
        if (o && o->surface.width >= width && o->surface.height >= height) {
            if (d->acc2d_in_batch) (void)aster_acc2d_finish_batch(d);
            d->acc2d_group_in_use[i] = true;
            return &o->surface;
        }
        if (free_slot < 0) free_slot = i;
    }
    if (free_slot < 0) return NULL;

    /* 2. Allocate or grow the free slot to cover both existing and new dimensions. */
    uint32_t aw = round_up_group_dim(width, max_w);
    uint32_t ah = round_up_group_dim(height, max_h);
    if (d->acc2d_group_pool[free_slot]) {
        if (d->acc2d_in_batch) (void)aster_acc2d_finish_batch(d);
        if (d->acc2d_group_pool[free_slot]->surface.width > aw)
            aw = d->acc2d_group_pool[free_slot]->surface.width;
        if (d->acc2d_group_pool[free_slot]->surface.height > ah)
            ah = d->acc2d_group_pool[free_slot]->surface.height;
        aster_acc2d_free_owned_surface(d->acc2d_group_pool[free_slot]);
        d->acc2d_group_pool[free_slot] = NULL;
    }
    if (!dims_in_range(aw, ah, c->min_width, c->min_height, max_w, max_h)) {
        aw = width;
        ah = height;
    }
    AsterAcc2DOwnedSurface *owned = NULL;
    if (!alloc_owned_surface(d, aw, ah, ASTER_2D_USAGE_STAGING, false, &owned)) {
        /* Retry with exact dimensions if rounded-up allocation hit budget. */
        if ((aw != width || ah != height) &&
            !alloc_owned_surface(d, width, height, ASTER_2D_USAGE_STAGING, false, &owned))
            return NULL;
        if (!owned) return NULL;
    }
    d->acc2d_group_pool[free_slot] = owned;
    d->acc2d_group_in_use[free_slot] = true;
    return &owned->surface;
}

void aster_acc2d_release_group_surface(AsterGraphics *g, Aster2DSurface *surface)
{
    if (!g || !g->domain || !surface) return;
    AsterGraphicsDomain *d = g->domain;
    for (int i = 0; i < 2; ++i) {
        if (d->acc2d_group_pool[i] && &d->acc2d_group_pool[i]->surface == surface) {
            d->acc2d_group_in_use[i] = false;
            return;
        }
    }
}

AsterStatus aster_acc2d_submit_batch(AsterGraphicsDomain *d)
{
    if (!d || !d->acc2d_active) return ASTER_OK;
    if (!d->acc2d_in_batch) return ASTER_OK;
    d->acc2d_in_batch = false;
    if (d->acc2d.submit_batch) {
        AsterStatus st = d->acc2d.submit_batch(d->acc2d.context);
        if (st == ASTER_OK) d->acc2d_stats.hw_batches++;
        return st;
    }
    return ASTER_OK;
}

AsterStatus aster_acc2d_finish_batch(AsterGraphicsDomain *d)
{
    if (!d || !d->acc2d_active) return ASTER_OK;
    AsterStatus st = aster_acc2d_submit_batch(d);
    if (d->acc2d_pending_hw) {
        d->acc2d_pending_hw = false;
        if (d->acc2d.wait) {
            AsterStatus wst = d->acc2d.wait(d->acc2d.context, UINT64_MAX);
            d->acc2d_stats.hw_waits++;
            if (st == ASTER_OK) st = wst;
        }
    }
    return st;
}

void aster_acc2d_begin_frame(AsterGraphics *g)
{
    if (!g || !g->domain) return;
    g->domain->acc2d_frame_depth++;
}

AsterStatus aster_acc2d_end_frame(AsterGraphics *g)
{
    if (!g || !g->domain) return ASTER_OK;
    AsterGraphicsDomain *d = g->domain;
    if (d->acc2d_frame_depth > 0u) d->acc2d_frame_depth--;
    if (d->acc2d_frame_depth > 0u) return ASTER_OK;
    AsterStatus gpu_st = d->gpu_present_pending ? aster_gpu_flush_present(d) : ASTER_OK;
    if (!d->acc2d_active) return gpu_st;
    /* Async batching engines submit the combined multi-region command list
     * without stalling the CPU; synchronous callers wait lazily on CPU readback
     * (sync_target_cpu) or present(). */
    AsterStatus acc_st;
    if ((d->acc2d_caps.op_caps & ASTER_2D_CAP_ASYNC_BATCH) && d->acc2d.submit_batch) {
        acc_st = aster_acc2d_submit_batch(d);
    } else {
        acc_st = aster_acc2d_finish_batch(d);
    }
    return gpu_st != ASTER_OK ? gpu_st : acc_st;
}

static AsterStatus begin_batch_if_needed(AsterGraphicsDomain *d)
{
    if (!d->acc2d_in_batch && d->acc2d.begin_batch) {
        AsterStatus st = d->acc2d.begin_batch(d->acc2d.context);
        if (st != ASTER_OK) return st;
        d->acc2d_in_batch = true;
    }
    return ASTER_OK;
}

static AsterStatus ensure_hw(AsterGraphicsDomain *d, Aster2DSurface *surf, const AsterPixelRect *rect)
{
    if (!d || !surf) return ASTER_OK;
    if (surf->domain == ASTER_2D_DOMAIN_CPU_DIRTY && !is_coherent(d, surf) && d->acc2d.sync_for_hw) {
        const AsterPixelRect *r = (d->acc2d_caps.mem_caps & ASTER_2D_MEM_SYNC_RECT) ? rect : NULL;
        AsterStatus st = d->acc2d.sync_for_hw(d->acc2d.context, surf, r);
        if (st != ASTER_OK) return st;
        d->acc2d_stats.sync_for_hw_calls++;
    }
    if (surf->domain == ASTER_2D_DOMAIN_CPU_DIRTY)
        surf->domain = ASTER_2D_DOMAIN_CLEAN;
    return ASTER_OK;
}

AsterStatus aster_acc2d_ensure_cpu(AsterGraphics *g, Aster2DSurface *surf, const AsterPixelRect *rect)
{
    if (!g || !g->domain || !g->domain->acc2d_active || !surf) return ASTER_OK;
    AsterGraphicsDomain *d = g->domain;
    AsterStatus st = aster_acc2d_finish_batch(d);
    if (st != ASTER_OK) return st;
    if (surf->domain == ASTER_2D_DOMAIN_HW_DIRTY) {
        if (!is_coherent(d, surf) && d->acc2d.sync_for_cpu) {
            const AsterPixelRect *r = (d->acc2d_caps.mem_caps & ASTER_2D_MEM_SYNC_RECT) ? rect : NULL;
            st = d->acc2d.sync_for_cpu(d->acc2d.context, surf, r);
            if (st != ASTER_OK) return st;
            d->acc2d_stats.sync_for_cpu_calls++;
        }
        surf->domain = ASTER_2D_DOMAIN_CLEAN;
    }
    return ASTER_OK;
}

void aster_acc2d_detach_domain(AsterGraphicsDomain *d)
{
    if (!d) return;
    (void)aster_acc2d_finish_batch(d);
    aster_acc2d_trim_pools(d);
    for (int i = 0; i < 2; ++i) {
        if (d->acc2d_group_pool[i]) {
            aster_acc2d_free_owned_surface(d->acc2d_group_pool[i]);
            d->acc2d_group_pool[i] = NULL;
        }
        d->acc2d_group_in_use[i] = false;
    }
    if (d->owner && d->owner->acc2d_state == d) {
        d->owner->acc2d_state = NULL;
        d->owner->acc2d_alloc_bitmap = NULL;
        d->owner->acc2d_decode_image = NULL;
    }
    /* Detach remaining owned surfaces cleanly so later bitmap releases never touch freed domain. */
    while (d->acc2d_owned_surfaces) {
        unlink_owned(d->acc2d_owned_surfaces);
    }
    d->acc2d_active = false;
    d->acc2d_in_batch = false;
    d->acc2d_pending_hw = false;
    d->acc2d_frame_depth = 0;
}

Aster2DSurface *aster_acc2d_active_target(AsterGraphics *g)
{
    if (!g || !g->domain || !g->domain->acc2d_active || !g->target_surface) return NULL;
    Aster2DSurface *s = g->target_surface;
    if ((s->flags & ASTER_2D_SURFACE_CPU_ONLY) != 0u) return NULL;
    if (s->vaddr != (void *)g->target.pixels) return NULL;
    if (s->width != g->target.width || s->height != g->target.height ||
        s->stride_bytes != g->target.stride_pixels * 4u) return NULL;
    return s;
}

Aster2DSurface *aster_acc2d_resolve_image(AsterGraphics *g, AsterImage *image)
{
    if (!g || !g->domain || !g->domain->acc2d_active || !image) return NULL;
    AsterGraphicsDomain *d = g->domain;
    if (image->hw_surface) return &image->hw_surface->surface;
    if (image->bitmap && image->bitmap->hw_surface) {
        AsterAcc2DOwnedSurface *owned = (AsterAcc2DOwnedSurface *)image->bitmap->hw_surface;
        return &owned->surface;
    }
    /* Optional zero-copy import for IOMMU-capable engines (RV1126, RK3562J, etc.). */
    const Aster2DCaps *c = &d->acc2d_caps;
    if ((c->mem_caps & ASTER_2D_MEM_IMPORT_VADDR) && d->acc2d.import_vaddr && !image->hw_import_failed) {
        if (!dims_in_range(image->width, image->height, c->min_width, c->min_height,
                           c->max_src_width, c->max_src_height)) {
            image->hw_import_failed = true;
            return NULL;
        }
        AsterAcc2DOwnedSurface *owned = aster_allocate(d->owner, sizeof(*owned));
        if (!owned) return NULL;
        memset(owned, 0, sizeof(*owned));
        Aster2DSurface surf = {0};
        size_t bytes = (size_t)image->width * (size_t)image->height * 4u;
        AsterStatus st = d->acc2d.import_vaddr(d->acc2d.context, image->pixels,
                                               image->width, image->height,
                                               image->width * 4u, bytes,
                                               ASTER_2D_FMT_ARGB8888_PREMUL, &surf);
        if (st != ASTER_OK) {
            aster_free(d->owner, owned);
            image->hw_import_failed = true;
            return NULL;
        }
        surf.flags |= ASTER_2D_SURFACE_IMPORTED_VADDR;
        surf.domain = ASTER_2D_DOMAIN_CPU_DIRTY;
        owned->owner = d->owner;
        owned->domain = d;
        owned->release_import = d->acc2d.release_import;
        owned->driver_context = d->acc2d.context;
        owned->surface = surf;
        owned->imported = true;
        owned->next = d->acc2d_owned_surfaces;
        if (d->acc2d_owned_surfaces) d->acc2d_owned_surfaces->prev = owned;
        d->acc2d_owned_surfaces = owned;
        image->hw_surface = owned;
        return &owned->surface;
    }
    return NULL;
}

bool aster_acc2d_try_fill(AsterGraphics *g,
                          Aster2DSurface *dst,
                          AsterPixelRect rect,
                          const AsterPixelRect *clip,
                          AsterColor color,
                          bool replace_src)
{
    if (!g || !g->domain || !g->domain->acc2d_active || !dst) return false;
    AsterGraphicsDomain *d = g->domain;
    const Aster2DCaps *c = &d->acc2d_caps;
    if (!d->acc2d.fill_rect) return false;
    if (!(c->dst_formats & (uint32_t)dst->format)) return false;

    bool need_blend = !replace_src && color.a < 255u;
    if (need_blend) {
        if (!(c->op_caps & ASTER_2D_CAP_SOLID_FILL_BLEND)) return false;
    } else {
        if (!(c->op_caps & ASTER_2D_CAP_SOLID_FILL)) return false;
    }
    if (clip && !(c->op_caps & ASTER_2D_CAP_CLIP_RECT)) return false;
    if (!dims_in_range(rect.width, rect.height, c->min_width, c->min_height,
                       c->max_dst_width, c->max_dst_height)) return false;
    if (!rect_aligned(c, rect)) return false;
    if (clip && !rect_aligned(c, *clip)) return false;

    uint64_t area = (uint64_t)rect.width * (uint64_t)rect.height;
    uint32_t min_area = c->min_fill_area_px;
    if (min_area && area < min_area) return false;

    if (ensure_hw(d, dst, &rect) != ASTER_OK) return false;
    if (begin_batch_if_needed(d) != ASTER_OK) return false;

    Aster2DFillOp op = {
        .dst = dst,
        .rect = rect,
        .clip = clip,
        .color = color,
        .blend = need_blend ? ASTER_2D_BLEND_SRC_OVER_PREMUL : ASTER_2D_BLEND_SRC,
    };
    AsterStatus st = d->acc2d.fill_rect(d->acc2d.context, &op);
    if (st != ASTER_OK) {
        d->acc2d_stats.cpu_fallbacks++;
        return false;
    }
    dst->domain = ASTER_2D_DOMAIN_HW_DIRTY;
    d->acc2d_pending_hw = true;
    d->acc2d_stats.hw_fills++;
    return true;
}

bool aster_acc2d_try_fill_blend(AsterGraphics *g,
                                Aster2DSurface *dst,
                                AsterPixelRect rect,
                                const AsterPixelRect *clip,
                                AsterColor color,
                                Aster2DBlendMode blend)
{
    if (blend == ASTER_2D_BLEND_SRC)
        return aster_acc2d_try_fill(g, dst, rect, clip, color, true);
    if (blend == ASTER_2D_BLEND_SRC_OVER_PREMUL || blend == ASTER_2D_BLEND_SRC_OVER_STRAIGHT)
        return aster_acc2d_try_fill(g, dst, rect, clip, color, false);
    if (!g || !g->domain || !g->domain->acc2d_active || !dst) return false;
    AsterGraphicsDomain *d = g->domain;
    const Aster2DCaps *c = &d->acc2d_caps;
    if (!d->acc2d.fill_rect || !(c->op_caps & ASTER_2D_CAP_BLEND_MODES_EXT)) return false;
    if (!(c->dst_formats & (uint32_t)dst->format)) return false;
    if (clip && !(c->op_caps & ASTER_2D_CAP_CLIP_RECT)) return false;
    if (!dims_in_range(rect.width, rect.height, c->min_width, c->min_height,
                       c->max_dst_width, c->max_dst_height)) return false;
    if (!rect_aligned(c, rect) || (clip && !rect_aligned(c, *clip))) return false;
    if (ensure_hw(d, dst, &rect) != ASTER_OK) return false;
    if (begin_batch_if_needed(d) != ASTER_OK) return false;
    Aster2DFillOp op = { .dst = dst, .rect = rect, .clip = clip, .color = color, .blend = blend };
    if (d->acc2d.fill_rect(d->acc2d.context, &op) != ASTER_OK) {
        d->acc2d_stats.cpu_fallbacks++;
        return false;
    }
    dst->domain = ASTER_2D_DOMAIN_HW_DIRTY;
    d->acc2d_pending_hw = true;
    d->acc2d_stats.hw_fills++;
    return true;
}

bool aster_acc2d_clear_staging(AsterGraphics *g, Aster2DSurface *dst, AsterPixelRect rect)
{
    if (!g || !g->domain || !g->domain->acc2d_active || !dst) return false;
    AsterGraphicsDomain *d = g->domain;
    const Aster2DCaps *c = &d->acc2d_caps;
    if (!d->acc2d.fill_rect) return false;
    if (!(c->dst_formats & (uint32_t)dst->format)) return false;
    if (!dims_in_range(rect.width, rect.height, c->min_width, c->min_height,
                       c->max_dst_width, c->max_dst_height)) return false;
    if (!rect_aligned(c, rect)) return false;
    if (ensure_hw(d, dst, &rect) != ASTER_OK) return false;
    if (begin_batch_if_needed(d) != ASTER_OK) return false;
    Aster2DFillOp op = {
        .dst = dst,
        .rect = rect,
        .clip = NULL,
        .color = { 0, 0, 0, 0 },
        .blend = ASTER_2D_BLEND_SRC,
    };
    if (d->acc2d.fill_rect(d->acc2d.context, &op) != ASTER_OK) return false;
    dst->domain = ASTER_2D_DOMAIN_HW_DIRTY;
    d->acc2d_pending_hw = true;
    d->acc2d_stats.hw_fills++;
    return true;
}

bool aster_acc2d_try_blit(AsterGraphics *g,
                          Aster2DSurface *src,
                          AsterPixelRect src_rect,
                          Aster2DSurface *dst,
                          AsterPixelRect dst_rect,
                          const AsterPixelRect *clip,
                          bool src_opaque,
                          uint8_t global_alpha,
                          AsterImageSampling sampling,
                          uint32_t transform_flags)
{
    if (!g || !g->domain || !g->domain->acc2d_active || !src || !dst) return false;
    AsterGraphicsDomain *d = g->domain;
    const Aster2DCaps *c = &d->acc2d_caps;
    if (!d->acc2d.blit) return false;
    if (!(c->src_formats & (uint32_t)src->format) || !(c->dst_formats & (uint32_t)dst->format))
        return false;

    bool has_rot = (transform_flags & (ASTER_2D_XFORM_ROT90 | ASTER_2D_XFORM_ROT180 | ASTER_2D_XFORM_ROT270)) != 0u;
    bool has_flip = (transform_flags & (ASTER_2D_XFORM_FLIP_H | ASTER_2D_XFORM_FLIP_V)) != 0u;
    bool rot90_or_270 = (transform_flags & (ASTER_2D_XFORM_ROT90 | ASTER_2D_XFORM_ROT270)) != 0u;
    if ((transform_flags & ASTER_2D_XFORM_AFFINE) != 0u) return false;
    if (has_rot && !(c->op_caps & ASTER_2D_CAP_ROTATE_90_180_270)) return false;
    if (has_flip && !(c->op_caps & ASTER_2D_CAP_MIRROR_XY)) return false;

    uint32_t eff_sw = rot90_or_270 ? src_rect.height : src_rect.width;
    uint32_t eff_sh = rot90_or_270 ? src_rect.width : src_rect.height;
    bool scaled = (eff_sw != dst_rect.width) || (eff_sh != dst_rect.height);

    if (clip && !(c->op_caps & ASTER_2D_CAP_CLIP_RECT)) return false;
    if (!dims_in_range(src_rect.width, src_rect.height, c->min_width, c->min_height,
                       c->max_src_width, c->max_src_height)) return false;
    if (!dims_in_range(dst_rect.width, dst_rect.height, c->min_width, c->min_height,
                       c->max_dst_width, c->max_dst_height)) return false;
    if (!dims_in_range(src->width, src->height, c->min_width, c->min_height,
                       c->max_src_width, c->max_src_height)) return false;
    if (!dims_in_range(dst->width, dst->height, c->min_width, c->min_height,
                       c->max_dst_width, c->max_dst_height)) return false;
    if (!rect_aligned(c, src_rect) || !rect_aligned(c, dst_rect)) return false;
    if (clip && !rect_aligned(c, *clip)) return false;

    if (scaled) {
        if (has_flip && !(c->op_caps & ASTER_2D_CAP_SCALE_WITH_MIRROR)) return false;
        if (sampling == ASTER_IMAGE_NEAREST) {
            if (!(c->op_caps & ASTER_2D_CAP_SCALE_NEAREST)) return false;
        } else {
            if (!(c->op_caps & ASTER_2D_CAP_SCALE_BILINEAR)) return false;
        }
        uint64_t sx_q16 = ((uint64_t)dst_rect.width << 16) / eff_sw;
        uint64_t sy_q16 = ((uint64_t)dst_rect.height << 16) / eff_sh;
        if (c->min_scale_q16 && (sx_q16 < c->min_scale_q16 || sy_q16 < c->min_scale_q16)) return false;
        if (c->max_scale_q16 && (sx_q16 > c->max_scale_q16 || sy_q16 > c->max_scale_q16)) return false;
    }

    Aster2DBlendMode blend = ASTER_2D_BLEND_SRC;
    bool need_blend = !src_opaque || global_alpha < 255u;
    if (!need_blend) {
        if (!(c->op_caps & ASTER_2D_CAP_COPY_BLIT)) return false;
        blend = ASTER_2D_BLEND_SRC;
    } else if (src_opaque && global_alpha < 255u) {
        /* Opaque source + plane opacity: straight and premul formulas are identical (src*ga + dst*(1-ga)). */
        if (!(c->op_caps & ASTER_2D_CAP_GLOBAL_ALPHA)) return false;
        if (c->op_caps & ASTER_2D_CAP_BLEND_STRAIGHT_SRCOVER)
            blend = ASTER_2D_BLEND_SRC_OVER_STRAIGHT;
        else if (c->op_caps & ASTER_2D_CAP_BLEND_PREMUL_SRCOVER)
            blend = ASTER_2D_BLEND_SRC_OVER_PREMUL;
        else
            return false;
    } else if (!src_opaque && global_alpha == 255u) {
        /* Aster native images are premultiplied; NEVER route to straight-only engines (e.g. STM32H7 DMA2D). */
        if (!(c->op_caps & ASTER_2D_CAP_BLEND_PREMUL_SRCOVER)) return false;
        blend = ASTER_2D_BLEND_SRC_OVER_PREMUL;
    } else {
        /* Translucent premul source + global_alpha < 255 requires true multi-alpha scaling src.rgb*ga. */
        if (!(c->op_caps & ASTER_2D_CAP_MULTI_ALPHA) ||
            !(c->op_caps & ASTER_2D_CAP_BLEND_PREMUL_SRCOVER))
            return false;
        blend = ASTER_2D_BLEND_SRC_OVER_PREMUL;
    }

    if (scaled && need_blend && !(c->op_caps & ASTER_2D_CAP_SCALE_WITH_BLEND))
        return false;
    if ((has_rot || has_flip) && need_blend && !(c->op_caps & ASTER_2D_CAP_ROTATE_WITH_BLEND))
        return false;

    uint64_t area = (uint64_t)dst_rect.width * (uint64_t)dst_rect.height;
    /* Never break an active HW batch or force a CPU<->HW cache bounce on an already
     * HW-dirty target just because a HW-backed image is small (e.g. scaled-down shadow). */
    bool in_hw_flow = d->acc2d_in_batch || dst->domain == ASTER_2D_DOMAIN_HW_DIRTY;
    if (!in_hw_flow) {
        uint32_t min_area = need_blend ? c->min_blend_area_px : c->min_blit_area_px;
        /* Software bilinear scaling / rotation is ~6x slower than 1:1 blit: lower threshold aggressively. */
        if (scaled || has_rot || has_flip) {
            uint32_t xform_min = min_area / 4u;
            if (xform_min > 2048u) xform_min = 2048u;
            min_area = xform_min;
        }
        if (min_area && area < min_area) return false;
    }

    if (ensure_hw(d, src, &src_rect) != ASTER_OK) return false;
    if (ensure_hw(d, dst, &dst_rect) != ASTER_OK) return false;
    if (begin_batch_if_needed(d) != ASTER_OK) return false;

    Aster2DBlitOp op = {
        .src = src,
        .src_rect = src_rect,
        .dst = dst,
        .dst_rect = dst_rect,
        .clip = clip,
        .blend = blend,
        .global_alpha = global_alpha,
        .sampling = sampling,
        .transform_flags = transform_flags,
        .affine = ASTER_TRANSFORM_IDENTITY,
    };
    AsterStatus st = d->acc2d.blit(d->acc2d.context, &op);
    if (st != ASTER_OK) {
        d->acc2d_stats.cpu_fallbacks++;
        return false;
    }
    dst->domain = ASTER_2D_DOMAIN_HW_DIRTY;
    d->acc2d_pending_hw = true;
    d->acc2d_stats.hw_blits++;
    if (scaled) d->acc2d_stats.hw_scaled_blits++;
    return true;
}

bool aster_acc2d_try_blit_blend(AsterGraphics *g,
                                Aster2DSurface *src,
                                AsterPixelRect src_rect,
                                Aster2DSurface *dst,
                                AsterPixelRect dst_rect,
                                const AsterPixelRect *clip,
                                bool src_opaque,
                                uint8_t global_alpha,
                                AsterImageSampling sampling,
                                uint32_t transform_flags,
                                Aster2DBlendMode blend)
{
    if (blend == ASTER_2D_BLEND_SRC || blend == ASTER_2D_BLEND_SRC_OVER_PREMUL ||
        blend == ASTER_2D_BLEND_SRC_OVER_STRAIGHT) {
        return aster_acc2d_try_blit(g, src, src_rect, dst, dst_rect, clip,
                                    blend == ASTER_2D_BLEND_SRC ? true : src_opaque,
                                    global_alpha, sampling, transform_flags);
    }
    if (!g || !g->domain || !g->domain->acc2d_active || !src || !dst) return false;
    AsterGraphicsDomain *d = g->domain;
    const Aster2DCaps *c = &d->acc2d_caps;
    if (!d->acc2d.blit || !(c->op_caps & ASTER_2D_CAP_BLEND_MODES_EXT)) return false;
    if (!(c->src_formats & (uint32_t)src->format) || !(c->dst_formats & (uint32_t)dst->format))
        return false;
    if (clip && !(c->op_caps & ASTER_2D_CAP_CLIP_RECT)) return false;
    if (!dims_in_range(src_rect.width, src_rect.height, c->min_width, c->min_height,
                       c->max_src_width, c->max_src_height)) return false;
    if (!dims_in_range(dst_rect.width, dst_rect.height, c->min_width, c->min_height,
                       c->max_dst_width, c->max_dst_height)) return false;
    if (!rect_aligned(c, src_rect) || !rect_aligned(c, dst_rect)) return false;
    if (clip && !rect_aligned(c, *clip)) return false;
    if (ensure_hw(d, src, &src_rect) != ASTER_OK) return false;
    if (ensure_hw(d, dst, &dst_rect) != ASTER_OK) return false;
    if (begin_batch_if_needed(d) != ASTER_OK) return false;
    Aster2DBlitOp op = {
        .src = src, .src_rect = src_rect,
        .dst = dst, .dst_rect = dst_rect,
        .clip = clip, .blend = blend,
        .global_alpha = global_alpha, .sampling = sampling,
        .transform_flags = transform_flags, .affine = ASTER_TRANSFORM_IDENTITY,
    };
    if (d->acc2d.blit(d->acc2d.context, &op) != ASTER_OK) {
        d->acc2d_stats.cpu_fallbacks++;
        return false;
    }
    dst->domain = ASTER_2D_DOMAIN_HW_DIRTY;
    d->acc2d_pending_hw = true;
    d->acc2d_stats.hw_blits++;
    return true;
}

bool aster_acc2d_try_blur(AsterGraphics *g,
                          Aster2DSurface *src,
                          AsterPixelRect src_rect,
                          Aster2DSurface *dst,
                          AsterPixelRect dst_rect,
                          float radius_x,
                          float radius_y)
{
    if (!g || !g->domain || !g->domain->acc2d_active || !src || !dst) return false;
    AsterGraphicsDomain *d = g->domain;
    const Aster2DCaps *c = &d->acc2d_caps;
    if (!d->acc2d.blur || !(c->op_caps & ASTER_2D_CAP_GAUSSIAN_BLUR)) return false;
    if (!(c->src_formats & (uint32_t)src->format) || !(c->dst_formats & (uint32_t)dst->format))
        return false;
    if (!src_rect.width || !src_rect.height || !dst_rect.width || !dst_rect.height)
        return false;
    if (!dims_in_range(src_rect.width, src_rect.height, c->min_width, c->min_height,
                       c->max_src_width, c->max_src_height)) return false;
    if (!dims_in_range(dst_rect.width, dst_rect.height, c->min_width, c->min_height,
                       c->max_dst_width, c->max_dst_height)) return false;
    if (!rect_aligned(c, src_rect) || !rect_aligned(c, dst_rect)) return false;
    if (ensure_hw(d, src, &src_rect) != ASTER_OK) return false;
    if (ensure_hw(d, dst, &dst_rect) != ASTER_OK) return false;
    if (begin_batch_if_needed(d) != ASTER_OK) return false;
    Aster2DBlurOp op = {
        .src = src, .src_rect = src_rect,
        .dst = dst, .dst_rect = dst_rect,
        .radius_x = radius_x, .radius_y = radius_y,
    };
    if (d->acc2d.blur(d->acc2d.context, &op) != ASTER_OK) {
        d->acc2d_stats.cpu_fallbacks++;
        return false;
    }
    dst->domain = ASTER_2D_DOMAIN_HW_DIRTY;
    d->acc2d_pending_hw = true;
    d->acc2d_stats.hw_blurs++;
    return true;
}

bool aster_acc2d_try_mask_fill(AsterGraphics *g,
                               Aster2DSurface *mask,
                               AsterPixelRect mask_rect,
                               Aster2DSurface *dst,
                               AsterPixelRect dst_rect,
                               const AsterPixelRect *clip,
                               AsterColor color,
                               Aster2DBlendMode blend)
{
    if (!g || !g->domain || !g->domain->acc2d_active || !mask || !dst) return false;
    AsterGraphicsDomain *d = g->domain;
    const Aster2DCaps *c = &d->acc2d_caps;
    if (!d->acc2d.mask_fill || !(c->op_caps & ASTER_2D_CAP_MASK_A8_FILL)) return false;
    if (mask->format != ASTER_2D_FMT_A8) return false;
    if (!(c->src_formats & ASTER_2D_FMT_A8) || !(c->dst_formats & (uint32_t)dst->format))
        return false;
    if (clip && !(c->op_caps & ASTER_2D_CAP_CLIP_RECT)) return false;
    if (!dims_in_range(mask_rect.width, mask_rect.height, c->min_width, c->min_height,
                       c->max_src_width, c->max_src_height)) return false;
    if (!dims_in_range(dst_rect.width, dst_rect.height, c->min_width, c->min_height,
                       c->max_dst_width, c->max_dst_height)) return false;
    if (!rect_aligned(c, mask_rect) || !rect_aligned(c, dst_rect)) return false;
    if (clip && !rect_aligned(c, *clip)) return false;
    if (blend != ASTER_2D_BLEND_SRC_OVER_PREMUL && blend != ASTER_2D_BLEND_SRC &&
        !(c->op_caps & ASTER_2D_CAP_BLEND_MODES_EXT))
        return false;

    if (ensure_hw(d, mask, &mask_rect) != ASTER_OK) return false;
    if (ensure_hw(d, dst, &dst_rect) != ASTER_OK) return false;
    if (begin_batch_if_needed(d) != ASTER_OK) return false;

    Aster2DMaskFillOp op = {
        .mask = mask,
        .mask_rect = mask_rect,
        .dst = dst,
        .dst_rect = dst_rect,
        .clip = clip,
        .color = color,
        .blend = blend,
    };
    if (d->acc2d.mask_fill(d->acc2d.context, &op) != ASTER_OK) {
        d->acc2d_stats.cpu_fallbacks++;
        return false;
    }
    dst->domain = ASTER_2D_DOMAIN_HW_DIRTY;
    d->acc2d_pending_hw = true;
    d->acc2d_stats.hw_mask_fills++;
    return true;
}

bool aster_acc2d_try_mask_blit(AsterGraphics *g,
                               Aster2DSurface *src,
                               AsterPixelRect src_rect,
                               Aster2DSurface *mask,
                               AsterPixelRect mask_rect,
                               Aster2DSurface *dst,
                               AsterPixelRect dst_rect,
                               const AsterPixelRect *clip,
                               Aster2DBlendMode blend,
                               uint8_t global_alpha,
                               AsterImageSampling sampling)
{
    if (!g || !g->domain || !g->domain->acc2d_active || !src || !mask || !dst) return false;
    AsterGraphicsDomain *d = g->domain;
    const Aster2DCaps *c = &d->acc2d_caps;
    if (!d->acc2d.mask_blit || !(c->op_caps & ASTER_2D_CAP_MASK_BLIT)) return false;
    if (mask->format != ASTER_2D_FMT_A8) return false;
    if (!(c->src_formats & (uint32_t)src->format) || !(c->dst_formats & (uint32_t)dst->format))
        return false;
    if (clip && !(c->op_caps & ASTER_2D_CAP_CLIP_RECT)) return false;
    if (ensure_hw(d, src, &src_rect) != ASTER_OK) return false;
    if (ensure_hw(d, mask, &mask_rect) != ASTER_OK) return false;
    if (ensure_hw(d, dst, &dst_rect) != ASTER_OK) return false;
    if (begin_batch_if_needed(d) != ASTER_OK) return false;
    Aster2DMaskBlitOp op = {
        .src = src, .src_rect = src_rect,
        .mask = mask, .mask_rect = mask_rect,
        .dst = dst, .dst_rect = dst_rect,
        .clip = clip, .blend = blend,
        .global_alpha = global_alpha, .sampling = sampling,
    };
    if (d->acc2d.mask_blit(d->acc2d.context, &op) != ASTER_OK) {
        d->acc2d_stats.cpu_fallbacks++;
        return false;
    }
    dst->domain = ASTER_2D_DOMAIN_HW_DIRTY;
    d->acc2d_pending_hw = true;
    d->acc2d_stats.hw_mask_blits++;
    return true;
}

bool aster_acc2d_try_color_matrix(AsterGraphics *g,
                                  Aster2DSurface *src,
                                  AsterPixelRect src_rect,
                                  Aster2DSurface *dst,
                                  AsterPixelRect dst_rect,
                                  const float matrix[20])
{
    if (!g || !g->domain || !g->domain->acc2d_active || !src || !dst || !matrix) return false;
    AsterGraphicsDomain *d = g->domain;
    const Aster2DCaps *c = &d->acc2d_caps;
    if (!d->acc2d.color_matrix || !(c->op_caps & ASTER_2D_CAP_COLOR_MATRIX)) return false;
    if (!(c->src_formats & (uint32_t)src->format) || !(c->dst_formats & (uint32_t)dst->format))
        return false;
    if (ensure_hw(d, src, &src_rect) != ASTER_OK) return false;
    if (ensure_hw(d, dst, &dst_rect) != ASTER_OK) return false;
    if (begin_batch_if_needed(d) != ASTER_OK) return false;
    Aster2DColorMatrixOp op = {
        .src = src, .src_rect = src_rect,
        .dst = dst, .dst_rect = dst_rect,
    };
    memcpy(op.matrix, matrix, sizeof(op.matrix));
    if (d->acc2d.color_matrix(d->acc2d.context, &op) != ASTER_OK) {
        d->acc2d_stats.cpu_fallbacks++;
        return false;
    }
    dst->domain = ASTER_2D_DOMAIN_HW_DIRTY;
    d->acc2d_pending_hw = true;
    d->acc2d_stats.hw_color_matrices++;
    return true;
}

bool aster_acc2d_try_persp_blit(AsterGraphics *g,
                                Aster2DSurface *src,
                                AsterPixelRect src_rect,
                                Aster2DSurface *dst,
                                const float dst_xy[8],
                                const float dst_w[4],
                                const AsterPixelRect *clip,
                                Aster2DBlendMode blend,
                                uint8_t global_alpha,
                                AsterImageSampling sampling)
{
    if (!g || !g->domain || !g->domain->acc2d_active || !src || !dst || !dst_xy || !dst_w)
        return false;
    AsterGraphicsDomain *d = g->domain;
    const Aster2DCaps *c = &d->acc2d_caps;
    if (!d->acc2d.persp_blit || !(c->op_caps & ASTER_2D_CAP_PERSPECTIVE)) return false;
    if (!(c->src_formats & (uint32_t)src->format) || !(c->dst_formats & (uint32_t)dst->format))
        return false;
    if (clip && !(c->op_caps & ASTER_2D_CAP_CLIP_RECT)) return false;
    if (ensure_hw(d, src, &src_rect) != ASTER_OK) return false;
    if (ensure_hw(d, dst, NULL) != ASTER_OK) return false;
    if (begin_batch_if_needed(d) != ASTER_OK) return false;
    Aster2DPerspBlitOp op = {
        .src = src, .src_rect = src_rect,
        .dst = dst, .clip = clip, .blend = blend,
        .global_alpha = global_alpha, .sampling = sampling,
    };
    memcpy(op.dst_xy, dst_xy, sizeof(op.dst_xy));
    memcpy(op.dst_w, dst_w, sizeof(op.dst_w));
    if (d->acc2d.persp_blit(d->acc2d.context, &op) != ASTER_OK) {
        d->acc2d_stats.cpu_fallbacks++;
        return false;
    }
    dst->domain = ASTER_2D_DOMAIN_HW_DIRTY;
    d->acc2d_pending_hw = true;
    d->acc2d_stats.hw_persp_blits++;
    return true;
}

bool aster_acc2d_alloc_a8_surface(AsterGraphics *g,
                                  uint32_t width,
                                  uint32_t height,
                                  AsterAcc2DOwnedSurface **out_owned)
{
    if (!out_owned) return false;
    *out_owned = NULL;
    if (!g || !g->domain || !g->domain->acc2d_active || !width || !height) return false;
    AsterGraphicsDomain *d = g->domain;
    if (!(d->acc2d_caps.mem_caps & ASTER_2D_MEM_ALLOC_SURFACE) ||
        !(d->acc2d_caps.src_formats & ASTER_2D_FMT_A8) ||
        !d->acc2d.alloc_surface || !d->acc2d.free_surface)
        return false;
    AsterAcc2DOwnedSurface *owned = aster_allocate(d->owner, sizeof(*owned));
    if (!owned) return false;
    memset(owned, 0, sizeof(*owned));
    AsterStatus st = d->acc2d.alloc_surface(d->acc2d.context, width, height,
                                            ASTER_2D_FMT_A8, ASTER_2D_USAGE_MASK,
                                            &owned->surface);
    if (st != ASTER_OK || !owned->surface.vaddr) {
        aster_free(d->owner, owned);
        return false;
    }
    owned->owner = d->owner;
    owned->domain = d;
    owned->free_surface = d->acc2d.free_surface;
    owned->driver_context = d->acc2d.context;
    owned->surface.domain = ASTER_2D_DOMAIN_CPU_DIRTY;
    owned->next = d->acc2d_owned_surfaces;
    if (d->acc2d_owned_surfaces) d->acc2d_owned_surfaces->prev = owned;
    d->acc2d_owned_surfaces = owned;
    d->acc2d_stats.hw_surface_allocs++;
    d->acc2d_stats.hw_surface_live_bytes += owned->surface.size_bytes;
    if (d->acc2d_stats.hw_surface_live_bytes > d->acc2d_stats.hw_surface_peak_bytes)
        d->acc2d_stats.hw_surface_peak_bytes = d->acc2d_stats.hw_surface_live_bytes;
    *out_owned = owned;
    return true;
}

Aster2DSurface *aster_acc2d_acquire_a8_staging(AsterGraphics *g, uint32_t width, uint32_t height)
{
    if (!g || !g->domain || !g->domain->acc2d_active || !width || !height) return NULL;
    AsterGraphicsDomain *d = g->domain;
    const Aster2DCaps *c = &d->acc2d_caps;
    if (!(c->mem_caps & ASTER_2D_MEM_ALLOC_SURFACE) || !(c->src_formats & ASTER_2D_FMT_A8))
        return NULL;
    if (!dims_in_range(width, height, c->min_width, c->min_height, c->max_src_width, c->max_src_height))
        return NULL;
    if (d->acc2d_a8_pool &&
        d->acc2d_a8_pool->surface.width >= width &&
        d->acc2d_a8_pool->surface.height >= height) {
        if (d->acc2d_in_batch || d->acc2d_pending_hw)
            (void)aster_acc2d_finish_batch(d);
        d->acc2d_a8_pool->surface.domain = ASTER_2D_DOMAIN_CPU_DIRTY;
        return &d->acc2d_a8_pool->surface;
    }
    uint32_t aw = round_up_group_dim(width, c->max_src_width);
    uint32_t ah = round_up_group_dim(height, c->max_src_height);
    if (d->acc2d_a8_pool) {
        if (d->acc2d_a8_pool->surface.width > aw) aw = d->acc2d_a8_pool->surface.width;
        if (d->acc2d_a8_pool->surface.height > ah) ah = d->acc2d_a8_pool->surface.height;
        aster_acc2d_free_owned_surface(d->acc2d_a8_pool);
        d->acc2d_a8_pool = NULL;
    }
    AsterAcc2DOwnedSurface *owned = NULL;
    if (!aster_acc2d_alloc_a8_surface(g, aw, ah, &owned) &&
        !aster_acc2d_alloc_a8_surface(g, width, height, &owned))
        return NULL;
    d->acc2d_a8_pool = owned;
    return &owned->surface;
}

AsterStatus aster_graphics_set_accelerator(AsterGraphics *g, const Aster2DAccelerator *acc)
{
    if (!g || !g->domain) return ASTER_INVALID;
    if (g->owner->closed) return ASTER_CLOSED;
    AsterGraphicsDomain *d = g->domain;
    if (!acc) {
        aster_acc2d_detach_domain(d);
        return ASTER_OK;
    }
    size_t min_acc_size = offsetof(Aster2DAccelerator, mask_blit);
    if (acc->abi_version != ASTER_ACC2D_ABI_VERSION ||
        acc->struct_size < min_acc_size || acc->struct_size > sizeof(*acc) || !acc->query_caps)
        return ASTER_INVALID;

    Aster2DCaps caps = {0};
    caps.abi_version = ASTER_ACC2D_ABI_VERSION;
    caps.struct_size = sizeof(caps);
    AsterStatus st = acc->query_caps(acc->context, &caps);
    if (st != ASTER_OK) return st;
    if (caps.abi_version != ASTER_ACC2D_ABI_VERSION || caps.struct_size != sizeof(caps))
        return ASTER_INVALID;

    if (d->acc2d_active) aster_acc2d_detach_domain(d);
    memset(&d->acc2d, 0, sizeof(d->acc2d));
    memcpy(&d->acc2d, acc, acc->struct_size);
    d->acc2d_caps = caps;
    d->acc2d_active = true;
    d->acc2d_in_batch = false;
    d->acc2d_pending_hw = false;
    d->acc2d_stats = (Aster2DStats){0};

    if ((caps.mem_caps & ASTER_2D_MEM_ALLOC_SURFACE) && acc->alloc_surface && acc->free_surface) {
        d->owner->acc2d_state = d;
        d->owner->acc2d_alloc_bitmap = acc2d_alloc_bitmap_cb;
    }
    if ((caps.op_caps & (ASTER_2D_CAP_DECODE_JPEG | ASTER_2D_CAP_DECODE_PNG)) &&
        d->acc2d.decode_image && d->acc2d.free_surface) {
        d->owner->acc2d_state = d;
        d->owner->acc2d_decode_image = acc2d_decode_image_cb;
    }
    return ASTER_OK;
}

AsterStatus aster_graphics_target_surface(AsterGraphics *g, Aster2DSurface *surface)
{
    if (!g) return ASTER_INVALID;
    if (!surface) {
        g->target_surface = NULL;
        return ASTER_OK;
    }
    if (!surface->vaddr || !surface->width || !surface->height ||
        (surface->stride_bytes % 4u) != 0u || surface->stride_bytes < surface->width * 4u)
        return ASTER_INVALID;
    AsterDrawTarget dt = {
        .pixels = (uint32_t *)surface->vaddr,
        .width = surface->width,
        .height = surface->height,
        .stride_pixels = surface->stride_bytes / 4u,
    };
    AsterStatus st = aster_graphics_target(g, dt);
    if (st != ASTER_OK) return st;
    g->target_surface = surface;
    return ASTER_OK;
}

AsterStatus aster_graphics_sync_target_cpu(AsterGraphics *g)
{
    if (!g) return ASTER_INVALID;
    Aster2DSurface *t = aster_acc2d_active_target(g);
    if (!t) return ASTER_OK;
    return aster_acc2d_ensure_cpu(g, t, NULL);
}

AsterStatus aster_graphics_present(AsterGraphics *g,
                                   const AsterPixelRect *dirty_rects,
                                   size_t dirty_count,
                                   bool wait_vsync)
{
    if (!g || !g->domain) return ASTER_INVALID;
    AsterGraphicsDomain *d = g->domain;
    if (!d->acc2d_active || !d->acc2d.present || !(d->acc2d_caps.op_caps & ASTER_2D_CAP_PRESENT))
        return ASTER_UNSUPPORTED;
    Aster2DSurface *t = aster_acc2d_active_target(g);
    if (!t) return ASTER_UNSUPPORTED;
    AsterStatus st = ensure_hw(d, t, NULL);
    if (st != ASTER_OK) return st;
    if (d->acc2d_in_batch) {
        st = aster_acc2d_submit_batch(d);
        if (st != ASTER_OK) return st;
    }
    Aster2DPresentOp op = {
        .src = t,
        .dirty_rects = (dirty_rects && dirty_count) ? dirty_rects : NULL,
        .dirty_count = (dirty_rects && dirty_count) ? dirty_count : 0u,
        .wait_vsync = wait_vsync,
    };
    st = d->acc2d.present(d->acc2d.context, &op);
    if (st == ASTER_OK && wait_vsync) d->acc2d_pending_hw = false;
    return st;
}

AsterStatus aster_graphics_set_cursor(AsterGraphics *g, const Aster2DCursorOp *op)
{
    if (!g || !g->domain || !op) return ASTER_INVALID;
    AsterGraphicsDomain *d = g->domain;
    if (!d->acc2d_active || !d->acc2d.set_cursor || !(d->acc2d_caps.op_caps & ASTER_2D_CAP_HW_CURSOR))
        return ASTER_UNSUPPORTED;
    return d->acc2d.set_cursor(d->acc2d.context, op);
}

Aster2DStats aster_graphics_acc2d_stats(const AsterGraphics *g)
{
    if (!g || !g->domain) return (Aster2DStats){0};
    return g->domain->acc2d_stats;
}
