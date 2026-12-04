/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "declaration_block.h"
#include "serialize.h"
#include "test_memory.h"
static AsterStringView view(const char *s) { return (AsterStringView){s,strlen(s)}; }
static Aster *owner;
static void get(CssDeclarationBlock *b,const char *name,const char *want)
{
    HtmlBuffer text={0}; OK(css_block_value(b,view(name),&text));
    if (strcmp(html_string(&text),want)) { fprintf(stderr,"%s: expected [%s] got [%s]\n",name,want,html_string(&text)); exit(1); }
    html_buffer_free(owner,&text);
}
static void text(CssDeclarationBlock *b,const char *want)
{
    HtmlBuffer value={0}; OK(css_block_serialize(b,&value));
    if (strcmp(html_string(&value),want)) { fprintf(stderr,"cssText: expected [%s] got [%s]\n",want,html_string(&value)); exit(1); }
    html_buffer_free(owner,&value);
}
static void behavior(void)
{
    const char *source="color:RED!important;color:blue;margin:1px 2px 3px 2px;bogus:x;padding:bad;--theme: Blue /* preserved */;";
    CssDeclarationBlock *b; OK(css_block_parse(owner,source,strlen(source),&b)); CHECK(css_block_length(b)==6);
    get(b,"color","red"); get(b,"margin","1px 2px 3px"); get(b,"--theme","Blue /* preserved */");
    CHECK(css_block_priority(b,view("COLOR")) && !css_block_priority(b,view("margin")));
    text(b,"margin: 1px 2px 3px; --theme: Blue /* preserved */; color: red !important;");
    bool changed=false; OK(css_block_set(b,view("color"),view("blue"),false,&changed)); CHECK(changed);
    get(b,"color","blue"); CHECK(!css_block_priority(b,view("color")));
    OK(css_block_set(b,view("padding"),view("-1px"),false,&changed)); CHECK(!changed);
    CssDeclarationBlock *copy; OK(css_block_clone(b,&copy)); CHECK(css_block_remove(copy,view("margin")));
    get(copy,"margin-top",""); get(b,"margin-left","2px"); css_block_destroy(copy); css_block_destroy(b);
    source="--m:2px 4px;margin:var(--m);"; OK(css_block_parse(owner,source,strlen(source),&b));
    get(b,"margin","var(--m)"); get(b,"margin-top",""); text(b,"--m: 2px 4px; margin: var(--m);");
    OK(css_block_set(b,view("margin-left"),view("10px"),false,&changed));
    get(b,"margin",""); text(b,"--m: 2px 4px; margin-top: ; margin-right: ; margin-bottom: ; margin-left: 10px;");
    CssCascade *cascade; OK(css_cascade_create(owner,&cascade)); OK(css_block_apply(b,cascade,CSS_ORIGIN_AUTHOR,0,true));
    CssCascadeResult *r; OK(css_cascade_resolve(cascade,NULL,&r)); CssNumeric numeric; CssNumericContext context={0};
    CssCascadedValue *value=&r->values[CSS_MARGIN_TOP];
    CHECK(css_numeric(value->syntax,value->assignment.value,CSS_LENGTH_VALUE,false,&context,&numeric) && numeric.value==2);
    css_cascade_result_destroy(r); css_cascade_destroy(cascade);
    CHECK(css_block_remove(b,view("margin-top"))); CHECK(css_block_length(b)==4);
    text(b,"--m: 2px 4px; margin-right: ; margin-bottom: ; margin-left: 10px;"); css_block_destroy(b);
    source="all:initial;--x:one;direction:rtl"; OK(css_block_parse(owner,source,strlen(source),&b));
    get(b,"all","initial"); get(b,"--x","one"); get(b,"color","initial"); get(b,"direction","rtl");
    text(b,"all: initial; --x: one; direction: rtl;"); css_block_destroy(b);
    source="border:2px solid #ff0000;border-radius:10px 20px / 30px 40px;flex:1;gap:3px 3px;";
    OK(css_block_parse(owner,source,strlen(source),&b));
    get(b,"border","2px solid rgb(255, 0, 0)"); get(b,"border-radius","10px 20px / 30px 40px"); get(b,"flex","1 1 0%"); get(b,"gap","3px");
    css_block_destroy(b);
}
static void failures(TestMemory *memory)
{
    CssDeclarationBlock *b; OK(css_block_parse(owner,"color:red",9,&b)); size_t baseline=memory->bytes,required=0;
    for (size_t failure=0;;++failure) {
        CssDeclarationBlock *copy; OK(css_block_clone(b,&copy)); size_t start=memory->calls; if (failure) memory->fail_at=start+failure;
        bool changed=false; AsterStatus status=css_block_set(copy,view("all"),view("var(--reset,initial)"),true,&changed); memory->fail_at=0;
        if (!failure) { CHECK(status==ASTER_OK && changed); required=memory->calls-start; }
        if (status!=ASTER_OK) { CHECK(status==ASTER_NOMEM && !changed); text(copy,"color: red;"); }
        css_block_destroy(copy); CHECK(memory->bytes==baseline);
        if (failure==required) break;
    }
    printf("Declaration setter OOM positions atomic: %zu\n",required); css_block_destroy(b);
}
static void serialization(void)
{
    const char *parts[]={"name","--x","\\31 foo","@x","#1","#\\31 ","1","1.0",".5","1e3","9007199254740991",
        "1e309","1px","1\\65 3","20%","-","+",".","/","*","#","@","%","<!--","-->","foo()","url(a\\ b)","\"a\\a b\"",":"};
    size_t pairs=0;
    for (size_t i=0;i<sizeof(parts)/sizeof(*parts);++i) for (size_t j=0;j<sizeof(parts)/sizeof(*parts);++j) {
        char source[256]; int length=snprintf(source,sizeof(source),"%s/**/%s",parts[i],parts[j]); CHECK(length>0 && (size_t)length<sizeof(source));
        CssSyntax first,second; OK(css_tokenize(owner,source,(size_t)length,false,&first)); HtmlBuffer text={0};
        OK(css_serialize_tokens(owner,&first,(CssRange){0,(uint32_t)first.count-1},false,true,&text));
        OK(css_tokenize(owner,html_string(&text),text.length,false,&second));
        if (first.count!=second.count) { fprintf(stderr,"Token boundary [%s] => [%s]\n",source,html_string(&text)); exit(1); }
        for (size_t t=0;t<first.count;++t) {
            CssToken *a=&first.tokens[t],*b=&second.tokens[t];
            AsterStringView x=css_text(&first,a->text),y=css_text(&second,b->text);
            CHECK(a->kind==b->kind && a->flags==b->flags && a->number==b->number);
            CHECK(x.length==y.length && !memcmp(x.data,y.data,x.length));
        }
        html_buffer_free(owner,&text); css_syntax_destroy(&first); css_syntax_destroy(&second); ++pairs;
    }
    CssDeclarationBlock *b; const char *source="--x: foo(bar";
    OK(css_block_parse(owner,source,strlen(source),&b)); get(b,"--x","foo(bar)"); text(b,"--x: foo(bar);"); css_block_destroy(b);
    source="--x: red /* open"; OK(css_block_parse(owner,source,strlen(source),&b)); get(b,"--x","red /* open*/"); css_block_destroy(b);
    source="--x: /* only"; OK(css_block_parse(owner,source,strlen(source),&b)); get(b,"--x","/* only*/"); css_block_destroy(b);
    printf("Token serialization pair roundtrips: %zu\n",pairs);
}
int main(void)
{
    TestMemory memory={0}; owner=test_instance(&memory); size_t baseline=memory.bytes;
    behavior(); CHECK(memory.bytes==baseline); failures(&memory); serialization(); CHECK(memory.bytes==baseline);
    OK(aster_destroy(owner)); CHECK(!memory.bytes && !memory.blocks); return 0;
}
