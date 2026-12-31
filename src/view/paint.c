/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "control.h"
#include "prof_internal.h"
#include "image.h"
#include "shadow.h"
#include "text_shadow.h"
#include "scrollbar.h"
#include "scroll_physics.h"
#include "backdrop.h"
#include "background_paint.h"
#include "../graphics/gfx_internal.h"
#include "../css/sparse_style.h"
#include "../css/background_geometry.h"
#include "../css/transition.h"
#include "../dom/canvas.h"
#include "media_internal.h"
#if SVG_ENABLE && XML_ENABLE
#include "../svg/image_style.h"
#include "../svg/render.h"
#endif
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
struct ViewMotionSlot {
    struct ViewMotionSlot *next;
    AsterDrawNode *slot;
    uint32_t node;
    uint32_t canvas;
};
struct ViewCanvasDraw {
    struct ViewCanvasDraw *next;
    AsterDrawNode *draw;
    AsterImage *image;
    uint32_t node;
    uint32_t width,height;
    bool dirty;
};
static uint32_t canvas_source(AsterView *);
bool view_hidden_by_opacity(const AsterView *v,uint32_t index)
{
    for(uint32_t i=index;i && i!=UINT32_MAX;i=v->nodes[i].parent){
        const CssComputed *s=v->nodes[i].style;
        if(s && s->values[CSS_OPACITY].data.number<=0 && !(s->animation_active&1))return true;
    }
    return false;
}
void view_corner_radii(const ViewNode *n,double out[4][2])
{
    double w=view_box_border_width(&n->box),h=view_box_border_height(&n->box),scale=1;
    for (unsigned i=0;i<4;++i) { out[i][0]=css_computed_length(n->style,(CssProperty)(CSS_BORDER_TOP_LEFT_RADIUS+i),w,0); out[i][1]=css_computed_length(n->style,(CssProperty)(CSS_BORDER_TOP_LEFT_RADIUS+i),h,1); }
    double sums[4]={out[0][0]+out[1][0],out[3][0]+out[2][0],out[0][1]+out[3][1],out[1][1]+out[2][1]};
    for (unsigned i=0;i<4;++i) if (sums[i]>0) scale=fmin(scale,(i<2 ? w : h)/sums[i]);
    for (unsigned i=0;i<4;++i) for (unsigned axis=0;axis<2;++axis) out[i][axis]*=scale;
}
size_t view_round_rect(AsterPathCommand *p,double x,double y,double w,double h,double r[4][2])
{
    const double k=.5522847498307936; size_t n=0;
    p[n++]=(AsterPathCommand){ASTER_MOVE,{(float)(x+r[0][0]),(float)y}};
    p[n++]=(AsterPathCommand){ASTER_LINE,{(float)(x+w-r[1][0]),(float)y}};
    p[n++]=(AsterPathCommand){ASTER_CUBIC,{(float)(x+w-r[1][0]*(1-k)),(float)y,(float)(x+w),(float)(y+r[1][1]*(1-k)),(float)(x+w),(float)(y+r[1][1])}};
    p[n++]=(AsterPathCommand){ASTER_LINE,{(float)(x+w),(float)(y+h-r[2][1])}};
    p[n++]=(AsterPathCommand){ASTER_CUBIC,{(float)(x+w),(float)(y+h-r[2][1]*(1-k)),(float)(x+w-r[2][0]*(1-k)),(float)(y+h),(float)(x+w-r[2][0]),(float)(y+h)}};
    p[n++]=(AsterPathCommand){ASTER_LINE,{(float)(x+r[3][0]),(float)(y+h)}};
    p[n++]=(AsterPathCommand){ASTER_CUBIC,{(float)(x+r[3][0]*(1-k)),(float)(y+h),(float)x,(float)(y+h-r[3][1]*(1-k)),(float)x,(float)(y+h-r[3][1])}};
    p[n++]=(AsterPathCommand){ASTER_LINE,{(float)x,(float)(y+r[0][1])}};
    p[n++]=(AsterPathCommand){ASTER_CUBIC,{(float)x,(float)(y+r[0][1]*(1-k)),(float)(x+r[0][0]*(1-k)),(float)y,(float)(x+r[0][0]),(float)y}};
    p[n++]=(AsterPathCommand){ASTER_CLOSE,{0}}; return n;
}
static AsterStatus path(AsterView *v,const AsterPathCommand *commands,size_t count,AsterPath **out)
{
    AsterStatus status=aster_path_create(v->graphics,out);
    if (status==ASTER_OK) status=aster_path_set(*out,commands,count);
    return status;
}
static AsterStatus fill(AsterView *v,AsterDrawNode *parent,AsterPath *p,uint32_t index,CssProperty property,AsterFillRule rule,uint8_t border_mask)
{
    const CssComputed *s=v->nodes[index].style;AsterColor c=view_paint_color(s,property);
    bool active=border_mask?(border_mask&(s->animation_active>>4))!=0:view_paint_color_active(s,property);
    if(!c.a && !active)return ASTER_OK;
    AsterPathStyle style={.fill={.kind=ASTER_BRUSH_SOLID,.color=c},.rule=rule}; AsterDrawNode *node;
    AsterStatus status=aster_draw_path(v->graphics,p,&style,&node);
    if(status==ASTER_OK)status=aster_draw_append(parent,node);
    return status==ASTER_OK?view_paint_bind_fill(v,node,index,property,border_mask):status;
}
/* Geometry-only box paint. Opacity belongs to the stacking context; clipping
 * and scroll offsets belong to each submitted leaf's containing-block chain. */
