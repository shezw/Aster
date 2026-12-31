#include "document_selection.h"
#include "prof_internal.h"
#include "aster/acc2d.h"
#include "aster/gpu.h"
/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "computed_store.h"
#include "document_style_internal.h"
#if SVG_ENABLE && XML_ENABLE
#include "../svg/canvas.h"
#endif
#include "../text/layout_cache.h"
#include "ui.h"
#include "control.h"
#include "image.h"
#include "shadow.h"
#include "grid.h"
#include "related.h"
#include "scrollbar.h"
#include "background_paint.h"
#include "filter_layer.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
void aster_view_config_init(AsterViewConfig *config)
{
    if (!config) return;
    AsterBackend def = ASTER_ROMAN;
#if !ASTER_BACKEND_ROMAN_COMPILED
#if ASTER_BACKEND_CAIRO_COMPILED
    def = ASTER_CAIRO;
#elif ASTER_BACKEND_THORVG_COMPILED
    def = ASTER_THORVG;
#elif ASTER_BACKEND_GPU_COMPILED
    def = ASTER_GPU;
#endif
#endif
    *config=(AsterViewConfig){.backend=def,.width=800,.height=480,
        .glyph_cache_bytes=64*1024,.compositor_cache_bytes=ASTER_VIEW_CACHE_AUTO};
}
static const unsigned cache_sides[]={128,256,512,1024,1536,2048,3072,4096};
AsterStatus aster_view_config_cache_tier(AsterViewConfig *c,const char *tier)
{
    if(!c || !tier)return ASTER_INVALID;
    if(!strcmp(tier,"auto")){c->compositor_cache_bytes=ASTER_VIEW_CACHE_AUTO;return ASTER_OK;}
    if(!strcmp(tier,"unlimited")){c->compositor_cache_bytes=ASTER_VIEW_CACHE_UNLIMITED;return ASTER_OK;}
    unsigned value=0;
    for(const char *p=tier;*p;p++){
        if(*p<'0' || *p>'9' || value>4096)return ASTER_INVALID;
        value=value*10+(unsigned)(*p-'0');
    }
    for(size_t i=0;i<sizeof(cache_sides)/sizeof(*cache_sides);i++)if(cache_sides[i]==value){
        c->compositor_cache_bytes=(size_t)value*value*4;return ASTER_OK;
    }
    return ASTER_INVALID;
}
AsterStatus aster_view_config_font_cache_tier(AsterViewConfig *c,const char *tier)
{
    if(!c || !tier)return ASTER_INVALID;
    return aster_text_parse_font_cache_tier(tier,&c->font_cache_tier);
}
static void cache_limits(AsterView *v)
{
    ViewCompositor *c=&v->compositor;
    size_t limit=c->configured_limit;
    if(limit==ASTER_VIEW_CACHE_AUTO){
        double side=sqrt((double)v->pixel_width*v->pixel_height);
        size_t index=0,last=sizeof(cache_sides)/sizeof(*cache_sides)-1;
        while(index<last && 2*side>=cache_sides[index]+cache_sides[index+1])++index;
        limit=(size_t)cache_sides[index]*cache_sides[index]*4;
    }else if(limit==ASTER_VIEW_CACHE_UNLIMITED)limit=aster_memory_stats(v->owner).limit_bytes;
    c->limit=limit;c->resource_limit=c->configured_resources>limit?c->configured_resources:limit;
}
static void configure(AsterView *v)
{
    CssComputeEnvironment environment={.width=v->width,.height=v->height,.device_pixel_ratio=v->pixel_ratio,.initial_font_size=16,
        .font_metrics=view_fonts_metrics,.font_require=view_fonts_require_metrics,.font_local_demand=view_fonts_local_demand,.context=v->fonts};
    css_document_style_configure(v->styles,&environment,NULL); v->dirty=true;
}
static void selection_changed(void *opaque,AsterNode *node)
{ AsterView *v=opaque;view_damage_node(v,node);v->paint_dirty=true; }
static void canvas_paint_changed(void *opaque,AsterNode *node)
{ view_canvas_changed((AsterView *)opaque,node); }
static AsterStatus destroy_view(void *opaque) { return aster_view_destroy(opaque); }
static AsterStatus invalidate_view(void *opaque)
{
    AsterView *v=opaque; if (v->busy) return ASTER_BUSY;
    view_scroll_anchor_prepare(v);
    view_tree_clear(v); v->dirty=v->paint_dirty=true; return ASTER_OK;
}
static void geometry_read(AsterView *v,const char *reason)
{
    struct AsterUpdateProbe *probe=v->owner->update_probe;
    if(!probe)return;
    ++probe->reads;
    if(v->dirty || v->revision!=v->document->revision){++probe->dirty_reads;probe->read_reason=reason;}
}
static AsterStatus caret_geometry(void *opaque,DomPoint point,double out[4])
{
    AsterRect rect;
    AsterStatus status=view_caret_geometry(opaque,point,&rect);
    if(status==ASTER_OK){out[0]=rect.x;out[1]=rect.y;out[2]=rect.width;out[3]=rect.height;}
    return status;
}
static AsterStatus query_rect(void *opaque,AsterNode *node,double out[4])
{
    geometry_read(opaque,"client-rect");
    AsterRect rect={0}; AsterStatus status=aster_view_node_rect(opaque,node,&rect);
    out[0]=rect.x; out[1]=rect.y; out[2]=rect.width; out[3]=rect.height; return status;
}
static bool query_rect_cached(void *opaque,AsterNode *node,double out[4])
{
    const AsterView *v=opaque;
    if(!v || !node || !node->view_slot || node->view_slot>v->count)return false;
    uint32_t i=node->view_slot-1;
    if(!view_node_real(&v->nodes[i]) || !v->nodes[i].has_bounds)return false;
    AsterRect rect=view_client_bounds(v,i);
    out[0]=rect.x; out[1]=rect.y; out[2]=rect.width; out[3]=rect.height;
    return true;
}
typedef struct { AsterStatus (*visit)(void *,const double[4]); void *context; } RectBridge;
static AsterStatus bridge_rect(void *opaque,const AsterRect *rect)
{
    RectBridge *bridge=opaque; const double values[]={rect->x,rect->y,rect->width,rect->height}; return bridge->visit(bridge->context,values);
}
static AsterStatus query_rects(void *opaque,AsterNode *node,AsterStatus (*visit)(void *,const double[4]),void *context)
{ geometry_read(opaque,"fragments");RectBridge bridge={visit,context}; return aster_view_node_rects(opaque,node,bridge_rect,&bridge); }
static uint32_t viewport_dimension(void *opaque,bool height)
{
    const AsterView *v=opaque;
    return height?v->height:v->width;
}
static AsterStatus query_metrics(void *opaque,AsterNode *node,double out[8],AsterNode **parent)
{
    geometry_read(opaque,"box-metrics");
    AsterBoxMetrics metrics={0}; AsterStatus status=aster_view_node_metrics(opaque,node,&metrics);
    const double values[]={metrics.offset.x,metrics.offset.y,metrics.offset.width,metrics.offset.height,
        metrics.client.x,metrics.client.y,metrics.client.width,metrics.client.height};
    memcpy(out,values,sizeof(values)); *parent=metrics.offset_parent; return status;
}
static bool layout_pending(void *opaque)
{
    AsterView *view=opaque;
    return view->dirty || view->revision!=view->document->revision || css_document_local_pending(view->styles);
}
/* Post-layout values: local content origin, content size, border size and
 * integral device-pixel content size. CSS transforms leave these unchanged. */
static AsterStatus resize_box(void *opaque,AsterNode *element,double out[8])
{
    AsterView *v=opaque;
    const ViewNode *n=element->view_slot && element->view_slot<=v->count?
        v->nodes+element->view_slot-1:NULL;
    if(n && n->node==element && n->laid_out && view_node_real(n) && n->kind!=VIEW_INLINE){
        out[0]=n->box.padding[VIEW_LEFT];out[1]=n->box.padding[VIEW_TOP];
        out[2]=n->box.content_width;out[3]=n->box.content_height;
        out[4]=view_box_border_width(&n->box);out[5]=view_box_border_height(&n->box);
    }
#if SVG_ENABLE
    else if(element->ns==ASTER_NS_SVG && !n){
        AsterNode *root=element;
        while(root->parent && root->parent->ns==ASTER_NS_SVG)root=root->parent;
        if(root->view_slot){
            double bounds[4]={0};
            AsterStatus status=view_svg_bbox(v,element,bounds);
            if(status!=ASTER_OK)return status;
            out[2]=out[4]=bounds[2];out[3]=out[5]=bounds[3];
        }
    }
#endif
    out[6]=round(out[2]*v->pixel_ratio);out[7]=round(out[3]*v->pixel_ratio);
    return ASTER_OK;
}
static AsterStatus query_content_size(void *opaque,AsterNode *node,double out[2])
{
    AsterView *v=opaque;AsterStatus status=view_update_for_node(v,node);if(status!=ASTER_OK)return status;
    for(size_t i=1;i<v->count;++i){const ViewNode *n=&v->nodes[i];if(n->node==node && view_node_real(n) && n->laid_out){out[0]=n->box.content_width;out[1]=n->box.content_height;return ASTER_OK;}}
    return ASTER_NOT_FOUND;
}
static AsterStatus query_scroll(void *opaque,AsterNode *node,double out[4])
{
    AsterScrollMetrics m={0}; AsterStatus status=aster_view_scroll_metrics(opaque,node,&m);
    out[0]=m.x; out[1]=m.y; out[2]=m.width; out[3]=m.height; return status;
}
static void history_position(void *opaque,double *x,double *y)
{
    const AsterView *v=opaque;
    /* Capture the applied viewport offset. A layout flush here would clamp it
     * against pending DOM changes before the next history entry is created. */
    for(const ViewScroll *scroll=v->scrolls;scroll;scroll=scroll->next){
        if(scroll->node==v->document->root){*x=scroll->x;*y=scroll->y;return;}
    }
    *x=*y=0;
}
static AsterStatus hit_nodes(void *opaque,double x,double y,bool (*visit)(void *,AsterNode *),void *context)
{ return aster_view_hit_nodes(opaque,x,y,visit,context); }
static void detach_node(void *opaque,AsterNode *node)
{
    AsterView *v=opaque;
    view_input_detach(v,node);
    view_scroll_detach(v,node);
    view_layer_comp_detach_node(&v->compositor,node);
    view_aster_cache_detach_node(&v->compositor,node);
    view_layers_detach_node(&v->compositor,node);
}
static AsterStatus set_scroll(void *opaque,AsterNode *node,double x,double y)
{ return aster_view_scroll_to(opaque,node,x,y); }
static AsterStatus scroll_command(void *opaque,AsterNode *node,double x,double y,unsigned behavior,const DomScrollIntoOptions *into,DomScrollCompletion completion)
{ if(into)return view_scroll_into(opaque,node,into,(AsterScrollBehavior)behavior,completion);
  return view_scroll_request(opaque,node,x,y,(AsterScrollBehavior)behavior,completion); }
