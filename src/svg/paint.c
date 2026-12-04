/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "style.h"
#include "../css/serialize.h"
static CssRange trim(const CssSyntax *s,CssRange r)
{r.begin=css_space(s,r.begin,r.end);while(r.end>r.begin && s->tokens[r.end-1].kind==CSS_SPACE)--r.end;return r;}
static bool none(const CssSyntax *s,CssRange r)
{return r.end==r.begin+1 && s->tokens[r.begin].kind==CSS_IDENT && css_equal(s,s->tokens[r.begin].text,"none",true);}
static bool url(const CssSyntax *s,CssRange r,AsterStringView *text,CssRange *tail)
{
    if(r.begin==r.end)return false;const CssToken *t=s->tokens+r.begin;uint32_t next;
    if(t->kind==CSS_URL){*text=css_text(s,t->text);next=r.begin+1;}
    else if(t->kind==CSS_FUNCTION && css_equal(s,t->text,"url",true) && t->match<=r.end){
        CssRange inner=trim(s,(CssRange){r.begin+1,t->match});
        if(inner.end!=inner.begin+1 || s->tokens[inner.begin].kind!=CSS_STRING)return false;
        *text=css_text(s,s->tokens[inner.begin].text);next=t->match<r.end?t->match+1:r.end;
    }else return false;
    *tail=trim(s,(CssRange){next,r.end});return true;
}
bool svg_paint_valid(const CssSyntax *s,CssRange r,bool reference_only)
{
    r=trim(s,r);if(r.begin==r.end)return false;
    if(none(s,r))return true;
    CssColor color;if(!reference_only && css_color(s,r,&color))return true;
    AsterStringView text;CssRange tail;
    if(!url(s,r,&text,&tail))return false;
    return tail.begin==tail.end || (!reference_only && (none(s,tail) || css_color(s,tail,&color)));
}
AsterStatus svg_paint_compute(Aster *a,const CssSyntax *s,CssRange r,bool reference_only,SvgComputedPaint **out)
{
    *out=NULL;r=trim(s,r);AsterStringView text;CssRange tail;
    if(!url(s,r,&text,&tail) || (reference_only && tail.begin!=tail.end))return ASTER_INVALID;
    SvgComputedPaint *p=aster_allocate(a,sizeof(*p)+text.length+1);if(!p)return ASTER_NOMEM;
    *p=(SvgComputedPaint){.owner=a,.references=1,.length=text.length,.fallback={.kind=CSS_COMPUTED_KEYWORD},.has_fallback=tail.begin!=tail.end};
    memcpy(p->url,text.data,text.length);p->url[text.length]=0;
    if(p->has_fallback && !none(s,tail)){
        CssColor c;if(!css_color(s,tail,&c)){aster_free(a,p);return ASTER_INVALID;}
        css_computed_color(&c,&p->fallback);
    }
    *out=p;return ASTER_OK;
}
void svg_paint_release(SvgComputedPaint *p)
{if(p && --p->references==0)aster_free(p->owner,p);}
AsterStatus svg_paint_serialize(const CssComputed *s,CssProperty property,const SvgComputedPaint *p,HtmlBuffer *out)
{
    if(!html_buffer_append(s->owner,out,"url(",4))return ASTER_NOMEM;
    AsterStatus status=css_serialize_string(s->owner,(AsterStringView){p->url,p->length},out);
    if(status==ASTER_OK && !html_buffer_cp(s->owner,out,')'))status=ASTER_NOMEM;
    if(status==ASTER_OK && p->has_fallback){
        if(!html_buffer_cp(s->owner,out,' '))status=ASTER_NOMEM;
        else status=css_value_serialize(s,property,&p->fallback,out);
    }
    return status;
}
