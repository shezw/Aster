/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "../src/graphics/blur.h"
#include <math.h>
#include <string.h>
static void axis(const uint8_t *source,uint8_t *target,uint32_t width,uint32_t height,unsigned channels,const AsterBlurPlan *plan,unsigned radius,bool vertical)
{
    uint32_t major=vertical?width:height,minor=vertical?height:width;
    size_t stride=vertical?(size_t)width*channels:channels,row_stride=vertical?channels:(size_t)width*channels;
    for(uint32_t row=0;row<major;++row)for(unsigned channel=0;channel<channels;++channel){
        const uint8_t *src=source+(size_t)row*row_stride+channel;uint8_t *dst=target+(size_t)row*row_stride+channel;
        if(plan->kernel_radius){
            for(uint32_t at=0;at<minor;++at){uint32_t sum=0;
                for(unsigned k=0;k<=radius*2;++k){int64_t index=(int64_t)at+k-radius;
                    if(index>=0&&(uint64_t)index<minor)sum+=src[(size_t)index*stride]*plan->weights[k];}
                dst[(size_t)at*stride]=(uint8_t)((sum+32768)>>16);
            }
        }else{
            unsigned sum=0,divisor=radius*2+1;
            for(unsigned i=0;i<=radius&&i<minor;++i)sum+=src[(size_t)i*stride];
            for(uint32_t at=0;at<minor;++at){dst[(size_t)at*stride]=(uint8_t)((sum+divisor/2)/divisor);
                if(at>=radius)sum-=src[(size_t)(at-radius)*stride];
                if((uint64_t)at+radius+1<minor)sum+=src[((size_t)at+radius+1)*stride];}
        }
    }
}
AsterStatus test_blur_reference(const AsterBlurPlan *plan,uint8_t *pixels,uint8_t *scratch,uint32_t width,uint32_t height,unsigned channels)
{
    if(!plan||!pixels||!scratch||pixels==scratch||!width||!height||(channels!=1&&channels!=4)||plan->passes>3||plan->kernel_radius>11)return ASTER_INVALID;
    if((size_t)width>SIZE_MAX/channels/height)return ASTER_LIMIT;
    for(unsigned pass=0;pass<plan->passes;++pass){unsigned radius=plan->kernel_radius?plan->kernel_radius:plan->radii[pass];
        if(radius>1024)return ASTER_LIMIT;
        if(!radius)continue;axis(pixels,scratch,width,height,channels,plan,radius,false);axis(scratch,pixels,width,height,channels,plan,radius,true);}
    return ASTER_OK;
}
