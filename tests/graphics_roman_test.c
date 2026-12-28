/* Aster | Roman software backend regression tests */
#include "gfx_internal.h"
#include "../src/canvas/renderer.h"
#include "../src/canvas/paint.h"
#include <stdio.h>
#include <string.h>
#include "test_memory.h"

enum { W=148,H=40,S=151 };
static const uint32_t sentinel=0xdeadbeef;
static const AsterColor blue={0,0,255,255};
static const AsterPathStyle red={.fill={.kind=ASTER_BRUSH_SOLID,.color={255,0,0,128}}};

static AsterDrawNode *box(AsterGraphics *g,AsterDrawNode *parent,AsterPath *p)
{
    AsterDrawNode *child;
    OK(aster_draw_path(g,p,&red,&child));
    OK(aster_draw_append(parent,child));
    return child;
}

static void render_tiles(AsterGraphics *g)
{
    uint32_t a[H*S],b[H*S];
    for(int i=0;i<H*S;i++)a[i]=b[i]=sentinel;
    AsterDrawNode *group;
    AsterPath *path,*clip;
    OK(aster_path_create(g,&path));
    OK(aster_path_round_rect(path,0,0,146,38,0));
    OK(aster_path_create(g,&clip));
    OK(aster_path_round_rect(clip,2,1,140,36,10));
    OK(aster_draw_group(g,&group));
    OK(aster_draw_append(aster_graphics_root(g),group));
    OK(aster_draw_clip(group,clip,ASTER_FILL_NONZERO));
    OK(aster_draw_transform(group,(AsterTransform){1,0,0,1,1,1}));
    box(g,group,path);
    AsterDrawNode *photo;
    AsterImage *image;
    const uint32_t src[]={0xff000000u,0xff00ff00u,0xff0000ffu,0xffffffffu};
    OK(aster_image_create(g,2,2,&image));
    OK(aster_image_update(image,src,2));
    OK(aster_draw_image(g,image,&photo));
    OK(aster_draw_append(group,photo));
    OK(aster_draw_transform(photo,(AsterTransform){40,0,0,12,60.5f,10.25f}));
    OK(aster_graphics_target(g,(AsterDrawTarget){a,W,H,S}));
    OK(aster_graphics_render(g,blue));
    CHECK(a[2*S+3]==0xff0000ff && a[20*S+20]==0xff80007f && a[20*S+100]!=a[20*S+20]);
    OK(aster_graphics_target(g,(AsterDrawTarget){b,W,H,S}));
    for(unsigned y=0;y<H;y+=7)for(unsigned x=0;x<W;x+=23){
        AsterPixelRect tile={x,y,W-x<23?W-x:23,H-y<7?H-y:7};
        OK(aster_graphics_render_region(g,blue,tile));
        if(!x && !y)CHECK(b[23]==sentinel && b[7*S]==sentinel);
    }
    CHECK(!memcmp(a,b,sizeof(a)));
    for(int y=0;y<H;y++)for(int x=W;x<S;x++)CHECK(a[y*S+x]==sentinel);
    OK(aster_graphics_render_over(g));
    CHECK(b[20*S+20]==0xffc0003fu);
    OK(aster_draw_transform(photo,(AsterTransform){0,8,-8,0,40,8}));
    OK(aster_graphics_render(g,blue));
    CHECK(b[12*S+36]!=b[12*S+44]);
    const AsterPathCommand crossing[]={{ASTER_MOVE,{0,0}},{ASTER_LINE,{15,15}},
        {ASTER_LINE,{0,15}},{ASTER_LINE,{15,0}},{ASTER_CLOSE,{0}}};
    OK(aster_path_set(path,crossing,5));
    OK(aster_graphics_render(g,blue));
    CHECK(b[13*S+8]==0xff80007fu);
    AsterClip *region;
    OK(aster_clip_path(g,clip,ASTER_FILL_NONZERO,&region));
    OK(aster_draw_clip_region(photo,region));
    OK(aster_graphics_render(g,blue));
    /* Reject mixed nested set operations before touching the destination. */
    memcpy(a,b,sizeof(b));
    AsterClip *pair,*mixed;
    OK(aster_clip_combine(g,ASTER_CLIP_UNION,(AsterClip *[]){region,region},2,&pair));
    OK(aster_clip_combine(g,ASTER_CLIP_INTERSECTION,(AsterClip *[]){pair,region},2,&mixed));
    OK(aster_draw_clip_region(photo,mixed));
    CHECK(aster_graphics_render(g,blue)==ASTER_UNSUPPORTED);
    CHECK(!memcmp(a,b,sizeof(a)));
    aster_graphics_reset(g);
}

