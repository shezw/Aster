/* Aster | A S T E R | 2026-11-27
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aspect_ratio.h"
#include "serialize.h"
#include <math.h>

static bool automatic(const CssSyntax *s,uint32_t at)
{
    return s->tokens[at].kind==CSS_IDENT && css_equal(s,s->tokens[at].text,"auto",true);
}

bool css_aspect_ratio(const CssSyntax *s,CssRange r,const CssNumericContext *context,CssAspectRatio *out)
{
    uint32_t at=css_space(s,r.begin,r.end);
    CssAspectRatio ratio={.parts={0,1}};
    if(at<r.end && automatic(s,at)){
        ratio.automatic=true;
        at=css_space(s,at+1,r.end);
    }
    for(unsigned i=0;i<2;++i){
        if(at==r.end)return false;
        uint32_t end=css_skip(s,at);
        if(end>r.end)return false;
        CssNumeric n;
        ratio.source[i]=(CssRange){at,end};
        if(!css_numeric(s,ratio.source[i],CSS_NUMBER_VALUE,false,context,&n) || (!n.math && n.value<0))return false;
        ratio.parts[i]=fmax(0,n.value);
        at=css_space(s,end,r.end);
        if(i || at==r.end || s->tokens[at].kind!=CSS_DELIM || !css_equal(s,s->tokens[at].text,"/",false))break;
        at=css_space(s,at+1,r.end);
    }
    if(!ratio.automatic && at<r.end && automatic(s,at)){
        ratio.automatic=true;
        at=css_space(s,at+1,r.end);
    }
    if(at!=r.end)return false;
    if(out)*out=ratio;
    return true;
}

AsterStatus css_aspect_ratio_serialize(Aster *a,const double parts[2],bool auto_first,
    const CssSyntax *s,const CssRange source[2],HtmlBuffer *out)
{
    if(auto_first && !html_buffer_append(a,out,"auto ",5))return ASTER_NOMEM;
    for(unsigned i=0;i<2;++i){
        if(i && !html_buffer_append(a,out," / ",3))return ASTER_NOMEM;
        AsterStatus status;
        if(s && source[i].end>source[i].begin && s->tokens[source[i].begin].kind==CSS_FUNCTION)
            status=css_numeric_specified(a,s,source[i],CSS_NUMBER_VALUE,false,out);
        else if(isinf(parts[i]))status=html_buffer_append(a,out,"infinity",8)?ASTER_OK:ASTER_NOMEM;
        else status=css_serialize_number(a,parts[i],out);
        if(status!=ASTER_OK)return status;
    }
    return ASTER_OK;
}
