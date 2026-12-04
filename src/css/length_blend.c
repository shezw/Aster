/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "length_blend.h"
#include "numeric_internal.h"
#include "serialize.h"
#include <math.h>
typedef struct { CssNumericExpression *expression;double weight; } Term;
struct CssLengthBlend { Aster *owner;size_t references,count;double pixels,percent;Term terms[]; };
AsterStatus css_length_parse(Aster *a,const CssSyntax *s,CssRange r,const CssNumericContext *context,bool percent,bool nonnegative,CssLengthValue *out)
{
    if(out)*out=(CssLengthValue){0};
    r.begin=css_space(s,r.begin,r.end);while(r.end>r.begin&&s->tokens[r.end-1].kind==CSS_SPACE)--r.end;
    CssNumeric n;if(!css_numeric(s,r,CSS_LENGTH_VALUE,percent,context,&n)||(!n.math&&nonnegative&&n.value<0))return ASTER_INVALID;
    if(!out)return ASTER_OK;
    if(n.percentage){
        if(r.end==r.begin+1&&s->tokens[r.begin].kind==CSS_PERCENTAGE)*out=(CssLengthValue){.kind=CSS_LENGTH_PERCENT,.data.number=s->tokens[r.begin].number/100};
        else {CssNumericExpression *e=NULL;AsterStatus status=css_numeric_compile(a,s,r,CSS_LENGTH_VALUE,true,context,&e);if(status!=ASTER_OK)return status;
            *out=(CssLengthValue){.kind=CSS_LENGTH_EXPRESSION,.data.expression=e};}
    }else {double value=isnan(n.value)?0:fmax(-1e9,fmin(1e9,n.value));if(nonnegative)value=fmax(0,value);
        *out=(CssLengthValue){.kind=CSS_LENGTH_PX,.data.number=value};}
    return ASTER_OK;
}
AsterStatus css_length_serialize(Aster *a,const CssLengthValue *v,HtmlBuffer *out)
{
    if(v->kind==CSS_LENGTH_BLEND){
        const CssLengthBlend *b=v->data.blend;
        if(!html_buffer_append(a,out,"calc(",5))return ASTER_NOMEM;
        bool first=true;
        for(size_t i=0;i<2+b->count;++i){
            double term=i==0?b->percent*100:i==1?b->pixels:b->terms[i-2].weight;
            if(term==0)continue;
            const char *sign=first?(term<0?"-":""):(term<0?" - ":" + ");
            if(!html_buffer_append(a,out,sign,strlen(sign)))return ASTER_NOMEM;
            AsterStatus status=css_serialize_number(a,fabs(term),out);
            if(status!=ASTER_OK)return status;
            const char *suffix=i==0?"%":i==1?"px":" * ";
            if(!html_buffer_append(a,out,suffix,strlen(suffix)))return ASTER_NOMEM;
            if(i>=2){
                status=css_numeric_serialize_length(b->terms[i-2].expression,out);
                if(status!=ASTER_OK)return status;
            }
            first=false;
        }
        if(first && !html_buffer_append(a,out,"0px",3))return ASTER_NOMEM;
        return html_buffer_append(a,out,")",1)?ASTER_OK:ASTER_NOMEM;
    }
    if(v->kind==CSS_LENGTH_EXPRESSION)return css_numeric_serialize_length(v->data.expression,out);
    if(v->kind!=CSS_LENGTH_PX&&v->kind!=CSS_LENGTH_PERCENT)return ASTER_INVALID;
    AsterStatus status=css_serialize_number(a,v->data.number*(v->kind==CSS_LENGTH_PERCENT?100:1),out);
    const char *unit=v->kind==CSS_LENGTH_PERCENT?"%":"px";
    return status==ASTER_OK?(html_buffer_append(a,out,unit,strlen(unit))?ASTER_OK:ASTER_NOMEM):status;
}
AsterStatus css_length_specified(Aster *a,const CssSyntax *s,CssRange r,HtmlBuffer *out)
{
    if(r.end==r.begin+1&&s->tokens[r.begin].kind==CSS_NUMBER&&s->tokens[r.begin].number==0)
        return html_buffer_append(a,out,"0px",3)?ASTER_OK:ASTER_NOMEM;
    if(r.begin<r.end&&s->tokens[r.begin].kind==CSS_FUNCTION)return css_numeric_specified(a,s,r,CSS_LENGTH_VALUE,true,out);
    return css_serialize_tokens(a,s,r,true,false,out);
}
void css_length_retain(CssLengthValue *v)
{
    if(v->kind==CSS_LENGTH_EXPRESSION)css_numeric_retain(v->data.expression);
    else if(v->kind==CSS_LENGTH_BLEND)++v->data.blend->references;
}
void css_length_release(CssLengthValue *v)
{
    if(v->kind==CSS_LENGTH_EXPRESSION)css_numeric_release(v->data.expression);
    else if(v->kind==CSS_LENGTH_BLEND){CssLengthBlend *b=v->data.blend;
        if(!--b->references){for(size_t i=0;i<b->count;++i)css_numeric_release(b->terms[i].expression);aster_free(b->owner,b);}}
    *v=(CssLengthValue){0};
}
double css_length_resolve(const CssLengthValue *v,double basis)
{
    if(v->kind==CSS_LENGTH_EXPRESSION)return css_numeric_evaluate(v->data.expression,basis);
    if(v->kind==CSS_LENGTH_PERCENT)return v->data.number*basis;
    if(v->kind==CSS_LENGTH_PX)return v->data.number;
    const CssLengthBlend *b=v->data.blend;double result=b->pixels+b->percent*basis;
    for(size_t i=0;i<b->count;++i)result+=b->terms[i].weight*css_numeric_evaluate(b->terms[i].expression,basis);
    return result;
}
static bool owns(Aster *a,const CssLengthValue *v)
{
    if(v->kind==CSS_LENGTH_EXPRESSION)return v->data.expression && v->data.expression->owner==a;
    if(v->kind==CSS_LENGTH_BLEND)return v->data.blend && v->data.blend->owner==a;
    return v->kind<=CSS_LENGTH_PERCENT;
}
bool css_length_equal(const CssLengthValue *a,const CssLengthValue *b)
{
    if(a->kind<=CSS_LENGTH_PERCENT && b->kind<=CSS_LENGTH_PERCENT && a->data.number==0 && b->data.number==0)return true;
    if(a->kind!=b->kind)return false;
    if(a->kind==CSS_LENGTH_EXPRESSION)return css_numeric_equal(a->data.expression,b->data.expression);
    if(a->kind==CSS_LENGTH_BLEND){const CssLengthBlend *x=a->data.blend,*y=b->data.blend;
        if(x==y)return true;if(x->count!=y->count || x->pixels!=y->pixels || x->percent!=y->percent)return false;
        for(size_t i=0;i<x->count;++i)if(x->terms[i].weight!=y->terms[i].weight || !css_numeric_equal(x->terms[i].expression,y->terms[i].expression))return false;
        return true;}
    return a->data.number==b->data.number;
}
uint64_t css_length_hash(const CssLengthValue *v)
{
    uint64_t data=0;
    if(v->kind==CSS_LENGTH_EXPRESSION)data=css_numeric_hash(v->data.expression);
    else if(v->kind==CSS_LENGTH_BLEND){
        const CssLengthBlend *b=v->data.blend;
        for(size_t i=0;i<b->count+2;++i){
            double n=i==0?b->pixels:i==1?b->percent:b->terms[i-2].weight;
            uint64_t bits=0;if(n!=0)memcpy(&bits,&n,sizeof(bits));
            data=(data^bits)*UINT64_C(1099511628211);
            if(i>=2)data=(data^css_numeric_hash(b->terms[i-2].expression))*UINT64_C(1099511628211);
        }
    }
    else if(v->kind==CSS_LENGTH_PX||v->kind==CSS_LENGTH_PERCENT){double n=v->data.number==0?0:v->data.number;memcpy(&data,&n,sizeof(n));}
    return (data^(uint64_t)v->kind)*UINT64_C(1099511628211);
}
typedef struct { double pixels,percent;size_t count;const Term *terms;Term single; } Terms;
static AsterStatus terms(const CssLengthValue *v,Terms *out)
{
    *out=(Terms){0};
    if(v->kind==CSS_LENGTH_PX)out->pixels=v->data.number;
    else if(v->kind==CSS_LENGTH_PERCENT)out->percent=v->data.number;
    else if(v->kind==CSS_LENGTH_EXPRESSION){
        bool linear;AsterStatus status=css_numeric_affine(v->data.expression,&out->pixels,&out->percent,&linear);
        if(status!=ASTER_OK)return status;
        if(!linear){out->single=(Term){v->data.expression,1};out->terms=&out->single;out->count=1;}
    }else{CssLengthBlend *b=v->data.blend;out->pixels=b->pixels;out->percent=b->percent;out->terms=b->terms;out->count=b->count;}
    return ASTER_OK;
}
AsterStatus css_length_equivalent(const CssLengthValue *a,const CssLengthValue *b,bool *out)
{
    *out=css_length_equal(a,b);if(*out)return ASTER_OK;
    Terms x,y;AsterStatus status=terms(a,&x);if(status==ASTER_OK)status=terms(b,&y);if(status!=ASTER_OK)return status;
    if(x.pixels!=y.pixels || x.percent!=y.percent || x.count!=y.count)return ASTER_OK;
    for(size_t i=0;i<x.count;++i){size_t j=0;
        while(j<y.count && (x.terms[i].weight!=y.terms[j].weight || !css_numeric_equal(x.terms[i].expression,y.terms[j].expression)))++j;
        if(j==y.count)return ASTER_OK;
    }
    *out=true;return ASTER_OK;
}
static void append(CssLengthBlend *b,const Terms *source,double weight)
{
    for(size_t i=0;i<source->count;++i){const Term *term=&source->terms[i];double w=term->weight*weight;if(w==0)continue;
        size_t j=0;while(j<b->count && !css_numeric_equal(b->terms[j].expression,term->expression))++j;
        if(j<b->count)b->terms[j].weight+=w;
        else{b->terms[b->count++]=(Term){term->expression,w};css_numeric_retain(term->expression);}}
}
AsterStatus css_length_blend(Aster *a,const CssLengthValue *from,const CssLengthValue *to,double progress,CssLengthValue *out)
{
    if(!a || !from || !to || !out || out==from || out==to)return ASTER_INVALID;
    *out=(CssLengthValue){0};if(!isfinite(progress) || !owns(a,from) || !owns(a,to))return ASTER_INVALID;
    if(progress==0 || progress==1 || css_length_equal(from,to)){*out=progress==1?*to:*from;css_length_retain(out);return ASTER_OK;}
    Terms x,y;AsterStatus status=terms(from,&x);if(status==ASTER_OK)status=terms(to,&y);if(status!=ASTER_OK)return status;
    double pixels=x.pixels+(y.pixels-x.pixels)*progress,percent=x.percent+(y.percent-x.percent)*progress;
    if(!x.count && !y.count && (!pixels || !percent)){
        *out=(CssLengthValue){.data.number=percent?percent:pixels,.kind=percent?CSS_LENGTH_PERCENT:CSS_LENGTH_PX};return ASTER_OK;}
    if(x.count>SIZE_MAX-y.count || x.count+y.count>(SIZE_MAX-sizeof(CssLengthBlend))/sizeof(Term))return ASTER_LIMIT;
    CssLengthBlend *b=aster_allocate(a,sizeof(*b)+(x.count+y.count)*sizeof(Term));if(!b)return ASTER_NOMEM;
    *b=(CssLengthBlend){.owner=a,.references=1,.pixels=pixels,.percent=percent};append(b,&x,1-progress);append(b,&y,progress);
    size_t kept=0;for(size_t i=0;i<b->count;++i){
        if(b->terms[i].weight==0)css_numeric_release(b->terms[i].expression);else b->terms[kept++]=b->terms[i];}b->count=kept;
    *out=(CssLengthValue){.data.blend=b,.kind=CSS_LENGTH_BLEND};return ASTER_OK;
}