static void regions(AsterGraphics *g)
{
    uint32_t pixels[24*12]={0};
    AsterPath *path,*clip;
    OK(aster_path_create(g,&path));
    OK(aster_path_round_rect(path,0,0,24,12,0));
    OK(aster_path_create(g,&clip));
    OK(aster_path_round_rect(clip,1,1,12,10,0));
    AsterDrawNode *n=box(g,aster_graphics_root(g),path);
    AsterClip *a,*b,*either,*both;
    OK(aster_clip_path(g,clip,ASTER_FILL_EVENODD,&a));
    OK(aster_clip_transform(a,(AsterTransform){-1,0,0,1,22,0},&b));
    OK(aster_clip_combine(g,ASTER_CLIP_UNION,(AsterClip *[]){a,b},2,&either));
    OK(aster_clip_combine(g,ASTER_CLIP_INTERSECTION,(AsterClip *[]){a,b},2,&both));
    OK(aster_graphics_target(g,(AsterDrawTarget){pixels,24,12,24}));
    OK(aster_draw_clip_region(n,either));
    OK(aster_graphics_render(g,blue));
    CHECK(pixels[50]==0xff80007fu && pixels[58]==pixels[50] && pixels[66]==pixels[50]);
    OK(aster_draw_clip_region(n,both));
    OK(aster_graphics_render(g,blue));
    CHECK(pixels[50]==0xff0000ffu && pixels[58]==0xff80007fu && pixels[66]==pixels[50]);
    aster_graphics_reset(g);
}

static void checkmark(AsterGraphics *g)
{
    const AsterPathCommand points[]={{ASTER_MOVE,{1.5f,5.5f}},{ASTER_LINE,{4.5f,8.5f}},
                                    {ASTER_LINE,{10.5f,2.5f}}};
    AsterPath *p;
    AsterDrawNode *n;
    uint32_t pixels[12*10]={0};
    OK(aster_graphics_target(g,(AsterDrawTarget){pixels,12,10,12}));
    OK(aster_path_create(g,&p));
    OK(aster_path_set(p,points,3));
    AsterPathStyle style={.stroke=red.fill,.stroke_width=2,.cap=ASTER_CAP_ROUND,.join=ASTER_JOIN_ROUND};
    OK(aster_draw_path(g,p,&style,&n));
    OK(aster_draw_append(aster_graphics_root(g),n));
    OK(aster_graphics_render(g,blue));
    CHECK(pixels[8*12+4]==0xff80007f && pixels[2*12+10]==0xff80007f && pixels[0]==0xff0000ff);
    aster_graphics_reset(g);
}

static void deep_tree(AsterGraphics *g,TestMemory *mem)
{
    AsterDrawNode *parent=aster_graphics_root(g);
    for(int i=0;i<100;i++){
        AsterDrawNode *group;
        OK(aster_draw_group(g,&group));
        OK(aster_draw_append(parent,group));
        parent=group;
    }
    AsterPath *p;
    OK(aster_path_create(g,&p));
    OK(aster_path_round_rect(p,1,1,4,4,0));
    box(g,parent,p);
    uint32_t target[36]={0};
    OK(aster_graphics_target(g,(AsterDrawTarget){target,6,6,6}));
    size_t live=mem->bytes;
    mem->fail_at=mem->calls+1;
    CHECK(aster_graphics_render(g,blue)==ASTER_NOMEM);
    CHECK(!target[0] && !target[14] && mem->bytes==live);
    mem->fail_at=0;
    OK(aster_graphics_render(g,blue));
    CHECK(target[0]==0xff0000ff && target[14]==0xff80007f && mem->bytes==live);
    aster_graphics_reset(g);
}

