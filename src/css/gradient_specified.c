/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "gradient.h"
#include "serialize.h"
#include <math.h>
static AsterStatus put(Aster *a,HtmlBuffer *out,const char *text)
{return html_buffer_append(a,out,text,strlen(text))?ASTER_OK:ASTER_NOMEM;}
static bool word(const CssSyntax *s,CssRange r,const char *text)
{return r.end==r.begin+1&&s->tokens[r.begin].kind==CSS_IDENT&&css_equal(s,s->tokens[r.begin].text,text,true);}
static uint32_t skip(const CssSyntax *s,uint32_t at,uint32_t end)
{uint32_t next=css_skip(s,at);return next>end&&s->tokens[at].match==end&&s->tokens[end].kind==CSS_EOF?end:next;}
static unsigned parts(const CssSyntax *s,CssRange r,CssRange *items,unsigned capacity)
{
    unsigned n=0;for(uint32_t at=css_space(s,r.begin,r.end);at<r.end;){
        if(n==capacity)return 0;uint32_t end=skip(s,at,r.end);if(end>r.end)return 0;
        items[n++]=(CssRange){at,end};at=css_space(s,end,r.end);}return n;
}
static AsterStatus color(Aster *a,const CssSyntax *s,CssRange r,const CssColor *c,HtmlBuffer *out)
{
    if(s->tokens[r.begin].kind==CSS_IDENT)return css_serialize_tokens(a,s,r,true,false,out);
    CssGradientStop stop={0};css_gradient_stop_color(c,&stop);return css_gradient_stop_serialize(a,&stop,NULL,out);
}
static AsterStatus linear(Aster *a,const CssSyntax *s,CssRange r,HtmlBuffer *out)
{
    CssRange p[3];unsigned n=parts(s,r,p,3);if(!n)return ASTER_INVALID;
    if(n==1){const CssNumericContext context={0};CssNumeric value;
        bool zero=s->tokens[p[0].begin].kind==CSS_NUMBER;
        if(!zero&&!css_numeric(s,p[0],CSS_ANGLE_VALUE,false,&context,&value))return ASTER_INVALID;
        if(!zero&&value.value==180&&!value.math)return ASTER_OK;
        if(zero)return put(a,out,"0deg");
        if(!value.math){
            if(value.value==0){AsterStatus status=put(a,out,"0");AsterStringView unit=css_text(s,s->tokens[p[0].begin].text);
                for(size_t i=0;i<unit.length&&status==ASTER_OK;++i){char c=(char)html_lower((unsigned char)unit.data[i]);if(!html_buffer_append(a,out,&c,1))status=ASTER_NOMEM;}return status;}
            return css_serialize_tokens(a,s,p[0],true,false,out);}
        CssNumericExpression *e=NULL;AsterStatus status=css_numeric_compile(a,s,p[0],CSS_ANGLE_VALUE,false,&context,&e);
        if(status==ASTER_OK)status=css_numeric_serialize(e,out);css_numeric_release(e);return status;
    }
    int x=0,y=0;for(unsigned i=1;i<n;++i){if(word(s,p[i],"left"))x=-1;else if(word(s,p[i],"right"))x=1;else y=word(s,p[i],"bottom")?1:-1;}
    if(!x&&y==1)return ASTER_OK;
    AsterStatus status=put(a,out,"to ");if(x&&status==ASTER_OK)status=put(a,out,x>0?"right":"left");
    if(x&&y&&status==ASTER_OK)status=put(a,out," ");if(y&&status==ASTER_OK)status=put(a,out,y>0?"bottom":"top");return status;
}
static AsterStatus radial(Aster *a,const CssSyntax *s,CssRange r,HtmlBuffer *out)
{
    CssRange p[8],sizes[2],center={0};unsigned n=parts(s,r,p,8),count=0;bool circle=false;const char *extent=NULL;
    for(unsigned i=0;i<n;++i){
        if(word(s,p[i],"at")){center=(CssRange){p[i+1].begin,r.end};break;}
        if(word(s,p[i],"circle")){circle=true;continue;}if(word(s,p[i],"ellipse"))continue;
        const char *const names[]={"farthest-corner","closest-side","farthest-side","closest-corner"};unsigned k=0;
        while(k<4&&!word(s,p[i],names[k]))++k;
        if(k<4){if(k)extent=names[k];}else{if(count==2)return ASTER_INVALID;sizes[count++]=p[i];}}
    AsterStatus status=ASTER_OK;bool header=false;
    if(count){for(unsigned i=0;i<count&&status==ASTER_OK;++i){if(i)status=put(a,out," ");if(status==ASTER_OK)status=css_length_specified(a,s,sizes[i],out);}header=true;}
    else{
        if(circle){status=put(a,out,"circle");header=true;}
        if(extent){if(header&&status==ASTER_OK)status=put(a,out," ");if(status==ASTER_OK)status=put(a,out,extent);header=true;}}
    if(center.begin!=center.end&&status==ASTER_OK){
        /* Only literal center/50% components are safely omitted at specified
         * value time; relative lengths and math must retain their syntax. */
        CssRange coords[4];unsigned used=parts(s,center,coords,4);bool middle=used&&used<=2;
        for(unsigned i=0;i<used;++i)middle&=word(s,coords[i],"center")||(coords[i].end==coords[i].begin+1&&s->tokens[coords[i].begin].kind==CSS_PERCENTAGE&&s->tokens[coords[i].begin].number==50);
        if(!middle){status=put(a,out,header?" at ":"at ");if(status==ASTER_OK)status=css_position_specified(a,s,center,out);}}
    return status;
}
static AsterStatus angle_specified(Aster *a,const CssSyntax *s,CssRange r,HtmlBuffer *out)
{
    const CssNumericContext context={0};CssNumeric value;
    bool zero=s->tokens[r.begin].kind==CSS_NUMBER;
    if(zero)return put(a,out,"0deg");
    if(!css_numeric(s,r,CSS_ANGLE_VALUE,false,&context,&value))return ASTER_INVALID;
    if(!value.math){
        if(value.value==0){AsterStatus status=put(a,out,"0");AsterStringView unit=css_text(s,s->tokens[r.begin].text);
            for(size_t i=0;i<unit.length&&status==ASTER_OK;++i){char c=(char)html_lower((unsigned char)unit.data[i]);if(!html_buffer_append(a,out,&c,1))status=ASTER_NOMEM;}return status;}
        return css_serialize_tokens(a,s,r,true,false,out);
    }
    CssNumericExpression *e=NULL;AsterStatus status=css_numeric_compile(a,s,r,CSS_ANGLE_VALUE,false,&context,&e);
    if(status==ASTER_OK)status=css_numeric_serialize(e,out);css_numeric_release(e);return status;
}
static AsterStatus conic_stop_specified(Aster *a,const CssSyntax *s,CssRange r,HtmlBuffer *out)
{
    const CssNumericContext context={0};CssNumeric value;
    if(s->tokens[r.begin].kind==CSS_NUMBER || css_numeric(s,r,CSS_ANGLE_VALUE,false,&context,&value))
        return angle_specified(a,s,r,out);
    return css_length_specified(a,s,r,out);
}
static AsterStatus conic(Aster *a,const CssSyntax *s,CssRange r,HtmlBuffer *out)
{
    CssRange p[8],center={0};unsigned n=parts(s,r,p,8),i=0;AsterStatus status=ASTER_OK;bool header=false;
    if(n>=2 && word(s,p[0],"from")){
        const CssNumericContext context={0};CssNumeric value;
        bool zero=s->tokens[p[1].begin].kind==CSS_NUMBER;
        bool omit=zero || (css_numeric(s,p[1],CSS_ANGLE_VALUE,false,&context,&value) && !value.math && value.value==0);
        if(!omit){
            status=put(a,out,"from ");
            if(status==ASTER_OK)status=angle_specified(a,s,p[1],out);
            header=true;
        }
        i=2;
    }
    if(i<n && word(s,p[i],"at") && i+1<n)center=(CssRange){p[i+1].begin,r.end};
    if(center.begin!=center.end&&status==ASTER_OK){
        CssRange coords[4];unsigned used=parts(s,center,coords,4);bool middle=used&&used<=2;
        for(unsigned k=0;k<used;++k)middle&=word(s,coords[k],"center")||(coords[k].end==coords[k].begin+1&&s->tokens[coords[k].begin].kind==CSS_PERCENTAGE&&s->tokens[coords[k].begin].number==50);
        if(!middle){status=put(a,out,header?" at ":"at ");if(status==ASTER_OK)status=css_position_specified(a,s,center,out);}
    }
    return status;
}
AsterStatus css_gradient_specified(Aster *a,const CssSyntax *s,CssRange r,HtmlBuffer *out)
{
    if(!css_gradient_valid(s,r))return ASTER_INVALID;
    AsterStringView function=css_text(s,s->tokens[r.begin].text);AsterStatus status=ASTER_OK;
    bool is_radial=css_equal(s,s->tokens[r.begin].text,"radial-gradient",true)||css_equal(s,s->tokens[r.begin].text,"repeating-radial-gradient",true);
    bool is_conic=css_equal(s,s->tokens[r.begin].text,"conic-gradient",true)||css_equal(s,s->tokens[r.begin].text,"repeating-conic-gradient",true);
    bool repeating=function.length>10&&html_lower((unsigned char)function.data[0])=='r'&&html_lower((unsigned char)function.data[1])=='e';
    if(repeating)status=put(a,out,"repeating-");if(status==ASTER_OK)status=put(a,out,is_conic?"conic-gradient(":is_radial?"radial-gradient(":"linear-gradient(");
    uint32_t end=s->tokens[r.begin].match,at=css_space(s,r.begin+1,end);bool first=true,any=false;
    while(at<end&&status==ASTER_OK){uint32_t next=at;while(next<end&&s->tokens[next].kind!=CSS_COMMA)next=skip(s,next,end);
        CssRange piece={at,next};while(piece.end>piece.begin&&s->tokens[piece.end-1].kind==CSS_SPACE)--piece.end;
        CssRange p[3];unsigned n=parts(s,piece,p,3);CssColor c;bool colored=n&&css_gradient_color(s,p[0],&c);
        if(first&&!colored){size_t before=out->length;status=is_conic?conic(a,s,piece,out):is_radial?radial(a,s,piece,out):linear(a,s,piece,out);any=out->length!=before;}
        else if(colored){for(unsigned k=0;k<(n==3?2u:1u)&&status==ASTER_OK;++k){if(any)status=put(a,out,", ");any=true;
                if(status==ASTER_OK)status=color(a,s,p[0],&c,out);
                if(n>1){if(status==ASTER_OK)status=put(a,out," ");if(status==ASTER_OK)status=is_conic?conic_stop_specified(a,s,p[k+1],out):css_length_specified(a,s,p[k+1],out);}}}
        else{if(any)status=put(a,out,", ");any=true;if(status==ASTER_OK)status=is_conic?conic_stop_specified(a,s,piece,out):css_length_specified(a,s,piece,out);}
        first=false;at=next<end?css_space(s,next+1,end):end;
    }
    return status==ASTER_OK?put(a,out,")"):status;
}
