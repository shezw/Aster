/* Aster | A S T E R | Remote Inspector Profiler (ASTER_ACC2D_PROF) domain | 2026-12-12
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "inspector_internal.h"
#include <stdlib.h>
#include <string.h>

static double ns_to_ms(uint64_t ns) { return (double)ns / 1e6; }

void ins_write_frame_prof(InsJsonWriter *w, const AsterFrameProf *fp)
{
    ins_jw_obj_begin(w);
    ins_jw_key(w, "frameSeq"); ins_jw_u64(w, fp->frame_seq);
    ins_jw_key(w, "timestampNs"); ins_jw_u64(w, fp->timestamp_ns);
    ins_jw_key(w, "totalMs"); ins_jw_f64(w, ns_to_ms(fp->total_ns));
    ins_jw_key(w, "totalNs"); ins_jw_u64(w, fp->total_ns);

    ins_jw_key(w, "damage");
    ins_jw_obj_begin(w);
    ins_jw_key(w, "x"); ins_jw_u64(w, fp->rect.x);
    ins_jw_key(w, "y"); ins_jw_u64(w, fp->rect.y);
    ins_jw_key(w, "width"); ins_jw_u64(w, fp->rect.width);
    ins_jw_key(w, "height"); ins_jw_u64(w, fp->rect.height);
    ins_jw_key(w, "all"); ins_jw_bool(w, fp->damage_all);
    ins_jw_key(w, "uiPartial"); ins_jw_bool(w, fp->ui_partial);
    ins_jw_key(w, "regions"); ins_jw_u64(w, fp->region_count);
    ins_jw_key(w, "clusters"); ins_jw_u64(w, fp->cluster_count);
    ins_jw_key(w, "damageReason"); ins_jw_str(w, fp->damage_reason);
    ins_jw_key(w, "buildReason"); ins_jw_str(w, fp->build_reason);
    ins_jw_key(w, "renderReason"); ins_jw_str(w, fp->render_reason);
    ins_jw_obj_end(w);

    ins_jw_key(w, "stagesMs");
    ins_jw_obj_begin(w);
    ins_jw_key(w, "update"); ins_jw_f64(w, ns_to_ms(fp->update_ns));
    ins_jw_key(w, "prepare"); ins_jw_f64(w, ns_to_ms(fp->prepare_ns));
    ins_jw_key(w, "render"); ins_jw_f64(w, ns_to_ms(fp->render_ns));
    ins_jw_obj_end(w);

    if (fp->inc_attempted) {
        ins_jw_key(w, "incPatch");
        ins_jw_obj_begin(w);
        ins_jw_key(w, "handled"); ins_jw_bool(w, fp->inc_handled);
        ins_jw_key(w, "bail"); ins_jw_i64(w, fp->inc_bail);
        ins_jw_key(w, "ops"); ins_jw_u64(w, fp->inc_ops);
        ins_jw_key(w, "subtrees"); ins_jw_u64(w, fp->inc_subtrees);
        ins_jw_key(w, "boundaries"); ins_jw_u64(w, fp->inc_boundaries);
        ins_jw_key(w, "textChanged"); ins_jw_bool(w, fp->inc_text_changed);
        ins_jw_key(w, "motionSizes"); ins_jw_u64(w, fp->inc_motion_sizes);
        ins_jw_key(w, "totalMs"); ins_jw_f64(w, ns_to_ms(fp->inc_total_ns));
        ins_jw_key(w, "styleMs"); ins_jw_f64(w, ns_to_ms(fp->inc_style_ns));
        ins_jw_key(w, "reflowMs"); ins_jw_f64(w, ns_to_ms(fp->inc_reflow_ns));
        ins_jw_key(w, "orderMs"); ins_jw_f64(w, ns_to_ms(fp->inc_order_ns));
        ins_jw_key(w, "repaintMs"); ins_jw_f64(w, ns_to_ms(fp->inc_repaint_ns));
        ins_jw_key(w, "transformMs"); ins_jw_f64(w, ns_to_ms(fp->inc_transform_ns));
        ins_jw_key(w, "hitMs"); ins_jw_f64(w, ns_to_ms(fp->inc_hit_ns));
        ins_jw_key(w, "paintMapMs"); ins_jw_f64(w, ns_to_ms(fp->inc_pm_ns));
        ins_jw_obj_end(w);
    }

    if (fp->rebuilt) {
        ins_jw_key(w, "rebuild");
        ins_jw_obj_begin(w);
        ins_jw_key(w, "canDiff"); ins_jw_bool(w, fp->rebuild_can_diff);
        ins_jw_key(w, "imgDirty"); ins_jw_bool(w, fp->rebuild_img_dirty);
        ins_jw_key(w, "styleMs"); ins_jw_f64(w, ns_to_ms(fp->rebuild_style_ns));
        ins_jw_key(w, "treeMs"); ins_jw_f64(w, ns_to_ms(fp->rebuild_tree_ns));
        ins_jw_key(w, "layoutMs"); ins_jw_f64(w, ns_to_ms(fp->rebuild_layout_ns));
        ins_jw_key(w, "postMs"); ins_jw_f64(w, ns_to_ms(fp->rebuild_post_ns));
        ins_jw_key(w, "totalMs"); ins_jw_f64(w, ns_to_ms(fp->rebuild_total_ns));
        ins_jw_obj_end(w);
    }

    if (fp->style_recorded) {
        ins_jw_key(w, "style");
        ins_jw_obj_begin(w);
        ins_jw_key(w, "scopedOnly"); ins_jw_bool(w, fp->style_scoped_only);
        ins_jw_key(w, "fallbackMask"); ins_jw_u64(w, fp->style_fallback_mask);
        ins_jw_key(w, "scopes"); ins_jw_u64(w, fp->style_scope_count);
        ins_jw_key(w, "resolved"); ins_jw_u64(w, fp->style_resolved);
        ins_jw_key(w, "reused"); ins_jw_u64(w, fp->style_reused);
        ins_jw_key(w, "unaffected"); ins_jw_u64(w, fp->style_unaffected);
        ins_jw_key(w, "motion1Ms"); ins_jw_f64(w, ns_to_ms(fp->style_motion1_ns));
        ins_jw_key(w, "sourcesMs"); ins_jw_f64(w, ns_to_ms(fp->style_sources_ns));
        ins_jw_key(w, "loopMs"); ins_jw_f64(w, ns_to_ms(fp->style_loop_ns));
        ins_jw_key(w, "motion2Ms"); ins_jw_f64(w, ns_to_ms(fp->style_motion2_ns));
        ins_jw_obj_end(w);
    }

    ins_jw_key(w, "paint");
    ins_jw_obj_begin(w);
    ins_jw_key(w, "boxMs"); ins_jw_f64(w, ns_to_ms(fp->paint_box_ns));
    ins_jw_key(w, "boxCnt"); ins_jw_u64(w, fp->paint_box_cnt);
    ins_jw_key(w, "textMs"); ins_jw_f64(w, ns_to_ms(fp->paint_text_ns));
    ins_jw_key(w, "textCnt"); ins_jw_u64(w, fp->paint_text_cnt);
    ins_jw_key(w, "imgMs"); ins_jw_f64(w, ns_to_ms(fp->paint_img_ns));
    ins_jw_key(w, "imgCnt"); ins_jw_u64(w, fp->paint_img_cnt);
    ins_jw_key(w, "svgMs"); ins_jw_f64(w, ns_to_ms(fp->paint_svg_ns));
    ins_jw_key(w, "svgCnt"); ins_jw_u64(w, fp->paint_svg_cnt);
    ins_jw_key(w, "otherMs"); ins_jw_f64(w, ns_to_ms(fp->paint_other_ns));
    ins_jw_key(w, "otherCnt"); ins_jw_u64(w, fp->paint_other_cnt);
    ins_jw_key(w, "canvasInplaceMs"); ins_jw_f64(w, ns_to_ms(fp->paint_canvas_inplace_ns));
    ins_jw_key(w, "canvasInplaceCnt"); ins_jw_u64(w, fp->paint_canvas_inplace_cnt);
    ins_jw_obj_end(w);

    ins_jw_key(w, "asterCache");
    ins_jw_obj_begin(w);
    ins_jw_key(w, "captures"); ins_jw_u64(w, fp->cache_captures);
    ins_jw_key(w, "cardHits"); ins_jw_u64(w, fp->cache_card_hits);
    ins_jw_key(w, "policyFastHits"); ins_jw_u64(w, fp->cache_policy_fast_hits);
    ins_jw_key(w, "staticHits"); ins_jw_u64(w, fp->cache_static_hits);
    ins_jw_key(w, "hwFallbacks"); ins_jw_u64(w, fp->cache_hw_fallbacks);
    ins_jw_key(w, "liveBytes"); ins_jw_u64(w, fp->cache_live_bytes);
    ins_jw_obj_end(w);

    ins_jw_key(w, "layerComp");
    ins_jw_obj_begin(w);
    ins_jw_key(w, "handled"); ins_jw_bool(w, fp->layer_comp_handled);
    ins_jw_key(w, "restoreBase"); ins_jw_bool(w, fp->layer_comp_restore_base);
    ins_jw_key(w, "compMs"); ins_jw_f64(w, ns_to_ms(fp->layer_comp_ns));
    ins_jw_key(w, "layers"); ins_jw_u64(w, fp->layer_count);
    ins_jw_key(w, "solid"); ins_jw_u64(w, fp->layer_solid);
    ins_jw_key(w, "direct"); ins_jw_u64(w, fp->layer_direct);
    ins_jw_key(w, "scrollWindow"); ins_jw_u64(w, fp->layer_scroll_window);
    ins_jw_key(w, "surfaceHits"); ins_jw_u64(w, fp->layer_surface_hits);
    ins_jw_key(w, "surfaceRenders"); ins_jw_u64(w, fp->layer_surface_renders);
    ins_jw_key(w, "fastBaseSnaps"); ins_jw_u64(w, fp->layer_fast_base_snaps);
    ins_jw_key(w, "occludedSkips"); ins_jw_u64(w, fp->layer_occluded_skips);
    ins_jw_key(w, "liveBytes"); ins_jw_u64(w, fp->layer_live_bytes);
    ins_jw_obj_end(w);

    ins_jw_key(w, "gfx");
    ins_jw_obj_begin(w);
    ins_jw_key(w, "pathMs"); ins_jw_f64(w, ns_to_ms(fp->gfx_path_ns));
    ins_jw_key(w, "pathCnt"); ins_jw_u64(w, fp->gfx_path_cnt);
    ins_jw_key(w, "fillSolidMs"); ins_jw_f64(w, ns_to_ms(fp->gfx_fill_solid_ns));
    ins_jw_key(w, "fillSolidCnt"); ins_jw_u64(w, fp->gfx_fill_solid_cnt);
    ins_jw_key(w, "fillGradMs"); ins_jw_f64(w, ns_to_ms(fp->gfx_fill_grad_ns));
    ins_jw_key(w, "fillGradCnt"); ins_jw_u64(w, fp->gfx_fill_grad_cnt);
    ins_jw_key(w, "strokeSolidMs"); ins_jw_f64(w, ns_to_ms(fp->gfx_stroke_solid_ns));
    ins_jw_key(w, "strokeSolidCnt"); ins_jw_u64(w, fp->gfx_stroke_solid_cnt);
    ins_jw_key(w, "backdropMs"); ins_jw_f64(w, ns_to_ms(fp->gfx_backdrop_ns));
    ins_jw_key(w, "backdropCnt"); ins_jw_u64(w, fp->gfx_backdrop_cnt);
    ins_jw_key(w, "perspMs"); ins_jw_f64(w, ns_to_ms(fp->gfx_persp_ns));
    ins_jw_key(w, "perspCnt"); ins_jw_u64(w, fp->gfx_persp_cnt);
    ins_jw_key(w, "rasterMs"); ins_jw_f64(w, ns_to_ms(fp->gfx_raster_ns));
    ins_jw_key(w, "rasterCnt"); ins_jw_u64(w, fp->gfx_raster_cnt);
    ins_jw_key(w, "imgHwMs"); ins_jw_f64(w, ns_to_ms(fp->gfx_img_hw_ns));
    ins_jw_key(w, "imgHwCnt"); ins_jw_u64(w, fp->gfx_img_hw_cnt);
    ins_jw_key(w, "imgCpuMs"); ins_jw_f64(w, ns_to_ms(fp->gfx_img_cpu_ns));
    ins_jw_key(w, "imgCpuCnt"); ins_jw_u64(w, fp->gfx_img_cpu_cnt);
    ins_jw_key(w, "opgrpHwMs"); ins_jw_f64(w, ns_to_ms(fp->gfx_opgrp_hw_ns));
    ins_jw_key(w, "opgrpCnt"); ins_jw_u64(w, fp->gfx_opgrp_cnt);
    ins_jw_key(w, "syncCpuMs"); ins_jw_f64(w, ns_to_ms(fp->gfx_sync_cpu_ns));
    ins_jw_key(w, "syncCpuCnt"); ins_jw_u64(w, fp->gfx_sync_cpu_cnt);
    ins_jw_obj_end(w);

    ins_jw_key(w, "acc2dDelta");
    ins_jw_obj_begin(w);
    ins_jw_key(w, "hwFills"); ins_jw_u64(w, fp->acc2d_hw_fills);
    ins_jw_key(w, "hwBlits"); ins_jw_u64(w, fp->acc2d_hw_blits);
    ins_jw_key(w, "hwScaledBlits"); ins_jw_u64(w, fp->acc2d_hw_scaled_blits);
    ins_jw_key(w, "hwBlurs"); ins_jw_u64(w, fp->acc2d_hw_blurs);
    ins_jw_key(w, "hwMaskFills"); ins_jw_u64(w, fp->acc2d_hw_mask_fills);
    ins_jw_key(w, "cpuFallbacks"); ins_jw_u64(w, fp->acc2d_cpu_fallbacks);
    ins_jw_key(w, "syncForHw"); ins_jw_u64(w, fp->acc2d_sync_hw);
    ins_jw_key(w, "syncForCpu"); ins_jw_u64(w, fp->acc2d_sync_cpu);
    ins_jw_key(w, "skipReason"); ins_jw_str(w, fp->acc2d_skip_reason[0] ? fp->acc2d_skip_reason : NULL);
    ins_jw_obj_end(w);

    if (fp->has_hotpath) {
        ins_jw_key(w, "hotpathDelta");
        ins_jw_obj_begin(w);
        ins_jw_key(w, "domMutations"); ins_jw_u64(w, fp->js_dom_mut_cnt);
        ins_jw_key(w, "styleWrites"); ins_jw_u64(w, fp->js_style_set_cnt);
        ins_jw_key(w, "geomReads"); ins_jw_u64(w, fp->js_geom_read_cnt);
        ins_jw_key(w, "gcMs"); ins_jw_f64(w, ns_to_ms(fp->js_gc_ns));
        ins_jw_key(w, "eventMs"); ins_jw_f64(w, ns_to_ms(fp->js_event_ns));
        ins_jw_obj_end(w);
    }

    ins_jw_key(w, "memoryWatermark");
    ins_jw_obj_begin(w);
    ins_jw_key(w, "heapLiveBytes"); ins_jw_u64(w, fp->heap_live_bytes);
    ins_jw_key(w, "hwSurfaceLiveBytes"); ins_jw_u64(w, fp->hw_surface_live_bytes);
    ins_jw_obj_end(w);

    ins_jw_obj_end(w);
}

static int cmp_u64(const void *a, const void *b)
{
    uint64_t va = *(const uint64_t *)a, vb = *(const uint64_t *)b;
    return va < vb ? -1 : (va > vb ? 1 : 0);
}

void ins_write_prof_summary(const AsterInspector *ins, InsJsonWriter *w, uint32_t limit)
{
    const AsterProfRecorder *r = &ins->prof;
    uint32_t avail = r->count;
    uint32_t take = (limit && limit < avail) ? limit : avail;

    uint64_t totals[ASTER_PROF_RING_SIZE];
    uint64_t sum_total = 0, sum_update = 0, sum_prepare = 0, sum_render = 0;
    uint32_t rebuild_cnt = 0, damage_all_cnt = 0, hw_ops = 0, cpu_fb = 0;
    uint64_t geom_reads = 0;

    uint32_t oldest = (r->head + ASTER_PROF_RING_SIZE - avail) % ASTER_PROF_RING_SIZE;
    uint32_t start_off = avail - take;

    ins_jw_obj_begin(w);
    ins_jw_key(w, "active"); ins_jw_bool(w, r->active);
    ins_jw_key(w, "stderrMirror"); ins_jw_bool(w, r->stderr_mirror);
    ins_jw_key(w, "trackHotpath"); ins_jw_bool(w, r->track_hotpath);
    ins_jw_key(w, "ringCapacity"); ins_jw_u64(w, ASTER_PROF_RING_SIZE);
    ins_jw_key(w, "capturedFrames"); ins_jw_u64(w, r->next_seq);

    ins_jw_key(w, "frames");
    ins_jw_arr_begin(w);
    for (uint32_t i = 0; i < take; ++i) {
        const AsterFrameProf *fp = &r->frames[(oldest + start_off + i) % ASTER_PROF_RING_SIZE];
        ins_write_frame_prof(w, fp);
        totals[i] = fp->total_ns;
        sum_total += fp->total_ns;
        sum_update += fp->update_ns;
        sum_prepare += fp->prepare_ns;
        sum_render += fp->render_ns;
        if (fp->rebuilt) ++rebuild_cnt;
        if (fp->damage_all) ++damage_all_cnt;
        hw_ops += (uint32_t)(fp->acc2d_hw_fills + fp->acc2d_hw_blits + fp->acc2d_hw_scaled_blits +
                             fp->acc2d_hw_blurs + fp->acc2d_hw_mask_fills);
        cpu_fb += (uint32_t)fp->acc2d_cpu_fallbacks;
        geom_reads += fp->js_geom_read_cnt;
    }
    ins_jw_arr_end(w);

    ins_jw_key(w, "summary");
    ins_jw_obj_begin(w);
    ins_jw_key(w, "sampleCount"); ins_jw_u64(w, take);
    if (take > 0) {
        qsort(totals, take, sizeof(uint64_t), cmp_u64);
        uint64_t p50 = totals[take / 2u];
        uint64_t p95 = totals[(take * 95u) / 100u < take ? (take * 95u) / 100u : take - 1u];
        uint64_t max_ns = totals[take - 1u];
        double avg_ms = ns_to_ms(sum_total) / (double)take;
        ins_jw_key(w, "avgMs"); ins_jw_f64(w, avg_ms);
        ins_jw_key(w, "p50Ms"); ins_jw_f64(w, ns_to_ms(p50));
        ins_jw_key(w, "p95Ms"); ins_jw_f64(w, ns_to_ms(p95));
        ins_jw_key(w, "maxMs"); ins_jw_f64(w, ns_to_ms(max_ns));
        ins_jw_key(w, "estFps"); ins_jw_f64(w, avg_ms > 0.001 ? 1000.0 / avg_ms : 0.0);
        ins_jw_key(w, "updateSharePct"); ins_jw_f64(w, sum_total ? (double)sum_update * 100.0 / (double)sum_total : 0.0);
        ins_jw_key(w, "prepareSharePct"); ins_jw_f64(w, sum_total ? (double)sum_prepare * 100.0 / (double)sum_total : 0.0);
        ins_jw_key(w, "renderSharePct"); ins_jw_f64(w, sum_total ? (double)sum_render * 100.0 / (double)sum_total : 0.0);
        ins_jw_key(w, "fullRebuildRatePct"); ins_jw_f64(w, (double)rebuild_cnt * 100.0 / (double)take);
        ins_jw_key(w, "damageAllRatePct"); ins_jw_f64(w, (double)damage_all_cnt * 100.0 / (double)take);
    }
    /* Automated AI diagnostic hints */
    ins_jw_key(w, "hints");
    ins_jw_arr_begin(w);
    if (take >= 3u && rebuild_cnt * 2u >= take) {
        ins_jw_str(w, "high_full_rebuild_rate: consider --aster-isolation: layout/paint or avoiding structural/style-geometry invalidation");
    }
    if (take >= 3u && damage_all_cnt * 2u >= take) {
        ins_jw_str(w, "high_full_screen_damage: consider promoting animated/overlay subtrees with --aster-layer: force");
    }
    if (cpu_fb > 0 && cpu_fb >= hw_ops) {
        ins_jw_str(w, "acc2d_high_cpu_fallback: inspect gfx.acc2dDelta.skipReason (clip/rotation/surface format)");
    }
    if (geom_reads >= (uint64_t)take * 4u && geom_reads > 0) {
        ins_jw_str(w, "frequent_js_geom_reads: batch DOM geometry reads to avoid forced synchronous layout");
    }
    if (ins->view && aster_view_compositor_stats(ins->view).evictions > 0) {
        ins_jw_str(w, "compositor_cache_evictions: tighten --aster-cache-budget or check layer surface footprint");
    }
    ins_jw_arr_end(w);
    ins_jw_obj_end(w);

    ins_jw_obj_end(w);
}