static AsterStatus scrolling_element(void *opaque,AsterNode **out)
{ return aster_view_scrolling_element(opaque,out); }
static void fonts_changed(void *opaque) { ((AsterView *)opaque)->dirty=true; }
static AsterStatus query_node(void *opaque,AsterNode *node)
{
    AsterView *v=opaque;
    for(AsterNode *p=node;p;p=p->parent)if(css_document_window_state(p)==0)return view_update_for_node(v,node);
    return ASTER_OK;
}
static AsterStatus flush_style(void *opaque,bool layout)
{
    AsterView *v=opaque; if(layout)geometry_read(v,"resolved-style");
    bool state_preserve=!v->window_pending && !v->image_layout_dirty && v->count &&
        css_document_geometry_stable(v->styles) && v->revision==v->document->revision &&
        v->layout_environment==css_document_environment_revision(v->styles) &&
        v->layout_geometry==css_document_geometry_revision(v->styles) &&
        v->layout_width==v->width && v->layout_height==v->height &&
        !v->styles->dirty;
    if (layout || (!v->dirty && v->revision==v->document->revision) || state_preserve) return aster_view_update(v);
    Aster *a=v->owner; if (a->closed) return ASTER_CLOSED; if (v->busy) return ASTER_BUSY;
    view_scroll_anchor_prepare(v);
    if(view_commit_text_style(v))return ASTER_OK;
    bool tracked=v->attribute_change && !v->changed_first && !v->range_change && !v->tree_op_count && !v->tree_op_overflow && !v->dirty_subtree_count &&
        v->covered_revision==v->document->revision && !v->image_layout_dirty && !v->window_pending;
    v->busy=true; ++a->callback_depth;
    if (!tracked && (v->dirty || v->revision!=v->document->revision)) {
        view_tree_clear(v); v->dirty=true; v->paint_dirty=true;
    }
    AsterStatus status=view_web_fonts_sync(v->web_fonts);
    for(unsigned pass=0;status==ASTER_OK;++pass){
        view_web_fonts_begin_pass(v->web_fonts,false);
        status=css_document_style_flush(v->styles);
        view_web_fonts_end_style(v->web_fonts);
        bool changed=view_web_fonts_needs_rebuild(v->web_fonts);
        if(changed)css_document_style_invalidate(v->styles);
        if(status!=ASTER_OK || !changed)break;
        if(pass==32){status=ASTER_LIMIT;break;}
    }
    bool need_containers=status==ASTER_OK && css_document_has_containers(v->styles);
    if (a->closed) status=ASTER_CLOSED;
    v->busy=false; --a->callback_depth; if (a->closed) aster_close(a);
    return need_containers && !a->closed ? aster_view_update(v) : status;
}
static bool pseudo_used_value(void *opaque,AsterNode *node,unsigned pseudo,unsigned property,double *out)
{
    AsterView *v=opaque;
    for (size_t i=1;i<v->count;++i) {
        const ViewNode *n=&v->nodes[i]; if (n->owned_style || n->pseudo!=pseudo || n->kind==VIEW_TEXT || !n->laid_out || n->node!=node) continue;
        if((unsigned)property==CSS_RESOLVED_REFERENCE_WIDTH || (unsigned)property==CSS_RESOLVED_REFERENCE_HEIGHT){
            AsterRect reference=view_transform_reference(n);*out=(unsigned)property==CSS_RESOLVED_REFERENCE_WIDTH?reference.width:reference.height;return true;
        }
        if(view_position_value(v,(uint32_t)i,(CssProperty)property,out))return true;
        if (property>=CSS_MARGIN_TOP && property<=CSS_MARGIN_LEFT) {
            unsigned side=property-CSS_MARGIN_TOP; *out=n->box.margin[side];
            /* Normal block layout balances over-constrained widths with an
             * effective end margin. CSSOM preserves an explicitly set margin. */
            if (!view_out_of_flow(n) && (side==VIEW_LEFT || side==VIEW_RIGHT) && !css_computed_keyword(n->style,(CssProperty)property,"auto")) {
                uint32_t parent=n->positioning_parent;
                double basis=parent!=UINT32_MAX && parent<v->count ? v->nodes[parent].box.content_width : v->width;
                *out=css_computed_length(n->style,(CssProperty)property,basis,0);
            }
            return true;
        }
        if (property>=CSS_PADDING_TOP && property<=CSS_PADDING_LEFT) { *out=n->box.padding[property-CSS_PADDING_TOP]; return true; }
        if (n->kind==VIEW_INLINE) return false;
        bool border=css_computed_keyword(n->style,CSS_BOX_SIZING,"border-box");
        if (property==CSS_WIDTH) { *out=border ? view_box_border_width(&n->box) : view_box_outer_content_width(&n->box); return true; }
        if (property==CSS_HEIGHT) { *out=border ? view_box_border_height(&n->box) : view_box_outer_content_height(&n->box); return true; }
        return false;
    }
    return false;
}
static bool used_value(void *opaque,AsterNode *node,unsigned property,double *out)
{
#if SVG_ENABLE
    if(view_svg_used_value(opaque,node,property,out))return true;
#endif
    return pseudo_used_value(opaque,node,CSS_PSEUDO_NONE,property,out);
}
void view_share_presentation(Aster *member,AsterView *source)
{
    member->presentation_owner=source->owner->presentation_owner?source->owner->presentation_owner:source->owner;
}
AsterStatus aster_view_share_presentation(Aster *member,AsterView *source)
{
    if (!member || !source || !source->owner) return ASTER_INVALID;
    if (member->closed || source->owner->closed) return ASTER_CLOSED;
    if (member->text || member->graphics) return ASTER_BUSY;
    view_share_presentation(member, source);
    return ASTER_OK;
}
static bool backing_size(uint32_t width,uint32_t height,double ratio,uint32_t *pw,uint32_t *ph)
{
    double w=round(width*ratio),h=round(height*ratio);
    if (!isfinite(ratio) || !(w>=1 && w<=INT32_MAX/4 && h>=1 && h<=INT32_MAX)) return false;
    if ((uint64_t)w*(uint64_t)h>SIZE_MAX/sizeof(uint32_t)) return false;
    *pw=(uint32_t)w; *ph=(uint32_t)h;
    return true;
}
AsterStatus aster_view_create(AsterDocument *document,const AsterViewConfig *config,AsterView **out)
{
    if (out) *out=NULL;
    if (!document || !config || !out || !config->width || !config->height ||
        (config->font_count && !config->fonts) || config->font_count>32) return ASTER_INVALID;
    Aster *a=document->owner; if (a->closed) return ASTER_CLOSED;
    double ratio=config->device_pixel_ratio;
    if (ratio==0) ratio=a->config.platform.device_pixel_ratio;
    uint32_t pw,ph;
    if (!backing_size(config->width,config->height,ratio,&pw,&ph)) return ASTER_INVALID;
    if (document->view || a->text) return ASTER_BUSY;
    AsterView *v=aster_allocate(a,sizeof(*v)); if (!v) return ASTER_NOMEM;
    *v=(AsterView){.owner=a,.document=document,.width=config->width,.height=config->height,.pixel_width=pw,.pixel_height=ph,.pixel_ratio=ratio,.dirty=true,.keyboard_focus=true,.window_focused=true,.next_pointer=2,.transparent_background=config->transparent_background};
    ++a->callback_depth;
    v->reported_visual_width=v->reported_width=v->width;v->reported_visual_height=v->reported_height=v->height;
    v->compositor.owner=a;v->compositor.document=document;v->compositor.configured_limit=config->compositor_cache_bytes;
    v->compositor.configured_resources=config->raster_resource_bytes;cache_limits(v);
    v->overscan_pixels=config->scroll_overscan_pixels;
    v->wait_dialog=config->wait_dialog;v->dialog_context=config->dialog_context;
    v->ime_changed=config->ime_changed;v->ime_context=config->ime_context;
    v->navigation_mode=config->navigation_mode;
    AsterStatus status=aster_text_create(a,config->glyph_cache_bytes,&v->text);
    if (status==ASTER_OK) {
        aster_text_set_font_cache_tier(v->text,config->font_cache_tier);
        /* Cache ceilings only. Live layout owners survive eviction in either profile. */
        size_t mem_limit=aster_memory_stats(a).limit_bytes;
        size_t layout_limit=mem_limit>=(size_t)16*1024*1024 ? 1024*1024
            : mem_limit>=(size_t)8*1024*1024 ? 512*1024
            : mem_limit/64u;
        if (layout_limit<32u*1024u) layout_limit=32u*1024u;
        text_layout_cache_limit(v->text,layout_limit);
    }
    if (status==ASTER_OK) status=view_fonts_create(a,v->text,&v->fonts);
    uint32_t ids[32];
    for (size_t i=0;i<config->font_count && status==ASTER_OK;++i) {
        const AsterViewFont *font=&config->fonts[i];
        if (!font->path || !*font->path || font->style<ASTER_FONT_NORMAL || font->style>ASTER_FONT_OBLIQUE) { status=ASTER_INVALID; break; }
        size_t previous=0; while (previous<i && strcmp(config->fonts[previous].path,font->path)) ++previous;
        if (previous<i) ids[i]=ids[previous]; else status=aster_text_add_font(v->text,font->path,&ids[i]);
        const char *family=font->family ? font->family : "serif";
        if (status==ASTER_OK) status=view_fonts_bind(v->fonts,ids[i],(AsterStringView){family,strlen(family)},
            font->family ? font->generic : true,font->weight ? font->weight : 400,(ViewFontStyle)font->style,font->angle);
    }
    if (status==ASTER_OK && config->register_host_fonts) {
        status=config->register_host_fonts(config->host_fonts_context,v);
    }
    if (status==ASTER_OK && aster_text_font_count(v->text)==0) {
        uint32_t fb_id=0;
        status=aster_text_add_builtin_font(v->text,&fb_id);
        static const char *const generics[]={"sans-serif","serif","monospace"};
        for (size_t g=0;g<3 && status==ASTER_OK;++g) {
            status=view_fonts_bind(v->fonts,fb_id,(AsterStringView){generics[g],strlen(generics[g])},
                true,400,VIEW_FONT_NORMAL,0);
        }
    }
    if (status==ASTER_OK) status=aster_graphics_create(a,config->backend,&v->graphics);
#if SVG_ENABLE && XML_ENABLE
    if(status==ASTER_OK)svg_canvas_install(v->graphics);
#endif
    if (status==ASTER_OK) status=css_document_style_acquire(document,&v->styles);
    if (status==ASTER_OK) status=view_web_fonts_create(v,config->font_download_bytes,&v->web_fonts);
    if (a->closed) status=ASTER_CLOSED;
    if(status==ASTER_OK){document->view_fonts_changed=fonts_changed;document->view_font_request=view_font_request;document->view_font_match=view_font_match;document->view_layout_pending=layout_pending;document->view_intersection=view_intersection;document->view_image_position=view_image_position;document->view_resize_box=resize_box;document->view_pixel_ratio=ratio;document->view_canvas_text=view_canvas_text;document->view_fragment=view_fragment;}
#if SVG_ENABLE
    if(status==ASTER_OK)document->view_svg_query=view_svg_query;
#endif
#if ENABLE_IFRAME
    if(status==ASTER_OK)view_iframe_install_hooks(v,config);
#endif
    if (status==ASTER_OK) { css_document_window_policy(v->styles,view_window_candidate,v);configure(v); document->view=v; document->view_motion_context=view_motion_context; document->view_style_damage=view_damage_style; document->view_range_change=view_range_change; document->view_control_value_change=view_control_value_change; document->view_content_change=view_content_change; document->view_tree_change=view_tree_change; document->view_widget=view_ui_request; document->view_validation=view_validation_notice; document->selection_paint=view_document_selection_changed; if(document->selection)view_document_selection_changed(v);document->view_selection=selection_changed; document->view_cache_image=view_cache_image;document->view_image_changed=view_image_changed; document->view_paint_changed=canvas_paint_changed; a->view=v; a->view_trim=view_compositor_trim; a->view_pump=view_scroll_pump; a->view_input=view_input; document->view_hit=hit_nodes; document->view_caret_point=view_caret_point; document->view_caret_geometry=caret_geometry; document->view_range_rects=view_range_rects; document->view_picker=view_show_picker; document->view_dialog_focus=view_dialog_focus; document->view_focus=view_focus; document->view_active=view_active; document->view_state=view_input_state; document->view_capture=view_capture; document->view_has_focus=view_has_focus; a->view_delay=view_scroll_delay; a->view_activity=view_frame_activity; document->view_cancel_events=view_scroll_events_clear; document->view_detach=detach_node; document->view_destroy=destroy_view; document->view_rect=query_rect; document->view_rect_cached=query_rect_cached; document->view_rects=query_rects; document->view_metrics=query_metrics;document->view_dimension=viewport_dimension;document->view_content_size=query_content_size; document->view_scroll_metrics=query_scroll;document->view_history_position=history_position; document->view_scroll_to=set_scroll; document->view_scroll=scroll_command; document->view_forget_scroll_requests=view_scroll_forget_requests; document->view_scrolling_element=scrolling_element; document->view_query_node=query_node;document->view_flush=flush_style; document->view_invalidate=invalidate_view; document->view_used_value=used_value;document->view_grid_used_value=view_grid_used_value;document->view_pseudo_used_value=pseudo_used_value; *out=v; }
    else aster_view_destroy(v);
    --a->callback_depth; if (a->closed) aster_close(a);
    return status;
}
AsterStatus aster_view_add_font_stream(AsterView *v,const AsterFontStream *stream,
                                       const AsterFontOptions *options,
                                       const AsterViewFontBinding *bindings,
                                       size_t binding_count)
{
    if (!stream) return ASTER_INVALID;
    if (!v || !v->text || !v->fonts || (binding_count && !bindings)) {
        if (stream->close) stream->close(stream->context);
        return ASTER_INVALID;
    }
    if (v->owner->closed) {
        if (stream->close) stream->close(stream->context);
        return ASTER_CLOSED;
    }
    for (size_t i=0;i<binding_count;++i) {
        if (bindings[i].style<ASTER_FONT_NORMAL || bindings[i].style>ASTER_FONT_OBLIQUE) {
            if (stream->close) stream->close(stream->context);
            return ASTER_INVALID;
        }
    }
    uint32_t font_id=UINT32_MAX;
    AsterStatus status=aster_text_add_font_stream(v->text,stream,options,&font_id);
    if (status!=ASTER_OK) {
        if (stream->close) stream->close(stream->context);
        return status;
    }
    if (!binding_count) {
        status=view_fonts_bind(v->fonts,font_id,(AsterStringView){"sans-serif",10},true,400,VIEW_FONT_NORMAL,0);
    } else {
        for (size_t i=0;i<binding_count && status==ASTER_OK;++i) {
            const char *fam=bindings[i].family && bindings[i].family[0] ? bindings[i].family : "sans-serif";
            bool gen=bindings[i].family && bindings[i].family[0] ? bindings[i].generic : true;
            status=view_fonts_bind(v->fonts,font_id,(AsterStringView){fam,strlen(fam)},gen,
                bindings[i].weight ? bindings[i].weight : 400,(ViewFontStyle)bindings[i].style,bindings[i].angle);
        }
    }
    if (status!=ASTER_OK) {
        (void)aster_text_remove_font(v->text,font_id);
        return status;
    }
    v->dirty=true;
    return ASTER_OK;
}
AsterStatus aster_view_destroy(AsterView *v)
{
    if (!v) return ASTER_OK;
    if (v->busy || v->dispatching || (v->ui && v->ui->first->synchronous)) return ASTER_BUSY;
    Aster *a=v->owner; view_ui_clear(v);view_scroll_events_clear(v); view_input_clear(v);
#if ENABLE_IFRAME
    view_iframe_destroy_all(v);
#endif
    if (v->ime_changed && v->last_ime.active) {
        AsterImeState inactive = {0};
        v->last_ime = inactive;
        ++a->callback_depth;
        v->ime_changed(v->ime_context, v, &inactive);
        --a->callback_depth;
    }
    if (a->view==v) { a->view=NULL; a->view_trim=NULL; a->view_pump=NULL; a->view_delay=NULL; a->view_activity=NULL; a->view_input=NULL; }
    v->document->view_cache_image=NULL;
    view_tree_clear(v); view_text_image_cache_clear(v); aster_node_release(v->last_overscan_dom); v->last_overscan_dom=NULL;
    view_layers_clear(&v->compositor); view_compositor_clear(&v->compositor); view_scroll_clear(v); view_background_resources_clear(v);
    if(v->document->view==v){v->document->view_fonts_changed=NULL;v->document->view_font_request=NULL;v->document->view_font_match=NULL;v->document->view_layout_pending=NULL;v->document->view_intersection=NULL;v->document->view_image_position=NULL;v->document->view_resize_box=NULL;v->document->view_pixel_ratio=0;v->document->view_canvas_text=NULL;v->document->view_fragment=NULL;}
    if (v->styles) { const CssComputeEnvironment environment={0}; css_document_style_configure(v->styles,&environment,NULL); }
#if SVG_ENABLE
    if(v->document->view==v)v->document->view_svg_query=NULL;
#endif
    if (v->document->view==v) { css_document_window_policy(v->styles,NULL,NULL); v->document->view=NULL;v->document->view_motion_context=NULL;v->document->view_style_damage=NULL;v->document->view_range_change=NULL;v->document->view_control_value_change=NULL;v->document->view_content_change=NULL;v->document->view_tree_change=NULL;v->document->view_widget=NULL;v->document->view_validation=NULL; v->document->view_selection=NULL;v->document->selection_paint=NULL; v->document->view_image_changed=NULL; v->document->view_paint_changed=NULL; v->document->view_hit=NULL;v->document->view_caret_point=NULL;v->document->view_caret_geometry=NULL;v->document->view_range_rects=NULL; v->document->view_picker=NULL; v->document->view_dialog_focus=NULL; v->document->view_focus=NULL; v->document->view_active=NULL; v->document->view_state=NULL; v->document->view_capture=NULL; v->document->view_has_focus=NULL; v->document->view_cancel_events=NULL; v->document->view_detach=NULL; v->document->view_destroy=NULL; v->document->view_rect=NULL; v->document->view_rect_cached=NULL; v->document->view_rects=NULL; v->document->view_metrics=NULL;v->document->view_dimension=NULL;v->document->view_content_size=NULL; v->document->view_scroll_metrics=NULL;v->document->view_history_position=NULL; v->document->view_scroll_to=NULL; v->document->view_scroll=NULL; v->document->view_forget_scroll_requests=NULL; v->document->view_scrolling_element=NULL; v->document->view_query_node=NULL;v->document->view_flush=NULL; v->document->view_invalidate=NULL; v->document->view_used_value=NULL;v->document->view_grid_used_value=NULL;v->document->view_pseudo_used_value=NULL; }
    view_web_fonts_destroy(v->web_fonts); view_fonts_destroy(v->fonts); aster_graphics_destroy(v->graphics); aster_text_destroy(v->text);
    aster_free(a,v); return ASTER_OK;
}
AsterStatus aster_view_resize(AsterView *v,uint32_t width,uint32_t height)
{
    return v ? aster_view_set_display(v,width,height,v->pixel_ratio) : ASTER_INVALID;
}
AsterStatus aster_view_set_display(AsterView *v,uint32_t width,uint32_t height,double ratio)
{
    uint32_t pw,ph;
    if (!v) return ASTER_INVALID;
    if (v->owner->closed) return ASTER_CLOSED;
    if (v->busy) return ASTER_BUSY;
    if (width==v->width && height==v->height && ratio==v->pixel_ratio) return ASTER_OK;
    if (!backing_size(width,height,ratio,&pw,&ph)) return ASTER_INVALID;
    view_layers_clear(&v->compositor);
    view_aster_cache_clear(&v->compositor);
    if (ratio!=v->pixel_ratio || v->compositor.configured_limit==ASTER_VIEW_CACHE_AUTO) {
        view_text_image_cache_clear(v);
        view_compositor_clear(&v->compositor);
        view_group_forget(&v->compositor);
    }
    v->document->view_pixel_ratio=v->pixel_ratio=ratio;
    v->width=width; v->height=height; v->pixel_width=pw; v->pixel_height=ph;cache_limits(v);
    v->retained_target=(AsterDrawTarget){0};
    v->awaiting_present=(AsterPixelRect){0}; v->present_regions.count=0;
    if (v->ui) v->ui->dirty=true;
    v->paint_dirty=true; view_damage_full(v); configure(v);aster_wake(v->owner);
    return ASTER_OK;
}
/* CSS events precede animation-frame callbacks. Their style sample can
 * enqueue events without consuming geometry needed only after callbacks. */
