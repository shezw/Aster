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

static bool parse_linear_stops(const CssSyntax *s,uint32_t open,uint32_t close,const CssNumericContext *context,CssEasing *result)
{
    CssLinearStop stops[CSS_EASING_MAX_STOPS];
    bool has_x[CSS_EASING_MAX_STOPS];
    uint8_t count=0;
    uint32_t at=css_space(s,open+1,close);
    if(at==close)return false;
    while(at<close){
        uint32_t start=at,end=at;
        while(end<close && s->tokens[end].kind!=CSS_COMMA)end=css_skip(s,end);
        CssRange entry=trim(s,(CssRange){start,end});
        if(entry.begin==entry.end)return false;
        /* Parse: <number> [ <percentage>{1,2} ]? */
        CssRange sub[3];unsigned sub_n=0;
        for(uint32_t p=entry.begin;p<entry.end;){
            if(sub_n==3)return false;
            uint32_t next=css_skip(s,p);if(next>entry.end)return false;
            sub[sub_n++]=(CssRange){p,next};
            p=css_space(s,next,entry.end);
        }
        CssNumeric val;
        if(!css_numeric(s,sub[0],CSS_NUMBER_VALUE,false,context,&val) || !isfinite(val.value))return false;
        if(sub_n==1){
            if(count>=CSS_EASING_MAX_STOPS)return false;
            stops[count]=(CssLinearStop){0.0f,(float)val.value};
            has_x[count]=false;
            ++count;
        }else{
            CssNumericContext pctx = context ? *context : (CssNumericContext){0};
            pctx.percent_basis = 1.0;
            for(unsigned k=1;k<sub_n;++k){
                CssNumeric pct;
                if(!css_numeric(s,sub[k],CSS_NUMBER_OR_PERCENTAGE_VALUE,true,&pctx,&pct) || !pct.percentage || !isfinite(pct.value))return false;
                if(count>=CSS_EASING_MAX_STOPS)return false;
                stops[count]=(CssLinearStop){(float)pct.value,(float)val.value};
                has_x[count]=true;
                ++count;
            }
        }
        at=end;
        if(at<close){
            if(s->tokens[at++].kind!=CSS_COMMA)return false;
            at=css_space(s,at,close);
            if(at==close)return false;
        }
    }
    if(count<2)return false;
    /* CSS Easing Level 2 stop-position normalization. */
    if(!has_x[0]){stops[0].x=0.0f;has_x[0]=true;}
    if(!has_x[count-1]){stops[count-1].x=1.0f;has_x[count-1]=true;}
    float largest=stops[0].x;
    for(uint8_t i=1;i<count;++i){
        if(has_x[i]){
            if(stops[i].x<largest)stops[i].x=largest;
            else largest=stops[i].x;
        }
    }
    for(uint8_t i=0;i<count;){
        if(has_x[i]){++i;continue;}
        uint8_t run_end=i;
        while(run_end<count && !has_x[run_end])++run_end;
        float lo=stops[i-1].x,hi=stops[run_end].x;
        uint8_t spans=(uint8_t)(run_end-i+1);
        for(uint8_t k=i;k<run_end;++k)
            stops[k].x=lo+(hi-lo)*((float)(k-(i-1))/(float)spans);
        i=run_end;
    }
    result->kind=CSS_EASE_LINEAR_STOPS;
    result->data.linear.count=count;
    for(uint8_t i=0;i<count;++i)result->data.linear.stops[i]=stops[i];
    return true;
}

static bool parse_spring(const CssSyntax *s,uint32_t open,uint32_t close,const CssNumericContext *context,CssEasing *result)
{
    /* spring(stiffness, damping [, mass [, velocity]]) */
    double vals[4]={180.0, 20.0, 1.0, 0.0};
    unsigned count=0;
    uint32_t at=css_space(s,open+1,close);
    while(at<close){
        if(count==4)return false;
        uint32_t end=css_skip(s,at);if(end>close)return false;
        CssNumeric n;
        if(!css_numeric(s,(CssRange){at,end},CSS_NUMBER_VALUE,false,context,&n) || !isfinite(n.value))return false;
        vals[count++]=n.value;
        at=css_space(s,end,close);
        if(at==close)break;
        if(s->tokens[at++].kind!=CSS_COMMA)return false;
        at=css_space(s,at,close);
        if(at==close)return false;
    }
    if(count<2 || vals[0]<=0.0 || vals[1]<=0.0 || vals[2]<=0.0)return false;
    result->kind=CSS_EASE_SPRING;
    result->data.spring.stiffness=fmax(1.0,fmin(10000.0,vals[0]));
    result->data.spring.damping=fmax(0.5,fmin(1000.0,vals[1]));
    result->data.spring.mass=fmax(0.05,fmin(100.0,vals[2]));
    result->data.spring.velocity=fmax(-100.0,fmin(100.0,vals[3]));
    return true;
}