static void groups(AsterGraphics *g,TestMemory *mem)
{
    enum { TW=279,TH=135,TS=287 };
    static uint32_t a[TS*TH],b[TS*TH];
    for(int i=0;i<TS*TH;i++)a[i]=b[i]=sentinel;
    AsterDrawNode *outer,*inner;
    AsterPath *path,*clip;
    OK(aster_path_create(g,&path));
    OK(aster_path_round_rect(path,3,2,267,130,0));
    const AsterPathCommand mask[]={
        {ASTER_MOVE,{1,1}},{ASTER_LINE,{277,1}},{ASTER_LINE,{277,134}},{ASTER_LINE,{1,134}},{ASTER_CLOSE,{0}},
        {ASTER_MOVE,{25,25}},{ASTER_LINE,{60,25}},{ASTER_LINE,{60,60}},{ASTER_LINE,{25,60}},{ASTER_CLOSE,{0}}};
    OK(aster_path_create(g,&clip));
    OK(aster_path_set(clip,mask,10));
    OK(aster_draw_group(g,&outer));
    OK(aster_draw_append(aster_graphics_root(g),outer));
    OK(aster_draw_opacity(outer,128));
    OK(aster_draw_group(g,&inner));
    OK(aster_draw_append(outer,inner));
    OK(aster_draw_clip(inner,clip,ASTER_FILL_EVENODD));
    OK(aster_draw_opacity(inner,128));
    box(g,inner,path);
    box(g,inner,path);
    AsterDrawNode *leaf=box(g,outer,path);
    OK(aster_draw_transform(leaf,(AsterTransform){0,1,-1,0,272,0}));
    OK(aster_graphics_target(g,(AsterDrawTarget){a,TW,TH,TS}));
    size_t live=mem->bytes,calls=mem->calls;
    OK(aster_graphics_render(g,blue));
    size_t allocs=mem->calls-calls;
    CHECK(allocs>0 && mem->bytes==live);
    /* Two overlapping 50% fills give 75%, then two 50% group blends. */
    CHECK(a[20*TS+12]==0xff3000cfu && a[40*TS+40]==0xff0000ffu);
    CHECK(a[20*TS+190]==0xff5800a7u);
    OK(aster_graphics_target(g,(AsterDrawTarget){b,TW,TH,TS}));
    for(size_t i=1;i<=allocs;i++){
        mem->fail_at=mem->calls+i;
        CHECK(aster_graphics_render(g,blue)==ASTER_NOMEM);
        CHECK(mem->bytes==live);
        for(int k=0;k<TS*TH;k++)CHECK(b[k]==sentinel);
    }
    mem->fail_at=0;
    for(unsigned y=0;y<TH;y+=45)for(unsigned x=0;x<TW;x+=93)
        OK(aster_graphics_render_region(g,blue,(AsterPixelRect){x,y,93,45}));
    CHECK(!memcmp(a,b,sizeof(a)));
    aster_graphics_reset(g);
}

