/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "style.h"
#include <math.h>
static const CssComputedValue initial[CSS_SVG_PROPERTY_COUNT]={
    [CSS_FILL-CSS_FILL]={.kind=CSS_COMPUTED_COLOR,.data.color={0,0,0,1}},
    [CSS_STROKE-CSS_FILL]={.kind=CSS_COMPUTED_KEYWORD},
    [CSS_FILL_OPACITY-CSS_FILL]={.kind=CSS_COMPUTED_NUMBER,.data.number=1},
    [CSS_STROKE_OPACITY-CSS_FILL]={.kind=CSS_COMPUTED_NUMBER,.data.number=1},
    [CSS_FILL_RULE-CSS_FILL]={.kind=CSS_COMPUTED_KEYWORD},
    [CSS_CLIP_RULE-CSS_FILL]={.kind=CSS_COMPUTED_KEYWORD},
    [CSS_STROKE_WIDTH-CSS_FILL]={.kind=CSS_COMPUTED_NUMBER,.data.number=1},
    [CSS_STROKE_LINECAP-CSS_FILL]={.kind=CSS_COMPUTED_KEYWORD},
    [CSS_STROKE_LINEJOIN-CSS_FILL]={.kind=CSS_COMPUTED_KEYWORD},
    [CSS_STROKE_MITERLIMIT-CSS_FILL]={.kind=CSS_COMPUTED_NUMBER,.data.number=4},
    [CSS_STOP_COLOR-CSS_FILL]={.kind=CSS_COMPUTED_COLOR,.data.color={0,0,0,1}},
    [CSS_STOP_OPACITY-CSS_FILL]={.kind=CSS_COMPUTED_NUMBER,.data.number=1},
    [CSS_CLIP_PATH-CSS_FILL]={.kind=CSS_COMPUTED_KEYWORD}
};
const CssComputedValue *svg_style_value(const CssComputed *s,CssProperty p)
{return p>=CSS_FILL && p<CSS_PHYSICAL_COUNT?(s && s->svg?s->svg->values:initial)+(p-CSS_FILL):NULL;}
static bool equal(const CssComputedValue *a,const CssComputedValue *b)
{
    if(a->kind!=b->kind || a->keyword!=b->keyword || a->modifier!=b->modifier)return false;
    switch(a->kind){
    case CSS_COMPUTED_NUMBER:case CSS_COMPUTED_PERCENT:return a->data.number==b->data.number;
    case CSS_COMPUTED_COLOR:return !memcmp(a->data.color,b->data.color,sizeof(a->data.color));
    case CSS_COMPUTED_KEYWORD:case CSS_COMPUTED_CURRENT_COLOR:return true;
    case CSS_COMPUTED_EXPRESSION:return css_numeric_equal(a->data.expression,b->data.expression);
    case CSS_COMPUTED_PAINT:{const SvgComputedPaint *x=a->data.paint,*y=b->data.paint;
        return x==y || (x->length==y->length && x->has_fallback==y->has_fallback && !memcmp(x->url,y->url,x->length) && equal(&x->fallback,&y->fallback));}
    default:return false;
    }
}
bool svg_style_equal(const CssComputed *left,const CssComputed *right)
{
    if (left->svg_transform_specified!=right->svg_transform_specified) return false;
    if (left->svg==right->svg) return true;
    for (CssProperty p=CSS_FILL;p<CSS_PHYSICAL_COUNT;++p)
        if (!equal(svg_style_value(left,p),svg_style_value(right,p))) return false;
    return true;
}
void svg_style_release(SvgComputedStyle *s)
{
    if(!s || --s->references)return;
    for(unsigned i=0;i<CSS_SVG_PROPERTY_COUNT;++i)css_value_release(s->values+i);
    aster_free(s->owner,s);
}
AsterStatus svg_style_compute(CssComputed *s,const CssCascadeResult *cascade,const CssComputed *parent,const CssNumericContext *context)
{
    if((!cascade || !(cascade->non_core_mask & 4u)) && (!parent || !parent->svg))return ASTER_OK;
    CssComputedValue values[CSS_SVG_PROPERTY_COUNT]={0};bool defaults=true,shared=parent && parent->svg;AsterStatus status=ASTER_OK;
    for(CssProperty p=CSS_FILL;p<CSS_PHYSICAL_COUNT && status==ASTER_OK;++p){
        unsigned i=(unsigned)(p-CSS_FILL);const CssCascadedValue *c=cascade?cascade->values+p:NULL;
        CssWide wide=c?c->wide:css_property_inherited(p)?CSS_INHERIT:CSS_INITIAL;
        if(wide!=CSS_WIDE_NONE){
            values[i]=*(wide==CSS_INHERIT?svg_style_value(parent,p):initial+i);css_value_retain(values+i);
        }else{
            CssSyntax parsed={0};const CssSyntax *syntax=c->syntax;CssRange r=c->assignment.value;
            if(c->assignment.literal){const char *text=c->assignment.literal;
                status=css_tokenize(s->owner,text,strlen(text),false,&parsed);syntax=&parsed;r=(CssRange){0,parsed.count?(uint32_t)parsed.count-1:0};}
            if(status==ASTER_OK)status=css_value_convert(s->owner,p,syntax,r,(CssRange){0},context,NULL,values+i);
            css_syntax_destroy(&parsed);
        }
        if(status==ASTER_OK){
            if(p==CSS_FILL_OPACITY || p==CSS_STROKE_OPACITY || p==CSS_STOP_OPACITY)values[i].data.number=fmax(0,fmin(1,values[i].data.number));
            defaults&=equal(values+i,initial+i);if(shared)shared=equal(values+i,parent->svg->values+i);
        }
    }
    if(status==ASTER_OK && !defaults){
        if(shared){s->svg=parent->svg;++s->svg->references;}
        else {
            s->svg=aster_allocate(s->owner,sizeof(*s->svg));
            if(!s->svg)status=ASTER_NOMEM;
            else {*s->svg=(SvgComputedStyle){.owner=s->owner,.references=1};memcpy(s->svg->values,values,sizeof(values));return ASTER_OK;}
        }
    }
    for(unsigned i=0;i<CSS_SVG_PROPERTY_COUNT;++i)css_value_release(values+i);return status;
}
