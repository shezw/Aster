/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "gradient_area_oracle.h"
#include "background_sample.h"
#include "../src/image/bitmap_internal.h"
#include "test_memory.h"
#include <math.h>
static CssGradient *gradient(Aster *a,const char *text)
{
    CssSyntax syntax={0};OK(css_tokenize(a,text,strlen(text),false,&syntax));CssGradient *g=NULL;CssNumericContext numeric={.font_size=16};
    OK(css_gradient_compute(a,&syntax,(CssRange){0,(uint32_t)syntax.count-1},&numeric,&g));css_syntax_destroy(&syntax);return g;
}
static void pixel(uint32_t actual,uint32_t expected)
{if(actual!=expected)fprintf(stderr,"sample %08x expected %08x\n",actual,expected);CHECK(actual==expected);}
static uint32_t sample(const ViewBackgroundSample *s,AsterRasterSpan span)
{uint32_t result=0;span.count=1;OK(view_background_sample(s,&span,&result));return result;}
static AsterGraphics *graphics;
static void coverage(Aster *a)
{
    CssGradient *g=gradient(a,"linear-gradient(red,red)");float current[]={0,0,0,1};
    ViewBackgroundSample s={.geometry={.size={1,4},.origin={.25,0}},.map=CSS_AFFINE_IDENTITY};
    OK(css_gradient_resolve(g,1,4,current,&s.gradient));
    pixel(sample(&s,(AsterRasterSpan){.x=.5,.y=2,.dx=1,.ey=1}),0xbfbf0000);
    pixel(sample(&s,(AsterRasterSpan){.x=1.5,.y=2,.dx=1,.ey=1}),0x40400000);
    pixel(sample(&s,(AsterRasterSpan){.x=2.5,.y=2,.dx=1,.ey=1}),0);
    s.geometry=(CssBackgroundGeometry){.size={100,100}};
    /* A diamond centered on the top-left tile corner has one quarter of
     * its area inside the positive quadrant. */
    pixel(sample(&s,(AsterRasterSpan){.x=0,.y=0,.dx=1,.dy=1,.ex=-1,.ey=1}),0x40400000);
    s.map=(CssAffine){2,0,0,2,-1,-1};
    pixel(sample(&s,(AsterRasterSpan){.x=.5,.y=.5,.dx=.5,.ey=.5}),0x40400000);
    s.geometry=(CssBackgroundGeometry){.size={1,4},.step={2,4},.repeat={true,false}};s.map=CSS_AFFINE_IDENTITY;
    pixel(sample(&s,(AsterRasterSpan){.x=1,.y=2,.dx=1,.ey=1}),0x80800000);
    pixel(sample(&s,(AsterRasterSpan){.x=1.5,.y=2,.dx=1,.ey=1}),0);
    css_gradient_used_clear(&s.gradient);css_gradient_release(g);
}
static void tiny_tiles(Aster *a,TestMemory *m)
{
    const char *sources[]={"linear-gradient(red,red)","linear-gradient(rgba(255,0,0,.5),rgba(255,0,0,.5))",
        "repeating-linear-gradient(to right,red 0,blue .001px)","repeating-radial-gradient(circle,red 0,blue .001px)",
        "repeating-linear-gradient(to right,color(srgb 2 0 0 / .5) 0,color(srgb 2 0 0 / .5) .001px)"};
    const uint32_t expected[]={0xffff0000,0x80800000,0xff800080,0xff800080,0x80800000};const float current[]={0,0,0,1};
    for(unsigned j=0;j<5;++j){CssGradient *g=gradient(a,sources[j]);
        ViewBackgroundSample s={.geometry={.size={.001,.001},.step={.001,.001},.repeat={true,true}},.map=CSS_AFFINE_IDENTITY};
        OK(css_gradient_resolve(g,.001,.001,current,&s.gradient));size_t calls=m->calls;
        for(unsigned i=0;i<100;++i)pixel(sample(&s,(AsterRasterSpan){.x=10.5+i*.003,.y=10.5,.dx=1,.dy=.25,.ex=-.2,.ey=1}),expected[j]);
        CHECK(m->calls==calls);css_gradient_used_clear(&s.gradient);css_gradient_release(g);}
}
static void bitmap(void)
{
    uint32_t pixels[]={0xffff0000,0x80008000,0,0xffffffff};AsterBitmap b={.width=2,.height=2,.pixels=pixels};
    ViewBackgroundSample s={.bitmap=&b,.geometry={.size={2,2},.step={2,2},.repeat={true,true}},.map=CSS_AFFINE_IDENTITY};
    pixel(sample(&s,(AsterRasterSpan){.x=.5,.y=.5,.dx=1,.ey=1}),0xffff0000);
    pixel(sample(&s,(AsterRasterSpan){.x=0,.y=.5,.dx=1,.ey=1}),0xc0804000);
    pixel(sample(&s,(AsterRasterSpan){.x=2,.y=.5,.dx=1,.ey=1}),0xc0804000);
    pixel(sample(&s,(AsterRasterSpan){.x=0,.y=0,.dx=1,.ey=1}),0xa0806040);
    s.geometry.repeat[0]=s.geometry.repeat[1]=false;
    pixel(sample(&s,(AsterRasterSpan){.x=0,.y=.5,.dx=1,.ey=1}),0x80800000);
}
/* Each 8x8 cell has one red column over transparent. The interval spans
 * exactly 16 periods, so both the color and coverage are phase invariant. */
