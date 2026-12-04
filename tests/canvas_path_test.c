/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "path.h"
#include "test_memory.h"
#include <math.h>
static const CanvasMatrix identity={1,0,0,1,0,0};
static void near(double actual,double expected){CHECK(fabs(actual-expected)<1e-10);}
static void geometry(Aster *a)
{
    CanvasPath p={.owner=a};
    double line[]={2,3};OK(canvas_path_build(&p,(CanvasMatrix){2,0,0,3,4,5},CANVAS_PATH_LINE,line));
    CHECK(p.count==1 && p.commands[0].op==ASTER_MOVE);near(p.x,8);near(p.y,14);
    double quadratic[]={10,2,20,14};OK(canvas_path_build(&p,identity,CANVAS_PATH_QUADRATIC,quadratic));
    CHECK(p.count==2 && p.commands[1].op==ASTER_CUBIC);
    /* Quadratic Bernstein polynomial equals the converted cubic at t=1/2. */
    const double *q=p.commands[1].p;near((8+3*q[0]+3*q[2]+q[4])/8,(8+2*10+20)/4.);
    near((14+3*q[1]+3*q[3]+q[5])/8,(14+2*2+14)/4.);
    OK(canvas_path_build(&p,identity,CANVAS_PATH_CLOSE,NULL));CHECK(p.count==4 && p.commands[3].op==ASTER_MOVE);near(p.x,8);near(p.y,14);
    size_t count=p.count;OK(canvas_path_build(&p,identity,CANVAS_PATH_CLOSE,NULL));CHECK(p.count==count);
    canvas_path_clear(&p);double arc[]={20,20,12,6,0,0,6.283185307179586,0};
    OK(canvas_path_build(&p,identity,CANVAS_PATH_ELLIPSE,arc));CHECK(p.count==9);near(p.x,32);near(p.y,20);
    for(size_t i=1;i<p.count;++i){q=p.commands[i].p;double x=q[4]-20,y=q[5]-20;near(x*x/144+y*y/36,1);}
    canvas_path_clear(&p);double first[]={4,4},tangent[]={28,4,28,28,8};
    OK(canvas_path_build(&p,identity,CANVAS_PATH_MOVE,first));OK(canvas_path_build(&p,identity,CANVAS_PATH_ARC_TO,tangent));
    near(p.commands[1].p[0],20);near(p.commands[1].p[1],4);near(p.x,28);near(p.y,12);
    /* Composition/inverse test includes shear and nonuniform scale. */
    CanvasMatrix m={2,1,.5,3,7,-9},inverse;CHECK(canvas_matrix_inverse(m,&inverse));
    double x=m.a*3+m.c*5+m.e,y=m.b*3+m.d*5+m.f;
    near(inverse.a*x+inverse.c*y+inverse.e,3);near(inverse.b*x+inverse.d*y+inverse.f,5);
    CHECK(!canvas_matrix_inverse((CanvasMatrix){1,2,2,4,0,0},&inverse));
    canvas_path_dispose(&p);
}
static void failure(Aster *a,TestMemory *memory)
{
    CanvasPath p={.owner=a};double point[]={1,2};
    for(unsigned i=0;i<16;++i){point[0]=i;OK(canvas_path_build(&p,identity,CANVAS_PATH_LINE,point));}
    CanvasPath before=p;CanvasPathCommand copy[16];memcpy(copy,p.commands,sizeof(copy));
    double ellipse[]={16,16,8,8,0,0,6.283185307179586,0};memory->fail_at=memory->calls+1;
    CHECK(canvas_path_build(&p,identity,CANVAS_PATH_ELLIPSE,ellipse)==ASTER_NOMEM);memory->fail_at=0;
    CHECK(!memcmp(&p,&before,sizeof(p)) && !memcmp(copy,p.commands,sizeof(copy)));
    OK(canvas_path_build(&p,identity,CANVAS_PATH_ELLIPSE,ellipse));
    while(p.count<CANVAS_PAINT_PATH_COMMANDS)OK(canvas_path_build(&p,identity,CANVAS_PATH_LINE,point));
    before=p;CHECK(canvas_path_build(&p,identity,CANVAS_PATH_RECT,ellipse)==ASTER_LIMIT);CHECK(!memcmp(&p,&before,sizeof(p)));
    canvas_path_clear(&p);CHECK(!p.capacity && !p.commands && !p.count);
    for(unsigned i=0;i<1000;++i){OK(canvas_path_build(&p,identity,CANVAS_PATH_ELLIPSE,ellipse));canvas_path_clear(&p);}
    CHECK(p.capacity==16 && !p.count);canvas_path_dispose(&p);
}
int main(void)
{
    TestMemory memory={0};Aster *a=test_instance(&memory);size_t base=aster_memory_stats(a).live_bytes;
    geometry(a);failure(a,&memory);CHECK(aster_memory_stats(a).live_bytes==base);OK(aster_destroy(a));CHECK(!memory.bytes && !memory.blocks);
    puts("PASS current path geometry, transform, quadratic identity, ellipse/tangent oracle, atomic failure, bounds and 1000 reuse cycles");return 0;
}
