/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "syntax.h"
#include "values.h"
#include "sheet.h"
#include "rule_candidates.h"
#include "aster/selector.h"
#include "selector_internal.h"
#include "test_memory.h"
#include <math.h>
static const char html[]="<!doctype html><html lang=en-US><body><div id=scope><p id=a class='x y' data-v='Alpha beta'>a</p><p id=b class=x><b id=c>c</b></p><span id=d></span><p id=e class=x></p></div><fieldset disabled><legend><input id=allowed></legend><input id=disabled></fieldset></body></html>";
static void candidate_index(Aster *a,TestMemory *memory)
{
    static const char rules[]=".a1.a2{color:red}.a1,.b{width:1px}"
        ".c,:is(.x,.y){color:blue}p:hover::before{content:'a'}"
        ".a1.x,.a1.y{color:red}@media (min-width:1px){#x{width:1px}}";
    char css[sizeof(rules)*37];
    size_t used=0;
    for(unsigned i=0;i<37;++i){memcpy(css+used,rules,sizeof(rules)-1);used+=sizeof(rules)-1;}
    for(unsigned fallback=0;fallback<2;++fallback){
        CssSheet *sheet=NULL;OK(css_sheet_parse(a,css,used,&sheet));
        if(fallback)memory->fail_at=memory->calls+1;
        uint64_t features=0;
        for(size_t sample=0;sample<256;++sample){
            for(size_t first=0;first<sheet->rule_count;first+=64){
                uint64_t expected=0,subset=UINT64_MAX;
                if(sample&1)subset&=UINT64_C(0x5a5a5a5a5a5a5a5a);
                for(unsigned j=0;j<64 && first+j<sheet->rule_count;++j){
                    const CssRule *r=&sheet->rules[first+j];
                    if(r->kind==CSS_STYLE_RULE && css_selector_candidate(r->selector,features))
                        expected|=UINT64_C(1)<<j;
                }
                CHECK(css_rule_candidates(sheet,first,features,subset)==(expected&subset));
            }
            features=sample==0?UINT64_MAX:features*UINT64_C(6364136223846793005)+1;
        }
        memory->fail_at=0;css_sheet_destroy(sheet);
    }
}