static AsterStatus box(AsterView *v,ViewNode *n,uint32_t index,AsterDrawNode *parent,bool background,unsigned edges,const ViewBackgroundSlice *slice,double joined_width)
{
    if(!css_computed_keyword(n->style,CSS_VISIBILITY,"visible"))return ASTER_OK;
    bool native_choice=view_choice_native(n);
    if(native_choice)background=false;
    bool borders=false,mixed=false,styled=false; AsterColor border_color={0};uint8_t border_mask=0;CssProperty border_property=CSS_BORDER_TOP_COLOR;
    if(!native_choice)for (unsigned i=0;i<4;++i) if (n->box.border[i]>0) {
        AsterColor candidate=view_paint_color(n->style,(CssProperty)(CSS_BORDER_TOP_COLOR+i));
        styled|=!css_computed_keyword(n->style,(CssProperty)(CSS_BORDER_TOP_STYLE+i),"solid");
        if (borders && memcmp(&border_color,&candidate,sizeof(candidate))) mixed=true;
        border_color=candidate; borders=true;border_mask|=(uint8_t)(1u<<i);border_property=(CssProperty)(CSS_BORDER_TOP_COLOR+i);
    }
    bool background_visible=background && (view_paint_color(n->style,CSS_BACKGROUND_COLOR).a || view_background_dynamic(n) || view_background_images(n->style));
    uint8_t shadow_mask=(!slice && !v->filter_root && edges==(VIEW_EDGE_LEFT|VIEW_EDGE_RIGHT)) ? view_shadow_dynamic_mask(n) : 0;
    if(!borders && !background_visible && !view_shadow_present(n) && !shadow_mask)return ASTER_OK;
    double r[4][2]; view_corner_radii(n,r);
    double width=view_box_border_width(&n->box),height=view_box_border_height(&n->box);
    if(native_choice && !r[0][0] && !r[0][1] && !r[1][0] && !r[1][1] && !r[2][0] && !r[2][1] && !r[3][0] && !r[3][1]){
        double nr=view_choice_native_radius(n,width,height);
        for(unsigned i=0;i<4;++i)r[i][0]=r[i][1]=nr;
    }
    if (!(edges&1)) { r[0][0]=r[0][1]=r[3][0]=r[3][1]=0; }
    if (!(edges&2)) { r[1][0]=r[1][1]=r[2][0]=r[2][1]=0; }
    bool bg_anim=view_paint_color_active(n->style,CSS_BACKGROUND_COLOR) || (n->style->animation_inherited&8u);
    bool opaque_background=background && !slice && view_background_border_clip(n->style) && view_paint_color(n->style,CSS_BACKGROUND_COLOR).a==255 && !bg_anim;
    AsterDrawNode *outset_slot=NULL,*inset_slot=NULL;
    AsterStatus status=ASTER_OK;
    if(shadow_mask & 2u){
        status=aster_draw_group(v->graphics,&outset_slot);
        if(status==ASTER_OK)status=aster_draw_append(parent,outset_slot);
    }
    if(status==ASTER_OK)status=view_shadow_paint(v,n,index,outset_slot?outset_slot:parent,r,false,opaque_background,edges);
    if(status==ASTER_OK && background && background_visible)status=slice?view_background_fragment(v,n,index,parent,slice->offset,joined_width):view_background_paint(v,n,index,parent,r,false);
    if(status==ASTER_OK && (shadow_mask & 1u)){
        status=aster_draw_group(v->graphics,&inset_slot);
        if(status==ASTER_OK)status=aster_draw_append(parent,inset_slot);
    }
    if(status==ASTER_OK && shadow_mask)status=view_shadow_bind_slot(v,index,outset_slot,inset_slot,background);
    if(status==ASTER_OK)status=view_shadow_paint(v,n,index,inset_slot?inset_slot:parent,r,true,opaque_background,edges);
    if(status==ASTER_OK && (styled || mixed))return view_styled_border(v,n,index,parent,r);
    if (status==ASTER_OK && borders) {
        AsterPathCommand commands[20];
        size_t count=view_round_rect(commands,n->x,n->y,width,height,r);
        double inner[4][2]; const unsigned horizontal[]={VIEW_LEFT,VIEW_RIGHT,VIEW_RIGHT,VIEW_LEFT},vertical[]={VIEW_TOP,VIEW_TOP,VIEW_BOTTOM,VIEW_BOTTOM};
        for (unsigned i=0;i<4;++i) { inner[i][0]=fmax(0,r[i][0]-n->box.border[horizontal[i]]); inner[i][1]=fmax(0,r[i][1]-n->box.border[vertical[i]]); }
        count+=view_round_rect(commands+count,n->x+n->box.border[VIEW_LEFT],n->y+n->box.border[VIEW_TOP],
            fmax(0,width-n->box.border[VIEW_LEFT]-n->box.border[VIEW_RIGHT]),fmax(0,height-n->box.border[VIEW_TOP]-n->box.border[VIEW_BOTTOM]),inner);
        AsterPath *ring=NULL;status=path(v,commands,count,&ring);
        if(status==ASTER_OK)status=fill(v,parent,ring,index,border_property,ASTER_FILL_EVENODD,border_mask);
    }
    return status;
}
static AsterStatus inline_boxes(AsterView *v,ViewNode *node,uint32_t index,AsterDrawNode *parent)
{
    bool visible=view_paint_color(node->style,CSS_BACKGROUND_COLOR).a!=0 || view_background_dynamic(node) || view_shadow_present(node) || view_background_images(node->style);
    for (unsigned side=0;side<4;++side) visible|=node->box.border[side]>0;
    if (!visible) return ASTER_OK;
    ViewBackgroundSlices slices;AsterStatus status=view_background_slices(v,node,&slices);if(status!=ASTER_OK)return status;
    const CssComputed *parent_style=node->parent!=UINT32_MAX?v->nodes[node->parent].style:NULL;
    bool rtl=parent_style && css_computed_keyword(parent_style,CSS_DIRECTION,"rtl");
    for (size_t i=0;i<slices.count && status==ASTER_OK;++i) {
        const ViewBackgroundSlice *slice=slices.items+i;const ViewFragment *fragment=&v->fragments[slice->fragment];
        ViewNode piece=*node; piece.x=fragment->rect.x; piece.y=fragment->rect.y;
        unsigned edges=node->inline_box ? fragment->edges :
            (i==(rtl ? slices.count-1 : 0) ? VIEW_EDGE_LEFT : 0u)|(i==(rtl ? 0 : slices.count-1) ? VIEW_EDGE_RIGHT : 0u);
        if (!(edges&1)) piece.box.border[VIEW_LEFT]=piece.box.padding[VIEW_LEFT]=0;
        if (!(edges&2)) piece.box.border[VIEW_RIGHT]=piece.box.padding[VIEW_RIGHT]=0;
        piece.box.content_width=fmax(0,fragment->rect.width-piece.box.border[VIEW_LEFT]-piece.box.border[VIEW_RIGHT]-piece.box.padding[VIEW_LEFT]-piece.box.padding[VIEW_RIGHT]);
        piece.box.content_height=fmax(0,fragment->rect.height-piece.box.border[VIEW_TOP]-piece.box.border[VIEW_BOTTOM]-piece.box.padding[VIEW_TOP]-piece.box.padding[VIEW_BOTTOM]);
        AsterDrawNode *target=parent;double edge;bool cut_rtl;
        if(view_ellipsis_cut(v,node,fragment->line,&edge,&cut_rtl)){
            AsterRect bounds=view_shadow_bounds(node,fragment->rect);
            double left=bounds.x,right=left+bounds.width;
            if(cut_rtl)left=fmax(left,edge);else right=fmin(right,edge);
            if(right<=left)continue;
            if(left>bounds.x || right<bounds.x+bounds.width){
                double radii[4][2]={{0}};AsterPathCommand commands[10];AsterPath *clip=NULL;
                size_t count=view_round_rect(commands,left,bounds.y,right-left,bounds.height,radii);
                status=path(v,commands,count,&clip);
                if(status==ASTER_OK)status=aster_draw_group(v->graphics,&target);
                if(status==ASTER_OK)status=aster_draw_append(parent,target);
                if(status==ASTER_OK)status=aster_draw_clip(target,clip,ASTER_FILL_NONZERO);
                if(status!=ASTER_OK)break;
            }
        }
        status=box(v,&piece,index,target,true,edges,slice,slices.width);
    }
    aster_free(v->owner,slices.items);return status;
}
void view_paint_clear(AsterView *v)
{
    view_layers_unbind(&v->compositor);
    view_group_forget(&v->compositor);
    view_aster_cache_scene_cleared(&v->compositor);
    view_layer_comp_scene_cleared(&v->compositor);
    v->animated_outline_stroke=false;
    view_range_draws_clear(v);
    v->overscan_ready=v->has_raster_ports=false;
    v->strip_root=0;
    v->persp_root=0;
    v->strip_count=v->static_count=0;
    v->has_standalone_cards=false;
    for(size_t i=0;i<v->count;++i){
        ViewNode *n=&v->nodes[i];
        n->raster_port=n->clip_dependent=n->linear_clip_dependent=false;
        n->z_draw=NULL;
        n->static_draw=NULL;
    }
    ++v->paint_generation;
    aster_graphics_clear_scene(v->graphics);
    view_background_clear(v);
#if SVG_ENABLE
    view_svg_paint_clear(v);
#endif
    v->motion_clip=v->paint_clipped=false;view_paint_colors_clear(v);view_shadow_clear(v);view_text_shadow_clear(v);
    while(v->motion_slots){struct ViewMotionSlot *next=v->motion_slots->next;aster_free(v->owner,v->motion_slots);v->motion_slots=next;}
    while(v->canvas_draws){struct ViewCanvasDraw *next=v->canvas_draws->next;aster_free(v->owner,v->canvas_draws);v->canvas_draws=next;}
    v->canvas_dirty=false;
    while(v->scroll_draws){ViewScrollDraw *next=v->scroll_draws->next;aster_free(v->owner,v->scroll_draws);v->scroll_draws=next;}
    view_filter_clear(v);v->backdrop_painted=false;v->effect_bounds=(ViewEffectBounds){0};
}
#if ASTER_CSS3D_ENABLE
typedef struct {
    uint32_t node,item_begin,item_end,order;
    bool is_slice;
    double z_depth,h[9];
    AsterRect box;
} ViewPlane3D;
extern bool view_is_3d_context_root(const AsterView *,uint32_t);
extern bool view_node_has_3d_local(const AsterView *,uint32_t);
extern bool view_node_3d_plane(const AsterView *,uint32_t,double out_h[9],AsterRect *,double *,bool *);
extern bool view_node_backface_hidden(const AsterView *,uint32_t);
extern AsterStatus view_collect_3d_planes(const AsterView *,uint32_t,bool,ViewPlane3D **,size_t *);
#endif
static AsterStatus transform_draw(AsterDrawNode *draw,CssAffine matrix);
static AsterStatus apply_scroll_fx_node(AsterView *v,uint32_t idx,AsterDrawNode *draw,bool is_opacity)
{
    CssAffine extra=CSS_AFFINE_IDENTITY;
    double fx_op=1.0;
    (void)view_scroll_effect_eval(v,idx,&extra,&fx_op);
    if(is_opacity){
        double base_op=v->nodes[idx].style ? v->nodes[idx].style->values[CSS_OPACITY].data.number : 1.0;
        double a=fmax(0.0,fmin(1.0,base_op*fx_op));
        return aster_draw_opacity(draw,(uint8_t)lround(a*255.0));
    }
    double tx=0.0,ty=0.0;
    if(view_scroll_trailing_offset(v,idx,&tx,&ty)){
        extra.e+=tx;
        extra.f+=ty;
    }
    return transform_draw(draw,extra);
}
AsterStatus view_paint_scroll(AsterView *v,uint32_t index)
{
    view_sticky_scroll(v,index);
    view_damage_scroll(v,index);
    double x,y;view_scroll_visual_offset(v,index,&x,&y);
    if(view_effects_intersect_damage(v) || v->picker){v->overscan_node=0;v->paint_dirty=true;return ASTER_OK;}
    if(v->paint_clipped){
        bool covered=v->overscan_ready && v->overscan_node==index && x==v->overscan_x &&
            fabs(y-v->overscan_y)<=v->overscan_pixels;
        if(!covered){
            v->overscan_node=0;
            if(v->overscan_pixels && index && !v->nodes[index].control && view_clips(v,index,0) && view_clips(v,index,1)){
                CssAffine m=view_client_matrix(v,index);
                if(m.a==1 && m.d==1 && !m.b && !m.c){
                    v->overscan_node=index;
                    AsterNode *dom=v->nodes[index].node;
                    if(dom && dom!=v->last_overscan_dom && aster_node_retain(dom)==ASTER_OK){
                        aster_node_release(v->last_overscan_dom);
                        v->last_overscan_dom=dom;
                    }
                }
            }
            v->paint_dirty=true;return ASTER_OK;
        }
    }
    for(ViewScrollDraw *r=v->scroll_draws;r;r=r->next){
        if(r->kind==1 && view_sticky_tracks(v,r->node,index)){
            AsterStatus status=transform_draw(r->draw,view_visual_matrix(v,r->node));
            if(status!=ASTER_OK)return status;
        }
        if(r->kind==5 || r->kind==6){
            AsterStatus status=apply_scroll_fx_node(v,r->node,r->draw,r->kind==6);
            if(status!=ASTER_OK)return status;
        }
        if(r->node==index && (!r->kind || r->kind==3 || r->kind==4)){
        AsterStatus status=r->kind?view_scrollbar_transform(v,index,r->kind-3,r->draw):
            aster_draw_transform(r->draw,(AsterTransform){1,0,0,1,(float)-x,(float)-y});if(status!=ASTER_OK)return status;}
    }
    AsterStatus status=view_background_motion(v);
    if(status==ASTER_OK && v->strip_count)status=view_strip_update_window(v);
    return status;
}
static AsterStatus record(AsterView *v,AsterDrawNode *draw,uint32_t node,uint8_t kind)
{
    ViewScrollDraw *r=aster_allocate(v->owner,sizeof(*r));if(!r)return ASTER_NOMEM;
    *r=(ViewScrollDraw){.next=v->scroll_draws,.draw=draw,.node=node,.kind=kind};v->scroll_draws=r;return ASTER_OK;
}
AsterStatus view_paint_bind_scroll(AsterView *v,AsterDrawNode *draw,uint32_t index)
{
    AsterStatus status=record(v,draw,index,0);double x,y;view_scroll_visual_offset(v,index,&x,&y);
    return status==ASTER_OK?aster_draw_transform(draw,(AsterTransform){1,0,0,1,(float)-x,(float)-y}):status;
}
AsterStatus view_scrollbar_bind(AsterView *v,uint32_t index,unsigned axis,AsterDrawNode *draw)
{
    AsterStatus status=record(v,draw,index,(uint8_t)(3+axis));
    return status==ASTER_OK?view_scrollbar_transform(v,index,axis,draw):status;
}
static AsterStatus transform_draw(AsterDrawNode *draw,CssAffine matrix)
{
    CssAffine inverse;bool visible=css_affine_inverse(matrix,&inverse);
    if(!visible)matrix=CSS_AFFINE_IDENTITY;
    AsterStatus status=aster_draw_transform(draw,(AsterTransform){(float)matrix.a,(float)matrix.b,(float)matrix.c,(float)matrix.d,(float)matrix.e,(float)matrix.f});
    return status==ASTER_OK?aster_draw_opacity(draw,visible?255:0):status;
}
static bool view_node_persp_homography(const AsterView *v,uint32_t idx,double out_h[9],AsterRect *out_box)
{
    if(!idx || idx>=v->count)return false;
    const ViewNode *n=&v->nodes[idx];
    if(!n->style || n->style->values[CSS_TRANSFORM].kind!=CSS_COMPUTED_TRANSFORM)return false;
    const CssTransformList *tf=n->style->values[CSS_TRANSFORM].data.transform;
    if(!css_transform_has_3d(tf))return false;
    AsterRect ref=view_transform_reference(n);
    if(ref.width<=0.0 || ref.height<=0.0)return false;
    double origin[3]={0};
    css_transform_origin(n->style->values[CSS_TRANSFORM_ORIGIN].data.transform,ref.width,ref.height,origin);
    double parent_persp=0.0;
    if(n->parent!=UINT32_MAX && v->nodes[n->parent].style && v->nodes[n->parent].style->sparse){
        const CssComputedValue *pv=css_sparse_value(v->nodes[n->parent].style,CSS_PERSPECTIVE);
        if(pv && pv->kind==CSS_COMPUTED_NUMBER && pv->data.number>1e-3)parent_persp=pv->data.number;
    }
    if(!css_transform_homography(tf,ref.width,ref.height,ref.x+origin[0],ref.y+origin[1],parent_persp,out_h))
        return false;
    *out_box=ref;
    return true;
}
static void damage_old_persp_node(AsterView *v,uint32_t idx,const AsterPerspPayload *old)
{
    if(!old || v->damage_all || old->bounds.width<=0.0 || old->bounds.height<=0.0)return;
    double xs[4]={old->bounds.x,old->bounds.x+old->bounds.width,old->bounds.x+old->bounds.width,old->bounds.x};
    double ys[4]={old->bounds.y,old->bounds.y,old->bounds.y+old->bounds.height,old->bounds.y+old->bounds.height};
    double left=1e30,right=-1e30,top=1e30,bottom=-1e30;
    for(unsigned i=0;i<4;++i){
        double pw=old->h[6]*xs[i]+old->h[7]*ys[i]+old->h[8];
        if(pw<=1e-4)return;
        double px=(old->h[0]*xs[i]+old->h[1]*ys[i]+old->h[2])/pw;
        double py=(old->h[3]*xs[i]+old->h[4]*ys[i]+old->h[5])/pw;
        if(px<left)left=px; if(px>right)right=px;
        if(py<top)top=py;   if(py>bottom)bottom=py;
    }
    AsterRect r={left-4.0,top-4.0,(right-left)+8.0,(bottom-top)+8.0};
    uint32_t p=view_effect_parent(v,idx);
    if(p!=UINT32_MAX){
        double sx=0,sy=0;view_scroll_offset(v,p,&sx,&sy);
        r.x-=sx;r.y-=sy;
        r=view_matrix_rect(view_client_matrix(v,p),r);
    }
    double px1=fmax(0.0,floor(r.x*v->pixel_ratio)-2.0);
    double py1=fmax(0.0,floor(r.y*v->pixel_ratio)-2.0);
    double px2=fmin((double)v->pixel_width,ceil((r.x+r.width)*v->pixel_ratio)+2.0);
    double py2=fmin((double)v->pixel_height,ceil((r.y+r.height)*v->pixel_ratio)+2.0);
    if(px2>px1 && py2>py1)
        view_damage_pixel_rect(v,(AsterPixelRect){(uint32_t)px1,(uint32_t)py1,(uint32_t)(px2-px1),(uint32_t)(py2-py1)});
}
static AsterStatus apply_node_transform_draw(AsterView *v,uint32_t idx,AsterDrawNode *draw,bool damage)
{
    double h[9];AsterRect box={0};
#if ASTER_CSS3D_ENABLE
    if(view_node_has_3d_local(v,idx)){
        double z_depth=0.0;bool culled=false;
        bool ok=view_node_3d_plane(v,idx,h,&box,&z_depth,&culled);
        if(!ok || culled){
            if(draw->persp){
                if(damage)damage_old_persp_node(v,idx,draw->persp);
                aster_free(v->owner,draw->persp);
                draw->persp=NULL;
                ++draw->revision;
                aster_draw_invalidate_bounds(draw);
            }
            AsterStatus st=aster_draw_transform(draw,ASTER_TRANSFORM_IDENTITY);
            return st==ASTER_OK?aster_draw_opacity(draw,0):st;
        }
        if(fabs(h[6])<1e-11 && fabs(h[7])<1e-11){
            if(draw->persp){
                if(damage)damage_old_persp_node(v,idx,draw->persp);
                aster_free(v->owner,draw->persp);
                draw->persp=NULL;
                ++draw->revision;
                aster_draw_invalidate_bounds(draw);
            }
            return transform_draw(draw,(CssAffine){h[0],h[3],h[1],h[4],h[2],h[5]});
        }
        if(draw->persp){
            bool same=fabs(draw->persp->bounds.x-box.x)<1e-3 &&
                      fabs(draw->persp->bounds.y-box.y)<1e-3 &&
                      fabs(draw->persp->bounds.width-box.width)<1e-3 &&
                      fabs(draw->persp->bounds.height-box.height)<1e-3;
            for(unsigned k=0;same && k<9;++k)
                if(fabs(draw->persp->h[k]-h[k])>=1e-6)same=false;
            if(same)return aster_draw_opacity(draw,255);
            if(damage)damage_old_persp_node(v,idx,draw->persp);
        }
        AsterStatus st=aster_draw_transform(draw,ASTER_TRANSFORM_IDENTITY);
        if(st==ASTER_OK)st=aster_draw_perspective(draw,h,box);
        if(st==ASTER_OK)st=aster_draw_opacity(draw,255);
        if(st==ASTER_OK && damage && draw->persp)damage_old_persp_node(v,idx,draw->persp);
        return st;
    }
#endif
    if(view_node_persp_homography(v,idx,h,&box)){
        if(draw->persp){
            bool same=fabs(draw->persp->bounds.x-box.x)<1e-3 &&
                      fabs(draw->persp->bounds.y-box.y)<1e-3 &&
                      fabs(draw->persp->bounds.width-box.width)<1e-3 &&
                      fabs(draw->persp->bounds.height-box.height)<1e-3;
            for(unsigned k=0;same && k<9;++k)
                if(fabs(draw->persp->h[k]-h[k])>=1e-6)same=false;
            if(same)return ASTER_OK;
            if(damage)damage_old_persp_node(v,idx,draw->persp);
        }
        AsterStatus st=aster_draw_transform(draw,ASTER_TRANSFORM_IDENTITY);
        if(st==ASTER_OK)st=aster_draw_perspective(draw,h,box);
        if(st==ASTER_OK)st=aster_draw_opacity(draw,255);
        if(st==ASTER_OK && damage && draw->persp)damage_old_persp_node(v,idx,draw->persp);
        return st;
    }
    if(draw->persp){
        if(damage)damage_old_persp_node(v,idx,draw->persp);
        aster_free(v->owner,draw->persp);
        draw->persp=NULL;
        ++draw->revision;
        aster_draw_invalidate_bounds(draw);
    }
    return transform_draw(draw,view_visual_matrix(v,idx));
}
AsterStatus view_paint_motion(AsterView *v)
{
    if(view_effects_intersect_damage(v) || v->animated_outline_stroke)v->paint_dirty=true;
    if(v->paint_dirty)return ASTER_OK;
    if(v->paint_canvas!=canvas_source(v)){v->paint_dirty=true;return ASTER_OK;}
    for(ViewScrollDraw *r=v->scroll_draws;r;r=r->next){ViewNode *n=&v->nodes[r->node];AsterStatus status;
        if(r->kind==1)status=apply_node_transform_draw(v,r->node,r->draw,true);
        else if(r->kind==2)status=aster_draw_opacity(r->draw,(uint8_t)lround(n->style->values[CSS_OPACITY].data.number*255));
        else if(r->kind==3 || r->kind==4)status=view_scrollbar_transform(v,r->node,r->kind-3,r->draw);
        else if(r->kind==5 || r->kind==6)status=apply_scroll_fx_node(v,r->node,r->draw,r->kind==6);
        else{double x,y;view_scroll_visual_offset(v,r->node,&x,&y);status=aster_draw_transform(r->draw,(AsterTransform){1,0,0,1,(float)-x,(float)-y});}
        if(status!=ASTER_OK)return status;
    }
    AsterStatus status=view_shadow_colors(v);
    if(status==ASTER_OK && !v->paint_dirty)status=view_text_shadow_colors(v);
    if(status==ASTER_OK && !v->paint_dirty)status=view_background_motion(v);
    if(status==ASTER_OK && !v->paint_dirty)status=view_paint_colors(v);
    if(status==ASTER_OK && !v->paint_dirty && v->strip_count)status=view_strip_update_window(v);
    return status;
}
typedef struct {uint32_t index;bool content;} Effect;
static bool prealloc_transform(const AsterView *v,uint32_t i)
{
    const ViewNode *n=&v->nodes[i];
    if(!n->style || !n->z_draw || n->kind==VIEW_INLINE || n->kind==VIEW_TEXT || n->transform || n->sticky_slot)return false;
    if(n->style->aster.container==ASTER_CONTAINER_STRIP_X || n->style->aster.container==ASTER_CONTAINER_STRIP_Y)return true;
    if(!n->style->motion)return false;
    CssTransitionParameters p={0};
    if(css_transition_match(n->style,CSS_TRANSFORM,&p) && (p.duration>0 || p.delay>0))return true;
    if(css_transition_match(n->style,CSS_TRANSLATE,&p) && (p.duration>0 || p.delay>0))return true;
    return false;
}
static Effect effect(const AsterView *v,uint32_t i,bool content)
{
    while(i && i!=UINT32_MAX && i!=v->filter_root && i!=v->layer_root && i!=v->strip_root && i!=v->persp_root && !v->nodes[i].transform && !v->nodes[i].sticky_slot && !prealloc_transform(v,i) && !view_has_clip_shape(&v->nodes[i]) && !(content && (view_clips(v,i,0)||view_clips(v,i,1)))){
        i=view_effect_parent(v,i);content=true;
    }
    return (Effect){i,content};
}
/* Give rectangular overflow clips four actual corners. This lets the backend
 * intersect the rectangle with the viewport before rasterizing very long edges. */
