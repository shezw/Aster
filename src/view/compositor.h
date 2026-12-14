/* Aster | CPU compositor | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_VIEW_COMPOSITOR_H
#define ASTER_VIEW_COMPOSITOR_H
#include "background_sample.h"
#include "aster/view.h"
#include "layer_compositor.h"
typedef struct ViewRasterTile ViewRasterTile;
typedef struct ViewGroupBacking ViewGroupBacking;
typedef struct ViewPaintCacheEntry ViewPaintCacheEntry;
typedef struct ViewShadowMaskEntry ViewShadowMaskEntry;
typedef struct ViewAsterCacheEntry ViewAsterCacheEntry;
typedef struct {
    CssGradient *gradient;
    CssBackgroundGeometry geometry;
    float current[4];
    uint64_t version;
} ViewRasterKey;
typedef struct ViewCompositor {
    Aster *owner;
    AsterDocument *document;
    size_t limit,tiles_bytes,group_bytes,paint_bytes;
    uint64_t serial;
    bool locked;
    ViewRasterKey keys[8];
    ViewRasterTile *first,*last;
    ViewGroupBacking *groups;
    ViewPaintCacheEntry *paint_first,*paint_last;
    ViewAsterCacheEntry *aster_first,*aster_last;
    struct ViewMotionLayer *layers;
    ViewLayerCompState *layer_comp;
    size_t layer_bytes,aster_bytes,resource_limit,configured_limit,configured_resources;
    bool aster_capturing;
    AsterCompositorStats stats;
} ViewCompositor;
bool view_cache_image(void *,size_t bytes);
void view_compositor_source(ViewCompositor *,ViewBackgroundSample *,CssGradient *,const float current[4]);
bool view_compositor_span(const ViewBackgroundSample *,const AsterRasterSpan *,uint32_t *,AsterStatus *);
uint32_t view_background_pixel(const ViewBackgroundSample *,const AsterRasterSpan *,double,double,AsterStatus *);
bool view_layer_candidate(AsterView *,uint32_t);
bool view_layer_overlaps(const ViewCompositor *,const AsterDrawNode *);
void view_layer_bind(AsterView *,uint32_t,AsterDrawNode *);
void view_layers_unbind(ViewCompositor *);
void view_layers_trim(ViewCompositor *);
void view_layers_clear(ViewCompositor *);
void view_layers_detach_node(ViewCompositor *,const AsterNode *);
void view_layers_prepare(AsterView *);
void view_layers_restore(AsterView *);
void view_group_forget(ViewCompositor *);
void view_group_finish_frame(ViewCompositor *);
void view_paint_cache_prepare(AsterView *,AsterPixelRect);
void view_paint_cache_restore(AsterView *);
void view_paint_cache_clear(ViewCompositor *);
void view_aster_cache_prepare(AsterView *,AsterPixelRect);
void view_aster_cache_restore(AsterView *);
void view_aster_cache_invalidate_node(ViewCompositor *,const AsterNode *);
void view_aster_cache_detach_node(ViewCompositor *,const AsterNode *);
void view_aster_cache_detach_range(AsterView *,uint32_t first,uint32_t end,bool invalidate);
void view_aster_cache_scene_cleared(ViewCompositor *);
void view_aster_cache_clear(ViewCompositor *);
bool view_aster_cache_has_card(const ViewCompositor *,const AsterNode *);
bool view_aster_cache_try_paint_card(AsterView *,uint32_t card_idx,AsterDrawNode *z_draw);
void view_shadow_mask_cache_clear(AsterView *);
AsterStatus view_compositor_draw(AsterView *,AsterPixelRect);
void view_compositor_clear(ViewCompositor *);
void view_compositor_trim(void *);
#if ASTER_INSPECTOR_ENABLE
typedef struct {
    const AsterNode *owner;
    uint8_t kind;
    uint8_t surface_mode;
    bool hw_backed;
    bool spliced;
    bool direct_in_scene;
    double box_x, box_y, box_w, box_h;
    size_t bytes;
} ViewAsterCacheSnap;
size_t view_aster_cache_snapshot(const ViewCompositor *, ViewAsterCacheSnap *out, size_t capacity);
#endif
#endif
