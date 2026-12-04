/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "background_geometry.h"
#include "test_memory.h"
#include <math.h>
static const CssNumericContext context={.font_size=20,.root_font_size=16,.ex=10,.ch=10,.cap=14,.ic=20,.line_height=24,.root_line_height=20,.viewport_width=800,.viewport_height=480,.percent_basis=1};
static CssRange tokenize(Aster *a,const char *text,CssSyntax *s)
{OK(css_tokenize(a,text,strlen(text),false,s));return (CssRange){0,(uint32_t)s->count-1};}
static CssBackgroundGeometry resolve(Aster *a,const char *size,const char *position,const char *repeat,CssImageDimensions image)
{
    CssSyntax s={0},p={0},r={0};CssRange sr=tokenize(a,size,&s),pr=tokenize(a,position,&p),rr=tokenize(a,repeat,&r);
    CssBackgroundSize z;CssPosition q;uint8_t repetition[2];CssBackgroundGeometry g;
    OK(css_background_size_parse(a,&s,sr,&context,&z));OK(css_position_parse(a,&p,pr,&context,&q));CHECK(css_background_repeat_parse(&r,rr,repetition));
    OK(css_background_geometry(&z,&q,repetition,image,160,100,&g));css_background_size_clear(&z);css_position_clear(&q);
    css_syntax_destroy(&s);css_syntax_destroy(&p);css_syntax_destroy(&r);return g;
}
static void near(double actual,double expected)
{if(fabs(actual-expected)>1e-8)fprintf(stderr,"background geometry %g expected %g\n",actual,expected);CHECK(fabs(actual-expected)<1e-8);}
static void sizes(Aster *a)
{
    const struct {const char *size;CssImageDimensions image;double width,height;} cases[]={
        {"auto",{40,20,2},40,20},{"contain",{40,20,2},160,80},{"cover",{40,20,2},200,100},
        {"50% auto",{40,20,2},80,40},{"auto 50%",{40,20,2},100,50},{"30px 40px",{40,20,2},30,40},
        {"auto",{NAN,NAN,0},160,100},{"contain",{NAN,NAN,0},160,100},{"cover",{NAN,NAN,0},160,100},
        {"30px",{NAN,NAN,0},30,100},{"auto 30px",{NAN,NAN,0},160,30},
        {"auto",{NAN,NAN,2},160,80},{"auto",{30,NAN,2},30,15},{"auto",{NAN,30,2},60,30},
        {"auto",{30,NAN,0},30,100},{"auto",{NAN,30,0},160,30},{"auto",{0,20,0},0,20},
        {"calc(10% + 2em) min(50%, 30px)",{40,20,2},56,30},{"calc(-10px) auto",{40,20,2},0,0}};
    for(size_t i=0;i<sizeof(cases)/sizeof(*cases);++i){CssBackgroundGeometry g=resolve(a,cases[i].size,"center","no-repeat",cases[i].image);
        near(g.size[0],cases[i].width);near(g.size[1],cases[i].height);near(g.origin[0],(160-cases[i].width)/2);near(g.origin[1],(100-cases[i].height)/2);
        CHECK(!g.repeat[0]&&!g.repeat[1]);}
    CssBackgroundGeometry g=resolve(a,"200px 120px","right 10px bottom 25%","no-repeat",(CssImageDimensions){NAN,NAN,0});
    near(g.origin[0],-50);near(g.origin[1],-15);double p[2];CHECK(css_background_point(&g,0,0,p));near(p[0],50);near(p[1],15);
}
static void repetitions(Aster *a)
{
    CssImageDimensions natural={40,20,2};double p[2];CssBackgroundGeometry g=resolve(a,"30px 20px","center","space no-repeat",natural);
    near(g.origin[0],0);near(g.origin[1],40);near(g.step[0],32.5);
    CHECK(css_background_point(&g,1,41,p));near(p[0],1);near(p[1],1);
    CHECK(!css_background_point(&g,31,41,p));CHECK(!css_background_point(&g,-1,41,p));
    CHECK(css_background_point(&g,-31.5,41,p));near(p[0],1);
    CHECK(css_background_point(&g,163.5,41,p));near(p[0],1);
    CHECK(!css_background_point(&g,1,60,p));
    g=resolve(a,"90px 20px","right bottom","space no-repeat",natural);CHECK(!g.repeat[0]);near(g.origin[0],70);near(g.origin[1],80);
    g=resolve(a,"64px auto","center","round no-repeat",natural);near(g.size[0],160.0/3);near(g.size[1],80.0/3);near(g.origin[1],110.0/3);
    g=resolve(a,"64px auto","center","round round",natural);near(g.size[0],160.0/3);near(g.size[1],100.0/3);
    g=resolve(a,"64px 20px","center","round no-repeat",natural);near(g.size[1],20);
    g=resolve(a,"64px auto","center","round no-repeat",(CssImageDimensions){NAN,NAN,0});near(g.size[1],100);
    g=resolve(a,"40px 20px","left top","repeat-x",natural);CHECK(g.repeat[0]&&!g.repeat[1]);CHECK(css_background_point(&g,-1,10,p));near(p[0],39);
    g=resolve(a,"0px 20px","center","repeat",natural);CHECK(!css_background_point(&g,0,0,p));
    /* Extremely small tiles use constant storage and arithmetic, not a tile
     * count loop or a narrowing integer conversion. */
    g=resolve(a,"1e-200px 1e-200px","left top","space round",natural);CHECK(css_background_point(&g,1,1,p));
}
static void grammar(Aster *a)
{
    const char *valid[]={"auto","auto auto","20px","30% auto","cover","contain","calc(50% - 1em) 2px"};
    const char *invalid[]={"","cover auto","auto contain","-1px 20px","10px 20px 30px","none","10% / 20px"};
    for(unsigned group=0;group<2;++group){const char *const *list=group?invalid:valid;size_t n=group?sizeof(invalid)/sizeof(*invalid):sizeof(valid)/sizeof(*valid);
        for(size_t i=0;i<n;++i){CssSyntax s={0};CssRange r=tokenize(a,list[i],&s);CHECK((css_background_size_parse(NULL,&s,r,&context,NULL)==ASTER_OK)==!group);
            if(!group){CssBackgroundSize v;OK(css_background_size_parse(a,&s,r,&context,&v));HtmlBuffer text={0};OK(css_background_size_serialize(a,&v,&text));
                CssSyntax copy={0};CssRange cr=tokenize(a,html_string(&text),&copy);CssBackgroundSize q;OK(css_background_size_parse(a,&copy,cr,&context,&q));
                CHECK(v.mode==q.mode);for(unsigned k=0;k<2;++k){CHECK(v.automatic[k]==q.automatic[k]);if(!v.automatic[k])near(css_length_resolve(v.axis+k,100),css_length_resolve(q.axis+k,100));}
                css_background_size_clear(&q);css_syntax_destroy(&copy);html_buffer_free(a,&text);css_background_size_clear(&v);}
            css_syntax_destroy(&s);}
    }
    const char *repeats[]={"repeat-x","repeat-y","space round","no-repeat","round repeat","space space","repeat-x repeat","auto","round space round",""};
    for(unsigned i=0;i<sizeof(repeats)/sizeof(*repeats);++i){CssSyntax s={0};CssRange r=tokenize(a,repeats[i],&s);uint8_t v[2];CHECK(css_background_repeat_parse(&s,r,v)==(i<6));
        if(i<6){HtmlBuffer text={0};OK(css_background_repeat_serialize(a,v,&text));CssSyntax q={0};CssRange qr=tokenize(a,html_string(&text),&q);uint8_t w[2];CHECK(css_background_repeat_parse(&q,qr,w)&&!memcmp(v,w,2));css_syntax_destroy(&q);html_buffer_free(a,&text);}
        css_syntax_destroy(&s);}
}
static void failures(Aster *a,TestMemory *m)
{
    CssSyntax s={0};CssRange r=tokenize(a,"calc(20% + 3em) min(40%, 20px)",&s);size_t stable=m->bytes,positions=0;
    for(size_t fail=0;fail<=positions+1;++fail){size_t start=m->calls;m->fail_at=fail?start+fail:0;CssBackgroundSize z={0};HtmlBuffer text={0};
        AsterStatus status=css_background_size_parse(a,&s,r,&context,&z);if(status==ASTER_OK)status=css_background_size_serialize(a,&z,&text);
        if(!fail)positions=m->calls-start;bool injected=fail&&m->calls>=m->fail_at;m->fail_at=0;CHECK(status==(injected?ASTER_NOMEM:ASTER_OK));
        css_background_size_clear(&z);html_buffer_free(a,&text);CHECK(m->bytes==stable);}
    css_syntax_destroy(&s);printf("background size OOM positions=%zu\n",positions);
}
int main(void)
{
    TestMemory m={0};Aster *a=test_instance(&m);size_t base=m.bytes;sizes(a);repetitions(a);grammar(a);failures(a,&m);
    CHECK(m.bytes==base);OK(aster_destroy(a));CHECK(!m.bytes&&!m.blocks);puts("PASS background sizing/position/repeat/space/round and cleanup");return 0;
}
