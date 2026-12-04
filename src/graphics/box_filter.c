/* Aster | A S T E R | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "blur.h"
#include <limits.h>
#include <string.h>
#if defined(__ARM_NEON) || defined(__ARM_NEON__)
#include <arm_neon.h>
#endif

typedef uint8_t UINT8;
typedef uint32_t UINT32;
#include <box.inc>

/* Pillow extends the first/last sample. A transparent guard at each end
 * gives the CSS transparent exterior, including radii larger than the line. */
static void box_axis(const uint8_t *src,uint8_t *dst,unsigned lines,int length,
                     size_t line_step,size_t pixel_step,unsigned channels,
                     int radius,uint8_t *input,uint8_t *output)
{
    int size=length+2;
    int left=radius+1<size?radius+1:size;
    int right=size>radius+1?size-radius-1:0;
    unsigned divisor=(unsigned)radius*2+1;
    uint32_t weight=(1u<<24)/divisor, fringe=((1u<<24)-weight*divisor)/2;
    memset(input,0,channels);
    memset(input+(size_t)(length+1)*channels,0,channels);
    for(unsigned line=0;line<lines;++line,src+=line_step,dst+=line_step){
        if(pixel_step==channels)memcpy(input+channels,src,(size_t)length*channels);
        else if(channels==1){
            const uint8_t *s=src;
            uint8_t *in=input+1;
            for(int x=0;x<length;++x,s+=pixel_step)in[x]=*s;
        }else if(channels==4){
            const uint8_t *s=src;
            uint32_t *in=(uint32_t *)(input+4);
            for(int x=0;x<length;++x,s+=pixel_step)memcpy(in+x,s,4);
        }else for(int x=0;x<length;++x)memcpy(input+(size_t)(x+1)*channels,src+(size_t)x*pixel_step,channels);
        if(channels==1)ImagingLineBoxBlur8(output,input,size-1,radius,left,right,weight,fringe);
        else ImagingLineBoxBlur32((pixel *)output,(pixel *)input,size-1,radius,left,right,weight,fringe);
        if(pixel_step==channels)memcpy(dst,output+channels,(size_t)length*channels);
        else if(channels==1){
            uint8_t *d=dst;
            const uint8_t *out=output+1;
            for(int x=0;x<length;++x,d+=pixel_step)*d=out[x];
        }else if(channels==4){
            uint8_t *d=dst;
            const uint32_t *out=(const uint32_t *)(output+4);
            for(int x=0;x<length;++x,d+=pixel_step)memcpy(d,out+x,4);
        }else for(int x=0;x<length;++x)memcpy(dst+(size_t)x*pixel_step,output+(size_t)(x+1)*channels,channels);
    }
}

AsterStatus aster_pillow_boxes(Aster *owner,const AsterBlurPlan *plan,uint8_t *pixels,
                               uint8_t *scratch,uint32_t width,uint32_t height,unsigned channels)
{
    uint32_t longest=width>height?width:height;
    if(longest>INT_MAX-1026 || (size_t)longest>SIZE_MAX/(2*channels)-2)return ASTER_LIMIT;
    size_t bytes=((size_t)longest+2)*channels;
    uint8_t *lines=aster_allocate(owner,2*bytes);
    if(!lines)return ASTER_NOMEM;
    size_t stride=(size_t)width*channels;
    for(unsigned p=0;p<plan->passes;++p){
        int radius=(int)plan->radii[p];
        if(!radius)continue;
        box_axis(pixels,scratch,height,(int)width,stride,channels,channels,radius,lines,lines+bytes);
        box_axis(scratch,pixels,width,(int)height,channels,stride,channels,radius,lines,lines+bytes);
    }
    aster_free(owner,lines);
    return ASTER_OK;
}

/* Private row views of Pillow's L8 and four-band reduction kernel. */
typedef struct PillowPlane {UINT8 **image8,**image;int bands;} *Imaging;
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
#define WORDS_BIGENDIAN 1
#endif
#define division_UINT32 aster_pillow_division
#define ImagingReduceNxN aster_pillow_reduce
#include <reduce.inc>
void aster_pixel_reduce8(const uint8_t *source,unsigned pitch,uint8_t *dest,unsigned width,unsigned scale)
{
    if(scale==32){
        for(unsigned x=0;x<width;++x){
            const uint8_t *p=source+x*32;
            uint32_t sum=512;
#if defined(__ARM_NEON) || defined(__ARM_NEON__)
            uint16x8_t acc0=vdupq_n_u16(0),acc1=vdupq_n_u16(0);
            for(unsigned y=0;y<32;++y,p+=pitch){
                acc0=vpadalq_u8(acc0,vld1q_u8(p));
                acc1=vpadalq_u8(acc1,vld1q_u8(p+16));
            }
            uint32x4_t s32=vpaddlq_u16(vaddq_u16(acc0,acc1));
            uint64x2_t s64=vpaddlq_u32(s32);
            sum+=(uint32_t)(vgetq_lane_u64(s64,0)+vgetq_lane_u64(s64,1));
#else
            for(unsigned y=0;y<32;++y,p+=pitch){
                for(unsigned i=0;i<32;i+=4)sum+=p[i]+p[i+1]+p[i+2]+p[i+3];
            }
#endif
            dest[x]=(uint8_t)(sum>>10);
        }
        return;
    }
    if(scale==8){
        for(unsigned x=0;x<width;++x){
            const uint8_t *p=source+x*8;
            uint32_t sum=32;
            for(unsigned y=0;y<8;++y,p+=pitch)
                sum+=p[0]+p[1]+p[2]+p[3]+p[4]+p[5]+p[6]+p[7];
            dest[x]=(uint8_t)(sum>>6);
        }
        return;
    }
    UINT8 *rows[32];
    for(unsigned i=0;i<scale;++i)rows[i]=(UINT8 *)source+i*pitch;
    int box[]={0,0,(int)(width*scale),(int)scale};
    struct PillowPlane input={.image8=rows},output={.image8=&dest};
    ImagingReduceNxN(&output,&input,box,scale,scale);
}

uint32_t aster_pixel_reduce_argb(uint32_t *pixels,unsigned scale)
{
    UINT8 *rows[32];
    for(unsigned i=0;i<scale;++i)rows[i]=(UINT8 *)(pixels+i*scale);
    uint32_t result;
    UINT8 *pixel=(UINT8 *)&result;
    struct PillowPlane input={.image=rows,.bands=4},output={.image=&pixel,.bands=4};
    int box[]={0,0,(int)scale,(int)scale};
    ImagingReduceNxN(&output,&input,box,(int)scale,(int)scale);
    return result;
}
