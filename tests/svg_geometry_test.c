/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "geometry.h"
#include "test_memory.h"
#include <math.h>
#include <locale.h>
#define NEAR(x,y) CHECK(fabs((double)(x)-(double)(y))<.0001)
static SvgGeometry parse(Aster *a,const char *d)
{SvgGeometry g;OK(svg_path_parse(a,d,strlen(d),&g));return g;}
static void commands(Aster *a)
{
    SvgGeometry g=parse(a,"m1 2 3 4h5v6l-1-2z m1 1H20V30Z");
    CHECK(g.count==10);CHECK(g.commands[0].op==ASTER_MOVE);NEAR(g.commands[1].p[0],4);NEAR(g.commands[1].p[1],6);
    NEAR(g.commands[2].p[0],9);NEAR(g.commands[3].p[1],12);NEAR(g.commands[4].p[0],8);NEAR(g.commands[4].p[1],10);
    CHECK(g.commands[5].op==ASTER_CLOSE);NEAR(g.commands[6].p[0],2);NEAR(g.commands[6].p[1],3);svg_geometry_free(&g);
    g=parse(a,"M0 0 C10 20 30 40 50 60 S90 100 110 120 s10 20 30 40");
    CHECK(g.count==4);NEAR(g.commands[2].p[0],70);NEAR(g.commands[2].p[1],80);
    NEAR(g.commands[3].p[0],130);NEAR(g.commands[3].p[1],140);NEAR(g.commands[3].p[2],120);NEAR(g.commands[3].p[5],160);svg_geometry_free(&g);
    g=parse(a,"M0 0 Q30 60 60 0 T120 0 t60 0 L200 0 T230 30");
    CHECK(g.count==6);NEAR(g.commands[1].p[0],20);NEAR(g.commands[1].p[1],40);NEAR(g.commands[1].p[2],40);
    NEAR(g.commands[2].p[1],-40);NEAR(g.commands[3].p[1],40);
    NEAR(g.commands[5].p[0],200);NEAR(g.commands[5].p[1],0);NEAR(g.commands[5].p[2],210);svg_geometry_free(&g);
    g=parse(a,"M.6.5L1e2-2E1 10. 20. z");CHECK(g.count==4);NEAR(g.commands[1].p[0],100);NEAR(g.commands[1].p[1],-20);svg_geometry_free(&g);
    const char nonul[]={'M','1',' ','2','L','3',' ','4'};
    OK(svg_path_parse(a,nonul,sizeof(nonul),&g));CHECK(g.count==2);svg_geometry_free(&g);
    g=parse(a,"");CHECK(!g.count);svg_geometry_free(&g);
}
static void errors(Aster *a)
{
    const struct {const char *data;size_t kept;} cases[]={
        {"L0 0",0},{"z",0},{"M",0},{"M1",0},{"M,0 0",0},{"M0,,0",0},
        {"M0 0 L2 2 3",2},{"M0 0C1 2 3 4 5",1},{"M0 0L2 2,",2},
        {"M0 0L2 2, M3 3",2},{"M0 0Z1 2",2},{"M0 0X2 3",1},
        {"Mnan 0",0},{"MInf 0",0},{"M0x1 2",0},{"M0 0 L1e+ 2",1},
        {"M1e39 0",0},{"M1e9999999999999999999 0",0},
        {"M0 0A10 10 0 2 0 20 20",1},{"M0 0A10 10 0 0.0 0 20 20",1},
        {"M0 0L10 10\vL20 20",2},{"M0 0,",1},{"M0 0Z,",2}
    };
    for(size_t i=0;i<sizeof(cases)/sizeof(*cases);++i){SvgGeometry g;
        CHECK(svg_path_parse(a,cases[i].data,strlen(cases[i].data),&g)==ASTER_INVALID);
        CHECK(g.count==cases[i].kept);CHECK(g.error_offset<=strlen(cases[i].data));svg_geometry_free(&g);
    }
    const char nul[]={'M','0',' ','0',0,'L','1',' ','1'};SvgGeometry g;
    CHECK(svg_path_parse(a,nul,sizeof(nul),&g)==ASTER_INVALID);CHECK(g.count==1);svg_geometry_free(&g);
    g=parse(a,"M0e99999999999999999 1e-999999999999999 L0 0");CHECK(g.count==2);svg_geometry_free(&g);
    CHECK(svg_path_parse(a,"",SVG_ATTRIBUTE_BYTE_LIMIT+1,&g)==ASTER_LIMIT);CHECK(!g.commands);
    CHECK(svg_path_parse(a,"M3e38 0l3e38 0",14,&g)==ASTER_LIMIT);CHECK(!g.commands);
}
static void arcs(Aster *a)
{
    SvgGeometry g=parse(a,"M10 0A10 10 0 0 1 0 10");CHECK(g.count==3);
    NEAR(g.commands[2].p[4],0);NEAR(g.commands[2].p[5],10);SvgBounds b=svg_geometry_bounds(&g);
    NEAR(b.x,0);NEAR(b.y,0);NEAR(b.width,10);NEAR(b.height,10);svg_geometry_free(&g);
    g=parse(a,"M-10 0A1 1 0 0 1 10 0");CHECK(g.count==5);b=svg_geometry_bounds(&g);
    NEAR(b.x,-10);NEAR(b.y,-10);NEAR(b.width,20);NEAR(b.height,10);svg_geometry_free(&g);
    g=parse(a,"M-10 0A-1 -1 0 0 0 10 0");b=svg_geometry_bounds(&g);NEAR(b.y,0);NEAR(b.height,10);svg_geometry_free(&g);
    g=parse(a,"M10 0A10 10 0 1 1 0 10");CHECK(g.count==7);b=svg_geometry_bounds(&g);NEAR(b.width,20);NEAR(b.height,20);svg_geometry_free(&g);
    g=parse(a,"M0 0a0 10 45 0110 10a10 10 0 00-10-10");CHECK(g.commands[1].op==ASTER_LINE);NEAR(g.commands[1].p[0],10);NEAR(g.commands[g.count-1].p[4],0);svg_geometry_free(&g);
    g=parse(a,"M0 0 C1 2 3 4 5 6 A10 10 0 0 0 5 6 S9 10 11 12");CHECK(g.count==3);
    NEAR(g.commands[2].p[0],5);NEAR(g.commands[2].p[1],6);svg_geometry_free(&g);
    /* A full ellipse rotated by 30 degrees; analytic extrema independent of
     * the endpoint-to-center algorithm under test. */
    g=parse(a,"M17.32050807568877 10 A20 10 30 0 1 -17.32050807568877 -10 A20 10 30 0 1 17.32050807568877 10Z");
    b=svg_geometry_bounds(&g);CHECK(fabs(b.width-2*sqrt(325))<.0003);CHECK(fabs(b.height-2*sqrt(175))<.0003);svg_geometry_free(&g);
    /* Independent analytic half-ellipse extents after mandatory radius repair.
     * The browser witnesses approximate this same arc with different cubics. */
    g=parse(a,"M20 56A2 1 25 0 1 108 56Z");b=svg_geometry_bounds(&g);
    double phi=25*3.14159265358979323846/180,cs=cos(phi),sn=sin(phi),scale=hypot(44*cs/2,44*sn);
    double left=64-hypot(2*scale*cs,scale*sn),top=56-hypot(2*scale*sn,scale*cs);
    CHECK(fabs(b.x-left)<.0003);CHECK(fabs(b.y-top)<.0003);
    CHECK(fabs(b.width-(108-left))<.0003);CHECK(fabs(b.height-(56-top))<.0003);svg_geometry_free(&g);
}
static void transforms(void)
{
    SvgMatrix m;const char *text="translate(10 20) rotate(90) scale(2,3)";
    OK(svg_transform_parse(text,strlen(text),&m));NEAR(m.a,0);NEAR(m.b,2);NEAR(m.c,-3);NEAR(m.e,10);NEAR(m.f,20);
    text="rotate(90,10,20)";OK(svg_transform_parse(text,strlen(text),&m));NEAR(m.e,30);NEAR(m.f,10);
    text="skewX(45)skewY(45)";OK(svg_transform_parse(text,strlen(text),&m));NEAR(m.a,2);NEAR(m.b,1);NEAR(m.c,1);
    text="matrix(1 2 3 4 5 6),translate(2)";OK(svg_transform_parse(text,strlen(text),&m));NEAR(m.e,7);NEAR(m.f,10);
    const char *bad[]={"translate()","matrix(1 2)","rotate(1 2)","translate(1-2)","translate(1,)","scale(2),","Translate(2)","translate(1px)","none","translate(1) junk"};
    for(size_t i=0;i<sizeof(bad)/sizeof(*bad);++i){CHECK(svg_transform_parse(bad[i],strlen(bad[i]),&m)==ASTER_INVALID);NEAR(m.a,1);NEAR(m.e,0);}
    text="scale(1e30)scale(1e30)";CHECK(svg_transform_parse(text,strlen(text),&m)==ASTER_LIMIT);NEAR(m.a,1);
    double box[4];text="10,20 100,50";OK(svg_viewbox_parse(text,strlen(text),box));
    OK(svg_viewbox_matrix(box,300,300,"",0,&m));NEAR(m.a,3);NEAR(m.d,3);NEAR(m.e,-30);NEAR(m.f,15);
    text="xMaxYMax slice";OK(svg_viewbox_matrix(box,300,300,text,strlen(text),&m));NEAR(m.a,6);NEAR(m.e,-360);NEAR(m.f,-120);
    text="none";OK(svg_viewbox_matrix(box,300,300,text,strlen(text),&m));NEAR(m.a,3);NEAR(m.d,6);NEAR(m.f,-120);
    text="defer xMinYMin meet";OK(svg_viewbox_matrix(box,300,300,text,strlen(text),&m));NEAR(m.e,-30);NEAR(m.f,-60);
    CHECK(svg_viewbox_matrix(box,300,300,"xmidYmid",8,&m)==ASTER_INVALID);
    CHECK(svg_viewbox_parse("0 0 -1 2",8,box)==ASTER_INVALID);CHECK(svg_viewbox_parse("0 0 1 2,",8,box)==ASTER_INVALID);
    OK(svg_viewbox_parse("0 0 0 10",8,box));OK(svg_viewbox_matrix(box,100,100,NULL,0,&m));NEAR(m.a,0);NEAR(m.d,0);
}
static void shapes(Aster *a)
{
    SvgGeometry g;OK(svg_geometry_rect(a,10,20,100,50,80,80,&g));SvgBounds b=svg_geometry_bounds(&g);
    NEAR(b.x,10);NEAR(b.y,20);NEAR(b.width,100);NEAR(b.height,50);CHECK(g.count==14);svg_geometry_free(&g);
    OK(svg_geometry_rect(a,0,0,10,10,0,2,&g));CHECK(g.count==6);svg_geometry_free(&g);
    OK(svg_geometry_ellipse(a,50,60,20,10,&g));b=svg_geometry_bounds(&g);NEAR(b.x,30);NEAR(b.y,50);NEAR(b.width,40);NEAR(b.height,20);svg_geometry_free(&g);
    OK(svg_geometry_rect(a,0,0,0,10,0,0,&g));CHECK(!g.count);svg_geometry_free(&g);
    OK(svg_geometry_rect_path(a,10,20,0,30,12,12,&g));CHECK(g.count==6);
    b=svg_geometry_object_bounds(&g);CHECK(b.valid && b.x==10 && b.y==20 && b.width==0 && b.height==30);svg_geometry_free(&g);
    OK(svg_geometry_rect_path(a,10,20,30,0,12,12,&g));CHECK(g.count==6);
    b=svg_geometry_object_bounds(&g);CHECK(b.valid && b.x==10 && b.y==20 && b.width==30 && b.height==0);svg_geometry_free(&g);
    CHECK(svg_geometry_rect_path(a,0,0,-1,30,0,0,&g)==ASTER_INVALID);CHECK(!g.count);svg_geometry_free(&g);
    CHECK(svg_geometry_ellipse(a,0,0,-1,10,&g)==ASTER_INVALID);svg_geometry_free(&g);
    const char *p="0,0 10,0 10,10 0,10";OK(svg_geometry_points(a,p,strlen(p),true,&g));CHECK(g.count==5);svg_geometry_free(&g);
    p="0,0 10,0 10";CHECK(svg_geometry_points(a,p,strlen(p),true,&g)==ASTER_INVALID);CHECK(g.count==3);svg_geometry_free(&g);
    g=parse(a,"M-100-100 M0 0 C0 100 100 100 100 0 M1000 1000");b=svg_geometry_bounds(&g);
    NEAR(b.x,0);NEAR(b.y,0);NEAR(b.width,100);NEAR(b.height,75);svg_geometry_free(&g);
}
static void adversarial(Aster *a,TestMemory *m)
{
    const char *data="M1 2 3 4c5 6 7 8 9 10S2 4 6 8q9 8 7 6t1 2A10 30 45 0 1 90 25z";
    size_t base=aster_memory_stats(a).live_bytes;
    for(size_t i=0;i<strlen(data);++i){
        /* Exact-sized, nonterminated allocation makes ASan check boundaries. */
        char *bytes=malloc(i?i:1);CHECK(bytes);memcpy(bytes,data,i);SvgGeometry g;
        AsterStatus status=svg_path_parse(a,bytes,i,&g);CHECK(status==ASTER_OK || status==ASTER_INVALID);svg_geometry_free(&g);free(bytes);
    }
    uint32_t seed=0x5a718bc3;const char chars[]="MmLlHhVvCcSsQqTtAaZz0123456789eE.,-+ \t\r\n";
    for(unsigned i=0;i<20000;++i){
        char bytes[128];seed=seed*1664525u+1013904223u;size_t len=seed%sizeof(bytes);
        for(size_t j=0;j<len;++j){seed=seed*1664525u+1013904223u;bytes[j]=chars[(seed>>16)%(sizeof(chars)-1)];}
        SvgGeometry g;AsterStatus status=svg_path_parse(a,bytes,len,&g);CHECK(status==ASTER_OK || status==ASTER_INVALID || status==ASTER_LIMIT);
        if(status!=ASTER_LIMIT){CHECK(g.error_offset<=len);CHECK(g.count<=SVG_PATH_COMMAND_LIMIT);}
        svg_geometry_free(&g);CHECK(aster_memory_stats(a).live_bytes==base);
    }
    size_t n=SVG_PATH_COMMAND_LIMIT+1;char *large=malloc(n*5+1);CHECK(large);
    memcpy(large,"M0 0 ",5);for(size_t i=1;i<n;++i)memcpy(large+5*i,"L1 2 ",5);large[n*5]=0;
    SvgGeometry g;CHECK(svg_path_parse(a,large,n*5,&g)==ASTER_LIMIT);CHECK(!g.commands);
    size_t reached=0;
    for(size_t fail=1;fail<32;++fail){
        m->fail_at=m->calls+fail;AsterStatus status=svg_path_parse(a,large,5000*5,&g);
        bool injected=m->calls>=m->fail_at;m->fail_at=0;
        CHECK(status==(injected?ASTER_NOMEM:ASTER_OK));if(injected)CHECK(!g.commands && !g.count);
        svg_geometry_free(&g);CHECK(aster_memory_stats(a).live_bytes==base);
        if(!injected){reached=fail-1;break;}
    }
    free(large);CHECK(reached==10);printf("allocation_failures_recovered=%zu fuzz_inputs=20000\n",reached);
}
int main(void)
{
    TestMemory m={0};Aster *a=test_instance(&m);size_t base=aster_memory_stats(a).live_bytes;
    commands(a);errors(a);arcs(a);transforms();shapes(a);adversarial(a,&m);
    /* The scanner must ignore decimal-comma process locales. Skip unavailable
     * locales explicitly rather than claiming the host installed them. */
    const char *locale=setlocale(LC_NUMERIC,"de_DE.UTF-8");
    if(locale){SvgGeometry g=parse(a,"M1.5,2.5");NEAR(g.commands[0].p[0],1.5);NEAR(g.commands[0].p[1],2.5);svg_geometry_free(&g);}
    printf("locale=%s peak_bytes=%zu\n",locale?locale:"unavailable",aster_memory_stats(a).peak_bytes);setlocale(LC_NUMERIC,"C");
    CHECK(aster_memory_stats(a).live_bytes==base);OK(aster_destroy(a));CHECK(!m.bytes && !m.blocks);return 0;
}
