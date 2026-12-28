/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "raster.h"
#include "test_memory.h"
#include <math.h>
enum {WIDTH=96,HEIGHT=80,STRIDE=104};
typedef struct {uint32_t color;size_t calls,pixels;bool pattern;} Source;
static uint32_t pattern(double x,double y)
{return ((int)floor(x/8)+(int)floor(y/8))%2?0xff00ff00u:0xff0000ffu;}
static AsterStatus sample(const void *opaque,const AsterRasterSpan *span,uint32_t *out)
{
    Source *s=(Source *)opaque;CHECK(span->count && span->count<=256);
    CHECK(isfinite(span->x) && isfinite(span->y) && isfinite(span->dx) && isfinite(span->dy) && isfinite(span->ex) && isfinite(span->ey));
    ++s->calls;s->pixels+=span->count;
    for(uint32_t i=0;i<span->count;++i)out[i]=s->pattern?pattern(span->x+i*span->dx,span->y+i*span->dy):s->color;
    return ASTER_OK;
}
static AsterColor straight(uint32_t p)
{
    unsigned a=p>>24;
    return (AsterColor){a?(((p>>16)&255)*255+a/2)/a:0,a?(((p>>8)&255)*255+a/2)/a:0,a?((p&255)*255+a/2)/a:0,a};
}
static AsterStatus make_path(AsterGraphics *g,float x,float y,float w,float h,float radius,AsterPath **out)
{
    AsterStatus status=aster_path_create(g,out);
    return status==ASTER_OK?aster_path_round_rect(*out,x,y,w,h,radius):status;
}
/* Identical vector scene through the native solid and procedural paths. The
 * overlap must receive group opacity once, after its children are composited. */