static size_t overflow_clip_path(AsterPathCommand p[10],double x,double y,double w,double h,double r[4][2])
{
    for(unsigned i=0;i<4;++i)
        if(r[i][0]>0 && r[i][1]>0)return view_round_rect(p,x,y,w,h,r);
    p[0]=(AsterPathCommand){ASTER_MOVE,{(float)x,(float)y}};
    p[1]=(AsterPathCommand){ASTER_LINE,{(float)(x+w),(float)y}};
    p[2]=(AsterPathCommand){ASTER_LINE,{(float)(x+w),(float)(y+h)}};
    p[3]=(AsterPathCommand){ASTER_LINE,{(float)x,(float)(y+h)}};
    p[4]=(AsterPathCommand){ASTER_CLOSE,{0}};
    return 5;
}
static AsterStatus effects(AsterView *v,Effect e,AsterDrawNode *parent,AsterDrawNode **out,unsigned depth)
{
    uint32_t index=e.index;if(index==UINT32_MAX){*out=parent;return ASTER_OK;}
    if(depth>256)return ASTER_LIMIT;
    AsterDrawNode *above=parent;AsterStatus status=ASTER_OK;
    if(index && index!=v->filter_root && index!=v->layer_root && index!=v->strip_root && index!=v->persp_root)status=effects(v,effect(v,view_effect_parent(v,index),true),parent,&above,depth+1);
    if(status!=ASTER_OK)return status;
    ViewNode *n=&v->nodes[index];
    if((n->transform || n->sticky_slot || prealloc_transform(v,index)) && index!=v->layer_root && index!=v->strip_root && index!=v->persp_root && (!v->filter_root || index!=v->filter_root)){AsterDrawNode *transformed;
        status=aster_draw_group(v->graphics,&transformed);
        if(status==ASTER_OK)status=aster_draw_append(above,transformed);
        if(status==ASTER_OK)status=apply_node_transform_draw(v,index,transformed,false);
        if(status==ASTER_OK)status=record(v,transformed,index,1);
        if(status!=ASTER_OK)return status;above=transformed;
    }
    if(index && view_has_clip_shape(n) && index!=v->layer_root && index!=v->strip_root && index!=v->persp_root && (!v->filter_root || index!=v->filter_root)){
        status=view_clip_shape_apply(v,index,above,&above);
        if(status!=ASTER_OK)return status;
    }
    bool cx=e.content && view_clips(v,index,0),cy=e.content && view_clips(v,index,1);
    if(index && (cx||cy)){
        AsterRect port=view_padding_rect(n);
        double x=port.x,y=port.y,w=port.width,h=port.height;
        double r[4][2];view_corner_radii(n,r);
        const unsigned horizontal[]={VIEW_LEFT,VIEW_RIGHT,VIEW_RIGHT,VIEW_LEFT},vertical[]={VIEW_TOP,VIEW_TOP,VIEW_BOTTOM,VIEW_BOTTOM};
        for(unsigned i=0;i<4;++i){
            r[i][0]=fmax(0,r[i][0]-n->box.border[horizontal[i]]-(double)n->box.scrollbar[horizontal[i]]);
            r[i][1]=fmax(0,r[i][1]-n->box.border[vertical[i]]-(double)n->box.scrollbar[vertical[i]]);
        }
        if(!cx || !cy){v->motion_clip=true;
            /* This synthetic finite extent is constructed from the viewport. */
            for(uint32_t i=index;i!=UINT32_MAX;i=view_effect_parent(v,i))v->nodes[i].clip_dependent=true;
            CssAffine inverse;AsterRect viewport={0,0,v->width,v->height};
            if(css_affine_inverse(view_client_matrix(v,index),&inverse))viewport=view_matrix_rect(inverse,viewport);
            if(!cx){x=fmin(viewport.x,n->overflow.x);w=fmax(viewport.x+viewport.width,n->overflow.x+n->overflow.width)-x;}
            if(!cy){y=fmin(viewport.y,n->overflow.y);h=fmax(viewport.y+viewport.height,n->overflow.y+n->overflow.height)-y;}
            memset(r,0,sizeof(r));}
        AsterPathCommand commands[10];size_t count=overflow_clip_path(commands,x,y,w,h,r);AsterPath *p=NULL;AsterDrawNode *clip=NULL;
        status=aster_draw_group(v->graphics,&clip);
        if(status==ASTER_OK)status=aster_draw_append(above,clip);
        if(status==ASTER_OK)status=path(v,commands,count,&p);
        if(status==ASTER_OK)status=aster_draw_clip(clip,p,ASTER_FILL_NONZERO);
        if(status!=ASTER_OK)return status;above=clip;
    }
    if(!index || cx || cy){AsterDrawNode *translated=NULL;
        status=aster_draw_group(v->graphics,&translated);
        if(status==ASTER_OK)status=aster_draw_append(above,translated);
        if(status==ASTER_OK)status=view_paint_bind_scroll(v,translated,index);
        above=translated;
    }
    *out=above;return status;
}
static AsterStatus image_pixels(AsterView *v,ViewNode *n,AsterDrawNode *parent,AsterBitmap *bitmap,bool is_canvas)
{
    AsterImageSize size=aster_bitmap_natural_size(bitmap);
#if SVG_ENABLE && XML_ENABLE
    AsterDocument *vector=dom_image_vector(n->node);
#else
    bool vector=false;
#endif
    if(n->box.content_width<=0 || n->box.content_height<=0 || !css_computed_keyword(n->style,CSS_VISIBILITY,"visible"))return ASTER_OK;
    if(!vector && (!size.width || !size.height) && !n->paragraphs)return ASTER_OK;
    double x=n->x+n->box.border[VIEW_LEFT]+n->box.padding[VIEW_LEFT],y=n->y+n->box.border[VIEW_TOP]+n->box.padding[VIEW_TOP];
    const double area[]={n->box.content_width,n->box.content_height};
    double object[]={area[0],area[1]},offset[]={0,0};
    bool overflow=false;
    if(vector || (size.width && size.height)){
        CssObjectFit mode=(CssObjectFit)n->style->values[CSS_OBJECT_FIT].keyword;
        if(mode!=CSS_FIT_FILL){
            CssImageDimensions natural={size.width,size.height,0};
#if SVG_ENABLE && XML_ENABLE
            if(vector){
                AsterStatus status=svg_image_intrinsic(vector,&natural.width,&natural.height,&natural.ratio);
                if(status!=ASTER_OK)return status;
            }
#endif
            natural.width=dom_image_css_length(n->node,natural.width);
            natural.height=dom_image_css_length(n->node,natural.height);
            css_image_concrete_size(mode,natural,area,object);
        }
        const CssPosition *position=&n->style->values[CSS_OBJECT_POSITION].data.position->value;
        for(unsigned axis=0;axis<2;++axis){
            offset[axis]=css_position_resolve(position,axis,area[axis]-object[axis]);
            if(!isfinite(offset[axis]) || !isfinite(object[axis]))return ASTER_LIMIT;
            if(object[axis]<=0 || offset[axis]>=area[axis] || offset[axis]+object[axis]<=0)return ASTER_OK;
            overflow|=offset[axis]<0 || offset[axis]+object[axis]>area[axis];
        }
    }
    double radii[4][2];view_corner_radii(n,radii);bool rounded_clip=false;
    const unsigned horizontal[]={VIEW_LEFT,VIEW_RIGHT,VIEW_RIGHT,VIEW_LEFT},vertical[]={VIEW_TOP,VIEW_TOP,VIEW_BOTTOM,VIEW_BOTTOM};
    for(unsigned i=0;i<4;++i){
        radii[i][0]=fmax(0,radii[i][0]-n->box.border[horizontal[i]]-n->box.padding[horizontal[i]]);
        radii[i][1]=fmax(0,radii[i][1]-n->box.border[vertical[i]]-n->box.padding[vertical[i]]);
        rounded_clip|=radii[i][0]>0 && radii[i][1]>0;
    }
    AsterStatus status=ASTER_OK;AsterDrawNode *group=parent,*draw=NULL;AsterImage *image=NULL;
    if(rounded_clip || overflow){
        AsterPathCommand commands[10];size_t count=view_round_rect(commands,x,y,n->box.content_width,n->box.content_height,radii);AsterPath *clip=NULL;
        status=aster_draw_group(v->graphics,&group);
        if(status==ASTER_OK)status=aster_draw_append(parent,group);
        if(status==ASTER_OK)status=path(v,commands,count,&clip);
        if(status==ASTER_OK)status=aster_draw_clip(group,clip,ASTER_FILL_NONZERO);
    }
#if SVG_ENABLE && XML_ENABLE
    if(vector){
        CssDocumentStyle *styles=NULL;AsterDrawNode *position=NULL;
        if(status==ASTER_OK)status=svg_image_styles(vector,object[0],object[1],&styles);
        if(status==ASTER_OK)status=aster_draw_group(v->graphics,&position);
        if(status==ASTER_OK)status=aster_draw_append(group,position);
        if(status==ASTER_OK)status=aster_draw_transform(position,(AsterTransform){1,0,0,1,(float)(x+offset[0]),(float)(y+offset[1])});
        /* The embedded image has its own viewport, including when the SVG
         * root permits overflow. Its pixels cannot spill into letterboxing. */
        AsterPath *viewport=NULL;
        if(status==ASTER_OK)status=aster_path_create(v->graphics,&viewport);
        if(status==ASTER_OK)status=aster_path_round_rect(viewport,0,0,(float)object[0],(float)object[1],0);
        if(status==ASTER_OK)status=aster_draw_clip(position,viewport,ASTER_FILL_NONZERO);
        return status==ASTER_OK?svg_render_image(v->graphics,styles,svg_document_root(vector),object[0],object[1],position):status;
    }
#endif
    if(!size.width || !size.height){
        AsterRect clip={0,0,(float)n->box.content_width,(float)n->box.content_height};
        return status==ASTER_OK?view_paint_label(v,(uint32_t)(n-v->nodes),group,n->paragraphs->layout,false,view_paint_color(n->style,CSS_COLOR),true,clip,x,y):status;
    }
    if(!is_canvas && bitmap){
        double need_wd=ceil(object[0]*v->pixel_ratio);
        double need_hd=ceil(object[1]*v->pixel_ratio);
        uint32_t need_w=need_wd>0?(need_wd>UINT32_MAX?UINT32_MAX:(uint32_t)need_wd):1u;
        uint32_t need_h=need_hd>0?(need_hd>UINT32_MAX?UINT32_MAX:(uint32_t)need_hd):1u;
        AsterBitmap *upgraded=dom_image_ensure_resolution(n->node,need_w,need_h);
        if(upgraded)bitmap=upgraded;
    }
    AsterImageSize pix=aster_bitmap_size(bitmap);
    if(status==ASTER_OK)status=aster_image_from_bitmap(v->graphics,bitmap,&image);
    if(status==ASTER_OK)status=aster_draw_image(v->graphics,image,&draw);
    if(status==ASTER_OK)status=aster_draw_transform(draw,(AsterTransform){(float)(object[0]/pix.width),0,0,(float)(object[1]/pix.height),(float)(x+offset[0]),(float)(y+offset[1])});
    if(status==ASTER_OK)status=aster_draw_append(group,draw);
    if(status==ASTER_OK && is_canvas && !v->filter_root){
        struct ViewCanvasDraw *cd=aster_allocate(v->owner,sizeof(*cd));
        if(!cd)return ASTER_NOMEM;
        *cd=(struct ViewCanvasDraw){.next=v->canvas_draws,.draw=draw,.image=image,
            .node=(uint32_t)(n-v->nodes),.width=size.width,.height=size.height,.dirty=false};
        v->canvas_draws=cd;
    }
    return status;
}
static AsterStatus video_content(AsterView *v,ViewNode *n,AsterDrawNode *parent)
{
    if(n->box.content_width<=0 || n->box.content_height<=0 || !css_computed_keyword(n->style,CSS_VISIBILITY,"visible"))
        return ASTER_OK;
    uint32_t vw=0,vh=0;
    bool hole_punch=false;
    bool attached=aster_media_video_query(v->owner,n->node,&vw,&vh,&hole_punch);
    if(!attached){
        AsterStatus status=dom_image_has_content(n->node)?image_pixels(v,n,parent,dom_image_bitmap(n->node),false):ASTER_OK;
        if(status==ASTER_OK && view_media_video_controls(n->node))
            status=view_media_video_controls_paint(v,n,parent,false);
        return status;
    }

    double x=n->x+n->box.border[VIEW_LEFT]+n->box.padding[VIEW_LEFT];
    double y=n->y+n->box.border[VIEW_TOP]+n->box.padding[VIEW_TOP];
    bool has_ctrl=view_media_video_controls(n->node);
    double bar_h=has_ctrl?fmin(52.0,fmax(34.0,n->box.content_height*0.34)):0.0;
    double vp_h=has_ctrl?fmax(0.0,n->box.content_height-bar_h):n->box.content_height;
    const double area[]={n->box.content_width,vp_h};
    double object[]={area[0],area[1]},offset[]={0,0};
    if(vw && vh && area[1]>0){
        CssObjectFit mode=(CssObjectFit)n->style->values[CSS_OBJECT_FIT].keyword;
        if(mode!=CSS_FIT_FILL){
            CssImageDimensions natural={(double)vw,(double)vh,0};
            css_image_concrete_size(mode,natural,area,object);
        }
        const CssPosition *position=&n->style->values[CSS_OBJECT_POSITION].data.position->value;
        for(unsigned axis=0;axis<2;++axis){
            offset[axis]=css_position_resolve(position,axis,area[axis]-object[axis]);
            if(!isfinite(offset[axis]) || !isfinite(object[axis]))return ASTER_LIMIT;
        }
    }

    double radii[4][2];view_corner_radii(n,radii);
    bool rounded=false;
    const unsigned horizontal[]={VIEW_LEFT,VIEW_RIGHT,VIEW_RIGHT,VIEW_LEFT};
    const unsigned vertical[]={VIEW_TOP,VIEW_TOP,VIEW_BOTTOM,VIEW_BOTTOM};
    if(dom_fullscreen(n->node)){
        memset(radii,0,sizeof(radii));
    }else{
        for(unsigned i=0;i<4;++i){
            radii[i][0]=fmax(0,radii[i][0]-n->box.border[horizontal[i]]-n->box.padding[horizontal[i]]);
            radii[i][1]=fmax(0,radii[i][1]-n->box.border[vertical[i]]-n->box.padding[vertical[i]]);
            if(radii[i][0]>0 && radii[i][1]>0)rounded=true;
        }
        if(has_ctrl){
            /* Fit video viewport cleanly above the opaque bottom Porcelain control bar:
             * top corners match CSS border-radius (or default 10px card radius); bottom corners are flush. */
            if(!rounded){
                radii[0][0]=radii[0][1]=10.0;
                radii[1][0]=radii[1][1]=10.0;
                rounded=true;
            }
            radii[2][0]=radii[2][1]=0.0;
            radii[3][0]=radii[3][1]=0.0;
        }
    }

    uint32_t idx=(uint32_t)(n-v->nodes);
    CssAffine cm=view_client_matrix(v,idx);
    double pr=v->pixel_ratio>0?v->pixel_ratio:1.0;
    double vx0=x+offset[0],vy0=y+offset[1];
    double sx_dst=(cm.a*vx0+cm.c*vy0+cm.e)*pr;
    double sy_dst=(cm.b*vx0+cm.d*vy0+cm.f)*pr;
    double sw_dst=object[0]*fabs(cm.a)*pr;
    double sh_dst=object[1]*fabs(cm.d)*pr;

    double cx0=cm.a*x+cm.c*y+cm.e,cy0=cm.b*x+cm.d*y+cm.f;
    double cx1=cx0+area[0]*fabs(cm.a),cy1=cy0+area[1]*fabs(cm.d);
    AsterRect vclip={0,0,v->width,v->height};
    AsterRect anc;
    if(view_paint_visible_clip(v,idx,true,&anc)){
        double ax0=fmax(vclip.x,anc.x),ay0=fmax(vclip.y,anc.y);
        double ax1=fmin(vclip.x+vclip.width,anc.x+anc.width);
        double ay1=fmin(vclip.y+vclip.height,anc.y+anc.height);
        vclip=(AsterRect){ax0,ay0,fmax(0,ax1-ax0),fmax(0,ay1-ay0)};
    }
    double clx0=fmax(cx0,vclip.x)*pr,cly0=fmax(cy0,vclip.y)*pr;
    double clx1=fmin(cx1,vclip.x+vclip.width)*pr,cly1=fmin(cy1,vclip.y+vclip.height)*pr;

    AsterMediaViewport vp;
    memset(&vp,0,sizeof(vp));
    vp.dst_x=(int32_t)llround(sx_dst);
    vp.dst_y=(int32_t)llround(sy_dst);
    vp.dst_w=(int32_t)llround(sw_dst);
    vp.dst_h=(int32_t)llround(sh_dst);
    vp.clip_x=(int32_t)floor(clx0);
    vp.clip_y=(int32_t)floor(cly0);
    vp.clip_w=(int32_t)fmax(0,ceil(clx1)-floor(clx0));
    vp.clip_h=(int32_t)fmax(0,ceil(cly1)-floor(cly0));
    if(vw && vh && (offset[0]<0 || offset[1]<0 || offset[0]+object[0]>area[0] || offset[1]+object[1]>area[1])){
        double vis_l=fmax(0,-offset[0]),vis_t=fmax(0,-offset[1]);
        double vis_r=fmin(object[0],area[0]-offset[0]),vis_b=fmin(object[1],area[1]-offset[1]);
        if(vis_r>vis_l && vis_b>vis_t && object[0]>0 && object[1]>0){
            vp.src_x=(int32_t)llround((vis_l/object[0])*(double)vw);
            vp.src_y=(int32_t)llround((vis_t/object[1])*(double)vh);
            vp.src_w=(int32_t)llround(((vis_r-vis_l)/object[0])*(double)vw);
            vp.src_h=(int32_t)llround(((vis_b-vis_t)/object[1])*(double)vh);
        }
    }
    for(unsigned i=0;i<4;++i)vp.corner_radius[i]=(float)(fmin(radii[i][0],radii[i][1])*pr);
    vp.opacity=n->style->values[CSS_OPACITY].kind==CSS_COMPUTED_NUMBER?(float)n->style->values[CSS_OPACITY].data.number:1.0f;
    vp.z_order=(int32_t)idx;
    if(vp.clip_w>0 && vp.clip_h>0)vp.flags|=ASTER_MEDIA_VP_VISIBLE;
    if(hole_punch)vp.flags|=ASTER_MEDIA_VP_HOLE_PUNCH;
    if(rounded)vp.flags|=ASTER_MEDIA_VP_HAS_RADIUS;
    aster_media_video_update_viewport(v->owner,n->node,&vp);

    if(hole_punch){
        AsterDrawNode *group=parent;
        AsterStatus status=ASTER_OK;
        AsterPathCommand clip_cmds[10];
        size_t clip_cnt=view_round_rect(clip_cmds,x,y,area[0],area[1],radii);
        AsterPath *hole_path=NULL;
        if(offset[0]>0.5 || offset[1]>0.5 || offset[0]+object[0]<area[0]-0.5 || offset[1]+object[1]<area[1]-0.5){
            /* object-fit letterboxing: clip to rounded content box, optionally paint dark theater
             * backdrop for <video controls> pillarbox/letterbox, then punch video sub-rect. */
            AsterPath *clip_p=NULL;
            status=aster_draw_group(v->graphics,&group);
            if(status==ASTER_OK)status=aster_draw_append(parent,group);
            if(status==ASTER_OK)status=path(v,clip_cmds,clip_cnt,&clip_p);
            if(status==ASTER_OK)status=aster_draw_clip(group,clip_p,ASTER_FILL_NONZERO);
            if(status==ASTER_OK && has_ctrl){
                AsterPath *bg_p=NULL;
                AsterDrawNode *bg_d=NULL;
                AsterPathStyle bg_st={.fill={.kind=ASTER_BRUSH_SOLID,.color={15,18,17,255}},.rule=ASTER_FILL_NONZERO};
                status=aster_path_create(v->graphics,&bg_p);
                if(status==ASTER_OK)status=aster_path_round_rect(bg_p,(float)x,(float)y,(float)area[0],(float)area[1],0);
                if(status==ASTER_OK)status=aster_draw_path(v->graphics,bg_p,&bg_st,&bg_d);
                if(status==ASTER_OK)status=aster_draw_append(group,bg_d);
            }
            if(status==ASTER_OK)status=aster_path_create(v->graphics,&hole_path);
            if(status==ASTER_OK)status=aster_path_round_rect(hole_path,(float)vx0,(float)vy0,(float)object[0],(float)object[1],0);
        }else{
            status=path(v,clip_cmds,clip_cnt,&hole_path);
        }
        AsterPathStyle st={.fill={.kind=ASTER_BRUSH_SOLID,.color={255,255,255,255}},.rule=ASTER_FILL_NONZERO};
        AsterDrawNode *draw=NULL;
        if(status==ASTER_OK)status=aster_draw_path(v->graphics,hole_path,&st,&draw);
        if(status==ASTER_OK)status=aster_draw_blend_mode(draw,ASTER_BLEND_DEST_OUT);
        if(status==ASTER_OK)status=aster_draw_append(group,draw);
        if(status==ASTER_OK && view_media_video_controls(n->node))
            status=view_media_video_controls_paint(v,n,parent,true);
        return status;
    }

    /* Optional CPU snapshot fallback when provider does not use hole-punching */
    AsterMediaSnapshot snap;
    memset(&snap,0,sizeof(snap));
    if(aster_media_video_snapshot(v->owner,n->node,&snap) &&
       snap.argb8888 && snap.width && snap.height){
        AsterDrawNode *group=parent,*draw=NULL;
        AsterImage *img=NULL;
        AsterStatus status=ASTER_OK;
        if(rounded || offset[0]<0 || offset[1]<0 || offset[0]+object[0]>area[0] || offset[1]+object[1]>area[1]){
            AsterPathCommand cmds[10];size_t cnt=view_round_rect(cmds,x,y,area[0],area[1],radii);
            AsterPath *cp=NULL;
            status=aster_draw_group(v->graphics,&group);
            if(status==ASTER_OK)status=aster_draw_append(parent,group);
            if(status==ASTER_OK)status=path(v,cmds,cnt,&cp);
            if(status==ASTER_OK)status=aster_draw_clip(group,cp,ASTER_FILL_NONZERO);
        }
        if(status==ASTER_OK)status=aster_image_create(v->graphics,snap.width,snap.height,&img);
        if(status==ASTER_OK)status=aster_image_update(img,snap.argb8888,snap.stride_bytes/4u);
        if(status==ASTER_OK)status=aster_draw_image(v->graphics,img,&draw);
        if(status==ASTER_OK)status=aster_draw_transform(draw,(AsterTransform){
            (float)(object[0]/snap.width),0,0,(float)(object[1]/snap.height),(float)vx0,(float)vy0});
        if(status==ASTER_OK)status=aster_draw_append(group,draw);
        if(snap.release)snap.release(snap.release_ctx);
        if(status==ASTER_OK && view_media_video_controls(n->node))
            status=view_media_video_controls_paint(v,n,parent,true);
        return status;
    }
    AsterStatus status=dom_image_has_content(n->node)?image_pixels(v,n,parent,dom_image_bitmap(n->node),false):ASTER_OK;
    if(status==ASTER_OK && view_media_video_controls(n->node))
        status=view_media_video_controls_paint(v,n,parent,false);
    return status;
}
#if ASTER_ENABLE_3D && ASTER_BACKEND_GPU
static AsterStatus canvas_gpu_external_content(AsterView *v,ViewNode *n,AsterDrawNode *parent,
                                               const AsterGpuExternalTextureDesc *ext)
{
    if(n->box.content_width<=0 || n->box.content_height<=0 ||
       !css_computed_keyword(n->style,CSS_VISIBILITY,"visible") || !ext->width || !ext->height)
        return ASTER_OK;
    double x=n->x+n->box.border[VIEW_LEFT]+n->box.padding[VIEW_LEFT];
    double y=n->y+n->box.border[VIEW_TOP]+n->box.padding[VIEW_TOP];
    const double area[]={n->box.content_width,n->box.content_height};
    double object[]={area[0],area[1]},offset[]={0,0};
    bool overflow=false;
    CssObjectFit mode=(CssObjectFit)n->style->values[CSS_OBJECT_FIT].keyword;
    if(mode!=CSS_FIT_FILL){
        CssImageDimensions natural={(double)ext->width,(double)ext->height,0};
        natural.width=dom_image_css_length(n->node,natural.width);
        natural.height=dom_image_css_length(n->node,natural.height);
        css_image_concrete_size(mode,natural,area,object);
    }
    const CssPosition *position=&n->style->values[CSS_OBJECT_POSITION].data.position->value;
    for(unsigned axis=0;axis<2;++axis){
        offset[axis]=css_position_resolve(position,axis,area[axis]-object[axis]);
        if(!isfinite(offset[axis]) || !isfinite(object[axis]))return ASTER_LIMIT;
        if(object[axis]<=0 || offset[axis]>=area[axis] || offset[axis]+object[axis]<=0)return ASTER_OK;
        overflow|=offset[axis]<0 || offset[axis]+object[axis]>area[axis];
    }
    double radii[4][2];view_corner_radii(n,radii);bool rounded_clip=false;
    const unsigned horizontal[]={VIEW_LEFT,VIEW_RIGHT,VIEW_RIGHT,VIEW_LEFT};
    const unsigned vertical[]={VIEW_TOP,VIEW_TOP,VIEW_BOTTOM,VIEW_BOTTOM};
    for(unsigned i=0;i<4;++i){
        radii[i][0]=fmax(0,radii[i][0]-n->box.border[horizontal[i]]-n->box.padding[horizontal[i]]);
        radii[i][1]=fmax(0,radii[i][1]-n->box.border[vertical[i]]-n->box.padding[vertical[i]]);
        rounded_clip|=radii[i][0]>0 && radii[i][1]>0;
    }
    AsterGpuDevice *dev=&v->graphics->domain->gpu_device;
    AsterGpuTexture *gtex=NULL;
    AsterStatus status=dev->import_external_texture(dev->context,ext,&gtex);
    if(status!=ASTER_OK || !gtex)return status!=ASTER_OK?status:ASTER_UNSUPPORTED;
    uint32_t *stub=aster_allocate(v->owner,sizeof(uint32_t));
    AsterImage *image=stub?aster_allocate(v->owner,sizeof(*image)):NULL;
    if(!stub || !image){
        aster_free(v->owner,stub);
        if(dev->destroy_texture)dev->destroy_texture(dev->context,gtex);
        return ASTER_NOMEM;
    }
    *stub=0u;
    *image=(AsterImage){
        .graphics=v->graphics,.width=ext->width,.height=ext->height,.pixels=stub,
        .revision=1u,.layer_hash=dom_canvas_any_revision(n->node),
        .layer_hash_revision=1u,.layer_hash_valid=true,
        .gpu_texture=gtex,.gpu_texture_revision=1u,.next=v->graphics->images
    };
    v->graphics->images=image;
    AsterDrawNode *group=parent,*draw=NULL,*guard=NULL;
    if(rounded_clip || overflow){
        AsterPathCommand commands[10];
        size_t count=view_round_rect(commands,x,y,n->box.content_width,n->box.content_height,radii);
        AsterPath *clip=NULL;
        status=aster_draw_group(v->graphics,&group);
        if(status==ASTER_OK)status=aster_draw_append(parent,group);
        if(status==ASTER_OK)status=path(v,commands,count,&clip);
        if(status==ASTER_OK)status=aster_draw_clip(group,clip,ASTER_FILL_NONZERO);
    }
    if(status==ASTER_OK)status=aster_draw_image(v->graphics,image,&draw);
    if(status==ASTER_OK)status=aster_draw_transform(draw,(AsterTransform){
        (float)(object[0]/(double)ext->width),0,0,(float)(object[1]/(double)ext->height),
        (float)(x+offset[0]),(float)(y+offset[1])});
    if(status==ASTER_OK)status=aster_draw_append(group,draw);
    if(status==ASTER_OK)status=aster_draw_group(v->graphics,&guard);
    if(status==ASTER_OK)status=aster_draw_append(group,guard);
    if(status==ASTER_OK && !v->filter_root){
        struct ViewCanvasDraw *cd=aster_allocate(v->owner,sizeof(*cd));
        if(!cd)return ASTER_NOMEM;
        *cd=(struct ViewCanvasDraw){.next=v->canvas_draws,.draw=draw,.image=image,
            .node=(uint32_t)(n-v->nodes),.width=ext->width,.height=ext->height,.dirty=false};
        v->canvas_draws=cd;
    }
    return status;
}
#endif
static AsterStatus image_content(AsterView *v,ViewNode *n,AsterDrawNode *parent)
{
    if(dom_is(n->node,"video"))return video_content(v,n,parent);
#if ENABLE_IFRAME
    if(dom_is(n->node,"iframe"))return view_iframe_paint(v,n,parent);
#endif
    AsterBitmap *bitmap=NULL;
    if(!dom_is(n->node,"canvas"))return image_pixels(v,n,parent,dom_image_bitmap(n->node),false);
    if(!dom_canvas_has_any_context(n->node) || dom_canvas_any_lost(n->node))return ASTER_OK;
#if ASTER_ENABLE_3D && ASTER_BACKEND_GPU
    if(v->graphics->backend==ASTER_GPU && !v->filter_root && v->graphics->domain &&
       v->graphics->domain->gpu_attached && v->graphics->domain->gpu_device.import_external_texture){
        AsterGpuExternalTextureDesc ext;
        if(dom_canvas_3d_export_gpu_texture(n->node,true,&ext) &&
           ext.width<=8192u && ext.height<=8192u){
            AsterStatus gst=canvas_gpu_external_content(v,n,parent,&ext);
            if(gst==ASTER_OK || gst==ASTER_NOMEM)return gst;
        }
    }
#endif
    AsterStatus status=dom_canvas_any_snapshot(n->node,true,&bitmap);
    if(status==ASTER_OK)status=image_pixels(v,n,parent,bitmap,true);
    aster_bitmap_release(bitmap);return status;
}
static bool intersects(AsterRect a,AsterRect b)
{
    /* Retain a one-pixel fringe for antialiasing at fractional edges. */
    return a.x+a.width+1>=b.x && a.x-1<=b.x+b.width &&
        a.y+a.height+1>=b.y && a.y-1<=b.y+b.height;
}
static bool box_visible(const AsterView *v,const ViewPaintItem *item,uint32_t canvas,bool *clipped)
{
    const ViewNode *n=&v->nodes[item->node];const CssComputed *s=n->style;AsterRect clip;*clipped=false;
    bool native_choice=view_choice_native(n);
    bool ink=(!native_choice && (n->box.border[0]>0 || n->box.border[1]>0 || n->box.border[2]>0 || n->box.border[3]>0)) ||
        (s->values[CSS_BOX_SHADOW].kind==CSS_COMPUTED_SHADOW && view_shadow_present(n)) ||
        view_shadow_dynamic(n);
    if(!ink && !native_choice && item->node!=canvas){
        const CssComputedValue *bg=&s->values[CSS_BACKGROUND_COLOR];
        bool bg_a=(bg->kind==CSS_COMPUTED_COLOR)?(bg->data.color[3]>0.0f):(view_paint_color(s,CSS_BACKGROUND_COLOR).a!=0);
        ink=bg_a ||
            (s->values[CSS_BACKGROUND_IMAGE].kind==CSS_COMPUTED_BACKGROUND && view_background_images(s)) ||
            view_background_dynamic(n);
    }
    if(!ink)return false;
    if(!view_paint_visible_clip(v,item->node,true,&clip))return true;
    if(n->kind!=VIEW_INLINE){
        AsterRect rect={n->x,n->y,view_box_border_width(&n->box),view_box_border_height(&n->box)};
        if(s->values[CSS_BOX_SHADOW].kind==CSS_COMPUTED_SHADOW)rect=view_shadow_bounds(n,rect);
        bool visible=intersects(rect,clip);
        *clipped=!visible;return visible;
    }
    bool has_sh=(s->values[CSS_BOX_SHADOW].kind==CSS_COMPUTED_SHADOW);
    for(uint32_t f=n->fragment_first;f!=UINT32_MAX;f=v->fragments[f].next)
        if(v->fragments[f].line && intersects(has_sh?view_shadow_bounds(n,v->fragments[f].rect):v->fragments[f].rect,clip))return true;
    *clipped=true;return false;
}
static bool card_eligible(const AsterView *v,uint32_t index)
{
    if(!index || index>=v->count)return false;
    const ViewNode *n=&v->nodes[index];
    if(!n->style || n->style->aster.item!=ASTER_ITEM_CARD)return false;
    if(n->kind==VIEW_INLINE || n->kind==VIEW_TEXT)return false;
    if(view_has_filter(n) || view_has_backdrop(n) || view_has_mask(n->style))return false;
    return true;
}
static bool strip_eligible(const AsterView *v,uint32_t index)
{
    if(!index || index>=v->count)return false;
    const ViewNode *n=&v->nodes[index];
    if(!n->style)return false;
    uint8_t k=n->style->aster.container;
    if(k!=ASTER_CONTAINER_STRIP_X && k!=ASTER_CONTAINER_STRIP_Y)return false;
    if(view_has_filter(n) || view_has_backdrop(n) || view_has_mask(n->style))return false;
    CssAffine m=view_client_matrix(v,index);
    if(fabs(m.a-1.0)>1e-5 || fabs(m.d-1.0)>1e-5 || fabs(m.b)>1e-5 || fabs(m.c)>1e-5)return false;
    return true;
}
static AsterRect strip_overscan_rect(const AsterView *v,uint32_t strip_idx,double extra_pad)
{
    const ViewNode *s=&v->nodes[strip_idx];
    bool is_x=s->style->aster.container==ASTER_CONTAINER_STRIP_X;
    double left=0,top=0,right=(double)v->width,bottom=(double)v->height;
    uint32_t vp=UINT32_MAX;
    for(uint32_t p=view_effect_parent(v,strip_idx);p && p!=UINT32_MAX;p=view_effect_parent(v,p)){
        if(v->nodes[p].style && v->nodes[p].style->aster.container==ASTER_CONTAINER_VIEWPORT){vp=p;break;}
        if(vp==UINT32_MAX && view_clips(v,p,is_x?0:1))vp=p;
    }
    if(vp!=UINT32_MAX){
        const ViewNode *vn=&v->nodes[vp];
        AsterRect vr=view_padding_rect(vn);
        vr=view_client_rect(v,vp,vr);
        left=fmax(left,vr.x);top=fmax(top,vr.y);
        right=fmin(right,vr.x+vr.width);bottom=fmin(bottom,vr.y+vr.height);
    }
    double ov=0.0;
    uint8_t mode=s->style->aster.overscan_mode;
    if(mode==ASTER_OVERSCAN_PX){
        ov=s->style->aster.overscan;
    }else if(mode==ASTER_OVERSCAN_ITEMS){
        double stride=240.0;
        double first_pos=0.0;bool have_first=false;
        for(uint32_t pi=s->paint_begin;pi<s->paint_end;++pi){
            const ViewPaintItem *it=&v->paint_items[pi];
            if(it->kind!=VIEW_PAINT_GROUP || !card_eligible(v,it->node))continue;
            const ViewNode *cn=&v->nodes[it->node];
            double pos=is_x?cn->x:cn->y;
            if(!have_first){first_pos=pos;have_first=true;stride=fmax(16.0,is_x?view_box_border_width(&cn->box):view_box_border_height(&cn->box));}
            else if(fabs(pos-first_pos)>1.0){stride=fabs(pos-first_pos);break;}
        }
        ov=(double)s->style->aster.overscan*stride;
    }else{
        ov=0.25*fmax(0.0,is_x?(right-left):(bottom-top));
    }
    ov+=extra_pad;
    if(is_x){left-=ov;right+=ov;}
    else{top-=ov;bottom+=ov;}
    return (AsterRect){left,top,fmax(0.0,right-left),fmax(0.0,bottom-top)};
}
/* Paint ownership differs from DOM/containing-block ancestry. Visit the actual
 * paint groups, so an out-of-flow descendant can keep its owning group visible
 * even when another ancestor's box is outside the viewport. No graphics objects
 * are created here; the flag fits existing ViewPaintItem tail padding. */
