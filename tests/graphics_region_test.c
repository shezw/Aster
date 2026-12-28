/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/graphics.h"
#include "../src/graphics/gfx_internal.h"
#include "test_memory.h"
#include <math.h>
typedef struct {AsterGraphics *g;AsterDrawNode *draw,*parent;AsterPath *left,*right;AsterClip *a,*b,*united,*intersected;} Scene;
typedef struct {TestMemory memory;bool capture;size_t count;size_t sizes[32];} Trace;
static void *trace_allocate(void *context,size_t bytes)
{
    Trace *trace=context;
    if(trace->capture && bytes>=128*1024){CHECK(trace->count<32);trace->sizes[trace->count++]=bytes;}
    return test_allocate(&trace->memory,bytes);
}
#define TRY(expr) do{AsterStatus result=(expr);if(result!=ASTER_OK)return result;}while(0)
static AsterStatus create(Aster *owner,AsterBackend backend,uint32_t *pixels,Scene *s)
{
    *s=(Scene){0};TRY(aster_graphics_create(owner,backend,&s->g));
    TRY(aster_graphics_target(s->g,(AsterDrawTarget){pixels,128,128,128}));
    AsterPath *fill;TRY(aster_path_create(s->g,&fill));TRY(aster_path_round_rect(fill,0,0,64,64,0));
    AsterPathStyle style={.fill={.kind=ASTER_BRUSH_SOLID,.color={255,0,0,255}}};
    TRY(aster_draw_path(s->g,fill,&style,&s->draw));TRY(aster_draw_group(s->g,&s->parent));
    TRY(aster_draw_append(aster_graphics_root(s->g),s->parent));TRY(aster_draw_append(s->parent,s->draw));
    TRY(aster_path_create(s->g,&s->left));TRY(aster_path_round_rect(s->left,8,8,24,24,0));
    TRY(aster_path_create(s->g,&s->right));
    /* Opposite orientation: concatenating both paths would cancel overlap. */
    AsterPathCommand commands[]={{ASTER_MOVE,{24,16}},{ASTER_LINE,{24,40}},{ASTER_LINE,{48,40}},{ASTER_LINE,{48,16}},{ASTER_CLOSE,{0}}};
    TRY(aster_path_set(s->right,commands,sizeof(commands)/sizeof(*commands)));
    TRY(aster_clip_path(s->g,s->left,ASTER_FILL_NONZERO,&s->a));TRY(aster_clip_path(s->g,s->right,ASTER_FILL_EVENODD,&s->b));
    AsterClip *parts[]={s->a,s->b};TRY(aster_clip_combine(s->g,ASTER_CLIP_UNION,parts,2,&s->united));
    TRY(aster_clip_combine(s->g,ASTER_CLIP_INTERSECTION,parts,2,&s->intersected));
    TRY(aster_draw_clip_region(s->draw,s->united));return ASTER_OK;
}
static void frame(Scene *s,uint32_t *pixels,bool intersection,int tx,int ty,bool shifted,unsigned green)
{
    OK(aster_graphics_render(s->g,(AsterColor){255,255,255,255}));
    for(int y=0;y<128;++y)for(int x=0;x<128;++x){int px=x-tx,py=y-ty;
        bool a=px>=8 && px<32 && py>=8 && py<32,b=px>=(shifted?40:24) && px<(shifted?56:48) && py>=16 && py<40;
        bool inside=intersection?(a && b):(a || b);uint32_t wanted=inside?0xffff0000u|(green<<8)|green:0xffffffffu;
        uint32_t actual=pixels[y*128+x];
        if(actual!=wanted){int lx=128,ly=128,hx=0,hy=0;for(int yy=0;yy<128;++yy)for(int xx=0;xx<128;++xx)if(pixels[yy*128+xx]!=0xffffffff){if(xx<lx)lx=xx;if(xx>hx)hx=xx;if(yy<ly)ly=yy;if(yy>hy)hy=yy;}
            fprintf(stderr,"pixel %d,%d got %08x expected %08x; intersection=%d translate=%d,%d shifted=%d ink=%d,%d..%d,%d\n",x,y,actual,wanted,intersection,tx,ty,shifted,lx,ly,hx,hy);CHECK(actual==wanted);}
    }
}
static void geometric_queries(Scene *s)
{
    AsterClip *rotated=NULL,*singular=NULL,*empty=NULL;
    OK(aster_clip_transform(s->united,(AsterTransform){0,2,-.5f,0,50,7},&rotated));
    OK(aster_clip_transform(s->united,(AsterTransform){1,0,0,0,0,0},&singular));
    OK(aster_clip_combine(s->g,ASTER_CLIP_INTERSECTION,NULL,0,&empty));
    size_t before=aster_memory_stats(s->g->owner).live_bytes;
    for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x){
        double px=x+.5,py=y+.5;bool a=px>8 && px<32 && py>8 && py<32,b=px>24 && px<48 && py>16 && py<40,hit=false;
        OK(aster_clip_contains(s->united,px,py,.01,&hit));CHECK(hit==(a || b));
        OK(aster_clip_contains(s->intersected,px,py,.01,&hit));CHECK(hit==(a && b));
        OK(aster_clip_contains(rotated,50-.5*py,7+2*px,.01,&hit));CHECK(hit==(a || b));
        OK(aster_clip_contains(singular,px,0,.01,&hit));CHECK(!hit);
        OK(aster_clip_contains(empty,px,py,.01,&hit));CHECK(!hit);
    }
    CHECK(aster_memory_stats(s->g->owner).live_bytes==before);
    bool hit=true;CHECK(aster_clip_contains(s->a,NAN,0,.01,&hit)==ASTER_INVALID && !hit);
    /* The work limit is shared by all members, not reset for each path. */
    AsterPathCommand *commands=calloc(65535,sizeof(*commands));CHECK(commands);
    AsterPath *large;OK(aster_path_create(s->g,&large));OK(aster_path_set(large,commands,65535));free(commands);
    AsterClip *leaf,*tree;OK(aster_clip_path(s->g,large,ASTER_FILL_NONZERO,&leaf));
    AsterClip *parts[32];for(unsigned i=0;i<32;++i)parts[i]=leaf;
    OK(aster_clip_combine(s->g,ASTER_CLIP_UNION,parts,32,&tree));
    CHECK(aster_clip_contains(tree,100,100,.01,&hit)==ASTER_LIMIT && !hit);
    OK(aster_clip_destroy(tree));OK(aster_clip_destroy(leaf));OK(aster_path_destroy(large));
    OK(aster_clip_destroy(empty));OK(aster_clip_destroy(singular));OK(aster_clip_destroy(rotated));
    puts("PASS clip geometric queries: union/intersection/affine/singular/empty/shared work bound");
}
static void behavior(Aster *a,AsterBackend backend,uint32_t *pixels)
{
    size_t base=aster_memory_stats(a).live_bytes;Scene s;OK(create(a,backend,pixels,&s));
    geometric_queries(&s);
    frame(&s,pixels,false,0,0,false,0);CHECK(aster_clip_destroy(s.united)==ASTER_BUSY);CHECK(aster_clip_destroy(s.a)==ASTER_BUSY);CHECK(aster_path_destroy(s.left)==ASTER_BUSY);
    OK(aster_draw_clip_region(s.draw,s.intersected));frame(&s,pixels,true,0,0,false,0);
    AsterClip *transformed;OK(aster_clip_transform(s.united,(AsterTransform){1,0,0,1,4,2},&transformed));
    OK(aster_draw_clip_region(s.draw,transformed));OK(aster_draw_transform(s.draw,(AsterTransform){1,0,0,1,5,7}));
    OK(aster_draw_transform(s.parent,(AsterTransform){1,0,0,1,16,8}));frame(&s,pixels,false,25,17,false,0);
    OK(aster_path_round_rect(s.right,40,16,16,24,0));frame(&s,pixels,false,25,17,true,0);
    OK(aster_draw_opacity(s.parent,128));frame(&s,pixels,false,25,17,true,127);
    OK(aster_draw_opacity(s.parent,255));
    AsterClip *empty;OK(aster_clip_combine(s.g,ASTER_CLIP_UNION,NULL,0,&empty));OK(aster_draw_clip_region(s.draw,empty));
    OK(aster_graphics_render(s.g,(AsterColor){255,255,255,255}));for(unsigned i=0;i<128*128;++i)CHECK(pixels[i]==0xffffffff);
    /* Switching between composite, direct and absent clips must remove the
     * previous vendor mask as well as releasing the Aster ownership link. */
    OK(aster_draw_clip(s.draw,s.left,ASTER_FILL_NONZERO));CHECK(aster_clip_destroy(empty)==ASTER_OK);
    OK(aster_graphics_render(s.g,(AsterColor){255,255,255,255}));CHECK(pixels[(15+12)*128+21+12]==0xffff0000);
    OK(aster_draw_clip(s.draw,NULL,ASTER_FILL_NONZERO));OK(aster_graphics_render(s.g,(AsterColor){255,255,255,255}));CHECK(pixels[16*128+22]==0xffff0000);
    AsterClip *deep=s.a,*next=NULL;
    for(unsigned i=1;i<64;++i){OK(aster_clip_transform(deep,ASTER_TRANSFORM_IDENTITY,&next));deep=next;}
    CHECK(aster_clip_transform(deep,ASTER_TRANSFORM_IDENTITY,&next)==ASTER_LIMIT && !next);
    deep=s.a;for(unsigned i=0;i<15;++i){AsterClip *parts[]={deep,deep};OK(aster_clip_combine(s.g,ASTER_CLIP_UNION,parts,2,&next));deep=next;}
    AsterClip *parts[]={deep,deep};CHECK(aster_clip_combine(s.g,ASTER_CLIP_UNION,parts,2,&next)==ASTER_LIMIT && !next);
    aster_graphics_destroy(s.g);CHECK(aster_memory_stats(a).live_bytes==base);
}
static void failures(Aster *a,TestMemory *memory,AsterBackend backend,uint32_t *pixels,bool construction)
{
    size_t base=aster_memory_stats(a).live_bytes,positions=0;uint32_t *expected=malloc(128*128*4);CHECK(expected);
    for(size_t offset=0;offset<=positions;++offset){Scene s={0};if(!construction)OK(create(a,backend,pixels,&s));
        size_t start=memory->calls;memory->fail_at=offset?start+offset:0;
        AsterStatus status=construction?create(a,backend,pixels,&s):aster_graphics_render(s.g,(AsterColor){255,255,255,255});memory->fail_at=0;
        if(!offset)positions=memory->calls-start;CHECK(status==ASTER_OK || status==ASTER_NOMEM);
        if(construction && status!=ASTER_OK){aster_graphics_destroy(s.g);CHECK(aster_memory_stats(a).live_bytes==base);OK(create(a,backend,pixels,&s));}
        frame(&s,pixels,false,0,0,false,0);
        if(!offset)memcpy(expected,pixels,128*128*4);else CHECK(!memcmp(expected,pixels,128*128*4));
        aster_graphics_destroy(s.g);CHECK(aster_memory_stats(a).live_bytes==base);
    }
    free(expected);printf("PASS region %s allocation retries=%zu\n",construction?"construction":"render",positions);
}
static void memory_probe(AsterBackend backend,bool group)
{
    Trace trace={0};AsterConfig config;aster_config_init(&config);config.platform=aster_posix_platform();
    config.platform.context=&trace;config.platform.allocate=trace_allocate;config.platform.deallocate=test_free;
    Aster *owner;OK(aster_create(&config,&owner));size_t base=aster_memory_stats(owner).live_bytes;
    uint32_t *pixels=malloc(800*480*4);CHECK(pixels);Scene scene;OK(create(owner,backend,pixels,&scene));
    if(group){OK(aster_draw_clip_region(scene.draw,NULL));OK(aster_draw_clip_region(scene.parent,scene.united));}
    OK(aster_graphics_target(scene.g,(AsterDrawTarget){pixels,800,480,800}));
    /* Small masks near the lower-right corner expose both full-display
     * allocation and accidental origin-dependent surface sizing. */
    OK(aster_draw_transform(scene.parent,(AsterTransform){1,0,0,1,700,400}));
    trace.capture=true;OK(aster_graphics_render(scene.g,(AsterColor){255,255,255,255}));trace.capture=false;
    CHECK(pixels[420*800+720]==0xffff0000);CHECK(pixels[450*800+750]==0xffffffff);
    AsterMemoryStats stats=aster_memory_stats(owner);
    printf("{\"group\":%s,\"target\":[800,480],\"clip_bounds\":[708,408,40,32],\"live\":%zu,\"peak\":%zu,\"large_allocations\":[",group?"true":"false",stats.live_bytes,stats.peak_bytes);
    for(size_t i=0;i<trace.count;++i)printf("%s%zu",i?",":"",trace.sizes[i]);puts("]}");
    aster_graphics_destroy(scene.g);CHECK(aster_memory_stats(owner).live_bytes==base);
    free(pixels);OK(aster_destroy(owner));CHECK(!trace.memory.bytes && !trace.memory.blocks);
}
int main(int argc,char **argv)
{
    CHECK(argc==2 || (argc==3 && !strcmp(argv[2],"--memory")));
    AsterBackend backend=!strcmp(argv[1],"roman")?ASTER_ROMAN:!strcmp(argv[1],"thorvg")?ASTER_THORVG:ASTER_CAIRO;
    if(argc==3){memory_probe(backend,false);memory_probe(backend,true);return 0;}
    TestMemory memory={0};Aster *a=test_instance(&memory);uint32_t *pixels=malloc(128*128*4);CHECK(pixels);
    behavior(a,backend,pixels);failures(a,&memory,backend,pixels,true);failures(a,&memory,backend,pixels,false);
    free(pixels);OK(aster_destroy(a));CHECK(!memory.bytes && !memory.blocks);puts("PASS clipping regions");return 0;
}
