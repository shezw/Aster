/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "gfx_internal.h"
#include "internal.h"
#include "../canvas/pattern.h"
#include <math.h>
#if ASTER_BACKEND_CAIRO
#include "cairo_pixels.h"
#endif
#if ASTER_BACKEND_ROMAN
#include "roman.h"
#endif

typedef struct {
    AsterGraphics *graphics;
    AsterDrawNode *parent;
    uint64_t clip_id;
    uint32_t origin_x,origin_y;
    bool selected;
} CanvasRenderer;
static AsterStatus create(Aster *a,void **out)
{
    *out=NULL;
    AsterGraphicsDomain *domain=a->graphics;
    if(!domain || !domain->contexts)return ASTER_UNSUPPORTED;
    CanvasRenderer *r=aster_allocate(a,sizeof(*r));if(!r)return ASTER_NOMEM;
    *r=(CanvasRenderer){0};
    AsterStatus status=aster_graphics_canvas_context(a,&r->graphics);
    if(status!=ASTER_OK){aster_free(a,r);return status;}
    *out=r;return ASTER_OK;
}
static bool import_canvas_target(AsterGraphics *g,uint32_t *pixels,uint32_t width,uint32_t height,Aster2DSurface *out)
{
    if(!g || !g->domain || !pixels || !width || !height || !out)return false;
    AsterGraphicsDomain *d=g->domain;
    if(!d->acc2d_active || !(d->acc2d_caps.mem_caps & ASTER_2D_MEM_IMPORT_VADDR) || !d->acc2d.import_vaddr)
        return false;
    size_t stride=(size_t)width*4u;
    size_t bytes=stride*(size_t)height;
    return d->acc2d.import_vaddr(d->acc2d.context,pixels,width,height,(uint32_t)stride,bytes,
                                 ASTER_2D_FMT_ARGB8888_PREMUL,out)==ASTER_OK;
}
static void release_canvas_target(AsterGraphics *g,Aster2DSurface *surf)
{
    if(!g || !g->domain || !surf)return;
    AsterGraphicsDomain *d=g->domain;
    if(d->acc2d_active && d->acc2d.release_import)
        d->acc2d.release_import(d->acc2d.context,surf);
}
static void destroy(void *opaque)
{CanvasRenderer *r=opaque;Aster *a=r->graphics->owner;aster_graphics_destroy(r->graphics);aster_free(a,r);}
static void reset(void *opaque)
{CanvasRenderer *r=opaque;aster_graphics_reset(r->graphics);r->parent=NULL;r->selected=false;}
static AsterStatus select_clip(CanvasRenderer *r,CanvasClipView view)
{
    uint64_t id=view.region?view.region->id:0;
    if(r->selected && r->clip_id==id && r->origin_x==view.origin_x && r->origin_y==view.origin_y)return ASTER_OK;
    AsterGraphics *g=r->graphics;AsterDrawNode *parent=aster_graphics_root(g);
    const CanvasClip *stack[CANVAS_CLIP_DEPTH];unsigned count=0;
    for(const CanvasClip *p=view.region;p;p=p->parent){if(count==CANVAS_CLIP_DEPTH)return ASTER_LIMIT;stack[count++]=p;}
    while(count){
        const CanvasClip *c=stack[--count];AsterDrawNode *group=NULL;AsterPath *p=NULL;
        AsterStatus status=aster_draw_group(g,&group);
        if(status==ASTER_OK)status=aster_path_create(g,&p);
        if(status==ASTER_OK && c->rectangle &&
           (c->left!=floor(c->left) || c->top!=floor(c->top) || c->right!=floor(c->right) || c->bottom!=floor(c->bottom))){
            /* ThorVG's four-point rectangle clip shortcut rounds to an integer
             * viewport. An exact collinear split preserves fractional coverage
             * through the ordinary vector path; integer rectangles stay fast. */
            AsterPathCommand commands[6];commands[0]=c->commands[0];
            commands[1]=(AsterPathCommand){ASTER_LINE,{(float)((c->left+c->right)*.5),(float)c->top}};
            for(unsigned i=1;i<5;++i)commands[i+1]=c->commands[i];
            status=aster_path_set(p,commands,6);
        }else if(status==ASTER_OK)status=aster_path_set(p,c->commands,c->count);
        if(status==ASTER_OK && (view.origin_x || view.origin_y)){
            AsterClip *clip=NULL,*mapped=NULL;status=aster_clip_path(g,p,c->rule,&clip);
            if(status==ASTER_OK)status=aster_clip_transform(clip,(AsterTransform){1,0,0,1,-(float)view.origin_x,-(float)view.origin_y},&mapped);
            if(status==ASTER_OK)status=aster_draw_clip_region(group,mapped);
        }else if(status==ASTER_OK)status=aster_draw_clip(group,p,c->rule);
        if(status==ASTER_OK)status=aster_draw_append(parent,group);
        if(status!=ASTER_OK)return status;
        parent=group;
    }
    /* Only consecutive operations reuse a group. Reusing an older group after
     * an intervening clip state would move the draw before intervening paint. */
    r->parent=parent;r->clip_id=id;r->origin_x=view.origin_x;r->origin_y=view.origin_y;r->selected=true;return ASTER_OK;
}
static AsterStatus append(CanvasRenderer *r,AsterDrawNode *node,AsterTransform matrix,uint8_t alpha,CanvasClipView clip)
{
    AsterStatus status=select_clip(r,clip);
    if(status==ASTER_OK)status=aster_draw_transform(node,matrix);
    if(status==ASTER_OK)status=aster_draw_opacity(node,alpha);
    if(status==ASTER_OK)status=aster_draw_append(r->parent,node);
    return status;
}
static AsterStatus path(void *opaque,const AsterPathCommand *commands,size_t count,
                        const AsterPathStyle *style,AsterTransform matrix,uint8_t alpha,CanvasClipView clip)
{
    CanvasRenderer *r=opaque;AsterGraphics *g=r->graphics;AsterPath *p=NULL;AsterDrawNode *node=NULL;
    AsterStatus status=aster_path_create(g,&p);
    if(status==ASTER_OK)status=aster_path_set(p,commands,count);
    if(status==ASTER_OK)status=aster_draw_path(g,p,style,&node);
    if(status==ASTER_OK)status=append(r,node,matrix,alpha,clip);
    /* On error the owner discards the batch, including unattached resources. */
    return status;
}
static AsterStatus source_clip(AsterGraphics *g,AsterDrawNode *node,AsterRect rect)
{
    /* A collinear split avoids integer rectangle optimization when a crop
     * acquires fractional edges through its drawing transform. */
    float x=rect.x,y=rect.y,w=rect.width,h=rect.height;
    AsterPathCommand commands[]={{ASTER_MOVE,{x,y}},{ASTER_LINE,{x+w*.5f,y}},
        {ASTER_LINE,{x+w,y}},{ASTER_LINE,{x+w,y+h}},{ASTER_LINE,{x,y+h}},{ASTER_CLOSE,{0}}};
    AsterPath *path=NULL;AsterStatus status=aster_path_create(g,&path);
    if(status==ASTER_OK)status=aster_path_set(path,commands,6);
    return status==ASTER_OK?aster_draw_clip(node,path,ASTER_FILL_NONZERO):status;
}
static AsterStatus image(void *opaque,AsterBitmap *bitmap,AsterRect source,AsterTransform matrix,uint8_t alpha,bool smooth,CanvasClipView clip)
{
    CanvasRenderer *r=opaque;AsterGraphics *g=r->graphics;AsterImage *i=NULL;AsterDrawNode *node=NULL;
    AsterStatus status=aster_image_from_bitmap(g,bitmap,&i);
    if(status==ASTER_OK)status=aster_draw_image(g,i,&node);
    if(status==ASTER_OK)status=aster_draw_image_sampling(node,smooth?ASTER_IMAGE_BILINEAR:ASTER_IMAGE_NEAREST);
    AsterImageSize size=aster_bitmap_size(bitmap);
    if(status==ASTER_OK && (source.x!=0 || source.y!=0 || source.width!=size.width || source.height!=size.height))status=source_clip(g,node,source);
    if(status==ASTER_OK)status=append(r,node,matrix,alpha,clip);
    return status;
}
void aster_canvas_vector_provider(AsterGraphics *g,CanvasVectorPainter painter)
{if(g)g->domain->vector_painter=painter;}
static AsterStatus vector(void *opaque,void *source,double width,double height,AsterRect crop,AsterTransform matrix,uint8_t alpha,CanvasClipView clip)
{
    CanvasRenderer *r=opaque;AsterGraphics *g=r->graphics;AsterDrawNode *group=NULL;
    if(!g->domain->vector_painter)return ASTER_UNSUPPORTED;
    AsterStatus status=aster_draw_group(g,&group);
    if(status==ASTER_OK)status=source_clip(g,group,crop);
    if(status==ASTER_OK)status=g->domain->vector_painter(source,g,group,width,height);
    if(status==ASTER_OK)status=append(r,group,matrix,alpha,clip);
    return status;
}
static bool extract_opaque_int_rect(const AsterDrawNode *n,float rx,float ry,
                                    int32_t *ox0,int32_t *oy0,int32_t *ox1,int32_t *oy1,uint32_t *oargb)
{
    if(!n || n->kind!=ASTER_NODE_PATH || n->first || n->clip || n->clip_region || n->mask_source)return false;
    if(n->opacity!=255 || n->style.stroke.kind!=ASTER_BRUSH_NONE ||
       n->style.fill.kind!=ASTER_BRUSH_SOLID || n->style.fill.color.a!=255)return false;
    if(n->transform.b!=0.0f || n->transform.c!=0.0f)return false;
    const AsterPath *p=n->path;
    if(!p || p->count!=5)return false;
    const AsterPathCommand *c=p->commands;
    if(c[0].op!=ASTER_MOVE || c[1].op!=ASTER_LINE || c[2].op!=ASTER_LINE ||
       c[3].op!=ASTER_LINE || c[4].op!=ASTER_CLOSE)return false;
    bool h_first=(c[0].p[1]==c[1].p[1] && c[1].p[0]==c[2].p[0] &&
                  c[2].p[1]==c[3].p[1] && c[3].p[0]==c[0].p[0]);
    bool v_first=(c[0].p[0]==c[1].p[0] && c[1].p[1]==c[2].p[1] &&
                  c[2].p[0]==c[3].p[0] && c[3].p[1]==c[0].p[1]);
    if(!h_first && !v_first)return false;
    double x0=(double)n->transform.a*(double)c[0].p[0]+(double)n->transform.e+(double)rx;
    double y0=(double)n->transform.d*(double)c[0].p[1]+(double)n->transform.f+(double)ry;
    double x1=(double)n->transform.a*(double)c[2].p[0]+(double)n->transform.e+(double)rx;
    double y1=(double)n->transform.d*(double)c[2].p[1]+(double)n->transform.f+(double)ry;
    if(!isfinite(x0)||!isfinite(y0)||!isfinite(x1)||!isfinite(y1))return false;
    if(x0!=floor(x0)||y0!=floor(y0)||x1!=floor(x1)||y1!=floor(y1))return false;
    if(x0>x1){double t=x0;x0=x1;x1=t;}
    if(y0>y1){double t=y0;y0=y1;y1=t;}
    if(x0<-2147483647.0||x1>2147483647.0||y0<-2147483647.0||y1>2147483647.0)return false;
    AsterColor col=n->style.fill.color;
    *ox0=(int32_t)x0;*oy0=(int32_t)y0;*ox1=(int32_t)x1;*oy1=(int32_t)y1;
    *oargb=UINT32_C(0xff000000)|((uint32_t)col.r<<16)|((uint32_t)col.g<<8)|(uint32_t)col.b;
    return true;
}
static bool try_fast_opaque_rects(AsterGraphics *g,uint32_t *pixels,uint32_t width,uint32_t height)
{
    if(!g || !g->root || !g->root->first || !pixels || !width || !height)return false;
    AsterDrawNode *root=g->root;
    if(root->clip || root->clip_region || root->mask_source || root->opacity!=255)return false;
    if(root->transform.a!=1.0f || root->transform.d!=1.0f ||
       root->transform.b!=0.0f || root->transform.c!=0.0f)return false;
    float rx=root->transform.e,ry=root->transform.f;
    if(!isfinite(rx)||!isfinite(ry)||rx!=floorf(rx)||ry!=floorf(ry))return false;
    int32_t x0,y0,x1,y1;uint32_t argb;
    for(const AsterDrawNode *n=root->first;n;n=n->next){
        if(!extract_opaque_int_rect(n,rx,ry,&x0,&y0,&x1,&y1,&argb))return false;
    }
    Aster2DSurface imported={0};
    Aster2DSurface *hw_dst=import_canvas_target(g,pixels,width,height,&imported)?&imported:NULL;
    uint64_t min_hw_area=hw_dst?(uint64_t)g->domain->acc2d_caps.min_fill_area_px:UINT64_MAX;
    if(min_hw_area<512u)min_hw_area=512u;
    bool cpu_mode=false;
    int32_t iw=(int32_t)width,ih=(int32_t)height;
    for(const AsterDrawNode *n=root->first;n;n=n->next){
        (void)extract_opaque_int_rect(n,rx,ry,&x0,&y0,&x1,&y1,&argb);
        if(x0<0)x0=0;if(y0<0)y0=0;if(x1>iw)x1=iw;if(y1>ih)y1=ih;
        if(x0>=x1 || y0>=y1)continue;
        uint32_t rw=(uint32_t)(x1-x0),rh=(uint32_t)(y1-y0);
        uint64_t area=(uint64_t)rw*(uint64_t)rh;
        /* Avoid HW<->CPU D-Cache ping-pong: stay on HW while rects meet min_fill_area_px,
         * drop to L1 CPU loop for small rects, and only re-enter HW for genuinely large fills. */
        bool want_hw=hw_dst && (area>=(cpu_mode?4096u:min_hw_area));
        if(want_hw){
            AsterColor col={ (uint8_t)((argb>>16)&0xffu), (uint8_t)((argb>>8)&0xffu), (uint8_t)(argb&0xffu), 255u };
            AsterPixelRect rect={ (uint32_t)x0, (uint32_t)y0, rw, rh };
            if(x0==0 && y0==0 && rw==width && rh==height)
                hw_dst->domain=ASTER_2D_DOMAIN_CLEAN;
            if(aster_acc2d_try_fill(g,hw_dst,rect,NULL,col,true)){
                cpu_mode=false;
                continue;
            }
        }
        if(hw_dst && hw_dst->domain==ASTER_2D_DOMAIN_HW_DIRTY){
            (void)aster_acc2d_ensure_cpu(g,hw_dst,NULL);
        }
        cpu_mode=true;
        for(int32_t y=y0;y<y1;++y){
            uint32_t *row=pixels+(size_t)y*width+x0;
            for(int32_t x=x0;x<x1;++x)*row++=argb;
        }
        if(hw_dst)hw_dst->domain=ASTER_2D_DOMAIN_CPU_DIRTY;
    }
    if(hw_dst){
        if(hw_dst->domain==ASTER_2D_DOMAIN_HW_DIRTY){
            (void)aster_acc2d_ensure_cpu(g,hw_dst,NULL);
        }
        release_canvas_target(g,hw_dst);
    }
    return true;
}
static AsterStatus fill_rects(void *opaque,uint32_t *pixels,uint32_t width,uint32_t height,
                              const CanvasFastRect *rects,size_t count)
{
    if(!pixels || !width || !height || !rects || !count)return ASTER_OK;
    AsterGraphics *g=((CanvasRenderer *)opaque)->graphics;
    Aster2DSurface imported={0};
    Aster2DSurface *hw_dst=import_canvas_target(g,pixels,width,height,&imported)?&imported:NULL;
    uint64_t min_hw_area=hw_dst?(uint64_t)g->domain->acc2d_caps.min_fill_area_px:UINT64_MAX;
    if(min_hw_area<512u)min_hw_area=512u;
    bool cpu_mode=false;
    int32_t iw=(int32_t)width,ih=(int32_t)height;
    for(size_t i=0;i<count;++i){
        int32_t x0=rects[i].x0,y0=rects[i].y0,x1=rects[i].x1,y1=rects[i].y1;
        uint32_t argb=rects[i].argb;
        if(x0<0)x0=0;if(y0<0)y0=0;if(x1>iw)x1=iw;if(y1>ih)y1=ih;
        if(x0>=x1 || y0>=y1)continue;
        uint32_t rw=(uint32_t)(x1-x0),rh=(uint32_t)(y1-y0);
        uint64_t area=(uint64_t)rw*(uint64_t)rh;
        bool want_hw=hw_dst && (area>=(cpu_mode?4096u:min_hw_area));
        if(want_hw){
            AsterColor col={ (uint8_t)((argb>>16)&0xffu), (uint8_t)((argb>>8)&0xffu), (uint8_t)(argb&0xffu), 255u };
            AsterPixelRect rect={ (uint32_t)x0, (uint32_t)y0, rw, rh };
            if(x0==0 && y0==0 && rw==width && rh==height)
                hw_dst->domain=ASTER_2D_DOMAIN_CLEAN;
            if(aster_acc2d_try_fill(g,hw_dst,rect,NULL,col,true)){
                cpu_mode=false;
                continue;
            }
        }
        if(hw_dst && hw_dst->domain==ASTER_2D_DOMAIN_HW_DIRTY){
            (void)aster_acc2d_ensure_cpu(g,hw_dst,NULL);
        }
        cpu_mode=true;
        for(int32_t y=y0;y<y1;++y){
            uint32_t *row=pixels+(size_t)y*width+x0;
            for(int32_t x=x0;x<x1;++x)*row++=argb;
        }
        if(hw_dst)hw_dst->domain=ASTER_2D_DOMAIN_CPU_DIRTY;
    }
    if(hw_dst){
        if(hw_dst->domain==ASTER_2D_DOMAIN_HW_DIRTY){
            (void)aster_acc2d_ensure_cpu(g,hw_dst,NULL);
        }
        release_canvas_target(g,hw_dst);
    }
    return ASTER_OK;
}
#if ASTER_BACKEND_ROMAN
static bool extract_roman_solid_rect(const AsterDrawNode *n,float rx,float ry,
                                     RomanShape *shape,uint32_t *oargb)
{
    if(!n || n->kind!=ASTER_NODE_PATH || n->first || n->clip || n->clip_region || n->mask_source)return false;
    if(n->blend_mode!=ASTER_BLEND_NORMAL || n->style.stroke.kind!=ASTER_BRUSH_NONE ||
       n->style.fill.kind!=ASTER_BRUSH_SOLID)return false;
    if(n->transform.b!=0.0f || n->transform.c!=0.0f)return false;
    const AsterPath *p=n->path;
    if(!p || p->count!=5)return false;
    const AsterPathCommand *c=p->commands;
    if(c[0].op!=ASTER_MOVE || c[1].op!=ASTER_LINE || c[2].op!=ASTER_LINE ||
       c[3].op!=ASTER_LINE || c[4].op!=ASTER_CLOSE)return false;
    bool h_first=(c[0].p[1]==c[1].p[1] && c[1].p[0]==c[2].p[0] &&
                  c[2].p[1]==c[3].p[1] && c[3].p[0]==c[0].p[0]);
    bool v_first=(c[0].p[0]==c[1].p[0] && c[1].p[1]==c[2].p[1] &&
                  c[2].p[0]==c[3].p[0] && c[3].p[1]==c[0].p[1]);
    if(!h_first && !v_first)return false;
    double x0=(double)n->transform.a*(double)c[0].p[0]+(double)n->transform.e+(double)rx;
    double y0=(double)n->transform.d*(double)c[0].p[1]+(double)n->transform.f+(double)ry;
    double x1=(double)n->transform.a*(double)c[2].p[0]+(double)n->transform.e+(double)rx;
    double y1=(double)n->transform.d*(double)c[2].p[1]+(double)n->transform.f+(double)ry;
    if(!isfinite(x0)||!isfinite(y0)||!isfinite(x1)||!isfinite(y1))return false;
    if(x0>x1){double t=x0;x0=x1;x1=t;}
    if(y0>y1){double t=y0;y0=y1;y1=t;}
    if(fabs(x0)>1048576.0 || fabs(y0)>1048576.0 || x1-x0>1048576.0 || y1-y0>1048576.0)return false;
    *shape=(RomanShape){.bounds={(float)x0,(float)y0,(float)x1,(float)y1}};
    AsterColor col=n->style.fill.color;
    uint32_t a=((uint32_t)col.a*(uint32_t)n->opacity+127u)/255u;
    *oargb=(a<<24)|((uint32_t)col.r<<16)|((uint32_t)col.g<<8)|(uint32_t)col.b;
    return true;
}

