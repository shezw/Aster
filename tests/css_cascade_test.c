/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "cascade.h"
#include "test_memory.h"
#include <math.h>
static CssSheet *sheet(Aster *a,const char *text)
{ CssSheet *s; OK(css_sheet_parse(a,text,strlen(text),&s)); return s; }
static AsterStatus apply(CssCascade *c,CssOrigin origin,CssSheet *s,AsterNode *node,bool inline_style)
{
    for (size_t i=0;i<s->rule_count;++i) {
        CssRule *rule=&s->rules[i]; uint64_t specificity;
        if (rule->kind!=CSS_STYLE_RULE || !aster_selector_specificity(rule->selector,node,NULL,&specificity)) continue;
        AsterStatus status=css_cascade_apply(c,origin,&s->syntax,s->declarations+rule->first_declaration,rule->declaration_count,specificity,inline_style);
        if (status!=ASTER_OK) return status;
    }
    return ASTER_OK;
}
static double number(const CssCascadeResult *r,CssProperty p)
{
    const CssCascadedValue *v=&r->values[p]; CHECK(v->wide==CSS_WIDE_NONE); CssSyntax parsed;
    const CssSyntax *s=v->syntax; CssRange range=v->assignment.value;
    if (v->assignment.literal) {
        OK(css_tokenize(r->owner,v->assignment.literal,strlen(v->assignment.literal),false,&parsed)); s=&parsed; range=(CssRange){0,(uint32_t)s->count-1};
    }
    CssNumeric n; CssNumericContext context={.font_size=16,.percent_basis=200};
    CHECK(css_numeric(s,range,CSS_LENGTH_VALUE,true,&context,&n));
    if (v->assignment.literal) css_syntax_destroy(&parsed); return n.value;
}
static void color(const CssCascadeResult *r,CssProperty p,double red,double green,double blue)
{
    const CssCascadedValue *v=&r->values[p]; CHECK(v->wide==CSS_WIDE_NONE && !v->assignment.literal);
    CssColor c; CHECK(css_color(v->syntax,v->assignment.value,&c)); float current[4]={0},rgba[4]; css_color_rgba(&c,current,rgba);
    CHECK(fabs(rgba[0]-red)<1e-6 && fabs(rgba[1]-green)<1e-6 && fabs(rgba[2]-blue)<1e-6);
}
static void initials(Aster *a)
{
#if !SVG_ENABLE
    const char *svg_only[]={"fill","stroke","fill-opacity","stroke-opacity","stroke-width","fill-rule","clip-rule","stroke-linecap","stroke-linejoin","stroke-miterlimit","stop-color","stop-opacity"};
    for(size_t i=0;i<sizeof(svg_only)/sizeof(*svg_only);++i)
        CHECK(css_property_find((AsterStringView){svg_only[i],strlen(svg_only[i])})==CSS_UNKNOWN_PROPERTY);
#endif
    /* HTML basic shapes remain available when SVG references are pruned. */
    CssProperty clip=css_property_find((AsterStringView){"clip-path",9});
    CHECK(clip!=CSS_UNKNOWN_PROPERTY);
    const char *values[]={"inset(2px)","url(#clip)"};
    for(size_t i=0;i<2;++i){
        CssSyntax syntax;CssExpansion expanded;
        OK(css_tokenize(a,values[i],strlen(values[i]),false,&syntax));
        bool valid=css_expand(clip,&syntax,(CssRange){0,(uint32_t)syntax.count-1},&expanded);
        CHECK(valid==(i==0 || SVG_ENABLE));
        css_syntax_destroy(&syntax);
    }
    for (CssProperty p=0;p<CSS_LONGHAND_COUNT;++p) {
        CHECK(css_property_find((AsterStringView){css_property_name(p),strlen(css_property_name(p))})==p);
        CssSyntax s; const char *text=css_property_initial(p); OK(css_tokenize(a,text,strlen(text),false,&s)); CssExpansion expansion;
        CHECK(css_expand(p,&s,(CssRange){0,(uint32_t)s.count-1},&expansion) && expansion.count==1 && expansion.entries[0].property==p);
        css_syntax_destroy(&s);
    }
}
static void importance(Aster *a)
{
    CssSheet *author=NULL,*user=NULL,*ua=NULL;CssCascade *c=NULL;CssCascadeResult *r=NULL;
    const char *text="opacity:0.5!important;opacity:var(--absent)!important;transform:var(--t,translateX(10px))!important;"
        "transition:var(--tr,opacity 1s)!important;animation:var(--bad)!important;color:inherit!important";
    OK(css_declarations_parse(a,text,strlen(text),&author));OK(css_cascade_create(a,&c));
    OK(css_cascade_apply(c,CSS_ORIGIN_AUTHOR,&author->syntax,author->declarations,author->declaration_count,0,false));
    OK(css_cascade_resolve(c,NULL,&r));
    CHECK(r->values[CSS_OPACITY].important && r->values[CSS_OPACITY].wide==CSS_INITIAL);
    CHECK(r->values[CSS_TRANSFORM].important && r->values[CSS_TRANSFORM].wide==CSS_WIDE_NONE);
    CHECK(r->values[CSS_COLOR].important && r->values[CSS_COLOR].wide==CSS_INHERIT);
    CHECK(!r->values[CSS_BACKGROUND_COLOR].important);
    for(CssProperty p=CSS_TRANSITION_PROPERTY;p<CSS_MOTION_PROPERTY_END;++p)CHECK(r->values[p].important);
#if SVG_ENABLE
    for(CssProperty p=CSS_SVG_PROPERTY_BEGIN;p<CSS_PHYSICAL_COUNT;++p)CHECK(!r->values[p].important);
#endif
    css_cascade_result_destroy(r);css_cascade_reset(c);
    text="opacity:.2";OK(css_declarations_parse(a,text,strlen(text),&ua));
    text="opacity:revert!important";OK(css_declarations_parse(a,text,strlen(text),&user));
    OK(css_cascade_apply(c,CSS_ORIGIN_UA,&ua->syntax,ua->declarations,ua->declaration_count,0,false));
    OK(css_cascade_apply(c,CSS_ORIGIN_USER,&user->syntax,user->declarations,user->declaration_count,0,false));
    OK(css_cascade_apply(c,CSS_ORIGIN_AUTHOR,&author->syntax,author->declarations,author->declaration_count,0,false));
    OK(css_cascade_resolve(c,NULL,&r));CHECK(!r->values[CSS_OPACITY].important && r->values[CSS_OPACITY].wide==CSS_WIDE_NONE);
    printf("Winner importance preserved across shorthand/var/invalid/inherit/revert; cascaded entry %zu bytes\n",sizeof(CssCascadedValue));
    css_cascade_result_destroy(r);css_cascade_destroy(c);css_sheet_destroy(author);css_sheet_destroy(user);css_sheet_destroy(ua);
}
static void animated_variables(Aster *a,TestMemory *memory)
{
    const char *text="--x:10px;--alias:var(--x);width:var(--alias);--dur:2s;--indirect:var(--dur);animation-duration:var(--indirect,5s);transition-delay:var(--dur,7s);"
        "--safe:1s;animation-delay:var(--safe,var(--dur));--infected:var(--safe,var(--dur));animation-timing-function:var(--infected,linear);--blocked:3px!important;height:var(--blocked)";
    CssSheet *base=NULL,*effect=NULL;OK(css_declarations_parse(a,text,strlen(text),&base));
    OK(css_declarations_parse(a,"--x:80px;--dur:4s;--blocked:20px",strlen("--x:80px;--dur:4s;--blocked:20px"),&effect));
    size_t baseline=memory->bytes,required=0;
    for(size_t fail=0;;++fail){size_t start=memory->calls;memory->fail_at=fail?start+fail:0;CssCascade *c=NULL;CssCascadeResult *r=NULL;
        AsterStatus status=css_cascade_create(a,&c);
        if(status==ASTER_OK)status=css_cascade_apply(c,CSS_ORIGIN_AUTHOR,&base->syntax,base->declarations,base->declaration_count,0,false);
        for(size_t i=0;i<effect->declaration_count && status==ASTER_OK;++i){CssDeclaration *d=&effect->declarations[i];
            CssVariableInput input={.name=css_text(&effect->syntax,d->name),.syntax=&effect->syntax,.value=d->value};
            status=css_cascade_animate_custom(c,&input);}
        if(status==ASTER_OK)status=css_cascade_resolve(c,NULL,&r);memory->fail_at=0;
        if(!fail){CHECK(status==ASTER_OK);required=memory->calls-start;
            CHECK(number(r,CSS_WIDTH)==80 && number(r,CSS_HEIGHT)==3);
            CHECK(css_variables_tainted(r->variables,(AsterStringView){"--alias",7}));
            CHECK(css_variables_tainted(r->variables,(AsterStringView){"--indirect",10}));
            const CssCascadedValue *v=&r->values[CSS_ANIMATION_DURATION];CHECK(v->wide==CSS_WIDE_NONE);
            CHECK(v->syntax->tokens[v->assignment.value.begin].number==5);
            v=&r->values[CSS_TRANSITION_DELAY];CHECK(v->syntax->tokens[v->assignment.value.begin].number==7);
            v=&r->values[CSS_ANIMATION_DELAY];CHECK(v->syntax->tokens[v->assignment.value.begin].number==1);
            CHECK(css_variables_tainted(r->variables,(AsterStringView){"--infected",10}));
            v=&r->values[CSS_ANIMATION_TIMING_FUNCTION];CHECK(v->syntax && css_equal(v->syntax,v->syntax->tokens[v->assignment.value.begin].text,"linear",false));
        }else CHECK(status==ASTER_NOMEM);
        css_cascade_result_destroy(r);css_cascade_destroy(c);CHECK(memory->bytes==baseline);if(fail==required)break;
    }
    printf("Animated custom cascade: %zu allocation-failure positions, priority, live aliases and taint fallback\n",required);
    css_sheet_destroy(effect);css_sheet_destroy(base);
}
static void logical_sides(Aster *a,TestMemory *memory)
{
    const char *declarations="margin:1px; margin-inline:2px 3px; padding-block:4px 5px";
    CssSheet *sheet=NULL;
    OK(css_declarations_parse(a,declarations,strlen(declarations),&sheet));
    size_t baseline=memory->bytes,allocations=0;
    for(size_t fail=0;;++fail){
        CssCascade *cascade=NULL;CssCascadeResult *result=NULL;
        size_t initial=memory->calls;
        if(fail)memory->fail_at=initial+fail;
        AsterStatus st=css_cascade_create(a,&cascade);
        if(st==ASTER_OK)st=css_cascade_apply(cascade,CSS_ORIGIN_AUTHOR,&sheet->syntax,
            sheet->declarations,sheet->declaration_count,0,false);
        for(unsigned rtl=0;rtl<2 && st==ASTER_OK;++rtl){
            st=css_cascade_resolve_in_direction(cascade,NULL,rtl!=0,&result);
            if(st==ASTER_OK){
                CHECK(number(result,CSS_MARGIN_LEFT)==(rtl?3:2) && number(result,CSS_MARGIN_RIGHT)==(rtl?2:3));
                CHECK(number(result,CSS_PADDING_BOTTOM)==5);
            }
            css_cascade_result_destroy(result);result=NULL;
        }
        memory->fail_at=0;
        if(!fail){CHECK(st==ASTER_OK);allocations=memory->calls-initial;}
        else CHECK(st==ASTER_NOMEM);
        css_cascade_destroy(cascade);CHECK(memory->bytes==baseline);
        if(fail==allocations)break;
    }
    css_sheet_destroy(sheet);
}
static void prepared_rule(Aster *a,TestMemory *memory)
{
    size_t baseline=memory->bytes;
    CssSheet *s=sheet(a,"p{margin:3px 7px!important;text-indent:4px;cursor:pointer;--v:13px;width:var(--v)}");
    CssCascade *c;
    OK(css_cascade_create(a,&c));
    css_cascade_require_supported(c);
    for(unsigned pass=0;pass<3;++pass){
        /* Fail the first optional expansion allocation. This match must
         * still apply its shorthand; subsequent matches can populate/reuse it. */
        if(!pass)memory->fail_at=memory->calls+1;
        OK(css_cascade_apply_rule(c,CSS_ORIGIN_AUTHOR,s,&s->rules[0],pass));
        memory->fail_at=0;
        CHECK((s->expanded_count!=0)==(pass!=0));
        CssCascadeResult *result;
        OK(css_cascade_resolve(c,NULL,&result));
        CHECK(number(result,CSS_MARGIN_TOP)==3 && number(result,CSS_MARGIN_LEFT)==7);
        CHECK(result->values[CSS_MARGIN_LEFT].important && number(result,CSS_WIDTH)==13);
        CHECK(number(result,CSS_TEXT_INDENT)==4 && !result->values[CSS_CURSOR].specified);
        css_cascade_result_destroy(result);
        css_cascade_reset(c);
    }
    css_cascade_destroy(c);
    /* The same sheet can also be used by an unfiltered grammar consumer. */
    OK(css_cascade_create(a,&c));
    OK(css_cascade_apply_rule(c,CSS_ORIGIN_AUTHOR,s,&s->rules[0],0));
    CssCascadeResult *raw;
    OK(css_cascade_resolve(c,NULL,&raw));
    CHECK(raw->values[CSS_TEXT_INDENT].specified && raw->values[CSS_CURSOR].specified);
    css_cascade_result_destroy(raw);
    css_cascade_destroy(c);
    css_sheet_destroy(s);
    CHECK(memory->bytes==baseline);
}
int main(void)
{
    TestMemory memory={0}; Aster *a=test_instance(&memory); logical_sides(a,&memory);prepared_rule(a,&memory);initials(a);importance(a);animated_variables(a,&memory);
    AsterDocument *doc; OK(aster_document_create(a,&doc)); AsterNode *node;
    OK(aster_node_create(doc,ASTER_NODE_ELEMENT,ASTER_NS_HTML,"div",NULL,0,&node));
    OK(aster_node_set_attribute(node,"id","target",6)); OK(aster_node_set_attribute(node,"class","test",4));
    CssSheet *ua=sheet(a,"div{color:black;display:block;width:10px;margin:9px;border:0 solid black;direction:rtl}");
    CssSheet *user=sheet(a,".test{color:green!important;display:inline-block;width:77px; margin-top:6px!important}");
    CssSheet *author=sheet(a,"#target{color:red!important;width:300px;display:flex;--theme:blue;--p:8px 12px;padding:var(--p);background-color:var(--theme);margin:1px 2px;border:2px solid red}"
        ".test{width:200px;padding-left:3px}#target{display:revert;width:var(--missing);padding-left:4px;margin-left:5px!important}"
        ".test{--theme:yellow}#target{height:-2px;height:20px;height:bad}");
    CssSheet *inlined=sheet(a,"*{margin-left:11px;height:30px;color:blue!important}");
    CssCascade *c; OK(css_cascade_create(a,&c));
    OK(apply(c,CSS_ORIGIN_UA,ua,node,false)); OK(apply(c,CSS_ORIGIN_USER,user,node,false));
    OK(apply(c,CSS_ORIGIN_AUTHOR,author,node,false)); OK(apply(c,CSS_ORIGIN_AUTHOR,inlined,node,true));
    CssCascadeResult *r; OK(css_cascade_resolve(c,NULL,&r));
    color(r,CSS_COLOR,0,128.0/255,0); color(r,CSS_BACKGROUND_COLOR,0,0,1);
    CHECK(r->values[CSS_WIDTH].wide==CSS_INITIAL && r->values[CSS_FONT_FAMILY].wide==CSS_INHERIT);
    CHECK(number(r,CSS_PADDING_TOP)==8 && number(r,CSS_PADDING_RIGHT)==12 && number(r,CSS_PADDING_LEFT)==4);
    CHECK(number(r,CSS_MARGIN_TOP)==6 && number(r,CSS_MARGIN_RIGHT)==2 && number(r,CSS_MARGIN_LEFT)==5 && number(r,CSS_HEIGHT)==30);
    CHECK(number(r,CSS_BORDER_LEFT_WIDTH)==2); color(r,CSS_BORDER_TOP_COLOR,1,0,0);
    const CssCascadedValue *v=&r->values[CSS_DISPLAY]; CHECK(css_equal(v->syntax,v->syntax->tokens[v->assignment.value.begin].text,"inline-block",false));
    CssVariables *parent=r->variables; css_variables_retain(parent); css_cascade_result_destroy(r);
    css_cascade_reset(c);
    CssSheet *child=sheet(a,"div{--theme:inherit;--p:initial;background-color:var(--theme);padding:var(--p,3px);color:var(--invalid);margin:9px;margin:var(--bad,red);border:var(--border,1px dashed blue)}");
    OK(apply(c,CSS_ORIGIN_AUTHOR,child,node,false)); OK(css_cascade_resolve(c,parent,&r)); css_variables_release(parent);
    color(r,CSS_BACKGROUND_COLOR,0,0,1); CHECK(number(r,CSS_PADDING_LEFT)==3 && r->values[CSS_COLOR].wide==CSS_INHERIT);
    CHECK(r->values[CSS_MARGIN_TOP].wide==CSS_INITIAL); CHECK(number(r,CSS_BORDER_RIGHT_WIDTH)==1);
    color(r,CSS_BORDER_BOTTOM_COLOR,0,0,1); css_cascade_result_destroy(r); css_cascade_reset(c);
    CssSheet *revert=sheet(a,"#target{margin-top:revert!important;color:revert!important}");
    OK(apply(c,CSS_ORIGIN_UA,ua,node,false)); OK(apply(c,CSS_ORIGIN_USER,user,node,false));
    OK(apply(c,CSS_ORIGIN_AUTHOR,author,node,false)); OK(apply(c,CSS_ORIGIN_USER,revert,node,false));
    OK(css_cascade_resolve(c,NULL,&r)); CHECK(number(r,CSS_MARGIN_TOP)==9); color(r,CSS_COLOR,0,0,0);
    css_cascade_result_destroy(r); css_cascade_reset(c);
    size_t baseline=memory.bytes,required=0;
    for (size_t failure=0;;++failure) {
        size_t start=memory.calls; if (failure) memory.fail_at=start+failure;
        AsterStatus status=apply(c,CSS_ORIGIN_AUTHOR,author,node,false); r=NULL;
        if (status==ASTER_OK) status=css_cascade_resolve(c,NULL,&r);
        memory.fail_at=0;
        if (!failure) { CHECK(status==ASTER_OK); required=memory.calls-start; }
        if (status==ASTER_OK) css_cascade_result_destroy(r); else CHECK(status==ASTER_NOMEM && !r);
        css_cascade_reset(c); CHECK(memory.bytes==baseline);
        if (failure==required) break;
    }
    printf("Cascade OOM positions cleaned: %zu\n",required);
    css_cascade_destroy(c); css_sheet_destroy(revert); css_sheet_destroy(child); css_sheet_destroy(inlined);
    css_sheet_destroy(author); css_sheet_destroy(user); css_sheet_destroy(ua); aster_node_release(node);
    OK(aster_document_destroy(doc)); OK(aster_destroy(a)); CHECK(!memory.bytes && !memory.blocks); return 0;
}
