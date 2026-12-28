/* Aster | A S T E R | 2026-11-20
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "backdrop.h"
#include "background_paint.h"
#include "../graphics/gfx_internal.h"
#include <limits.h>
#include <math.h>

/* Capture the already-built prefix of the nearest backdrop root. The
 * temporary target and root state are restored before drawing any later item. */
typedef struct {
    AsterGraphics *scene;
    AsterDrawNode *scope;
    CssAffine to_local;
    double scale;
    int64_t left,top,right,bottom;
    uint32_t *pixels;
    size_t capacity;
} BackdropSource;

static int64_t mirrored(int64_t pixel,int64_t low,int64_t high)
{
    int64_t size=high-low,period=size*2,offset=(pixel-low)%period;
    if (offset<0) offset+=period;
    return low+(offset<size?offset:period-1-offset);
}

static void span(int64_t first,uint32_t count,int64_t low,int64_t high,int64_t *minimum,int64_t *maximum)
{
    if (first>=low && first+count<=high) { *minimum=first;*maximum=first+count-1;return; }
    *minimum=high;*maximum=low;
    for (uint32_t i=0;i<count;++i) {
        int64_t p=mirrored(first+i,low,high);
        if (p<*minimum) *minimum=p;
        if (p>*maximum) *maximum=p;
    }
}

static AsterStatus sample_edge(void *context,AsterFilterRead read,void *prefix,bool mirror,double x,double y,
    uint32_t width,uint32_t height,uint32_t *out)
{
    BackdropSource *s=context;
    if (x>=s->left && x+width<=s->right && y>=s->top && y+height<=s->bottom)
        return read(prefix,x,y,width,height,out);
    if (!mirror && (x>=s->right || x+width<=s->left || y>=s->bottom || y+height<=s->top)) {
        memset(out,0,(size_t)width*height*4);return ASTER_OK;
    }
    if (!isfinite(x) || !isfinite(y) || fabs(x)>0x1p52 || fabs(y)>0x1p52) return ASTER_LIMIT;
    int64_t left,right,top,bottom;
    if (mirror) {
        span((int64_t)x,width,s->left,s->right,&left,&right);
        span((int64_t)y,height,s->top,s->bottom,&top,&bottom);
    } else {
        left=(int64_t)fmax(x,s->left);right=(int64_t)fmin(x+width,s->right)-1;
        top=(int64_t)fmax(y,s->top);bottom=(int64_t)fmin(y+height,s->bottom)-1;
    }
    uint32_t w=(uint32_t)(right-left+1),h=(uint32_t)(bottom-top+1);
    uint32_t *buffer=aster_allocate(s->scene->owner,(size_t)w*h*4);
    if (!buffer) return ASTER_NOMEM;
    AsterStatus status=read(prefix,(double)left,(double)top,w,h,buffer);
    if (status==ASTER_OK && !mirror) {
        memset(out,0,(size_t)width*height*4);
        size_t offset=(size_t)(top-(int64_t)y)*width+(size_t)(left-(int64_t)x);
        for (uint32_t row=0;row<h;++row) memcpy(out+offset+(size_t)row*width,buffer+(size_t)row*w,(size_t)w*4);
    } else if (status==ASTER_OK) {
        bool direct=(int64_t)x==left && w==width;
        for (uint32_t row=0;row<height;++row) {
            size_t sy=(size_t)(mirrored((int64_t)y+row,s->top,s->bottom)-top);
            const uint32_t *src=buffer+sy*w;
            uint32_t *dst=out+(size_t)row*width;
            if (direct) memcpy(dst,src,(size_t)width*4);
            else for (uint32_t col=0;col<width;++col)
                dst[col]=src[mirrored((int64_t)x+col,s->left,s->right)-left];
        }
    }
    aster_free(s->scene->owner,buffer);
    return status;
}