static bool try_fast_roman_rects(AsterGraphics *g,uint32_t *pixels,uint32_t width,uint32_t height)
{
    if(!g || g->backend!=ASTER_ROMAN || !g->root || !g->root->first || !pixels || !width || !height)return false;
    AsterDrawNode *root=g->root;
    if(root->clip || root->clip_region || root->mask_source || root->opacity!=255 ||
       root->blend_mode!=ASTER_BLEND_NORMAL)return false;
    if(root->transform.a!=1.0f || root->transform.d!=1.0f ||
       root->transform.b!=0.0f || root->transform.c!=0.0f)return false;
    float rx=root->transform.e,ry=root->transform.f;
    if(!isfinite(rx)||!isfinite(ry))return false;
    RomanShape shape;uint32_t argb;
    for(const AsterDrawNode *n=root->first;n;n=n->next){
        if(!extract_roman_solid_rect(n,rx,ry,&shape,&argb))return false;
    }
    RomanTarget dst={pixels,(int)width,(int)height,(int)width};
    RomanWindow clip={0,0,(float)width,(float)height};
    for(const AsterDrawNode *n=root->first;n;n=n->next){
        (void)extract_roman_solid_rect(n,rx,ry,&shape,&argb);
        roman_fill_box(dst,clip,&shape,NULL,argb);
    }
    return true;
}
#endif

