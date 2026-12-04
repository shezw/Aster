/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "blur.h"
#include <math.h>
#include <string.h>
AsterStatus aster_blur_plan(double sigma,AsterBlurPlan *out)
{
    if(!out||!isfinite(sigma)||sigma<0)return ASTER_INVALID;*out=(AsterBlurPlan){0};
    if(sigma>1024)return ASTER_LIMIT;if(!sigma)return ASTER_OK;
    if(sigma<=3){
        unsigned radius=(unsigned)ceil(sigma*3.5);double sum=1,weight[12]={1};
        for(unsigned i=1;i<=radius;++i){weight[i]=exp(-.5*i*i/(sigma*sigma));sum+=2*weight[i];}
        unsigned total=0;
        for(unsigned i=1;i<=radius;++i){out->weights[radius+i]=out->weights[radius-i]=(uint32_t)floor(weight[i]/sum*65536+.5);total+=2*out->weights[radius+i];}
        out->weights[radius]=65536-total;out->kernel_radius=radius;out->support=radius;out->passes=1;return ASTER_OK;
    }
    int lower=(int)floor(sqrt(4*sigma*sigma+1));if(!(lower&1))--lower;
    int count=(int)lround((12*sigma*sigma-3*lower*lower-12*lower-9)/(-4*lower-4));if(count<0)count=0;if(count>3)count=3;
    out->passes=3;
    for(unsigned i=0;i<3;++i){out->radii[i]=(unsigned)((lower+(i<(unsigned)count?0:2)-1)/2);out->support+=out->radii[i];}
    return ASTER_OK;
}
