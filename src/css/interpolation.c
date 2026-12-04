/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "interpolation.h"
#include "ok_color.h"
#include "computed_value.h"
#include <math.h>
/* CSS Color 4 carries missing analogous components into the interpolation
 * space before borrowing from the other endpoint. */
static CssComputedValue interpolation_lab(const CssComputedValue *value)
{
    CssComputedValue result=*value;
    if (value->keyword==CSS_OKLAB) return result;
    result.keyword=CSS_OKLAB;
    if (value->keyword==CSS_OKLCH) {
        css_oklch_to_oklab(value->data.color,result.data.color);
        result.modifier=(value->modifier&9)|((value->modifier&6)==6?6:0);
    } else {
        css_srgb_to_oklab(value->data.color,result.data.color);
        result.modifier=(value->modifier&8)|((value->modifier&7)==7?7:0);
    }
    return result;
}
bool css_motion_interpolate(const CssComputedValue *a,const CssComputedValue *b,double progress,CssComputedValue *out)
{
    if(!a || !b || !out || !isfinite(progress))return false;
    if(a->kind==CSS_COMPUTED_NUMBER && b->kind==CSS_COMPUTED_NUMBER){
        *out=(CssComputedValue){.kind=CSS_COMPUTED_NUMBER,.data.number=fmax(0,fmin(1,a->data.number+(b->data.number-a->data.number)*progress))};return true;
    }
    if(a->kind!=CSS_COMPUTED_COLOR || b->kind!=CSS_COMPUTED_COLOR)return false;
    bool lab=css_ok_space(a->keyword) || css_ok_space(b->keyword);
    CssComputedValue left,right;
    if (lab) { left=interpolation_lab(a); right=interpolation_lab(b); a=&left; b=&right; }
    unsigned missing=a->modifier&b->modifier;double from[4],to[4];
    for(unsigned i=0;i<4;++i){unsigned bit=1u<<i;
        from[i]=a->modifier&bit?b->data.color[i]:a->data.color[i];
        to[i]=b->modifier&bit?a->data.color[i]:b->data.color[i];}
    /* Borrow missing channels before premultiplication. Missing alpha at both
     * ends leaves the channels unpremultiplied and alpha unresolved. */
    double x=missing&8?1:from[3],y=missing&8?1:to[3],alpha=x+(y-x)*progress;
    *out=(CssComputedValue){.kind=CSS_COMPUTED_COLOR,.keyword=lab?CSS_OKLAB:CSS_SRGB,.modifier=(uint16_t)missing};
    out->data.color[3]=(float)(missing&8?0:fmax(0,fmin(1,alpha)));
    for(unsigned i=0;i<3;++i){double value=from[i]*x+(to[i]*y-from[i]*x)*progress;
        if(alpha!=0)value/=alpha;
        out->data.color[i]=(float)(missing&(1u<<i)?0:lab?value:fmax(0,fmin(1,value)));}
    return true;
}

bool css_size_interpolable(const CssComputedValue *value)
{
    return value->kind==CSS_COMPUTED_NUMBER || value->kind==CSS_COMPUTED_PERCENT ||
        value->kind==CSS_COMPUTED_EXPRESSION || value->kind==CSS_COMPUTED_LENGTH_BLEND;
}
static CssLengthValue size_length(const CssComputedValue *value)
{
    if(value->kind==CSS_COMPUTED_LENGTH_BLEND)return value->data.length;
    if(value->kind==CSS_COMPUTED_EXPRESSION)
        return (CssLengthValue){.kind=CSS_LENGTH_EXPRESSION,.data.expression=value->data.expression};
    return (CssLengthValue){.kind=value->kind==CSS_COMPUTED_PERCENT?CSS_LENGTH_PERCENT:CSS_LENGTH_PX,
        .data.number=value->data.number};
}
AsterStatus css_size_interpolate(Aster *owner,const CssComputedValue *from,const CssComputedValue *to,
    double progress,CssComputedValue *out)
{
    if(!css_size_interpolable(from) || !css_size_interpolable(to)){
        *out=progress<0.5?*from:*to;css_value_retain(out);return ASTER_OK;
    }
    if(from->kind==to->kind && (from->kind==CSS_COMPUTED_NUMBER || from->kind==CSS_COMPUTED_PERCENT)){
        *out=(CssComputedValue){.kind=from->kind,
            .data.number=fmax(0,from->data.number+(to->data.number-from->data.number)*progress)};
        return ASTER_OK;
    }
    CssLengthValue left=size_length(from),right=size_length(to),sample;
    AsterStatus status=css_length_blend(owner,&left,&right,progress,&sample);
    if(status!=ASTER_OK)return status;
    switch(sample.kind){
    case CSS_LENGTH_EXPRESSION:*out=(CssComputedValue){.kind=CSS_COMPUTED_EXPRESSION,.data.expression=sample.data.expression};break;
    case CSS_LENGTH_BLEND:*out=(CssComputedValue){.kind=CSS_COMPUTED_LENGTH_BLEND,.data.length=sample};break;
    default:*out=(CssComputedValue){.kind=sample.kind==CSS_LENGTH_PERCENT?CSS_COMPUTED_PERCENT:CSS_COMPUTED_NUMBER,
        .data.number=fmax(0,sample.data.number)};break;
    }
    return ASTER_OK;
}