bool ins_handle_profiler(AsterInspector *ins, const char *method, const InsJsonVal *params,
                         InsJsonWriter *w, int *err_code, const char **err_msg)
{
    (void)err_code;
    (void)err_msg;
    if (strcmp(method, "Profiler.enable") == 0) {
        ins->prof.active = true;
        ins_prof_attach(ins);
        bool hotpath = false;
        if (ins_jp_bool(ins_jp_get(params, "hotpath"), &hotpath)) {
            ins->prof.track_hotpath = hotpath;
            if (ins->script) aster_script_hotpath_enable(ins->script, hotpath);
        }
        bool mirror = false;
        if (ins_jp_bool(ins_jp_get(params, "stderrMirror"), &mirror)) {
            ins->prof.stderr_mirror = mirror;
        }
        ins_jw_obj_begin(w);
        ins_jw_key(w, "active"); ins_jw_bool(w, ins->prof.active);
        ins_jw_key(w, "hotpath"); ins_jw_bool(w, ins->prof.track_hotpath);
        ins_jw_key(w, "stderrMirror"); ins_jw_bool(w, ins->prof.stderr_mirror);
        ins_jw_obj_end(w);
        return true;
    }
    if (strcmp(method, "Profiler.disable") == 0) {
        ins->prof.active = false;
        if (ins->prof.track_hotpath && ins->script) {
            aster_script_hotpath_enable(ins->script, false);
        }
        ins->prof.track_hotpath = false;
        ins->hotpath_primed = false;
        ins_jw_obj_begin(w);
        ins_jw_key(w, "active"); ins_jw_bool(w, false);
        ins_jw_obj_end(w);
        return true;
    }
    if (strcmp(method, "Profiler.reset") == 0) {
        ins->prof.head = 0;
        ins->prof.count = 0;
        ins->prof.next_seq = 0;
        ins_jw_obj_begin(w);
        ins_jw_key(w, "reset"); ins_jw_bool(w, true);
        ins_jw_obj_end(w);
        return true;
    }
    if (strcmp(method, "Profiler.getFrames") == 0) {
        int64_t limit = ASTER_PROF_RING_SIZE;
        int64_t since_seq = 0;
        (void)ins_jp_i64(ins_jp_get(params, "limit"), &limit);
        (void)ins_jp_i64(ins_jp_get(params, "sinceSeq"), &since_seq);
        if (limit < 1) limit = 1;
        if (limit > ASTER_PROF_RING_SIZE) limit = ASTER_PROF_RING_SIZE;
        if (since_seq > 0) {
            const AsterProfRecorder *r = &ins->prof;
            uint32_t avail = r->count;
            uint32_t oldest = (r->head + ASTER_PROF_RING_SIZE - avail) % ASTER_PROF_RING_SIZE;
            ins_jw_obj_begin(w);
            ins_jw_key(w, "active"); ins_jw_bool(w, r->active);
            ins_jw_key(w, "frames");
            ins_jw_arr_begin(w);
            uint32_t emitted = 0;
            for (uint32_t i = 0; i < avail && emitted < (uint32_t)limit; ++i) {
                const AsterFrameProf *fp = &r->frames[(oldest + i) % ASTER_PROF_RING_SIZE];
                if (fp->frame_seq > (uint64_t)since_seq) {
                    ins_write_frame_prof(w, fp);
                    ++emitted;
                }
            }
            ins_jw_arr_end(w);
            ins_jw_key(w, "count"); ins_jw_u64(w, emitted);
            ins_jw_obj_end(w);
        } else {
            ins_write_prof_summary(ins, w, (uint32_t)limit);
        }
        return true;
    }
    return false;
}