AsterStatus view_frame_styles(AsterView *v)
{
    if(v->scrolls && css_document_style_needs_update(v->styles))view_scroll_anchor_prepare(v);
    uint64_t now=aster_render_now_ns(v->owner);
    if(css_document_local_pending(v->styles)){
        AsterStatus status=css_document_style_flush_at(v->styles,now);
        if(status!=ASTER_OK){v->dirty=true;return status;}
    }
    if (css_document_style_needs_update(v->styles) && !view_text_style_stable(v)) {
        AsterStatus status=view_web_fonts_sync(v->web_fonts);
        for(unsigned pass=0;status==ASTER_OK;++pass){
            view_web_fonts_begin_pass(v->web_fonts,true);
            status=css_document_style_flush_at(v->styles,now);
            view_web_fonts_end_style(v->web_fonts);
            bool changed=view_web_fonts_needs_rebuild(v->web_fonts);
            if(changed)css_document_style_invalidate(v->styles);
            if(status!=ASTER_OK || !changed)break;
            if(pass==32){status=ASTER_LIMIT;break;}
        }
        v->dirty=true;
        if(status!=ASTER_OK)view_tree_clear(v);
        return status;
    }
    if(!aster_view_frame_due(v->owner))return ASTER_OK;
    CssMotionMask changed=0;bool structural=false;
    AsterStatus status=css_document_style_tick(v->styles,now,&changed,&structural);
    v->pending_motion|=changed;
    if(structural){
        if(!(v->motion_size_count && !v->motion_size_overflow && !css_document_style_needs_update(v->styles)))
            view_damage_full(v);
        v->dirty=true;
    }
    return status;
}
typedef struct {
    AsterNode *dom;
    AsterNode *parent_dom;
    uint8_t kind, pseudo;
    uint32_t occ;
    uint64_t style_ver;
    uint64_t content_sig;
    uint64_t stack_sig;
    AsterRect box_rect;
    CssAffine matrix;
    AsterPixelRect screen_rect;
    bool has_bounds, anim_active, is_svg, is_svg_unclipped, is_root_canvas, force_damage, matched;
} ViewDiffSnap;

