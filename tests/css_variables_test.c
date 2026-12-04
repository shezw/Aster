/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "variables.h"
#include "values.h"
#include "test_memory.h"
#include <math.h>
static AsterStringView view(const char *name) { return (AsterStringView){name,strlen(name)}; }
static AsterStatus variables(Aster *a,CssVariables *parent,const char *text,CssVariables **out)
{
    *out=NULL; CssSyntax s; AsterStatus status=css_tokenize(a,text,strlen(text),false,&s);
    if (status!=ASTER_OK) { css_syntax_destroy(&s); return status; }
    CssVariableInput inputs[32]; size_t count=0; CssRange range={0,(uint32_t)s.count-1}; CssItem item;
    while (css_next_item(&s,&range,CSS_DECLARATIONS,&item)) if (item.kind==CSS_DECLARATION) {
        CHECK(count<32);
        bool initial=item.prelude.end==item.prelude.begin+1 && css_equal(&s,s.tokens[item.prelude.begin].text,"initial",true);
        inputs[count++]=(CssVariableInput){css_text(&s,item.name),initial ? NULL : &s,item.prelude,false};
    }
    status=css_variables_create(a,parent,inputs,count,out); css_syntax_destroy(&s); return status;
}
static double number(const CssVariables *vars,const char *name)
{
    const CssSyntax *s=css_variables_get(vars,view(name)); CHECK(s); CssNumeric n; CssNumericContext context={0};
    CHECK(css_numeric(s,(CssRange){0,(uint32_t)s->count-1},CSS_LENGTH_VALUE,false,&context,&n)); return n.value;
}
static void behavior(Aster *a)
{
    CssVariables *one,*two,*three;
    OK(variables(a,NULL,"--foo:10px;--case:5px;--Case:6px;--alias:var(--foo);--empty: ;",&one));
    OK(variables(a,one,"--bar:calc(var(--foo) + 10px);--foo:11px",&two));
    OK(variables(a,two,"--foo:calc(var(--bar) + 10px);--case:initial;--absent:var(--missing);",&three));
    CHECK(number(one,"--foo")==10 && number(two,"--bar")==21 && number(three,"--foo")==31);
    CHECK(number(three,"--alias")==10 && number(three,"--Case")==6);
    CHECK(!css_variables_get(three,view("--case")) && !css_variables_get(three,view("--absent")));
    CHECK(css_variables_get(three,view("--empty"))->count==1);
    css_variables_release(one); css_variables_release(two); CHECK(number(three,"--alias")==10); css_variables_release(three);
    OK(variables(a,NULL,"--a:var(--b);--b:var(--c) var(--d);--c:var(--a);--d:var(--c);"
        "--valid:var(--a,12px);--unused:var(--valid,var(--unused));--recover:var(--unused,7px);"
        "--self:var(--self,9px);--missing:var(--none,8px);--empty:;--empty-use:var(--empty,99px);",&one));
    for (const char **n=(const char *[]) {"--a","--b","--c","--d","--unused","--self",NULL};*n;++n)
        CHECK(!css_variables_get(one,view(*n)));
    CHECK(number(one,"--valid")==12 && number(one,"--recover")==7 && number(one,"--missing")==8);
    CHECK(css_variables_get(one,view("--empty-use"))->count==1);
    CssSyntax s,result; const char *value="calc(var(--valid) + var(--missing))";
    OK(css_tokenize(a,value,strlen(value),false,&s)); OK(css_variables_substitute(a,one,&s,(CssRange){0,(uint32_t)s.count-1},&result));
    CssNumeric n; CssNumericContext context={0};
    CHECK(css_numeric(&result,(CssRange){0,(uint32_t)result.count-1},CSS_LENGTH_VALUE,false,&context,&n) && n.value==20);
    css_syntax_destroy(&s); css_syntax_destroy(&result); css_variables_release(one);
    OK(variables(a,NULL,"--n:20;--suffix:px;--separate:var(--n)var(--suffix);--fn:rgb(1 2 3;",&one));
    const CssSyntax *separate=css_variables_get(one,view("--separate"));
    CHECK(separate && separate->count==3 && separate->tokens[0].kind==CSS_NUMBER && separate->tokens[1].kind==CSS_IDENT);
    CHECK(!css_numeric(separate,(CssRange){0,2},CSS_LENGTH_VALUE,false,&context,&n));
    const CssSyntax *fn=css_variables_get(one,view("--fn")); CHECK(fn && fn->tokens[0].match==fn->count-2);
    css_variables_release(one);
    const char *bad[]={"var()","var(--)","var(x)","var(--x x)","var(--x,!)","var(--x,;)","red !","red;blue", ")", "[)]", "'bad\n'"};
    for (size_t i=0;i<sizeof(bad)/sizeof(*bad);++i) {
        OK(css_tokenize(a,bad[i],strlen(bad[i]),false,&s)); CHECK(!css_variable_value(&s,(CssRange){0,(uint32_t)s.count-1},NULL)); css_syntax_destroy(&s);
    }
    const char *good[]={"","var(--x,)","foo(!;)","{a;b}","var(--x,foo(!;))","var(--x, var(--y,red))"};
    for (size_t i=0;i<sizeof(good)/sizeof(*good);++i) {
        OK(css_tokenize(a,good[i],strlen(good[i]),false,&s)); CHECK(css_variable_value(&s,(CssRange){0,(uint32_t)s.count-1},NULL)); css_syntax_destroy(&s);
    }
}
static void failures(Aster *a,TestMemory *memory)
{
    CssVariables *parent; OK(variables(a,NULL,"--parent:1px",&parent)); size_t baseline=memory->bytes,required=0;
    for (size_t failure=0;;++failure) {
        size_t start=memory->calls; if (failure) memory->fail_at=start+failure;
        CssVariables *vars=NULL; AsterStatus status=variables(a,parent,"--a:var(--parent);--b:calc(var(--a) + 2px);--c:var(--missing,red)",&vars);
        memory->fail_at=0;
        if (!failure) { CHECK(status==ASTER_OK); required=memory->calls-start; }
        if (status==ASTER_OK) { CHECK(number(vars,"--b")==3); css_variables_release(vars); }
        else CHECK(status==ASTER_NOMEM && !vars);
        CHECK(memory->bytes==baseline && number(parent,"--parent")==1);
        if (failure==required) break;
    }
    css_variables_release(parent); printf("Custom-property OOM positions cleaned: %zu\n",required);
}
int main(void)
{
    TestMemory memory={0}; Aster *a=test_instance(&memory); size_t baseline=memory.bytes;
    behavior(a); CHECK(memory.bytes==baseline); failures(a,&memory); CHECK(memory.bytes==baseline);
    OK(aster_destroy(a)); CHECK(memory.bytes==0 && memory.blocks==0); return 0;
}