static void effects(AsterGraphics *g,TestMemory *mem)
{
    uint32_t a[S*H],b[S*H];
    AsterPath *path;
    OK(aster_path_create(g,&path));
    OK(aster_path_round_rect(path,1,1,125,30,0));
    AsterDrawNode *leaf=box(g,aster_graphics_root(g),path);
    OK(aster_graphics_target(g,(AsterDrawTarget){a,W,H,S}));
    for(int i=0;i<S*H;i++)a[i]=b[i]=sentinel;
    double shift[]={1,0,6,0,1,3,0,0,1};
    OK(aster_draw_perspective(leaf,shift,(AsterRect){1,1,125,30}));
    OK(aster_graphics_render(g,blue));
    CHECK(a[4*S+6]==0xff0000ff && a[4*S+7]==0xff80007f && a[33*S+131]==0xff80007f && a[33*S+132]==0xff0000ff);
    shift[6]=.001;
    OK(aster_draw_perspective(leaf,shift,(AsterRect){1,1,125,30}));
    OK(aster_graphics_render(g,blue));
    CHECK(a[20*S+122]==0xff0000ff && a[20*S+109]==0xff80007f);
    OK(aster_graphics_target(g,(AsterDrawTarget){b,W,H,S}));
    for(int x=0;x<W;x+=37)OK(aster_graphics_render_region(g,blue,(AsterPixelRect){x,0,37,H}));
    CHECK(!memcmp(a,b,sizeof a));
    shift[6]=-.1;
    OK(aster_draw_perspective(leaf,shift,(AsterRect){1,1,125,30}));
    CHECK(aster_graphics_render(g,blue)==ASTER_LIMIT);
    CHECK(!memcmp(a,b,sizeof a));
    aster_graphics_reset(g);

    /* The source edge is two pixels before the 128-column tile boundary. */
    OK(aster_path_create(g,&path));
    OK(aster_path_round_rect(path,0,0,126,H,0));
    box(g,aster_graphics_root(g),path);
    AsterFilterOp ops[]={{.kind=ASTER_FILTER_BLUR,.amount=3},{.kind=ASTER_FILTER_INVERT,.amount=1}};
    unsigned pad;OK(aster_filter_halo(ops,2,&pad));
    AsterDrawNode *filter;
    AsterPath *clip;
    OK(aster_path_create(g,&clip));
    OK(aster_path_round_rect(clip,0,0,W,H,8));
    OK(aster_draw_backdrop(g,(AsterRect){0,0,W,H},clip,ops,2,1,pad,&filter));
    OK(aster_draw_append(aster_graphics_root(g),filter));
    OK(aster_graphics_target(g,(AsterDrawTarget){a,W,H,S}));
    OK(aster_graphics_render(g,blue));
    CHECK(a[0]==0xff80007f && a[20*S+32]==0xff7fff80 && a[20*S+140]==0xffffff00);
    for(int x=123;x<130;x++)CHECK(a[20*S+x]<a[20*S+x+1]);
    OK(aster_graphics_target(g,(AsterDrawTarget){b,W,H,S}));
    for(int i=0;i<S*H;i++)b[i]=sentinel;
    size_t live=mem->bytes;
    for(size_t i=1;i<=2;i++){
        mem->fail_at=mem->calls+i;
        CHECK(aster_graphics_render_region(g,blue,(AsterPixelRect){110,4,25,30})==ASTER_NOMEM);
        CHECK(mem->bytes==live);
        for(int j=0;j<S*H;j++)CHECK(b[j]==sentinel);
    }
    mem->fail_at=0;
    for(int x=0;x<W;x+=37)OK(aster_graphics_render_region(g,blue,(AsterPixelRect){x,0,37,H}));
    CHECK(!memcmp(a,b,sizeof a));
    aster_graphics_reset(g);
}

static void brushes(AsterGraphics *g)
{
    uint32_t pixels[12*12]={0};
    AsterPath *path;
    OK(aster_path_create(g,&path));
    OK(aster_path_round_rect(path,0,0,12,12,0));
    AsterDrawNode *n=box(g,aster_graphics_root(g),path);
    const AsterColorStop stops[]={{0,{255,0,0,255}},{1,{0,0,255,255}}};
    AsterPathStyle style={.fill={.kind=ASTER_BRUSH_LINEAR,.x1=0.5f,.x2=10.5f,.stops=stops,.stop_count=2}};
    OK(aster_draw_style(n,&style));
    OK(aster_graphics_target(g,(AsterDrawTarget){pixels,12,12,12}));
    OK(aster_graphics_render(g,blue));
    CHECK(pixels[0]==0xffff0000u && pixels[5]==0xff800080u && pixels[11]==0xff0000ffu);
    style.fill.kind=ASTER_BRUSH_RADIAL;
    style.fill.y1=0.5f;
    style.fill.radius=10;
    OK(aster_draw_style(n,&style));
    OK(aster_graphics_render(g,blue));
    CHECK(pixels[0]==0xffff0000u && pixels[5*12]==0xff800080u && pixels[11*12]==0xff0000ffu);
    AsterGradientOptions opt={.has_focal=true,.focal_x=2.5f,.focal_y=0.5f,.focal_radius=1};
    style.fill.gradient=&opt;
    OK(aster_draw_style(n,&style));
    OK(aster_graphics_render(g,blue));
    CHECK(pixels[3]==0xffff0000u && pixels[5]!=0xff800080u && pixels[11]==0xff0000ffu);
    const AsterPathCommand line[]={{ASTER_MOVE,{0,6}},{ASTER_LINE,{12,6}}};
    const double lengths[]={3,2};
    const AsterStrokeDash dash={lengths,2,0};
    OK(aster_path_set(path,line,2));
    style=(AsterPathStyle){.stroke=red.fill,.stroke_width=2,.dash=&dash};
    OK(aster_draw_style(n,&style));
    OK(aster_graphics_render(g,blue));
    CHECK(pixels[6*12+2]==0xff80007fu && pixels[6*12+3]==0xff0000ffu && pixels[6*12+5]==0xff80007fu);
    const AsterPathCommand run[]={{ASTER_MOVE,{1,6}},{ASTER_LINE,{3,6}},{ASTER_CUBIC,{5,6,8,6,11,6}}};
    OK(aster_path_set(path,run,3));
    style.join=ASTER_JOIN_ROUND;
    OK(aster_draw_style(n,&style));
    OK(aster_graphics_render(g,blue));
    CHECK(pixels[6*12+3]==0xff80007fu && pixels[6*12+4]==0xff0000ffu && pixels[6*12+6]==0xff80007fu);
    style.cap=ASTER_CAP_SQUARE;
    OK(aster_draw_style(n,&style));
    OK(aster_graphics_render(g,blue));
    CHECK(pixels[5*12]==0xff80007fu && pixels[5*12+4]==0xff80007fu);
    aster_graphics_reset(g);
}

