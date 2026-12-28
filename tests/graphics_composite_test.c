/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/graphics.h"
#include "test_memory.h"
#include <math.h>
enum {WIDTH=800,HEIGHT=480};
typedef struct {AsterGraphics *graphics;AsterDrawNode *group;AsterPath *mask;} Scene;
static AsterPath *rectangle(AsterGraphics *g,float x,float y,float w,float h,float radius)
{AsterPath *p;OK(aster_path_create(g,&p));OK(aster_path_round_rect(p,x,y,w,h,radius));return p;}
static AsterDrawNode *shape(AsterGraphics *g,AsterDrawNode *parent,AsterPath *p,AsterBrush fill)
{
    AsterPathStyle style={.fill=fill};AsterDrawNode *n;
    OK(aster_draw_path(g,p,&style,&n));OK(aster_draw_append(parent,n));return n;
}
static AsterClip *region(AsterGraphics *g,AsterPath *a,AsterPath *b,AsterClipOperation operation)
{
    AsterClip *parts[2],*out;
    OK(aster_clip_path(g,a,ASTER_FILL_NONZERO,&parts[0]));OK(aster_clip_path(g,b,ASTER_FILL_EVENODD,&parts[1]));
    OK(aster_clip_combine(g,operation,parts,2,&out));return out;
}
static void create(Aster *owner,AsterBackend backend,uint32_t *pixels,Scene *s)
{
    *s=(Scene){0};OK(aster_graphics_create(owner,backend,&s->graphics));AsterGraphics *g=s->graphics;
    OK(aster_graphics_target(g,(AsterDrawTarget){pixels,WIDTH,HEIGHT,WIDTH}));
    OK(aster_draw_group(g,&s->group));OK(aster_draw_append(aster_graphics_root(g),s->group));
    OK(aster_draw_opacity(s->group,196));
    s->mask=rectangle(g,8,8,120,96,16);AsterPath *right=rectangle(g,110,18,70,88,30);
    OK(aster_draw_clip_region(s->group,region(g,s->mask,right,ASTER_CLIP_UNION)));
    AsterColorStop stops[]={{0,{20,100,230,255}},{1,{250,160,20,155}}};
    AsterBrush linear={.kind=ASTER_BRUSH_LINEAR,.x1=0,.y1=0,.x2=200,.y2=60,.stops=stops,.stop_count=2};
    shape(g,s->group,rectangle(g,0,0,200,120,14),linear);
    AsterDrawNode *inner;OK(aster_draw_group(g,&inner));OK(aster_draw_append(s->group,inner));
    OK(aster_draw_transform(inner,(AsterTransform){1,0,0,1,12,6}));OK(aster_draw_opacity(inner,173));
    OK(aster_draw_clip_region(inner,region(g,rectangle(g,5,12,145,80,25),rectangle(g,32,4,125,100,18),ASTER_CLIP_INTERSECTION)));
    AsterBrush radial={.kind=ASTER_BRUSH_RADIAL,.x1=80,.y1=55,.radius=60,.stops=stops,.stop_count=2};
    shape(g,inner,rectangle(g,8,8,156,96,25),radial);
    uint32_t data[32*20];
    for(unsigned y=0;y<20;++y)for(unsigned x=0;x<32;++x){unsigned a=90+(x+y)%166;
        data[y*32+x]=(a<<24)|((x%8<4?a:0)<<16)|((y%6<3?a:0)<<8)|a;}
    AsterImage *image;OK(aster_image_create(g,32,20,&image));OK(aster_image_update(image,data,32));
    for(unsigned i=0;i<3;++i){AsterDrawNode *n;OK(aster_draw_image(g,image,&n));OK(aster_draw_append(inner,n));
        OK(aster_draw_clip(n,rectangle(g,2,1,28,18,6),ASTER_FILL_NONZERO));
        AsterTransform m=i==0?(AsterTransform){2.4f,.6f,-.5f,2.1f,30,25}:
            i==1?(AsterTransform){1.7f,0,0,1.7f,100,60}:(AsterTransform){1,0,0,1,65,10};
        OK(aster_draw_transform(n,m));OK(aster_draw_opacity(n,i==1?140:255));
    }
}
static void render(Scene *s){OK(aster_graphics_render(s->graphics,(AsterColor){255,255,255,255}));}
static void compare_crop(const uint32_t *a,const uint32_t *b,int ax,int ay,int bx,int by)
{
    size_t error=0,large=0,ink=0;
    for(int y=0;y<120;++y)for(int x=0;x<200;++x){uint32_t left=a[(y+ay)*WIDTH+x+ax],right=b[(y+by)*WIDTH+x+bx];
        if(left!=0xffffffff)++ink;
        for(unsigned shift=0;shift<24;shift+=8){unsigned d=(unsigned)abs((int)((left>>shift)&255)-(int)((right>>shift)&255));error+=d;large+=d>12;}}
    printf("translation mean=%.8f large=%zu ink=%zu\n",error/(200.0*120*3),large,ink);
    CHECK(ink>8000 && error<200*120*3/10 && large<10);
}
static void behavior(Aster *a,AsterBackend backend,uint32_t *pixels,const char *output)
{
    size_t baseline=aster_memory_stats(a).live_bytes;Scene scene;create(a,backend,pixels,&scene);
    uint32_t *reference=malloc(WIDTH*HEIGHT*4);CHECK(reference);
    OK(aster_draw_transform(scene.group,(AsterTransform){1,0,0,1,20,20}));render(&scene);memcpy(reference,pixels,WIDTH*HEIGHT*4);
    CHECK(aster_memory_stats(a).peak_bytes<1024*1024); /* Tiny scene must not allocate full-screen intermediates. */
    FILE *file=fopen(output,"wb");CHECK(file);CHECK(fwrite(pixels,4,WIDTH*HEIGHT,file)==WIDTH*HEIGHT);CHECK(!fclose(file));
    OK(aster_draw_transform(scene.group,(AsterTransform){1,0,0,1,500,300}));render(&scene);compare_crop(reference,pixels,20,20,500,300);
    size_t small=aster_memory_stats(a).live_bytes;
    OK(aster_draw_transform(scene.group,(AsterTransform){3,0,0,3,20,20}));render(&scene);size_t large=aster_memory_stats(a).live_bytes;
    OK(aster_draw_transform(scene.group,(AsterTransform){1,0,0,1,500,300}));render(&scene);compare_crop(reference,pixels,20,20,500,300);
    CHECK(aster_memory_stats(a).live_bytes<small+128*1024);
    size_t stable=0;
    for(unsigned i=0;i<100;++i){
        OK(aster_draw_transform(scene.group,(AsterTransform){1,0,0,1,i%2?500:20,i%2?300:20}));render(&scene);
        if(i==3)stable=aster_memory_stats(a).live_bytes;else if(i>3 && i%2)CHECK(aster_memory_stats(a).live_bytes==stable);
    }
    printf("PASS mixed regions small=%zu enlarged=%zu recovered=%zu peak=%zu\n",small,large,aster_memory_stats(a).live_bytes,aster_memory_stats(a).peak_bytes);
    const int positions[][2]={{-70,-45},{740,430},{0,0},{600,360}};
    for(size_t i=0;i<sizeof(positions)/sizeof(*positions);++i){
        int px=positions[i][0],py=positions[i][1];size_t error=0,large_error=0;
        OK(aster_draw_transform(scene.group,(AsterTransform){1,0,0,1,px,py}));render(&scene);
        for(int y=0;y<HEIGHT;++y)for(int x=0;x<WIDTH;++x){
            int sx=x-px,sy=y-py;uint32_t expected=sx>=0&&sx<200&&sy>=0&&sy<120?reference[(sy+20)*WIDTH+sx+20]:0xffffffff;
            uint32_t actual=pixels[y*WIDTH+x];
            for(unsigned shift=0;shift<24;shift+=8){unsigned d=(unsigned)abs((int)((actual>>shift)&255)-(int)((expected>>shift)&255));error+=d;large_error+=d>12;}
        }
        printf("offscreen (%d,%d) error=%zu large=%zu\n",px,py,error,large_error);
        if(error>=200*120*3/10 || large_error>=10){char path[1024];snprintf(path,sizeof(path),"%s.offscreen-%zu",output,i);FILE *f=fopen(path,"wb");CHECK(f);CHECK(fwrite(pixels,4,WIDTH*HEIGHT,f)==WIDTH*HEIGHT);CHECK(!fclose(f));}
        CHECK(error<200*120*3/10 && large_error<10);
    }
    free(reference);aster_graphics_destroy(scene.graphics);CHECK(aster_memory_stats(a).live_bytes==baseline);
}
static void failures(Aster *a,TestMemory *memory,AsterBackend backend,uint32_t *pixels,unsigned phase)
{
    size_t base=aster_memory_stats(a).live_bytes,positions=0;uint32_t *expected=malloc(WIDTH*HEIGHT*4);CHECK(expected);
    for(size_t offset=0;offset<=positions;++offset){Scene scene;create(a,backend,pixels,&scene);
        if(phase){OK(aster_draw_transform(scene.group,(AsterTransform){1,0,0,1,500,300}));render(&scene);}
        if(phase==2){OK(aster_draw_transform(scene.group,(AsterTransform){3,0,0,3,20,20}));render(&scene);}
        OK(aster_draw_transform(scene.group,phase==1?(AsterTransform){3,0,0,3,20,20}:(AsterTransform){1,0,0,1,500,300}));
        size_t start=memory->calls;memory->fail_at=offset?start+offset:0;
        AsterStatus status=aster_graphics_render(scene.graphics,(AsterColor){255,255,255,255});memory->fail_at=0;
        if(!offset)positions=memory->calls-start;CHECK(status==ASTER_OK || status==ASTER_NOMEM);render(&scene);
        if(!offset)memcpy(expected,pixels,WIDTH*HEIGHT*4);else CHECK(!memcmp(expected,pixels,WIDTH*HEIGHT*4));
        aster_graphics_destroy(scene.graphics);CHECK(aster_memory_stats(a).live_bytes==base);
    }
    free(expected);printf("PASS mixed regions phase=%u full-frame allocation retries=%zu\n",phase,positions);
}
static void check_shifted(const uint32_t *reference,int ref_x,int ref_y,int box_w,int box_h,
                          const uint32_t *pixels,int px,int py,size_t max_error,size_t max_large)
{
    size_t error=0,large_error=0;
    for(int y=0;y<HEIGHT;++y)for(int x=0;x<WIDTH;++x){
        int sx=x-px,sy=y-py;
        bool inside=sx>=0 && sx<box_w && sy>=0 && sy<box_h;
        uint32_t expected=inside?reference[(sy+ref_y)*WIDTH+sx+ref_x]:0xffffffffu;
        uint32_t actual=pixels[y*WIDTH+x];
        if(!inside)CHECK(actual==0xffffffffu);
        for(unsigned shift=0;shift<24;shift+=8){
            unsigned d=(unsigned)abs((int)((actual>>shift)&255)-(int)((expected>>shift)&255));
            error+=d;large_error+=d>12;
        }
    }
    CHECK(error<max_error && large_error<max_large);
}
static void offscreen_edges_scale_and_mask(Aster *a,AsterBackend backend,uint32_t *pixels)
{
    size_t baseline=aster_memory_stats(a).live_bytes;
    uint32_t *reference=malloc(WIDTH*HEIGHT*4);CHECK(reference);

    /* 1. Four edges, four corners, 1px grazing, full offscreen + return, and tight memory. */
    Scene scene;create(a,backend,pixels,&scene);
    OK(aster_draw_transform(scene.group,(AsterTransform){1,0,0,1,20,20}));render(&scene);
    memcpy(reference,pixels,WIDTH*HEIGHT*4);
    size_t small=aster_memory_stats(a).live_bytes;
    const int edge_positions[][2]={
        {-70,160},{740,160},{280,-45},{280,430},
        {-70,-45},{740,-45},{-70,430},{740,430},
        {-10,-10},{-179,-105},{791,471},{-400,-400},{1200,900}
    };
    for(size_t i=0;i<sizeof(edge_positions)/sizeof(*edge_positions);++i){
        int px=edge_positions[i][0],py=edge_positions[i][1];
        OK(aster_draw_transform(scene.group,(AsterTransform){1,0,0,1,(float)px,(float)py}));
        render(&scene);
        check_shifted(reference,20,20,200,120,pixels,px,py,200*120*3/10,10);
        CHECK(aster_memory_stats(a).live_bytes<small+128*1024);
        if(px<=-400 || px>=1200)CHECK(aster_memory_stats(a).live_bytes<=small);
    }
    OK(aster_draw_transform(scene.group,(AsterTransform){1,0,0,1,20,20}));render(&scene);
    CHECK(!memcmp(reference,pixels,WIDTH*HEIGHT*4));

    /* 2. Scaled 2x and 0.5x across all four corners, complete offscreen, and return. */
    const float scales[]={2.0f,0.5f};
    const int sbox[][2]={{400,240},{100,60}};
    const int spts[2][5][2]={
        {{-140,-90},{640,-90},{-140,360},{640,360},{-800,-800}},
        {{-35,-22},{760,-22},{-35,455},{760,455},{-400,-400}}
    };
    for(size_t si=0;si<2;++si){
        float sc=scales[si];
        OK(aster_draw_transform(scene.group,(AsterTransform){sc,0,0,sc,20,20}));render(&scene);
        memcpy(reference,pixels,WIDTH*HEIGHT*4);
        size_t scaled_live=aster_memory_stats(a).live_bytes;
        size_t limit=(size_t)sbox[si][0]*(size_t)sbox[si][1]*3/10;
        for(size_t pi=0;pi<5;++pi){
            int px=spts[si][pi][0],py=spts[si][pi][1];
            OK(aster_draw_transform(scene.group,(AsterTransform){sc,0,0,sc,(float)px,(float)py}));
            render(&scene);
            check_shifted(reference,20,20,sbox[si][0],sbox[si][1],pixels,px,py,limit,10);
            CHECK(aster_memory_stats(a).live_bytes<=scaled_live+256*1024);
            if(pi==4)CHECK(aster_memory_stats(a).live_bytes<=small);
        }
        OK(aster_draw_transform(scene.group,(AsterTransform){sc,0,0,sc,20,20}));render(&scene);
        CHECK(!memcmp(reference,pixels,WIDTH*HEIGHT*4));
    }
    aster_graphics_destroy(scene.graphics);
    CHECK(aster_memory_stats(a).live_bytes==baseline);

    /* 3. Sharp-rect radial gradient + curved linear gradient stroke inside opacity group at top-left. */
    AsterGraphics *g;OK(aster_graphics_create(a,backend,&g));
    OK(aster_graphics_target(g,(AsterDrawTarget){pixels,WIDTH,HEIGHT,WIDTH}));
    AsterDrawNode *grp;OK(aster_draw_group(g,&grp));OK(aster_draw_append(aster_graphics_root(g),grp));
    OK(aster_draw_opacity(grp,200));
    AsterColorStop stops[]={{0,{20,100,230,255}},{1,{250,160,20,80}}};
    AsterBrush radial={.kind=ASTER_BRUSH_RADIAL,.x1=90,.y1=60,.radius=85,.stops=stops,.stop_count=2};
    shape(g,grp,rectangle(g,0,0,180,120,0),radial);
    AsterPath *curve;OK(aster_path_create(g,&curve));
    AsterPathCommand ccmds[]={{.op=ASTER_MOVE,.p={10,100}},{.op=ASTER_CUBIC,.p={60,10,120,110,170,20}}};
    OK(aster_path_set(curve,ccmds,2));
    AsterPathStyle cst={.stroke={.kind=ASTER_BRUSH_LINEAR,.x1=10,.y1=20,.x2=170,.y2=100,.stops=stops,.stop_count=2},
        .stroke_width=12,.cap=ASTER_CAP_ROUND,.join=ASTER_JOIN_ROUND};
    AsterDrawNode *cn;OK(aster_draw_path(g,curve,&cst,&cn));OK(aster_draw_append(grp,cn));
    OK(aster_draw_transform(grp,(AsterTransform){1,0,0,1,40,40}));
    OK(aster_graphics_render(g,(AsterColor){255,255,255,255}));
    memcpy(reference,pixels,WIDTH*HEIGHT*4);
    const int gpts[][2]={{-60,-40},{0,0},{700,400},{-60,400},{700,-40},{-400,-400},{40,40}};
    for(size_t i=0;i<sizeof(gpts)/sizeof(*gpts);++i){
        OK(aster_draw_transform(grp,(AsterTransform){1,0,0,1,(float)gpts[i][0],(float)gpts[i][1]}));
        OK(aster_graphics_render(g,(AsterColor){255,255,255,255}));
        check_shifted(reference,40,40,180,120,pixels,gpts[i][0],gpts[i][1],180*120*3/10,1);
    }
    aster_graphics_destroy(g);
    CHECK(aster_memory_stats(a).live_bytes==baseline);

    /* 4. Disjoint complex clip_region inside a clipped opacity parent must never bleed unmasked content. */
    OK(aster_graphics_create(a,backend,&g));
    OK(aster_graphics_target(g,(AsterDrawTarget){pixels,WIDTH,HEIGHT,WIDTH}));
    AsterDrawNode *outer;OK(aster_draw_group(g,&outer));OK(aster_draw_append(aster_graphics_root(g),outer));
    OK(aster_draw_opacity(outer,200));
    OK(aster_draw_clip_region(outer,region(g,rectangle(g,0,0,100,100,8),rectangle(g,20,20,80,80,8),ASTER_CLIP_UNION)));
    shape(g,outer,rectangle(g,0,0,10,10,0),(AsterBrush){.kind=ASTER_BRUSH_SOLID,.color={255,255,255,255}});
    AsterDrawNode *child;OK(aster_draw_group(g,&child));OK(aster_draw_append(outer,child));
    OK(aster_draw_clip_region(child,region(g,rectangle(g,120,0,80,100,0),rectangle(g,140,10,60,80,0),ASTER_CLIP_UNION)));
    shape(g,child,rectangle(g,0,0,200,100,0),(AsterBrush){.kind=ASTER_BRUSH_SOLID,.color={220,20,20,255}});
    OK(aster_graphics_render(g,(AsterColor){255,255,255,255}));
    for(size_t i=0;i<WIDTH*HEIGHT;++i)CHECK(pixels[i]==0xffffffffu);
    aster_graphics_destroy(g);

    free(reference);
    CHECK(aster_memory_stats(a).live_bytes==baseline);
    puts("PASS offscreen edges, corners, full-offscreen return, scaling, alpha-gradient parity and disjoint mask clipping");
}
int main(int argc,char **argv)
{
    CHECK(argc==3);AsterBackend backend=!strcmp(argv[1],"roman")?ASTER_ROMAN:!strcmp(argv[1],"thorvg")?ASTER_THORVG:ASTER_CAIRO;
    TestMemory memory={0};Aster *a=test_instance(&memory);uint32_t *pixels=malloc(WIDTH*HEIGHT*4);CHECK(pixels);
    behavior(a,backend,pixels,argv[2]);offscreen_edges_scale_and_mask(a,backend,pixels);
    for(unsigned phase=0;phase<3;++phase)failures(a,&memory,backend,pixels,phase);free(pixels);
    OK(aster_destroy(a));CHECK(!memory.bytes && !memory.blocks);return 0;
}
