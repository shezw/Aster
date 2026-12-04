/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "compositor.h"
#include "../graphics/native_pixels.h"
#include "../image/bitmap_internal.h"
#include <math.h>
#include "../geometry/coverage.h"
typedef AsterCoveragePoint Point;
static uint32_t pack(const double c[4])
{
    uint32_t p=0;for(unsigned k=0;k<4;++k)p|=(uint32_t)lround(fmax(0,fmin(255,c[k])))<<(k*8);return p;
}
static double wrap(double x,double period)
{x=fmod(x,period);return x<0?x+period:x;}
static uint32_t texel(const ViewBackgroundSample *s,AsterImageSize size,int64_t x,int64_t y,const bool repeat[2],AsterStatus *status)
{
    if(repeat[0]){if(x<0)x+=size.width;else if(x>=size.width)x-=size.width;}else x=x<0?0:x>=size.width?size.width-1:x;
    if(repeat[1]){if(y<0)y+=size.height;else if(y>=size.height)y-=size.height;}else y=y<0?0:y>=size.height?size.height-1:y;
    if(s->vector){uint32_t color=0;if(*status==ASTER_OK)*status=aster_vector_texture_texel(s->vector,(uint32_t)x,(uint32_t)y,&color);return color;}
    return s->bitmap->pixels[(size_t)y*size.width+(size_t)x];
}
static uint32_t color(const ViewBackgroundSample *s,double x,double y,AsterStatus *status)
{
    AsterImageSize size=s->vector?aster_vector_texture_size(s->vector):aster_bitmap_size(s->bitmap);const CssBackgroundGeometry *g=&s->geometry;
    bool repeat[]={g->repeat[0] && g->step[0]==g->size[0],g->repeat[1] && g->step[1]==g->size[1]};
    double px=x/g->size[0]*size.width-.5,py=y/g->size[1]*size.height-.5;
    int64_t ix=(int64_t)floor(px),iy=(int64_t)floor(py);double fx=px-ix,fy=py-iy;
    if(fx==0 && fy==0)return texel(s,size,ix,iy,repeat,status);
    uint32_t p[]={texel(s,size,ix,iy,repeat,status),texel(s,size,ix+1,iy,repeat,status),texel(s,size,ix,iy+1,repeat,status),texel(s,size,ix+1,iy+1,repeat,status)};
    return aster_pixel_bilinear(p,(float)fx,(float)fy);
}
static double coverage(const AsterRasterSpan *s,const double low[2],const double high[2])
{
    Point a[12]={{(-s->dx-s->ex)*.5,(-s->dy-s->ey)*.5},{(s->dx-s->ex)*.5,(s->dy-s->ey)*.5},
        {(s->dx+s->ex)*.5,(s->dy+s->ey)*.5},{(-s->dx+s->ex)*.5,(-s->dy+s->ey)*.5}},b[12];unsigned count=4;
    for(unsigned axis=0;axis<2;++axis){
        count=aster_clip_plane(a,count,b,axis==0,axis==1,low[axis]);
        count=aster_clip_plane(b,count,a,-(double)(axis==0),-(double)(axis==1),-high[axis]);
    }
    double area=fabs(aster_polygon_area(a,count));
    double pixel=fabs(s->dx*s->ey-s->dy*s->ex);return pixel?fmin(1,area/pixel):0;
}
/* AGG transforms the reconstruction grid, the CSS tile map supplies
 * texels, Pixman filters them and Pillow's native box filter reduces the cell. */