static AsterStatus visible_group(AsterView *v,uint32_t index,uint32_t canvas,unsigned depth,bool *visible)
{
    if(depth>256)return ASTER_LIMIT;
    const ViewNode *node=&v->nodes[index];
    bool is_strip=!v->filter_root && !v->layer_root && strip_eligible(v,index);
    AsterRect strip_ov={0};
    bool strip_has_cards=false;
    if(is_strip)strip_ov=strip_overscan_rect(v,index,0.0);
    *visible=index==v->nodes[0].first && canvas!=UINT32_MAX &&
        (view_paint_color(v->nodes[canvas].style,CSS_BACKGROUND_COLOR).a || view_paint_color_active(v->nodes[canvas].style,CSS_BACKGROUND_COLOR) || view_background_images(v->nodes[canvas].style));
    for(uint32_t i=node->paint_begin;i<node->paint_end;++i){
        ViewPaintItem *item=&v->paint_items[i];const ViewNode *n=&v->nodes[item->node];item->visible=true;
        if(item->kind==VIEW_PAINT_GROUP){
            if(n->style->values[CSS_OPACITY].data.number<=0 && !(n->style->animation_active&1)){
                item->visible=false;
                continue;
            }
            if(is_strip && card_eligible(v,item->node)){
                strip_has_cards=true;
                AsterRect cbox={n->x,n->y,view_box_border_width(&n->box),view_box_border_height(&n->box)};
                AsterRect screen=view_client_rect(v,item->node,cbox);
                if(!intersects(screen,strip_ov)){
                    item->visible=false;
                    continue;
                }
            }
            /* A filter may bring offscreen ink into view. Suppress viewport
             * culling inside it, while retaining CSS visibility on each leaf. */
            uint32_t enclosing=v->filter_root;
#if ASTER_CSS3D_ENABLE
            if(view_has_filter(n) || view_node_has_3d_local(v,item->node))v->filter_root=item->node;
#else
            if(view_has_filter(n))v->filter_root=item->node;
#endif
            AsterStatus status=visible_group(v,item->node,canvas,depth+1,&item->visible);
            v->filter_root=enclosing;
            if(status!=ASTER_OK)return status;
            if(view_has_backdrop(n) && css_computed_keyword(n->style,CSS_VISIBILITY,"visible"))item->visible=true;
        }
#if SVG_ENABLE
        /* SVG descendants can override inherited visibility independently;
         * the renderer must visit them even when the root itself is hidden.
         * Clipped SVG roots still cannot paint outside their content box. */
        else if(item->kind==VIEW_PAINT_SVG){
            AsterRect clip;
            if(view_clips(v,item->node,0) && view_clips(v,item->node,1) &&
               view_paint_visible_clip(v,item->node,true,&clip)){
                AsterRect content={n->x+n->box.border[VIEW_LEFT]+n->box.padding[VIEW_LEFT],
                                   n->y+n->box.border[VIEW_TOP]+n->box.padding[VIEW_TOP],
                                   n->box.content_width,n->box.content_height};
                item->visible=intersects(content,clip);
                if(!item->visible){
                    view_raster_clipped(v,item->node);
#if ENABLE_IFRAME
                    if(dom_is(n->node,"iframe"))view_iframe_release_surface(v,n->node);
#endif
                }
            }else item->visible=true;
        }
#endif
        else if(item->kind==VIEW_PAINT_SCROLLBAR){
            view_scrollbar_ranges(v,item->node,item->scrollbar_range);
            item->visible=(!item->node || css_computed_keyword(n->style,CSS_VISIBILITY,"visible")) &&
                (item->scrollbar_range[0]>=0 || item->scrollbar_range[1]>=0);
        }
        else if(n->style->values[CSS_VISIBILITY].keyword!=0)item->visible=false;
        else if(item->kind==VIEW_PAINT_ELLIPSIS)item->visible=item->paragraph->ellipsis!=NULL;
        else if(item->kind==VIEW_PAINT_OUTLINE){
            AsterRect clip;
            item->visible=n->has_bounds && (!view_paint_visible_clip(v,item->node,true,&clip) ||
                intersects(view_outline_bounds(n,n->bounds),clip));
            if(!item->visible)view_raster_clipped(v,item->node);
        }
        else if(item->kind==VIEW_PAINT_BOX){bool clipped;item->visible=box_visible(v,item,canvas,&clipped);if(clipped)view_raster_clipped(v,item->node);}
        else if(item->kind==VIEW_PAINT_TEXT){item->visible=view_paint_text_visible(v,item);if(!item->visible)view_raster_clipped(v,item->node);}
        else if(item->kind==VIEW_PAINT_IMAGE){
            AsterRect clip;
            if(view_paint_visible_clip(v,item->node,true,&clip)){
                AsterRect content={n->x+n->box.border[VIEW_LEFT]+n->box.padding[VIEW_LEFT],
                                   n->y+n->box.border[VIEW_TOP]+n->box.padding[VIEW_TOP],
                                   n->box.content_width,n->box.content_height};
                item->visible=intersects(content,clip);
                if(!item->visible){
                    view_raster_clipped(v,item->node);
#if ENABLE_IFRAME
                    if(dom_is(n->node,"iframe"))view_iframe_release_surface(v,n->node);
#endif
                }
            }else item->visible=true;
        }
        /* Controls keep their existing content-specific clipping. */
        *visible|=item->visible;
    }
    if(is_strip && strip_has_cards)*visible=true;
    return ASTER_OK;
}
static AsterStatus paint_group_content(AsterView *,uint32_t,AsterDrawNode *,uint32_t,unsigned,AsterDrawNode *);
#if ASTER_CSS3D_ENABLE
static AsterStatus paint_group_items_range(AsterView *,uint32_t,uint32_t,uint32_t,AsterDrawNode *,uint32_t,unsigned,AsterDrawNode *);
static AsterStatus paint_3d_context(AsterView *v,uint32_t index,AsterDrawNode *parent,uint32_t canvas,unsigned depth,AsterDrawNode *scope)
{
    if(depth>256)return ASTER_LIMIT;
    AsterDrawNode *ctx_parent=parent;
    uint32_t p_root=view_effect_parent(v,index);
    if(p_root!=UINT32_MAX){
        AsterStatus st=effects(v,effect(v,p_root,true),parent,&ctx_parent,0);
        if(st!=ASTER_OK)return st;
    }
    ViewPlane3D *planes=NULL;size_t count=0;
    AsterStatus status=view_collect_3d_planes(v,index,true,&planes,&count);
    if(status!=ASTER_OK)return status;
    for(size_t k=0;k<count;++k){
        const ViewPlane3D *pl=&planes[k];
        AsterDrawNode *pdraw=NULL;
        status=aster_draw_group(v->graphics,&pdraw);
        if(status==ASTER_OK)status=aster_draw_append(ctx_parent,pdraw);
        if(status==ASTER_OK){
            if(fabs(pl->h[6])>=1e-11 || fabs(pl->h[7])>=1e-11)
                status=aster_draw_perspective(pdraw,pl->h,pl->box);
            else
                status=transform_draw(pdraw,(CssAffine){pl->h[0],pl->h[3],pl->h[1],pl->h[4],pl->h[2],pl->h[5]});
        }
        if(status!=ASTER_OK)break;
        uint32_t prev_persp=v->persp_root;
        v->persp_root=pl->node;
        if(pl->is_slice){
            status=paint_group_items_range(v,pl->node,pl->item_begin,pl->item_end,pdraw,canvas,depth+1,pdraw);
        }else{
            AsterDrawNode *dst=pdraw;
            if(view_has_clip_shape(&v->nodes[pl->node]))
                status=view_clip_shape_apply(v,pl->node,pdraw,&dst);
            if(status==ASTER_OK)
                status=paint_group_content(v,pl->node,dst,canvas,depth+1,scope);
        }
        v->persp_root=prev_persp;
        if(status!=ASTER_OK)break;
    }
    aster_free(v->owner,planes);
    return status;
}
#endif
static AsterStatus paint_group(AsterView *v,uint32_t index,AsterDrawNode *parent,uint32_t canvas,unsigned depth,AsterDrawNode *scope)
{
    if(!v->filter_root && !v->layer_root && index &&
       ((v->nodes[index].stack_context==index &&
         (!css_computed_keyword(v->nodes[index].style,CSS_Z_INDEX,"auto") ||
          view_contains_contents(&v->nodes[index]))) ||
        (view_out_of_flow(&v->nodes[index]) && (v->nodes[index].style->animation_active & (1u | CSS_MOTION_TRANSFORM_MASK))) ||
        view_aster_z_wrap(v->nodes[index].style))){
        AsterDrawNode *z_wrap=NULL;
        AsterStatus zst=aster_draw_group(v->graphics,&z_wrap);
        if(zst==ASTER_OK)zst=aster_draw_append(parent,z_wrap);
        if(zst==ASTER_OK)zst=aster_draw_opacity(z_wrap,(uint8_t)lround(v->nodes[index].style->values[CSS_OPACITY].data.number*255));
        if(zst==ASTER_OK)zst=record(v,z_wrap,index,2);
        if(zst!=ASTER_OK)return zst;
        v->nodes[index].z_draw=z_wrap;
        parent=z_wrap;
    }
    if(!v->filter_root && !v->layer_root && !v->strip_root && !v->persp_root && index && card_eligible(v,index))
        v->has_standalone_cards=true;
    if(!v->filter_root && !v->layer_root && !v->strip_root && !v->persp_root && index){
#if ASTER_CSS3D_ENABLE
        if(view_is_3d_context_root(v,index))
            return paint_3d_context(v,index,parent,canvas,depth,scope);
        if(view_node_has_3d_local(v,index)){
            AsterDrawNode *position=NULL;
            AsterStatus status=effects(v,effect(v,index,false),parent,&position,0);
            if(status!=ASTER_OK)return status;
            v->persp_root=index;
            status=paint_group_content(v,index,position,canvas,depth,scope);
            v->persp_root=0;
            return status;
        }
#endif
        double h_tmp[9]; AsterRect b_tmp={0};
        if(view_node_persp_homography(v,index,h_tmp,&b_tmp)){
            AsterDrawNode *position=NULL;
            AsterStatus status=effects(v,effect(v,index,false),parent,&position,0);
            if(status!=ASTER_OK)return status;
            v->persp_root=index;
            status=paint_group_content(v,index,position,canvas,depth,scope);
            v->persp_root=0;
            return status;
        }
    }
    if(!v->filter_root && !v->layer_root && !v->strip_root && !v->persp_root && index && strip_eligible(v,index)){
        AsterDrawNode *position=NULL;
        AsterStatus status=effects(v,effect(v,index,false),parent,&position,0);
        if(status!=ASTER_OK)return status;
        if(v->strip_count<16)v->strip_nodes[v->strip_count++]=index;
        v->strip_root=index;
        status=paint_group_content(v,index,position,canvas,depth,scope);
        v->strip_root=0;
    v->persp_root=0;
        return status;
    }
    if(!v->layer_root && !v->filter_root && !v->strip_root && !v->persp_root && index && view_layer_candidate(v,index)){
        AsterDrawNode *position=NULL,*content=NULL;
        AsterStatus status=effects(v,effect(v,index,false),parent,&position,0);
        const CssComputed *style=v->nodes[index].style;
        if(status==ASTER_OK && !v->nodes[index].z_draw && (style->values[CSS_OPACITY].data.number<1 || (style->animation_active&1))){
            AsterDrawNode *opacity=NULL;
            status=aster_draw_group(v->graphics,&opacity);
            if(status==ASTER_OK)status=aster_draw_append(position,opacity);
            if(status==ASTER_OK)status=aster_draw_opacity(opacity,(uint8_t)lround(style->values[CSS_OPACITY].data.number*255));
            if(status==ASTER_OK)status=record(v,opacity,index,2);
            position=opacity;
        }
        if(status==ASTER_OK)status=aster_draw_group(v->graphics,&content);
        if(status==ASTER_OK)status=aster_draw_append(position,content);
        if(status!=ASTER_OK)return status;
        view_layer_bind(v,index,content);
        v->layer_root=index;
        status=paint_group_content(v,index,content,canvas,depth,scope);
        v->layer_root=0;
        return status;
    }
    if(!v->filter_root && !v->layer_root && !v->persp_root && !v->backdrop_painted && !v->ui &&
       index && v->nodes[index].z_draw && card_eligible(v,index) &&
       view_aster_cache_try_paint_card(v,index,v->nodes[index].z_draw)){
        return ASTER_OK;
    }
    return paint_group_content(v,index,parent,canvas,depth,scope);
}
static bool draw_in_subtree(const AsterDrawNode *node,const AsterDrawNode *root)
{
    for(const AsterDrawNode *p=node;p;p=p->parent)if(p==root)return true;
    return false;
}
static bool motion_slot_has_size_motion(const AsterView *v,uint32_t index)
{
    const ViewNode *node=&v->nodes[index];
    const CssMotionMask size_mask=(CssMotionMask)((1u<<CSS_MOTION_WIDTH_SLOT)|(1u<<CSS_MOTION_HEIGHT_SLOT));
    for(uint32_t j=index+1;j<node->subtree_end;++j){
        const CssComputed *s=v->nodes[j].style;
        if(s && (s->animation_active&size_mask))return true;
    }
    return false;
}
static bool motion_slot_clean(AsterView *v,uint32_t index)
{
    if(!index || index>=v->count)return false;
    const ViewNode *node=&v->nodes[index];
    if(node->paint_group!=index || view_has_filter(node) || view_has_backdrop(node) || view_has_mask(node->style))return false;
    if(node->style->values[CSS_OPACITY].data.number<1 || (node->style->animation_active&1))return false;
    for(uint32_t j=index;j<node->subtree_end;++j){
        const ViewNode *m=&v->nodes[j];
        if(m->paragraphs || m->ellipsis_hidden || m->control || view_bitmap_box(m) || m->transform || m->sticky_slot || m->scroll ||
           view_user_scrollable(v,j,0) || view_user_scrollable(v,j,1) ||
           view_has_filter(m) || view_has_backdrop(m) || view_has_mask(m->style) ||
           view_layer_candidate(v,j) || (m->style && view_background_images(m->style)) ||
           (m->style && (m->style->values[CSS_OPACITY].data.number<1 || (m->style->animation_active&1))))return false;
#if SVG_ENABLE
        if(view_svg(m))return false;
#endif
    }
    return true;
}
typedef struct {
    bool enabled;
    uint64_t t_box, t_text, t_img, t_svg, t_other;
    unsigned n_box, n_text, n_img, n_svg, n_other;
} PaintProf;
static PaintProf g_pprof;

