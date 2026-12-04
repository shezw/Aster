/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "path_hit.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"%s:%d: %s\n",__FILE__,__LINE__,#x);exit(1);}}while(0)
static void query(const AsterPathCommand *p,size_t n,AsterPathStyle s,double x,double y,bool f,bool t)
{
    bool fill=false,stroke=false;CHECK(aster_path_geometry_hit(p,n,&s,x,y,.001,&fill,&stroke)==ASTER_OK);
    if(fill!=f || stroke!=t)fprintf(stderr,"at %.9g,%.9g: fill=%d/%d stroke=%d/%d\n",x,y,fill,f,stroke,t);
    CHECK(fill==f && stroke==t);
}
static void units(void)
{
    AsterPathCommand rect[]={{ASTER_MOVE,{10,10}},{ASTER_LINE,{50,10}},{ASTER_LINE,{50,40}},{ASTER_LINE,{10,40}},{ASTER_CLOSE,{0}}};
    AsterPathStyle s={.stroke_width=10,.miter_limit=4};
    query(rect,5,s,30,25,true,false);query(rect,5,s,10,25,true,true);
    query(rect,5,s,6,6,false,true);s.join=ASTER_JOIN_BEVEL;query(rect,5,s,6,6,false,false);
    s.join=ASTER_JOIN_ROUND;query(rect,5,s,7,7,false,true);query(rect,5,s,6,6,false,false);
    s.join=ASTER_JOIN_MITER;s.miter_limit=1;query(rect,5,s,6,6,false,false);
    AsterPathCommand line[]={{ASTER_MOVE,{20,20}},{ASTER_LINE,{60,20}}};
    s=(AsterPathStyle){.stroke_width=10};query(line,2,s,17,20,false,false);
    s.cap=ASTER_CAP_ROUND;query(line,2,s,17,23,false,true);query(line,2,s,16,24,false,false);
    s.cap=ASTER_CAP_SQUARE;query(line,2,s,16,24,false,true);
    AsterPathCommand zero[]={{ASTER_MOVE,{20,30}},{ASTER_LINE,{20,30}},{ASTER_CLOSE,{0}}};
    s.cap=ASTER_CAP_ROUND;query(zero,3,s,23,33,false,true);query(zero,3,s,24,34,false,false);
    s.cap=ASTER_CAP_SQUARE;query(zero,3,s,24,34,false,true);
    AsterPathCommand curve[]={{ASTER_MOVE,{10,60}},{ASTER_CUBIC,{10,10,30,10,40,40}},{ASTER_LINE,{75,10}}};
    s=(AsterPathStyle){.stroke_width=10};query(curve,3,s,6,60,false,true);query(curve,3,s,6,61,false,false);
    AsterPathCommand loop[]={{ASTER_MOVE,{40,40}},{ASTER_CUBIC,{100,-30,-20,-30,40,40}}};
    query(loop,2,s,40,44,false,false);s.cap=ASTER_CAP_ROUND;query(loop,2,s,40,44,false,true);
    /* An open triangle is implicitly closed for fill only. */
    AsterPathCommand triangle[]={{ASTER_MOVE,{10,10}},{ASTER_LINE,{50,10}},{ASTER_LINE,{50,50}}};
    s=(AsterPathStyle){.stroke_width=2};query(triangle,3,s,30,20,true,false);query(triangle,3,s,29,30,false,false);
    bool f=true,t=true;
    CHECK(aster_path_geometry_hit(NULL,0,&s,0,0,.01,&f,&t)==ASTER_OK && !f && !t);
    CHECK(aster_path_geometry_hit(line,65537,&s,0,0,.01,&f,&t)==ASTER_LIMIT && !f && !t);
    CHECK(aster_path_geometry_hit(line,2,&s,NAN,0,.01,&f,&t)==ASTER_INVALID);
    CHECK(aster_path_geometry_hit(line,2,&s,0,0,0,&f,&t)==ASTER_INVALID);
    line[1].p[0]=INFINITY;CHECK(aster_path_geometry_hit(line,2,&s,0,0,.01,&f,&t)==ASTER_INVALID);
    AsterPathCommand huge[]={{ASTER_MOVE,{0,0}},{ASTER_CUBIC,{0,1e30f,1e30f,1e30f,1e30f,0}}};
    CHECK(aster_path_geometry_hit(huge,2,&s,0,0,1e-30,&f,&t)==ASTER_LIMIT && !f && !t);
    puts("PASS path fill rules, implicit closure, caps, joins, validation and bounded work");
}
/* Test-only text protocol, shared fixtures independently evaluated by browsers.
 * Buffers here belong to this executable, never to the runtime helper. */
static void oracle(void)
{
    unsigned cases;CHECK(scanf("%u",&cases)==1 && cases<1000);
    puts("[");
    for(unsigned k=0;k<cases;++k){unsigned count,points,cap,join,rule;double width,miter,tolerance;
        CHECK(scanf("%u %u %u %u %u %lf %lf %lf",&count,&points,&cap,&join,&rule,&width,&miter,&tolerance)==8);
        CHECK(count<=65536 && points<=100000);
        AsterPathCommand *commands=calloc(count?count:1,sizeof(*commands));CHECK(commands);
        for(unsigned i=0;i<count;++i){unsigned op;CHECK(scanf("%u",&op)==1);commands[i].op=(AsterPathOp)op;
            for(unsigned j=0;j<6;++j)CHECK(scanf("%f",&commands[i].p[j])==1);}
        AsterPathStyle s={.stroke_width=(float)width,.miter_limit=(float)miter,.cap=(AsterLineCap)cap,.join=(AsterLineJoin)join,.rule=(AsterFillRule)rule};
        char *fill=malloc(points+1),*stroke=malloc(points+1);CHECK(fill && stroke);
        for(unsigned i=0;i<points;++i){double x,y;bool f,t;CHECK(scanf("%lf %lf",&x,&y)==2);
            AsterStatus status=aster_path_geometry_hit(commands,count,&s,x,y,tolerance,&f,&t);
            if(status!=ASTER_OK)fprintf(stderr,"case=%u point=%u status=%d\n",k,i,status);
            CHECK(status==ASTER_OK);fill[i]=f?'1':'0';stroke[i]=t?'1':'0';}
        fill[points]=stroke[points]=0;printf("%s{\"fill\":\"%s\",\"stroke\":\"%s\"}",k?",\n":"",fill,stroke);
        free(fill);free(stroke);free(commands);
    }
    puts("\n]");
}
int main(int argc,char **argv)
{
    if(argc==2 && !strcmp(argv[1],"--oracle"))oracle();else{CHECK(argc==1);units();}return 0;
}
