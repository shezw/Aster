/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "vector_texture.h"
#include "gfx_internal.h"
#include "internal.h"
#include <math.h>
typedef struct {uint32_t x,y;uint64_t age;bool valid;} Tile;
struct AsterVectorTexture {
    AsterGraphics *scene;
    double width,height;
    AsterImageSize size;
    uint32_t tile_width,tile_height,count;
    uint32_t *pixels,*samples;
    size_t capacity;
    Tile tiles[4];
    uint64_t clock;
};
void aster_vector_texture_destroy(AsterVectorTexture *t)
{if(t){Aster *a=t->scene->owner;aster_graphics_destroy(t->scene);aster_free(a,t->pixels);aster_free(a,t->samples);aster_free(a,t);}}
AsterGraphics *aster_vector_texture_scene(AsterVectorTexture *t){return t?t->scene:NULL;}
AsterStatus aster_vector_texture_create(AsterGraphics *source,double width,double height,AsterVectorTexture **out)
{
    if(!out)return ASTER_INVALID;*out=NULL;
    if(!source || !isfinite(width) || !isfinite(height) || width<=0 || height<=0 || width>1e9 || height>1e9)return ASTER_INVALID;
    AsterVectorTexture *t=aster_allocate(source->owner,sizeof(*t));if(!t)return ASTER_NOMEM;
    *t=(AsterVectorTexture){.width=width,.height=height};AsterStatus status=aster_graphics_create_offscreen(source,&t->scene);
    if(status!=ASTER_OK){aster_free(source->owner,t);return status;}
    float w=width,h=height;AsterPathCommand commands[]={{ASTER_MOVE,{0,0}},{ASTER_LINE,{w*.5f,0}},
        {ASTER_LINE,{w,0}},{ASTER_LINE,{w,h}},{ASTER_LINE,{0,h}},{ASTER_CLOSE,{0}}};
    AsterPath *clip=NULL;status=aster_path_create(t->scene,&clip);
    if(status==ASTER_OK)status=aster_path_set(clip,commands,6);
    if(status==ASTER_OK)status=aster_draw_clip(aster_graphics_root(t->scene),clip,ASTER_FILL_NONZERO);
    if(status!=ASTER_OK){aster_vector_texture_destroy(t);return status;}
    *out=t;return ASTER_OK;
}
/* One lazily allocated working cell for tilted subpixel brushes. The
 * maximum is independent of surface size and paint/repeat count. */
