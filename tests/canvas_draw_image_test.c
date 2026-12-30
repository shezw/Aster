/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#define main original_canvas_paint_main
#include "canvas_paint_test.c"
#undef main
#include "../src/canvas/image.h"
#include "../src/canvas/surface.h"
static void mapping(void)
{
    CanvasImageMapping out;
    CanvasImageRect r={-2,-1,8,6,4,2,16,12};OK(canvas_image_mapping(4,4,&r,CANVAS_MATRIX_IDENTITY,&out));
    CHECK(out.visible && out.source.x==0 && out.source.y==0 && out.source.width==4 && out.source.height==4);
    CHECK(out.matrix.a==2 && out.matrix.d==2 && out.matrix.e==8 && out.matrix.f==4);
    r=(CanvasImageRect){4,4,-4,-4,20,16,-16,-12};OK(canvas_image_mapping(4,4,&r,CANVAS_MATRIX_IDENTITY,&out));
    CHECK(out.visible && out.matrix.a==4 && out.matrix.d==3 && out.matrix.e==4 && out.matrix.f==4);
    r.sx=100;OK(canvas_image_mapping(4,4,&r,CANVAS_MATRIX_IDENTITY,&out));CHECK(!out.visible);
    r.sx=NAN;OK(canvas_image_mapping(4,4,&r,CANVAS_MATRIX_IDENTITY,&out));CHECK(!out.visible);
}
static const uint8_t rgba[]={255,0,0,255,0,255,0,255,0,0,255,255,255,255,0,255};
static const uint32_t argb[]={0xffff0000,0xff00ff00,0xff0000ff,0xffffff00};
static uint32_t bilinear(double x,double y)
{
    x=fmax(0,fmin(1,x));y=fmax(0,fmin(1,y));uint32_t out=0;
    for(unsigned shift=0;shift<32;shift+=8){double a=(argb[0]>>shift)&255,b=(argb[1]>>shift)&255,c=(argb[2]>>shift)&255,d=(argb[3]>>shift)&255;
        out|=(uint32_t)lround((a*(1-x)+b*x)*(1-y)+(c*(1-x)+d*x)*y)<<shift;}
    return out;
}
typedef struct {double x,y;} Point;
/* Independent area oracle: clip the transformed source quadrilateral to one
 * destination pixel, then integrate its area by the shoelace formula. */
