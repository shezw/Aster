/* Aster | A S T E R | Remote Inspector Memory & VRAM Budget domain | 2026-12-12
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "inspector_internal.h"
#include <string.h>

void ins_write_memory_budget(AsterInspector *ins, InsJsonWriter *w)
{
    AsterView *v = ins->view;
    Aster *a = v ? v->owner : NULL;
    AsterMemoryStats ms = a ? aster_memory_stats(a) : (AsterMemoryStats){0};
    Aster2DStats a2 = v ? aster_view_acc2d_stats(v) : (Aster2DStats){0};
    AsterCompositorStats cs = v ? aster_view_compositor_stats(v) : (AsterCompositorStats){0};

    bool unlimited = (ms.limit_bytes == SIZE_MAX);
    size_t used_total = ms.live_bytes + ms.reserved_bytes;
    size_t headroom = unlimited ? 0u : (ms.limit_bytes > used_total ? ms.limit_bytes - used_total : 0u);
    double util_pct = (unlimited || !ms.limit_bytes) ? 0.0 : ((double)used_total * 100.0 / (double)ms.limit_bytes);

    ins_jw_obj_begin(w);

    /* 1. Instance Heap Budget (8 MiB / 16 MiB / unlimited) */
    ins_jw_key(w, "heap");
    ins_jw_obj_begin(w);
    ins_jw_key(w, "unlimited"); ins_jw_bool(w, unlimited);
    ins_jw_key(w, "limitBytes"); ins_jw_u64(w, unlimited ? 0u : ms.limit_bytes);
    ins_jw_key(w, "reservedBytes"); ins_jw_u64(w, ms.reserved_bytes);
    ins_jw_key(w, "liveBytes"); ins_jw_u64(w, ms.live_bytes);
    ins_jw_key(w, "peakBytes"); ins_jw_u64(w, ms.peak_bytes);
    ins_jw_key(w, "headroomBytes"); ins_jw_u64(w, headroom);
    ins_jw_key(w, "utilizationPct"); ins_jw_f64(w, util_pct);
    ins_jw_key(w, "liveBlocks"); ins_jw_u64(w, ms.live_blocks);
    ins_jw_key(w, "allocationCalls"); ins_jw_u64(w, ms.allocation_calls);
    ins_jw_key(w, "allocationFailures"); ins_jw_u64(w, ms.allocation_failures);
    ins_jw_obj_end(w);

    /* 2. Hardware 2D / VRAM Surfaces (Acc2D) */
    AsterGraphicsDomain *dom = (v && v->graphics) ? v->graphics->domain : NULL;
    size_t vram_target = 0, vram_display = 0, vram_image = 0, vram_layer = 0, vram_mask = 0, vram_staging = 0;
    uint32_t vram_surf_count = 0;
    if (dom) {
        for (const AsterAcc2DOwnedSurface *s = dom->acc2d_owned_surfaces; s; s = s->next) {
            ++vram_surf_count;
            uint32_t u = s->surface.usage;
            size_t b = s->surface.size_bytes;
            if (u & ASTER_2D_USAGE_DISPLAY_TARGET) vram_display += b;
            else if (u & ASTER_2D_USAGE_TARGET) vram_target += b;
            else if (u & ASTER_2D_USAGE_LAYER_CACHE) vram_layer += b;
            else if (u & ASTER_2D_USAGE_IMAGE) vram_image += b;
            else if (u & ASTER_2D_USAGE_MASK) vram_mask += b;
            else vram_staging += b;
        }
    }
    ins_jw_key(w, "vram");
    ins_jw_obj_begin(w);
    ins_jw_key(w, "acc2dActive"); ins_jw_bool(w, dom != NULL && dom->acc2d_active);
    ins_jw_key(w, "driverName"); ins_jw_str(w, (dom && dom->acc2d_active && dom->acc2d_caps.driver_name) ? dom->acc2d_caps.driver_name : NULL);
    ins_jw_key(w, "liveBytes"); ins_jw_u64(w, a2.hw_surface_live_bytes);
    ins_jw_key(w, "peakBytes"); ins_jw_u64(w, a2.hw_surface_peak_bytes);
    ins_jw_key(w, "surfaceCount"); ins_jw_u64(w, vram_surf_count);
    ins_jw_key(w, "totalAllocs"); ins_jw_u64(w, a2.hw_surface_allocs);
    ins_jw_key(w, "byUsage");
    ins_jw_obj_begin(w);
    ins_jw_key(w, "target"); ins_jw_u64(w, vram_target);
    ins_jw_key(w, "displayTarget"); ins_jw_u64(w, vram_display);
    ins_jw_key(w, "image"); ins_jw_u64(w, vram_image);
    ins_jw_key(w, "layerCache"); ins_jw_u64(w, vram_layer);
    ins_jw_key(w, "mask"); ins_jw_u64(w, vram_mask);
    ins_jw_key(w, "staging"); ins_jw_u64(w, vram_staging);
    ins_jw_obj_end(w);
    ins_jw_key(w, "ops");
    ins_jw_obj_begin(w);
    ins_jw_key(w, "hwFills"); ins_jw_u64(w, a2.hw_fills);
    ins_jw_key(w, "hwBlits"); ins_jw_u64(w, a2.hw_blits);
    ins_jw_key(w, "hwScaledBlits"); ins_jw_u64(w, a2.hw_scaled_blits);
    ins_jw_key(w, "hwBlurs"); ins_jw_u64(w, a2.hw_blurs);
    ins_jw_key(w, "hwMaskFills"); ins_jw_u64(w, a2.hw_mask_fills);
    ins_jw_key(w, "cpuFallbacks"); ins_jw_u64(w, a2.cpu_fallbacks);
    ins_jw_key(w, "syncForHw"); ins_jw_u64(w, a2.sync_for_hw_calls);
    ins_jw_key(w, "syncForCpu"); ins_jw_u64(w, a2.sync_for_cpu_calls);
    ins_jw_obj_end(w);
    ins_jw_obj_end(w);

    /* 3. Compositor & Cache Sub-Budgets */
    ins_jw_key(w, "compositor");
    ins_jw_obj_begin(w);
    if (v) {
        const ViewCompositor *c = &v->compositor;
        ins_jw_key(w, "effectiveLimitBytes"); ins_jw_u64(w, c->limit);
        ins_jw_key(w, "resourceLimitBytes"); ins_jw_u64(w, c->resource_limit);
        ins_jw_key(w, "layerCompBudgetBytes"); ins_jw_u64(w, view_layer_comp_budget(c));
        ins_jw_key(w, "layerCompBytes"); ins_jw_u64(w, view_layer_comp_bytes(c));
        ins_jw_key(w, "asterCacheBytes"); ins_jw_u64(w, c->aster_bytes);
        ins_jw_key(w, "tilesBytes"); ins_jw_u64(w, c->tiles_bytes);
        ins_jw_key(w, "groupBytes"); ins_jw_u64(w, c->group_bytes);
        ins_jw_key(w, "paintBytes"); ins_jw_u64(w, c->paint_bytes);
        ins_jw_key(w, "motionLayerBytes"); ins_jw_u64(w, c->layer_bytes);
        ins_jw_key(w, "idleImageBytes"); ins_jw_u64(w, v->document ? v->document->idle_image_bytes : 0u);
        ins_jw_key(w, "liveBytes"); ins_jw_u64(w, cs.live_bytes);
        ins_jw_key(w, "peakBytes"); ins_jw_u64(w, cs.peak_bytes);
        ins_jw_key(w, "evictions"); ins_jw_u64(w, cs.evictions);
    }
    ins_jw_obj_end(w);

    /* 4. QuickJS Script Heap */
    ins_jw_key(w, "script");
    if (ins->script) {
        AsterHotpathStats hs;
        aster_script_hotpath_snapshot(ins->script, &hs);
        ins_jw_obj_begin(w);
        ins_jw_key(w, "qjsMallocSize"); ins_jw_u64(w, hs.qjs_malloc_size);
        ins_jw_key(w, "qjsMallocCount"); ins_jw_u64(w, hs.qjs_malloc_count);
        ins_jw_key(w, "qjsObjCount"); ins_jw_u64(w, hs.qjs_obj_count);
        ins_jw_key(w, "qjsObjSize"); ins_jw_u64(w, hs.qjs_obj_size);
        ins_jw_key(w, "qjsStrCount"); ins_jw_u64(w, hs.qjs_str_count);
        ins_jw_key(w, "qjsStrSize"); ins_jw_u64(w, hs.qjs_str_size);
        ins_jw_key(w, "qjsAtomCount"); ins_jw_u64(w, hs.qjs_atom_count);
        ins_jw_key(w, "wrappersLive"); ins_jw_u64(w, hs.wrappers_live);
        ins_jw_obj_end(w);
    } else {
        ins_jw_null(w);
    }

    /* 5. External & Inspector Overhead (transparently separated from 8 MiB instance heap) */
    size_t ext_target_bytes = 0;
    if (ins->target && ins->target->pixels) {
        ext_target_bytes = (size_t)ins->target->stride_pixels * (size_t)ins->target->height * 4u;
    } else if (v) {
        ext_target_bytes = (size_t)v->pixel_width * (size_t)v->pixel_height * 4u;
    }
    ins_jw_key(w, "external");
    ins_jw_obj_begin(w);
    ins_jw_key(w, "displayTargetBytes"); ins_jw_u64(w, ext_target_bytes);
    ins_jw_key(w, "inspectorOverheadBytes"); ins_jw_u64(w, aster_inspector_overhead_bytes(ins));
    ins_jw_obj_end(w);

    /* 6. Object / Tree Cardinality */
    ins_jw_key(w, "counts");
    ins_jw_obj_begin(w);
    ins_jw_key(w, "domNodes"); ins_jw_u64(w, (v && v->document) ? aster_document_node_count(v->document) : 0u);
    ins_jw_key(w, "viewNodes"); ins_jw_u64(w, v ? v->count : 0u);
    ins_jw_key(w, "paintItems"); ins_jw_u64(w, v ? v->paint_count : 0u);
    ins_jw_key(w, "fragments"); ins_jw_u64(w, v ? v->fragment_count : 0u);
    ins_jw_obj_end(w);

    ins_jw_obj_end(w);
}

bool ins_handle_memory(AsterInspector *ins, const char *method, const InsJsonVal *params,
                       InsJsonWriter *w, int *err_code, const char **err_msg)
{
    (void)params;
    (void)err_code;
    (void)err_msg;
    if (strcmp(method, "Memory.getBudget") == 0) {
        ins_write_memory_budget(ins, w);
        return true;
    }
    if (strcmp(method, "Memory.trim") == 0) {
        AsterView *v = ins->view;
        size_t before = aster_memory_stats(v->owner).live_bytes;
        if (ins->script) aster_script_collect(ins->script);
        if (v->document) aster_document_collect(v->document);
        view_compositor_trim(v);
        if (v->graphics && v->graphics->domain) aster_acc2d_trim_pools(v->graphics->domain);
        size_t after = aster_memory_stats(v->owner).live_bytes;
        ins_jw_obj_begin(w);
        ins_jw_key(w, "beforeLiveBytes"); ins_jw_u64(w, before);
        ins_jw_key(w, "afterLiveBytes"); ins_jw_u64(w, after);
        ins_jw_key(w, "reclaimedBytes"); ins_jw_u64(w, before > after ? before - after : 0u);
        ins_jw_obj_end(w);
        return true;
    }
    return false;
}
