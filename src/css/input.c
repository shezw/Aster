/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "syntax.h"
AsterStatus css_preprocess(CssSyntax *s,const char *text,size_t length)
{
    if (length>UINT32_MAX) return ASTER_LIMIT;
    if (length && !s->input.data) {
        size_t cap=length+1;
        char *buf=aster_allocate(s->owner,cap);
        if (!buf) return ASTER_NOMEM;
        buf[0]=0;
        s->input=(HtmlBuffer){.data=buf,.length=0,.capacity=cap};
    }
    bool skip_lf=false;
    for (size_t i=0;i<length;) {
        if (!skip_lf) {
            size_t run=i;
            while (run<length) {
                unsigned char c=(unsigned char)text[run];
                if (c==0 || c==12 || c==13 || c>=0x80) break;
                ++run;
            }
            if (run>i) {
                if (!html_buffer_append(s->owner,&s->input,text+i,run-i)) return ASTER_NOMEM;
                if (s->input.length>UINT32_MAX) return ASTER_LIMIT;
                i=run;
                if (i==length) break;
            }
        }
        unsigned char lead=(unsigned char)text[i++]; uint32_t cp=lead; unsigned remaining=0;
        unsigned char lower=0x80,upper=0xbf;
        if (lead>=0xc2 && lead<=0xdf) { cp=lead&31; remaining=1; }
        else if (lead>=0xe0 && lead<=0xef) { cp=lead&15; remaining=2; if (lead==0xe0) lower=0xa0; }
        else if (lead>=0xf0 && lead<=0xf4) { cp=lead&7; remaining=3; if (lead==0xf0) lower=0x90; if (lead==0xf4) upper=0x8f; }
        else if (lead>=0x80) cp=0xfffd;
        while (remaining) {
            if (i==length || (unsigned char)text[i]<lower || (unsigned char)text[i]>upper) { cp=0xfffd; break; }
            cp=(cp<<6)|((unsigned char)text[i++]&63); --remaining; lower=0x80; upper=0xbf;
        }
        if (skip_lf && cp==10) { skip_lf=false; continue; }
        skip_lf=cp==13;
        if (cp==13 || cp==12) cp=10;
        else if (!cp || (cp>=0xd800 && cp<=0xdfff)) cp=0xfffd;
        if (!html_buffer_cp(s->owner,&s->input,cp)) return ASTER_NOMEM;
        if (s->input.length>UINT32_MAX) return ASTER_LIMIT;
    }
    return ASTER_OK;
}
bool css_equal(const CssSyntax *s,CssSpan span,const char *text,bool fold)
{
    if (span.length!=strlen(text)) return false;
    const unsigned char *value=(const unsigned char *)html_string(&s->strings)+span.offset;
    for (size_t i=0;i<span.length;++i) if ((fold ? html_lower(value[i]) : value[i])!=(unsigned char)text[i]) return false;
    return true;
}
bool css_open(CssTokenKind kind)
{ return kind==CSS_FUNCTION || kind==CSS_OPEN_PAREN || kind==CSS_OPEN_SQUARE || kind==CSS_OPEN_CURLY; }
void css_syntax_destroy(CssSyntax *s)
{
    if (!s || !s->owner) return;
    html_buffer_free(s->owner,&s->input); html_buffer_free(s->owner,&s->strings);
    aster_free(s->owner,s->tokens); *s=(CssSyntax){0};
}