static AsterStatus render(void *opaque,uint32_t *pixels,uint32_t width,uint32_t height)
{
    AsterGraphics *g=((CanvasRenderer *)opaque)->graphics;
    if(try_fast_opaque_rects(g,pixels,width,height))return ASTER_OK;
#if ASTER_BACKEND_ROMAN
    if(try_fast_roman_rects(g,pixels,width,height))return ASTER_OK;
#endif
    AsterStatus status=aster_graphics_target(g,(AsterDrawTarget){pixels,width,height,width});
    if(status!=ASTER_OK)return status;
    Aster2DSurface imported={0};
    Aster2DSurface *hw_dst=import_canvas_target(g,pixels,width,height,&imported)?&imported:NULL;
    if(hw_dst)g->target_surface=hw_dst;
    status=aster_graphics_render_over(g);
    if(hw_dst){
        if(hw_dst->domain==ASTER_2D_DOMAIN_HW_DIRTY){
            AsterStatus sst=aster_acc2d_ensure_cpu(g,hw_dst,NULL);
            if(status==ASTER_OK)status=sst;
        }
        g->target_surface=NULL;
        release_canvas_target(g,hw_dst);
    }
    return status;
}
static AsterStatus render_region(void *opaque,uint32_t *pixels,uint32_t width,uint32_t height,uint32_t x,uint32_t y)
{
    AsterGraphics *g=((CanvasRenderer *)opaque)->graphics;
    AsterStatus status=aster_draw_transform(aster_graphics_root(g),(AsterTransform){1,0,0,1,-(float)x,-(float)y});
    return status==ASTER_OK?render(opaque,pixels,width,height):status;
}
static bool bounds(void *opaque,double out[4])
{
    AsterBounds b=aster_node_local_bounds(aster_graphics_root(((CanvasRenderer *)opaque)->graphics));
    if(!b.valid)return false;out[0]=b.x1;out[1]=b.y1;out[2]=b.x2;out[3]=b.y2;return true;
}
static AsterStatus composite(void *opaque,const CanvasCompositeTile *tile)
{
    AsterGraphics *g=((CanvasRenderer *)opaque)->graphics;
    if(!g->ops->composite)return ASTER_UNSUPPORTED;
    g->scope.failed=false;
    AsterVendorScope *previous=aster_vendor_enter(&g->scope);
    AsterStatus result=g->ops->composite(g,tile);
    aster_vendor_leave(previous);
    return g->scope.failed?ASTER_NOMEM:result;
}
AsterStatus aster_pixels_pattern(Aster *,const CanvasPattern *,CanvasMatrix,uint8_t,bool,AsterDrawTarget,uint32_t,uint32_t);