static AsterStatus read_backdrop(void *context,double left,double top,uint32_t w,uint32_t h,uint32_t *out)
{
    BackdropSource *s=context;
    size_t size=(size_t)w*h*4;
    if (size>s->capacity) {
        s->scene->ops->reset(s->scene);
        s->scene->target=(AsterDrawTarget){0};
        aster_free(s->scene->owner,s->pixels);
        s->pixels=aster_allocate(s->scene->owner,size);
        s->capacity=s->pixels?size:0;
        if (!s->pixels) return ASTER_NOMEM;
    }
    CssAffine m=s->to_local;
    AsterTransform raster={(float)(m.a*s->scale),(float)(m.b*s->scale),(float)(m.c*s->scale),
        (float)(m.d*s->scale),(float)(m.e*s->scale-left),(float)(m.f*s->scale-top)};
    AsterStatus status=aster_draw_transform(s->scope,raster);
    if (status==ASTER_OK) status=aster_graphics_target(s->scene,(AsterDrawTarget){s->pixels,w,h,w});
    if (status==ASTER_OK) status=aster_graphics_render(s->scene,(AsterColor){0});
    if (status==ASTER_OK) memcpy(out,s->pixels,size);
    return status;
}

static AsterStatus capture(BackdropSource *s,const AsterFilterOp *ops,size_t count,double x,double y,AsterImage *image)
{
    AsterGraphics *g=s->scene;
    AsterDrawNode *root=g->root;
    AsterDrawTarget target=g->target;
    AsterTransform transform=s->scope->transform;
    uint8_t opacity=s->scope->opacity;
    g->ops->reset(g);
    g->root=s->scope;
    AsterStatus status=aster_draw_opacity(s->scope,255);
    if (status==ASTER_OK) status=view_filter_tiles(g->owner,ops,count,read_backdrop,sample_edge,s,x,y,image);
    g->ops->reset(g);
    g->root=root;g->target=target;g->target_changed=g->topology_changed=true;
    s->scope->transform=transform;s->scope->opacity=opacity;++s->scope->revision;
    if (opacity == 0u) aster_draw_invalidate_bounds(s->scope);
    aster_free(g->owner,s->pixels);
    return status;
}

