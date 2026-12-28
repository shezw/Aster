/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/graphics.h"
#include "posix.h"
#include <stdio.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <execinfo.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"%s:%d: %s\n",__FILE__,__LINE__,#x); exit(1); } } while (0)
#define OK(x) CHECK((x) == ASTER_OK)
typedef union { max_align_t align; size_t size; } Block;
typedef struct { size_t calls, fail, live, blocks; } Host;
static void *allocate(void *ctx, size_t bytes)
{
    Host *h = ctx;
    if (++h->calls == h->fail) {
        if (getenv("ASTER_TRACE_FAULTS")) {
            void *frames[16];
            int count = backtrace(frames,16);
            backtrace_symbols_fd(frames,count,2);
        }
        return NULL;
    }
    Block *b = malloc(sizeof(*b) + bytes);
    CHECK(b);
    b->size = bytes;
    h->live += bytes;
    h->blocks++;
    return b + 1;
}
static void deallocate(void *ctx, void *p)
{
    Host *h = ctx;
    Block *b = (Block *)p - 1;
    CHECK(h->blocks && h->live >= b->size);
    h->live -= b->size;
    h->blocks--;
    free(b);
}
static Aster *instance(Host *h)
{
    AsterConfig c;
    aster_config_init(&c);
    c.platform = aster_posix_platform();
    c.platform.context = h;
    c.platform.allocate = allocate;
    c.platform.deallocate = deallocate;
    Aster *a;
    OK(aster_create(&c,&a));
    return a;
}
static AsterPathStyle solid(AsterColor c)
{
    return (AsterPathStyle){.fill = {.kind = ASTER_BRUSH_SOLID,.color = c},.miter_limit = 4};
}
static AsterDrawNode *rect(AsterGraphics *g, AsterDrawNode *parent, float x, float y, float w, float h, AsterColor c)
{
    AsterPath *p;
    AsterDrawNode *n;
    OK(aster_path_create(g,&p));
    OK(aster_path_round_rect(p,x,y,w,h,5));
    AsterPathStyle s = solid(c);
    OK(aster_draw_path(g,p,&s,&n));
    OK(aster_draw_append(parent,n));
    return n;
}
static AsterDrawNode *scene(AsterGraphics *g)
{
    AsterDrawNode *root = aster_graphics_root(g), *group;
    AsterDrawNode *red = rect(g,root,8,8,64,64,(AsterColor){255,0,0,255});
    OK(aster_draw_group(g,&group));
    OK(aster_draw_opacity(group,128));
    OK(aster_draw_append(root,group));
    rect(g,group,40,40,64,64,(AsterColor){0,0,255,255});
    rect(g,group,60,60,24,24,(AsterColor){0,255,0,255});
    AsterPath *clip;
    OK(aster_path_create(g,&clip));
    OK(aster_path_round_rect(clip,40,40,55,55,9));
    OK(aster_draw_clip(group,clip,ASTER_FILL_NONZERO));
    AsterPath *p;
    AsterDrawNode *gradient;
    OK(aster_path_create(g,&p));
    OK(aster_path_round_rect(p,10,108,108,12,3));
    AsterColorStop stops[] = {{0,{20,40,220,255}},{.5f,{40,210,100,255}},{1,{240,180,20,255}}};
    AsterPathStyle style = {.fill = {.kind=ASTER_BRUSH_LINEAR,.x1=10,.y1=108,.x2=118,.y2=108,.stops=stops,.stop_count=3}};
    OK(aster_draw_path(g,p,&style,&gradient));
    OK(aster_draw_append(root,gradient));
    AsterImage *image;
    AsterDrawNode *bitmap;
    OK(aster_image_create(g,4,4,&image));
    uint32_t pixels[16];
    for (unsigned i=0;i<16;++i) pixels[i]=0xff203040u + (i%4)*0x00300000u + (i/4)*0x00003000u;
    OK(aster_image_update(image,pixels,4));
    OK(aster_draw_image(g,image,&bitmap));
    OK(aster_draw_transform(bitmap,(AsterTransform){6,0,0,6,96,8}));
    OK(aster_draw_append(root,bitmap));
    return red;
}
static void lifecycle(AsterBackend b, const char *output)
{
    Host h = {0};
    Aster *a = instance(&h);
    size_t instance_bytes = aster_memory_stats(a).live_bytes;
    AsterGraphics *g;
    OK(aster_graphics_create(a,b,&g));
    uint32_t pixels[128*128], copy[128*128];
    OK(aster_graphics_target(g,(AsterDrawTarget){pixels,128,128,128}));
    AsterDrawNode *red=scene(g);
    AsterColor translucent={24,40,80,96};
    OK(aster_graphics_render(g,translucent));memcpy(copy,pixels,sizeof(copy));
    for(size_t i=0;i<128*128;++i)pixels[i]=0x55aa7733;
    AsterPixelRect region={11,7,93,100};OK(aster_graphics_render_region(g,translucent,region));
    for(unsigned y=0;y<128;++y)for(unsigned x=0;x<128;++x)
        CHECK(pixels[y*128+x]==(x>=11 && x<104 && y>=7 && y<107?copy[y*128+x]:0x55aa7733));
    OK(aster_graphics_render(g,(AsterColor){0,0,0,255}));
    memcpy(copy,pixels,sizeof(copy));
    CHECK(pixels[20*128+20] == 0xffff0000u);
    CHECK((pixels[50*128+50]&0xff) >= 127 && (pixels[50*128+50]&0xff) <= 128);
    CHECK(pixels[100*128+100] == 0xff000000u);
    size_t stable=aster_memory_stats(a).live_bytes;
    for (int frame=0;frame<100;++frame) {
        AsterPathStyle style=solid((AsterColor){255,(uint8_t)(frame&1?0:40),0,255});
        OK(aster_draw_style(red,&style));
        OK(aster_graphics_render(g,(AsterColor){0,0,0,255}));
        CHECK(aster_memory_stats(a).live_bytes == stable);
    }
    CHECK(memcmp(copy,pixels,sizeof(copy)) == 0);
    FILE *f=fopen(output,"wb"); CHECK(f);
    CHECK(fwrite(pixels,sizeof(pixels),1,f) == 1); fclose(f);
    printf("backend=%d live=%zu peak=%zu calls=%zu\n",b,stable,aster_memory_stats(a).peak_bytes,h.calls);
    aster_graphics_reset(g);
    OK(aster_graphics_render(g,(AsterColor){0,0,0,255}));
    for (size_t i=0;i<128*128;++i) CHECK(pixels[i] == 0xff000000u);
    aster_graphics_destroy(g);
    CHECK(aster_memory_stats(a).live_bytes == instance_bytes);
    OK(aster_destroy(a)); CHECK(!h.live && !h.blocks);
}
static void faults(AsterBackend backend)
{
    size_t reached=0;
    for (size_t fail=1;fail<2000;++fail) {
        Host h={0};
        Aster *a=instance(&h);
        size_t instance_bytes = aster_memory_stats(a).live_bytes;
        AsterGraphics *g;
        OK(aster_graphics_create(a,backend,&g));
        scene(g);
        uint32_t pixels[128*128];
        OK(aster_graphics_target(g,(AsterDrawTarget){pixels,128,128,128}));
        h.fail=h.calls+fail;
        if (getenv("ASTER_TRACE_FAULTS")) fprintf(stderr,"backend=%d inject=%zu\n",backend,fail);
        AsterStatus s=aster_graphics_render(g,(AsterColor){0,0,0,255});
        bool injected=h.calls>=h.fail;
        CHECK(s == (injected ? ASTER_NOMEM : ASTER_OK));
        h.fail=0;
        OK(aster_graphics_render(g,(AsterColor){0,0,0,255}));
        CHECK(pixels[20*128+20] == 0xffff0000u);
        aster_graphics_destroy(g);
        CHECK(aster_memory_stats(a).live_bytes == instance_bytes);
        OK(aster_destroy(a));
        CHECK(!h.live && !h.blocks);
        if (!injected) { reached=fail-1; break; }
    }
    CHECK(reached);
    printf("backend=%d recovered allocation failures=%zu\n",backend,reached);
}
static void fractional_image(AsterBackend backend)
{
    Host host={0};Aster *a=instance(&host);AsterGraphics *g;OK(aster_graphics_create(a,backend,&g));
    AsterImage *image;OK(aster_image_create(g,8,8,&image));uint32_t data[64],pixels[16*16];
    for(unsigned y=0;y<8;++y)for(unsigned x=0;x<8;++x)data[y*8+x]=x<4 ? 0xff000000 : 0xffffffff;
    OK(aster_image_update(image,data,8));AsterDrawNode *draw;OK(aster_draw_image(g,image,&draw));OK(aster_draw_append(aster_graphics_root(g),draw));
    OK(aster_graphics_target(g,(AsterDrawTarget){pixels,16,16,16}));
    for(unsigned step=0;step<4;++step){float fraction=(float)step/4;
        OK(aster_draw_transform(draw,(AsterTransform){1,0,0,1,2+fraction,2}));OK(aster_graphics_render(g,(AsterColor){255,0,0,255}));
        unsigned channel=pixels[5*16+6]&255,expected=255-step*64;
        if(abs((int)channel-(int)expected)>2)fprintf(stderr,"fractional backend=%d step=%u actual=%u expected=%u\n",backend,step,channel,expected);
        CHECK(abs((int)channel-(int)expected)<=2);
    }
    aster_graphics_destroy(g);OK(aster_destroy(a));CHECK(!host.live && !host.blocks);
}
static void affine_image(AsterBackend backend)
{
    Host host={0};Aster *a=instance(&host);AsterGraphics *g;OK(aster_graphics_create(a,backend,&g));
    AsterImage *image;OK(aster_image_create(g,64,64,&image));uint32_t data[64*64],pixels[192*192];
    for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x)data[y*64+x]=x<32?0xff000000:0xffffffff;
    OK(aster_image_update(image,data,64));AsterDrawNode *draw;OK(aster_draw_image(g,image,&draw));OK(aster_draw_append(aster_graphics_root(g),draw));
    OK(aster_graphics_target(g,(AsterDrawTarget){pixels,192,192,192}));
    const AsterTransform cases[]={{2,0,0,2,20,20},{.93969262f,.34202014f,-.34202014f,.93969262f,60,20},{0,1,-1,0,100,20},{1,0,.5f,1,20,20},{-1,0,0,1,100.25f,20}};
    bool passed=true;
    for(size_t i=0;i<sizeof(cases)/sizeof(*cases);++i){AsterTransform m=cases[i];
        OK(aster_draw_transform(draw,m));OK(aster_graphics_render(g,(AsterColor){255,0,0,255}));
        double det=m.a*m.d-m.b*m.c;unsigned checked=0,max=0;
        for(unsigned y=0;y<192;++y)for(unsigned x=0;x<192;++x){
            double dx=x+.5-m.e,dy=y+.5-m.f,u=(m.d*dx-m.c*dy)/det-.5,v=(-m.b*dx+m.a*dy)/det-.5;
            if(u<30||u>33||v<15||v>45)continue;
            unsigned expected=(unsigned)lround(fmax(0,fmin(1,u-31))*255),actual=pixels[y*192+x]&255;
            unsigned delta=(unsigned)abs((int)actual-(int)expected);if(delta>max)max=delta;++checked;
        }
        printf("affine image backend=%d case=%zu samples=%u max_error=%u\n",backend,i,checked,max);passed&=checked>0&&max<=5;
    }
    aster_graphics_destroy(g);OK(aster_destroy(a));CHECK(!host.live&&!host.blocks);CHECK(passed);
}
int main(int argc,char **argv)
{
    CHECK(argc == 4);
    AsterBackend b=!strcmp(argv[1],"roman") ? ASTER_ROMAN : !strcmp(argv[1],"cairo") ? ASTER_CAIRO : ASTER_THORVG;
    CHECK(aster_backend_compiled(b));
    fractional_image(b);
    affine_image(b);
    lifecycle(b,argv[2]);
    if (!strcmp(argv[3],"faults")) faults(b);
    puts("Aster graphics core: PASS");
    return 0;
}
