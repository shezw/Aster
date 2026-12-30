/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "../src/graphics/shadow_mask.h"
#include "test_memory.h"
#include "../src/graphics/blur.h"
#include <math.h>
AsterStatus test_blur_reference(const AsterBlurPlan *,uint8_t *,uint8_t *,uint32_t,uint32_t,unsigned);
static uint32_t mapped(uint32_t x,uint32_t extent,uint32_t full,uint32_t cap)
{
    if(extent==full||x<cap)return x;
    if(x<cap+full-extent+1)return cap;
    return x-(full-extent);
}
uint8_t aster_shadow_mask_at(const AsterShadowMask *m,int64_t x,int64_t y)
{
    if(!m||!m->pixels||x<0||y<0||(uint64_t)x>=m->full_width||(uint64_t)y>=m->full_height)return 0;
    uint32_t sx=mapped((uint32_t)x,m->width,m->full_width,m->left),sy=mapped((uint32_t)y,m->height,m->full_height,m->top);
    return m->pixels[(size_t)sy*m->width+sx];
}
double aster_shadow_mask_sample(const AsterShadowMask *m,double x,double y)
{
    /* Pixel-center coordinates in the uncompressed mask. */
    if(!m||!isfinite(x)||!isfinite(y)||x<=-1||y<=-1||x>=m->full_width||y>=m->full_height)return 0;
    int64_t ix=(int64_t)floor(x),iy=(int64_t)floor(y);double u=x-ix,v=y-iy;
    return (1-v)*((1-u)*aster_shadow_mask_at(m,ix,iy)+u*aster_shadow_mask_at(m,ix+1,iy))+
        v*((1-u)*aster_shadow_mask_at(m,ix,iy+1)+u*aster_shadow_mask_at(m,ix+1,iy+1));
}

static void compare(Aster *a,const AsterShadowShape *s,double sigma)
{
    AsterShadowMask full,compact;OK(aster_shadow_mask_create(a,s,sigma,false,&full));OK(aster_shadow_mask_create(a,s,sigma,true,&compact));
    CHECK(full.full_width==compact.full_width && full.full_height==compact.full_height);
    for(uint32_t y=0;y<full.height;++y)for(uint32_t x=0;x<full.width;++x){
        unsigned want=full.pixels[(size_t)y*full.width+x],actual=aster_shadow_mask_at(&compact,x,y);
        if(want!=actual)fprintf(stderr,"mask sigma=%g shape=%gx%g at=%u,%u expected=%u actual=%u compact=%ux%u\n",sigma,s->width,s->height,x,y,want,actual,compact.width,compact.height);
        CHECK(want==actual);
    }
    CHECK(!aster_shadow_mask_at(&compact,-1,0)&&!aster_shadow_mask_at(&compact,0,full.height));
    CHECK(!aster_shadow_mask_sample(&compact,INFINITY,0));
    aster_shadow_mask_clear(&compact);aster_shadow_mask_clear(&full);
}
static void native_blur(Aster *a)
{
    AsterBackend b=aster_backend_compiled(ASTER_ROMAN)?ASTER_ROMAN:(aster_backend_compiled(ASTER_CAIRO)?ASTER_CAIRO:ASTER_THORVG);
    if(!aster_backend_compiled(b))return;
    AsterGraphics *g=NULL;OK(aster_graphics_create(a,b,&g));
    enum{H=17,MAX=20*H*4};
    uint8_t reference[MAX],actual[MAX],scratch[MAX];
    const double sigmas[]={.25,.5,1,2,3};
    for(unsigned channels=1;channels<=4;channels+=3)for(unsigned w=17;w<=20;w+=3)
        for(size_t k=0;k<sizeof(sigmas)/sizeof(*sigmas);k++){
            size_t bytes=w*H*channels;
            for(size_t j=0;j<bytes;j++)actual[j]=reference[j]=(uint8_t)((j*1597)^(j>>1));
            AsterBlurPlan plan;OK(aster_blur_plan(sigmas[k],&plan));
            OK(test_blur_reference(&plan,reference,scratch,w,H,channels));
            OK(aster_backend_blur(a,&plan,actual,scratch,w,H,channels));
            for(size_t j=0;j<bytes;j++)CHECK(abs((int)actual[j]-reference[j])<=1);
        }
    aster_graphics_destroy(g);
}
int main(int argc,char **argv)
{
    TestMemory m={0};Aster *a=test_instance(&m);size_t base=m.bytes;
    if(argc>1){
        CHECK(argc==14&&!strcmp(argv[1],"--oracle"));AsterShadowShape shape={.width=strtod(argv[2],NULL),.height=strtod(argv[3],NULL)};
        for(unsigned i=0;i<8;++i)shape.radius[i/2][i%2]=strtod(argv[5+i],NULL);
        AsterShadowMask mask;OK(aster_shadow_mask_create(a,&shape,strtod(argv[4],NULL),false,&mask));
        FILE *out=fopen(argv[13],"wb");CHECK(out);size_t size=(size_t)mask.width*mask.height;CHECK(fwrite(mask.pixels,1,size,out)==size);CHECK(!fclose(out));
        printf("%u %u %u\n",mask.width,mask.height,mask.padding);aster_shadow_mask_clear(&mask);OK(aster_destroy(a));CHECK(!m.bytes&&!m.blocks);return 0;
    }
    native_blur(a);CHECK(m.bytes==base);
    const AsterShadowShape cases[]={
        {300,180,{{8,8},{8,8},{8,8},{8,8}}},{300.25,180.75,{{2,9},{35,11},{17,4},{3,40}}},
        {12.5,180.25,{{6,80},{3,40},{6,6},{3,100}}},{300.75,9.25,{{60,4},{3,4},{18,4},{1,4}}},
        {.25,.75,{{0,0},{0,0},{0,0},{0,0}}},{61.25,37.75,{{50,90},{2,50},{12,20},{6,11}}},
        {300.5,180.125,{{0,0},{0,0},{0,0},{0,0}}},{0,20,{{0,0},{0,0},{0,0},{0,0}}}};
    const double sigmas[]={0,.25,.5,1,2,3,3.01,6,12};
    for(unsigned i=0;i<sizeof(cases)/sizeof(*cases);++i)for(unsigned j=0;j<sizeof(sigmas)/sizeof(*sigmas);++j){compare(a,&cases[i],sigmas[j]);CHECK(m.bytes==base);}
    AsterShadowShape large={800,480,{{8,8},{8,8},{8,8},{8,8}}};AsterShadowMask mask;OK(aster_shadow_mask_create(a,&large,6,true,&mask));
    CHECK(mask.width<100&&mask.height<100);printf("800x480 sigma=6 radius=8 mask=%ux%u (%zu bytes), expanded=%ux%u (%zu bytes)\n",mask.width,mask.height,(size_t)mask.width*mask.height,mask.full_width,mask.full_height,(size_t)mask.full_width*mask.full_height);
    aster_shadow_mask_clear(&mask);
    size_t count=0;
    for(size_t fail=0;fail<=count+1;++fail){size_t begin=m.calls;m.fail_at=fail?begin+fail:0;AsterStatus status=aster_shadow_mask_create(a,&large,6,true,&mask);
        bool injected=fail&&m.calls>=m.fail_at;m.fail_at=0;if(!fail)count=m.calls-begin;CHECK(status==(injected?ASTER_NOMEM:ASTER_OK));aster_shadow_mask_clear(&mask);CHECK(m.bytes==base);}
    OK(aster_destroy(a));CHECK(!m.bytes&&!m.blocks);printf("PASS 72 compact/full mask pixel comparisons; failure positions=%zu\n",count);return 0;
}