AsterStatus view_backdrop(AsterView *v,uint32_t i,AsterDrawNode *scope,AsterDrawNode *coordinates,AsterDrawNode *destination,bool from_parent_group)
{
    const ViewNode *n=&v->nodes[i];
    if (!css_computed_keyword(n->style,CSS_VISIBILITY,"visible")) return ASTER_OK;
    CssAffine matrix=CSS_AFFINE_IDENTITY,inverse;
    for (AsterDrawNode *p=coordinates;p!=scope;p=p->parent) {
        if (!p) return ASTER_INVALID;
        AsterTransform m=p->transform;
        matrix=css_affine_multiply((CssAffine){m.a,m.b,m.c,m.d,m.e,m.f},matrix);
    }
    if (!css_affine_inverse(matrix,&inverse)) return ASTER_OK;
    double scale=view_filter_scale(v,i);
    if (!isfinite(scale)) return ASTER_LIMIT;
    if (!scale) return ASTER_OK;
    double w=view_box_border_width(&n->box),h=view_box_border_height(&n->box);
    if (w<=0 || h<=0) return ASTER_OK;
    double l=floor(n->x*scale),t=floor(n->y*scale),r=ceil((n->x+w)*scale),b=ceil((n->y+h)*scale);
    if (fmax(fmax(fabs(l),fabs(t)),fmax(fabs(r),fabs(b)))>0x1p50) return ASTER_LIMIT;
    view_effect_bounds(v,i,(AsterRect){n->x,n->y,w,h});
    const CssFilterList *list=n->style->values[CSS_BACKDROP_FILTER].data.filter;
    AsterFilterOp *storage=NULL;const AsterFilterOp *ops=NULL;
    AsterStatus status=view_filter_ops(v,i,list,scale,&ops,&storage);
    if (status!=ASTER_OK) return status;

#if ASTER_BACKEND_CAIRO || ASTER_BACKEND_GPU || ASTER_BACKEND_ROMAN_COMPILED
    /* Render-time region compositing path on Roman, Cairo and ASTER_GPU (Metal/GL/Vulkan):
     * avoids prepare-time behind-scene re-rendering and synchronous GPU->CPU readbacks
     * by sampling directly from the active compositing surface when the backdrop node is drawn. */
    bool render_time_backdrop = false;
    if (destination->graphics) {
#if ASTER_BACKEND_ROMAN_COMPILED
        if (destination->graphics->backend == ASTER_ROMAN) render_time_backdrop = true;
#endif
#if ASTER_BACKEND_CAIRO
        if (destination->graphics->ops == &aster_cairo_backend) render_time_backdrop = true;
#endif
#if ASTER_BACKEND_GPU
        if (destination->graphics->backend == ASTER_GPU) render_time_backdrop = true;
#endif
    }
    if (!v->filter_root && destination->graphics == scope->graphics && render_time_backdrop) {
        unsigned halo = 0;
        status = aster_filter_halo(ops, list->count, &halo);
        if (status == ASTER_OK) {
            AsterPath *path = NULL;
            AsterDrawNode *bd = NULL;
            double radii[4][2];
            view_corner_radii(n, radii);
            AsterPathCommand commands[10];
            size_t len = view_round_rect(commands, n->x, n->y, w, h, radii);
            status = aster_path_create(destination->graphics, &path);
            if (status == ASTER_OK) status = aster_path_set(path, commands, len);
            if (status == ASTER_OK) {
                status = aster_draw_backdrop(destination->graphics, (AsterRect){n->x, n->y, w, h},
                                             path, ops, list->count, scale, (uint32_t)halo, &bd);
            }
            if (status == ASTER_OK && bd && bd->backdrop) {
                bd->backdrop->use_parent_surface = from_parent_group;
                status = aster_draw_append(destination, bd);
            }
            aster_free(v->owner, storage);
            return status;
        }
    }
#else
    (void)from_parent_group;
#endif

    BackdropSource s={.scene=scope->graphics,.scope=scope,.to_local=inverse,.scale=scale,
        .left=(int64_t)l,.top=(int64_t)t,.right=(int64_t)r,.bottom=(int64_t)b};
    if (!v->filter_root) {
        CssAffine client;
        if (!css_affine_inverse(view_client_matrix(v,i),&client)) { aster_free(v->owner,storage); return ASTER_OK; }
        AsterRect rect=view_matrix_rect(client,(AsterRect){0,0,v->width,v->height});
        l=fmax(l,floor(rect.x*scale)-1);t=fmax(t,floor(rect.y*scale)-1);
        r=fmin(r,ceil((rect.x+rect.width)*scale)+1);b=fmin(b,ceil((rect.y+rect.height)*scale)+1);
    }
    if (l>=r || t>=b) { aster_free(v->owner,storage); return ASTER_OK; }
    if (r-l>INT_MAX/4 || b-t>INT_MAX) { aster_free(v->owner,storage); return ASTER_LIMIT; }
    AsterImage *image=NULL;
    status=aster_image_create(destination->graphics,(uint32_t)(r-l),(uint32_t)(b-t),&image);
    if (status==ASTER_OK) status=capture(&s,ops,list->count,l,t,image);
    aster_free(v->owner,storage);
    if (status!=ASTER_OK) return status;
    AsterDrawNode *clip=NULL,*draw=NULL;AsterPath *path=NULL;
    double radii[4][2];view_corner_radii(n,radii);
    AsterPathCommand commands[10];size_t len=view_round_rect(commands,n->x,n->y,w,h,radii);
    status=aster_path_create(destination->graphics,&path);
    if (status==ASTER_OK) status=aster_path_set(path,commands,len);
    if (status==ASTER_OK) status=aster_draw_group(destination->graphics,&clip);
    if (status==ASTER_OK) status=aster_draw_clip(clip,path,ASTER_FILL_NONZERO);
    if (status==ASTER_OK) status=aster_draw_append(destination,clip);
    if (status==ASTER_OK) status=aster_draw_image(destination->graphics,image,&draw);
    if (status==ASTER_OK) status=aster_draw_transform(draw,(AsterTransform){(float)(1/scale),0,0,(float)(1/scale),(float)(l/scale),(float)(t/scale)});
    if (status==ASTER_OK) status=aster_draw_append(clip,draw);
    return status;
}
