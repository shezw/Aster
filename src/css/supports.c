/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "supports.h"
#include "font_face.h"
#include "capabilities.h"
#include "variables.h"
#include "selector_internal.h"
enum { ANY_VALUE=1, VALID=2, MATCH=4 };
static bool declaration(const CssSyntax *s,AsterStringView name,CssRange r)
{
    CssProperty p=css_property_find(name);
    if (p==CSS_CUSTOM_PROPERTY) return css_variable_value(s,r,NULL);
    CssExpansion expansion;
    return css_expand(p,s,r,&expansion) && css_expansion_supported(s,&expansion);
}
AsterStatus css_supports_property(Aster *owner,AsterStringView name,AsterStringView value,bool *matches)
{
    if (!matches) return ASTER_INVALID;
    *matches=false;
    if (!owner || (!name.data && name.length) || (!value.data && value.length)) return ASTER_INVALID;
    if (css_property_find(name)==CSS_UNKNOWN_PROPERTY) return ASTER_OK;
    CssSyntax s; AsterStatus status=css_tokenize(owner,value.data,value.length,false,&s);
    if (status==ASTER_OK) *matches=declaration(&s,name,(CssRange){0,(uint32_t)s.count-1});
    css_syntax_destroy(&s); return status;
}
static bool word(const CssSyntax *s,uint32_t i,const char *name)
{ return s->tokens[i].kind==CSS_IDENT && css_equal(s,s->tokens[i].text,name,true); }
/* All operands are visited even after the result is known: invalid syntax
 * must invalidate the whole condition, including an otherwise true OR. */
