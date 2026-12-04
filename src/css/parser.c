/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "syntax.h"
uint32_t css_skip(const CssSyntax *s,uint32_t i)
{ return css_open(s->tokens[i].kind) ? s->tokens[i].match+1 : i+1; }
uint32_t css_space(const CssSyntax *s,uint32_t i,uint32_t end)
{ while (i<end && s->tokens[i].kind==CSS_SPACE) ++i; return i; }
static uint32_t trim(const CssSyntax *s,uint32_t begin,uint32_t end)
{ while (end>begin && s->tokens[end-1].kind==CSS_SPACE) --end; return end; }
static bool custom(const CssSyntax *s,CssSpan span)
{ AsterStringView v=css_text(s,span); return v.length>=2 && v.data[0]=='-' && v.data[1]=='-'; }
bool css_declaration(const CssSyntax *s,CssRange r,CssItem *out)
{
    uint32_t i=css_space(s,r.begin,r.end);
    if (i==r.end || s->tokens[i].kind!=CSS_IDENT) return false;
    CssItem item={.kind=CSS_DECLARATION,.name=s->tokens[i++].text};
    i=css_space(s,i,r.end);
    if (i==r.end || s->tokens[i++].kind!=CSS_COLON) return false;
    item.prelude.begin=css_space(s,i,r.end); item.prelude.end=trim(s,item.prelude.begin,r.end);
    uint32_t end=item.prelude.end;
    if (end>item.prelude.begin && s->tokens[end-1].kind==CSS_IDENT && css_equal(s,s->tokens[end-1].text,"important",true)) {
        uint32_t bang=trim(s,item.prelude.begin,end-1);
        if (bang>item.prelude.begin && s->tokens[bang-1].kind==CSS_DELIM && css_equal(s,s->tokens[bang-1].text,"!",false)) {
            item.important=true; item.prelude.end=trim(s,item.prelude.begin,bang-1);
        }
    }
    unsigned values=0; bool curly=false;
    for (i=item.prelude.begin;i<item.prelude.end;i=css_skip(s,i)) {
        CssTokenKind k=s->tokens[i].kind;
        if (k==CSS_SEMICOLON || k==CSS_CLOSE_CURLY) return false;
        if (k==CSS_OPEN_CURLY) curly=true;
        if (k!=CSS_SPACE) ++values;
    }
    if (curly && values>1 && !custom(s,item.name)) return false;
    *out=item; return true;
}
static CssItem rule(const CssSyntax *s,CssRange *r,bool nested)
{
    uint32_t i=r->begin;
    CssItem item={.kind=s->tokens[i].kind==CSS_AT ? CSS_AT_RULE : CSS_RULE};
    if (item.kind==CSS_AT_RULE) item.name=s->tokens[i++].text;
    item.prelude.begin=i;
    for (;i<r->end;i=css_skip(s,i)) {
        CssTokenKind k=s->tokens[i].kind;
        if (k==CSS_OPEN_CURLY) {
            item.prelude.end=i; item.block=(CssRange){i+1,s->tokens[i].match}; item.has_block=true;
            r->begin=css_skip(s,i);
            uint32_t first=css_space(s,item.prelude.begin,i);
            if (item.kind==CSS_RULE && first<i && s->tokens[first].kind==CSS_IDENT && custom(s,s->tokens[first].text)) {
                uint32_t colon=css_space(s,first+1,i);
                if (colon<i && s->tokens[colon].kind==CSS_COLON) item.kind=CSS_INVALID_ITEM;
            }
            return item;
        }
        if ((k==CSS_SEMICOLON && (item.kind==CSS_AT_RULE || nested)) || (nested && k==CSS_CLOSE_CURLY)) {
            item.prelude.end=i; r->begin=i+1;
            if (item.kind!=CSS_AT_RULE) item.kind=CSS_INVALID_ITEM;
            return item;
        }
    }
    item.prelude.end=r->end; r->begin=r->end;
    if (item.kind!=CSS_AT_RULE) item.kind=CSS_INVALID_ITEM;
    return item;
}
bool css_next_item(const CssSyntax *s,CssRange *r,CssParseMode mode,CssItem *out)
{
    bool declarations=mode==CSS_DECLARATIONS || mode==CSS_BLOCK_CONTENTS;
    while (r->begin<r->end) {
        CssTokenKind k=s->tokens[r->begin].kind;
        if (k==CSS_SPACE || (declarations && k==CSS_SEMICOLON) ||
            (mode==CSS_STYLESHEET && (k==CSS_CDO || k==CSS_CDC))) { ++r->begin; continue; }
        if (k==CSS_EOF || (mode==CSS_BLOCK_CONTENTS && k==CSS_CLOSE_CURLY)) { r->begin=r->end; return false; }
        if (k==CSS_AT || !declarations) { *out=rule(s,r,declarations); return true; }
        uint32_t end=r->begin;
        while (end<r->end && s->tokens[end].kind!=CSS_SEMICOLON &&
            (mode!=CSS_BLOCK_CONTENTS || s->tokens[end].kind!=CSS_CLOSE_CURLY)) end=css_skip(s,end);
        if (end>r->end) end=r->end;
        if (css_declaration(s,(CssRange){r->begin,end},out)) { r->begin=end; return true; }
        if (mode==CSS_BLOCK_CONTENTS) *out=rule(s,r,true);
        else { *out=(CssItem){.kind=CSS_INVALID_ITEM}; r->begin=end; }
        return true;
    }
    return false;
}
