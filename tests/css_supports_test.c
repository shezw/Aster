/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "supports.h"
#include "sheet.h"
#include "test_memory.h"
static AsterStringView text(const char *value) { return (AsterStringView){value,strlen(value)}; }
static AsterStatus evaluate(Aster *owner,const char *source,bool implied,bool *valid,bool *matches)
{
    CssSyntax s; *valid=*matches=false;
    AsterStatus status=css_tokenize(owner,source,strlen(source),false,&s);
    if (status==ASTER_OK) status=css_supports_condition(&s,(CssRange){0,(uint32_t)s.count-1},implied,valid,matches);
    css_syntax_destroy(&s); return status;
}
static void conditions(Aster *owner)
{
    static const struct { const char *text; bool valid,matches; } cases[]={
        {"(color:red)",true,true},{"color:red",false,false},{"(color:unknown)",true,false},
        {"(unknown:x)",true,false},{"not (future feature)",true,true},{"not future(!;[x])",true,true},
        {"not (bad])",false,false},{"(color:red) or garbage",false,false},
        {"(color:red) and (color:blue) or (color:red)",false,false},
        {"((color:red) and nonsense)",true,false},{"not ((color:red) and nonsense)",true,true},
        {"selector(:is(.a,:unknown))",true,false},{"selector(:where(.a,#b))",true,true},
        {"selector(::before)",true,true},{"selector(::after)",true,true},
        {"selector(::marker)",true,false},{"selector(:is())",true,false},
        {"(display:grid)",true,true},{"(display:made-up-layout)",true,false},{"(position:absolute)",true,true},
        {"(text-transform:uppercase)",true,false},{"(border:1px dashed red)",true,true},
        {"(overflow:scroll)",true,true},{"(text-align:justify)",true,false},
        {"(color:red",true,true},{"not ()",true,true},{"(--x:)",true,true},
        {"(color:red;)",true,false},{"not (color:red;)",true,true}
    };
    for (size_t i=0;i<sizeof(cases)/sizeof(*cases);++i) {
        bool valid,match; OK(evaluate(owner,cases[i].text,false,&valid,&match));
        if (valid!=cases[i].valid || match!=cases[i].matches) {
            fprintf(stderr,"[%s] valid=%d match=%d\n",cases[i].text,valid,match); exit(1);
        }
    }
    const size_t depth=5000; char *deep=aster_allocate(owner,depth*2+10); CHECK(deep);
    memset(deep,'(',depth); memcpy(deep+depth,"color:red",9); memset(deep+depth+9,')',depth); deep[depth*2+9]=0;
    bool valid,match; OK(evaluate(owner,deep,false,&valid,&match)); CHECK(valid && match); aster_free(owner,deep);
    CssSheet *sheet; const char *css="@supports (color:red) {x {color:blue}} @supports (bogus:x) {y {color:red}} @supports color:red {z {color:green}}";
    OK(css_sheet_parse(owner,css,strlen(css),&sheet)); CHECK(sheet->rule_count==4);
    CHECK(sheet->rules[0].kind==CSS_SUPPORTS_RULE && sheet->rules[0].condition_matches && sheet->rules[1].parent==0);
    CHECK(sheet->rules[2].kind==CSS_SUPPORTS_RULE && !sheet->rules[2].condition_matches && sheet->rules[3].parent==2);
    css_sheet_destroy(sheet);
}
static void failures(Aster *owner,TestMemory *memory)
{
    const char *condition="((color:var(--x)) and selector(:nth-child(2n+1 of :is(.a,#b)))) or (not (width:bad))";
    const char *sheet_source="@supports ((color:var(--x)) and selector(:where(.a,#b))) { @media screen { .a { color:blue; } } }";
    size_t baseline=memory->bytes;
    for (unsigned kind=0;kind<5;++kind) {
        size_t needed=0;
        for (size_t failure=0;;++failure) {
            size_t begin=memory->calls; if (failure) memory->fail_at=begin+failure;
            bool valid=false,match=false; CssSheet *sheet=NULL; AsterStatus status;
            if (!kind) status=evaluate(owner,condition,true,&valid,&match);
            else if (kind==1) status=css_sheet_parse(owner,sheet_source,strlen(sheet_source),&sheet);
            else if (kind==2) status=css_supports_property(owner,text("width"),text("calc(20% + 3px)"),&match);
            else status=evaluate(owner,kind==3 ? "color:red" : "color:red) and (color:blue",true,&valid,&match);
            memory->fail_at=0;
            if (!failure) { CHECK(status==ASTER_OK && (kind==1 || match)); needed=memory->calls-begin; }
            else CHECK(status==ASTER_NOMEM);
            css_sheet_destroy(sheet); CHECK(memory->bytes==baseline);
            if (failure==needed) break;
        }
        printf("Feature query OOM kind %u: %zu positions cleaned\n",kind,needed);
    }
    for (size_t i=0;i<1000;++i) {
        bool valid,match; OK(evaluate(owner,condition,true,&valid,&match)); CHECK(valid && match && memory->bytes==baseline);
    }
}
int main(void)
{
    TestMemory memory={0}; Aster *owner=test_instance(&memory); size_t baseline=memory.bytes;
    conditions(owner); CHECK(memory.bytes==baseline); failures(owner,&memory);
    CHECK(memory.bytes==baseline); OK(aster_destroy(owner)); CHECK(!memory.bytes && !memory.blocks); return 0;
}
