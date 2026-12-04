/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "gfx_internal.h"
#include "shadow_mask.h"
#include <math.h>
#include <string.h>
#include "native_pixels.h"
/* Expand one row of the compact nine-slice representation as contiguous
 * copies and one repeated center. Fractional sampling belongs to Pixman. */
static void mask_row(const AsterShadowMask *m,int64_t x,int64_t y,uint8_t *out,unsigned n)
{
    memset(out,0,n);
    if(!m->pixels || y<0 || y>=m->full_height || x>=m->full_width || x+(int)n<=0)return;
    if(x<0){unsigned skip=(unsigned)-x;out+=skip;n-=skip;x=0;}
    if((uint64_t)x+n>m->full_width)n=m->full_width-(uint32_t)x;
    unsigned vertical=m->full_height-m->height;
    if(vertical && y>m->top)y=y<=m->top+vertical?m->top:y-vertical;
    const uint8_t *src=m->pixels+(size_t)y*m->width;
    unsigned extra=m->full_width-m->width;
    if(!extra){memcpy(out,src+x,n);return;}
    if(x<m->left){
        unsigned take=m->left-(uint32_t)x;if(take>n)take=n;
        memcpy(out,src+x,take);out+=take;x+=take;n-=take;
    }
    if(n && x<=m->left+extra){
        unsigned take=m->left+extra+1-(uint32_t)x;if(take>n)take=n;
        memset(out,src[m->left],take);out+=take;x+=take;n-=take;
    }
    if(n)memcpy(out,src+x-extra,n);
}
static inline uint32_t mul_un8(uint32_t a,uint32_t b)
{ uint32_t t=a*b+0x80u; return (t+(t>>8))>>8; }
AsterStatus aster_shadow_image_recolor(AsterImage *image,const AsterShadowMask *mask,double x,double y,bool inverse,AsterColor color)
{
    if(!image||!mask||!isfinite(x)||!isfinite(y)||image->bitmap||image->graphics->owner!=mask->owner)return ASTER_INVALID;
    /* Far outside the mask has constant zero coverage. Clamp before conversion. */
    int64_t left=(int64_t)fmax(-(double)image->width-2,fmin(mask->full_width+1.,floor(x)));
    int64_t top=(int64_t)fmax(-(double)image->height-2,fmin(mask->full_height+1.,floor(y)));
    double fx=x-floor(x),fy=y-floor(y);
    enum {WIDTH=128,STRIDE=132};
    uint32_t aligned[2*STRIDE/4];uint8_t *rows=(uint8_t *)aligned;
    uint32_t pa=color.a,pr=(color.r*color.a+127u)/255u,pg=(color.g*color.a+127u)/255u,pb=(color.b*color.a+127u)/255u;
    uint32_t lut[256];
    for(unsigned m=0;m<256;++m){
        uint32_t cov=inverse?(255u-m):m;
        lut[m]=(mul_un8(pa,cov)<<24)|(mul_un8(pr,cov)<<16)|(mul_un8(pg,cov)<<8)|mul_un8(pb,cov);
    }
    if(!fx && !fy){
        for(uint32_t row=0;row<image->height;++row){
            uint32_t *dst=image->pixels+(size_t)row*image->width;
            for(uint32_t col=0;col<image->width;col+=WIDTH){
                unsigned n=image->width-col<WIDTH?image->width-col:WIDTH;
                mask_row(mask,left+col,top+row,rows,n);
                for(unsigned i=0;i<n;++i)dst[col+i]=lut[rows[i]];
            }
        }
        ++image->revision;
        return ASTER_OK;
    }
    uint32_t wx=(uint32_t)lround(fx*256.0),wy=(uint32_t)lround(fy*256.0);
    if(wx>256u)wx=256u;
    if(wy>256u)wy=256u;
    uint32_t ix=256u-wx,iy=256u-wy;
    for(uint32_t row=0;row<image->height;++row){
        uint32_t *dst=image->pixels+(size_t)row*image->width;
        for(uint32_t col=0;col<image->width;col+=WIDTH){
            unsigned n=image->width-col<WIDTH?image->width-col:WIDTH;
            mask_row(mask,left+col,top+row,rows,n+1);
            if(wy){
                mask_row(mask,left+col,top+row+1,rows+STRIDE,n+1);
                const uint8_t *r0=rows,*r1=rows+STRIDE;
                for(unsigned i=0;i<n;++i){
                    uint32_t t=r0[i]*ix+r0[i+1]*wx;
                    uint32_t b=r1[i]*ix+r1[i+1]*wx;
                    uint32_t cov=(t*iy+b*wy+32768u)>>16;
                    dst[col+i]=lut[cov];
                }
            }else{
                const uint8_t *r0=rows;
                for(unsigned i=0;i<n;++i){
                    uint32_t cov=(r0[i]*ix+r0[i+1]*wx+128u)>>8;
                    dst[col+i]=lut[cov];
                }
            }
        }
    }
    ++image->revision;
    return ASTER_OK;
}
AsterStatus aster_shadow_image(AsterGraphics *g,const AsterShadowMask *mask,double mask_x,double mask_y,AsterRect region,bool inverse,AsterColor color,AsterImage **out,double *x,double *y)
{
    if(!out)return ASTER_INVALID;*out=NULL;
    if(!g||!mask||mask->owner!=g->owner||!isfinite(mask_x)||!isfinite(mask_y)||!isfinite(region.x)||!isfinite(region.y)||!isfinite(region.width)||!isfinite(region.height))return ASTER_INVALID;
    if(region.width<=0||region.height<=0)return ASTER_OK;
    double left=floor(region.x),top=floor(region.y),width=ceil((double)region.x+region.width)-left,height=ceil((double)region.y+region.height)-top;
    if(width>INT32_MAX/4||height>INT32_MAX)return ASTER_LIMIT;
    AsterImage *image=NULL;AsterStatus status=aster_image_create(g,(uint32_t)width,(uint32_t)height,&image);
    if(status==ASTER_OK)status=aster_shadow_image_recolor(image,mask,left-mask_x,top-mask_y,inverse,color);
    if(status!=ASTER_OK){aster_image_destroy(image);return status;}
    *out=image;if(x)*x=left;if(y)*y=top;return ASTER_OK;
}
