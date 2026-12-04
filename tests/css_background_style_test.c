/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "background.h"
#include "computed.h"
#include "computed_store.h"
#include "capabilities.h"
#include "serialize.h"
#include "block_internal.h"
#include "../src/dom/dom_internal.h"
#include "test_memory.h"
#include <math.h>
static CssComputed *initial;
static const CssComputeEnvironment env={.width=800,.height=480,.initial_font_size=16,.root_font_size=16};
static const CssNumericContext context={.font_size=20,.root_font_size=16,.ex=10,.ch=10,.cap=14,.ic=20,
    .line_height=24,.root_line_height=20,.viewport_width=800,.viewport_height=480,.percent_basis=1};
static CssSheet *sheet(Aster *a,const char *body,const char *base)
{
    CssSheet *s;OK(css_declarations_parse(a,body,strlen(body),&s));
    CHECK(html_buffer_append(a,&s->base,base,strlen(base)));CHECK(s->syntax.base==&s->base);return s;
}
static CssComputed *compute(Aster *a,const char *body,const char *base,const CssComputed *parent)
{
    CssSheet *s=sheet(a,body,base);CssCascade *c;OK(css_cascade_create(a,&c));
    OK(css_cascade_apply(c,CSS_ORIGIN_AUTHOR,&s->syntax,s->declarations,s->declaration_count,0,false));
    CssCascadeResult *r;OK(css_cascade_resolve(c,parent?parent->variables:NULL,&r));CssComputed *out;
    OK(css_computed_create(a,r,parent,initial,&env,&out));css_cascade_result_destroy(r);css_cascade_destroy(c);css_sheet_destroy(s);return out;
}
static void text(Aster *a,HtmlBuffer *actual,const char *expected)
{
    if(strcmp(html_string(actual),expected))fprintf(stderr,"want: %s\n got: %s\n",expected,html_string(actual));
    CHECK(!strcmp(html_string(actual),expected));html_buffer_free(a,actual);
}
static void serialized(const CssComputed *s,const char *name,const char *expected)
{
    HtmlBuffer b={0};OK(css_computed_serialize(s,(AsterStringView){name,strlen(name)},NULL,NULL,&b));text(s->owner,&b,expected);
}
static void grammar(Aster *a)
{
    const char *valid[]={"red","none","padding-box url(a.png) border-box left / contain fixed red",
        "url(a) top left / 2em repeat-x,linear-gradient(red,blue) right 10px bottom 20% / auto 10px space round content-box blue",
        "right -10px top / calc(10% + 2px) no-repeat local","center / cover","padding-box","red padding-box none border-box",
        "url(a) left top / 10px auto round space local border-box padding-box","top 10px left / 20px 40%","linear-gradient(red,blue"};
    const char *invalid[]={"","none,","red,none","none none","url(a) url(b)","red blue","left right","/ cover","left /",
        "left / 10px 20px 30px","auto","cover","left / -10px","repeat no-repeat repeat","fixed local","border-box padding-box content-box",
        "url(a), blue, none","top 10px","left none top","left / contain cover","repeat-x no-repeat","none,,none","left / 10px / 20px"};
    for(unsigned group=0;group<2;++group){const char *const *list=group?invalid:valid;size_t count=group?sizeof(invalid)/sizeof(*invalid):sizeof(valid)/sizeof(*valid);
        for(size_t i=0;i<count;++i){CssSyntax s={0};OK(css_tokenize(a,list[i],strlen(list[i]),false,&s));CssExpansion expansion;
            bool accepted=css_expand(CSS_BACKGROUND,&s,(CssRange){0,(uint32_t)s.count-1},&expansion);
            if(accepted!=!group)fprintf(stderr,"background grammar '%s' accepted=%d\n",list[i],accepted);CHECK(accepted==!group);
            if(accepted)CHECK(expansion.count==8);css_syntax_destroy(&s);}}
    CHECK(css_property_supported(CSS_BACKGROUND));
    for(CssProperty p=CSS_BACKGROUND_IMAGE;p<=CSS_BACKGROUND_CLIP;++p)CHECK(css_property_supported(p));
}
static void values(Aster *a)
{
    CssComputed *s=compute(a,"background:red","styles/a.css",NULL);
    serialized(s,"background","rgb(255, 0, 0) none repeat scroll 0% 0% / auto padding-box border-box");css_computed_destroy(s);
    s=compute(a,"font-size:20px;--bg:url(../art/a.png#part) right 10px bottom 20% / 2em auto no-repeat fixed content-box blue;background:var(--bg)","styles/theme.css",NULL);
    serialized(s,"background-image","url(\"file:///art/a.png#part\")");
    serialized(s,"background-position","calc(100% - 10px) 80%");serialized(s,"background-size","40px auto");
    serialized(s,"background","rgb(0, 0, 255) url(\"file:///art/a.png#part\") no-repeat fixed calc(100% - 10px) 80% / 40px auto content-box content-box");
    CssComputed *child=compute(a,"background:inherit;font-size:10px","other/b.css",s);css_computed_destroy(s);
    serialized(child,"background-size","40px auto");serialized(child,"background-image","url(\"file:///art/a.png#part\")");css_computed_destroy(child);
    s=compute(a,"--img:url(icon.png);background-image:var(--img)","definitions/base.css",NULL);
    child=compute(a,"background-image:var(--img)","using/theme.css",s);css_computed_destroy(s);
    serialized(child,"background-image","url(\"file:///using/icon.png\")");css_computed_destroy(child);
    s=compute(a,"background-image:url(a),url(b),url(c);background-repeat:no-repeat,space; background-size:30px; background-position:left top","theme.css",NULL);
    serialized(s,"background-size","30px auto, 30px auto, 30px auto");
    serialized(s,"background","url(\"file:///a\") no-repeat scroll 0% 0% / 30px auto padding-box border-box, url(\"file:///b\") space scroll 0% 0% / 30px auto padding-box border-box, rgba(0, 0, 0, 0) url(\"file:///c\") no-repeat scroll 0% 0% / 30px auto padding-box border-box");css_computed_destroy(s);
    s=compute(a,"background-image:url(../icons/a.png),url(''),url(ftp://host/x);background-size:auto auto; background-repeat:repeat no-repeat","https://example.test/themes/dark.css",NULL);
    serialized(s,"background-image","url(\"https://example.test/icons/a.png\"), url(\"\"), url(\"ftp://host/x\")");
    CHECK(s->values[CSS_BACKGROUND_IMAGE].data.background->images->items[1].resolution==ASTER_INVALID);
    CHECK(s->values[CSS_BACKGROUND_IMAGE].data.background->images->items[2].resolution!=ASTER_OK);
    serialized(s,"background-size","auto, auto, auto");serialized(s,"background-repeat","repeat-x, repeat-x, repeat-x");css_computed_destroy(s);
    s=compute(a,"background:red!important;background:url(a) blue;background-position:right bottom; background-size:cover","a.css",NULL);
    serialized(s,"background-color","rgb(255, 0, 0)");serialized(s,"background-image","none");serialized(s,"background-position","0% 0%");css_computed_destroy(s);
    s=compute(a,"background:url(a) blue;background:var(--absent)","a.css",NULL);
    serialized(s,"background-color","rgba(0, 0, 0, 0)");serialized(s,"background-image","none");css_computed_destroy(s);
    s=compute(a,"background:url(a) red;background:broken","a.css",NULL);
    serialized(s,"background-image","url(\"file:///a\")");serialized(s,"background-color","rgb(255, 0, 0)");css_computed_destroy(s);
}
static AsterStatus specified(Aster *a,const char *source,HtmlBuffer *out)
{
    CssSyntax s={0};AsterStatus status=css_tokenize(a,source,strlen(source),false,&s);CssExpansion e;HtmlBuffer parts[8]={0};
    if(status==ASTER_OK&&!css_expand(CSS_BACKGROUND,&s,(CssRange){0,(uint32_t)s.count-1},&e))status=ASTER_INVALID;
    for(unsigned i=0;i<8&&status==ASTER_OK;++i){CssAssignment *v=e.entries+i;
        if(v->literal)status=html_buffer_append(a,parts+i,v->literal,strlen(v->literal))?ASTER_OK:ASTER_NOMEM;
        else if(i<7)status=css_background_specified(a,&s,v,parts+i);
        else status=css_serialize_tokens(a,&s,v->value,true,false,parts+i);}
    if(status==ASTER_OK)status=css_background_join(a,parts,false,out);
    for(unsigned i=0;i<8;++i)html_buffer_free(a,parts+i);css_syntax_destroy(&s);return status;
}
static void serialization(Aster *a)
{
    const char *cases[][2]={{"yellow","yellow"},{"no-repeat url(/favicon.ico)","url(\"/favicon.ico\") no-repeat"},
        {"padding-box border-box","none"},{"url(a) 0% 0% / 10rem","url(\"a\") 0% 0% / 10rem auto"},
        {"none top left / 2em repeat no-repeat blue","left top / 2em auto repeat-x blue"},
        {"padding-box url(a) border-box left / contain fixed red","url(\"a\") left center / contain fixed red"},
        {"url(a) top left no-repeat, url(b) center / 100% 100% no-repeat, url(c) white","url(\"a\") left top no-repeat, url(\"b\") center center / 100% 100% no-repeat, url(\"c\") white"},
        {"top 10px left / auto auto content-box","left top 10px content-box"},{"top left 10px","left 10px top"},
        {"center left 10px","left 10px center"},{"bottom 2em right 10px","right 10px bottom 2em"},
        {"0 / 0","0px center / 0px auto"},{"top","center top"}};
    for(size_t i=0;i<sizeof(cases)/sizeof(*cases);++i){HtmlBuffer out={0};OK(specified(a,cases[i][0],&out));text(a,&out,cases[i][1]);}
}
static void interning(Aster *a)
{
    const char *body="background:radial-gradient(calc(20% + 2px) 10px at right calc(10% + 2px) bottom 3px,currentcolor,blue) left / calc(10% + 2px) 30px; color:red";
    CssComputed *x=compute(a,body,"a.css",NULL),*y=compute(a,body,"b.css",NULL);CssValuePool pool={0};
    CHECK(css_background_equal(x->values[CSS_BACKGROUND_IMAGE].data.background,y->values[CSS_BACKGROUND_IMAGE].data.background));
    css_computed_intern(x,&pool);css_computed_intern(y,&pool);CHECK(x->value_block==y->value_block&&pool.count==1);
    css_computed_destroy(x);css_computed_destroy(y);CHECK(!pool.count);
    x=compute(a,"background-image:url(a.png)","a/one.css",NULL);y=compute(a,"background-image:url(a.png)","b/two.css",NULL);
    css_computed_intern(x,&pool);css_computed_intern(y,&pool);CHECK(x->value_block!=y->value_block&&pool.count==2);
    css_computed_destroy(x);css_computed_destroy(y);CHECK(!pool.count);css_value_pool_clear(&pool);
}
static void sources(Aster *a)
{
    AsterDocument *d;OK(aster_document_create(a,&d));
    CHECK(html_buffer_append(a,&d->source_path,"pages/home.html",15));
    CssSyntax s={0};OK(css_tokenize(a,"url(icon.png)",13,false,&s));CssBackgroundList *list=NULL;
    OK(css_background_compute(a,CSS_BACKGROUND_IMAGE,false,&s,(CssRange){0,(uint32_t)s.count-1},&context,d->root,&list));
    CHECK(!strcmp(html_string(&list->images->items[0].resolved),"file:///pages/icon.png"));
    css_syntax_destroy(&s);OK(aster_document_destroy(d));HtmlBuffer out={0};OK(css_background_serialize(list,NULL,&out));
    text(a,&out,"url(\"file:///pages/icon.png\")");css_background_release(list);
    CssSheet *definition=sheet(a,"--icon:url(icons/a.png)","definitions/tokens.css");
    CssSheet *consumer=sheet(a,"background:var(--icon) red","screens/theme.css");CssCascade *c;OK(css_cascade_create(a,&c));
    for(unsigned i=0;i<2;++i){CssSheet *v=i?consumer:definition;
        OK(css_cascade_apply(c,CSS_ORIGIN_AUTHOR,&v->syntax,v->declarations,v->declaration_count,0,false));}
    CssCascadeResult *r;OK(css_cascade_resolve(c,NULL,&r));CssComputed *style;OK(css_computed_create(a,r,NULL,initial,&env,&style));
    css_cascade_result_destroy(r);css_cascade_destroy(c);css_sheet_destroy(definition);css_sheet_destroy(consumer);
    serialized(style,"background-image","url(\"file:///screens/icons/a.png\")");css_computed_destroy(style);
    /* The author shorthand changes the color and the following longhand uses the sheet base. */
    consumer=sheet(a,"background-color:green;background:red;background-image:url(a)","theme.css");
    OK(css_cascade_create(a,&c));css_cascade_require_supported(c);
    OK(css_cascade_apply(c,CSS_ORIGIN_AUTHOR,&consumer->syntax,consumer->declarations,consumer->declaration_count,0,false));
    OK(css_cascade_resolve(c,NULL,&r));OK(css_computed_create(a,r,NULL,initial,&env,&style));
    serialized(style,"background-color","rgb(255, 0, 0)");serialized(style,"background-image","url(\"file:///a\")");
    css_computed_destroy(style);css_cascade_result_destroy(r);css_cascade_destroy(c);css_sheet_destroy(consumer);
}
static void style_failures(Aster *a,TestMemory *m)
{
    CssSheet *s=sheet(a,"background:url(a),radial-gradient(calc(20% + 1em) 30px at right calc(10% + 2px) bottom 20%,currentcolor,blue) left / calc(40% + 1em);color:red","css/style.css");
    CssCascade *c;OK(css_cascade_create(a,&c));OK(css_cascade_apply(c,CSS_ORIGIN_AUTHOR,&s->syntax,s->declarations,s->declaration_count,0,false));
    CssCascadeResult *r;OK(css_cascade_resolve(c,NULL,&r));size_t stable=m->bytes;
    for(unsigned kind=0;kind<2;++kind){size_t positions=0;
        for(size_t fail=0;fail<=positions+1;++fail){size_t start=m->calls;m->fail_at=fail?start+fail:0;CssComputed *style=NULL;
            AsterStatus status=css_computed_create(a,kind?r:NULL,NULL,kind?initial:NULL,&env,&style);
            if(!fail)positions=m->calls-start;bool injected=fail&&m->calls>=m->fail_at;m->fail_at=0;
            if(status!=(injected?ASTER_NOMEM:ASTER_OK))fprintf(stderr,"style kind=%u fail=%zu/%zu status=%d\n",kind,fail,positions,status);
            CHECK(status==(injected?ASTER_NOMEM:ASTER_OK));if(injected)CHECK(!style);css_computed_destroy(style);CHECK(m->bytes==stable);}
        printf("background %s style OOM positions=%zu\n",kind?"computed":"initial",positions);}
    css_cascade_result_destroy(r);css_cascade_destroy(c);css_sheet_destroy(s);
}
static void authored_math(Aster *a,TestMemory *m)
{
    const char *cases[]={"calc(1px + 2em + 3px + 20%)","calc(3 * (2em + 10%) - (1px + 2px))",
        "min(1em + 2px, 30%)","max(2vw, 3em)","clamp(1em, 2em, 3em)",
        "clamp(10%, calc(2em + 30px), 80%)","calc(1em / 2px * 3px)","calc(1em * 2px / 3px)",
        "calc(2px / 1em * 3em)","calc(1em - 1em + 1px)","calc(1in + 2px + 2em)",
        "calc(1px / 0)","calc(1em / 0)","calc(0px / 0)","calc(-2 * (1em + 20%))",
        "calc(1EM + 2em + 1rem)","calc(2em * 3)","calc(1em + 2ex + 3vh + 4%)"};
    size_t stable=m->bytes;
    for(size_t k=0;k<sizeof(cases)/sizeof(*cases);++k){CssSyntax source={0},copy={0};HtmlBuffer out={0};
        OK(css_tokenize(a,cases[k],strlen(cases[k]),false,&source));CssRange range={0,(uint32_t)source.count-1};
        OK(css_numeric_specified(a,&source,range,CSS_LENGTH_VALUE,true,&out));
        OK(css_tokenize(a,html_string(&out),out.length,false,&copy));
        for(unsigned font=0;font<3;++font)for(unsigned basis=0;basis<4;++basis){CssNumericContext c=context;c.font_size=7+13*font;c.ex=3+7*font;c.root_font_size=11+font;c.viewport_height=237+21*font;c.percent_basis=(double)basis*103-100;
            CssNumeric x,y;CHECK(css_numeric(&source,range,CSS_LENGTH_VALUE,true,&c,&x));
            CHECK(css_numeric(&copy,(CssRange){0,(uint32_t)copy.count-1},CSS_LENGTH_VALUE,true,&c,&y));
            bool same=isnan(x.value)?isnan(y.value):isinf(x.value)?x.value==y.value:fabs(x.value-y.value)<=1e-10*fmax(1,fabs(x.value));
            if(!same)fprintf(stderr,"authored math changed %s => %s (%g/%g)\n",cases[k],html_string(&out),x.value,y.value);CHECK(same);}
        css_syntax_destroy(&copy);html_buffer_free(a,&out);
        size_t held=m->bytes,positions=0;
        for(size_t fail=0;fail<=positions+1;++fail){size_t start=m->calls;m->fail_at=fail?start+fail:0;
            AsterStatus status=css_numeric_specified(a,&source,range,CSS_LENGTH_VALUE,true,&out);
            if(!fail)positions=m->calls-start;bool injected=fail&&m->calls>=m->fail_at;m->fail_at=0;
            CHECK(status==(injected?ASTER_NOMEM:ASTER_OK));html_buffer_free(a,&out);CHECK(m->bytes==held);}
        printf("authored math %zu OOM positions=%zu\n",k,positions);css_syntax_destroy(&source);CHECK(m->bytes==stable);
    }
    CssComputed *s=compute(a,"background-image:url(a);background-size:10px,20px,30px","a.css",NULL);
    serialized(s,"background-size","10px auto");
    CssComputed *child=compute(a,"background:inherit;background-image:url(a),url(b),url(c)","b.css",s);css_computed_destroy(s);
    serialized(child,"background-size","10px auto, 20px auto, 30px auto");css_computed_destroy(child);CHECK(m->bytes==stable);
}
static void failures(Aster *a,TestMemory *m)
{
    const char *source="url(../a.png#icon) right calc(20% + 2px) bottom 3em / calc(30% + 2px) 4em round space content-box, radial-gradient(circle at left, currentcolor,20%,blue) center / cover red";
    CssSyntax s={0};OK(css_tokenize(a,source,strlen(source),false,&s));HtmlBuffer base={0};CHECK(html_buffer_append(a,&base,"css/theme.css",13));s.base=&base;
    size_t stable=m->bytes,positions=0;
    for(size_t fail=0;fail<=positions+1;++fail){size_t start=m->calls;m->fail_at=fail?start+fail:0;AsterStatus status=ASTER_OK;HtmlBuffer parts[8]={0},joined={0};
        for(CssProperty p=CSS_BACKGROUND_IMAGE;p<=CSS_BACKGROUND_CLIP&&status==ASTER_OK;++p){CssBackgroundList *list=NULL;
            status=css_background_compute(a,p,true,&s,(CssRange){0,(uint32_t)s.count-1},&context,NULL,&list);
            if(status==ASTER_OK)status=css_background_serialize(list,NULL,parts+(p-CSS_BACKGROUND_IMAGE));css_background_release(list);}
        if(status==ASTER_OK&&!html_buffer_append(a,parts+7,"red",3))status=ASTER_NOMEM;
        if(status==ASTER_OK)status=css_background_join(a,parts,true,&joined);
        if(!fail)positions=m->calls-start;bool injected=fail&&m->calls>=m->fail_at;m->fail_at=0;
        if(status!=(injected?ASTER_NOMEM:ASTER_OK))fprintf(stderr,"background fail=%zu/%zu status=%d injected=%d\n",fail,positions,status,injected);
        CHECK(status==(injected?ASTER_NOMEM:ASTER_OK));for(unsigned i=0;i<8;++i)html_buffer_free(a,parts+i);html_buffer_free(a,&joined);CHECK(m->bytes==stable);}
    printf("background computed/URL/serialization OOM positions=%zu\n",positions);
    css_syntax_destroy(&s);html_buffer_free(a,&base);stable=m->bytes;positions=0;
    for(size_t fail=0;fail<=positions+1;++fail){size_t start=m->calls;m->fail_at=fail?start+fail:0;HtmlBuffer out={0};AsterStatus status=specified(a,source,&out);
        if(!fail)positions=m->calls-start;bool injected=fail&&m->calls>=m->fail_at;m->fail_at=0;CHECK(status==(injected?ASTER_NOMEM:ASTER_OK));html_buffer_free(a,&out);CHECK(m->bytes==stable);}
    printf("background specified/shorthand OOM positions=%zu\n",positions);
}
/* Native compiler probe for specified and computed serialization. */
static void json_string(const char *s)
{
    putchar('"');for(const unsigned char *p=(const unsigned char *)s;*p;++p){
        if(*p=='"'||*p=='\\')putchar('\\');
        if(*p<32)printf("\\u%04x",*p);else putchar(*p);}putchar('"');
}
static void probe(Aster *a,const char *source)
{
    CssSheet *s=sheet(a,source,"https://aster.invalid/css/base.css");
    CssValueArena arena={.syntax=s->syntax};CssBlockEntry entries[8]={0};bool present[8]={0};
    CssDeclarationBlock block={.owner=a};HtmlBuffer parts[8]={0},joined={0};bool complete=true;
    for(size_t i=0;i<s->declaration_count;++i){const CssDeclaration *d=s->declarations+i;CssExpansion e;
        if(!css_expand(css_property_find(css_text(&s->syntax,d->name)),&s->syntax,d->value,&e))continue;
        for(size_t k=0;k<e.count;++k){CssProperty p=e.entries[k].property;unsigned at;
            if(css_background_property(p))at=p-CSS_BACKGROUND_IMAGE;else if(p==CSS_BACKGROUND_COLOR)at=7;else continue;
            if(present[at]&&entries[at].important&&!d->important)continue;present[at]=true;
            entries[at]=(CssBlockEntry){.arena=&arena,.assignment=e.entries[k],.important=d->important};}}
    CssComputed *computed=compute(a,source,"https://aster.invalid/css/base.css",NULL);
    fputs("{\"specified\":{",stdout);
    for(unsigned i=0;i<8;++i){CssProperty p=i==7?CSS_BACKGROUND_COLOR:CSS_BACKGROUND_IMAGE+i;
        if(i)putchar(',');json_string(css_property_name(p));putchar(':');
        if(present[i])OK(css_entry_serialize(&block,entries+i,false,parts+i));json_string(html_string(parts+i));
        complete&=present[i]&&entries[i].important==entries[0].important&&!entries[i].assignment.pending;}
    if(complete)OK(css_background_join(a,parts,false,&joined));fputs(",\"background\":",stdout);json_string(html_string(&joined));
    fputs("},\"computed\":{",stdout);
    for(unsigned i=0;i<9;++i){CssProperty p=i==8?CSS_BACKGROUND:i==7?CSS_BACKGROUND_COLOR:CSS_BACKGROUND_IMAGE+i;const char *name=css_property_name(p);HtmlBuffer b={0};
        OK(css_computed_serialize(computed,(AsterStringView){name,strlen(name)},NULL,NULL,&b));if(i)putchar(',');json_string(name);putchar(':');json_string(html_string(&b));html_buffer_free(a,&b);}
    puts("}}");for(unsigned i=0;i<8;++i)html_buffer_free(a,parts+i);html_buffer_free(a,&joined);css_computed_destroy(computed);css_sheet_destroy(s);
}
int main(int argc,char **argv)
{
    TestMemory m={0};Aster *a=test_instance(&m);OK(css_computed_create(a,NULL,NULL,NULL,&env,&initial));size_t stable=m.bytes;
    if(argc==2){probe(a,argv[1]);css_computed_destroy(initial);OK(aster_destroy(a));CHECK(!m.bytes&&!m.blocks);return 0;}CHECK(argc==1);
    grammar(a);serialization(a);sources(a);failures(a,&m);style_failures(a,&m);authored_math(a,&m);CHECK(m.bytes==stable);
    for(unsigned i=0;i<100;++i){values(a);interning(a);CHECK(m.bytes==stable);}
    css_computed_destroy(initial);OK(aster_destroy(a));CHECK(!m.bytes&&!m.blocks);
    puts("PASS background grammar, CSSOM, cascade, variable source URLs, interning, 100 lifecycle cycles and injected OOM");return 0;
}