static double coverage(CanvasMatrix m,unsigned x,unsigned y)
{
    Point polygon[12],next[12];size_t count=4;
    const Point corners[]={{0,0},{2,0},{2,2},{0,2}};
    for(size_t i=0;i<4;++i)polygon[i]=(Point){m.a*corners[i].x+m.c*corners[i].y+m.e,m.b*corners[i].x+m.d*corners[i].y+m.f};
    for(unsigned edge=0;edge<4 && count;++edge){
        unsigned axis=edge/2;double bound=axis?y:x;if(edge%2)bound+=1;size_t n=0;
        for(size_t i=0;i<count;++i){Point p=polygon[i],q=polygon[(i+1)%count];double a=axis?p.y:p.x,b=axis?q.y:q.x;
            bool inside=edge%2?a<=bound:a>=bound,other=edge%2?b<=bound:b>=bound;
            if(inside)next[n++]=p;
            if(inside!=other){double t=(bound-a)/(b-a);next[n++]=(Point){p.x+t*(q.x-p.x),p.y+t*(q.y-p.y)};}
        }
        memcpy(polygon,next,n*sizeof(*polygon));count=n;
    }
    double area=0;for(size_t i=0;i<count;++i){Point p=polygon[i],q=polygon[(i+1)%count];area+=p.x*q.y-q.x*p.y;}
    return fmin(1,fabs(area)*.5);
}
static void affine(CanvasPaint *p,AsterBitmap *b)
{
    double co=cos(.4),si=sin(.4);
    CanvasMatrix matrices[]={{4*co,4*si,-4*si,4*co,8-4*co+4*si,8-4*si-4*co},{4,1,1,3,3,3},{-4,0,0,4,12,4}};
    for(size_t i=0;i<sizeof(matrices)/sizeof(*matrices);++i)for(unsigned clip=0;clip<2;++clip){
        OK(canvas_paint_reset(p,16,16));
        if(clip){double rect[]={4,4,8,8};OK(canvas_paint_build(p,CANVAS_PATH_RECT,rect));OK(canvas_paint_clip(p,ASTER_FILL_NONZERO));}
        CanvasPaintState state=canvas_paint_state(p);state.transform=matrices[i];state.image_smoothing=false;state.alpha=clip?.5:1;
        OK(canvas_paint_set_state(p,&state));OK(canvas_paint_image(p,b));AsterBitmap *drawn=snapshot(p);
        const uint32_t *pixels=aster_bitmap_pixels(drawn);CanvasMatrix m=matrices[i];double determinant=m.a*m.d-m.b*m.c;
        unsigned max_error=0;
        for(unsigned y=0;y<16;++y)for(unsigned x=0;x<16;++x){
            double area=coverage(m,x,y);if(clip && (x<4 || x>=12 || y<4 || y>=12))area=0;
            unsigned want=(unsigned)lround(area*(clip?128:255)),alpha=pixels[y*16+x]>>24;
            unsigned error=(unsigned)abs((int)want-(int)alpha);if(error>max_error)max_error=error;
            /* Coverage quantization may differ at a boundary. Fully covered
             * and fully outside pixels must still be exact to one alpha unit. */
            unsigned tolerance=area<1e-9 || area>1-1e-9?1:16;
            if(error>tolerance)fprintf(stderr,"affine=%zu clip=%u x=%u y=%u alpha=%u expected=%u\n",i,clip,x,y,alpha,want);
            CHECK(error<=tolerance);
            double dx=x+.5-m.e,dy=y+.5-m.f,sx=(dx*m.d-dy*m.c)/determinant,sy=(dy*m.a-dx*m.b)/determinant;
            if(area==1 && fabs(sx-1)>.01 && fabs(sy-1)>.01){
                uint32_t color=argb[(sy>=1?2:0)+(sx>=1?1:0)];
                if(clip){uint32_t result=0;for(unsigned shift=0;shift<32;shift+=8)result|=(((color>>shift)&255)*128+127)/255<<shift;color=result;}
                near_pixel(pixels[y*16+x],color,1);
            }
        }
        printf("affine=%zu clip=%u exact-area max alpha error=%u/255\n",i,clip,max_error);
        aster_bitmap_release(drawn);
    }
}
static void raster(AsterBackend backend)
{
    TestMemory memory={0};Aster *a=test_instance(&memory);size_t baseline=aster_memory_stats(a).live_bytes;
    uint32_t display[256];AsterGraphics *g=page(a,backend,display);CanvasPaint *p;OK(canvas_paint_create(a,16,16,&p));
    CanvasSurface source;OK(canvas_surface_init(&source,a,2,2));OK(canvas_surface_put_rgba(&source,0,0,2,2,rgba,8,16));
    AsterBitmap *b=NULL;OK(canvas_surface_snapshot(&source,&b));CanvasImageRect rect={0,0,2,2,4,4,8,8};
    for(unsigned smooth=0;smooth<2;++smooth){
        OK(canvas_paint_reset(p,16,16));CanvasPaintState s=canvas_paint_state(p);s.image_smoothing=smooth;OK(canvas_paint_set_state(p,&s));
        OK(canvas_paint_image_rect(p,b,&rect));AsterBitmap *drawn=snapshot(p);const uint32_t *pixels=aster_bitmap_pixels(drawn);
        for(unsigned y=0;y<16;++y)for(unsigned x=0;x<16;++x){uint32_t want=0;
            if(x>=4 && x<12 && y>=4 && y<12)want=smooth?bilinear(((double)x+.5-4)/4-.5,((double)y+.5-4)/4-.5):argb[((y-4)/4)*2+(x-4)/4];
            if(!smooth && pixels[y*16+x]!=want)fprintf(stderr,"nearest mismatch x=%u y=%u\n",x,y);
            near_pixel(pixels[y*16+x],want,smooth?3:0);}
        uint32_t full[256];memcpy(full,pixels,sizeof(full));aster_bitmap_release(drawn);
        OK(canvas_paint_reset(p,16,16));s=canvas_paint_state(p);s.image_smoothing=smooth;OK(canvas_paint_set_state(p,&s));
        CanvasImageRect crop={.5,.5,1,1,6,6,4,4};OK(canvas_paint_image_rect(p,b,&crop));drawn=snapshot(p);pixels=aster_bitmap_pixels(drawn);
        for(unsigned y=0;y<16;++y)for(unsigned x=0;x<16;++x)near_pixel(pixels[y*16+x],x>=6&&x<10&&y>=6&&y<10?full[y*16+x]:0,1);
        aster_bitmap_release(drawn);
    }
    affine(p,b);
    /* Submitted source is immutable even when the producer writes again. */
    OK(canvas_paint_reset(p,16,16));OK(canvas_paint_image_rect(p,b,&rect));
    const uint8_t black[]={0,0,0,255};OK(canvas_surface_put_rgba(&source,0,0,1,1,black,4,4));
    AsterBitmap *drawn=snapshot(p);CHECK(aster_bitmap_pixels(drawn)[4*16+4]==0xffff0000);aster_bitmap_release(drawn);
    /* Overlapping self-copy reads the earlier completed version exactly once. */
    OK(canvas_paint_reset(p,16,1));uint8_t row[64];for(unsigned i=0;i<16;++i){row[4*i]=(uint8_t)(i*13);row[4*i+1]=(uint8_t)(i*7);row[4*i+2]=33;row[4*i+3]=255;}
    OK(canvas_paint_put_rgba(p,0,0,16,1,row,64,64));AsterBitmap *old=snapshot(p);uint32_t before[16];memcpy(before,aster_bitmap_pixels(old),sizeof(before));
    CanvasImageRect overlap={0,0,12,1,4,0,12,1};OK(canvas_paint_image_rect(p,old,&overlap));drawn=snapshot(p);
    for(unsigned i=0;i<16;++i)CHECK(aster_bitmap_pixels(drawn)[i]==before[i<4?i:i-4]);
    CHECK(!memcmp(aster_bitmap_pixels(old),before,sizeof(before)));aster_bitmap_release(old);aster_bitmap_release(drawn);
    aster_bitmap_release(b);canvas_surface_dispose(&source);canvas_paint_destroy(p);aster_graphics_destroy(g);
    CHECK(aster_memory_stats(a).live_bytes==baseline);OK(aster_destroy(a));CHECK(!memory.bytes&&!memory.blocks);
}
static void retained_sampling(AsterBackend backend)
{
    TestMemory memory={0};Aster *a=test_instance(&memory);AsterGraphics *g=NULL;OK(aster_graphics_create(a,backend,&g));
    uint32_t target[256];OK(aster_graphics_target(g,(AsterDrawTarget){target,16,16,16}));
    AsterImage *source=NULL;AsterDrawNode *node=NULL;OK(aster_image_create(g,2,2,&source));
    OK(aster_image_update(source,argb,2));OK(aster_draw_image(g,source,&node));
    OK(aster_draw_append(aster_graphics_root(g),node));OK(aster_draw_transform(node,(AsterTransform){4,0,0,4,4,4}));
    for(unsigned turn=0;turn<4;++turn){
        if(turn==1){uint32_t changed[]={argb[3],argb[2],argb[1],argb[0]};OK(aster_image_update(source,changed,2));}
        bool smooth=turn==2;OK(aster_draw_image_sampling(node,smooth?ASTER_IMAGE_BILINEAR:ASTER_IMAGE_NEAREST));
        OK(aster_graphics_render(g,(AsterColor){0}));
        for(unsigned y=4;y<12;++y)for(unsigned x=4;x<12;++x){
            unsigned index=((y-4)/4)*2+(x-4)/4;if(turn)index=3-index;
            uint32_t want=smooth?bilinear(1-((x+.5-4)/4-.5),1-((y+.5-4)/4-.5)):argb[index];
            near_pixel(target[y*16+x],want,smooth?3:0);
        }
    }
    aster_graphics_destroy(g);OK(aster_destroy(a));CHECK(!memory.bytes&&!memory.blocks);
}
int main(int argc,char **argv)
{
    CHECK(argc==2);mapping();AsterBackend backend=(!strcmp(argv[1],"roman")?ASTER_ROMAN:(!strcmp(argv[1],"cairo")?ASTER_CAIRO:ASTER_THORVG));raster(backend);retained_sampling(backend);
    puts("PASS source clipping/sign mapping, independent nearest/bilinear oracle, source-edge sampling, immutable producer and overlapping self-copy");return 0;
}
