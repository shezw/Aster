/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "easing.h"
#include "transform.h"
#include "test_memory.h"
#include <math.h>
static bool easing(Aster *a,const char *text,CssEasing *out)
{
    CssSyntax s={0};OK(css_tokenize(a,text,strlen(text),false,&s));
    bool valid=css_easing_parse(&s,(CssRange){0,(uint32_t)s.count-1},out);css_syntax_destroy(&s);return valid;
}
static CssTransformList *transform(Aster *a,const char *text)
{
    if(!strcmp(text,"none"))return NULL;
    CssSyntax s={0};OK(css_tokenize(a,text,strlen(text),false,&s));
    CssNumericContext c={.font_size=16,.root_font_size=16,.percent_basis=NAN};CssTransformList *out;
    OK(css_transform_compute(a,&s,(CssRange){0,(uint32_t)s.count-1},false,&c,&out));css_syntax_destroy(&s);return out;
}
static void near(double a,double b)
{ if(fabs(a-b)>1e-9)fprintf(stderr,"expected %.17g, got %.17g\n",b,a);CHECK(isfinite(a) && fabs(a-b)<1e-9); }
static void matrix(CssAffine a,CssAffine b)
{ near(a.a,b.a);near(a.b,b.b);near(a.c,b.c);near(a.d,b.d);near(a.e,b.e);near(a.f,b.f); }
static void sample(Aster *a,const char *from,const char *to,double t,double w,double h,CssAffine expected)
{
    CssTransformList *x=transform(a,from),*y=transform(a,to);
    matrix(css_transform_sample(x,y,t,w,h),expected);css_transform_release(x);css_transform_release(y);
}
static void easing_tests(Aster *a,TestMemory *memory)
{
    const char *invalid[]={"","none","ease linear","steps()","steps(0)","steps(-1)","steps(2.0)","steps(1, jump-none)",
        "steps(2, middle)","steps(2, end, start)","steps(2,)","steps(2 3)","steps(1px)","steps(20%)",
        "cubic-bezier(0,0,1)","cubic-bezier(-.1,0,1,1)","cubic-bezier(0,0,1.1,1)","cubic-bezier(0%,0,1,1)",
        "cubic-bezier(0,0,1,1,)","cubic-bezier(0 0 1 1)","linear(0,1)"};
    CssEasing e;
    for(size_t i=0;i<sizeof(invalid)/sizeof(*invalid);++i)CHECK(!easing(a,invalid[i],&e));
    const char *valid[][2]={{"LiNeAr","linear"},{"ease","ease"},{"ease-in","ease-in"},{"ease-out","ease-out"},
        {"ease-in-out","ease-in-out"},{"step-start","steps(1, start)"},{"step-end","steps(1)"},
        {"steps(4, jump-end)","steps(4)"},{"steps(4, jump-start)","steps(4, jump-start)"},
        {"steps(4, start)","steps(4, start)"},{"steps(4, jump-none)","steps(4, jump-none)"},
        {"steps(4, jump-both)","steps(4, jump-both)"},{"cubic-bezier(.2,-1,.8,2)","cubic-bezier(0.2, -1, 0.8, 2)"},
        {"steps(calc(2.5))","steps(3)"},{"steps(calc(-10), jump-none)","steps(2, jump-none)"},
        {"cubic-bezier(calc(-1),0,calc(2),1)","cubic-bezier(0, 0, 1, 1)"},
        {"steps(4","steps(4)"},{"cubic-bezier(0,0,1,1","cubic-bezier(0, 0, 1, 1)"}};
    for(size_t i=0;i<sizeof(valid)/sizeof(*valid);++i){
        CHECK(easing(a,valid[i][0],&e));HtmlBuffer out={0};OK(css_easing_serialize(a,&e,&out));CHECK(!strcmp(html_string(&out),valid[i][1]));html_buffer_free(a,&out);
    }
    CHECK(easing(a,"steps(4, start)",&e));near(css_easing_sample(&e,0,true),0);near(css_easing_sample(&e,0,false),.25);
    near(css_easing_sample(&e,.25,true),.25);near(css_easing_sample(&e,.25,false),.5);near(css_easing_sample(&e,1,false),1);
    near(css_easing_sample(&e,-.5,false),-.25);near(css_easing_sample(&e,1.5,false),1.75);
    CHECK(easing(a,"steps(4, end)",&e));near(css_easing_sample(&e,1,true),.75);near(css_easing_sample(&e,1,false),1);
    CHECK(easing(a,"steps(4, jump-none)",&e));near(css_easing_sample(&e,.5,false),2./3);near(css_easing_sample(&e,.5,true),1./3);
    CHECK(easing(a,"steps(4, jump-both)",&e));near(css_easing_sample(&e,0,false),.2);near(css_easing_sample(&e,1,true),.8);
    CHECK(easing(a,"steps(1000000000000000000000000000000000000000)",&e));near(css_easing_sample(&e,1e300,false)/1e300,1);
    CHECK(easing(a,"cubic-bezier(.25,.1,.25,1)",&e));near(css_easing_sample(&e,.5,false),.802403387584857);
    CHECK(easing(a,"cubic-bezier(1,0,0,1)",&e));near(css_easing_sample(&e,.5,false),.5);near(css_easing_sample(&e,.499,false),.4060059212579057);
    CHECK(easing(a,"cubic-bezier(.5,2,.5,-1)",&e));near(css_easing_sample(&e,-.5,false),-2);near(css_easing_sample(&e,1.5,false),3);
    CHECK(easing(a,"cubic-bezier(0,2,1,-1)",&e));near(css_easing_sample(&e,-1,false),1);near(css_easing_sample(&e,2,false),0);
    CHECK(easing(a,"cubic-bezier(0,0,0,1)",&e));near(css_easing_sample(&e,-1,false),0);
    CHECK(easing(a,"cubic-bezier(1,0,1,1)",&e));near(css_easing_sample(&e,2,false),1);
    size_t calls=memory->calls,bytes=memory->bytes;
    for(unsigned i=0;i<10000;++i)CHECK(isfinite(css_easing_sample(&e,i/9999.,false)));
    CHECK(memory->calls==calls && memory->bytes==bytes);
    puts("Easing: grammar, serialization, discontinuities, overshoot, 10000 allocation-free samples");
}
static void transform_tests(Aster *a,TestMemory *memory)
{
    double s=sqrt(.5);
    sample(a,"rotate(0deg)","rotate(360deg)",.25,100,50,(CssAffine){0,1,-1,0,0,0});
    sample(a,"none","rotate(720deg)",.25,100,50,(CssAffine){-1,0,0,-1,0,0});
    sample(a,"translateX(20px)","translateY(40px)",.5,100,50,(CssAffine){1,0,0,1,10,20});
    sample(a,"scaleX(2)","scaleY(4)",.5,100,50,(CssAffine){1.5,0,0,2.5,0,0});
    sample(a,"scale(2)","scale(4,6)",.5,100,50,(CssAffine){3,0,0,4,0,0});
    sample(a,"translate(10px)","translate(30px) rotate(180deg)",.5,100,50,(CssAffine){0,1,-1,0,20,0});
    sample(a,"translate(10%,20%)","translate(50%,60%)",.5,200,50,(CssAffine){1,0,0,1,60,20});
    sample(a,"translate(min(50%,30px),calc(10% + 1em))","translate(50%,60%)",.5,200,50,(CssAffine){1,0,0,1,65,25.5});
    sample(a,"skewX(0deg)","skewX(90deg)",.5,100,50,(CssAffine){1,0,1,1,0,0});
    sample(a,"matrix(1,0,0,1,0,0)","matrix(0,1,-1,0,40,60)",.5,100,50,(CssAffine){s,s,-s,s,20,30});
    sample(a,"rotate(0deg) scale(1)","rotate(360deg) translate(40px)",.25,100,50,(CssAffine){0,1,-1,0,0,10});
    sample(a,"scale(1)","scale(-1)",.5,100,50,(CssAffine){0,0,0,0,0,0});
    sample(a,"matrix(0,0,0,1,0,0)","translate(40px)",.49,100,50,(CssAffine){0,0,0,1,0,0});
    sample(a,"matrix(0,0,0,1,0,0)","translate(40px)",.5,100,50,(CssAffine){1,0,0,1,40,0});
    sample(a,"translate(20px) matrix(0,0,0,1,0,0)","translate(40px) rotate(90deg)",.25,100,50,(CssAffine){0,0,0,1,20,0});
    sample(a,"translate(10px)","translate(30px)",1.5,100,50,(CssAffine){1,0,0,1,40,0});
    CssTransformList *x=transform(a,"translate(calc(30% + 2em),20%) rotate(5deg)"),*y=transform(a,"translate(10px,50%) rotate(725deg) scale(3)");
    size_t calls=memory->calls,bytes=memory->bytes;
    for(unsigned i=0;i<10000;++i){CssAffine m=css_transform_sample(x,y,i/9999.,100+i%100,50);CHECK(isfinite(m.a));}
    CHECK(memory->calls==calls && memory->bytes==bytes);
    css_transform_release(x);css_transform_release(y);
    puts("Transforms: full turns, primitive conversion, padding, box-dependent math, singular fallback, 10000 allocation-free samples");
}
static void oom_tests(Aster *a,TestMemory *memory)
{
    const char *text="translate(calc(50% + 2em),min(20px,30%)) rotate(45deg)";CssSyntax s={0};
    OK(css_tokenize(a,text,strlen(text),false,&s));CssRange r={0,(uint32_t)s.count-1};
    CssNumericContext c={.font_size=16,.percent_basis=NAN};size_t baseline=memory->bytes,needed=0;
    for(size_t failure=0;;++failure){
        CssTransformList *list=NULL;size_t start=memory->calls;if(failure)memory->fail_at=start+failure;
        AsterStatus status=css_transform_compute(a,&s,r,false,&c,&list);memory->fail_at=0;
        if(!failure){CHECK(status==ASTER_OK);needed=memory->calls-start;}
        else CHECK(status==ASTER_NOMEM && !list);
        css_transform_release(list);CHECK(memory->bytes==baseline);if(failure==needed)break;
    }
    css_syntax_destroy(&s);
    CssEasing e;CHECK(easing(a,"cubic-bezier(.42,-2,.58,3)",&e));baseline=memory->bytes;
    for(size_t failure=0;;++failure){
        HtmlBuffer out={0};size_t start=memory->calls;if(failure)memory->fail_at=start+failure;
        AsterStatus status=css_easing_serialize(a,&e,&out);memory->fail_at=0;
        if(!failure){CHECK(status==ASTER_OK);needed=memory->calls-start;}else CHECK(status==ASTER_NOMEM);
        html_buffer_free(a,&out);CHECK(memory->bytes==baseline);if(failure==needed)break;
    }
    printf("Endpoint construction and easing serialization OOM cleanup verified; CssEasing=%zu bytes\n",sizeof(CssEasing));
}
static void capture_tests(Aster *a,TestMemory *memory)
{
    CssTransformList *x=transform(a,"rotate(0deg)"),*y=transform(a,"rotate(720deg)"),*z=transform(a,"rotate(1080deg)"),*snapshot=NULL;
    OK(css_transform_capture(a,x,y,.75,100,50,&snapshot));
    matrix(css_transform_sample(snapshot,z,.5,100,50),(CssAffine){0,1,-1,0,0,0});
    css_transform_release(x);css_transform_release(y);css_transform_release(z);css_transform_release(snapshot);
    x=transform(a,"translateX(min(50%,30px)) rotate(10deg)");y=transform(a,"translateX(50%) rotate(730deg)");
    OK(css_transform_capture(a,x,y,.5,100,50,&snapshot));
    for(unsigned i=0;i<100;++i)matrix(css_transform_matrix(snapshot,i*10,50),css_transform_sample(x,y,.5,i*10,50));
    size_t calls=memory->calls,bytes=memory->bytes;
    for(unsigned i=0;i<10000;++i)CHECK(isfinite(css_transform_matrix(snapshot,i%1000,50).e));
    CHECK(memory->calls==calls && memory->bytes==bytes);
    css_transform_release(snapshot);css_transform_release(x);css_transform_release(y);
    x=transform(a,"translate(calc(50% + 20px),20%)");y=transform(a,"translate(10px,50%)");
    OK(css_transform_capture(a,x,y,.5,100,50,&snapshot));
    matrix(css_transform_matrix(snapshot,200,100),(CssAffine){1,0,0,1,65,35});
    css_transform_release(x);css_transform_release(y);css_transform_release(snapshot);
    x=transform(a,"rotate(0deg)");y=transform(a,"translateX(100%)");
    OK(css_transform_capture(a,x,y,.5,100,50,&snapshot));
    matrix(css_transform_matrix(snapshot,200,50),(CssAffine){1,0,0,1,50,0});
    css_transform_release(x);css_transform_release(y);css_transform_release(snapshot);
    const char *pairs[][2]={{"none","translateX(10%) rotate(720deg)"},{"translateY(20%)","translateX(50%)"},
        {"scaleX(2)","scaleY(4)"},{"skew(10deg,20deg)","skew(30deg,40deg)"},
        {"translate(20px) matrix(0,0,0,1,0,0)","translate(40px) rotate(90deg)"},
        {"matrix(1,0,0,1,0,0)","matrix(0,1,-1,0,20,30)"},
        {"rotate(20deg) scale(2)","rotate(740deg) translateX(50%)"}};
    for(size_t i=0;i<sizeof(pairs)/sizeof(*pairs);++i){x=transform(a,pairs[i][0]);y=transform(a,pairs[i][1]);
        for(unsigned k=0;k<=6;++k){double t=(double)k/4-.25;
            OK(css_transform_capture(a,x,y,t,123,47,&snapshot));matrix(css_transform_matrix(snapshot,123,47),css_transform_sample(x,y,t,123,47));css_transform_release(snapshot);}
        css_transform_release(x);css_transform_release(y);}
    /* Reparse endpoints deliberately: equality must compare immutable math,
     * not pointer identity or its mutable evaluation cache. */
    size_t baseline=memory->bytes,stable=0,peak=0;snapshot=transform(a,"translateX(min(50%,30px)) rotate(10deg)");
    for(unsigned i=0;i<1000;++i){y=transform(a,i%2?"translateX(min(50%,30px)) rotate(10deg)":"translateX(max(25%,10px)) rotate(730deg)");
        CssTransformList *next=NULL;OK(css_transform_capture(a,snapshot,y,.37,100,50,&next));
        matrix(css_transform_matrix(next,100,50),css_transform_sample(snapshot,y,.37,100,50));
        css_transform_release(snapshot);css_transform_release(y);snapshot=next;
        if(i==10)stable=memory->bytes;if(i>10)CHECK(memory->bytes==stable);
        if(memory->bytes>peak)peak=memory->bytes;}
    css_transform_release(snapshot);CHECK(memory->bytes==baseline);
    printf("Interrupt snapshots: turns/percentages/matrix tails, 10000 allocation-free samples, 1000 reparsed interruptions stable at %zu bytes\n",peak-baseline);
    x=transform(a,"translate(min(50%,30px),calc(10% + 1px)) rotate(10deg)");
    y=transform(a,"translate(max(25%,10px),50%) rotate(730deg)");baseline=memory->bytes;size_t required=0;
    for(size_t fail=0;;++fail){size_t start=memory->calls;memory->fail_at=fail?start+fail:0;snapshot=NULL;
        AsterStatus status=css_transform_capture(a,x,y,.37,100,50,&snapshot);memory->fail_at=0;
        if(!fail){CHECK(status==ASTER_OK);required=memory->calls-start;}else CHECK(status==ASTER_NOMEM && !snapshot);
        css_transform_release(snapshot);CHECK(memory->bytes==baseline);if(fail==required)break;}
    size_t start=memory->calls;OK(css_transform_capture(a,x,y,0,100,50,&snapshot));CHECK(snapshot==x && memory->calls==start);css_transform_release(snapshot);
    CHECK(css_transform_capture(a,x,y,NAN,100,50,&snapshot)==ASTER_INVALID && !snapshot);
    css_transform_release(x);css_transform_release(y);printf("Capture allocation failures cleaned: %zu\n",required);
}
int main(int argc,char **argv)
{
    TestMemory memory={0};Aster *a=test_instance(&memory);
    if(argc==5 && !strcmp(argv[1],"easing")){
        CssEasing e;bool valid=easing(a,argv[2],&e);
        if(!valid)puts("null");else printf("%.17g\n",css_easing_sample(&e,strtod(argv[3],NULL),atoi(argv[4])!=0));
    }else if(argc==7 && !strcmp(argv[1],"transform")){
        CssTransformList *x=transform(a,argv[2]),*y=transform(a,argv[3]);
        CssAffine m=css_transform_sample(x,y,strtod(argv[4],NULL),strtod(argv[5],NULL),strtod(argv[6],NULL));
        printf("[%.17g,%.17g,%.17g,%.17g,%.17g,%.17g]\n",m.a,m.b,m.c,m.d,m.e,m.f);
        css_transform_release(x);css_transform_release(y);
    }else if(argc==11 && !strcmp(argv[1],"capture")){
        CssTransformList *x=transform(a,argv[2]),*y=transform(a,argv[3]),*z=transform(a,argv[5]),*snapshot=NULL;
        OK(css_transform_capture(a,x,y,strtod(argv[4],NULL),strtod(argv[7],NULL),strtod(argv[8],NULL),&snapshot));
        CssAffine m=css_transform_sample(snapshot,z,strtod(argv[6],NULL),strtod(argv[9],NULL),strtod(argv[10],NULL));
        printf("[%.17g,%.17g,%.17g,%.17g,%.17g,%.17g]\n",m.a,m.b,m.c,m.d,m.e,m.f);
        css_transform_release(x);css_transform_release(y);css_transform_release(z);css_transform_release(snapshot);
    }else{CHECK(argc==1);easing_tests(a,&memory);transform_tests(a,&memory);capture_tests(a,&memory);oom_tests(a,&memory);}
    aster_destroy(a);CHECK(memory.bytes==0 && memory.blocks==0);return 0;
}
