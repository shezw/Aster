/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "syntax.h"
#include <limits.h>
static bool integer(const CssToken *t,int32_t *out)
{
    if (!(t->flags&CSS_INTEGER) || t->number<INT32_MIN || t->number>INT32_MAX) return false;
    *out=(int32_t)t->number; return true;
}
static bool digits(AsterStringView text,size_t offset,int32_t *out)
{
    if (offset==text.length) return false;
    uint32_t value=0;
    for (size_t i=offset;i<text.length;++i) {
        unsigned c=(unsigned char)text.data[i];
        if (c<'0' || c>'9' || value>((uint32_t)INT32_MAX+1u-(c-'0'))/10u) return false;
        value=value*10+c-'0';
    }
    *out=value==(uint32_t)INT32_MAX+1u ? INT32_MIN : -(int32_t)value; return true;
}
bool css_anb(const CssSyntax *s,CssRange r,int32_t *a,int32_t *b)
{
    uint32_t i=css_space(s,r.begin,r.end); if (i==r.end) return false;
    const CssToken *t=&s->tokens[i++]; bool positive=false; int sign=0; int32_t av=0,bv=0;
    if (t->kind==CSS_DELIM && css_equal(s,t->text,"+",false)) {
        positive=true; if (i==r.end) return false; t=&s->tokens[i++];
    }
    if (t->kind==CSS_NUMBER) {
        if (positive || !integer(t,&bv) || css_space(s,i,r.end)!=r.end) return false;
        *a=0; *b=bv; return true;
    }
    if (t->kind==CSS_IDENT && !positive && (css_equal(s,t->text,"odd",true) || css_equal(s,t->text,"even",true))) {
        if (css_space(s,i,r.end)!=r.end) return false;
        *a=2; *b=css_equal(s,t->text,"odd",true); return true;
    }
    AsterStringView name=css_text(s,t->text); size_t at=0;
    if (t->kind==CSS_DIMENSION) {
        if (positive || !integer(t,&av)) return false;
    } else if (t->kind==CSS_IDENT) {
        av=1;
        if (name.length && name.data[0]=='-') { if (positive) return false; av=-1; ++at; }
    } else return false;
    if (at==name.length || (name.data[at]!='n' && name.data[at]!='N')) return false;
    ++at;
    if (at<name.length) {
        if (name.data[at++]!='-') return false;
        if (at<name.length) {
            if (!digits(name,at,&bv) || css_space(s,i,r.end)!=r.end) return false;
            *a=av; *b=bv; return true;
        }
        sign=-1;
    }
    i=css_space(s,i,r.end);
    if (i==r.end) { if (sign) return false; *a=av; *b=0; return true; }
    t=&s->tokens[i++];
    if (!sign && t->kind==CSS_DELIM) {
        if (css_equal(s,t->text,"+",false)) sign=1;
        else if (css_equal(s,t->text,"-",false)) sign=-1;
        else return false;
        i=css_space(s,i,r.end); if (i==r.end) return false; t=&s->tokens[i++];
    }
    if (t->kind!=CSS_NUMBER || !integer(t,&bv) || css_space(s,i,r.end)!=r.end) return false;
    AsterStringView repr=css_text(s,t->representation);
    bool has_sign=repr.length && (repr.data[0]=='+' || repr.data[0]=='-');
    if (sign ? has_sign : !has_sign) return false;
    if (sign<0) { if (bv==INT32_MIN) return false; bv=-bv; }
    *a=av; *b=bv; return true;
}