static void minified_tiles(void)
{
    uint32_t pixels[64];
    for (unsigned i=0;i<64;++i) pixels[i]=i%8==0 ? 0x80800000 : 0;
    AsterBitmap bitmap={.width=8,.height=8,.pixels=pixels};
    ViewBackgroundSample source={.bitmap=&bitmap,.map=CSS_AFFINE_IDENTITY};
    source.geometry=(CssBackgroundGeometry){.size={.0625,.0625},.step={.0625,.0625},.repeat={true,true}};
    for (unsigned phase=0;phase<12;++phase) {
        AsterRasterSpan span={.x=phase/128.,.y=.5,.dx=1,.ey=1};
        pixel(sample(&source,span),0x10100000);
        span=(AsterRasterSpan){.x=.25,.y=phase/128.,.dy=-1,.ex=1};
        pixel(sample(&source,span),0x10100000);
    }
    source.geometry.step[0]=source.geometry.step[1]=.125;
    pixel(sample(&source,(AsterRasterSpan){.x=.36,.y=.6,.dx=1,.ey=1}),0x04040000);

    /* The first 1.5 source texels include the complete translucent column.
     * Half of that pixel footprint is outside the nonrepeating source. */
    source.geometry=(CssBackgroundGeometry){.size={8,8}};
    pixel(sample(&source,(AsterRasterSpan){.x=0,.y=3.5,.dx=3,.ey=1}),0x2b2b0000);
    pixel(sample(&source,(AsterRasterSpan){.x=.5,.y=3.5,.dx=2,.ey=0x1p-56}),0x40400000);
    source.geometry.repeat[1]=true;
    source.geometry.step[1]=10;
    pixel(sample(&source,(AsterRasterSpan){.x=.5,.y=18,.dx=2,.ey=0x1p-56}),0x20200000);
    /* A fine checker should retain its mean on both sides of a tile seam. */
    for (unsigned y=0;y<8;++y) for (unsigned x=0;x<8;++x)
        pixels[y*8+x]=(x+y)%2 ? 0xffffffffu : 0xff000000u;
    source.geometry=(CssBackgroundGeometry){.size={8,8},.step={8,8},.repeat={true,true}};
    pixel(sample(&source,(AsterRasterSpan){.x=.5,.y=2.5,.dx=4,.ey=4}),0xff808080);
}
static void repetition(Aster *a,TestMemory *memory)
{
    const char *sources[]={"repeating-linear-gradient(to right,red 0px,blue .1px)","repeating-radial-gradient(circle,red 0px,blue .1px)",
        "repeating-radial-gradient(ellipse 100px .001px,red,blue)","repeating-linear-gradient(red 0px,blue 0px)"};
    float current[]={0,0,0,1};
    for(unsigned j=0;j<4;++j){CssGradient *g=gradient(a,sources[j]);ViewBackgroundSample s={.geometry={.size={100,100},.step={100,100},.repeat={true,true}},.map=CSS_AFFINE_IDENTITY};
        OK(css_gradient_resolve(g,100,100,current,&s.gradient));size_t calls=memory->calls;
        for(unsigned i=0;i<100;++i)pixel(sample(&s,(AsterRasterSpan){.x=10.5+i*.03,.y=10.5,.dx=1,.ey=1}),0xff800080);
        CHECK(memory->calls==calls);css_gradient_used_clear(&s.gradient);css_gradient_release(g);}
    CssGradient *g=gradient(a,"repeating-linear-gradient(currentColor 0px,30%,blue .1px)");
    ViewBackgroundSample s={.geometry={.size={100,100}},.map=CSS_AFFINE_IDENTITY};OK(css_gradient_resolve(g,100,100,current,&s.gradient));
    /* Resolve with a hint that is clamped by stop fixup; color-only updates
     * must preserve all positions/exponents and allocate no replacement. */
    CssGradientUsedStop *stops=s.gradient.stops;size_t calls=memory->calls;
    for(unsigned i=0;i<100;++i){float c[]={i/99.f,0,0,.5f};double p=stops[1].position,e=stops[0].exponent;
        css_gradient_current_color(g,c,&s.gradient);CHECK(stops==s.gradient.stops&&p==stops[1].position&&e==stops[0].exponent);}
    CHECK(memory->calls==calls);CHECK(fabs(s.gradient.average[0]-.25)<1e-6&&fabs(s.gradient.average[2]-.5)<1e-6&&fabs(s.gradient.average[3]-.75)<1e-6);
    css_gradient_used_clear(&s.gradient);css_gradient_release(g);
}
static void hard_stops(Aster *a,TestMemory *m)
{
    const struct {const char *css;double x,y,dx,dy,ex,ey,w,h,origin;uint32_t expected;} cases[]={
        {"linear-gradient(to right,red .25px,blue .25px)",.5,5,1,0,0,1,10,10,0,0xff4000bf},
        {"linear-gradient(to right,red .25px,blue .25px)",0,5,1,0,0,1,10,10,0,0x80400040},
        {"linear-gradient(to right,rgba(255,0,0,.5) .25px,rgba(0,0,255,.25) .25px)",.5,5,1,0,0,1,10,10,0,0x50200030},
        {"linear-gradient(to right,red .25px,blue .25px)",.5,5,1,0,0,1,1,10,.25,0xbf400080},
        {"linear-gradient(to right,red 0px .1px,blue .1px .2px,lime .2px .3px,white .3px .4px,black .4px)",.5,5,1,0,0,1,10,10,0,0xff333333},
        {"repeating-linear-gradient(to right,red 0px 1px,blue 1px 2px)",2,5,1,0,0,1,10,10,0,0xff800080},
        {"linear-gradient(to right,red 50px,blue 50px)",50.5,50,1,1,1,-1,100,100,0,0xff2000df},
        {"linear-gradient(to right,red 50px,blue 50px)",50.5,50,-1,-1,-1,1,100,100,0,0xff2000df},
        {"repeating-linear-gradient(to right,red 0px,blue .1px)",0,5,1,0,0,1,10,10,0,0x80400040}};
    const float current[]={0,0,0,1};
    for(size_t i=0;i<sizeof(cases)/sizeof(*cases);++i){CssGradient *g=gradient(a,cases[i].css);
        ViewBackgroundSample s={.geometry={.size={cases[i].w,cases[i].h},.origin={cases[i].origin,0}},.map=CSS_AFFINE_IDENTITY};
        OK(css_gradient_resolve(g,cases[i].w,cases[i].h,current,&s.gradient));
        AsterDrawNode *draw=NULL;OK(view_background_gradient_texture(graphics,&s,&draw,true));
        AsterRasterSpan warm={.x=cases[i].x,.y=cases[i].y,.dx=cases[i].dx,.dy=cases[i].dy,.ex=cases[i].ex,.ey=cases[i].ey};
        (void)sample(&s,warm);size_t calls=m->calls;
        uint32_t actual=sample(&s,warm);
        if(actual!=cases[i].expected)fprintf(stderr,"native hard-stop case %zu\n",i);
        pixel(actual,cases[i].expected);
        if(m->calls!=calls)fprintf(stderr,"case %zu warm allocations %zu\n",i,m->calls-calls);
        CHECK(m->calls==calls);aster_vector_texture_destroy(s.vector);css_gradient_used_clear(&s.gradient);css_gradient_release(g);}
    /* Independent uniform area integration of the point sampler. The oracle
     * neither clips polygons nor uses the production centroid routine. */
    const char *sources[]={"linear-gradient(to right,red 50px,blue 50px)",
        "linear-gradient(37deg,red 20% 30%,blue 30% 60%,lime 60%)",
        "repeating-linear-gradient(to right,red 0px .6px,blue .6px 1.5px)"};
    const CssGradientFootprint points[]={
        {50.2,50.7,1,.3,-.2,1,100,100},{50.25,50.1,1,1,1,-1,100,100},
        {-.1,.1,.8,.6,-.6,.8,100,100},{99.8,50,1,0,.2,1,100,100}};
    for(size_t j=0;j<sizeof(sources)/sizeof(*sources);++j){CssGradient *g=gradient(a,sources[j]);CssGradientUsed u;OK(css_gradient_resolve(g,100,100,current,&u));
        for(size_t i=0;i<sizeof(points)/sizeof(*points);++i){CssGradientFootprint f=points[i];double sum[4]={0};size_t calls=m->calls;
            for(unsigned y=0;y<256;++y)for(unsigned x=0;x<256;++x){double px=(x+.5)/256-.5,py=(y+.5)/256-.5,xx=f.x+f.dx*px+f.ex*py,yy=f.y+f.dy*px+f.ey*py;
                if(xx<0||yy<0||xx>f.width||yy>f.height)continue;uint32_t v=css_gradient_sample(&u,xx,yy);
                for(unsigned k=0;k<4;++k)sum[k]+=((v>>(k*8))&255)/65536.;}
            uint32_t actual=css_gradient_sample_pixel(&u,&f);
            for(unsigned k=0;k<4;++k)CHECK(fabs(((actual>>(k*8))&255)-sum[k])<=1.5);
            CHECK(m->calls==calls);}
        css_gradient_used_clear(&u);css_gradient_release(g);}
    puts("PASS linear hard-stop footprint: fractional edges, alpha, image crop, affine reflection/rotation, repeated seams, independent256x256 area oracle, zero allocations");
}
static void radial_stops(Aster *a,TestMemory *m)
{
    const float current[]={0,0,0,1};
    const struct {const char *css;CssGradientFootprint f;} cases[]={
        {"radial-gradient(circle at 50px 50px,red 10px,blue 10px)",{60.15,50,1,0,0,1,100,100}},
        {"radial-gradient(circle at 50px 50px,red 10px,blue 10px)",{57.1,57.1,.8,.6,-.6,.8,100,100}},
        {"radial-gradient(circle at 50px 50px,red 10px,blue 10px)",{57.1,57.1,-.8,-.6,-.6,.8,100,100}},
        {"radial-gradient(circle at 50.5px 50.5px,red .25px,blue .25px)",{50.5,50.5,1,0,0,1,100,100}},
        {"radial-gradient(circle at 50.5px 50.5px,red .5px,blue .5px)",{50.5,50.5,1,0,0,1,100,100}},
        {"radial-gradient(10px 4px,red 100%,blue 100%)",{55,53.5,1,0,.3,1,100,100}},
        {"radial-gradient(10px 4px,red 100%,blue 100%)",{55,53.5,-1,0,.3,1,100,100}},
        {"radial-gradient(circle at left top,red .4px,blue .4px)",{.1,.1,1,.2,-.2,1,100,100}},
        {"repeating-radial-gradient(circle,red 0px 1px,blue 1px 2px)",{52,50,1,0,0,1,100,100}},
        {"repeating-radial-gradient(circle,red 0px 1px,blue 1px 2px)",{51.4,51.4,.8,.6,-.6,.8,100,100}},
        {"radial-gradient(circle,rgba(255,0,0,.5) 10px,rgba(0,0,255,.25) 10px)",{60,50,1,0,0,1,100,100}},
        {"radial-gradient(circle at -99999950px 50px,red 100000000px,blue 100000000px)",{50,50,1,0,0,1,100,100}},
        {"radial-gradient(100000px .5px,red 100%,blue 100%)",{50,50.5,1,0,0,1,100,100}},
        {"radial-gradient(100000px .5px,red 100%,blue 100%)",{50.2,50.1,.8,.6,-.6,.8,100,100}}};
    for(size_t i=0;i<sizeof(cases)/sizeof(*cases);++i){CssGradient *g=gradient(a,cases[i].css);CssGradientUsed u;
        OK(css_gradient_resolve(g,100,100,current,&u));CssGradientFootprint f=cases[i].f;size_t calls=m->calls;
        uint32_t value=css_gradient_sample_pixel(&u,&f);double sum[4]={0};
        for(unsigned y=0;y<512;++y)for(unsigned x=0;x<512;++x){double dx=(x+.5)/512-.5,dy=(y+.5)/512-.5;
            double xx=f.x+dx*f.dx+dy*f.ex,yy=f.y+dx*f.dy+dy*f.ey;
            if(xx<0||yy<0||xx>f.width||yy>f.height)continue;uint32_t point=css_gradient_sample(&u,xx,yy);
            for(unsigned k=0;k<4;++k)sum[k]+=((point>>(k*8))&255)/262144.;}
        for(unsigned k=0;k<4;++k){double delta=fabs(((value>>(k*8))&255)-sum[k]);
            if(delta>1.5)fprintf(stderr,"radial case%zu channel%u actual=%08x model=%g delta=%g\n",i,k,value,sum[k],delta);CHECK(delta<=1.5);}
        if(i==3)pixel(value,0xff3200cd);if(i==4)pixel(value,0xffc80037);
        CHECK(m->calls==calls);css_gradient_used_clear(&u);css_gradient_release(g);}
    puts("PASS radial hard-stop area: circle/ellipse/crop/alpha/repeat/affine/reflection/distant center/flat ellipse; independent512x512 oracle; zero allocations");
}
static void smooth_footprints(Aster *a,TestMemory *m)
{
    const struct {const char *css;CssGradientFootprint f;} cases[]={
        {"linear-gradient(to right,red .1px,blue .2px)",{.5,50,1,0,0,1,100,100}},
        {"linear-gradient(45deg,red 49.9%,blue 50.1%)",{50,50,2,.5,-.3,2,100,100}},
        {"linear-gradient(to right,transparent .05px,white .25px,transparent .4px)",{.5,50,1,0,0,1,100,100}},
        {"radial-gradient(circle 1px,red,blue)",{50,50,1,0,0,1,100,100}},
        {"radial-gradient(circle .25px,red,blue)",{50,50,1,0,0,1,100,100}},
        {"radial-gradient(circle .5px,red,blue)",{50,50,1,0,0,1,100,100}},
        {"radial-gradient(circle,red 10px,blue 10.2px)",{60.1,50,1,0,0,1,100,100}},
        {"radial-gradient(2px .3px,red,blue)",{50.2,50.1,.8,.6,-.6,.8,100,100}},
        {"radial-gradient(2px .3px,red,blue)",{50.2,50.1,-.8,-.6,-.6,.8,100,100}},
        {"radial-gradient(circle 1px at left top,rgba(255,0,0,.5),rgba(0,0,255,.25))",{.1,.1,1,.2,-.2,1,100,100}},
        {"repeating-radial-gradient(circle,red 0px,blue 2px)",{50,50,1,0,0,1,100,100}},
        {"repeating-radial-gradient(circle,red 0px,blue 2px)",{51.9,50.1,1,.2,-.2,1,100,100}},
        {"linear-gradient(to right,color(srgb 1 0 0) .1px,blue .8px)",{.5,50,1,0,0,1,100,100}},
        {"linear-gradient(to right,red 0px,.1px,blue 1px)",{.5,50,1,0,0,1,100,100}},
        {"radial-gradient(circle 1px,color(srgb 1 0 0),blue)",{50,50,1,0,0,1,100,100}},
        {"radial-gradient(circle 1px,red,.1px,blue)",{50,50,1,0,0,1,100,100}}};
    const float current[]={0,0,0,1};double worst=0;unsigned failures=0;
    for(size_t i=0;i<sizeof(cases)/sizeof(*cases);++i){CssGradient *g=gradient(a,cases[i].css);CssGradientUsed u;
        OK(css_gradient_resolve(g,100,100,current,&u));CssGradientFootprint f=cases[i].f;size_t calls=m->calls;
        uint32_t value=css_gradient_sample_pixel(&u,&f);double sum[4]={0};
        /* Uniform area quadrature is independent of the production clipping,
         * circle integrals and color-curve subdivision. */
        for(unsigned y=0;y<512;++y)for(unsigned x=0;x<512;++x){double dx=(x+.5)/512-.5,dy=(y+.5)/512-.5;
            double xx=f.x+dx*f.dx+dy*f.ex,yy=f.y+dx*f.dy+dy*f.ey;
            if(xx<0||yy<0||xx>f.width||yy>f.height)continue;uint32_t point=css_gradient_sample(&u,xx,yy);
            for(unsigned k=0;k<4;++k)sum[k]+=((point>>(k*8))&255)/262144.;}
        for(unsigned k=0;k<4;++k){double delta=fabs(((value>>(k*8))&255)-sum[k]);worst=fmax(worst,delta);
            if(delta>1.5){fprintf(stderr,"smooth case%zu channel%u actual=%08x model=%g delta=%g\n",i,k,value,sum[k],delta);++failures;}}
        CHECK(m->calls==calls);css_gradient_used_clear(&u);css_gradient_release(g);}
    printf("smooth footprint cases=%zu max_channel_error=%.6f failures=%u allocations=0\n",sizeof(cases)/sizeof(*cases),worst,failures);CHECK(!failures);
}
static void curve_matrix(Aster *a,TestMemory *m)
{
    const char *sources[]={
        "linear-gradient(37deg,color(srgb 1 0 0),blue)",
        "linear-gradient(to right,color(srgb 0 0 0),white)",
        "linear-gradient(to right,color(srgb 1 0 0 / .001),rgb(0 0 255 / .9))",
        "linear-gradient(to right,red,.001%,blue)",
        "linear-gradient(to right,red,99.999%,blue)",
        "radial-gradient(30px 4px,color(srgb 1 0 0),blue)",
        "radial-gradient(circle 4px,color(srgb 0 0 0),white)",
        "radial-gradient(circle 8px,color(srgb 1 0 0 / .001),rgb(0 0 255 / .9))",
        "radial-gradient(circle 4px,red,.001%,blue)",
        "radial-gradient(circle 4px,red,99.999%,blue)",
        "repeating-linear-gradient(71deg,red 0px,20%,blue 4px)",
        "repeating-radial-gradient(8px 3px,red 0px,20%,blue 4px)"};
    const float current[]={0,0,0,1};double worst=0;unsigned checked=0,failures=0;
    for(size_t j=0;j<sizeof(sources)/sizeof(*sources);++j){CssGradient *g=gradient(a,sources[j]);CssGradientUsed u;
        OK(css_gradient_resolve(g,100,100,current,&u));size_t calls=m->calls;
        for(unsigned i=0;i<32;++i){double scale[]={.04,.25,1,3};double angle=i*1.7,dx=cos(angle)*scale[i%4],dy=sin(angle)*scale[i%4];
            CssGradientFootprint f={u.radial?50+((i%8)-3.5)*1.25:((i*37)%100)+.1,
                u.radial?50+((i/8)-1.5)*.2:50,dx,dy,-dy*.7,dx*.7,100,100};
            if(css_gradient_pixel_mean(&u,&f))continue;uint32_t value=css_gradient_sample_pixel(&u,&f);double sum[4]={0};
            for(unsigned y=0;y<256;++y)for(unsigned x=0;x<256;++x){double xx=(x+.5)/256-.5,yy=(y+.5)/256-.5;
                double px=f.x+xx*f.dx+yy*f.ex,py=f.y+xx*f.dy+yy*f.ey;
                if(px<0||py<0||px>f.width||py>f.height)continue;uint32_t point=css_gradient_sample(&u,px,py);
                for(unsigned k=0;k<4;++k)sum[k]+=((point>>(8*k))&255)/65536.;}
            for(unsigned k=0;k<4;++k){double error=fabs(((value>>(8*k))&255)-sum[k]);worst=fmax(worst,error);
                if(error>1.5){fprintf(stderr,"curve%zu sample%u channel%u error=%.6f\n",j,i,k,error);++failures;}}
            ++checked;
        }
        CssGradientFootprint zero={50,50,0,0,0,0,100,100};pixel(css_gradient_sample_pixel(&u,&zero),css_gradient_sample(&u,50,50));
        CHECK(m->calls==calls);css_gradient_used_clear(&u);css_gradient_release(g);
    }
    printf("curve matrix samples=%u max_channel_error=%.6f failures=%u allocations=0\n",checked,worst,failures);CHECK(!failures);
}
int main(int argc,char **argv)
{
    TestMemory memory={0};Aster *a=test_instance(&memory);size_t base=memory.bytes;AsterBackend backend=(argc>1&&!strcmp(argv[1],"roman"))?ASTER_ROMAN:((argc>1&&!strcmp(argv[1],"thorvg"))?ASTER_THORVG:ASTER_CAIRO);OK(aster_graphics_create(a,backend,&graphics));coverage(a);bitmap();minified_tiles();repetition(a,&memory);tiny_tiles(a,&memory);hard_stops(a,&memory);radial_stops(a,&memory);
    smooth_footprints(a,&memory);curve_matrix(a,&memory);aster_graphics_destroy(graphics);CHECK(memory.bytes==base);OK(aster_destroy(a));CHECK(!memory.bytes&&!memory.blocks);
    puts("PASS background sampler: fractional/affine coverage, premultiplied bilinear wrap, subpixel and degenerate repeat, currentColor, zero sample allocations");return 0;
}
