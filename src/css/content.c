/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "content.h"
typedef struct {CssSpan name,fallback;bool has_fallback;} ContentAttribute;
static bool attribute(const CssSyntax *s,uint32_t begin,uint32_t end,ContentAttribute *out)
{
    const CssToken *token=&s->tokens[begin];
    if(token->kind!=CSS_FUNCTION || !css_equal(s,token->text,"attr",true) || token->match>end)return false;
    uint32_t stop=token->match,i=css_space(s,begin+1,stop);*out=(ContentAttribute){0};
    if(i==stop || s->tokens[i].kind!=CSS_IDENT)return false;
    out->name=s->tokens[i++].text;i=css_space(s,i,stop);
    if(i<stop && s->tokens[i].kind==CSS_IDENT && css_equal(s,s->tokens[i].text,"raw-string",true))i=css_space(s,i+1,stop);
    if(i==stop)return true;
    if(s->tokens[i].kind!=CSS_COMMA)return false;i=css_space(s,i+1,stop);
    if(i==stop){out->has_fallback=true;return true;}
    if(i==stop || s->tokens[i].kind!=CSS_STRING)return false;
    out->has_fallback=true;out->fallback=s->tokens[i++].text;return css_space(s,i,stop)==stop;
}
bool css_content_valid(const CssSyntax *s,CssRange r)
{
    bool any=false;
    for(uint32_t i=css_space(s,r.begin,r.end);i<r.end;i=css_space(s,css_skip(s,i),r.end)){
        ContentAttribute a;
        if(s->tokens[i].kind!=CSS_STRING && !attribute(s,i,r.end,&a))return false;
        any=true;
    }
    return any;
}
AsterStatus css_content_compute(Aster *owner,const CssSyntax *s,CssRange r,const AsterNode *node,HtmlBuffer *out)
{
    if(!css_content_valid(s,r))return ASTER_INVALID;
    for(uint32_t i=css_space(s,r.begin,r.end);i<r.end;i=css_space(s,css_skip(s,i),r.end)){
        AsterStringView text;
        if(s->tokens[i].kind==CSS_STRING)text=css_text(s,s->tokens[i].text);
        else {
            ContentAttribute a;if(!attribute(s,i,r.end,&a))return ASTER_INVALID;
            AsterStringView name=css_text(s,a.name);HtmlBuffer terminated={0};
            if(!html_buffer_append(owner,&terminated,name.data,name.length))return ASTER_NOMEM;
            bool found=false;text=aster_node_attribute(node,html_string(&terminated),&found);
            html_buffer_free(owner,&terminated);
            if(!found && a.has_fallback)text=css_text(s,a.fallback);
        }
        if(!html_buffer_append(owner,out,text.data,text.length))return ASTER_NOMEM;
    }
    return ASTER_OK;
}
