/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "../src/graphics/blur.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "test_memory.h"
int main(int argc,char **argv)
{
    TestMemory memory={0}; Aster *owner=test_instance(&memory);
    if(argc==8&&!strcmp(argv[1],"--oracle")){
        AsterBlurPlan plan;CHECK(aster_blur_plan(strtod(argv[2],NULL),&plan)==ASTER_OK);
        unsigned w=(unsigned)strtoul(argv[3],NULL,10),h=(unsigned)strtoul(argv[4],NULL,10),channels=(unsigned)strtoul(argv[5],NULL,10);
        CHECK(w&&h&&w<=4096&&h<=4096&&(channels==1||channels==4));size_t size=(size_t)w*h*channels;
        uint8_t *pixels=malloc(size),*scratch=malloc(size);CHECK(pixels&&scratch);FILE *f=fopen(argv[6],"rb");CHECK(f&&fread(pixels,1,size,f)==size);CHECK(!fclose(f));
        CHECK(aster_backend_blur(owner,&plan,pixels,scratch,w,h,channels)==ASTER_OK);f=fopen(argv[7],"wb");CHECK(f&&fwrite(pixels,1,size,f)==size);CHECK(!fclose(f));
        printf("sigma=%s support=%u passes=%u kernel=%u\n",argv[2],plan.support,plan.passes,plan.kernel_radius);free(scratch);free(pixels);OK(aster_destroy(owner));CHECK(!memory.bytes);return 0;
    }
    CHECK(argc==1);AsterBlurPlan plan;CHECK(aster_blur_plan(-1,&plan)==ASTER_INVALID);CHECK(aster_blur_plan(NAN,&plan)==ASTER_INVALID);
    CHECK(aster_blur_plan(1025,&plan)==ASTER_LIMIT);CHECK(aster_blur_plan(1024,&plan)==ASTER_OK);
    uint8_t tiny[4]={120,80,60,150},scratch[4];CHECK(aster_backend_blur(owner,&plan,tiny,scratch,1,1,4)==ASTER_OK);
    enum{W=97,H=97};uint8_t *pixels=malloc(W*H*4),*temp=malloc(W*H*4);CHECK(pixels&&temp);
    const double sigmas[]={0,.01,.25,.5,1,2,3,3.01,4,8,12};
    for(unsigned k=0;k<sizeof(sigmas)/sizeof(*sigmas);++k){CHECK(aster_blur_plan(sigmas[k],&plan)==ASTER_OK);
        memset(pixels,0,W*H*4);for(unsigned y=40;y<57;++y)for(unsigned x=40;x<57;++x){uint8_t *p=pixels+(y*W+x)*4;p[0]=70;p[1]=120;p[2]=150;p[3]=180;}
        CHECK(aster_backend_blur(owner,&plan,pixels,temp,W,H,4)==ASTER_OK);
        for(unsigned y=0;y<H;++y)for(unsigned x=0;x<W;++x){const uint8_t *p=pixels+(y*W+x)*4;
            CHECK(p[0]<=p[3]&&p[1]<=p[3]&&p[2]<=p[3]);CHECK(!memcmp(p,pixels+(y*W+W-x-1)*4,4));CHECK(!memcmp(p,pixels+((H-y-1)*W+x)*4,4));}
    }
    free(temp);free(pixels);OK(aster_destroy(owner));CHECK(!memory.bytes);puts("PASS blur validation, small/large sigma, symmetry and premultiplied channel invariants");return 0;
}