static unsigned condition(const CssSyntax *s,CssRange r,const unsigned char *values,uint32_t base)
{
    uint32_t at=css_space(s,r.begin,r.end); if (at==r.end) return 0;
    bool negate=word(s,at,"not"),result=false; unsigned operation=0,count=0;
    if (negate) at=css_space(s,at+1,r.end);
    for (;;) {
        if (at==r.end || !(values[at-base]&VALID) || css_skip(s,at)>r.end+1) return 0;
        bool value=(values[at-base]&MATCH)!=0;
        result=!count ? value : operation==1 ? result && value : result || value;
        ++count; at=css_skip(s,at); if (at>r.end) at=r.end;
        at=css_space(s,at,r.end); if (at==r.end) break;
        if (negate) return 0;
        unsigned next=word(s,at,"and") ? 1 : word(s,at,"or") ? 2 : 0;
        if (!next || (operation && next!=operation)) return 0;
        operation=next; at=css_space(s,at+1,r.end);
    }
    return VALID|((negate ? !result : result) ? MATCH : 0);
}
static AsterStatus selector(const CssSyntax *s,CssRange r,bool *matches)
{
    *matches=false; uint32_t begin=s->tokens[r.begin].start,end=s->tokens[r.end].start;
    AsterSelector *compiled=NULL;
    AsterStatus status=css_selector_compile_strict(s->owner,s->input.data+begin,end-begin,&compiled);
    if (status==ASTER_INVALID) return ASTER_OK;
    if (status!=ASTER_OK) return status;
    uint32_t first=compiled->lists[compiled->root].first;
    *matches=first!=SEL_NONE && compiled->branches[first].next==SEL_NONE;
    /* Advertise only the generated boxes implemented by the view. */
    for (size_t i=0;i<compiled->test_count && *matches;++i)
        if (compiled->tests[i].kind==SEL_PSEUDO_ELEMENT && !compiled->tests[i].a) *matches=false;
    aster_selector_destroy(compiled); return ASTER_OK;
}
AsterStatus css_supports_condition(const CssSyntax *s,CssRange r,bool implied,bool *valid,bool *matches)
{
    if (!valid || !matches) return ASTER_INVALID;
    *valid=*matches=false;
    if (!s || r.begin>r.end || r.end>=s->count) return ASTER_INVALID;
    if (r.begin==r.end) return ASTER_OK;
    unsigned char *values=aster_allocate(s->owner,r.end-r.begin); if (!values) return ASTER_NOMEM;
    AsterStatus status=ASTER_OK;
    /* Postorder over the tokenizer's matched blocks. One byte per token, no
     * recursive C stack and no reparsing nested condition substrings. */
    for (uint32_t i=r.end;i>r.begin && status==ASTER_OK;) {
        --i; const CssToken *t=&s->tokens[i]; unsigned result=0;
        if (!css_open(t->kind)) {
            if (t->kind!=CSS_BAD_STRING && t->kind!=CSS_BAD_URL && t->kind!=CSS_EOF &&
                t->kind!=CSS_CLOSE_PAREN && t->kind!=CSS_CLOSE_SQUARE && t->kind!=CSS_CLOSE_CURLY) result=ANY_VALUE;
        } else if (t->match<=r.end) {
            CssRange inner={i+1,t->match}; bool any=true;
            for (uint32_t at=inner.begin;at<inner.end;at=css_skip(s,at))
                if (!(values[at-r.begin]&ANY_VALUE)) { any=false; break; }
            if (any) {
                result=ANY_VALUE;
                if (t->kind==CSS_FUNCTION || t->kind==CSS_OPEN_PAREN) result|=VALID;
                if (t->kind==CSS_OPEN_PAREN) {
                    unsigned nested=condition(s,inner,values,r.begin); CssItem item;
                    if (nested&VALID) result|=nested;
                    else if (css_declaration(s,inner,&item) && declaration(s,css_text(s,item.name),item.prelude)) result|=MATCH;
                } else if (t->kind==CSS_FUNCTION && css_equal(s,t->text,"named-feature",true)) {
                    uint32_t name=css_space(s,inner.begin,inner.end);
                    if(name<inner.end && word(s,name,"single-axis-scroll-container") &&
                       css_space(s,name+1,inner.end)==inner.end)result|=MATCH;
                } else if (ASTER_CSS_TEXT_RENDERING && t->kind==CSS_FUNCTION &&
                           (css_equal(s,t->text,"font-format",true) || css_equal(s,t->text,"font-tech",true))) {
                    uint32_t name=css_space(s,inner.begin,inner.end);
                    if(name<inner.end && s->tokens[name].kind==CSS_IDENT && css_space(s,name+1,inner.end)==inner.end){
                        bool format=css_equal(s,t->text,"font-format",true);
                        if(format?css_font_format_supported(s,&s->tokens[name]):css_font_tech_supported(s,&s->tokens[name]))result|=MATCH;
                    }
                } else if (t->kind==CSS_FUNCTION && css_equal(s,t->text,"selector",true)) {
                    bool supported=false; status=selector(s,inner,&supported); if (supported) result|=MATCH;
                }
            }
        }
        values[i-r.begin]=(unsigned char)result;
    }
    if (status==ASTER_OK) {
        unsigned result=condition(s,r,values,r.begin); *valid=(result&VALID)!=0; *matches=(result&MATCH)!=0;
    }
    aster_free(s->owner,values);
    if (status==ASTER_OK && implied && !*matches) {
        /* The single-argument API literally wraps the source and parses it
         * again. Merely trying a declaration misses, for example,
         * "color:red) and (color:blue", and an EOF escape can change tokens. */
        uint32_t begin=r.begin ? s->tokens[r.begin].start : 0,end=s->tokens[r.end].start;
        HtmlBuffer wrapped={0}; CssSyntax second={0}; bool second_valid=false;
        if (!html_buffer_append(s->owner,&wrapped,"(",1) ||
            !html_buffer_append(s->owner,&wrapped,s->input.data+begin,end-begin) ||
            !html_buffer_append(s->owner,&wrapped,")",1)) status=ASTER_NOMEM;
        if (status==ASTER_OK) status=css_tokenize(s->owner,wrapped.data,wrapped.length,false,&second);
        /* This is one bounded retry, never recursion proportional to input. */
        if (status==ASTER_OK) status=css_supports_condition(&second,(CssRange){0,(uint32_t)second.count-1},false,&second_valid,matches);
        if (second_valid) *valid=true;
        css_syntax_destroy(&second); html_buffer_free(s->owner,&wrapped);
    }
    return status;
}