static inline uint64_t diff_fnv_u64(uint64_t h, uint64_t v)
{
    for (unsigned k = 0; k < 8; ++k) {
        h ^= (v >> (k * 8)) & 0xffu;
        h *= 1099511628211ULL;
    }
    return h;
}

static inline uint64_t diff_fnv_double(uint64_t h, double d)
{
    int64_t q = isfinite(d) ? (int64_t)llround(d * 256.0) : INT64_MAX;
    return diff_fnv_u64(h, (uint64_t)q);
}

static uint64_t diff_style_ver(const AsterView *v, uint32_t i)
{
    const ViewNode *n = &v->nodes[i];
    uint64_t h = 14695981039346656037ULL;
    if (n->kind != VIEW_TEXT && !n->owned_style) {
        const NodeStyle *ns = n->node ? (const NodeStyle *)n->node->style_data : NULL;
        if (ns && n->pseudo) {
            for (const NodeStyle *p = ns->pseudos; p; p = p->pseudo_next)
                if (p->pseudo == n->pseudo) { ns = p; break; }
        }
        h = diff_fnv_u64(h, ns ? (ns->visual_version ? ns->visual_version : ns->computed_version) : 0);
    } else if (n->parent != UINT32_MAX) {
        const NodeStyle *pns = v->nodes[n->parent].node ? (const NodeStyle *)v->nodes[n->parent].node->style_data : NULL;
        h = diff_fnv_u64(h, pns ? (pns->visual_version ? pns->visual_version : pns->computed_version) : 0);
    }
    if (n->style) {
        AsterColor fg = view_paint_color(n->style, CSS_COLOR);
        uint32_t fg_u = ((uint32_t)fg.r) | ((uint32_t)fg.g << 8) | ((uint32_t)fg.b << 16) | ((uint32_t)fg.a << 24);
        h = diff_fnv_u64(h, fg_u);
        h = diff_fnv_u64(h, n->style->values[CSS_VISIBILITY].keyword);
    }
    return h;
}

static uint64_t diff_content_sig(const AsterView *v, uint32_t i, bool *force_damage)
{
    const ViewNode *n = &v->nodes[i];
    AsterNode *dom = n->node;
    uint64_t h = 14695981039346656037ULL;
    if (!dom) return h;
    h = diff_fnv_u64(h, dom->attribute_revision);
    if (n->kind == VIEW_TEXT) {
        h = diff_fnv_u64(h, dom->data.length);
        const uint8_t *p = (const uint8_t *)dom->data.data;
        for (size_t k = 0; k < dom->data.length; ++k) {
            h ^= p[k];
            h *= 1099511628211ULL;
        }
    } else {
        if (dom_is(dom, "img")) h = diff_fnv_u64(h, (uintptr_t)dom_image_bitmap(dom));
        if (dom_is(dom, "canvas") || dom_is(dom, "video") || n->control) *force_damage = true;
#if SVG_ENABLE
        if (view_svg(n)) {
            for (AsterNode *s = dom->first; s;) {
                h = diff_fnv_u64(h, (uintptr_t)s);
                h = diff_fnv_u64(h, s->attribute_revision);
                const NodeStyle *sns = (const NodeStyle *)s->style_data;
                h = diff_fnv_u64(h, sns ? sns->computed_version : 0);
                if (s->first) { s = s->first; continue; }
                while (s != dom && !s->next) s = s->parent;
                if (s == dom) break;
                s = s->next;
            }
        }
#endif
    }
    return h;
}

static void diff_compute_transforms_and_clips(const AsterView *v, CssAffine *mats, AsterRect *clips)
{
    size_t n = v->count;
    mats[0] = CSS_AFFINE_IDENTITY;
    clips[0] = (AsterRect){0, 0, (double)v->width, (double)v->height};
    for (size_t i = 1; i < n; ++i) {
        const ViewNode *vn = &v->nodes[i];
        uint32_t ep = view_effect_parent(v, (uint32_t)i);
        CssAffine pm = (ep < i) ? mats[ep] : CSS_AFFINE_IDENTITY;
        AsterRect pc = (ep < i) ? clips[ep] : clips[0];
        if (ep < i) {
            double sx = 0, sy = 0;
            view_scroll_offset(v, ep, &sx, &sy);
            if (sx != 0 || sy != 0) pm = css_affine_multiply(pm, (CssAffine){1, 0, 0, 1, -sx, -sy});
            if (ep > 0 && view_clips(v, ep, 0) && view_clips(v, ep, 1)) {
                const ViewNode *en = &v->nodes[ep];
                AsterRect cr = view_padding_rect(en);
                AsterRect sc = view_matrix_rect(mats[ep], cr);
                double l = fmax(pc.x, sc.x), t = fmax(pc.y, sc.y);
                double r = fmin(pc.x + pc.width, sc.x + sc.width), b = fmin(pc.y + pc.height, sc.y + sc.height);
                pc = (r > l && b > t) ? (AsterRect){l, t, r - l, b - t} : (AsterRect){0};
            }
        }
        CssAffine m = pm;
        if (vn->transform) m = css_affine_multiply(m, *vn->transform);
        mats[i] = m;
        clips[i] = pc;
    }
}

static AsterPixelRect diff_fast_screen_rect(const AsterView *v, uint32_t i, CssAffine m, AsterRect clip, bool *ok)
{
    const ViewNode *n = &v->nodes[i];
    if (!n->has_bounds || clip.width <= 0 || clip.height <= 0) return (AsterPixelRect){0};
    AsterRect local = view_shadow_bounds(n, view_outline_bounds(n, n->bounds));
    AsterRect sr = view_matrix_rect(m, local);
    if (!isfinite(sr.x) || !isfinite(sr.y) || !isfinite(sr.width) || !isfinite(sr.height)) { *ok = false; return (AsterPixelRect){0}; }
    double l = fmax(sr.x, clip.x), t = fmax(sr.y, clip.y);
    double r = fmin(sr.x + sr.width, clip.x + clip.width), b = fmin(sr.y + sr.height, clip.y + clip.height);
    if (r <= l || b <= t) return (AsterPixelRect){0};
    double x = fmax(0.0, floor(l * v->pixel_ratio) - 2.0);
    double y = fmax(0.0, floor(t * v->pixel_ratio) - 2.0);
    double x2 = fmin((double)v->pixel_width, ceil(r * v->pixel_ratio) + 2.0);
    double y2 = fmin((double)v->pixel_height, ceil(b * v->pixel_ratio) + 2.0);
    if (x2 <= x || y2 <= y) return (AsterPixelRect){0};
    return (AsterPixelRect){(uint32_t)x, (uint32_t)y, (uint32_t)(x2 - x), (uint32_t)(y2 - y)};
}

static uint64_t diff_stack_sig(const AsterView *v, uint32_t i, AsterRect clip)
{
    const ViewNode *n = &v->nodes[i];
    uint64_t h = 14695981039346656037ULL;
    AsterNode *sc = n->stack_context < v->count ? v->nodes[n->stack_context].node : NULL;
    h = diff_fnv_u64(h, (uintptr_t)sc);
    h = diff_fnv_u64(h, (uintptr_t)(n->node ? n->node->prev : NULL));
    if (n->style) {
        h = diff_fnv_u64(h, n->style->values[CSS_Z_INDEX].keyword);
        h = diff_fnv_double(h, n->style->values[CSS_Z_INDEX].data.number);
        h = diff_fnv_double(h, n->style->values[CSS_OPACITY].data.number);
        h = diff_fnv_u64(h, n->style->values[CSS_VISIBILITY].keyword);
    }
    h = diff_fnv_double(h, clip.x);
    h = diff_fnv_double(h, clip.y);
    h = diff_fnv_double(h, clip.width);
    h = diff_fnv_double(h, clip.height);
    for (unsigned s = 0; s < 4; ++s) h = diff_fnv_double(h, (double)n->box.scrollbar[s]);
    return h;
}

