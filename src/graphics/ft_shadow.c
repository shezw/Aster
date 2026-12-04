/* Aster | A S T E R | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "shadow_mask.h"
#include "vendor_memory.h"
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_SYSTEM_H
#ifdef ASTER_EXTERNAL_FREETYPE
#include FT_MODULE_H
#include FT_OUTLINE_H
#endif
#include <math.h>
#include <limits.h>
#include <string.h>

void aster_flip_coverage(uint8_t *,const uint8_t *,size_t);
#ifndef ASTER_EXTERNAL_FREETYPE
extern const FT_Raster_Funcs ft_grays_raster;
#endif
void aster_pixel_reduce8(const uint8_t *,unsigned,uint8_t *,unsigned,unsigned);

/* Shape construction in CSS coordinates. FreeType flattens the cubic
 * outline, intersects it with the tile and computes its pixel coverage. */
enum { TILE=4, SCALE=32, SEGMENTS=8, POINTS=4*(1+SEGMENTS*3) };
typedef struct {double x,y;} Point;
typedef struct {Point points[POINTS];unsigned char tags[POINTS];unsigned count;} Outline;
static void add(Outline *o,Point p,unsigned char tag)
{o->points[o->count]=p;o->tags[o->count++]=tag;}
static void corner(Outline *o,double x,double y,double rx,double ry,int quadrant)
{
    const double step=1.57079632679489661923/SEGMENTS,k=4./3*tan(step/4);
    double start=quadrant*SEGMENTS*step;
    if(rx<=0 || ry<=0){
        static const int signs[4][2]={{1,1},{-1,1},{-1,-1},{1,-1}};
        add(o,(Point){x+signs[quadrant][0]*rx,y+signs[quadrant][1]*ry},FT_CURVE_TAG_ON);
        return;
    }
    double c=cos(start),s=sin(start);
    add(o,(Point){x+rx*c,y+ry*s},FT_CURVE_TAG_ON);
    for(int i=1;i<=SEGMENTS;++i){
        double q=start+step*i,cc=cos(q),ss=sin(q);
        add(o,(Point){x+rx*(c-k*s),y+ry*(s+k*c)},FT_CURVE_TAG_CUBIC);
        add(o,(Point){x+rx*(cc+k*ss),y+ry*(ss-k*cc)},FT_CURVE_TAG_CUBIC);
        add(o,(Point){x+rx*cc,y+ry*ss},FT_CURVE_TAG_ON);
        c=cc;s=ss;
    }
}
/* The gray raster asks for one transient cell pool per large tile. Reuse
 * that allocation for the remaining tiles within the same mask. */
