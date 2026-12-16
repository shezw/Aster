/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "interpolation.h"
#include "filter.h"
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

static AsterFilterOp filter_identity(AsterFilterKind kind)
{
    AsterFilterOp op={.kind=kind};
    if(kind==ASTER_FILTER_BRIGHTNESS || kind==ASTER_FILTER_CONTRAST ||
       kind==ASTER_FILTER_OPACITY || kind==ASTER_FILTER_SATURATE)op.amount=1;
    return op;
}
static bool filter_bounded(AsterFilterKind kind)
{
    return kind==ASTER_FILTER_OPACITY || kind==ASTER_FILTER_SEPIA ||
           kind==ASTER_FILTER_INVERT || kind==ASTER_FILTER_GRAYSCALE;
}
static bool filter_lists_compatible(const CssFilterList *a,const CssFilterList *b)
{
    size_t na=a?a->count:0,nb=b?b->count:0,common=na<nb?na:nb;
    for(size_t i=0;i<common;++i){
        if(a->ops[i].kind!=b->ops[i].kind)return false;
        if(a->ops[i].kind==ASTER_FILTER_DROP_SHADOW && a->ops[i].current_color!=b->ops[i].current_color)return false;
    }
    return true;
}
bool css_filter_interpolable(const CssComputedValue *from,const CssComputedValue *to)
{
    if(!from || !to)return false;
    bool a_ok=from->kind==CSS_COMPUTED_FILTER || from->kind==CSS_COMPUTED_KEYWORD;
    bool b_ok=to->kind==CSS_COMPUTED_FILTER || to->kind==CSS_COMPUTED_KEYWORD;
    if(!a_ok || !b_ok)return false;
    const CssFilterList *a=from->kind==CSS_COMPUTED_FILTER?from->data.filter:NULL;
    const CssFilterList *b=to->kind==CSS_COMPUTED_FILTER?to->data.filter:NULL;
    return filter_lists_compatible(a,b);
}
AsterStatus css_filter_interpolate(Aster *owner,const CssComputedValue *from,const CssComputedValue *to,
    double progress,CssComputedValue *out)
{
    if(!owner || !from || !to || !out || !isfinite(progress))return ASTER_INVALID;
    if(!css_filter_interpolable(from,to)){
        *out=progress<0.5?*from:*to;css_value_retain(out);return ASTER_OK;
    }
    if(progress<=0 && from->kind==CSS_COMPUTED_KEYWORD){*out=*from;return ASTER_OK;}
    if(progress>=1 && to->kind==CSS_COMPUTED_KEYWORD){*out=*to;return ASTER_OK;}
    const CssFilterList *a=from->kind==CSS_COMPUTED_FILTER?from->data.filter:NULL;
    const CssFilterList *b=to->kind==CSS_COMPUTED_FILTER?to->data.filter:NULL;
    size_t na=a?a->count:0,nb=b?b->count:0,count=na>nb?na:nb;
    if(!count){*out=*to;return ASTER_OK;}
    if(count>256 || count>(SIZE_MAX-sizeof(CssFilterList))/sizeof(AsterFilterOp))return ASTER_LIMIT;
    CssFilterList *list=aster_allocate(owner,sizeof(*list)+count*sizeof(*list->ops));
    if(!list)return ASTER_NOMEM;
    *list=(CssFilterList){.owner=owner,.references=1,.count=count};
    for(size_t i=0;i<count;++i){
        AsterFilterKind kind=i<na?a->ops[i].kind:b->ops[i].kind;
        AsterFilterOp fa=i<na?a->ops[i]:filter_identity(kind);
        AsterFilterOp fb=i<nb?b->ops[i]:filter_identity(kind);
        AsterFilterOp op={.kind=kind};
        double amount=fa.amount+(fb.amount-fa.amount)*progress;
        if(kind!=ASTER_FILTER_HUE_ROTATE)amount=fmax(0,amount);
        if(filter_bounded(kind))amount=fmin(1,amount);
        op.amount=amount;
        if(kind==ASTER_FILTER_DROP_SHADOW){
            op.offset_x=fa.offset_x+(fb.offset_x-fa.offset_x)*progress;
            op.offset_y=fa.offset_y+(fb.offset_y-fa.offset_y)*progress;
            op.current_color=fa.current_color && fb.current_color;
            for(unsigned c=0;c<4;++c){
                double v=fa.color[c]+(fb.color[c]-fa.color[c])*progress;
                op.color[c]=(float)fmax(0,fmin(1,v));
            }
        }
        list->ops[i]=op;
    }
    *out=(CssComputedValue){.kind=CSS_COMPUTED_FILTER,.data.filter=list};
    return ASTER_OK;
}