static void stylesheet(Aster *a,TestMemory *memory)
{
    const char *source=":root{--c:#abc;color:var(--c)}.a:unknown{color:red}@unknown{div{color:red}}"
        "@media(min-width:100px){.a{display:flex;garbage;gap:2px}@media(orientation:landscape){.b{color:blue}}}"
        "@font-face{font-family:Example;src:url(a.ttf)}@keyframes pulse{from{opacity:0}50%,to{opacity:1}}";
    size_t baseline=memory->bytes,required=0;
    for (size_t failure=0;;++failure) {
        CssSheet *sheet=NULL; size_t begin=memory->calls;
        if (failure) memory->fail_at=begin+failure;
        AsterStatus status=css_sheet_parse(a,source,strlen(source),&sheet); memory->fail_at=0;
        if (!failure) { CHECK(status==ASTER_OK); required=memory->calls-begin; }
        if (status==ASTER_OK) {
            CHECK(sheet->rule_count==9 && sheet->declaration_count==9);
            CHECK(sheet->rules[0].kind==CSS_STYLE_RULE && sheet->rules[0].selector);
            CHECK(sheet->rules[2].parent==1 && sheet->rules[4].parent==3);
            CHECK(sheet->rules[2].declaration_count==2);
            css_sheet_destroy(sheet);
        } else CHECK(status==ASTER_NOMEM && !sheet);
        CHECK(memory->bytes==baseline);
        if (failure==required) break;
    }
    CHECK(required>20); printf("Stylesheet OOM positions cleaned: %zu\n",required);
}
static void numeric_values(Aster *a)
{
    CssNumericContext context={.font_size=20,.root_font_size=16,.viewport_width=800,.viewport_height=480,.percent_basis=200,
        .ex=9,.ch=10,.cap=14,.ic=20,.line_height=24,.root_line_height=20};
    static const struct { const char *text; CssNumericType type; double value; } cases[]={
        {"0",CSS_LENGTH_VALUE,0},{"2em",CSS_LENGTH_VALUE,40},{"2rem",CSS_LENGTH_VALUE,32},
        {"2ch",CSS_LENGTH_VALUE,20},{"10vw",CSS_LENGTH_VALUE,80},{"10vh",CSS_LENGTH_VALUE,48},
        {"1in",CSS_LENGTH_VALUE,96},{"72pt",CSS_LENGTH_VALUE,96},{"2.54cm",CSS_LENGTH_VALUE,96},
        {"50%",CSS_LENGTH_VALUE,100},{"calc(100% - 2rem)",CSS_LENGTH_VALUE,168},
        {"calc(2 * (3px + 1em))",CSS_LENGTH_VALUE,46},{"min(20px, 5vw)",CSS_LENGTH_VALUE,20},
        {"max(30px, 5vw)",CSS_LENGTH_VALUE,40},{"clamp(10px, 50%, 80px)",CSS_LENGTH_VALUE,80},
        {"clamp(100px, 50%, 80px)",CSS_LENGTH_VALUE,100},
        {"calc(2px * 3px / 1px)",CSS_LENGTH_VALUE,6},{"calc(6px / 2px)",CSS_NUMBER_VALUE,3},
        {"calc(1px - 3px)",CSS_LENGTH_VALUE,-2},{"calc(1px/0)",CSS_LENGTH_VALUE,INFINITY},
        {"calc(0px/0)",CSS_LENGTH_VALUE,NAN},{"calc(infinity * 1px)",CSS_LENGTH_VALUE,INFINITY},
        {".5turn",CSS_ANGLE_VALUE,180},{"calc(90deg + .25turn)",CSS_ANGLE_VALUE,180},
        {"calc(1s + 250ms)",CSS_TIME_VALUE,1.25},{"calc(pi * 2)",CSS_NUMBER_VALUE,6.283185307179586}
    };
    for (size_t i=0;i<sizeof(cases)/sizeof(*cases);++i) {
        CssSyntax syntax; OK(css_tokenize(a,cases[i].text,strlen(cases[i].text),false,&syntax)); CssNumeric value;
        bool valid=css_numeric(&syntax,(CssRange){0,(uint32_t)syntax.count-1},cases[i].type,true,&context,&value);
        if (!valid || !(isnan(cases[i].value) ? isnan(value.value) : isinf(cases[i].value) ? value.value==cases[i].value : fabs(value.value-cases[i].value)<1e-8)) {
            fprintf(stderr,"numeric value failed: %s\n",cases[i].text); exit(1);
        }
        CssNumericExpression *expression; OK(css_numeric_compile(a,&syntax,(CssRange){0,(uint32_t)syntax.count-1},cases[i].type,true,&context,&expression));
        double compiled=css_numeric_evaluate(expression,context.percent_basis);
        CHECK(isnan(value.value) ? isnan(compiled) : isinf(value.value) ? compiled==value.value : fabs(compiled-value.value)<1e-8);
        css_numeric_release(expression);
        css_syntax_destroy(&syntax);
    }
    const char *invalid[]={"1","calc(0)","calc(1px + 2)","calc(1px+2px)","calc(1px +2px)","calc(1px/**/+/**/2px)",
        "calc(1px 2px)","min()","clamp(1px,2px)","clamp(1px,2px,3px,4px)","min(1px,1s)","(1px)","1furlong","calc(1px*1px)","calc(1px,)"};
    for (size_t i=0;i<sizeof(invalid)/sizeof(*invalid);++i) {
        CssSyntax syntax; OK(css_tokenize(a,invalid[i],strlen(invalid[i]),false,&syntax)); CssNumeric value;
        CHECK(!css_numeric(&syntax,(CssRange){0,(uint32_t)syntax.count-1},CSS_LENGTH_VALUE,true,&context,&value));
        CssNumericExpression *expression=NULL; CHECK(css_numeric_compile(a,&syntax,(CssRange){0,(uint32_t)syntax.count-1},CSS_LENGTH_VALUE,true,&context,&expression)==ASTER_INVALID && !expression);
        css_syntax_destroy(&syntax);
    }
    const char *colors[]={"rgb(1/**/2/**/3)","rgb(1-2-3)","rgb(10% 20 30 / 50%)","hsl(30deg,20%,40%)","rgb(none 0 0 / none)"};
    for (size_t i=0;i<sizeof(colors)/sizeof(*colors);++i) {
        CssSyntax syntax; OK(css_tokenize(a,colors[i],strlen(colors[i]),false,&syntax)); CssColor value;
        CHECK(css_color(&syntax,(CssRange){0,(uint32_t)syntax.count-1},&value)); css_syntax_destroy(&syntax);
    }
    const char *bad_colors[]={"rgb(1,2,3 / .5)","rgb(1,2%,3)","rgb(none,2,3)","hsl(10,20,30)","hwb(10,20%,30%)","#abcdz","rgb(1 2 3 4)"};
    for (size_t i=0;i<sizeof(bad_colors)/sizeof(*bad_colors);++i) {
        CssSyntax syntax; OK(css_tokenize(a,bad_colors[i],strlen(bad_colors[i]),false,&syntax)); CssColor value;
        CHECK(!css_color(&syntax,(CssRange){0,(uint32_t)syntax.count-1},&value)); css_syntax_destroy(&syntax);
    }
    CssSyntax syntax; const char *hwb="hwb(0 200% 100%)";
    OK(css_tokenize(a,hwb,strlen(hwb),false,&syntax)); CssColor color; float current[4]={0},rgba[4];
    CHECK(css_color(&syntax,(CssRange){0,(uint32_t)syntax.count-1},&color)); css_color_rgba(&color,current,rgba);
    CHECK(fabs(rgba[0]-2.0/3)<1e-6 && rgba[0]==rgba[1] && rgba[1]==rgba[2]); css_syntax_destroy(&syntax);
}
static void numeric_compilation(Aster *a,TestMemory *memory)
{
    const char *source="clamp(1em, calc(50% - 2px), max(4rem, 20vw))"; CssSyntax s;
    OK(css_tokenize(a,source,strlen(source),false,&s));
    CssNumericContext context={.font_size=20,.root_font_size=16,.viewport_width=800,.percent_basis=NAN};
    size_t baseline=memory->bytes,required=0;
    for (size_t failure=0;;++failure) {
        size_t start=memory->calls; if (failure) memory->fail_at=start+failure;
        CssNumericExpression *expression; AsterStatus status=css_numeric_compile(a,&s,(CssRange){0,(uint32_t)s.count-1},CSS_LENGTH_VALUE,true,&context,&expression);
        memory->fail_at=0;
        if (!failure) { CHECK(status==ASTER_OK); required=memory->calls-start; }
        if (status==ASTER_OK) {
            CHECK(css_numeric_evaluate(expression,100)==48 && css_numeric_evaluate(expression,1000)==160 && css_numeric_evaluate(expression,0)==20);
            css_numeric_release(expression);
        } else CHECK(status==ASTER_NOMEM && !expression);
        CHECK(memory->bytes==baseline); if (failure==required) break;
    }
    CssNumericExpression *expression; OK(css_numeric_compile(a,&s,(CssRange){0,(uint32_t)s.count-1},CSS_LENGTH_VALUE,true,&context,&expression));
    css_syntax_destroy(&s); css_numeric_retain(expression); css_numeric_release(expression); size_t calls=memory->calls;
    for (size_t i=0;i<1000;++i) CHECK(css_numeric_evaluate(expression,100)==48);
    CHECK(memory->calls==calls); css_numeric_release(expression);
}
static AsterNode *by_id(AsterNode *n,const char *id)
{
    AsterStringView v=aster_node_attribute(n,"id",NULL);
    if (v.length==strlen(id) && !memcmp(v.data,id,v.length)) return n;
    for (AsterNode *child=aster_node_first_child(n);child;child=aster_node_next_sibling(child)) {
        AsterNode *found=by_id(child,id); if (found) return found;
    }
    return NULL;
}
typedef struct { unsigned reads; uint32_t value; } SelectorState;
static uint32_t read_state(void *context,const AsterNode *node)
{
    (void)node;
    SelectorState *state=context;
    ++state->reads;
    return state->value;
}
static void input_state_queries(Aster *a,AsterDocument *doc)
{
    AsterNode *node=by_id(aster_document_node(doc),"a"); CHECK(node);
    SelectorState state={0};
    AsterSelectorContext context={.scope=node,.state=read_state,.context=&state};
    const char *ordinary="#scope > p.x[data-v]:has(+ p):not(:empty)";
    AsterSelector *selector=NULL;
    OK(aster_selector_compile(a,ordinary,strlen(ordinary),&selector));
    CHECK(aster_selector_matches(selector,node,&context) && !state.reads);
    aster_selector_destroy(selector);
    const struct {const char *name;uint32_t bit;} states[]={
        {":hover",ASTER_STATE_HOVER},{":active",ASTER_STATE_ACTIVE},{":focus",ASTER_STATE_FOCUS},
        {":focus-visible",ASTER_STATE_FOCUS_VISIBLE},{":focus-within",ASTER_STATE_FOCUS_WITHIN},
        {":indeterminate",ASTER_STATE_INDETERMINATE}
    };
    for(size_t i=0;i<sizeof(states)/sizeof(*states);++i){
        OK(aster_selector_compile(a,states[i].name,strlen(states[i].name),&selector));
        state.value=states[i].bit;
        CHECK(aster_selector_matches(selector,node,&context));
        state.value=0;
        CHECK(!aster_selector_matches(selector,node,&context));
        aster_selector_destroy(selector);
    }
}
static void validity_resource_errors(Aster *a,AsterDocument *doc,TestMemory *memory)
{
    AsterNode *n=by_id(aster_document_node(doc),"allowed");
    OK(aster_node_set_attribute(n,"value","H3",2));
    OK(aster_node_set_attribute(n,"pattern","H[0-9]",6));
    const char *rule=":is(:not(:invalid),input)";
    AsterSelector *s=NULL;
    OK(aster_selector_compile(a,rule,strlen(rule),&s));
    bool matched=true;
    memory->fail_at=memory->calls+1;
    CHECK(aster_selector_test(s,n,NULL,&matched)==ASTER_NOMEM && !matched);
    memory->fail_at=memory->calls+1;
    CHECK(!aster_selector_matches(s,n,NULL));
    memory->fail_at=0;
    OK(aster_selector_test(s,n,NULL,&matched));CHECK(matched);
    aster_selector_destroy(s);
}