bool css_easing_compute(const CssSyntax *s,CssRange r,const CssNumericContext *context,CssEasing *out)
{
    r=trim(s,r);if(r.begin==r.end)return false;CssEasing result={0};
    for(unsigned i=0;i<5;++i)if(name(s,r,presets[i])){result.kind=(CssEasingKind)i;*out=result;return true;}
    if(name(s,r,"step-start") || name(s,r,"step-end")){
        result.kind=CSS_EASE_STEPS;result.data.steps=1;result.position=name(s,r,"step-start")?CSS_STEP_START:CSS_STEP_END;*out=result;return true;
    }
    const CssToken *t=&s->tokens[r.begin];
    if(t->kind!=CSS_FUNCTION || (t->match!=r.end-1 && !(t->match==r.end && s->tokens[r.end].kind==CSS_EOF)))return false;
    if(css_equal(s,t->text,"linear",true)){
        if(!parse_linear_stops(s,r.begin,t->match,context,&result))return false;
        *out=result;return true;
    }
    if(css_equal(s,t->text,"spring",true)){
        if(!parse_spring(s,r.begin,t->match,context,&result))return false;
        *out=result;return true;
    }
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
static double sample_linear_stops(const CssLinearStop *stops,uint8_t count,double x)
{
    if(count<2)return x;
    if(x<=(double)stops[0].x){
        if(x==(double)stops[0].x)return stops[0].y;
        double dx=(double)stops[1].x-(double)stops[0].x;
        return dx>1e-9 ? stops[0].y+(x-stops[0].x)*(stops[1].y-stops[0].y)/dx : stops[0].y;
    }
    if(x>=(double)stops[count-1].x){
        if(x==(double)stops[count-1].x)return stops[count-1].y;
        double dx=(double)stops[count-1].x-(double)stops[count-2].x;
        return dx>1e-9 ? stops[count-1].y+(x-stops[count-1].x)*(stops[count-1].y-stops[count-2].y)/dx : stops[count-1].y;
    }
    /* Find last stop with stops[i].x <= x (handles duplicate x stops per spec). */
    uint8_t i=0;
    while(i+1<count && (double)stops[i+1].x<=x)++i;
    if(i+1>=count)return stops[count-1].y;
    double dx=(double)stops[i+1].x-(double)stops[i].x;
    if(dx<=1e-9)return stops[i+1].y;
    double t=(x-(double)stops[i].x)/dx;
    return (double)stops[i].y+((double)stops[i+1].y-(double)stops[i].y)*t;
}
double css_easing_spring_duration(const CssEasing *e)
{
    if(!e || e->kind!=CSS_EASE_SPRING)return 0.5;
    double k=e->data.spring.stiffness,c=e->data.spring.damping,m=e->data.spring.mass;
    double w0=sqrt(k/m),zeta=c/(2.0*sqrt(k*m));
    double dur=0.6;
    if(zeta<1.0-1e-5)dur=6.5/(fmax(0.05,zeta)*w0);
    else if(zeta<=1.0+1e-5)dur=8.0/w0;
    else { double r2=w0*(zeta-sqrt(zeta*zeta-1.0)); dur=6.5/fmax(0.1,r2); }
    return fmax(0.15,fmin(4.0,dur));
}
static double sample_spring(const CssEasing *e,double p)
{
    if(p<=0.0)return 0.0;
    if(p>=1.0)return 1.0;
    double k=e->data.spring.stiffness,c=e->data.spring.damping,m=e->data.spring.mass;
    double v0=e->data.spring.velocity;
    double w0=sqrt(k/m),zeta=c/(2.0*sqrt(k*m));
    double t=p*css_easing_spring_duration(e);
    double u=0.0;
    if(zeta<1.0-1e-5){
        double wd=w0*sqrt(1.0-zeta*zeta);
        double env=exp(-zeta*w0*t);
        double b=(v0-zeta*w0)/wd;
        u=env*(-cos(wd*t)+b*sin(wd*t));
    }else if(zeta<=1.0+1e-5){
        u=exp(-w0*t)*(-1.0+(v0-w0)*t);
    }else{
        double sq=sqrt(zeta*zeta-1.0);
        double r1=-w0*(zeta+sq),r2=-w0*(zeta-sq);
        double c1=(v0+r2)/(r1-r2),c2=-1.0-c1;
        u=c1*exp(r1*t)+c2*exp(r2*t);
    }
    return 1.0+u;
}
double css_easing_sample(const CssEasing *e,double x,bool before)
{
    if(e->kind==CSS_EASE_LINEAR)return x;
    if(e->kind==CSS_EASE_LINEAR_STOPS)return sample_linear_stops(e->data.linear.stops,e->data.linear.count,x);
    if(e->kind==CSS_EASE_SPRING)return sample_spring(e,x);
    if(e->kind!=CSS_EASE_STEPS)return bezier(e->kind==CSS_EASE_BEZIER?e->data.bezier:curves[e->kind-1],x);
    double scaled=x*e->data.steps,step=floor(scaled),jumps=e->data.steps;
    if(!isfinite(scaled))return x;
    if(e->position==CSS_STEP_START || e->position==CSS_STEP_JUMP_START || e->position==CSS_STEP_JUMP_BOTH)++step;
    if(before && scaled==floor(scaled))--step;
    if(x>=0 && step<0)step=0;
    if(e->position==CSS_STEP_JUMP_NONE)--jumps;else if(e->position==CSS_STEP_JUMP_BOTH)++jumps;
    if(x<=1 && step>jumps)step=jumps;
    return step/jumps;
}
double css_easing_derivative(const CssEasing *e,double x)
{
    if(!e)return 1.0;
    if(e->kind==CSS_EASE_LINEAR)return 1.0;
    if(e->kind==CSS_EASE_STEPS)return 0.0;
    const double h=1e-4;
    double x0=fmax(0.0,x-h),x1=fmin(1.0,x+h);
    if(x1<=x0+1e-9)return 0.0;
    return (css_easing_sample(e,x1,false)-css_easing_sample(e,x0,false))/(x1-x0);
}
static AsterStatus put(Aster *a,HtmlBuffer *out,const char *s)
{ return html_buffer_append(a,out,s,strlen(s))?ASTER_OK:ASTER_NOMEM; }
AsterStatus css_easing_serialize(Aster *a,const CssEasing *e,HtmlBuffer *out)
{
    if(e->kind<CSS_EASE_BEZIER)return put(a,out,presets[e->kind]);
    if(e->kind==CSS_EASE_LINEAR_STOPS){
        AsterStatus status=put(a,out,"linear(");
        for(uint8_t i=0;i<e->data.linear.count && status==ASTER_OK;++i){
            if(i)status=put(a,out,", ");
            if(status==ASTER_OK)status=css_serialize_number(a,e->data.linear.stops[i].y,out);
            if(status==ASTER_OK){
                status=put(a,out," ");
                if(status==ASTER_OK)status=css_serialize_number(a,round((double)e->data.linear.stops[i].x*10000.0)/100.0,out);
                if(status==ASTER_OK)status=put(a,out,"%");
            }
        }
        return status==ASTER_OK?put(a,out,")"):status;
    }
    if(e->kind==CSS_EASE_SPRING){
        AsterStatus status=put(a,out,"spring(");
        double v[4]={e->data.spring.stiffness,e->data.spring.damping,e->data.spring.mass,e->data.spring.velocity};
        unsigned n=(v[3]!=0.0)?4u:(v[2]!=1.0)?3u:2u;
        for(unsigned i=0;i<n && status==ASTER_OK;++i){
            if(i)status=put(a,out,", ");
            if(status==ASTER_OK)status=css_serialize_number(a,v[i],out);
        }
        return status==ASTER_OK?put(a,out,")"):status;
    }
    bool steps=e->kind==CSS_EASE_STEPS;AsterStatus status=put(a,out,steps?"steps(":"cubic-bezier(");
    for(unsigned i=0;i<(steps?1u:4u) && status==ASTER_OK;++i){
        if(i)status=put(a,out,", ");if(status==ASTER_OK)status=css_serialize_number(a,steps?e->data.steps:e->data.bezier[i],out);
    }
    if(status==ASTER_OK && steps && e->position!=CSS_STEP_END && e->position!=CSS_STEP_JUMP_END){
        status=put(a,out,", ");if(status==ASTER_OK)status=put(a,out,positions[e->position]);
    }
    return status==ASTER_OK?put(a,out,")"):status;
}