static inline uint64_t diff_key_hash(AsterNode *dom, uint8_t kind, uint8_t pseudo, uint32_t occ)
{
    uint64_t h = 14695981039346656037ULL;
    h = diff_fnv_u64(h, (uintptr_t)dom);
    h = diff_fnv_u64(h, ((uint64_t)kind) | ((uint64_t)pseudo << 8) | ((uint64_t)occ << 16));
    return h;
}

static uint32_t diff_table_lookup(const ViewDiffSnap *snaps, const uint32_t *ht, size_t mask,
                                  AsterNode *dom, uint8_t kind, uint8_t pseudo, uint32_t occ)
{
    size_t slot = (size_t)diff_key_hash(dom, kind, pseudo, occ) & mask;
    for (;;) {
        uint32_t idx = ht[slot];
        if (idx == UINT32_MAX) return UINT32_MAX;
        const ViewDiffSnap *s = &snaps[idx];
        if (s->dom == dom && s->kind == kind && s->pseudo == pseudo && s->occ == occ) return idx;
        slot = (slot + 1) & mask;
    }
}

static void diff_snap_free(Aster *owner, ViewDiffSnap *snaps, size_t count, uint32_t *ht)
{
    if (snaps) {
        for (size_t i = 0; i < count; ++i) {
            if (snaps[i].dom) aster_node_release(snaps[i].dom);
        }
        aster_free(owner, snaps);
    }
    aster_free(owner, ht);
}

static bool diff_snap_capture(AsterView *v, ViewDiffSnap **out_snaps, size_t *out_count,
                              uint32_t **out_ht, size_t *out_mask)
{
    *out_snaps = NULL; *out_count = 0; *out_ht = NULL; *out_mask = 0;
    size_t n = v->count;
    size_t cap = 64;
    while (cap < n * 2 + 16) cap <<= 1;
    ViewDiffSnap *snaps = aster_allocate(v->owner, n * sizeof(*snaps));
    uint32_t *ht = aster_allocate(v->owner, cap * sizeof(*ht));
    CssAffine *mats = aster_allocate(v->owner, n * sizeof(*mats));
    AsterRect *clips = aster_allocate(v->owner, n * sizeof(*clips));
    if (!snaps || !ht || !mats || !clips) {
        aster_free(v->owner, snaps); aster_free(v->owner, ht);
        aster_free(v->owner, mats); aster_free(v->owner, clips);
        return false;
    }
    memset(snaps, 0, n * sizeof(*snaps));
    for (size_t i = 0; i < cap; ++i) ht[i] = UINT32_MAX;
    diff_compute_transforms_and_clips(v, mats, clips);
    size_t mask = cap - 1;
    bool ok = true;
    for (size_t i = 1; i < n; ++i) {
        const ViewNode *vn = &v->nodes[i];
        ViewDiffSnap *s = &snaps[i];
        s->dom = vn->node;
        if (s->dom) {
            if (aster_node_retain(s->dom) != ASTER_OK) { s->dom = NULL; ok = false; break; }
        }
        s->parent_dom = vn->parent < n ? v->nodes[vn->parent].node : NULL;
        s->kind = (uint8_t)vn->kind;
        s->pseudo = (uint8_t)vn->pseudo;
        s->has_bounds = vn->has_bounds;
        s->anim_active = vn->style && vn->style->animation_active != 0;
        s->is_svg = view_svg(vn);
        s->is_svg_unclipped = s->is_svg && !(view_clips(v, (uint32_t)i, 0) && view_clips(v, (uint32_t)i, 1));
        s->is_root_canvas = !vn->pseudo && vn->node && dom_name_in(vn->node, "html body");
        s->style_ver = diff_style_ver(v, (uint32_t)i);
        s->content_sig = diff_content_sig(v, (uint32_t)i, &s->force_damage);
        s->stack_sig = diff_stack_sig(v, (uint32_t)i, clips[i]);
        s->box_rect = (AsterRect){vn->x, vn->y, view_box_border_width(&vn->box), view_box_border_height(&vn->box)};
        s->matrix = mats[i];
        s->screen_rect = diff_fast_screen_rect(v, (uint32_t)i, mats[i], clips[i], &ok);
        if (!ok) break;
        uint32_t occ = 0;
        while (diff_table_lookup(snaps, ht, mask, s->dom, s->kind, s->pseudo, occ) != UINT32_MAX) ++occ;
        s->occ = occ;
        size_t slot = (size_t)diff_key_hash(s->dom, s->kind, s->pseudo, occ) & mask;
        while (ht[slot] != UINT32_MAX) slot = (slot + 1) & mask;
        ht[slot] = (uint32_t)i;
    }
    aster_free(v->owner, mats);
    aster_free(v->owner, clips);
    if (!ok) { diff_snap_free(v->owner, snaps, n, ht); return false; }
    *out_snaps = snaps; *out_count = n; *out_ht = ht; *out_mask = mask;
    return true;
}

static bool diff_same_rect(AsterRect a, AsterRect b)
{
    return fabs(a.x - b.x) < 1e-4 && fabs(a.y - b.y) < 1e-4 &&
           fabs(a.width - b.width) < 1e-4 && fabs(a.height - b.height) < 1e-4;
}

static bool diff_same_matrix(CssAffine a, CssAffine b)
{
    return fabs(a.a - b.a) < 1e-5 && fabs(a.b - b.b) < 1e-5 &&
           fabs(a.c - b.c) < 1e-5 && fabs(a.d - b.d) < 1e-5 &&
           fabs(a.e - b.e) < 1e-4 && fabs(a.f - b.f) < 1e-4;
}

static void diff_snap_apply_damage(AsterView *v, ViewDiffSnap *snaps, size_t old_count,
                                   const uint32_t *ht, size_t mask, bool svg_dirty_all_before)
{
    CssAffine *mats = aster_allocate(v->owner, v->count * sizeof(*mats));
    AsterRect *clips = aster_allocate(v->owner, v->count * sizeof(*clips));
    if (!mats || !clips) {
        aster_free(v->owner, mats); aster_free(v->owner, clips);
        view_damage_full(v); return;
    }
    diff_compute_transforms_and_clips(v, mats, clips);
#if SVG_ENABLE
    bool svg_changed = svg_dirty_all_before || v->svg_dirty_all;
#else
    (void)svg_dirty_all_before;
#endif
    for (size_t j = 1; j < v->count && !v->damage_all; ++j) {
        const ViewNode *vn = &v->nodes[j];
        AsterNode *dom = vn->node;
        uint8_t kind = (uint8_t)vn->kind, pseudo = (uint8_t)vn->pseudo;
        uint32_t found = UINT32_MAX;
        for (uint32_t occ = 0;; ++occ) {
            uint32_t idx = diff_table_lookup(snaps, ht, mask, dom, kind, pseudo, occ);
            if (idx == UINT32_MAX) break;
            if (!snaps[idx].matched) { found = idx; break; }
        }
        if (found == UINT32_MAX) {
            if (!pseudo && dom && dom_name_in(dom, "html body")) { view_damage_full(v); break; }
#if SVG_ENABLE
            if (view_svg(vn)) svg_changed = true;
#endif
            view_damage_box(v, (uint32_t)j);
            continue;
        }
        ViewDiffSnap *s = &snaps[found];
        s->matched = true;
        AsterNode *parent_dom = vn->parent < v->count ? v->nodes[vn->parent].node : NULL;
        bool force = s->force_damage;
        bool anim = vn->style && vn->style->animation_active != 0;
        uint64_t style_ver = diff_style_ver(v, (uint32_t)j);
        uint64_t content_sig = diff_content_sig(v, (uint32_t)j, &force);
        uint64_t stack_sig = diff_stack_sig(v, (uint32_t)j, clips[j]);
        AsterRect box_rect = {vn->x, vn->y, view_box_border_width(&vn->box), view_box_border_height(&vn->box)};
        CssAffine matrix = mats[j];
        bool rect_ok = true;
        AsterPixelRect screen_rect = diff_fast_screen_rect(v, (uint32_t)j, matrix, clips[j], &rect_ok);
        if (!rect_ok) { view_damage_full(v); break; }
        bool changed = force || anim || s->anim_active ||
            parent_dom != s->parent_dom ||
            style_ver != s->style_ver ||
            content_sig != s->content_sig ||
            stack_sig != s->stack_sig ||
            vn->has_bounds != s->has_bounds ||
            !diff_same_rect(box_rect, s->box_rect) ||
            !diff_same_matrix(matrix, s->matrix) ||
            memcmp(&screen_rect, &s->screen_rect, sizeof(screen_rect)) != 0;
        if (changed) {
            if (s->is_root_canvas) { view_damage_full(v); break; }
            if (s->is_svg_unclipped) { view_damage_reason(v, "svg"); break; }
#if SVG_ENABLE
            if (s->is_svg || view_svg(vn)) svg_changed = true;
#endif
            view_damage_pixel_rect(v, s->screen_rect);
            view_damage_box(v, (uint32_t)j);
        }
    }
    for (size_t i = 1; i < old_count && !v->damage_all; ++i) {
        if (snaps[i].matched) continue;
        if (snaps[i].is_root_canvas) { view_damage_full(v); break; }
        if (snaps[i].is_svg_unclipped) { view_damage_reason(v, "svg"); break; }
#if SVG_ENABLE
        if (snaps[i].is_svg) svg_changed = true;
#endif
        view_damage_pixel_rect(v, snaps[i].screen_rect);
    }
#if SVG_ENABLE
    if (svg_changed && !v->damage_all) {
        /* A changed, added, or removed SVG may define or drop a fragment
         * (clipPath, gradient, symbol) referenced by another SVG viewport. */
        for (size_t j = 1; j < v->count && !v->damage_all; ++j) {
            if (view_svg(&v->nodes[j])) view_damage_box(v, (uint32_t)j);
        }
    }
#endif
    /* If any damaged rect overlaps a backdrop-filter node, damage that backdrop
     * node too so frosted glass stays consistent without forcing full-screen
     * repaints when unrelated regions change. */
    if (!v->damage_all && v->pending_regions.count > 0) {
        size_t base_cnt = v->pending_regions.count;
        for (size_t j = 1; j < v->count && !v->damage_all; ++j) {
            const ViewNode *vn = &v->nodes[j];
            if (!view_has_backdrop(vn)) continue;
            bool br_ok = true;
            AsterPixelRect br = diff_fast_screen_rect(v, (uint32_t)j, mats[j], clips[j], &br_ok);
            if (!br_ok) { view_damage_full(v); break; }
            if (!br.width || !br.height) continue;
            bool hit = false;
            for (size_t k = 0; k < base_cnt; ++k) {
                AsterPixelRect dr = v->pending_regions.rects[k];
                if (dr.x < br.x + br.width && dr.x + dr.width > br.x &&
                    dr.y < br.y + br.height && dr.y + dr.height > br.y) {
                    hit = true;
                    break;
                }
            }
            if (hit) view_damage_box(v, (uint32_t)j);
        }
    }
    aster_free(v->owner, mats);
    aster_free(v->owner, clips);
}

