/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "../src/canvas/dash.h"
#include "../src/canvas/paint.h"
#include "../src/graphics/path_hit.h"
#include "test_memory.h"
#include <math.h>
static void geometry(void)
{
    AsterPathCommand line[]={{ASTER_MOVE,{8,32}},{ASTER_LINE,{56,32}}};
    double lengths[]={8,8};AsterStrokeDash dash={lengths,2,0};
    AsterPathStyle style={.stroke_width=6,.miter_limit=10,.dash=&dash};
    for(unsigned cap=0;cap<3;++cap)for(int offset=-3;offset<=3;offset+=3){
        style.cap=(AsterLineCap)cap;dash.offset=offset;
        for(unsigned y=24;y<40;++y)for(unsigned x=0;x<64;++x){
            double px=x+.5,py=y+.5;bool expected=false;
            /* Independent interval union, including clipped first/last runs. */
            for(int k=-2;k<6;++k){double a=fmax(8,8+16*k-offset),b=fmin(56,16+16*k-offset);
                if(a>=b)continue;double outside=fmax(fmax(a-px,px-b),0),cross=fabs(py-32);
                if(cap==ASTER_CAP_BUTT)expected|=outside==0&&cross<=3;
                else if(cap==ASTER_CAP_SQUARE)expected|=outside<=3&&cross<=3;
                else expected|=outside*outside+cross*cross<=9;
            }
            bool fill,hit;OK(aster_path_geometry_hit(line,2,&style,px,py,.0001,&fill,&hit));CHECK(hit==expected);
        }
    }
    AsterPathCommand rect[]={{ASTER_MOVE,{20,20}},{ASTER_LINE,{52,20}},{ASTER_LINE,{52,44}},{ASTER_LINE,{20,44}},{ASTER_CLOSE,{0}}};
    style.cap=ASTER_CAP_BUTT;dash.offset=0;lengths[0]=200;lengths[1]=10;bool fill,hit;
    OK(aster_path_geometry_hit(rect,5,&style,18,18,.001,&fill,&hit));CHECK(hit);
    lengths[0]=35;OK(aster_path_geometry_hit(rect,5,&style,18,18,.001,&fill,&hit));CHECK(hit);
    lengths[0]=8;lengths[1]=0;size_t work=4;
    CHECK(aster_path_geometry_hit_bounded(line,2,&style,0,0,.001,&work,&fill,&hit)==ASTER_LIMIT);
    lengths[0]=lengths[1]=1e-100;work=64;
    CHECK(aster_path_geometry_hit_bounded(line,2,&style,0,0,.001,&work,&fill,&hit)==ASTER_LIMIT);
    lengths[0]=NAN;CHECK(aster_path_geometry_hit(line,2,&style,0,0,.001,&fill,&hit)==ASTER_INVALID);
}
static void state(Aster *a,TestMemory *m)
{
    size_t base=aster_memory_stats(a).live_bytes;CanvasPaint *p;OK(canvas_paint_create(a,64,64,&p));
    double values[]={2,3,4};CanvasDash *d;OK(canvas_dash_create(a,values,3,&d));CHECK(d->count==6);
    CanvasPaintState s=canvas_paint_state(p);s.dash=d;s.dash_offset=-7;OK(canvas_paint_set_state(p,&s));canvas_dash_release(d);
    values[0]=99;CHECK(canvas_paint_state(p).dash->lengths[0]==2);
    size_t before=aster_memory_stats(a).live_bytes;
    for(unsigned i=0;i<100;++i){OK(canvas_paint_save(p));s=canvas_paint_state(p);s.dash=NULL;s.dash_offset=8;
        OK(canvas_paint_set_state(p,&s));OK(canvas_paint_restore(p));CHECK(canvas_paint_state(p).dash_offset==-7);
        CHECK(aster_memory_stats(a).live_bytes==before);}
    m->fail_at=m->calls+1;CHECK(canvas_paint_save(p)==ASTER_NOMEM);m->fail_at=0;
    CHECK(!canvas_paint_info(p).saved_states&&canvas_paint_state(p).dash==d);
    m->fail_at=m->calls+1;CHECK(canvas_dash_create(a,values,3,&d)==ASTER_NOMEM);m->fail_at=0;CHECK(!d);
    CHECK(canvas_dash_create(a,values,4097,&d)==ASTER_LIMIT);values[0]=-1;CHECK(canvas_dash_create(a,values,3,&d)==ASTER_INVALID);
    TestMemory other_memory={0};Aster *other=test_instance(&other_memory);values[0]=2;OK(canvas_dash_create(other,values,3,&d));
    s=canvas_paint_state(p);s.dash=d;CHECK(canvas_paint_set_state(p,&s)==ASTER_INVALID);canvas_dash_release(d);OK(aster_destroy(other));CHECK(!other_memory.bytes);
    OK(canvas_paint_save(p));OK(canvas_paint_reset(p,64,64));CHECK(!canvas_paint_state(p).dash&&!canvas_paint_state(p).dash_offset);
    canvas_paint_destroy(p);CHECK(aster_memory_stats(a).live_bytes==base);
}
static void retained(Aster *a,TestMemory *m,AsterGraphics *g)
{
    uint32_t pixels[64*64],before[64*64];OK(aster_graphics_target(g,(AsterDrawTarget){pixels,64,64,64}));
    AsterPath *path;OK(aster_path_create(g,&path));AsterPathCommand line[]={{ASTER_MOVE,{8,32}},{ASTER_LINE,{56,32}}};OK(aster_path_set(path,line,2));
    double values[]={8,8};AsterStrokeDash dash={values,2,0};
    AsterPathStyle style={.stroke={.kind=ASTER_BRUSH_SOLID,.color={0,0,0,255}},.stroke_width=6,.dash=&dash};
    AsterDrawNode *node;OK(aster_draw_path(g,path,&style,&node));OK(aster_draw_append(aster_graphics_root(g),node));
    values[0]=24;dash.offset=9;OK(aster_graphics_render(g,(AsterColor){0}));
    for(unsigned x=0;x<64;++x)CHECK(pixels[32*64+x]==(x>=8&&x<56&&((x-8)%16)<8?UINT32_C(0xff000000):0));
    memcpy(before,pixels,sizeof(before));m->fail_at=m->calls+1;CHECK(aster_draw_style(node,&style)==ASTER_NOMEM);m->fail_at=0;
    OK(aster_graphics_render(g,(AsterColor){0}));CHECK(!memcmp(before,pixels,sizeof(before)));
    values[0]=values[1]=.0001;CHECK(aster_draw_style(node,&style)==ASTER_LIMIT);
    values[0]=values[1]=.01;dash.offset=0;OK(aster_draw_style(node,&style));line[1].p[0]=100000;
    OK(aster_path_set(path,line,2));CHECK(aster_graphics_render(g,(AsterColor){0})==ASTER_LIMIT);
    CHECK(!memcmp(before,pixels,sizeof(before))); /* Reject before touching target. */
    AsterDrawNode *detached;OK(aster_draw_group(g,&detached));OK(aster_draw_append(detached,node));
    OK(aster_graphics_render(g,(AsterColor){0}));OK(aster_draw_append(aster_graphics_root(g),node));aster_draw_destroy(detached);
    values[0]=values[1]=8;line[1].p[0]=56;OK(aster_draw_style(node,&style));OK(aster_path_set(path,line,2));OK(aster_graphics_render(g,(AsterColor){0}));
    size_t stable=0;
    for(unsigned i=0;i<100;++i){dash.offset=i&1?2:0;OK(aster_draw_style(node,&style));OK(aster_graphics_render(g,(AsterColor){0}));
        if(i==1)stable=aster_memory_stats(a).live_bytes;if(i>1)CHECK(aster_memory_stats(a).live_bytes==stable);}
    aster_draw_destroy(node);OK(aster_path_destroy(path));
}
int main(int argc,char **argv)
{
    CHECK(argc==2);geometry();TestMemory m={0};Aster *a=test_instance(&m);size_t base=aster_memory_stats(a).live_bytes;
    AsterGraphics *g;OK(aster_graphics_create(a,!strcmp(argv[1],"roman")?ASTER_ROMAN:!strcmp(argv[1],"cairo")?ASTER_CAIRO:ASTER_THORVG,&g));
    state(a,&m);retained(a,&m,g);aster_graphics_destroy(g);CHECK(aster_memory_stats(a).live_bytes==base);
    aster_close(a);CanvasDash *closed=NULL;double interval=2;CHECK(canvas_dash_create(a,&interval,1,&closed)==ASTER_CLOSED&&!closed);
    OK(aster_destroy(a));CHECK(!m.bytes&&!m.blocks);
    puts("PASS dash analytic geometry, bounded work, saved state, copied style, OOM, foreign owner, updates and release");return 0;
}