static uint32_t reduced(const ViewBackgroundSample *s,const AsterRasterSpan *span,double x,double y,
                        unsigned n,AsterStatus *status)
{
    uint32_t local[16],*pixels=local;
    if(n>4){
        *status=aster_vector_texture_samples(s->vector,&pixels);
        if(*status!=ASTER_OK)return 0;
    }
    for(unsigned j=0;j<n;++j){
        Point row[32];
        uint32_t *samples=pixels+j*n;
        aster_sample_grid_row(row,n,n,j,x,y,span->dx,span->dy,span->ex,span->ey);
        for(unsigned i=0;i<n;++i){
            double p[2];
            samples[i]=0;
            if(css_background_point(&s->geometry,row[i].x,row[i].y,p))
                samples[i]=color(s,p[0],p[1],status);
            if(*status!=ASTER_OK)return 0;
        }
    }
    return aster_pixel_reduce_argb(pixels,n);
}
uint32_t view_background_pixel(const ViewBackgroundSample *s,const AsterRasterSpan *span,double x,double y,AsterStatus *status)
{
    const CssBackgroundGeometry *g=&s->geometry;
    if(!(g->size[0]>0) || !(g->size[1]>0) || !isfinite(x) || !isfinite(y))return 0;
    if(s->vector && s->gradient.count && (span->dx*span->dy!=0 || span->ex*span->ey!=0) &&
       (s->gradient_samples[0]>1 || s->gradient_samples[1]>1))
        return reduced(s,span,x,y,32,status);
    double pos[]={x,y},half[]={.5*(fabs(span->dx)+fabs(span->ex)),.5*(fabs(span->dy)+fabs(span->ey))},p[2];
    bool continuous[]={g->repeat[0] && g->step[0]==g->size[0],g->repeat[1] && g->step[1]==g->size[1]};
    if(css_background_point(g,x,y,p) && (continuous[0] || (p[0]>=half[0] && p[0]+half[0]<=g->size[0])) &&
       (continuous[1] || (p[1]>=half[1] && p[1]+half[1]<=g->size[1])))return color(s,p[0],p[1],status);
    double first[2],last[2];
    for(unsigned a=0;a<2;++a){
        if(continuous[a] || !g->repeat[a])first[a]=last[a]=0;
        else {if(!(g->step[a]>0))return 0;first[a]=floor((pos[a]-half[a]-g->origin[a])/g->step[a]);last[a]=floor((pos[a]+half[a]-g->origin[a])/g->step[a]);
            if(!isfinite(first[a]) || !isfinite(last[a]) || last[a]-first[a]>3 || fabs(first[a])>0x1p52)return reduced(s,span,x,y,4,status);}
    }
    double sum[4]={0};
    for(unsigned iy=0;iy<=(unsigned)(last[1]-first[1]);++iy)for(unsigned ix=0;ix<=(unsigned)(last[0]-first[0]);++ix){
        double k[]={first[0]+ix,first[1]+iy},low[2],high[2],at[2];
        for(unsigned a=0;a<2;++a){
            if(continuous[a]){low[a]=-half[a]-1;high[a]=half[a]+1;at[a]=wrap(pos[a]-g->origin[a],g->size[a]);}
            else {low[a]=g->origin[a]+k[a]*g->step[a]-pos[a];high[a]=low[a]+g->size[a];at[a]=fmax(0,fmin(g->size[a],-low[a]));}
        }
        double weight=coverage(span,low,high);if(!weight)continue;
        uint32_t value=color(s,at[0],at[1],status);if(*status!=ASTER_OK)return 0;
        aster_pixel_accumulate(&value,1,weight,sum);
    }
    return pack(sum);
}
AsterStatus view_background_sample(const void *opaque,const AsterRasterSpan *input,uint32_t *out)
{
    const ViewBackgroundSample *s=opaque;CssAffine m=s->map;AsterRasterSpan span=*input;
    span.x=m.a*input->x+m.c*input->y+m.e;span.y=m.b*input->x+m.d*input->y+m.f;
    span.dx=m.a*input->dx+m.c*input->dy;span.dy=m.b*input->dx+m.d*input->dy;
    span.ex=m.a*input->ex+m.c*input->ey;span.ey=m.b*input->ex+m.d*input->ey;
    AsterStatus status=ASTER_OK;
    ViewBackgroundSample solid;
    AsterBitmap bitmap;
    uint32_t constant;
    if(s->gradient.count){
        CssGradientFootprint f={.dx=span.dx,.dy=span.dy,.ex=span.ex,.ey=span.ey};
        if(s->gradient.uniform || css_gradient_pixel_mean(&s->gradient,&f)){
            const float *c=s->gradient.uniform?s->gradient.stops[0].color:s->gradient.average;
            const double channels[]={255.*c[2],255.*c[1],255.*c[0],255.*c[3]};
            double bounded[]={fmin(channels[0],channels[3]),fmin(channels[1],channels[3]),fmin(channels[2],channels[3]),channels[3]};
            constant=pack(bounded);
            bitmap=(AsterBitmap){.pixels=&constant,.width=1,.height=1};
            solid=*s;solid.bitmap=&bitmap;solid.vector=NULL;s=&solid;
        }
    }
    if(!s->vector && !s->bitmap)return ASTER_INVALID;
    if(s->vector){
        AsterRasterSpan density=span;
        if(s->gradient.count){
            density.dx/=s->gradient_samples[0];density.ex/=s->gradient_samples[0];
            density.dy/=s->gradient_samples[1];density.ey/=s->gradient_samples[1];
        }
        // A linear brush that varies on one axis has identical rows or
        // columns. Store only one on the invariant axis, even after rotation.
        if(s->gradient.count && !s->gradient.radial && !s->gradient.conic){
            if(s->gradient.dy==0)
                density=(AsterRasterSpan){.dx=hypot(span.dx,span.ex)/s->gradient_samples[0],.ey=s->geometry.size[1]};
            else if(s->gradient.dx==0)
                density=(AsterRasterSpan){.dx=s->geometry.size[0],.ey=hypot(span.dy,span.ey)/s->gradient_samples[1]};
        }
        status=aster_vector_texture_prepare(s->vector,&density);
    }
    if(status==ASTER_OK && view_compositor_span(s,&span,out,&status))return status;
    if(status==ASTER_OK && view_background_minify_span(s,&span,out,&status))return status;
    if(s->compositor && s->gradient.count)s->compositor->stats.rasterized_pixels+=span.count;
    for(uint32_t i=0;i<span.count && status==ASTER_OK;++i)out[i]=view_background_pixel(s,&span,span.x+i*span.dx,span.y+i*span.dy,&status);
    return status;
}
