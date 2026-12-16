/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "walk.h"
#include "../graphics/gfx_internal.h"
#include "paint_server.h"
#include "clip.h"
#include <math.h>
static AsterTransform transform(SvgMatrix m)
{return (AsterTransform){(float)m.a,(float)m.b,(float)m.c,(float)m.d,(float)m.e,(float)m.f};}
static AsterStatus group(Render *r,AsterDrawNode *parent,AsterDrawNode **out)
{
    if(!r->graphics){*out=NULL;return ASTER_OK;}
    AsterStatus s=aster_draw_group(r->graphics,out);
    if(s==ASTER_OK)s=aster_draw_append(parent,*out);
    if(s!=ASTER_OK && *out){aster_draw_destroy_detached(*out);*out=NULL;}
    return s;
}
static AsterStatus path(Render *r,const SvgGeometry *g,AsterPath **out)
{
    AsterStatus s=aster_path_create(r->graphics,out);
    if(s==ASTER_OK)s=aster_path_set(*out,g->commands,g->count);
    if(s!=ASTER_OK && *out){(void)aster_path_destroy(*out);*out=NULL;}
    return s;
}
static AsterStatus apply_clip(Render *r,const CssComputed *style,Viewport vp,SvgBounds bounds,AsterDrawNode *draw)
{
    if(!r->graphics)return ASTER_OK;
    SvgClipContext context={{r->owner,r->root_style,r->css_width,r->css_height},r->styles,&r->references,r->graphics,r->viewport,r->viewport_context};
    AsterClip *clip=NULL;AsterStatus status=svg_clip_resolve(&context,style,vp,bounds,&clip);
    if(status!=ASTER_OK || !clip)return status;
    status=aster_draw_clip_region(draw,clip);
    if(status!=ASTER_OK)aster_clip_release_tree(clip);
    return status;
}
static AsterStatus paint_path(Render *r,AsterPath *path,const AsterPathStyle *style,AsterDrawNode *parent,AsterDrawNode **leaf)
{
    AsterStatus status=aster_draw_path(r->graphics,path,style,leaf);
    if(status==ASTER_OK)status=aster_draw_append(parent,*leaf);
    if(status!=ASTER_OK && *leaf){aster_draw_destroy_detached(*leaf);*leaf=NULL;}
    return status;
}
static AsterStatus average_halfplane(Render *r,AsterPath *path,AsterPathStyle style,const SvgPaint *paint,bool stroke,SvgBounds bounds,AsterDrawNode *parent)
{
    if(!paint->outside_average)return ASTER_OK;
    double pad=stroke?style.stroke_width*fmax(1,style.miter_limit)/2+2:2;
    double x=bounds.x-pad,y=bounds.y-pad,right=bounds.x+bounds.width+pad,bottom=bounds.y+bounds.height+pad;
    double rectangle[4][2]={{x,y},{right,y},{right,bottom},{x,bottom}},polygon[8][2];unsigned count=0;
    const double *plane=paint->outside_plane;
    /* Intersect a conservative ink rectangle with the outside half-plane.
     * Applying this vector clip to the original path covers fills and strokes
     * without a bitmap surface or a second gradient rasterizer. */
    for(unsigned i=0;i<4;++i){const double *from=rectangle[(i+3)%4],*to=rectangle[i];
        double a=from[0]*plane[0]+from[1]*plane[1]-plane[2],b=to[0]*plane[0]+to[1]*plane[1]-plane[2];
        if((a<=0)!=(b<=0)){double t=a/(a-b);polygon[count][0]=from[0]+t*(to[0]-from[0]);polygon[count++][1]=from[1]+t*(to[1]-from[1]);}
        if(b<=0){polygon[count][0]=to[0];polygon[count++][1]=to[1];}
    }
    if(count<3)return ASTER_OK;SvgGeometry geometry={.owner=r->owner};AsterStatus status=ASTER_OK;
    for(unsigned i=0;i<count && status==ASTER_OK;++i)status=svg_geometry_emit(&geometry,i?ASTER_LINE:ASTER_MOVE,polygon[i],2);
    if(status==ASTER_OK)status=svg_geometry_emit(&geometry,ASTER_CLOSE,NULL,0);
    AsterPath *clip=NULL;if(status==ASTER_OK)status=aster_path_create(r->graphics,&clip);
    if(status==ASTER_OK)status=aster_path_set(clip,geometry.commands,geometry.count);svg_geometry_free(&geometry);
    AsterBrush solid={.kind=ASTER_BRUSH_SOLID,.color=paint->average};
    if(stroke)style.stroke=solid;else style.fill=solid;
    AsterDrawNode *leaf=NULL;if(status==ASTER_OK)status=paint_path(r,path,&style,parent,&leaf);
    if(status==ASTER_OK)status=aster_draw_clip(leaf,clip,ASTER_FILL_NONZERO);
    if(status!=ASTER_OK && clip && !clip->users)(void)aster_path_destroy(clip);
    return status;
}
static AsterStatus paint_shape(Render *r,AsterPath *path,const AsterPathStyle *style,const SvgPaint *fill,const SvgPaint *stroke,SvgBounds bounds,AsterDrawNode *parent)
{
    AsterDrawNode *leaf=NULL;
    if(!fill->outside_average && !stroke->outside_average)return paint_path(r,path,style,parent,&leaf);
    /* Preserve fill-before-stroke ordering, including half-plane additions. */
    for(unsigned i=0;i<2;++i){AsterPathStyle part=*style;const SvgPaint *paint=i?stroke:fill;
        if(paint->brush.kind==ASTER_BRUSH_NONE)continue;if(i)part.fill=(AsterBrush){0};else part.stroke=(AsterBrush){0};
        AsterStatus status=paint_path(r,path,&part,parent,&leaf);
        if(status==ASTER_OK)status=average_halfplane(r,path,part,paint,i!=0,bounds,parent);
        if(status!=ASTER_OK)return status;
    }
    return ASTER_OK;
}
static AsterStatus draw_shape(Render *r,const CssComputed *s,Viewport vp,SvgBounds bounds,const SvgGeometry *geometry,AsterDrawNode *draw)
{
    AsterStatus status=ASTER_OK;
        SvgPaintContext context={r->styles,&r->references,r->root_style,r->css_width,r->css_height,vp.width,vp.height};SvgPaint fill={0},stroke={0};
        status=svg_paint_server(&context,s,CSS_FILL,CSS_FILL_OPACITY,bounds,&fill);
        if(status==ASTER_OK)status=svg_paint_server(&context,s,CSS_STROKE,CSS_STROKE_OPACITY,bounds,&stroke);
        if(status==ASTER_OK && r->cached){r->cached->nodes[r->current].hit.fill=fill.brush.kind!=ASTER_BRUSH_NONE;
            r->cached->nodes[r->current].hit.stroke=stroke.brush.kind!=ASTER_BRUSH_NONE;}
        AsterPathStyle style=svg_shape_style(s,vp);style.fill=fill.brush;style.stroke=stroke.brush;
        AsterPath *p=NULL;
        if(status==ASTER_OK && css_computed_keyword(s,CSS_VISIBILITY,"visible")){
            status=path(r,geometry,&p);
            if(status==ASTER_OK)status=paint_shape(r,p,&style,&fill,&stroke,bounds,draw);
            if(p && !p->users)(void)aster_path_destroy(p);
        }
        svg_paint_server_destroy(&fill);svg_paint_server_destroy(&stroke);
    return status;
}
static AsterStatus viewport_clip(Render *r,AsterDrawNode *draw,double w,double h)
{
    AsterPath *path=NULL;AsterStatus status=aster_path_create(r->graphics,&path);
    if(status==ASTER_OK)status=aster_path_round_rect(path,0,0,(float)w,(float)h,0);
    if(status==ASTER_OK)status=aster_draw_clip(draw,path,ASTER_FILL_NONZERO);
    if(status!=ASTER_OK && path && !path->users)(void)aster_path_destroy(path);
    return status;
}
static AsterStatus draw_transform(AsterDrawNode *draw,SvgMatrix m)
{return aster_draw_transform(draw,transform(m));}
static AsterStatus draw_opacity(AsterDrawNode *draw,double opacity)
{return aster_draw_opacity(draw,(uint8_t)lround(opacity*255));}
static const SvgDrawOps drawing={group,viewport_clip,apply_clip,draw_shape,draw_transform,draw_opacity};
AsterStatus svg_render(AsterGraphics *g,CssDocumentStyle *styles,AsterNode *root,double w,double h,double cw,double ch,AsterDrawNode *parent,SvgViewportVisitor viewport,void *context)
{
    if(!g || !parent)return ASTER_INVALID;
    Render r={.draw=&drawing,.graphics=g,.styles=styles,.css_width=cw,.css_height=ch,.viewport=viewport,.viewport_context=context};return svg_walk_traverse(&r,root,w,h,parent);
}
AsterStatus svg_scene_render(SvgScene *scene,uint32_t root,AsterGraphics *g,CssDocumentStyle *styles,double w,double h,double cw,double ch,AsterDrawNode *parent,SvgViewportVisitor viewport,void *context)
{
    if(!scene || root>=scene->count || !g || !parent)return ASTER_INVALID;
    Render r={.draw=&drawing,.graphics=g,.styles=styles,.css_width=cw,.css_height=ch,.viewport=viewport,.viewport_context=context,
        .cached=scene,.current=UINT32_MAX,.cursor=root};
    AsterStatus status=svg_walk_traverse(&r,scene->nodes[root].node,w,h,parent);
    return status==ASTER_OK && r.cursor!=scene->nodes[root].end?ASTER_INVALID:status;
}
#if XML_ENABLE
AsterStatus svg_render_image(AsterGraphics *g,CssDocumentStyle *styles,AsterNode *root,double w,double h,AsterDrawNode *parent)
{
    if(!g || !parent)return ASTER_INVALID;
    Render r={.draw=&drawing,.graphics=g,.styles=styles,.css_width=w,.css_height=h,.image=true};return svg_walk_traverse(&r,root,w,h,parent);
}
#endif