static AsterStatus paint_group_items_range(AsterView *v,uint32_t index,uint32_t begin,uint32_t end,AsterDrawNode *group,uint32_t canvas,unsigned depth,AsterDrawNode *scope)
{
    AsterStatus status=ASTER_OK;
    Effect cached={UINT32_MAX,false};bool valid=false;AsterDrawNode *target=NULL;
    for(uint32_t i=begin;i<end && status==ASTER_OK;++i){
        const ViewPaintItem *item=&v->paint_items[i];ViewNode *n=&v->nodes[item->node];
        if(!item->visible){
            /* Keep an empty retained z_draw placeholder for offscreen strip cards
             * so incremental scrolling paints them into exact DOM order without rebuild. */
            if(index && index==v->strip_root && item->kind==VIEW_PAINT_GROUP && card_eligible(v,item->node) &&
               !v->filter_root && !v->layer_root){
                AsterDrawNode *z_wrap=NULL;
                status=aster_draw_group(v->graphics,&z_wrap);
                if(status==ASTER_OK)status=aster_draw_append(group,z_wrap);
                if(status==ASTER_OK)status=aster_draw_opacity(z_wrap,(uint8_t)lround(n->style->values[CSS_OPACITY].data.number*255));
                if(status==ASTER_OK)status=record(v,z_wrap,item->node,2);
                if(status==ASTER_OK)n->z_draw=z_wrap;
                valid=false;
            }
            continue;
        }
        if(v->has_ellipsis && n->ellipsis_hidden)continue;
        if(item->kind==VIEW_PAINT_GROUP){status=paint_group(v,item->node,group,canvas,depth+1,scope);valid=false;continue;}
#if ASTER_CSS3D_ENABLE
        if(v->persp_root && view_node_backface_hidden(v,item->node))continue;
#endif
        if(item->kind==VIEW_PAINT_SCROLLBAR && !item->node){status=view_scrollbar_paint(v,0,group);continue;}
        Effect start=effect(v,item->node,item->kind==VIEW_PAINT_ELLIPSIS || item->kind==VIEW_PAINT_CONTROL || item->kind==VIEW_PAINT_IMAGE || (view_svg(n) && item->kind!=VIEW_PAINT_OUTLINE));
        /* Reuse consecutive identical effects only: reusing a group across an
         * intervening paint item would silently change compositing order. */
        if(!valid || start.index!=cached.index || start.content!=cached.content){status=effects(v,start,group,&target,0);cached=start;valid=true;}
        if(status!=ASTER_OK)break;
        uint64_t ts=g_pprof.enabled?aster_now_ns(v->owner):0;
        if(item->kind==VIEW_PAINT_BOX){
            AsterDrawNode *box_target=target;
            if(n->kind!=VIEW_INLINE && n->style && n->style->aster.item==ASTER_ITEM_STATIC &&
               !v->filter_root && !v->layer_root && !v->strip_root &&
               !view_has_filter(n) && !view_has_backdrop(n) && !view_has_mask(n->style)){
                AsterDrawNode *sw=NULL;
                status=aster_draw_group(v->graphics,&sw);
                if(status==ASTER_OK)status=aster_draw_append(target,sw);
                if(status==ASTER_OK){
                    n->static_draw=sw;
                    box_target=sw;
                    if(v->static_count<16)v->static_nodes[v->static_count++]=item->node;
                }
            }
            if(status==ASTER_OK)status=n->kind==VIEW_INLINE ? inline_boxes(v,n,item->node,box_target) : box(v,n,item->node,box_target,item->node!=canvas,3,NULL,0);
            if(g_pprof.enabled){g_pprof.t_box+=aster_now_ns(v->owner)-ts;g_pprof.n_box++;}
        }
        else if(item->kind==VIEW_PAINT_TEXT){status=view_paint_paragraph(v,item,target); if(g_pprof.enabled){g_pprof.t_text+=aster_now_ns(v->owner)-ts;g_pprof.n_text++;}}
        else if(item->kind==VIEW_PAINT_ELLIPSIS){status=view_ellipsis_paint(v,item,target); if(g_pprof.enabled){g_pprof.t_other+=aster_now_ns(v->owner)-ts;g_pprof.n_other++;}}
        else if(item->kind==VIEW_PAINT_IMAGE){status=image_content(v,n,target); if(g_pprof.enabled){g_pprof.t_img+=aster_now_ns(v->owner)-ts;g_pprof.n_img++;}}
        else if(item->kind==VIEW_PAINT_CONTROL){status=view_control_paint(v,item->node,target); if(g_pprof.enabled){g_pprof.t_other+=aster_now_ns(v->owner)-ts;g_pprof.n_other++;}}
        else if(item->kind==VIEW_PAINT_OUTLINE){status=view_outline_paint(v,item->node,target); if(g_pprof.enabled){g_pprof.t_other+=aster_now_ns(v->owner)-ts;g_pprof.n_other++;}}
        else if(item->kind==VIEW_PAINT_SCROLLBAR){status=view_scrollbar_paint(v,item->node,target); if(g_pprof.enabled){g_pprof.t_other+=aster_now_ns(v->owner)-ts;g_pprof.n_other++;}}
#if SVG_ENABLE
        else if(item->kind==VIEW_PAINT_SVG){status=view_svg_paint(v,n,target); if(g_pprof.enabled){g_pprof.t_svg+=aster_now_ns(v->owner)-ts;g_pprof.n_svg++;}}
#endif
    }
    return status;
}
static AsterStatus paint_group_items(AsterView *v,uint32_t index,AsterDrawNode *group,uint32_t canvas,unsigned depth,AsterDrawNode *scope)
{ return paint_group_items_range(v,index,v->nodes[index].paint_begin,v->nodes[index].paint_end,group,canvas,depth,scope); }
AsterStatus view_paint_motion_slot(AsterView *v,uint32_t index,bool *updated)
{
    *updated=false;
    if(v->paint_dirty || v->filters || v->backdrop_painted || v->overscan_ready ||
       v->picker || v->paint_canvas!=canvas_source(v))return ASTER_OK;
    struct ViewMotionSlot *ms=v->motion_slots;
    while(ms && ms->node!=index)ms=ms->next;
    if(!ms || !motion_slot_clean(v,index))return ASTER_OK;
    bool visible=false;
    AsterStatus status=visible_group(v,index,ms->canvas,0,&visible);
    if(status!=ASTER_OK)return status;
    ViewScrollDraw **slink=&v->scroll_draws;
    while(*slink){
        ViewScrollDraw *r=*slink;
        if(draw_in_subtree(r->draw,ms->slot)){*slink=r->next;aster_free(v->owner,r);}
        else slink=&r->next;
    }
    view_paint_colors_unlink_draw(v,ms->slot);
    view_shadow_unlink_subtree(v,index,v->nodes[index].subtree_end);
    aster_draw_clear_children(ms->slot);
    if(visible)status=paint_group_items(v,index,ms->slot,ms->canvas,0,ms->slot);
    if(status==ASTER_OK)*updated=true;
    return status;
}
static AsterStatus paint_group_content(AsterView *v,uint32_t index,AsterDrawNode *parent,uint32_t canvas,unsigned depth,AsterDrawNode *scope)
{
    if(depth>256)return ASTER_LIMIT;
    const ViewNode *node=&v->nodes[index];AsterDrawNode *group=parent;
    AsterStatus status=ASTER_OK;
    if(index && index!=v->filter_root && index!=v->layer_root && !node->z_draw && (node->style->values[CSS_OPACITY].data.number<1 || (node->style->animation_active&1))){
        status=aster_draw_group(v->graphics,&group);
        if(status==ASTER_OK)status=aster_draw_append(parent,group);
        if(status==ASTER_OK)status=aster_draw_opacity(group,(uint8_t)lround(node->style->values[CSS_OPACITY].data.number*255));
        if(status==ASTER_OK)status=record(v,group,index,2);
    }
    if(status==ASTER_OK && index && index!=v->filter_root && node->style->sparse){
        const CssComputedValue *bm=css_sparse_value(node->style,CSS_MIX_BLEND_MODE);
        if(bm && bm->kind==CSS_COMPUTED_KEYWORD && bm->keyword>0 && bm->keyword<ASTER_BLEND_LUMINOSITY &&
           (bm->keyword<=ASTER_BLEND_PLUS_LIGHTER || v->graphics->backend==ASTER_ROMAN || v->graphics->backend==ASTER_CAIRO)){
            /* DEST_OUT is an internal operator, never a CSS keyword. */
            unsigned mode=bm->keyword+(bm->keyword>ASTER_BLEND_PLUS_LIGHTER);
            AsterDrawNode *bg=NULL;
            status=aster_draw_group(v->graphics,&bg);
            if(status==ASTER_OK)status=aster_draw_append(group,bg);
            if(status==ASTER_OK)status=aster_draw_blend_mode(bg,(AsterBlendMode)mode);
            if(status==ASTER_OK)group=bg;
        }
    }
    if(status==ASTER_OK && index && index!=v->filter_root && index!=v->layer_root){
        bool has_trail=node->parent!=UINT32_MAX && v->nodes[node->parent].style && v->nodes[node->parent].style->aster.scroll_trailing;
        uint8_t sfx=node->style->aster.scroll_effect;
        if(has_trail || (sfx && sfx!=ASTER_SCROLL_EFFECT_FADE_IN)){
            AsterDrawNode *fg=NULL;
            status=aster_draw_group(v->graphics,&fg);
            if(status==ASTER_OK)status=aster_draw_append(group,fg);
            if(status==ASTER_OK)status=apply_scroll_fx_node(v,index,fg,false);
            if(status==ASTER_OK)status=record(v,fg,index,5);
            if(status==ASTER_OK)group=fg;
        }
        if(status==ASTER_OK && sfx==ASTER_SCROLL_EFFECT_FADE_IN){
            AsterDrawNode *og=NULL;
            status=aster_draw_group(v->graphics,&og);
            if(status==ASTER_OK)status=aster_draw_append(group,og);
            if(status==ASTER_OK)status=apply_scroll_fx_node(v,index,og,true);
            if(status==ASTER_OK)status=record(v,og,index,6);
            if(status==ASTER_OK)group=og;
        }
    }
    if(status==ASTER_OK && index && view_clip_path_empty(node)){
        AsterDrawNode *hidden=NULL;
        status=aster_draw_group(v->graphics,&hidden);
        if(status==ASTER_OK)status=aster_draw_append(group,hidden);
        if(status==ASTER_OK)status=aster_draw_opacity(hidden,0);
        if(status!=ASTER_OK)return status;
        group=hidden;
    }
    if(index && index!=v->filter_root && view_has_mask(node->style)){
        AsterDrawNode *coverage=NULL,*coordinates=NULL,*content=NULL;
        if(status==ASTER_OK)status=aster_draw_mask_group(v->graphics,group,&coverage,&content);
        if(status==ASTER_OK)status=effects(v,effect(v,index,false),coverage,&coordinates,0);
        if(status==ASTER_OK)status=view_paint_mask(v,index,coordinates);
        if(status!=ASTER_OK)return status;
        group=content;
    }
    if(index && view_has_filter(node) && index!=v->filter_root){
        AsterDrawNode *output=NULL;AsterGraphics *source=NULL;
        if(status==ASTER_OK)status=effects(v,effect(v,index,false),group,&output,0);
        if(status==ASTER_OK)status=view_filter_scene(v,&source);
        if(status!=ASTER_OK)return status;
        uint32_t enclosing=v->filter_root;AsterGraphics *outer=v->graphics;
        AsterDrawNode *root=aster_graphics_root(source);
#if BACKDROP_FILTER_ENABLE
        if(view_has_backdrop(node)) {
            v->backdrop_painted=true;status=view_backdrop(v,index,scope,output,root,false);
            if(status!=ASTER_OK)return status;
        }
#endif
        v->filter_root=index;v->graphics=source;
        status=paint_group(v,index,root,canvas,depth+1,root);
        v->filter_root=enclosing;v->graphics=outer;
        if(status==ASTER_OK)status=view_filter_composite(v,index,source,node->style->values[CSS_FILTER].data.filter,output);
        return status;
    }
#if BACKDROP_FILTER_ENABLE
    if(status==ASTER_OK && index && index!=v->filter_root && view_has_backdrop(node)) {
        v->backdrop_painted=true;
        bool from_parent=(group!=parent);
        if(group==parent) {
            status=aster_draw_group(v->graphics,&group);
            if(status==ASTER_OK)status=aster_draw_append(parent,group);
        }
        AsterDrawNode *output=NULL;
        if(status==ASTER_OK)status=effects(v,effect(v,index,false),group,&output,0);
        if(status==ASTER_OK)status=view_backdrop(v,index,scope,output,output,from_parent);
    }
#endif
    if(group!=parent)scope=group;
    if(status==ASTER_OK && index==v->nodes[0].first && canvas!=UINT32_MAX){
        double radius[4][2]={{0}};status=view_background_paint(v,node,canvas,group,radius,true);
    }
    if(status==ASTER_OK && !v->filter_root && !v->layer_root && !v->backdrop_painted && !v->overscan_ready &&
       index && index!=v->nodes[0].first &&
       motion_slot_has_size_motion(v,index) && motion_slot_clean(v,index)){
        AsterDrawNode *slot=NULL;
        status=aster_draw_group(v->graphics,&slot);
        if(status==ASTER_OK)status=aster_draw_append(group,slot);
        if(status==ASTER_OK){
            struct ViewMotionSlot *ms=aster_allocate(v->owner,sizeof(*ms));
            if(!ms)return ASTER_NOMEM;
            *ms=(struct ViewMotionSlot){.next=v->motion_slots,.slot=slot,.node=index,.canvas=canvas};
            v->motion_slots=ms;
            return paint_group_items(v,index,slot,canvas,depth,slot);
        }
        return status;
    }
    if(status!=ASTER_OK)return status;
    return paint_group_items(v,index,group,canvas,depth,scope);
}
static uint32_t canvas_source(AsterView *v)
{
    uint32_t canvas=UINT32_MAX;
    for(uint32_t i=v->nodes[0].first;i!=UINT32_MAX;i=v->nodes[i].next)if(dom_is(v->nodes[i].node,"html")){
        canvas=i;
        if(!view_paint_color(v->nodes[i].style,CSS_BACKGROUND_COLOR).a && !view_background_images(v->nodes[i].style))for(uint32_t child=v->nodes[i].first;child!=UINT32_MAX;child=v->nodes[child].next)
            if(view_node_real(&v->nodes[child]) && dom_is(v->nodes[child].node,"body")){canvas=child;break;}
        break;
    }
    return canvas;
}
static void prepare_raster_spaces(AsterView *v)
{
    for(uint32_t i=1;i<v->count;++i){
        ViewNode *n=&v->nodes[i];
        if(!n->style)continue;
        if(n->style->aster.item==ASTER_ITEM_CARD && card_eligible(v,i)){
            n->raster_port=v->has_raster_ports=true;
            continue;
        }
        if(!n->transform)continue;
        if(view_layer_candidate(v,i)){
            n->raster_port=v->has_raster_ports=true;
            continue;
        }
        if(!(n->style->animation_active&CSS_MOTION_TRANSFORM_MASK) ||
           !view_clips(v,i,0) || !view_clips(v,i,1))continue;
        double w=view_box_border_width(&n->box),h=view_box_border_height(&n->box);
        if(w<=0 || h<=0 || w>v->width || h>v->height)continue;
        CssAffine m=view_client_matrix(v,i);
        if(m.a!=1 || m.d!=1 || m.b || m.c)continue;
        n->raster_port=intersects((AsterRect){n->x+m.e,n->y+m.f,w,h},(AsterRect){0,0,v->width,v->height});
        v->has_raster_ports|=n->raster_port;
    }
}
AsterStatus view_paint(AsterView *v,bool cull)
{
    ++v->scene_builds;
    uint32_t canvas=canvas_source(v);v->paint_canvas=canvas;
    bool visible=true;AsterStatus status=ASTER_OK;
    if(v->has_ellipsis){
        status=view_ellipsis_prepare(v);
        if(status!=ASTER_OK)return status;
    }
    ViewClipCache clip_cache;
    memset(&clip_cache,0,sizeof(clip_cache));
    ViewClipCache *prev_clip_cache=v->clip_cache;
    v->clip_cache=&clip_cache;
    if(cull)status=visible_group(v,0,canvas,0,&visible);
    else for(size_t i=0;i<v->paint_count;++i)v->paint_items[i].visible=true;
    if(status==ASTER_OK)status=aster_draw_transform(aster_graphics_root(v->graphics),
        (AsterTransform){v->pixel_ratio,0,0,v->pixel_ratio,0,0});
    aster_media_video_begin_paint(v->owner);
    if(status==ASTER_OK && visible)status=paint_group(v,0,aster_graphics_root(v->graphics),canvas,0,aster_graphics_root(v->graphics));
    aster_media_video_end_paint(v->owner);
    v->clip_cache=prev_clip_cache;
    return status==ASTER_OK ? view_select_overlay(v) : status;
}
/* Both an overscan margin and a complete moving port are optional retained
 * pixels. Retry once with ordinary viewport culling, including when the
 * backend first asks for memory during render rather than scene construction. */