static void check_selector(Aster *a,AsterDocument *doc,const char *source,const char *id,bool expected,uint64_t specificity)
{
    AsterSelector *selector=NULL; OK(aster_selector_compile(a,source,strlen(source),&selector));
    AsterNode *node=by_id(aster_document_node(doc),id); CHECK(node);
    AsterSelectorContext ctx={.scope=by_id(aster_document_node(doc),"scope")}; uint64_t actual=0;
    bool result=aster_selector_specificity(selector,node,&ctx,&actual);
    if (result!=expected || (result && actual!=specificity)) {
        fprintf(stderr,"selector %s node %s match=%d specificity=%llu\n",source,id,result,(unsigned long long)actual); exit(1);
    }
    CHECK(aster_selector_matches(selector,node,&ctx)==expected);
    if(expected)CHECK(css_selector_candidate(selector,css_selector_node_features(node)));
    aster_selector_destroy(selector);
}
int main(void)
{
    TestMemory memory={0}; Aster *a=test_instance(&memory); CssSyntax syntax;
    candidate_index(a,&memory); stylesheet(a,&memory);
    numeric_values(a);
    numeric_compilation(a,&memory);
    const char *number=".68e3 0e99999 999999999999999999999999999999999999e-34 1e99999 1e-99999";
    OK(css_tokenize(a,number,strlen(number),false,&syntax));
    CHECK(syntax.tokens[0].number==680 && syntax.tokens[2].number==0);
    for (size_t i=0;i<syntax.count;++i) CHECK(isfinite(syntax.tokens[i].number));
    css_syntax_destroy(&syntax);
    OK(css_tokenize(a,"U+00A0-00FF",11,false,&syntax)); CHECK(syntax.tokens[0].kind==CSS_IDENT); css_syntax_destroy(&syntax);
    OK(css_tokenize(a,"U+00A0-00FF",11,true,&syntax)); CHECK(syntax.tokens[0].kind==CSS_UNICODE_RANGE); css_syntax_destroy(&syntax);
    AsterDocument *doc=NULL; OK(aster_document_create(a,&doc)); AsterHTMLParser *parser;
    OK(aster_html_parser_create(doc,NULL,NULL,&parser)); OK(aster_html_parser_feed(parser,html,strlen(html),true)); OK(aster_html_parser_destroy(parser));
    input_state_queries(a,doc);
    validity_resource_errors(a,doc,&memory);
    check_selector(a,doc,"#scope > p.x","b",true,(UINT64_C(1)<<32)+(UINT64_C(1)<<16)+1);
    check_selector(a,doc,"p + p","b",true,2);
    check_selector(a,doc,"p + p","e",false,0);
    check_selector(a,doc,"p ~ p","e",true,2);
    check_selector(a,doc,":scope > p:nth-child(2)","b",true,(UINT64_C(2)<<16)+1);
    check_selector(a,doc,"p:nth-child(2 of .x)","b",true,(UINT64_C(2)<<16)+1);
    check_selector(a,doc,"p:nth-last-child(1 of .x)","e",true,(UINT64_C(2)<<16)+1);
    check_selector(a,doc,":is(#absent,.x)","b",true,UINT64_C(1)<<32);
    check_selector(a,doc,":where(#absent,.x)","b",true,0);
    check_selector(a,doc,":not(:is(#a,#e))","b",true,UINT64_C(1)<<32);
    check_selector(a,doc,":is(:unknown(abc),.x)","b",true,UINT64_C(1)<<16);
    check_selector(a,doc,":is(::before,#b)","b",true,UINT64_C(1)<<32);
    check_selector(a,doc,":is()","b",false,0);
    check_selector(a,doc,"[data-v^=alpha i]","a",true,UINT64_C(1)<<16);
    check_selector(a,doc,"[data-v$=beta]","a",true,UINT64_C(1)<<16);
    check_selector(a,doc,"[data-v~=beta]","a",true,UINT64_C(1)<<16);
    check_selector(a,doc,"[data-v*=ha]","a",true,UINT64_C(1)<<16);
    check_selector(a,doc,"[data-v^='']","a",false,0);
    check_selector(a,doc,"p:nth-of-type(3)","e",true,(UINT64_C(1)<<16)+1);
    check_selector(a,doc,"span:only-of-type:empty","d",true,(UINT64_C(2)<<16)+1);
    check_selector(a,doc,":lang(en)","b",true,UINT64_C(1)<<16);
    check_selector(a,doc,":disabled","disabled",true,UINT64_C(1)<<16);
    check_selector(a,doc,":enabled","allowed",true,UINT64_C(1)<<16);
    check_selector(a,doc,"[data-v='Alpha beta'","a",true,UINT64_C(1)<<16);
    check_selector(a,doc,":not(#e","a",true,UINT64_C(1)<<32);
    const char *invalid[]={"",",","#",".","div >","a,,b",":not()",":not(.x,:unknown)","[a=]",":not(::before)","[a='b' bogus]",":nth-child(2n+-1)","unknown|p"};
    for (size_t i=0;i<sizeof(invalid)/sizeof(*invalid);++i) {
        AsterSelector *selector=(AsterSelector *)(uintptr_t)1;
        CHECK(aster_selector_compile(a,invalid[i],strlen(invalid[i]),&selector)==ASTER_INVALID); CHECK(!selector);
    }
    size_t baseline=memory.bytes,failures=0;
    const char *complex="body > #scope:has(> .x, + [data-state]) :is(.x, [data-v^='Alpha']):not(:nth-child(2n+1 of p,.y))";
    for (size_t offset=1;offset<120;++offset) {
        memory.fail_at=memory.calls+offset; AsterSelector *selector=NULL;
        AsterStatus status=aster_selector_compile(a,complex,strlen(complex),&selector);
        memory.fail_at=0;
        if (status==ASTER_OK) { aster_selector_destroy(selector); CHECK(memory.bytes==baseline); break; }
        CHECK(status==ASTER_NOMEM); CHECK(!selector && memory.bytes==baseline); ++failures;
    }
    CHECK(failures>10); OK(aster_document_destroy(doc)); CHECK(aster_memory_stats(a).live_blocks==1);
    OK(aster_destroy(a)); CHECK(!memory.blocks && !memory.bytes);
    printf("PASS: selector behavior/specificity, syntax boundaries, %zu OOM positions\n",failures); return 0;
}