static AsterStatus scene(AsterGraphics *g,Source *source,bool raster,AsterDrawNode **last,bool region)
{
    AsterDrawNode *parent=NULL;AsterPath *clip=NULL;AsterStatus status=aster_draw_group(g,&parent);
    if(status==ASTER_OK)status=aster_draw_transform(parent,(AsterTransform){1,.125f,.25f,1,6,8});
    if(status==ASTER_OK)status=aster_draw_opacity(parent,137);
    if(status==ASTER_OK)status=make_path(g,2,2,62,49,8,&clip);
    if(status==ASTER_OK && region){
        AsterClip *one=NULL,*two=NULL,*combined=NULL;AsterPath *p=NULL;
        status=aster_clip_path(g,clip,ASTER_FILL_NONZERO,&one);
        if(status==ASTER_OK)status=make_path(g,10,0,59,57,9,&p);
        if(status==ASTER_OK)status=aster_clip_path(g,p,ASTER_FILL_NONZERO,&two);
        AsterClip *parts[]={one,two};
        if(status==ASTER_OK)status=aster_clip_combine(g,ASTER_CLIP_INTERSECTION,parts,2,&combined);
        if(status==ASTER_OK)status=aster_draw_clip_region(parent,combined);
    }else if(status==ASTER_OK)status=aster_draw_clip(parent,clip,ASTER_FILL_NONZERO);
    if(status==ASTER_OK)status=aster_draw_append(aster_graphics_root(g),parent);
    for(unsigned i=0;status==ASTER_OK && i<2;++i){
        AsterPath *path=NULL;AsterDrawNode *node=NULL;status=make_path(g,i*13,i*11,50,35,7,&path);
        AsterRasterSource src={source,sample};AsterPathStyle style={.fill={.kind=ASTER_BRUSH_SOLID,.color=straight(source->color)}};
        if(status==ASTER_OK)status=raster?aster_draw_raster(g,path,ASTER_FILL_NONZERO,&src,&node):aster_draw_path(g,path,&style,&node);
        src.sample=NULL; /* The draw owns its descriptor copy. */
        if(status==ASTER_OK)status=aster_draw_opacity(node,213);
        if(status==ASTER_OK)status=aster_draw_append(parent,node);
        if(status==ASTER_OK && last)*last=node;
    }
    return status;
}
static void compare(const uint32_t *a,const uint32_t *b)
{
    unsigned worst=0;size_t changed=0;
    for(unsigned y=0;y<HEIGHT;++y)for(unsigned x=0;x<WIDTH;++x){uint32_t p=a[y*STRIDE+x],q=b[y*STRIDE+x];
        for(unsigned shift=0;shift<32;shift+=8){unsigned d=abs((int)((p>>shift)&255)-(int)((q>>shift)&255));if(d>worst)worst=d;if(d>2)++changed;}}
    if(worst>2)fprintf(stderr,"raster/native worst=%u outside_tolerance=%zu\n",worst,changed);
    CHECK(worst<=2);
    for(unsigned y=0;y<HEIGHT;++y)for(unsigned x=WIDTH;x<STRIDE;++x)CHECK(a[y*STRIDE+x]==0x76543210u && b[y*STRIDE+x]==0x76543210u);
}
static void pixels_init(uint32_t *p)
{for(size_t i=0;i<STRIDE*HEIGHT;++i)p[i]=0x76543210u;}
static void semantics(AsterBackend backend)
{
    TestMemory memory={0};Aster *a=test_instance(&memory);size_t baseline=aster_memory_stats(a).live_bytes;
    AsterGraphics *g=NULL,*reference=NULL;OK(aster_graphics_create(a,backend,&g));OK(aster_graphics_create_offscreen(g,&reference));
    uint32_t *p=malloc(STRIDE*HEIGHT*4),*q=malloc(STRIDE*HEIGHT*4);CHECK(p && q);pixels_init(p);pixels_init(q);
    OK(aster_graphics_target(g,(AsterDrawTarget){p,WIDTH,HEIGHT,STRIDE}));OK(aster_graphics_target(reference,(AsterDrawTarget){q,WIDTH,HEIGHT,STRIDE}));
    Source source={.color=0x80800000};
    for(unsigned mask=0;mask<2;++mask){
        aster_graphics_reset(g);aster_graphics_reset(reference);
        OK(scene(g,&source,true,NULL,mask));OK(scene(reference,&source,false,NULL,mask));
        OK(aster_graphics_render(g,(AsterColor){13,27,49,255}));OK(aster_graphics_render(reference,(AsterColor){13,27,49,255}));compare(p,q);
        OK(aster_graphics_render_over(g));OK(aster_graphics_render_over(reference));compare(p,q);
    }
    /* Pixel centers, span derivatives, source updates, mutable geometry,
     * hidden/singular nodes and clipping of enormous offscreen extents. */
    aster_graphics_reset(g);aster_graphics_reset(reference);AsterPath *path=NULL;AsterDrawNode *node=NULL;
    OK(make_path(g,-10000,-10000,20000,20000,0,&path));AsterRasterSource src={&source,sample};source.pattern=true;
    OK(aster_draw_raster(g,path,ASTER_FILL_NONZERO,&src,&node));OK(aster_draw_append(aster_graphics_root(g),node));
    AsterTransform transforms[]={{1,0,0,1,3,5},{2,0,0,2,1,3},{0,1,-1,0,80,2},{1,.25f,-.125f,1,4,7}};
    for(unsigned k=0;k<4;++k){
        AsterTransform m=transforms[k];OK(aster_draw_transform(node,m));OK(aster_graphics_render(g,(AsterColor){0}));double det=m.a*m.d-m.b*m.c;
        for(unsigned y=0;y<HEIGHT;++y)for(unsigned x=0;x<WIDTH;++x){double xx=x+.5-m.e,yy=y+.5-m.f;
            CHECK(p[y*STRIDE+x]==pattern((m.d*xx-m.c*yy)/det,(-m.b*xx+m.a*yy)/det));}
    }
    source.pattern=false;size_t stable=0;
    for(unsigned i=0;i<100;++i){source.color=i%2?0xff00ff00:0xff0000ff;OK(aster_draw_raster_update(node,&src));OK(aster_graphics_render(g,(AsterColor){0}));
        for(unsigned y=0;y<HEIGHT;++y)for(unsigned x=0;x<WIDTH;++x)CHECK(p[y*STRIDE+x]==source.color);
        if(!i)stable=aster_memory_stats(a).live_bytes;else CHECK(aster_memory_stats(a).live_bytes==stable);}
    OK(aster_draw_transform(node,ASTER_TRANSFORM_IDENTITY));OK(aster_path_round_rect(path,12,8,40,24,0));
    OK(aster_graphics_render(g,(AsterColor){0}));
    for(unsigned y=0;y<HEIGHT;++y)for(unsigned x=0;x<WIDTH;++x)CHECK(p[y*STRIDE+x]==(x>=12&&x<52&&y>=8&&y<32?source.color:0));
    OK(aster_draw_transform(node,(AsterTransform){0}));size_t calls=source.calls;OK(aster_graphics_render(g,(AsterColor){0}));CHECK(calls==source.calls);
    OK(aster_draw_transform(node,ASTER_TRANSFORM_IDENTITY));OK(aster_draw_opacity(node,0));OK(aster_graphics_render(g,(AsterColor){0}));CHECK(calls==source.calls);
    CHECK(aster_path_destroy(path)==ASTER_BUSY);aster_draw_destroy(node);OK(aster_path_destroy(path));
    CHECK(aster_draw_raster_update(aster_graphics_root(g),&src)==ASTER_INVALID);
    OK(make_path(g,0,0,64,64,0,&path));AsterRasterSource invalid={0};node=(AsterDrawNode *)1;
    CHECK(aster_draw_raster(g,path,ASTER_FILL_NONZERO,&invalid,&node)==ASTER_INVALID && !node);
    AsterPathCommand ring[]={{ASTER_MOVE,{0,0}},{ASTER_LINE,{64,0}},{ASTER_LINE,{64,64}},{ASTER_LINE,{0,64}},{ASTER_CLOSE,{0}},
        {ASTER_MOVE,{16,16}},{ASTER_LINE,{48,16}},{ASTER_LINE,{48,48}},{ASTER_LINE,{16,48}},{ASTER_CLOSE,{0}}};
    OK(aster_path_set(path,ring,10));OK(aster_draw_raster(g,path,ASTER_FILL_EVENODD,&src,&node));OK(aster_draw_append(aster_graphics_root(g),node));
    OK(aster_graphics_render(g,(AsterColor){0}));CHECK(!p[32*STRIDE+32] && p[8*STRIDE+8]==source.color);
    aster_graphics_destroy(reference);aster_graphics_destroy(g);CHECK(aster_memory_stats(a).live_bytes==baseline);
    free(p);free(q);OK(aster_destroy(a));CHECK(!memory.bytes && !memory.blocks);
    printf("backend=%d raster native/vector comparison, affine sampling, 100 updates, clipping/lifecycle PASS\n",backend);
}
static void faults(AsterBackend backend)
{
    size_t reached=0;
    for(size_t fail=1;fail<2500;++fail){
        if(getenv("ASTER_TRACE_FAULTS"))fprintf(stderr,"raster fault %zu\n",fail);
        TestMemory memory={0};Aster *a=test_instance(&memory);size_t base=aster_memory_stats(a).live_bytes;AsterGraphics *g=NULL;OK(aster_graphics_create(a,backend,&g));
        uint32_t *p=malloc(STRIDE*HEIGHT*4);CHECK(p);OK(aster_graphics_target(g,(AsterDrawTarget){p,WIDTH,HEIGHT,STRIDE}));Source source={.color=0x80800000};
        memory.fail_at=memory.calls+fail;AsterStatus status=scene(g,&source,true,NULL,true);
        if(status==ASTER_OK)status=aster_graphics_render(g,(AsterColor){0});bool injected=memory.calls>=memory.fail_at;
        if(status!=(injected?ASTER_NOMEM:ASTER_OK))fprintf(stderr,"backend=%d fault=%zu status=%d injected=%d\n",backend,fail,status,injected);
        CHECK(status==(injected?ASTER_NOMEM:ASTER_OK));memory.fail_at=0;
        aster_graphics_reset(g);OK(scene(g,&source,true,NULL,true));OK(aster_graphics_render(g,(AsterColor){0}));CHECK(p[30*STRIDE+35]);
        aster_graphics_destroy(g);CHECK(aster_memory_stats(a).live_bytes==base);free(p);OK(aster_destroy(a));CHECK(!memory.bytes && !memory.blocks);
        if(!injected){reached=fail-1;break;}
    }
    CHECK(reached);printf("backend=%d raster fault_positions=%zu PASS\n",backend,reached);
}
static void bounded(AsterBackend backend)
{
    size_t retained[2][2]={{0}},peak[2][2]={{0}};
    for(unsigned raster=0;raster<2;++raster)for(unsigned pass=0;pass<2;++pass){
        unsigned width=pass?1024:256,height=256;TestMemory memory={0};Aster *a=test_instance(&memory);size_t baseline=aster_memory_stats(a).live_bytes;
        AsterGraphics *g=NULL;OK(aster_graphics_create(a,backend,&g));uint32_t *pixels=malloc(width*height*4);CHECK(pixels);
        OK(aster_graphics_target(g,(AsterDrawTarget){pixels,width,height,width}));AsterPath *path=NULL;OK(make_path(g,-10000,-10000,20000,20000,0,&path));
        Source source={.pattern=true};AsterRasterSource src={&source,sample};AsterDrawNode *node=NULL;
        AsterPathStyle style={.fill={.kind=ASTER_BRUSH_SOLID,.color={0,0,255,255}}};
        if(raster)OK(aster_draw_raster(g,path,ASTER_FILL_NONZERO,&src,&node));else OK(aster_draw_path(g,path,&style,&node));
        OK(aster_draw_append(aster_graphics_root(g),node));
        OK(aster_graphics_render(g,(AsterColor){0}));
        for(unsigned y=0;y<height;++y)for(unsigned x=0;x<width;++x)CHECK(pixels[y*width+x]==(raster?pattern(x+.5,y+.5):0xff0000ffu));
        retained[raster][pass]=aster_memory_stats(a).live_bytes-baseline;peak[raster][pass]=aster_memory_stats(a).peak_bytes-baseline;
        CHECK(source.pixels==(raster?(size_t)width*height:0));
        for(unsigned i=0;i<20;++i){OK(aster_graphics_render(g,(AsterColor){0}));CHECK(aster_memory_stats(a).live_bytes-baseline==retained[raster][pass]);}
        aster_graphics_destroy(g);CHECK(aster_memory_stats(a).live_bytes==baseline);free(pixels);OK(aster_destroy(a));CHECK(!memory.bytes && !memory.blocks);
    }
    /* Compare the same vector coverage with a native solid fill. ThorVG's
     * existing scan-converter workspace depends on target width; the generated
     * source must add bounded storage, not another area-sized bitmap. */
    for(unsigned r=0;r<2;++r)printf("backend=%d %s 256x256/1024x256 heap retained=%zu/%zu peak=%zu/%zu target_excluded\n",
        backend,r?"raster":"solid",retained[r][0],retained[r][1],peak[r][0],peak[r][1]);
    CHECK(retained[1][1]+retained[0][0]<=retained[1][0]+retained[0][1]+4096);
    CHECK(peak[1][1]+peak[0][0]<=peak[1][0]+peak[0][1]+4096);
}
int main(int argc,char **argv)
{CHECK(argc==2);AsterBackend backend=!strcmp(argv[1],"roman")?ASTER_ROMAN:!strcmp(argv[1],"thorvg")?ASTER_THORVG:ASTER_CAIRO;semantics(backend);bounded(backend);faults(backend);return 0;}