static AsterStatus paint_viewport_only(AsterView *v)
{
    v->overscan_node=0;
    aster_node_release(v->last_overscan_dom);v->last_overscan_dom=NULL;
    view_paint_clear(v);
    return view_paint(v,true);
}
void view_canvas_changed(AsterView *v,AsterNode *node)
{
    ++v->image_change_gen;
    if(!v->paint_dirty && node && node->view_slot && node->view_slot<=v->count && node->document==v->document){
        uint32_t index=node->view_slot-1;
        for(struct ViewCanvasDraw *cd=v->canvas_draws;cd;cd=cd->next){
            if(cd->node==index){
                if(!cd->dirty){
                    cd->dirty=true;
                    v->canvas_dirty=true;
                    view_damage_box(v,index);
                }
                return;
            }
        }
        const ViewNode *n=&v->nodes[index];
        if(n->laid_out && n->style){
            if(!css_computed_keyword(n->style,CSS_VISIBILITY,"visible") || view_hidden_by_opacity(v,index))
                return;
            AsterRect clip;
            if(view_paint_visible_clip(v,index,true,&clip)){
                AsterRect content={n->x+n->box.border[VIEW_LEFT]+n->box.padding[VIEW_LEFT],
                                   n->y+n->box.border[VIEW_TOP]+n->box.padding[VIEW_TOP],
                                   n->box.content_width,n->box.content_height};
                if(!intersects(content,clip))return;
            }
            AsterRect bar_rect;
            if(view_media_video_bar_only_rect(v,index,&bar_rect)){
                view_damage_visible_bounds(v,index,bar_rect);
                v->paint_dirty=true;
                return;
            }
        }
    }
    view_damage_node(v,node);
    v->paint_dirty=true;
}
static AsterStatus view_canvas_repaint_in_place(AsterView *v)
{
    if(!v->canvas_dirty)return ASTER_OK;
    v->canvas_dirty=false;
    if(v->overscan_ready || view_effects_intersect_damage(v)){
        v->paint_dirty=true;
        return ASTER_OK;
    }
    static int cprof_env=-1;
    if(cprof_env<0)cprof_env=getenv("ASTER_ACC2D_PROF")!=NULL?1:0;
    bool cprof_rec=ASTER_PROF_CUR(v->owner)!=NULL;
    bool cprof_any=(cprof_env!=0) || cprof_rec;
    uint64_t t0=cprof_any?aster_now_ns(v->owner):0;
    unsigned updated=0;
    for(struct ViewCanvasDraw *cd=v->canvas_draws;cd;cd=cd->next){
        if(!cd->dirty)continue;
        cd->dirty=false;
        if(cd->node>=v->count || !cd->draw || cd->draw->graphics!=v->graphics || !cd->image){
            v->paint_dirty=true;
            return ASTER_OK;
        }
        ViewNode *n=&v->nodes[cd->node];
        if(!n->node || !dom_is(n->node,"canvas") || !dom_canvas_has_any_context(n->node) ||
           dom_canvas_any_lost(n->node)){
            v->paint_dirty=true;
            return ASTER_OK;
        }
#if ASTER_ENABLE_3D && ASTER_BACKEND_GPU
        if(!cd->image->bitmap && !cd->image->hw_surface){
            if(v->graphics->backend==ASTER_GPU && v->graphics->domain &&
               v->graphics->domain->gpu_attached && v->graphics->domain->gpu_device.import_external_texture){
                AsterGpuExternalTextureDesc ext;
                if(dom_canvas_3d_export_gpu_texture(n->node,true,&ext) &&
                   ext.width==cd->width && ext.height==cd->height){
                    AsterGpuDevice *dev=&v->graphics->domain->gpu_device;
                    AsterGpuTexture *gtex=NULL;
                    if(dev->import_external_texture(dev->context,&ext,&gtex)==ASTER_OK && gtex){
                        aster_gpu_release_image(v->graphics,cd->image);
                        ++cd->image->revision;
                        cd->image->gpu_texture=gtex;
                        cd->image->gpu_texture_revision=cd->image->revision;
                        cd->image->layer_hash=dom_canvas_any_revision(n->node);
                        cd->image->layer_hash_revision=cd->image->revision;
                        cd->image->layer_hash_valid=true;
                        ++cd->draw->revision;
                        ++updated;
                        continue;
                    }
                }
            }
            v->paint_dirty=true;
            return ASTER_OK;
        }
#endif
        AsterBitmap *bitmap=NULL;
        AsterStatus status=dom_canvas_any_snapshot(n->node,true,&bitmap);
        if(status!=ASTER_OK)return status;
        AsterImageSize sz=aster_bitmap_size(bitmap);
        if(!bitmap || sz.width!=cd->width || sz.height!=cd->height){
            aster_bitmap_release(bitmap);
            v->paint_dirty=true;
            return ASTER_OK;
        }
        status=aster_image_set_bitmap(cd->image,bitmap);
        aster_bitmap_release(bitmap);
        if(status!=ASTER_OK)return status;
        ++cd->draw->revision;
        ++updated;
    }
    if(cprof_any && updated){
        uint64_t cdt=aster_now_ns(v->owner)-t0;
        if(cprof_env)
            fprintf(stderr,"  [PROF:canvas_inplace] n=%u dt=%.2fms\n",updated,cdt/1e6);
#if ASTER_INSPECTOR_ENABLE
        if(cprof_rec){
            AsterFrameProf *fp=ASTER_PROF_CUR(v->owner);
            fp->paint_canvas_inplace_ns+=cdt;
            fp->paint_canvas_inplace_cnt+=updated;
        }
#endif
    }
    return ASTER_OK;
}
static AsterStatus materialize_deferred_card(AsterView *v,uint32_t c)
{
    ViewNode *cn=&v->nodes[c];
    if(!cn->deferred_card_layout)return ASTER_OK;
    cn->deferred_card_layout=false;
    ViewBox exterior=cn->box;
    double x=cn->x,y=cn->y;
    uint32_t pp=cn->positioning_parent;
    ViewOverride ov={
        .width=exterior.content_width,
        .height=exterior.content_height,
        .formatting_context=true,
        .shrink_width=true,
        .height_definite=true
    };
    AsterStatus st=view_layout_box(v,c,exterior.content_width,exterior.content_height,&ov,0);
    if(st!=ASTER_OK)return st;
    cn->x=x;cn->y=y;cn->positioning_parent=pp;cn->coords_global=true;
    view_coordinates(v,c,cn->subtree_end,true);
    st=view_geometry_range(v,c,cn->subtree_end);
    if(st!=ASTER_OK)return st;
#if SVG_ENABLE
    bool has_card_svg=false;
    for(uint32_t j=c;j<cn->subtree_end;++j){
        if(view_svg(&v->nodes[j]) && v->nodes[j].laid_out){
            v->nodes[j].svg_dirty=true;
            v->svg_dirty=true;
            v->has_svg=true;
            has_card_svg=true;
        }
    }
    if(has_card_svg){
        st=view_svg_update(v);
        if(st!=ASTER_OK)return st;
    }
#endif
    return ASTER_OK;
}
static AsterStatus materialize_visible_deferred_cards(AsterView *v)
{
    if(!v->has_deferred_card_layout)return ASTER_OK;
    bool any=false;
    for(uint32_t i=1;i<v->count;++i){
        if(!v->nodes[i].deferred_card_layout)continue;
        uint32_t p=v->nodes[i].parent;
        if(!p || p>=v->count || !strip_eligible(v,p))continue;
        AsterRect ov=strip_overscan_rect(v,p,0.0);
        ViewNode *cn=&v->nodes[i];
        AsterRect cbox={cn->x,cn->y,view_box_border_width(&cn->box),view_box_border_height(&cn->box)};
        if(intersects(view_client_rect(v,i,cbox),ov)){
            AsterStatus st=materialize_deferred_card(v,i);
            if(st!=ASTER_OK)return st;
            any=true;
        }
    }
    if(any){
        AsterStatus st=view_paint_order(v);
        if(st!=ASTER_OK)return st;
        if(v->has_ellipsis)st=view_ellipsis_prepare(v);
        return st;
    }
    return ASTER_OK;
}
AsterStatus view_prepare_paint(AsterView *v)
{
    if(v->background_dirty && !v->paint_dirty){
        AsterStatus status=view_paint_colors(v);if(status!=ASTER_OK)return status;
    }
    v->background_dirty=false;
    if(v->canvas_dirty && !v->paint_dirty){
        AsterStatus status=view_canvas_repaint_in_place(v);if(status!=ASTER_OK)return status;
    }
    if(!v->paint_dirty)return ASTER_OK;
    view_paint_clear(v);
    if(v->has_deferred_card_layout){
        AsterStatus mst=materialize_visible_deferred_cards(v);
        if(mst!=ASTER_OK)return mst;
    }
    if(v->overscan_pixels && !v->overscan_node && v->last_overscan_dom){
        uint32_t slot=v->last_overscan_dom->view_slot;
        if(slot && slot<=v->count && v->nodes[slot-1].node==v->last_overscan_dom &&
           !v->nodes[slot-1].control && view_clips(v,slot-1,0) && view_clips(v,slot-1,1)){
            CssAffine m=view_client_matrix(v,slot-1);
            if(m.a==1 && m.d==1 && !m.b && !m.c)v->overscan_node=slot-1;
        }else{
            aster_node_release(v->last_overscan_dom);
            v->last_overscan_dom=NULL;
        }
    }
    v->building_overscan=v->overscan_node!=0;
    if(!v->building_overscan)prepare_raster_spaces(v);
    static int pprof_env=-1;
    if(pprof_env<0)pprof_env=getenv("ASTER_ACC2D_PROF")!=NULL?1:0;
    bool pprof_rec=ASTER_PROF_CUR(v->owner)!=NULL;
    bool prof=(pprof_env!=0) || pprof_rec;
    if(prof)g_pprof=(PaintProf){.enabled=true};
    AsterStatus status=view_paint(v,true);
    if(prof){
        if(pprof_env){
            fprintf(stderr,"  [PROF:paint] box=%.2fms(%u) text=%.2fms(%u) img=%.2fms(%u) svg=%.2fms(%u) other=%.2fms(%u)\n",
                    g_pprof.t_box/1e6,g_pprof.n_box,g_pprof.t_text/1e6,g_pprof.n_text,
                    g_pprof.t_img/1e6,g_pprof.n_img,g_pprof.t_svg/1e6,g_pprof.n_svg,
                    g_pprof.t_other/1e6,g_pprof.n_other);
        }
#if ASTER_INSPECTOR_ENABLE
        if(pprof_rec){
            AsterFrameProf *fp=ASTER_PROF_CUR(v->owner);
            fp->paint_box_ns+=g_pprof.t_box; fp->paint_box_cnt+=g_pprof.n_box;
            fp->paint_text_ns+=g_pprof.t_text; fp->paint_text_cnt+=g_pprof.n_text;
            fp->paint_img_ns+=g_pprof.t_img; fp->paint_img_cnt+=g_pprof.n_img;
            fp->paint_svg_ns+=g_pprof.t_svg; fp->paint_svg_cnt+=g_pprof.n_svg;
            fp->paint_other_ns+=g_pprof.t_other; fp->paint_other_cnt+=g_pprof.n_other;
        }
#endif
        g_pprof.enabled=false;
    }
    v->building_overscan=false;
    if(status==ASTER_OK && v->overscan_node){
        view_scroll_offset(v,v->overscan_node,&v->overscan_x,&v->overscan_y);
        CssAffine m=view_client_matrix(v,v->overscan_node);
        v->overscan_ready=m.a==1 && m.d==1 && !m.b && !m.c && !v->motion_clip;
    }
    if(status==ASTER_NOMEM && (v->overscan_node || v->has_raster_ports))
        status=paint_viewport_only(v);
    if(status==ASTER_OK)v->paint_dirty=false;
    else{view_paint_clear(v);v->dirty=true;}
    return status;
}

