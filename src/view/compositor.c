/* Aster | CPU compositor | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "view_internal.h"
#include "compositor.h"
#include "../dom/image_resource.h"
#include "../graphics/gfx_internal.h"
#include "../text/layout_cache.h"
#include <math.h>

/* Samples are in the source's local coordinates, before any backend clip,
 * group opacity or destination blending. Integer translations preserve this
 * sampling grid. Other footprints use the original rasterizer. */
struct ViewRasterTile {
    ViewRasterTile *prev,*next;
    uint64_t version,rows;
    int32_t left,top;
    uint32_t width;
    double dx,ey,phase_x,phase_y;
    size_t bytes;
    uint32_t pixels[];
};
static void unlink_tile(ViewCompositor *c,ViewRasterTile *t)
{
    if(t->prev)t->prev->next=t->next;else c->first=t->next;
    if(t->next)t->next->prev=t->prev;else c->last=t->prev;
}
static void touch(ViewCompositor *c,ViewRasterTile *t)
{
    t->prev=NULL;t->next=c->first;if(c->first)c->first->prev=t;else c->last=t;
    c->first=t;
}
static void evict(ViewCompositor *c)
{
    ViewRasterTile *t=c->last;unlink_tile(c,t);c->tiles_bytes-=t->bytes;
    aster_free(c->owner,t);++c->stats.evictions;
}
bool view_cache_image(void *opaque,size_t bytes)
{
    AsterView *v=opaque;ViewCompositor *c=&v->compositor;
    if(bytes>c->resource_limit)return false;
    size_t room=c->resource_limit-bytes;
    dom_image_cache_trim(c->document,room);
    while(c->tiles_bytes>room-c->document->idle_image_bytes)evict(c);
    size_t used=c->group_bytes+c->layer_bytes+c->tiles_bytes+c->document->idle_image_bytes+bytes;
    if(used>c->stats.peak_bytes)c->stats.peak_bytes=used;
    return true;
}
void view_compositor_trim(void *opaque)
{
    AsterView *v=opaque;
    ViewCompositor *c=&v->compositor;
    view_text_image_cache_clear(v);
    if(v->text)text_layout_cache_trim(v->text);
    view_compositor_clear(c);
    if(!c->locked && !v->graphics->domain->render_depth)view_layers_trim(c);
    if(c->groups && !c->locked && !v->graphics->domain->render_depth)view_group_forget(c);
    if(c->aster_first && !c->locked && !v->graphics->domain->render_depth)view_aster_cache_clear(c);
    if(c->layer_comp && !c->locked && !v->graphics->domain->render_depth)view_layer_comp_trim(c);
    if(v->graphics && v->graphics->domain && !v->graphics->domain->render_depth)
        aster_acc2d_trim_pools(v->graphics->domain);
}
void view_compositor_clear(ViewCompositor *c)
{
    dom_image_cache_trim(c->document,0);
    while(c->last)evict(c);
    view_paint_cache_clear(c);
    view_aster_cache_clear(c);
    view_layer_comp_clear(c);
    view_shadow_mask_cache_clear((AsterView *)c);
    for(unsigned i=0;i<8;++i){css_gradient_release(c->keys[i].gradient);c->keys[i]=(ViewRasterKey){0};}
}
static bool same_geometry(const CssBackgroundGeometry *a,const CssBackgroundGeometry *b)
{
    for(unsigned i=0;i<2;++i)if(a->size[i]!=b->size[i] || a->origin[i]!=b->origin[i] ||
        a->step[i]!=b->step[i] || a->repeat[i]!=b->repeat[i])return false;
    return true;
}
void view_compositor_source(ViewCompositor *c,ViewBackgroundSample *source,CssGradient *gradient,const float current[4])
{
    source->compositor=c;source->version=0;
    if(!c->resource_limit || source->geometry.size[0]<1 || source->geometry.size[1]<1)return;
    ViewRasterKey *oldest=c->keys;
    for(unsigned i=0;i<8;++i){
        ViewRasterKey *key=c->keys+i;
        if(key->gradient && same_geometry(&key->geometry,&source->geometry) &&
           !memcmp(key->current,current,sizeof(key->current)) && css_gradient_equal(key->gradient,gradient)){
            if(key->gradient!=gradient){css_gradient_retain(gradient);css_gradient_release(key->gradient);key->gradient=gradient;}
            source->version=key->version;return;
        }
        if(key->version<oldest->version)oldest=key;
    }
    css_gradient_retain(gradient);css_gradient_release(oldest->gradient);
    oldest->gradient=gradient;oldest->geometry=source->geometry;
    memcpy(oldest->current,current,sizeof(oldest->current));oldest->version=++c->serial;source->version=oldest->version;
}
static bool same_double(double a,double b,double ref)
{
    double tol=fmax(1e-9*fabs(ref),1e-12);
    return fabs(a-b)<=tol;
}
static ViewRasterTile *tile(ViewCompositor *c,uint64_t version,int32_t x,int32_t y,unsigned width,
                            const AsterRasterSpan *span,double phase_x,double phase_y)
{
    for(ViewRasterTile *t=c->first;t;t=t->next){
        if(t->version!=version || t->left!=x || t->top!=y || t->width!=width ||
           !same_double(t->dx,span->dx,span->dx) || !same_double(t->ey,span->ey,span->ey) ||
           !same_double(t->phase_x,phase_x,span->dx) || !same_double(t->phase_y,phase_y,span->ey))continue;
        if(c->first!=t){unlink_tile(c,t);touch(c,t);}return t;
    }
    size_t bytes=sizeof(ViewRasterTile)+(width==1?64:16)*width*sizeof(uint32_t);
    if(bytes>c->resource_limit)return NULL;
    size_t room=c->resource_limit-bytes;
    while(c->last && c->tiles_bytes+c->document->idle_image_bytes>room)evict(c);
    dom_image_cache_trim(c->document,room-c->tiles_bytes);
    ViewRasterTile *t=aster_allocate(c->owner,bytes);
    if(!t)return NULL;
    *t=(ViewRasterTile){.version=version,.left=x,.top=y,.width=width,.bytes=bytes,
        .dx=span->dx,.ey=span->ey,.phase_x=phase_x,.phase_y=phase_y};
    c->tiles_bytes+=bytes;touch(c,t);
    if(c->stats.peak_bytes<c->tiles_bytes+c->group_bytes+c->layer_bytes+c->document->idle_image_bytes)c->stats.peak_bytes=c->tiles_bytes+c->group_bytes+c->layer_bytes+c->document->idle_image_bytes;
    return t;
}
static bool uniform_row(const ViewBackgroundSample *s,const AsterRasterSpan *span)
{
    if(s->gradient.radial || s->gradient.dx!=0)return false;
    const CssBackgroundGeometry *g=&s->geometry;
    /* The entire footprint must lie inside one tile along X. Y may cross a
     * tile edge. Edge coverage on X is evaluated by the ordinary 2D cache. */
    double x=span->x-g->origin[0];
    if(g->repeat[0] && g->step[0]>0){x=fmod(x,g->step[0]);if(x<0)x+=g->step[0];}
    return x>=span->dx*.5 && x+(span->count-.5)*span->dx<=g->size[0];
}
bool view_compositor_span(const ViewBackgroundSample *s,const AsterRasterSpan *span,uint32_t *out,AsterStatus *status)
{
    ViewCompositor *c=s->compositor;
    if(!s->version || !span->count || !(span->dx>0) || span->dy!=0 || span->ex!=0 || !(span->ey>0))return false;
    double qx=span->x/span->dx,qy=span->y/span->ey;
    double x=floor(qx+1e-9),y=floor(qy+1e-9);
    if(!(fabs(x)<0x1p28 && fabs(y)<0x1p28) || span->count>=0x1p28)return false;
    bool strip=uniform_row(s,span);
    double phase_x=strip?0:span->x-x*span->dx,phase_y=span->y-y*span->ey;
    if(phase_x<0 || phase_x<=1e-9*span->dx)phase_x=0;
    if(phase_y<0 || phase_y<=1e-9*span->ey)phase_y=0;
    int32_t iy=(int32_t)y,ix=(int32_t)x;
    unsigned width=strip?1:64,height=strip?64:16;
    int32_t top=iy-(int32_t)((uint32_t)iy%(uint32_t)height);
    unsigned row=(unsigned)(iy-top);
    if(!strip && !s->gradient.radial && s->gradient.dy==0){
        double pos=span->y-s->geometry.origin[1];
        if(s->geometry.repeat[1] && s->geometry.step[1]>0){
            pos=fmod(pos,s->geometry.step[1]);if(pos<0)pos+=s->geometry.step[1];
        }
        if(pos>=.5*span->ey && pos+.5*span->ey<=s->geometry.size[1]){
            top=INT32_MIN;row=0;phase_y=0;
        }
    }
    for(unsigned done=0;done<span->count;){
        int32_t left=strip?0:ix-(int32_t)((uint32_t)ix%64u);
        unsigned col=strip?0:(unsigned)(ix-left);
        ViewRasterTile *t=tile(c,s->version,left,top,width,span,phase_x,phase_y);
        if(!t)return false;
        uint32_t *pixels=t->pixels+row*width;
        if(!(t->rows&(UINT64_C(1)<<row))){
            AsterRasterSpan run=*span;
            run.x=strip?span->x:(double)left*t->dx+t->phase_x;
            run.y=(top==INT32_MIN)?span->y:(double)iy*t->ey+t->phase_y;
            run.dx=t->dx;run.ey=t->ey;
            run.count=width;
            if(!view_background_minify_span(s,&run,pixels,status)){
                for(unsigned j=0;j<width && *status==ASTER_OK;++j)
                    pixels[j]=view_background_pixel(s,&run,run.x+j*run.dx,run.y,status);
            }
            if(*status!=ASTER_OK)return true;
            c->stats.rasterized_pixels+=width;t->rows|=UINT64_C(1)<<row;
        }
        unsigned count=span->count-done;
        if(strip){for(unsigned i=0;i<count;++i)out[done+i]=pixels[0];}
        else {if(count>width-col)count=width-col;memcpy(out+done,pixels+col,count*sizeof(*out));}
        c->stats.supplied_pixels+=count;done+=count;ix+=(int32_t)count;
    }
    return true;
}
AsterCompositorStats aster_view_compositor_stats(const AsterView *v)
{
    if(!v)return (AsterCompositorStats){0};
    AsterCompositorStats stats=v->compositor.stats;
    stats.layer_bytes=v->compositor.group_bytes+v->compositor.layer_bytes+v->compositor.aster_bytes+view_layer_comp_bytes(&v->compositor);
    stats.resource_bytes=v->compositor.tiles_bytes+v->document->idle_image_bytes;
    stats.live_bytes=stats.layer_bytes+stats.resource_bytes;
    return stats;
}