static void layers(AsterGraphics *g)
{
    uint32_t pixels[H*S];
    for(int i=0;i<H*S;++i)pixels[i]=sentinel;
    OK(aster_graphics_target(g,(AsterDrawTarget){pixels,W,H,S}));
    AsterPath *p,*cut;
    OK(aster_path_create(g,&p));
    OK(aster_path_round_rect(p,0,0,W,H,0));
    OK(aster_path_create(g,&cut));
    OK(aster_path_round_rect(cut,2,1,W-4,H-2,0));
    AsterDrawNode *cover,*content;
    OK(aster_draw_mask_group(g,aster_graphics_root(g),&cover,&content));
    box(g,cover,cut);
    AsterDrawNode *leaf=box(g,content,p);
    OK(aster_graphics_render(g,blue));
    for(int y=0;y<H;y++)for(int x=0;x<S;x++){
        uint32_t want=x>=S-3?sentinel:x>=2 && x<W-2 && y>0 && y<H-1?0xff4000bfu:0xff0000ffu;
        CHECK(pixels[y*S+x]==want);
    }
    OK(aster_draw_blend_mode(cover->parent,ASTER_BLEND_MULTIPLY));
    OK(aster_graphics_render(g,blue));
    CHECK(pixels[34*S+133]==0xff0000bfu);
    OK(aster_draw_blend_mode(cover->parent,ASTER_BLEND_SCREEN));
    OK(aster_graphics_render(g,blue));
    CHECK(pixels[34*S+133]==0xff4000ffu);
    OK(aster_draw_blend_mode(leaf,ASTER_BLEND_DEST_OUT));
    OK(aster_graphics_render(g,blue));
    CHECK(pixels[34*S+133]==0xff0000ffu);
    aster_graphics_reset(g);
}

/* Exercise the real adapter with the shared, independent Canvas oracle. */
static void composite_oracle(AsterGraphics *g)
{
    unsigned op,src,dst,coverage,opaque;
    while(scanf("%u %x %x %u %u",&op,&src,&dst,&coverage,&opaque)==5){
        uint32_t mask=coverage<<24;
        CanvasCompositeTile t={.src={&src,1,1,1},.dst={&dst,1,1,1},.mask=&mask,.op=op,.opaque=opaque};
        OK(aster_pixels_composite(g,&t));
        printf("%08x\n",dst);
    }
}

int main(int argc,char **argv)
{
    TestMemory mem={0};
    Aster *a=test_instance(&mem);
    CHECK(aster_build_info().features & ASTER_FEATURE_ROMAN);
    CHECK(aster_backend_compiled(ASTER_ROMAN));
    AsterGraphics *g,*off;
    OK(aster_graphics_create(a,ASTER_ROMAN,&g));
    if(argc==2 && !strcmp(argv[1],"--oracle")){
        composite_oracle(g);
        aster_graphics_destroy(g);
        OK(aster_destroy(a));
        CHECK(!mem.blocks && !mem.bytes);
        return 0;
    }
    OK(aster_graphics_create_offscreen(g,&off));
    render_tiles(g);
    checkmark(g);
    groups(g,&mem);
    layers(g);
    brushes(g);
    effects(g,&mem);
    regions(g);
    deep_tree(off,&mem);
    aster_graphics_destroy(g);
    render_tiles(off);
    aster_graphics_destroy(off);
    OK(aster_destroy(a));
    CHECK(!mem.blocks && !mem.bytes);
    puts("PASS Roman groups, paths, gradients, perspective, backdrop, affine, tiled output, padding, preflight, offscreen, deep graph and OOM recovery");
    return 0;
}
