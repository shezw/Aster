/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "easing.h"
#include "serialize.h"
#include <math.h>
static const char *const presets[]={"linear","ease","ease-in","ease-out","ease-in-out"};
static const char *const positions[]={"end","start","jump-end","jump-start","jump-none","jump-both"};
static const double curves[][4]={{.25,.1,.25,1},{.42,0,1,1},{0,0,.58,1},{.42,0,.58,1}};
static CssRange trim(const CssSyntax *s,CssRange r)
{ r.begin=css_space(s,r.begin,r.end);while(r.end>r.begin && s->tokens[r.end-1].kind==CSS_SPACE)--r.end;return r; }
static bool name(const CssSyntax *s,CssRange r,const char *text)
{ return r.end==r.begin+1 && s->tokens[r.begin].kind==CSS_IDENT && css_equal(s,s->tokens[r.begin].text,text,true); }
bool css_easing_compute(const CssSyntax *s,CssRange r,const CssNumericContext *context,CssEasing *out)
{
    r=trim(s,r);if(r.begin==r.end)return false;CssEasing result={0};
    for(unsigned i=0;i<5;++i)if(name(s,r,presets[i])){result.kind=(CssEasingKind)i;*out=result;return true;}
    if(name(s,r,"step-start") || name(s,r,"step-end")){
        result.kind=CSS_EASE_STEPS;result.data.steps=1;result.position=name(s,r,"step-start")?CSS_STEP_START:CSS_STEP_END;*out=result;return true;
    }
    const CssToken *t=&s->tokens[r.begin];
    if(t->kind!=CSS_FUNCTION || (t->match!=r.end-1 && !(t->match==r.end && s->tokens[r.end].kind==CSS_EOF)))return false;
    if(css_equal(s,t->text,"cubic-bezier",true))result.kind=CSS_EASE_BEZIER;
    else if(css_equal(s,t->text,"steps",true))result.kind=CSS_EASE_STEPS;
    else return false;
    CssRange parts[4];unsigned count=0;uint32_t at=css_space(s,r.begin+1,t->match);
    while(at<t->match){
        if(count==4)return false;uint32_t end=css_skip(s,at);if(end>t->match)return false;
        parts[count++]=(CssRange){at,end};at=css_space(s,end,t->match);if(at==t->match)break;
        if(s->tokens[at++].kind!=CSS_COMMA)return false;
        at=css_space(s,at,t->match);if(at==t->match)return false;
    }
    if(result.kind==CSS_EASE_BEZIER ? count!=4 : !count || count>2)return false;
    CssNumeric n;
    if(result.kind==CSS_EASE_BEZIER){
        for(unsigned i=0;i<4;++i){
            if(!css_numeric(s,parts[i],CSS_NUMBER_VALUE,false,context,&n))return false;
            if(!isfinite(n.value))return false;
            if(!(i%2)){
                if(!n.math && (n.value<0 || n.value>1))return false;
                n.value=fmax(0,fmin(1,n.value));
            }
            result.data.bezier[i]=n.value;
        }
    }else{
        if(count==2){unsigned i=0;while(i<6 && !name(s,parts[1],positions[i]))++i;if(i==6)return false;result.position=(CssStepPosition)i;}
        if(!css_numeric(s,parts[0],CSS_NUMBER_VALUE,false,context,&n) || !isfinite(n.value))return false;
        /* Math resolves an integer by rounding ties toward positive infinity;
         * a literal 2.0 is not an <integer> token. Keep the count in a double
         * so large authored integers never overflow a C integer conversion. */
        double minimum=result.position==CSS_STEP_JUMP_NONE?2:1;
        if(n.math)n.value=fmax(minimum,floor(n.value+.5));
        else if(parts[0].end!=parts[0].begin+1 || !(s->tokens[parts[0].begin].flags&CSS_INTEGER) || n.value<minimum)return false;
        result.data.steps=n.value;
    }
    *out=result;return true;
}
bool css_easing_parse(const CssSyntax *s,CssRange r,CssEasing *out)
{
    const CssNumericContext context={.font_size=16,.root_font_size=16,.ex=8,.ch=8,.cap=12,.ic=16,.line_height=19.2,.root_line_height=19.2,.viewport_width=800,.viewport_height=480};
    return css_easing_compute(s,r,&context,out);
}
static double cubic(double p,double q,double t)
{ double u=1-t;return 3*u*u*t*p+3*u*t*t*q+t*t*t; }
static double bezier(const double v[4],double x)
{
    if(x==0 || x==1)return x;
    if(x<0)return v[0]>0?x*v[1]/v[0]:v[2]>0?x*v[3]/v[2]:0;
    if(x>1)return v[2]<1?1+(x-1)*(1-v[3])/(1-v[2]):v[0]<1?1+(x-1)*(1-v[1])/(1-v[0]):1;
    /* Newton converges rapidly on ordinary curves; bracketed fallback also
     * handles a zero derivative at an interior point or at an endpoint. */
    double low=0,high=1,t=x;
    for(unsigned i=0;i<48;++i){
        double actual=cubic(v[0],v[2],t);if(actual==x)break;
        if(actual<x)low=t;else high=t;
        double u=1-t,slope=3*u*u*v[0]+6*u*t*(v[2]-v[0])+3*t*t*(1-v[2]);
        double next=slope>0?t-(actual-x)/slope:NAN;
        t=i<8 && next>low && next<high?next:(low+high)/2;
        if(high-low<1e-14)break;
    }
    return cubic(v[1],v[3],t);
}
double css_easing_sample(const CssEasing *e,double x,bool before)
{
    if(e->kind==CSS_EASE_LINEAR)return x;
    if(e->kind!=CSS_EASE_STEPS)return bezier(e->kind==CSS_EASE_BEZIER?e->data.bezier:curves[e->kind-1],x);
    double scaled=x*e->data.steps,step=floor(scaled),jumps=e->data.steps;
    /* With finite x/count an overflowing product has a step size below the
     * representable spacing at x. Avoid inf/count when the rounded result is x. */
    if(!isfinite(scaled))return x;
    if(e->position==CSS_STEP_START || e->position==CSS_STEP_JUMP_START || e->position==CSS_STEP_JUMP_BOTH)++step;
    if(before && scaled==floor(scaled))--step;
    if(x>=0 && step<0)step=0;
    if(e->position==CSS_STEP_JUMP_NONE)--jumps;else if(e->position==CSS_STEP_JUMP_BOTH)++jumps;
    if(x<=1 && step>jumps)step=jumps;
    return step/jumps;
}
static AsterStatus put(Aster *a,HtmlBuffer *out,const char *s)
{ return html_buffer_append(a,out,s,strlen(s))?ASTER_OK:ASTER_NOMEM; }
AsterStatus css_easing_serialize(Aster *a,const CssEasing *e,HtmlBuffer *out)
{
    if(e->kind<CSS_EASE_BEZIER)return put(a,out,presets[e->kind]);
    bool steps=e->kind==CSS_EASE_STEPS;AsterStatus status=put(a,out,steps?"steps(":"cubic-bezier(");
    for(unsigned i=0;i<(steps?1u:4u) && status==ASTER_OK;++i){
        if(i)status=put(a,out,", ");if(status==ASTER_OK)status=css_serialize_number(a,steps?e->data.steps:e->data.bezier[i],out);
    }
    if(status==ASTER_OK && steps && e->position!=CSS_STEP_END && e->position!=CSS_STEP_JUMP_END){
        status=put(a,out,", ");if(status==ASTER_OK)status=put(a,out,positions[e->position]);
    }
    return status==ASTER_OK?put(a,out,")"):status;
}