AsterStatus view_render_region(AsterView *v,AsterPixelRect region)
{
    for(;;){
        AsterStatus status=view_compositor_draw(v,region);
        /* A backend can allocate masks and native paints lazily on its first
         * draw. Release the optional margin and repaint the same destination. */
        if(status!=ASTER_NOMEM || (!v->overscan_node && !v->has_raster_ports))return status;
        status=paint_viewport_only(v);
        if(status!=ASTER_OK){view_paint_clear(v);v->dirty=v->paint_dirty=true;return status;}
    }
}
void view_paint_unlink_range(AsterView *v,uint32_t first,uint32_t end)
{
    ViewScrollDraw **slink=&v->scroll_draws;
    while(*slink){
        ViewScrollDraw *r=*slink;
        if(r->node>=first && r->node<end){*slink=r->next;aster_free(v->owner,r);}
        else slink=&r->next;
    }
    struct ViewMotionSlot **mlink=&v->motion_slots;
    while(*mlink){
        struct ViewMotionSlot *ms=*mlink;
        if(ms->node>=first && ms->node<end){*mlink=ms->next;aster_free(v->owner,ms);}
        else mlink=&ms->next;
    }
    struct ViewCanvasDraw **clink=&v->canvas_draws;
    while(*clink){
        struct ViewCanvasDraw *cd=*clink;
        if(cd->node>=first && cd->node<end){*clink=cd->next;aster_free(v->owner,cd);}
        else clink=&cd->next;
    }
    for(unsigned k=0;k<v->bg_grad_count;){
        if(v->bg_grad_nodes[k]>=first && v->bg_grad_nodes[k]<end)
            v->bg_grad_nodes[k]=v->bg_grad_nodes[--v->bg_grad_count];
        else ++k;
    }
    for(unsigned k=0;k<v->strip_count;){
        if(v->strip_nodes[k]>=first && v->strip_nodes[k]<end)
            v->strip_nodes[k]=v->strip_nodes[--v->strip_count];
        else ++k;
    }
    for(unsigned k=0;k<v->static_count;){
        if(v->static_nodes[k]>=first && v->static_nodes[k]<end)
            v->static_nodes[k]=v->static_nodes[--v->static_count];
        else ++k;
    }
}
void view_paint_remap_nodes(AsterView *v,uint32_t pos,int32_t delta)
{
    for(ViewScrollDraw *r=v->scroll_draws;r;r=r->next)if(r->node>=pos)r->node=(uint32_t)((int32_t)r->node+delta);
    for(struct ViewMotionSlot *ms=v->motion_slots;ms;ms=ms->next)if(ms->node>=pos)ms->node=(uint32_t)((int32_t)ms->node+delta);
    for(struct ViewCanvasDraw *cd=v->canvas_draws;cd;cd=cd->next)if(cd->node>=pos)cd->node=(uint32_t)((int32_t)cd->node+delta);
    for(unsigned k=0;k<v->bg_grad_count;++k)if(v->bg_grad_nodes[k]>=pos)v->bg_grad_nodes[k]=(uint32_t)((int32_t)v->bg_grad_nodes[k]+delta);
    for(unsigned k=0;k<v->strip_count;++k)if(v->strip_nodes[k]>=pos)v->strip_nodes[k]=(uint32_t)((int32_t)v->strip_nodes[k]+delta);
    for(unsigned k=0;k<v->static_count;++k)if(v->static_nodes[k]>=pos)v->static_nodes[k]=(uint32_t)((int32_t)v->static_nodes[k]+delta);
    if(v->paint_canvas!=UINT32_MAX && v->paint_canvas>=pos)v->paint_canvas=(uint32_t)((int32_t)v->paint_canvas+delta);
    if(v->overflow_source!=UINT32_MAX && v->overflow_source>=pos)v->overflow_source=(uint32_t)((int32_t)v->overflow_source+delta);
    view_paint_colors_remap_nodes(v,pos,delta);
    view_shadow_remap_nodes(v,pos,delta);
    view_text_shadow_remap_nodes(v,pos,delta);
    view_background_remap_nodes(v,pos,delta);
    view_range_remap_nodes(v,pos,delta);
    view_group_remap_nodes(&v->compositor,pos,delta);
    view_layers_remap_nodes(&v->compositor,pos,delta);
#if SVG_ENABLE
    view_svg_remap_nodes(v,pos,delta);
#endif
}
static uint32_t find_enclosing_strip(const AsterView *v,uint32_t index)
{
    for(unsigned k=0;k<v->strip_count;++k){
        uint32_t s=v->strip_nodes[k];
        if(s<v->count && index>s && index<v->nodes[s].subtree_end)return s;
    }
    return 0;
}
static void clear_z_group_subtree(AsterView *v,uint32_t index,AsterDrawNode *z)
{
    ViewNode *n=&v->nodes[index];
    ViewScrollDraw **slink=&v->scroll_draws;
    while(*slink){
        ViewScrollDraw *r=*slink;
        if(r->draw!=z && draw_in_subtree(r->draw,z)){*slink=r->next;aster_free(v->owner,r);}
        else slink=&r->next;
    }
    struct ViewMotionSlot **mlink=&v->motion_slots;
    while(*mlink){
        struct ViewMotionSlot *ms=*mlink;
        if(ms->node>=index && ms->node<n->subtree_end){*mlink=ms->next;aster_free(v->owner,ms);}
        else mlink=&ms->next;
    }
    struct ViewCanvasDraw **clink=&v->canvas_draws;
    while(*clink){
        struct ViewCanvasDraw *cd=*clink;
        if(cd->node>=index && cd->node<n->subtree_end){*clink=cd->next;aster_free(v->owner,cd);}
        else clink=&cd->next;
    }
    view_paint_colors_unlink_range(v,index,n->subtree_end);
    view_shadow_unlink_subtree(v,index,n->subtree_end);
    view_text_shadow_unlink_range(v,index,n->subtree_end);
    view_background_unlink_range(v,index,n->subtree_end);
#if SVG_ENABLE
    view_svg_unlink_range(v,index,n->subtree_end);
#endif
    view_aster_cache_detach_range(v,index+1,n->subtree_end,false);
    for(uint32_t j=index+1;j<n->subtree_end;++j){
        v->nodes[j].z_draw=NULL;
        v->nodes[j].static_draw=NULL;
    }
    aster_draw_clear_children(z);
}
AsterStatus view_repaint_z_group(AsterView *v,uint32_t index)
{
    if(!index || index>=v->count)return ASTER_INVALID;
    ViewNode *n=&v->nodes[index];
    AsterDrawNode *z=n->z_draw;
    if(!z)return ASTER_INVALID;
    view_aster_cache_invalidate_node(&v->compositor,n->node);
    clear_z_group_subtree(v,index,z);
    uint32_t saved_strip=v->strip_root;
    uint32_t enc=find_enclosing_strip(v,index);
    if(enc)v->strip_root=enc;
    AsterStatus status=ASTER_OK;
    bool visible=false;
    if(status==ASTER_OK)status=visible_group(v,index,v->paint_canvas,0,&visible);
    if(status==ASTER_OK && visible)
        status=paint_group_content(v,index,z,v->paint_canvas,0,z);
    v->strip_root=saved_strip;
    if(status==ASTER_OK)
        status=aster_draw_opacity(z,(uint8_t)lround(n->style->values[CSS_OPACITY].data.number*255));
    return status;
}
bool view_unmount_z_group(AsterView *v,uint32_t index)
{
    if(!index || index>=v->count)return false;
    ViewNode *n=&v->nodes[index];
    AsterDrawNode *z=n->z_draw;
    if(!z)return false;
    view_aster_cache_invalidate_node(&v->compositor,n->node);
    clear_z_group_subtree(v,index,z);
    ViewScrollDraw **slink=&v->scroll_draws;
    while(*slink){
        ViewScrollDraw *r=*slink;
        if(r->draw==z || r->node==index){*slink=r->next;aster_free(v->owner,r);}
        else slink=&r->next;
    }
    aster_draw_destroy(z);
    n->z_draw=NULL;
    return true;
}
AsterStatus view_mount_z_group(AsterView *v,uint32_t index,bool *mounted)
{
    *mounted=false;
    if(!v || !v->graphics || !index || index>=v->count)return ASTER_OK;
    ViewNode *n=&v->nodes[index];
    if(n->z_draw || !n->style)return ASTER_OK;
    bool will_wrap=(n->stack_context==index && !css_computed_keyword(n->style,CSS_Z_INDEX,"auto")) ||
        (view_out_of_flow(n) && (n->style->animation_active & (1u | CSS_MOTION_TRANSFORM_MASK))) ||
        view_aster_z_wrap(n->style);
    if(!will_wrap)return ASTER_OK;
    uint32_t sc=n->parent!=UINT32_MAX ? v->nodes[n->parent].stack_context : 0;
    if(sc>=v->count)return ASTER_OK;
    AsterDrawNode *parent_draw=(sc<=1) ? aster_graphics_root(v->graphics) : v->nodes[sc].z_draw;
    if(!parent_draw)return ASTER_OK;
    const ViewNode *scn=&v->nodes[sc];
    uint32_t pos_pi=UINT32_MAX;
    for(uint32_t pi=scn->paint_begin;pi<scn->paint_end;++pi){
        if(v->paint_items[pi].kind==VIEW_PAINT_GROUP && v->paint_items[pi].node==index){
            pos_pi=pi;
            break;
        }
    }
    if(pos_pi==UINT32_MAX)return ASTER_OK;
    /* Find exact sibling z_draw anchor in parent_draw: every later visible item in sc
     * must also own a direct z_draw child under parent_draw (or none exist after index). */
    AsterDrawNode *next_z=NULL;
    for(uint32_t pi=pos_pi+1;pi<scn->paint_end;++pi){
        const ViewPaintItem *it=&v->paint_items[pi];
        if(it->kind==VIEW_PAINT_GROUP){
            AsterDrawNode *zd=v->nodes[it->node].z_draw;
            if(!zd){
                const ViewNode *gn=&v->nodes[it->node];
                if(gn->style && gn->style->values[CSS_OPACITY].data.number<=0 && !(gn->style->animation_active&1))
                    continue;
                return ASTER_OK;
            }
            if(zd->parent!=parent_draw)return ASTER_OK;
            if(!next_z)next_z=zd;
        }else{
            return ASTER_OK;
        }
    }
    bool vis=false;
    AsterStatus status=visible_group(v,index,v->paint_canvas,0,&vis);
    if(status!=ASTER_OK)return status;
    if(!vis){
        *mounted=true;
        return ASTER_OK;
    }
    status=paint_group(v,index,parent_draw,v->paint_canvas,0,parent_draw);
    if(status!=ASTER_OK)return status;
    if(n->z_draw && next_z){
        aster_draw_move_after(parent_draw,n->z_draw,next_z->prev);
    }
    v->paint_items[pos_pi].visible=true;
    *mounted=true;
    return ASTER_OK;
}
AsterStatus view_strip_update_window(AsterView *v)
{
    if(!v->strip_count || v->paint_dirty || v->filters || v->backdrop_painted)return ASTER_OK;
    for(unsigned k=0;k<v->strip_count;++k){
        uint32_t s=v->strip_nodes[k];
        if(!s || s>=v->count || !strip_eligible(v,s)){
            v->paint_dirty=true;
            return ASTER_OK;
        }
        ViewNode *sn=&v->nodes[s];
        if(sn->style->values[CSS_OPACITY].data.number<=0 && !(sn->style->animation_active&1))continue;
        AsterRect ov=strip_overscan_rect(v,s,0.0);
        AsterRect evict_ov=strip_overscan_rect(v,s,64.0);
        if(v->has_deferred_card_layout){
            bool mat=false;
            for(uint32_t pi=sn->paint_begin;pi<sn->paint_end;++pi){
                ViewPaintItem *it=&v->paint_items[pi];
                if(it->kind!=VIEW_PAINT_GROUP || !card_eligible(v,it->node))continue;
                uint32_t c=it->node;
                ViewNode *cn=&v->nodes[c];
                if(!cn->deferred_card_layout)continue;
                AsterRect cbox={cn->x,cn->y,view_box_border_width(&cn->box),view_box_border_height(&cn->box)};
                if(intersects(view_client_rect(v,c,cbox),ov)){
                    AsterStatus st=materialize_deferred_card(v,c);
                    if(st!=ASTER_OK)return st;
                    mat=true;
                }
            }
            if(mat){
                AsterStatus st=view_paint_order(v);
                if(st!=ASTER_OK)return st;
                if(v->has_ellipsis){st=view_ellipsis_prepare(v);if(st!=ASTER_OK)return st;}
                for(size_t pi=0;pi<v->paint_count;++pi){
                    ViewPaintItem *item=&v->paint_items[pi];
                    if(item->kind==VIEW_PAINT_GROUP){
                        const ViewNode *gn=&v->nodes[item->node];
                        item->visible=gn->z_draw!=NULL ? (gn->z_draw->first!=NULL) :
                            (gn->style && (gn->style->values[CSS_OPACITY].data.number>0 || (gn->style->animation_active&1)));
                    }
                }
            }
        }
        for(uint32_t pi=sn->paint_begin;pi<sn->paint_end;++pi){
            ViewPaintItem *it=&v->paint_items[pi];
            if(it->kind!=VIEW_PAINT_GROUP || !card_eligible(v,it->node))continue;
            uint32_t c=it->node;
            ViewNode *cn=&v->nodes[c];
            if(!cn->z_draw)continue;
            AsterRect cbox={cn->x,cn->y,view_box_border_width(&cn->box),view_box_border_height(&cn->box)};
            AsterRect screen=view_client_rect(v,c,cbox);
            bool painted=cn->z_draw->first!=NULL;
            if(!painted && intersects(screen,ov)){
                if(cn->style->values[CSS_OPACITY].data.number<=0 && !(cn->style->animation_active&1))continue;
                if(!v->filter_root && !v->layer_root && !v->backdrop_painted && !v->ui &&
                   view_aster_cache_try_paint_card(v,c,cn->z_draw)){
                    it->visible=true;
                    continue;
                }
                v->strip_root=s;
                bool vis=false;
                AsterStatus st=visible_group(v,c,v->paint_canvas,0,&vis);
                if(st==ASTER_OK && vis)
                    st=paint_group_content(v,c,cn->z_draw,v->paint_canvas,0,cn->z_draw);
                v->strip_root=0;
    v->persp_root=0;
                if(st!=ASTER_OK)return st;
                it->visible=vis;
            }else if(painted && !intersects(screen,evict_ov)){
                /* Keep cards that are still warm in the LRU texture pool intact
                 * for 0ms hit on scroll-back; evict draw trees of cold cards. */
                if(!view_aster_cache_has_card(&v->compositor,cn->node)){
                    clear_z_group_subtree(v,c,cn->z_draw);
                    it->visible=false;
                }
            }
        }
    }
    return ASTER_OK;
}
bool view_reorder_z_siblings(AsterView *v,uint32_t parent_group,uint8_t target_phase)
{
    if(parent_group>=v->count)return false;
    const ViewNode *pg=&v->nodes[parent_group];
    AsterDrawNode *z_parent=NULL,*anchor=NULL;
    bool found_any=false;
    for(uint32_t i=pg->paint_begin;i<pg->paint_end;++i){
        ViewPaintItem *item=&v->paint_items[i];
        if(item->phase!=target_phase)continue;
        if(item->kind!=VIEW_PAINT_GROUP)return false;
        AsterDrawNode *zd=v->nodes[item->node].z_draw;
        if(!zd || !zd->parent)return false;
        item->visible=true;
        if(!z_parent){
            z_parent=zd->parent;
            AsterDrawNode *first_z=NULL;
            for(AsterDrawNode *c=z_parent->first;c;c=c->next){
                for(uint32_t k=pg->paint_begin;k<pg->paint_end;++k){
                    if(v->paint_items[k].phase==target_phase && v->paint_items[k].kind==VIEW_PAINT_GROUP &&
                       v->nodes[v->paint_items[k].node].z_draw==c){
                        first_z=c;break;
                    }
                }
                if(first_z)break;
            }
            anchor=first_z?first_z->prev:NULL;
            found_any=true;
        }else if(zd->parent!=z_parent)return false;
        aster_draw_move_after(z_parent,zd,anchor);
        anchor=zd;
    }
    return found_any;
}
bool view_paint_reorder_z(AsterView *v,const ViewPaintItem *before,size_t before_count)
{
    if(!before || v->paint_count!=before_count)return false;
    for(size_t k=0;k<before_count;){
        const ViewPaintItem *b=&before[k];
        ViewPaintItem *a=&v->paint_items[k];
        if(b->group==a->group && b->node==a->node && b->kind==a->kind && b->phase==a->phase){
            a->visible=b->visible;
            ++k;
            continue;
        }
        uint32_t group=a->group;
        uint8_t phase=a->phase;
        size_t run_start=k,run_end=k;
        while(run_start>0 && before[run_start-1].group==group && before[run_start-1].phase==phase &&
              v->paint_items[run_start-1].group==group && v->paint_items[run_start-1].phase==phase)
            --run_start;
        while(run_end<before_count && v->paint_items[run_end].group==group && v->paint_items[run_end].phase==phase)
            ++run_end;
        size_t m=run_end-run_start;
        if(m<2 || m>64)return false;
        bool matched[64]={0};
        AsterDrawNode *z_parent=NULL;
        AsterDrawNode *first_vis=NULL,*prev_vis=NULL;
        for(size_t i=0;i<m;++i){
            const ViewPaintItem *bi=&before[run_start+i];
            ViewPaintItem *ai=&v->paint_items[run_start+i];
            if(bi->group!=group || bi->phase!=phase || bi->kind!=VIEW_PAINT_GROUP ||
               ai->group!=group || ai->phase!=phase || ai->kind!=VIEW_PAINT_GROUP)
                return false;
            if(bi->visible){
                AsterDrawNode *zd=v->nodes[bi->node].z_draw;
                if(!zd || !zd->parent)return false;
                if(!z_parent)z_parent=zd->parent;
                else if(zd->parent!=z_parent)return false;
                if(!first_vis)first_vis=zd;
                else if(prev_vis->next!=zd)return false;
                prev_vis=zd;
            }
        }
        for(size_t i=0;i<m;++i){
            ViewPaintItem *ai=&v->paint_items[run_start+i];
            size_t found=SIZE_MAX;
            for(size_t j=0;j<m;++j){
                if(!matched[j] && before[run_start+j].node==ai->node){found=j;break;}
            }
            if(found==SIZE_MAX)return false;
            matched[found]=true;
            ai->visible=before[run_start+found].visible;
            if(ai->visible){
                AsterDrawNode *zd=v->nodes[ai->node].z_draw;
                if(!zd || zd->parent!=z_parent)return false;
            }
        }
        if(z_parent && first_vis){
            AsterDrawNode *after=first_vis->prev;
            for(size_t i=0;i<m;++i){
                const ViewPaintItem *ai=&v->paint_items[run_start+i];
                if(!ai->visible)continue;
                AsterDrawNode *zd=v->nodes[ai->node].z_draw;
                aster_draw_move_after(z_parent,zd,after);
                after=zd;
            }
            for(size_t i=0;i<m;++i){
                if(v->paint_items[run_start+i].node!=before[run_start+i].node)
                    view_damage_box(v,v->paint_items[run_start+i].node);
            }
        }
        k=run_end;
    }
    return true;
}