#if SVG_ENABLE
static bool svg_color_motion(const AsterView *v)
{
    return view_svg_has_color_motion(v);
}
#endif
static bool moved_affects_scroll(const AsterView *v)
{
    if(v->motion_clip || v->has_sticky || v->damage_all)return true;
    if(!v->scrolls && !v->has_user_scrollable)return false;
    for(size_t i=1;i<v->count;++i){
        if(!v->nodes[i].moved_damage)continue;
        for(uint32_t p=v->nodes[i].positioning_parent;p!=UINT32_MAX;p=v->nodes[p].positioning_parent){
            if(v->nodes[p].scroll || view_user_scrollable(v,p,0) || view_user_scrollable(v,p,1))return true;
            if(p && view_clips(v,p,0) && view_clips(v,p,1))break;
        }
    }
    return false;
}
AsterStatus aster_view_update(AsterView *v)
{
    if (!v) return ASTER_INVALID;
    Aster *a=v->owner; if (a->closed) return ASTER_CLOSED;
    if (v->busy) return ASTER_BUSY;
    uint64_t now=aster_render_now_ns(a);v->busy=true;++a->callback_depth;
    AsterStatus status=ASTER_OK;
    if(v->dirty || v->revision!=v->document->revision || css_document_local_pending(v->styles)){
        view_scroll_anchor_prepare(v);
        ++v->document->resize_generation;
    }
    if(css_document_local_pending(v->styles)){
        status=css_document_style_flush_at(v->styles,now);
        if(status!=ASTER_OK){v->dirty=true;goto done;}
    }
    if(!v->dirty && v->revision==v->document->revision){
        CssMotionMask changed;bool structural;status=css_document_style_tick(v->styles,now,&changed,&structural);
        changed|=v->pending_motion;v->pending_motion=0;
        if(changed || structural)++v->document->resize_generation;
        if(status==ASTER_OK && (structural || view_hidden_became_visible(v))){
            v->dirty=true;
            if(view_hidden_became_visible(v)){v->window_pending=true;v->paint_dirty=true;v->covered_revision=0;}
        }
        if(status==ASTER_OK && changed && !v->dirty){
#if SVG_ENABLE
            /* Update dirty or color-animating SVGs in place instead of rebuilding the whole scene. */
            if(v->svg_dirty || (v->has_svg && (changed & CSS_MOTION_COLOR_MASK) && svg_color_motion(v))){
                bool need_svg_update = v->svg_dirty;
                if (need_svg_update) status = view_svg_update(v);
                if (status == ASTER_OK && !view_svg_repaint_in_place(v, &status)) {
                    v->paint_dirty = true;
                }
            }
#endif
            if(v->has_owned_styles)for(size_t i=1;i<v->count;++i)if(v->nodes[i].owned_style){CssComputed *s=v->nodes[i].owned_style;const CssComputed *parent=v->nodes[v->nodes[i].parent].style;
                status=css_computed_make_writable(s);if(status!=ASTER_OK)break;
                CssComputedValue *values=css_computed_mutable_values(s);
                s->animation_active=parent->animation_active&s->animation_inherited;
                values[CSS_COLOR]=parent->values[CSS_COLOR];
                for(unsigned slot=3;slot<CSS_MOTION_WIDTH_SLOT;++slot)if(s->animation_currentcolor&(1u<<slot))values[css_motion_property(slot)]=values[CSS_COLOR];}
            bool need_scroll=(changed&2) && moved_affects_scroll(v);
            if(status==ASTER_OK && (changed&2))status=view_transforms(v,true);
#if SVG_ENABLE
            if(status==ASTER_OK && v->svg_dirty)status=view_svg_update(v);
#endif
            if(status==ASTER_OK && (changed&2)){
                if(!need_scroll){
                    v->scroll_layout_dirty=true;
                }else{
                    status=view_scroll_layout(v);
                    if(status==ASTER_OK)view_scrollbar_layout_changed(v);
                }
            }
            if(status==ASTER_OK && (changed&2)){
                view_hit_geometry_changed(v);
                if(view_window_refresh(v,0))v->window_pending=v->dirty=true;
            }
            if((changed&2) && v->picker)v->paint_dirty=true;
            if(status==ASTER_OK)status=view_paint_motion(v);
        }
        if(status!=ASTER_OK || !v->dirty)goto done;
    }
    bool handled=false;
    if(!v->window_pending && !v->image_layout_dirty &&
       (v->tree_op_count || v->dirty_subtree_count || v->dirty_boundary_count ||
        (v->changed_first && (v->attribute_change || v->motion_size_count)))) {
        static int aprof_env=-1;
        if(aprof_env<0)aprof_env=getenv("ASTER_ACC2D_PROF")!=NULL?1:0;
        bool aprof_rec=ASTER_PROF_CUR(v->owner)!=NULL;
        bool aprof_any=(aprof_env!=0) || aprof_rec;
        uint64_t at0=aprof_any?aster_now_ns(v->owner):0;
        status=view_apply_tree_ops(v,now,&handled);
        if(status!=ASTER_OK) { view_tree_clear(v); goto done; }
        uint64_t at_dt=aprof_any?(aster_now_ns(v->owner)-at0):0;
        if(aprof_env) {
            fprintf(stderr,"  [PROF:inc_patch] handled=%d ops=%u sub=%u bnd=%u txt=%d ms=%u dt=%.2fms\n",
                    (int)handled,v->tree_op_count,v->dirty_subtree_count,v->dirty_boundary_count,
                    (int)(v->changed_first!=0),v->motion_size_count,
                    at_dt/1e6);
        }
#if ASTER_INSPECTOR_ENABLE
        if(aprof_rec) {
            AsterFrameProf *fp=ASTER_PROF_CUR(v->owner);
            fp->inc_attempted=true;
            fp->inc_handled=handled;
            fp->inc_ops=v->tree_op_count;
            fp->inc_subtrees=v->dirty_subtree_count;
            fp->inc_boundaries=v->dirty_boundary_count;
            fp->inc_text_changed=(v->changed_first!=0);
            fp->inc_motion_sizes=v->motion_size_count;
            fp->inc_total_ns+=at_dt;
        }
#endif
        if(handled) {
            if(!view_window_refresh(v,0))goto done;
            v->window_pending=true;
        }
    }
    if(!handled && !v->window_pending && !v->image_layout_dirty)status=view_update_content(v,now,&handled);
    if(status!=ASTER_OK) { view_tree_clear(v); goto done; }
    if(handled){
        if(!view_window_refresh(v,0))goto done;
        v->window_pending=true;
    }
    /* Interaction can change paint without changing any box or text input.
     * Preserve their geometry and layouts through the style flush. */
    bool preserve=!v->window_pending && !v->image_layout_dirty && v->count && css_document_geometry_stable(v->styles) && v->revision==v->document->revision &&
        v->layout_environment==css_document_environment_revision(v->styles) &&
        v->layout_geometry==css_document_geometry_revision(v->styles) &&
        v->layout_width==v->width && v->layout_height==v->height;
    uint64_t geometry=css_document_geometry_revision(v->styles),font_revision=view_web_fonts_revision(v->web_fonts);
    if(preserve){
        status=view_web_fonts_sync(v->web_fonts);
        if(status==ASTER_OK)status=css_document_style_flush_at(v->styles,now);
        if(status!=ASTER_OK){view_tree_clear(v);goto done;}
        bool fonts_changed=font_revision!=view_web_fonts_revision(v->web_fonts);
        if(fonts_changed)css_document_style_invalidate(v->styles);
        preserve=css_document_geometry_stable(v->styles) && geometry==css_document_geometry_revision(v->styles) && !fonts_changed;
        if(view_hidden_became_visible(v)){
            v->window_pending=true;v->paint_dirty=true;v->covered_revision=0;
            preserve=false;
        }
        if(preserve){
            if(v->has_owned_styles)for(size_t i=1;i<v->count && status==ASTER_OK;++i)if(v->nodes[i].owned_style){
                CssComputed *s=v->nodes[i].owned_style;const CssComputed *parent=v->nodes[v->nodes[i].parent].style;
                status=css_computed_make_writable(s);if(status!=ASTER_OK)break;
                CssComputedValue *values=css_computed_mutable_values(s);
                values[CSS_COLOR]=parent->values[CSS_COLOR];
                values[CSS_VISIBILITY]=parent->values[CSS_VISIBILITY];
                values[CSS_POINTER_EVENTS]=parent->values[CSS_POINTER_EVENTS];
                s->animation_active=parent->animation_active&s->animation_inherited;
                for(unsigned slot=3;slot<CSS_MOTION_WIDTH_SLOT;++slot)if(s->animation_currentcolor&(1u<<slot))values[css_motion_property(slot)]=values[CSS_COLOR];
            }
            bool fast_paint=!v->paint_dirty && !view_effects_intersect_damage(v) &&
                !v->overscan_ready && !v->picker &&
#if SVG_ENABLE
                (!v->svg_dirty || (!v->svg_dirty_all && v->svg_draws)) &&
#endif
                css_document_paint_fast_only(v->styles);
            bool z_changed=fast_paint && css_document_paint_z_changed(v->styles);
            css_document_paint_fast_reset(v->styles);
            if(fast_paint && z_changed){
                size_t before_count=v->paint_count;
                ViewPaintItem *before_items=before_count ? aster_allocate(v->owner,before_count*sizeof(*before_items)) : NULL;
                if(before_items)memcpy(before_items,v->paint_items,before_count*sizeof(*before_items));
                status=view_paint_order(v);
                if(status==ASTER_OK){
                    if(!before_items || !view_paint_reorder_z(v,before_items,before_count))fast_paint=false;
                }
                aster_free(v->owner,before_items);
            }
            if(status==ASTER_OK && fast_paint){
                bool need_scroll=moved_affects_scroll(v);
                if(status==ASTER_OK)status=view_transforms(v,true);
#if SVG_ENABLE
                if(status==ASTER_OK && v->svg_dirty){
                    status=view_svg_update(v);
                    if(status==ASTER_OK && !view_svg_repaint_in_place(v,&status))v->paint_dirty=true;
                }
#endif
                if(status==ASTER_OK){
                    if(!need_scroll){
                        v->scroll_layout_dirty=true;
                    }else{
                        status=view_scroll_layout(v);
                        if(status==ASTER_OK)view_scrollbar_layout_changed(v);
                    }
                }
                if(status==ASTER_OK)view_hit_geometry_changed(v);
                if(status==ASTER_OK)status=view_paint_motion(v);
            }else if(status==ASTER_OK && v->dirty_boundary_count && !v->dirty_boundary_overflow && !v->paint_dirty){
                bool bnd_handled=false;
                status=view_apply_dirty_boundaries(v,&bnd_handled);
                if(status==ASTER_OK && !bnd_handled){
                    v->paint_dirty=true;
                    if(status==ASTER_OK)status=view_transforms(v,false);
#if SVG_ENABLE
                    if(status==ASTER_OK && v->svg_dirty)status=view_svg_update(v);
#endif
                    if(status==ASTER_OK)status=view_scroll_layout(v);
                    if(status==ASTER_OK)view_scrollbar_layout_changed(v);
                    if(status==ASTER_OK && !z_changed)status=view_paint_order(v);
                    if(status==ASTER_OK)view_hit_geometry_changed(v);
                    if(status==ASTER_OK)status=view_background_resources_sync(v);
                }
            }else if(status==ASTER_OK){
                v->paint_dirty=true;
                if(status==ASTER_OK)status=view_transforms(v,false);
#if SVG_ENABLE
                if(status==ASTER_OK && v->svg_dirty)status=view_svg_update(v);
#endif
                if(status==ASTER_OK)status=view_scroll_layout(v);
                if(status==ASTER_OK)view_scrollbar_layout_changed(v);
                if(status==ASTER_OK && !z_changed)status=view_paint_order(v);
                if(status==ASTER_OK)view_hit_geometry_changed(v);
                if(status==ASTER_OK)status=view_background_resources_sync(v);
            }
            if(status==ASTER_OK && view_window_refresh(v,0))v->window_pending=true;
            if(status!=ASTER_OK || !v->window_pending){if(status==ASTER_OK)v->dirty=false;goto done;}
        }
    }
    if(v->dirty_boundary_count && !v->dirty_boundary_overflow &&
       (!v->paint_dirty || (v->damage_all && v->damage_reason && !strcmp(v->damage_reason,"scroll")))){
        bool bnd_handled=false;
        status=view_apply_dirty_boundaries(v,&bnd_handled);
        if(status!=ASTER_OK){view_tree_clear(v);goto done;}
        if(bnd_handled){
            if(!view_window_refresh(v,0))goto done;
            v->window_pending=true;
        }
    }
    bool motion_reflowed=false;
    uint32_t reflow_boundaries[16];unsigned reflow_count=0;
    if(v->motion_size_count && !v->motion_size_overflow){
        status=view_motion_reflow(v,&motion_reflowed,reflow_boundaries,&reflow_count);
        if(status!=ASTER_OK){view_tree_clear(v);goto done;}
        if(motion_reflowed){
            v->revision=v->document->revision;
            v->layout_geometry=css_document_geometry_revision(v->styles);
            v->layout_existing_geometry=v->styles->existing_geometry_revision;
            v->layout_non_topo_geometry=v->styles->non_topo_geometry_revision;
            bool in_place=!v->paint_dirty;
            bool has_boundary_transform=false;
            for(unsigned m=0;m<reflow_count && in_place;++m){
                uint32_t b=reflow_boundaries[m];
                if(view_hidden_by_opacity(v,b))continue;
                for(uint32_t j=b;j<v->nodes[b].subtree_end;++j)
                    if(v->nodes[j].transform || view_has_transform(&v->nodes[j])){has_boundary_transform=true;break;}
                bool updated=false;
                status=view_paint_motion_slot(v,b,&updated);
                if(status==ASTER_OK && !updated && v->nodes[b].z_draw){
                    status=view_repaint_z_group(v,b);
                    if(status==ASTER_OK)updated=true;
                }
                if(status!=ASTER_OK){view_tree_clear(v);goto done;}
                if(!updated)in_place=false;
            }
            if(in_place){
                for(size_t i=1;i<v->count && status==ASTER_OK;++i)if(v->nodes[i].owned_style){
                    CssComputed *s=v->nodes[i].owned_style;const CssComputed *parent=v->nodes[v->nodes[i].parent].style;
                    status=css_computed_make_writable(s);if(status!=ASTER_OK)break;
                    CssComputedValue *values=css_computed_mutable_values(s);
                    s->animation_active=parent->animation_active&s->animation_inherited;
                    values[CSS_COLOR]=parent->values[CSS_COLOR];
                    for(unsigned slot=3;slot<CSS_MOTION_WIDTH_SLOT;++slot)if(s->animation_currentcolor&(1u<<slot))values[css_motion_property(slot)]=values[CSS_COLOR];
                }
#if SVG_ENABLE
                if(status==ASTER_OK && (v->svg_dirty || (v->has_svg && svg_color_motion(v))))v->paint_dirty=true;
#endif
                bool need_scroll=moved_affects_scroll(v);
                if(status==ASTER_OK)status=view_transforms(v,!has_boundary_transform);
#if SVG_ENABLE
                if(status==ASTER_OK && v->svg_dirty)status=view_svg_update(v);
#endif
                if(status==ASTER_OK){
                    if(!need_scroll){
                        v->scroll_layout_dirty=true;
                    }else{
                        status=view_scroll_layout(v);
                        if(status==ASTER_OK)view_scrollbar_layout_changed(v);
                    }
                }
                if(status==ASTER_OK)view_hit_geometry_changed(v);
                if(status==ASTER_OK)status=view_paint_motion(v);
            }else{
                v->paint_dirty=true;
                if(status==ASTER_OK)status=view_transforms(v,false);
                if(status==ASTER_OK)status=view_scroll_layout(v);
                if(status==ASTER_OK)view_scrollbar_layout_changed(v);
                if(status==ASTER_OK)status=view_paint_order(v);
                if(status==ASTER_OK)view_hit_geometry_changed(v);
            }
            if(status==ASTER_OK && view_window_refresh(v,0))v->window_pending=true;
            if(status!=ASTER_OK || !v->window_pending){if(status==ASTER_OK)v->dirty=false;goto done;}
        }
    }
    v->build_reason=!v->count?"initial-or-invalidated":v->layout_width!=v->width || v->layout_height!=v->height?"viewport":
        v->layout_environment!=css_document_environment_revision(v->styles)?"environment":
        v->covered_revision!=v->document->revision?"structure":"style-geometry";
    static int uprof_env=-1;
    if(uprof_env<0)uprof_env=getenv("ASTER_ACC2D_PROF")!=NULL?1:0;
    bool uprof_rec=ASTER_PROF_CUR(v->owner)!=NULL;
    bool uprof=(uprof_env!=0) || uprof_rec;
    uint64_t ut0=uprof?aster_now_ns(v->owner):0, ut_style=0, ut_tree=0, ut_layout=0, ut_post=0;
    ViewDiffSnap *diff_snaps=NULL; size_t diff_count=0, diff_mask=0; uint32_t *diff_ht=NULL;
    uint64_t diff_fonts=view_web_fonts_revision(v->web_fonts);
    bool can_diff=v->retained_target.pixels!=NULL && !v->damage_all && v->count>1 &&
        v->layout_width==v->width && v->layout_height==v->height &&
        v->layout_environment==css_document_environment_revision(v->styles) &&
        !v->filters && !v->ui && !v->document_highlight &&
        !v->has_sticky && !v->has_windows;
    if(can_diff) can_diff=diff_snap_capture(v,&diff_snaps,&diff_count,&diff_ht,&diff_mask);
#if SVG_ENABLE
    bool svg_dirty_all_before=v->svg_dirty_all;
#else
    bool svg_dirty_all_before=false;
#endif
    v->dirty=true;v->paint_dirty=true;
    if(can_diff)view_tree_clear_preserve_damage(v);
    else view_tree_clear(v);
    status=view_web_fonts_sync(v->web_fonts);
    /* Synchronous source fonts discovered by actual text or relative units
     * can change earlier computed metrics. Rebuild before exposing geometry;
     * the fixed 32-face capacity bounds convergence without recursive layout. */
    unsigned passes=0;
    for(unsigned pass=0;status==ASTER_OK;++pass){
        passes=pass+1;
        view_web_fonts_begin_pass(v->web_fonts,true);
        uint64_t ts=uprof?aster_now_ns(v->owner):0;
        status=css_document_style_flush_at(v->styles,now);
        if(uprof)ut_style+=aster_now_ns(v->owner)-ts;
        view_web_fonts_end_style(v->web_fonts);
        ts=uprof?aster_now_ns(v->owner):0;
        if(status==ASTER_OK)status=view_tree_build(v);
        if(uprof)ut_tree+=aster_now_ns(v->owner)-ts;
        ts=uprof?aster_now_ns(v->owner):0;
        if(status==ASTER_OK)status=view_layout(v);
        if(uprof)ut_layout+=aster_now_ns(v->owner)-ts;
        bool changed=view_web_fonts_needs_rebuild(v->web_fonts);
        if(status==ASTER_OK && css_document_has_containers(v->styles)){
            for(uint32_t i=1;i<v->count;++i){
                const ViewNode *n=&v->nodes[i];
                if(n->laid_out && view_node_real(n) && n->style &&
                   !css_computed_keyword(n->style,CSS_CONTAINER_TYPE,"normal"))
                    changed|=css_document_container_update(v->styles,n->node,n->box.content_width,n->box.content_height);
            }
        }
        if(changed)css_document_style_invalidate(v->styles);
        if(status==ASTER_OK && !changed && v->has_windows){
            status=view_transforms(v,false);
            if(status==ASTER_OK)status=view_scroll_layout(v);
            if(status==ASTER_OK)changed=view_window_refresh(v,0);
        }
        if(status!=ASTER_OK || !changed)break;
        if(pass==32){status=ASTER_LIMIT;break;}
        view_tree_clear(v);
    }
    if (a->closed) status=ASTER_CLOSED;
    uint64_t tp=uprof?aster_now_ns(v->owner):0;
    if (status==ASTER_OK) status=view_transforms(v,false);
#if SVG_ENABLE
    if(status==ASTER_OK && v->has_svg)status=view_svg_layout(v);
#endif
    if (status==ASTER_OK) status=view_scroll_layout(v);
    if (status==ASTER_OK) status=view_paint_order(v);
    if (status==ASTER_OK)view_hit_geometry_changed(v);
    if (status==ASTER_OK) status=view_background_resources_sync(v);
    if (uprof) ut_post=aster_now_ns(v->owner)-tp;
    if (can_diff) {
        if (status!=ASTER_OK || passes>1 || v->damage_all || v->filters ||
            v->ui || v->has_sticky || v->has_windows || view_web_fonts_revision(v->web_fonts)!=diff_fonts) {
            view_damage_full(v);
        } else {
            diff_snap_apply_damage(v,diff_snaps,diff_count,diff_ht,diff_mask,svg_dirty_all_before);
        }
        diff_snap_free(v->owner,diff_snaps,diff_count,diff_ht);
    }
    if (uprof && status==ASTER_OK) {
        uint64_t ut_total=aster_now_ns(v->owner)-ut0;
        if (uprof_env) {
            fprintf(stderr,"  [PROF:rebuild] reason=%s diff=%d dmg_all=%d drsn=%s nreg=%u img=%d cov=%llu/%llu | style=%.2fms tree=%.2fms layout=%.2fms post=%.2fms total=%.2fms\n",
                    v->build_reason?v->build_reason:"?", (int)can_diff, (int)v->damage_all,
                    v->damage_reason?v->damage_reason:"-", v->pending_regions.count, (int)v->image_layout_dirty,
                    (unsigned long long)v->covered_revision, (unsigned long long)v->document->revision,
                    ut_style/1e6, ut_tree/1e6, ut_layout/1e6, ut_post/1e6, ut_total/1e6);
        }
#if ASTER_INSPECTOR_ENABLE
        if (uprof_rec) {
            AsterFrameProf *fp=ASTER_PROF_CUR(v->owner);
            fp->rebuilt=true;
            fp->rebuild_can_diff=can_diff;
            fp->rebuild_img_dirty=v->image_layout_dirty;
            fp->rebuild_style_ns+=ut_style;
            fp->rebuild_tree_ns+=ut_tree;
            fp->rebuild_layout_ns+=ut_layout;
            fp->rebuild_post_ns+=ut_post;
            fp->rebuild_total_ns+=ut_total;
        }
#endif
    }
    if (status==ASTER_OK) { v->revision=v->document->revision;v->layout_environment=css_document_environment_revision(v->styles);v->layout_geometry=css_document_geometry_revision(v->styles);v->layout_existing_geometry=v->styles->existing_geometry_revision;v->layout_non_topo_geometry=v->styles->non_topo_geometry_revision;v->layout_width=v->width;v->layout_height=v->height; v->dirty=false; }
    else view_tree_clear(v);
done:
    if(status==ASTER_OK) { v->image_layout_dirty=false;v->window_pending=false;v->pending_motion=0; view_changes_clear(v); v->covered_revision=v->revision; }
    /* Scroll the final layout snapshot without re-entering style, layout or focus. */
    if(status==ASTER_OK && v->fragment_geometry_changed)status=view_fragment_adjust(v);
    if(status!=ASTER_OK)v->dirty=true;
    v->busy=false; --a->callback_depth; if (a->closed) aster_close(a);
    else if (status==ASTER_OK && v->focus) view_focus_fixup(v);
    return status;
}
AsterStatus aster_view_render(AsterView *v,AsterDrawTarget target)
{
    if (!v || target.width!=v->pixel_width || target.height!=v->pixel_height) return ASTER_INVALID;
    AsterStatus status=aster_view_update(v); if (status!=ASTER_OK) return status;
    Aster *a=v->owner; v->busy=true; ++a->callback_depth;
    status=aster_graphics_target(v->graphics,target);
    if(status==ASTER_OK)status=view_prepare_paint(v);
    if (status==ASTER_OK) { v->paint_dirty=false; status=view_render_region(v,(AsterPixelRect){0}); view_group_finish_frame(&v->compositor); }
    if (status==ASTER_OK && v->ui && target.pixels) {
        status=aster_graphics_sync_target_cpu(v->graphics);
        if (status==ASTER_OK) status=view_ui_paint(v,target);
    }
    if (status!=ASTER_OK) v->dirty=true;
    if (a->closed) status=ASTER_CLOSED;
    v->busy=false; --a->callback_depth; if (a->closed) aster_close(a);
    return status;
}
AsterRect view_client_bounds(const AsterView *v,uint32_t i)
{
    const ViewNode *n=&v->nodes[i];CssAffine m=view_client_matrix(v,(uint32_t)i);
    if((m.b==0 && m.c==0) || n->fragment_first==UINT32_MAX)return view_matrix_rect(m,n->bounds);
    bool area=false;for(uint32_t f=n->fragment_first;f!=UINT32_MAX;f=v->fragments[f].next){AsterRect r=view_matrix_rect(m,v->fragments[f].rect);if(r.width && r.height)area=true;}
    ViewNode bounds={0};for(uint32_t f=n->fragment_first;f!=UINT32_MAX;f=v->fragments[f].next){AsterRect r=view_matrix_rect(m,v->fragments[f].rect);if(area && (r.width || r.height))view_bounds_add(&bounds,r);}
    return bounds.has_bounds?bounds.bounds:view_matrix_rect(m,v->fragments[n->fragment_first].rect);
}
AsterStatus aster_view_node_rect(AsterView *v,AsterNode *node,AsterRect *out)
{
    if (!v || !node || !out || node->document!=v->document) return ASTER_INVALID;
    *out=(AsterRect){0}; AsterStatus status=view_update_for_box(v,node); if (status!=ASTER_OK) return status;
#if SVG_ENABLE
    if(view_svg_node_rect(v,node,out))return ASTER_OK;
#endif
    for (size_t i=0;i<v->count;++i) if (view_node_real(&v->nodes[i]) && v->nodes[i].node==node && v->nodes[i].has_bounds) {
        *out=view_client_bounds(v,(uint32_t)i);return ASTER_OK;
    }
    return ASTER_NOT_FOUND;
}
AsterStatus aster_view_node_rects(AsterView *v,AsterNode *node,AsterRectVisitor visit,void *context)
{
    if (!v || !node || !visit || node->document!=v->document) return ASTER_INVALID;
    AsterStatus status=view_update_for_box(v,node); if (status!=ASTER_OK) return status;
    Aster *owner=v->owner; ++owner->callback_depth; v->busy=true;
#if SVG_ENABLE
    AsterRect svg_rect;if(view_svg_node_rect(v,node,&svg_rect))status=visit(context,&svg_rect);
#endif
    for (size_t i=0;i<v->count && status==ASTER_OK;++i) if (view_node_real(&v->nodes[i]) && v->nodes[i].node==node) {
        for (uint32_t f=v->nodes[i].fragment_first;f!=UINT32_MAX && status==ASTER_OK && !owner->closed;f=v->fragments[f].next) { AsterRect rect=view_client_rect(v,(uint32_t)i,v->fragments[f].rect); status=visit(context,&rect); }
    }
    v->busy=false; --owner->callback_depth;
    if (owner->closed) { aster_close(owner); return ASTER_CLOSED; }
    return status;
}
void view_bounds_add(ViewNode *node,AsterRect r)
{
    if (!node->has_bounds) { node->bounds=r; node->has_bounds=true; return; }
    double right=fmax(node->bounds.x+node->bounds.width,r.x+r.width),bottom=fmax(node->bounds.y+node->bounds.height,r.y+r.height);
    node->bounds.x=fmin(node->bounds.x,r.x); node->bounds.y=fmin(node->bounds.y,r.y);
    node->bounds.width=right-node->bounds.x; node->bounds.height=bottom-node->bounds.y;
}
AsterStatus aster_view_set_accelerator(AsterView *v, const Aster2DAccelerator *accelerator)
{
    if (!v || !v->graphics) return ASTER_INVALID;
    return aster_graphics_set_accelerator(v->graphics, accelerator);
}
AsterStatus aster_view_set_gpu_device(AsterView *v, const AsterGpuDevice *device, bool take_ownership)
{
    if (!v || !v->graphics) return ASTER_INVALID;
    return aster_graphics_set_gpu_device(v->graphics, device, take_ownership);
}
AsterStatus aster_view_set_gpu_surface(AsterView *v, void *native_surface, uint32_t width, uint32_t height)
{
    if (!v || !v->graphics) return ASTER_INVALID;
    return aster_graphics_set_gpu_surface(v->graphics, native_surface, width, height);
}
AsterStatus aster_view_gpu_present(AsterView *v)
{
    if (!v || !v->graphics) return ASTER_INVALID;
    return aster_graphics_gpu_present(v->graphics);
}
AsterStatus aster_view_set_target_surface(AsterView *v, Aster2DSurface *surface)
{
    if (!v || !v->graphics) return ASTER_INVALID;
    return aster_graphics_target_surface(v->graphics, surface);
}
AsterStatus aster_view_swap_target_surface(AsterView *v, Aster2DSurface *surface)
{
    if (!v || !v->graphics || !surface || !surface->vaddr || (surface->stride_bytes % 4u) != 0u)
        return ASTER_INVALID;
    AsterStatus st = aster_graphics_target_surface(v->graphics, surface);
    if (st != ASTER_OK) return st;
    if (v->retained_target.pixels &&
        v->retained_target.width == surface->width &&
        v->retained_target.height == surface->height &&
        v->retained_target.stride_pixels == surface->stride_bytes / 4u) {
        v->retained_target.pixels = (uint32_t *)surface->vaddr;
    }
    return ASTER_OK;
}
AsterStatus aster_view_sync_target_cpu(AsterView *v)
{
    if (!v || !v->graphics) return ASTER_INVALID;
    return aster_graphics_sync_target_cpu(v->graphics);
}
AsterStatus aster_view_present_acc2d(AsterView *v, bool wait_vsync)
{
    if (!v || !v->graphics) return ASTER_INVALID;
    const AsterPixelRect *regions = NULL;
    size_t count = aster_view_present_regions(v, &regions);
    if (!count) return ASTER_OK;
    return aster_graphics_present(v->graphics, regions, count, wait_vsync);
}
AsterStatus aster_view_set_cursor(AsterView *v, const Aster2DCursorOp *op)
{
    if (!v || !v->graphics || !op) return ASTER_INVALID;
    return aster_graphics_set_cursor(v->graphics, op);
}
Aster2DStats aster_view_acc2d_stats(const AsterView *v)
{
    if (!v || !v->graphics) return (Aster2DStats){0};
    return aster_graphics_acc2d_stats(v->graphics);
}