typedef struct { Aster *owner; void *pool; size_t capacity; bool rendering,in_use; } Workspace;
static void *allocate(FT_Memory m,long n)
{
    Workspace *work=m->user;
    if(!work->rendering || work->in_use)return aster_allocate(work->owner,(size_t)n);
    if((size_t)n>work->capacity){
        void *memory=aster_reallocate(work->owner,work->pool,(size_t)n);
        if(!memory)return NULL;
        work->pool=memory;work->capacity=(size_t)n;
    }
    work->in_use=true;
    return work->pool;
}
static void release(FT_Memory m,void *p)
{
    Workspace *work=m->user;
    if(p==work->pool)work->in_use=false;
    else aster_free(work->owner,p);
}
static void *resize(FT_Memory m,long old,long n,void *p)
{
    Workspace *work=m->user;
    (void)old;
    void *memory=aster_reallocate(work->owner,p,(size_t)n);
    if(memory && p==work->pool){work->pool=memory;work->capacity=(size_t)n;}
    return memory;
}
AsterStatus aster_ft_shadow_coverage(Aster *owner,uint8_t *pixels,uint32_t w,uint32_t h,
                                     unsigned pad,const AsterShadowShape *shape)
{
    Outline o={0};
    const double (*r)[2]=shape->radius;
    corner(&o,pad+shape->width-r[2][0],pad+shape->height-r[2][1],r[2][0],r[2][1],0);
    corner(&o,pad+r[3][0],pad+shape->height-r[3][1],r[3][0],r[3][1],1);
    corner(&o,pad+r[0][0],pad+r[0][1],r[0][0],r[0][1],2);
    corner(&o,pad+shape->width-r[1][0],pad+r[1][1],r[1][0],r[1][1],3);
    AsterVendorScope scope={.owner=owner,.tag=&o};
    AsterVendorScope *saved=aster_vendor_enter(&scope);
    Workspace work={.owner=owner};
    struct FT_MemoryRec_ memory={&work,allocate,release,resize};
#ifdef ASTER_EXTERNAL_FREETYPE
    FT_Library ft_lib=NULL;
#else
    FT_Raster raster=NULL;
#endif
    uint8_t *tile=aster_allocate(owner,TILE*TILE*SCALE*SCALE);
    AsterStatus status=ASTER_NOMEM;
#ifdef ASTER_EXTERNAL_FREETYPE
    if(!tile || FT_New_Library(&memory,&ft_lib))goto done;
    FT_Add_Default_Modules(ft_lib);
#else
    if(!tile || ft_grays_raster.raster_new(&memory,&raster))goto done;
#endif
    work.rendering=true;
    FT_Vector points[POINTS];
    unsigned short last=(unsigned short)(o.count-1);
    FT_Outline outline={.n_contours=1,.n_points=(unsigned short)o.count,.points=points,.tags=o.tags,.contours=&last};
    FT_Bitmap bitmap={.pitch=-(int)(TILE*SCALE),.buffer=tile,.pixel_mode=FT_PIXEL_MODE_GRAY,.num_grays=256};
    FT_Raster_Params params={.target=&bitmap,.source=&outline,.flags=FT_RASTER_FLAG_AA};
    status=ASTER_OK;
    bool mirror_x=shape->width==floor(shape->width) && !memcmp(r[0],r[1],sizeof(r[0])) && !memcmp(r[3],r[2],sizeof(r[0]));
    bool mirror_y=shape->height==floor(shape->height) && !memcmp(r[0],r[3],sizeof(r[0])) && !memcmp(r[1],r[2],sizeof(r[0]));
    uint32_t end_x=mirror_x?(w+1)/2:w-pad,end_y=mirror_y?(h+1)/2:h-pad;
    for(uint32_t y=pad;y<end_y && status==ASTER_OK;y+=TILE)for(uint32_t x=pad;x<end_x;x+=TILE){
        unsigned tw=end_x-x<TILE?end_x-x:TILE,th=end_y-y<TILE?end_y-y:TILE;
        double left=x-pad,top=y-pad,right=shape->width-left-tw,bottom=shape->height-top-th;
        if(right>=0 && bottom>=0 &&
           (left>=r[0][0] || top>=r[0][1]) && (right>=r[1][0] || top>=r[1][1]) &&
           (right>=r[2][0] || bottom>=r[2][1]) && (left>=r[3][0] || bottom>=r[3][1])){
            for(unsigned row=0;row<th;++row)memset(pixels+(size_t)(y+row)*w+x,255,tw);
            continue;
        }
        /* Skip tiles strictly outside any rounded corner ellipse (already zeroed). */
        if(r[0][0]>0 && r[0][1]>0 && left+tw<=r[0][0] && top+th<=r[0][1]){
            double dx=(r[0][0]-(left+tw))/r[0][0],dy=(r[0][1]-(top+th))/r[0][1];
            if(dx*dx+dy*dy>1.0001)continue;
        }
        if(r[1][0]>0 && r[1][1]>0 && right+tw<=r[1][0] && top+th<=r[1][1]){
            double dx=(r[1][0]-(right+tw))/r[1][0],dy=(r[1][1]-(top+th))/r[1][1];
            if(dx*dx+dy*dy>1.0001)continue;
        }
        if(r[2][0]>0 && r[2][1]>0 && right+tw<=r[2][0] && bottom+th<=r[2][1]){
            double dx=(r[2][0]-(right+tw))/r[2][0],dy=(r[2][1]-(bottom+th))/r[2][1];
            if(dx*dx+dy*dy>1.0001)continue;
        }
        if(r[3][0]>0 && r[3][1]>0 && left+tw<=r[3][0] && bottom+th<=r[3][1]){
            double dx=(r[3][0]-(left+tw))/r[3][0],dy=(r[3][1]-(bottom+th))/r[3][1];
            if(dx*dx+dy*dy>1.0001)continue;
        }
        for(unsigned i=0;i<o.count;++i){
            double px=(o.points[i].x-x)*64*SCALE,py=(o.points[i].y-y)*64*SCALE;
            if(fabs(px)>(double)(LONG_MAX/4) || fabs(py)>(double)(LONG_MAX/4)){status=ASTER_LIMIT;goto done;}
            points[i]=(FT_Vector){lround(px),lround(py)};
        }
        bitmap.width=tw*SCALE;bitmap.rows=th*SCALE;
        memset(tile,0,(size_t)TILE*SCALE*bitmap.rows);
#ifdef ASTER_EXTERNAL_FREETYPE
        FT_Error error=FT_Outline_Render(ft_lib,&outline,&params);
#else
        FT_Error error=ft_grays_raster.raster_render(raster,&params);
#endif
        if(error){status=error==FT_Err_Out_Of_Memory?ASTER_NOMEM:ASTER_LIMIT;break;}
        for(unsigned j=0;j<th;++j)
            aster_pixel_reduce8(tile+(size_t)j*SCALE*TILE*SCALE,TILE*SCALE,pixels+(size_t)(y+j)*w+x,tw,SCALE);
    }
    if(status==ASTER_OK && mirror_x)for(uint32_t y=pad;y<end_y;++y){
        uint8_t *row=pixels+(size_t)y*w;
        aster_flip_coverage(row+end_x,row+pad,w-pad-end_x);
    }
    if(status==ASTER_OK && mirror_y)for(uint32_t y=end_y;y<h-pad;++y)
        memcpy(pixels+(size_t)y*w,pixels+(size_t)(h-1-y)*w,w);
done:
#ifdef ASTER_EXTERNAL_FREETYPE
    if(ft_lib)FT_Done_Library(ft_lib);
#else
    if(raster)ft_grays_raster.raster_done(raster);
#endif
    aster_free(owner,work.pool);
    aster_free(owner,tile);
    aster_vendor_leave(saved);
    return scope.failed?ASTER_NOMEM:status;
}