AsterStatus aster_vector_texture_samples(AsterVectorTexture *t,uint32_t **out)
{
    if(!t || !out)return ASTER_INVALID;
    if(!t->samples)t->samples=aster_allocate(t->scene->owner,32*32*sizeof(uint32_t));
    *out=t->samples;return t->samples?ASTER_OK:ASTER_NOMEM;
}
void aster_vector_texture_invalidate(AsterVectorTexture *t){if(t)memset(t->tiles,0,sizeof(t->tiles));}
AsterImageSize aster_vector_texture_size(const AsterVectorTexture *t){return t?t->size:(AsterImageSize){0};}
AsterStatus aster_vector_texture_prepare(AsterVectorTexture *t,const AsterRasterSpan *s)
{
    if(!t || !s)return ASTER_INVALID;
    /* Reciprocal smallest singular value of the destination->source map.
     * Normalize first to avoid squaring very large/small derivatives. */
    double norm=fmax(fmax(fabs(s->dx),fabs(s->dy)),fmax(fabs(s->ex),fabs(s->ey)));
    if(!(norm>0) || !isfinite(norm))return ASTER_INVALID;
    double scale_x, scale_y;
    if ((s->dy == 0 && s->ex == 0) || (s->dx == 0 && s->ey == 0)) {
        /* For a scale or a quarter turn the two source axes are independent. */
        double width = fabs(s->dx) + fabs(s->ex);
        double height = fabs(s->dy) + fabs(s->ey);
        if (width == 0 || height == 0) return ASTER_INVALID;
        scale_x = 1 / width;
        scale_y = 1 / height;
    } else {
        double a=s->dx/norm,b=s->dy/norm,c=s->ex/norm,d=s->ey/norm,det=fabs(a*d-b*c);
        if(!det)return ASTER_INVALID;
        double p=a*a+b*b,q=c*c+d*d,dot=a*c+b*d;
        scale_x=scale_y=sqrt((p+q+hypot(p-q,2*dot))*.5)/(det*norm);
    }
    double fw=fmax(1,ceil(t->width*scale_x)),fh=fmax(1,ceil(t->height*scale_y));
    if(!isfinite(fw) || !isfinite(fh) || fw>1e9 || fh>1e9)return ASTER_LIMIT;
    uint32_t w=(uint32_t)fw,h=(uint32_t)fh,tw,th;
    /* Favor the direction walked by a raster span, without exceeding 4096
     * pixels per cache slot. Both tile orientations have the same budget. */
    if(fabs(s->dy)>fabs(s->dx)){th=h<256?h:256;tw=w<4096/th?w:4096/th;}
    else{tw=w<256?w:256;th=h<4096/tw?h:4096/tw;}
    uint64_t cells=(((uint64_t)w+tw-1)/tw)*(((uint64_t)h+th-1)/th);uint32_t count=cells<4?(uint32_t)cells:4;
    size_t required=(size_t)tw*th*count*sizeof(uint32_t);
    if(required>t->capacity){uint32_t *pixels=aster_reallocate(t->scene->owner,t->pixels,required);if(!pixels)return ASTER_NOMEM;t->pixels=pixels;t->capacity=required;}
    if(t->size.width!=w || t->size.height!=h || t->tile_width!=tw || t->tile_height!=th){
        memset(t->tiles,0,sizeof(t->tiles));t->size=(AsterImageSize){w,h};t->tile_width=tw;t->tile_height=th;t->count=count;}
    return ASTER_OK;
}
AsterStatus aster_vector_texture_row(AsterVectorTexture *t,uint32_t x,uint32_t y,const uint32_t **out,uint32_t *length)
{
    if(!t || !out || !length || x>=t->size.width || y>=t->size.height)return ASTER_INVALID;
    uint32_t tx=x/t->tile_width*t->tile_width,ty=y/t->tile_height*t->tile_height,index=0;
    for(uint32_t i=0;i<t->count;++i){Tile *tile=t->tiles+i;
        if(tile->valid && tile->x==tx && tile->y==ty){index=i;goto found;}
        if(!tile->valid || tile->age<t->tiles[index].age)index=i;
    }
    {
        Tile *tile=t->tiles+index;tile->valid=false;
        AsterTransform m={(float)(t->size.width/t->width),0,0,(float)(t->size.height/t->height),-(float)tx,-(float)ty};
        AsterStatus status=aster_draw_transform(aster_graphics_root(t->scene),m);
        uint32_t *pixels=t->pixels+(size_t)index*t->tile_width*t->tile_height;
        if(status==ASTER_OK)status=aster_graphics_target(t->scene,(AsterDrawTarget){pixels,t->tile_width,t->tile_height,t->tile_width});
        if(status==ASTER_OK)status=aster_graphics_render(t->scene,(AsterColor){0});
        if(status!=ASTER_OK)return status;tile->x=tx;tile->y=ty;tile->valid=true;
    }
found:
    if(++t->clock==0){for(unsigned i=0;i<4;++i)t->tiles[i].age=0;t->clock=1;}
    t->tiles[index].age=t->clock;
    *out=t->pixels+((size_t)index*t->tile_height+y-ty)*t->tile_width+x-tx;
    *length=t->tile_width-(x-tx);
    if(*length>t->size.width-x)*length=t->size.width-x;
    return ASTER_OK;
}

AsterStatus aster_vector_texture_texel(AsterVectorTexture *t,uint32_t x,uint32_t y,uint32_t *out)
{
    if(!out)return ASTER_INVALID;
    const uint32_t *row;uint32_t length;
    AsterStatus status=aster_vector_texture_row(t,x,y,&row,&length);
    if(status==ASTER_OK)*out=*row;
    return status;
}
