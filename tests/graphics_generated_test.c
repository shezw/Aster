/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "raster.h"
#include "vector_texture.h"
#include "test_memory.h"
#include <math.h>
enum {W=64,H=48,TILE=16};
typedef struct {
    AsterGraphics *scene,*source;
    uint32_t pixels[TILE*TILE];
    const uint32_t *sample_pixels;
    bool ready,ignore_error;
    AsterStatus injected;
    size_t calls;
} Generated;
static AsterStatus sample(const void *opaque,const AsterRasterSpan *span,uint32_t *pixels)
{
    Generated *g=(Generated *)opaque;++g->calls;
    if(g->injected!=ASTER_OK)return g->injected;
    if(!g->ready){AsterStatus status=aster_graphics_render(g->source,(AsterColor){0});
        if(status!=ASTER_OK && !g->ignore_error)return status;g->ready=true;}
    for(uint32_t i=0;i<span->count;++i){int x=(int)floor(span->x+i*span->dx),y=(int)floor(span->y+i*span->dy);
        const uint32_t *texture=g->sample_pixels?g->sample_pixels:g->pixels;
        pixels[i]=texture[(unsigned)y%TILE*TILE+(unsigned)x%TILE];}
    return ASTER_OK;
}
static AsterStatus rectangle(AsterGraphics *g,AsterDrawNode *parent,float x,float y,float w,float h,AsterColor color)
{
    AsterPath *p=NULL;AsterDrawNode *draw=NULL;AsterStatus status=aster_path_create(g,&p);
    if(status==ASTER_OK)status=aster_path_round_rect(p,x,y,w,h,0);
    AsterPathStyle style={.fill={.kind=ASTER_BRUSH_SOLID,.color=color}};
    if(status==ASTER_OK)status=aster_draw_path(g,p,&style,&draw);
    return status==ASTER_OK?aster_draw_append(parent,draw):status;
}
static void attach(Generated *g)
{
    AsterPath *path=NULL;AsterDrawNode *draw=NULL;OK(aster_path_create(g->scene,&path));
    OK(aster_path_round_rect(path,0,0,W,H,0));AsterRasterSource source={g,sample};
    OK(aster_draw_raster(g->scene,path,ASTER_FILL_NONZERO,&source,&draw));OK(aster_draw_append(aster_graphics_root(g->scene),draw));
}
static void setup(Aster *a,AsterBackend backend,Generated *g,uint32_t *pixels)
{
    OK(aster_graphics_create(a,backend,&g->scene));OK(aster_graphics_create_offscreen(g->scene,&g->source));
    OK(aster_graphics_target(g->scene,(AsterDrawTarget){pixels,W,H,W}));
    OK(aster_graphics_target(g->source,(AsterDrawTarget){g->pixels,TILE,TILE,TILE}));
    AsterDrawNode *group=NULL;OK(aster_draw_group(g->source,&group));OK(aster_draw_opacity(group,128));
    OK(aster_draw_append(aster_graphics_root(g->source),group));
    OK(rectangle(g->source,group,0,0,TILE,TILE,(AsterColor){255,0,0,255}));
    OK(rectangle(g->source,group,8,0,8,TILE,(AsterColor){0,255,0,255}));attach(g);
}
static void verify(const uint32_t *pixels)
{
    for(unsigned y=0;y<H;++y)for(unsigned x=0;x<W;++x){uint32_t expected=x%16<8?0xff80007f:0xff00807f;
        for(unsigned shift=0;shift<32;shift+=8)CHECK(abs((int)((pixels[y*W+x]>>shift)&255)-(int)((expected>>shift)&255))<=1);}
}
static void recover(Generated *g,uint32_t *pixels)
{g->ready=false;g->ignore_error=false;g->injected=ASTER_OK;OK(aster_graphics_render(g->scene,(AsterColor){0,0,255,255}));verify(pixels);}
static void faults(AsterBackend backend)
{
    size_t positions=0;
    for(size_t failure=0;failure<=positions;++failure){TestMemory m={0};Aster *a=test_instance(&m);size_t base=m.bytes;
        Generated *g=aster_allocate(a,sizeof(*g));CHECK(g);*g=(Generated){0};uint32_t pixels[W*H];setup(a,backend,g,pixels);
        size_t calls=m.calls;if(failure)m.fail_at=calls+failure;
        AsterStatus status=aster_graphics_render(g->scene,(AsterColor){0,0,255,255});bool injected=failure && m.calls>=m.fail_at;m.fail_at=0;
        if(status!=(injected?ASTER_NOMEM:ASTER_OK))fprintf(stderr,"generated backend=%d failure=%zu status=%d injected=%d\n",backend,failure,status,injected);
        CHECK(status==(injected?ASTER_NOMEM:ASTER_OK));
        if(!failure){
            /* Roman reserves one span and the nested group tile (box rasters
             * skip path storage). Inject a failure at every actual allocation. */
            positions=m.calls-calls;
            CHECK(positions>=(backend==ASTER_ROMAN?2u:21u) && positions<2500);
            verify(pixels);
        }
        recover(g,pixels);
        aster_graphics_destroy(g->scene);aster_graphics_destroy(g->source);aster_free(a,g);CHECK(m.bytes==base);
        OK(aster_destroy(a));CHECK(!m.bytes && !m.blocks);
    }
    printf("generated backend=%d first-render OOM positions=%zu; nested recovery PASS\n",backend,positions);
}
static void semantics(AsterBackend backend)
{
    TestMemory m={0};Aster *a=test_instance(&m);Generated *g=aster_allocate(a,sizeof(*g));CHECK(g);*g=(Generated){0};
    uint32_t pixels[W*H];setup(a,backend,g,pixels);recover(g,pixels);size_t stable=m.bytes;
    for(unsigned i=0;i<100;++i){recover(g,pixels);CHECK(m.bytes==stable);}
    AsterStatus errors[]={ASTER_IO,ASTER_LIMIT,ASTER_NOMEM};
    for(unsigned i=0;i<3;++i){g->injected=errors[i];CHECK(aster_graphics_render(g->scene,(AsterColor){0})==errors[i]);recover(g,pixels);}
    AsterGraphics *source=g->source;g->source=g->scene;g->ready=false;
    CHECK(aster_graphics_render(g->scene,(AsterColor){0})==ASTER_BUSY);g->source=source;recover(g,pixels);
    /* A sampler that accidentally ignores a nested error cannot report a
     * successful outer frame: the domain keeps the first failure latched. */
    Generated child={.injected=ASTER_IO,.scene=source};aster_graphics_reset(source);attach(&child);
    g->ready=false;g->ignore_error=true;CHECK(aster_graphics_render(g->scene,(AsterColor){0})==ASTER_IO);
    aster_graphics_destroy(g->scene);aster_graphics_destroy(source);aster_free(a,g);OK(aster_destroy(a));CHECK(!m.bytes&&!m.blocks);
}
static void depth(AsterBackend backend)
{
    TestMemory m={0};Aster *a=test_instance(&m);Generated *g=aster_allocate(a,5*sizeof(*g));CHECK(g);memset(g,0,5*sizeof(*g));
    OK(aster_graphics_create(a,backend,&g[0].scene));
    for(unsigned i=1;i<5;++i)OK(aster_graphics_create_offscreen(g[0].scene,&g[i].scene));
    for(unsigned i=0;i<5;++i){OK(aster_graphics_target(g[i].scene,(AsterDrawTarget){g[i].pixels,TILE,TILE,TILE}));
        if(i<4){g[i].source=g[i+1].scene;g[i].sample_pixels=g[i+1].pixels;attach(g+i);}else OK(rectangle(g[i].scene,aster_graphics_root(g[i].scene),0,0,TILE,TILE,(AsterColor){255,0,0,255}));}
    CHECK(aster_graphics_render(g[0].scene,(AsterColor){0})==ASTER_LIMIT);
    /* The accepted four-scene chain still works after the depth rejection. */
    for(unsigned i=0;i<5;++i)g[i].ready=false;
    OK(aster_graphics_render(g[1].scene,(AsterColor){0}));
    for(unsigned i=0;i<TILE*TILE;++i)CHECK(g[1].pixels[i]==0xffff0000);
    for(unsigned i=0;i<5;++i)aster_graphics_destroy(g[i].scene);
    aster_free(a,g);OK(aster_destroy(a));CHECK(!m.bytes&&!m.blocks);
}
typedef struct {AsterVectorTexture *texture;uint32_t x,y;} Tiled;
static AsterStatus tile_sample(const void *opaque,const AsterRasterSpan *span,uint32_t *pixels)
{
    Tiled *t=(Tiled *)opaque;AsterStatus status=aster_vector_texture_prepare(t->texture,span);uint32_t color=0;
    if(status==ASTER_OK)status=aster_vector_texture_texel(t->texture,t->x,t->y,&color);
    if(status==ASTER_OK)for(uint32_t i=0;i<span->count;++i)pixels[i]=color;return status;
}
static AsterStatus tile_frames(AsterGraphics *g,Tiled *t,uint32_t *pixel)
{
    for(unsigned i=0;i<8;++i){t->x=i%2?400:100;t->y=16*i+1;
        AsterStatus status=aster_graphics_render(g,(AsterColor){0});if(status!=ASTER_OK)return status;
        CHECK(*pixel==(t->x<256?0xff0000ff:0xffff0000));}
    return ASTER_OK;
}
static void tile_faults(AsterBackend backend)
{
    size_t positions=0;
    for(size_t failure=0;failure<=positions;++failure){TestMemory m={0};Aster *a=test_instance(&m);AsterGraphics *g=NULL;
        OK(aster_graphics_create(a,backend,&g));Tiled t={0};OK(aster_vector_texture_create(g,512,512,&t.texture));
        AsterGraphics *source=aster_vector_texture_scene(t.texture);
        OK(rectangle(source,aster_graphics_root(source),0,0,512,512,(AsterColor){0,0,255,255}));
        OK(rectangle(source,aster_graphics_root(source),256,0,256,512,(AsterColor){255,0,0,255}));
        uint32_t pixel=0;OK(aster_graphics_target(g,(AsterDrawTarget){&pixel,1,1,1}));
        AsterPath *path=NULL;AsterDrawNode *draw=NULL;OK(aster_path_create(g,&path));OK(aster_path_round_rect(path,0,0,1,1,0));
        AsterRasterSource raster={&t,tile_sample};OK(aster_draw_raster(g,path,ASTER_FILL_NONZERO,&raster,&draw));OK(aster_draw_append(aster_graphics_root(g),draw));
        OK(tile_frames(g,&t,&pixel));size_t calls=m.calls;if(failure)m.fail_at=calls+failure;
        AsterStatus status=tile_frames(g,&t,&pixel);bool injected=failure && m.calls>=m.fail_at;m.fail_at=0;
        CHECK(status==(injected?ASTER_NOMEM:ASTER_OK));
        if(!failure){positions=m.calls-calls;CHECK((backend==ASTER_ROMAN || positions) && positions<2500);}
        OK(tile_frames(g,&t,&pixel));aster_graphics_destroy(g);aster_vector_texture_destroy(t.texture);
        OK(aster_destroy(a));CHECK(!m.bytes&&!m.blocks);
    }
    printf("generated backend=%d bounded tile eviction OOM positions=%zu PASS\n",backend,positions);
}
static void tile_resize(AsterBackend backend)
{
    TestMemory m={0};Aster *a=test_instance(&m);AsterGraphics *parent=NULL;OK(aster_graphics_create(a,backend,&parent));
    AsterVectorTexture *texture=NULL;OK(aster_vector_texture_create(parent,32,16,&texture));AsterGraphics *source=aster_vector_texture_scene(texture);
    OK(rectangle(source,aster_graphics_root(source),0,0,32,16,(AsterColor){0,0,255,255}));
    OK(rectangle(source,aster_graphics_root(source),16,0,16,16,(AsterColor){255,0,0,255}));
    AsterRasterSpan span={.dx=1,.ey=1,.count=1};OK(aster_vector_texture_prepare(texture,&span));uint32_t color;
    OK(aster_vector_texture_texel(texture,8,8,&color));CHECK(color==0xff0000ff);
    span.dx=span.ey=.25;m.fail_at=m.calls+1;CHECK(aster_vector_texture_prepare(texture,&span)==ASTER_NOMEM);m.fail_at=0;
    CHECK(aster_vector_texture_size(texture).width==32);OK(aster_vector_texture_texel(texture,8,8,&color));CHECK(color==0xff0000ff);
    /* A larger cache replaces a buffer still referenced by an inactive vendor
     * target. Rendering must retarget before touching that old buffer. */
    const double scales[]={4,.5,64,2,1};
    for(unsigned i=0;i<5;++i)for(unsigned rotated=0;rotated<2;++rotated){double d=1/scales[i];
        span=rotated?(AsterRasterSpan){.dy=d,.ex=-d,.count=1}:(AsterRasterSpan){.dx=d,.ey=d,.count=1};
        OK(aster_vector_texture_prepare(texture,&span));AsterImageSize size=aster_vector_texture_size(texture);
        OK(aster_vector_texture_texel(texture,size.width/4,size.height/2,&color));CHECK(color==0xff0000ff);
        OK(aster_vector_texture_texel(texture,size.width*3/4,size.height/2,&color));CHECK(color==0xffff0000);
    }
    span=(AsterRasterSpan){.ex=-4,.dy=.25,.count=1};
    OK(aster_vector_texture_prepare(texture,&span));
    AsterImageSize stretched=aster_vector_texture_size(texture);
    CHECK(stretched.width==8 && stretched.height==64);
    OK(aster_vector_texture_texel(texture,1,32,&color));CHECK(color==0xff0000ff);
    OK(aster_vector_texture_texel(texture,6,32,&color));CHECK(color==0xffff0000);
    aster_vector_texture_destroy(texture);aster_graphics_destroy(parent);OK(aster_destroy(a));CHECK(!m.bytes&&!m.blocks);
    printf("generated backend=%d cache resize/rotation/failure ownership PASS\n",backend);
}
int main(int argc,char **argv)
{CHECK(argc==2);AsterBackend b=!strcmp(argv[1],"roman")?ASTER_ROMAN:!strcmp(argv[1],"thorvg")?ASTER_THORVG:ASTER_CAIRO;semantics(b);depth(b);faults(b);tile_faults(b);tile_resize(b);return 0;}
