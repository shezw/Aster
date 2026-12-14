/* Aster | A S T E R | 2026-11-20
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "filter_layer.h"
#include "../graphics/gfx_internal.h"
#include "../graphics/blur.h"
#include <limits.h>
#include <math.h>

struct ViewFilterLayer { ViewFilterLayer *next; AsterGraphics *scene; };

AsterStatus view_filter_scene(AsterView *v,AsterGraphics **scene)
{
    ViewFilterLayer *layer=aster_allocate(v->owner,sizeof(*layer));
    if (!layer) return ASTER_NOMEM;
    AsterStatus status=aster_graphics_create_offscreen(v->graphics,scene);
    if (status!=ASTER_OK) { aster_free(v->owner,layer);return status; }
    *layer=(ViewFilterLayer){v->filters,*scene};
    v->filters=layer;
    return ASTER_OK;
}

void view_filter_clear(AsterView *v)
{
    while (v->filters) {
        ViewFilterLayer *layer=v->filters;
        v->filters=layer->next;
        aster_graphics_destroy(layer->scene);
        aster_free(v->owner,layer);
    }
}

typedef struct { double x,y,scale; uint32_t width,height; } RasterBox;

static AsterStatus raster_box(AsterView *v,uint32_t i,AsterBounds ink,const AsterFilterOp *ops,size_t count,double scale,RasterBox *box)
{
    double left=floor(ink.x1*scale),top=floor(ink.y1*scale);
    double right=ceil(ink.x2*scale),bottom=ceil(ink.y2*scale);
    for (size_t j=0;j<count;++j) {
        const AsterFilterOp *op=ops+j;
        if (op->kind!=ASTER_FILTER_BLUR && op->kind!=ASTER_FILTER_DROP_SHADOW) continue;
        AsterBlurPlan blur;
        AsterStatus status=aster_blur_plan(op->amount,&blur);
        if (status!=ASTER_OK) return status;
        if (op->kind==ASTER_FILTER_BLUR) {
            left-=blur.support;top-=blur.support;right+=blur.support;bottom+=blur.support;
        } else if (op->color[3]>0) {
            left+=fmin(0,floor(op->offset_x)-blur.support);top+=fmin(0,floor(op->offset_y)-blur.support);
            right+=fmax(0,ceil(op->offset_x)+blur.support);bottom+=fmax(0,ceil(op->offset_y)+blur.support);
        }
    }
    if (!v->filter_root) {
        CssAffine inverse;
        if (!css_affine_inverse(view_client_matrix(v,i),&inverse)) return ASTER_OK;
        AsterRect visible=view_matrix_rect(inverse,(AsterRect){0,0,v->width,v->height});
        left=fmax(left,floor(visible.x*scale)-1);top=fmax(top,floor(visible.y*scale)-1);
        right=fmin(right,ceil((visible.x+visible.width)*scale)+1);
        bottom=fmin(bottom,ceil((visible.y+visible.height)*scale)+1);
    }
    double width=right-left,height=bottom-top;
    if (width<=0 || height<=0) return ASTER_OK;
    if (!isfinite(width) || !isfinite(height) || width>INT_MAX/4 || height>INT_MAX) return ASTER_LIMIT;
    *box=(RasterBox){left,top,scale,(uint32_t)width,(uint32_t)height};
    return ASTER_OK;
}

typedef struct {
    AsterGraphics *scene;
    AsterBounds ink;
    double scale;
    uint32_t *buffer;
    size_t capacity;
} TileSource;

static void release_target(TileSource *tile)
{
    if (!tile->buffer) return;
    tile->scene->ops->reset(tile->scene);
    tile->scene->target=(AsterDrawTarget){0};
    tile->scene->target_changed=true;
    aster_free(tile->scene->owner,tile->buffer);
    tile->buffer=NULL;tile->capacity=0;
}

static AsterStatus read_scene(void *context,double x,double y,uint32_t w,uint32_t h,uint32_t *out)
{
    TileSource *tile=context;
    size_t bytes=(size_t)w*h*4;
    if (x>tile->ink.x2 || y>tile->ink.y2 || x+w<tile->ink.x1 || y+h<tile->ink.y1) {
        memset(out,0,bytes);return ASTER_OK;
    }
    if (bytes>tile->capacity) {
        release_target(tile);
        tile->buffer=aster_allocate(tile->scene->owner,bytes);
        if (!tile->buffer) return ASTER_NOMEM;
        tile->capacity=bytes;
    }
    AsterTransform matrix={(float)tile->scale,0,0,(float)tile->scale,(float)-x,(float)-y};
    AsterStatus status=aster_draw_transform(aster_graphics_root(tile->scene),matrix);
    if (status==ASTER_OK) status=aster_graphics_target(tile->scene,(AsterDrawTarget){tile->buffer,w,h,w});
    if (status==ASTER_OK) status=aster_graphics_render(tile->scene,(AsterColor){0});
    if (status==ASTER_OK) memcpy(out,tile->buffer,bytes);
    return status;
}

AsterStatus view_filter_tiles(Aster *owner,const AsterFilterOp *ops,size_t count,AsterFilterRead read,AsterFilterEdge edge,void *context,
    double left,double top,AsterImage *output)
{
    uint32_t width=output->width,height=output->height;
    uint32_t tw=width<128?width:128,th=height<64?height:64;
    uint32_t *buffer=aster_allocate(owner,(size_t)tw*th*4);
    if (!buffer) return ASTER_NOMEM;
    AsterStatus status=ASTER_OK;
    for (uint32_t y=0;status==ASTER_OK && y<height;y+=th) for (uint32_t x=0;status==ASTER_OK && x<width;x+=tw) {
        uint32_t cols=width-x<tw?width-x:tw,rows=height-y<th?height-y:th;
        status=aster_filter_tile(owner,ops,count,read,edge,context,left+x,top+y,cols,rows,buffer);
        if (status==ASTER_OK) for (uint32_t row=0;row<rows;++row)
            memcpy(output->pixels+(size_t)(y+row)*width+x,buffer+(size_t)row*cols,(size_t)cols*4);
    }
    aster_free(owner,buffer);
    return status;
}

double view_filter_scale(const AsterView *v,uint32_t i)
{
    CssAffine m=view_client_matrix(v,i);
    double a=m.a*m.a+m.b*m.b,b=m.c*m.c+m.d*m.d,c=m.a*m.c+m.b*m.d;
    return v->pixel_ratio*sqrt((a+b+hypot(a-b,2*c))*.5);
}

AsterStatus view_filter_ops(AsterView *v,uint32_t i,const CssFilterList *list,double scale,
    const AsterFilterOp **ops,AsterFilterOp **storage)
{
    *storage=NULL;*ops=list->ops;
    bool resolve=scale!=1;
    for (size_t j=0;j<list->count && !resolve;++j) resolve=list->ops[j].current_color;
    if (!resolve) return ASTER_OK;
    AsterFilterOp *scaled=aster_allocate(v->owner,list->count*sizeof(*scaled));
    if (!scaled) return ASTER_NOMEM;
    memcpy(scaled,list->ops,list->count*sizeof(*scaled));
    for (size_t j=0;j<list->count;++j) {
        if (scaled[j].kind==ASTER_FILTER_BLUR || scaled[j].kind==ASTER_FILTER_DROP_SHADOW) scaled[j].amount*=scale;
        scaled[j].offset_x*=scale;scaled[j].offset_y*=scale;
        if (scaled[j].current_color) memcpy(scaled[j].color,css_used_rgba(&v->nodes[i].style->values[CSS_COLOR], (float[4]){0}),sizeof(scaled[j].color));
    }
    *storage=scaled;*ops=scaled;
    return ASTER_OK;
}

static bool try_hw_filter_composite(AsterView *v, AsterGraphics *source, const AsterFilterOp *ops,
                                    size_t count, const RasterBox *box, AsterImage *output)
{
    AsterGraphics *g = v->graphics;
    if (!g || !g->domain || !g->domain->acc2d_active || !ops || !count) return false;
    uint64_t caps = g->domain->acc2d_caps.op_caps;
    bool has_blur = false;
    for (size_t j = 0; j < count; ++j) {
        if (ops[j].kind == ASTER_FILTER_BLUR) {
            if (!(caps & ASTER_2D_CAP_GAUSSIAN_BLUR)) return false;
            has_blur = true;
        } else {
            float mat[20];
            if (!aster_filter_op_matrix(ops[j], mat)) return false;
            if (!(caps & ASTER_2D_CAP_COLOR_MATRIX)) return false;
        }
    }
    if (!has_blur && !(caps & ASTER_2D_CAP_COLOR_MATRIX)) return false;
    uint32_t w = box->width, h = box->height;
    if (w < 4u || h < 4u || w > 4096u || h > 4096u) return false;

    Aster2DSurface *tmp_a = aster_acc2d_acquire_group_surface(g, w, h);
    Aster2DSurface *tmp_b = tmp_a ? aster_acc2d_acquire_group_surface(g, w, h) : NULL;
    if (!tmp_a || !tmp_b) {
        if (tmp_b) aster_acc2d_release_group_surface(g, tmp_b);
        if (tmp_a) aster_acc2d_release_group_surface(g, tmp_a);
        return false;
    }
    if (aster_acc2d_ensure_cpu(g, tmp_a, NULL) != ASTER_OK || !tmp_a->vaddr || (tmp_a->stride_bytes & 3u)) {
        aster_acc2d_release_group_surface(g, tmp_b);
        aster_acc2d_release_group_surface(g, tmp_a);
        return false;
    }
    AsterTransform matrix = {(float)box->scale, 0, 0, (float)box->scale, (float)-box->x, (float)-box->y};
    AsterStatus st = aster_draw_transform(aster_graphics_root(source), matrix);
    if (st == ASTER_OK)
        st = aster_graphics_target(source, (AsterDrawTarget){(uint32_t *)tmp_a->vaddr, w, h, tmp_a->stride_bytes >> 2});
    if (st == ASTER_OK) st = aster_graphics_render(source, (AsterColor){0});
    source->ops->reset(source);
    source->target = (AsterDrawTarget){0};
    source->target_changed = true;
    if (st != ASTER_OK) {
        aster_acc2d_release_group_surface(g, tmp_b);
        aster_acc2d_release_group_surface(g, tmp_a);
        return false;
    }
    tmp_a->domain = ASTER_2D_DOMAIN_CPU_DIRTY;

    AsterPixelRect full = {0, 0, w, h};
    Aster2DSurface *cur = tmp_a, *nxt = tmp_b;
    bool ok = true;
    for (size_t j = 0; ok && j < count; ++j) {
        if (ops[j].kind == ASTER_FILTER_BLUR) {
            float rad = (float)ops[j].amount;
            if (rad > 0.05f) {
                if (rad > 64.0f) rad = 64.0f;
                ok = aster_acc2d_try_blur(g, cur, full, nxt, full, rad, rad);
                if (ok) { Aster2DSurface *t = cur; cur = nxt; nxt = t; }
            }
        } else {
            float mat[20];
            if (aster_filter_op_matrix(ops[j], mat)) {
                ok = aster_acc2d_try_color_matrix(g, cur, full, nxt, full, mat);
                if (ok) { Aster2DSurface *t = cur; cur = nxt; nxt = t; }
            }
        }
    }
    if (ok && aster_acc2d_ensure_cpu(g, cur, NULL) == ASTER_OK && cur->vaddr) {
        for (uint32_t row = 0; row < h; ++row) {
            memcpy(output->pixels + (size_t)row * w,
                   (const uint8_t *)cur->vaddr + (size_t)row * cur->stride_bytes,
                   (size_t)w * 4u);
        }
    } else {
        ok = false;
    }
    aster_acc2d_release_group_surface(g, tmp_b);
    aster_acc2d_release_group_surface(g, tmp_a);
    return ok;
}

AsterStatus view_filter_composite(AsterView *v,uint32_t i,AsterGraphics *source,const CssFilterList *list,AsterDrawNode *parent)
{
    AsterBounds ink=aster_node_local_bounds(aster_graphics_root(source));
    if (!ink.valid) return ASTER_OK;
    double scale=view_filter_scale(v,i);
    if (!isfinite(scale)) return ASTER_LIMIT;
    if (!scale) return ASTER_OK;
    AsterFilterOp *scaled=NULL;
    const AsterFilterOp *ops=NULL;
    AsterStatus status=view_filter_ops(v,i,list,scale,&ops,&scaled);
    if (status!=ASTER_OK)return status;
    RasterBox box={0};
    status=raster_box(v,i,ink,ops,list->count,scale,&box);
    if (status==ASTER_OK && box.width) {
        /* Include the original ink: an offset shadow can depend on a source
         * just outside the visible raster. */
        double left=fmin(ink.x1,box.x/scale),top=fmin(ink.y1,box.y/scale);
        view_effect_bounds(v,i,(AsterRect){left,top,fmax(ink.x2,(box.x+box.width)/scale)-left,
            fmax(ink.y2,(box.y+box.height)/scale)-top});
        AsterImage *output=NULL;AsterDrawNode *draw=NULL;
        status=aster_image_create(v->graphics,box.width,box.height,&output);
        if (status==ASTER_OK &&
            !aster_gpu_filter_scene(v->graphics,source,ops,list->count,box.x,box.y,box.scale,output) &&
            !try_hw_filter_composite(v,source,ops,list->count,&box,output)) {
            TileSource tile={.scene=source,.scale=scale,.ink={ink.x1*scale-1,ink.y1*scale-1,ink.x2*scale+1,ink.y2*scale+1,true}};
            status=view_filter_tiles(v->owner,ops,list->count,read_scene,NULL,&tile,box.x,box.y,output);
            release_target(&tile);
        }
        if (status==ASTER_OK) status=aster_draw_image(v->graphics,output,&draw);
        if (status==ASTER_OK) status=aster_draw_transform(draw,(AsterTransform){(float)(1/scale),0,0,(float)(1/scale),(float)(box.x/scale),(float)(box.y/scale)});
        if (status==ASTER_OK) status=aster_draw_append(parent,draw);
    }
    aster_free(v->owner,scaled);
    return status;
}