static AsterStatus shade_pixels(void *opaque,const CanvasPattern *p,CanvasMatrix m,uint8_t alpha,bool smooth,
                                AsterDrawTarget target,uint32_t x,uint32_t y)
{
    return aster_pixels_pattern(((CanvasRenderer *)opaque)->graphics->owner,p,m,alpha,smooth,target,x,y);
}
#if ASTER_BACKEND_CAIRO
static AsterStatus shade_pattern(void *opaque,const CanvasPattern *p,CanvasMatrix m,uint8_t alpha,bool smooth,
                                 AsterDrawTarget target,uint32_t x,uint32_t y)
{
    return aster_cairo_pattern_shader(((CanvasRenderer *)opaque)->graphics,p,m,alpha,smooth,target,x,y);
}
#endif
static CanvasPatternShader pattern_shader(void *opaque,const CanvasPattern *pattern,CanvasMatrix m,bool smooth)
{
#if ASTER_BACKEND_CAIRO
    if(((CanvasRenderer *)opaque)->graphics->backend==ASTER_CAIRO){
        /* Finite oblique edges require area coverage of a transformed strip.
         * Cairo also quantizes bilinear fractions to seven bits in Pixman. */
        if(pattern->repeat!=(CANVAS_REPEAT_X|CANVAS_REPEAT_Y) && (m.b!=0 || m.c!=0) && (m.a!=0 || m.d!=0))return shade_pixels;
        AsterImageSize size=aster_bitmap_size(pattern->bitmap);
        if(size.width!=pattern->width || size.height!=pattern->height)return shade_pixels;
        if(smooth){
            double phase[]={64*m.a,64*m.c,64*m.e,64*m.b,64*m.d,64*m.f};
            for(unsigned i=0;i<6;i++)if(!isfinite(phase[i]) || phase[i]!=floor(phase[i]))return shade_pixels;
        }
        return shade_pattern;
    }
#else
    (void)opaque;(void)pattern;(void)m;(void)smooth;
#endif
    return shade_pixels;
}
const CanvasRendererOps aster_canvas_renderer={create,destroy,reset,path,image,render,vector,render_region,bounds,composite,pattern_shader,fill_rects};
