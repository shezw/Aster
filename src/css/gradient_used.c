/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "gradient.h"
#include <math.h>
static double bounded(double v){return isnan(v)?0:fmax(-1e9,fmin(1e9,v));}
static double length(const CssLengthValue *v,double basis){return bounded(css_length_resolve(v,basis));}
static void geometry(const CssGradient *g,double w,double h,CssGradientUsed *u)
{
    if(g->conic){
        u->x=bounded(css_position_resolve(&g->center,0,w));u->y=bounded(css_position_resolve(&g->center,1,h));
        u->rx=w;u->ry=h;u->angle=g->angle;u->length=360.0;return;
    }
    if(!g->radial){
        if(g->direction[0]&&g->direction[1]){double norm=hypot(w,h);u->dx=norm?g->direction[0]*h/norm:0;u->dy=norm?g->direction[1]*w/norm:1;}
        else if(g->direction[0]||g->direction[1]){u->dx=g->direction[0];u->dy=g->direction[1];}
        else{double angle=remainder(g->angle,360)*(3.14159265358979323846/180);u->dx=sin(angle);u->dy=-cos(angle);
            if(fabs(u->dx)<1e-14)u->dx=0;if(fabs(u->dy)<1e-14)u->dy=0;}
        u->length=fabs(w*u->dx)+fabs(h*u->dy);u->x=w*.5-u->dx*u->length*.5;u->y=h*.5-u->dy*u->length*.5;return;
    }
    u->x=bounded(css_position_resolve(&g->center,0,w));u->y=bounded(css_position_resolve(&g->center,1,h));
    if(g->extent==CSS_GRADIENT_EXPLICIT){u->rx=fmax(0,length(g->radius,w));u->ry=g->circle?u->rx:fmax(0,length(g->radius+1,h));}
    else{
        bool closest=g->extent==CSS_GRADIENT_CLOSEST_SIDE||g->extent==CSS_GRADIENT_CLOSEST_CORNER;
        bool corner=g->extent==CSS_GRADIENT_CLOSEST_CORNER||g->extent==CSS_GRADIENT_FARTHEST_CORNER;
        double x1=fabs(u->x),x2=fabs(w-u->x),y1=fabs(u->y),y2=fabs(h-u->y);
        double x=closest?fmin(x1,x2):fmax(x1,x2),y=closest?fmin(y1,y2):fmax(y1,y2);
        if(g->circle)u->rx=u->ry=corner?hypot(x,y):closest?fmin(x,y):fmax(x,y);
        else{double scale=corner?sqrt(2):1;u->rx=x*scale;u->ry=y*scale;}
    }
    u->length=u->rx;
    if(g->circle&&u->rx==0){u->rx=u->ry=1e-12;u->length=1e-12;}
    else if(u->rx==0){u->rx=1e-12;u->ry=1e20;u->length=0;}
    else if(u->ry==0)u->solid=true;
}
static void average(CssGradientUsed *u)
{
    memset(u->average,0,sizeof(u->average));size_t n=u->count;
    u->uniform=!u->pairs;
    for(size_t i=1;i<n && u->uniform;++i)
        u->uniform=!memcmp(u->stops[0].color,u->stops[i].color,sizeof(u->stops[i].color));
    if(n==1){memcpy(u->average,u->stops[0].color,sizeof(u->average));return;}
    double extent=u->stops[n-1].position-u->stops[0].position;
    for(size_t i=0;i+1<n;++i){const CssGradientUsedStop *s=u->stops+i,*next=s+1;
        double weight=extent>0?(next->position-s->position)/extent:1.0/(n-1);
        /* CSS Images 3's prescribed average uses the endpoint trapezoids,
         * even when ordinary sampling uses a nonlinear transition hint. */
        for(unsigned k=0;k<4;++k)u->average[k]+=(float)(weight*.5*(s->color[k]+next->color[k]));
    }
}
AsterStatus css_gradient_resolve(const CssGradient *g,double w,double h,const float current[4],CssGradientUsed *out)
{
    if(!out)return ASTER_INVALID;*out=(CssGradientUsed){0};if(!g||!g->count||!current||!isfinite(w)||!isfinite(h)||w<0||h<0)return ASTER_INVALID;
    if(w>1e9||h>1e9)return ASTER_LIMIT;
    bool missing=false;size_t colors=0;
    for(size_t i=0;i<g->count;++i)if(!g->stops[i].hint){missing|=css_ok_space(g->stops[i].color_space)||g->stops[i].missing!=0||g->stops[i].color_space==CSS_GRADIENT_COLOR_SRGB;++colors;}
    size_t extra=missing&&colors>1?(colors-1)*sizeof(CssGradientUsedPair):0;
    CssGradientUsedStop *stops=aster_allocate(g->owner,g->count*sizeof(*stops)+extra);if(!stops)return ASTER_NOMEM;
    CssGradientUsed u={.owner=g->owner,.stops=stops,.pairs=extra?(CssGradientUsedPair *)(stops+g->count):NULL,.radial=g->radial,.conic=g->conic,.repeating=g->repeating};geometry(g,w,h,&u);
    double previous=-INFINITY;
    for(size_t i=0;i<g->count;++i){const CssGradientStop *s=g->stops+i;double p=s->specified?(s->is_angle?bounded(s->position.data.number):length(&s->position,u.length)):i==0?0:i==g->count-1?u.length:NAN;
        if(!isnan(p)){p=fmax(previous,p);previous=p;}stops[i]=(CssGradientUsedStop){.position=p,.exponent=1,.hint=s->hint};
    }
    for(size_t i=1;i+1<g->count;){if(!isnan(stops[i].position)){++i;continue;}
        size_t end=i+1;while(end<g->count&&isnan(stops[end].position))++end;
        double start=stops[i-1].position,step=(stops[end].position-start)/(end-i+1);
        for(size_t j=i;j<end;++j)stops[j].position=start+step*(j-i+1);i=end;
    }
    for(size_t i=0;i<g->count;++i){if(stops[i].hint)continue;CssGradientUsedStop s=stops[i];
        if(i+2<g->count&&stops[i+1].hint){double span=stops[i+2].position-s.position;
            double hint=span>0?(stops[i+1].position-s.position)/span:.5;
            s.exponent=hint<=0?0:hint>=1?INFINITY:log(.5)/log(hint);}
        stops[u.count++]=s;
    }
    css_gradient_colors(g,current,&u);average(&u);if(u.count==1)u.solid=true;
    u.nonlinear=u.pairs!=NULL;
    for(size_t i=0;i+1<u.count;++i)u.nonlinear|=stops[i].exponent!=1;
    if(u.repeating&&stops[u.count-1].position==stops[0].position)u.solid=true;
    if(u.solid&&!u.repeating)memcpy(u.average,stops[u.count-1].color,sizeof(u.average));
    *out=u;return ASTER_OK;
}
void css_gradient_used_clear(CssGradientUsed *u)
{if(u){if(u->owner)aster_free(u->owner,u->stops);*u=(CssGradientUsed){0};}}
void css_gradient_current_color(const CssGradient *g,const float current[4],CssGradientUsed *u)
{
    if(!g || !u || !u->count || !current)return;
    css_gradient_colors(g,current,u);
    average(u);if(u->solid&&!u->repeating)memcpy(u->average,u->stops[u->count-1].color,sizeof(u->average));
}
void css_gradient_sample_line(const CssGradientUsed *u,double t,float out[4])
{
    if(!u||!u->count){memset(out,0,4*sizeof(*out));return;}
    const CssGradientUsedStop *s=u->stops;size_t last=u->count-1;
    if(u->solid){memcpy(out,u->average,4*sizeof(*out));return;}
    if(!isfinite(t)){memcpy(out,u->repeating?u->average:t<0?s[0].color:s[last].color,4*sizeof(*out));return;}
    if(u->repeating){double extent=s[last].position-s[0].position;t=fmod(t-s[0].position,extent);if(t<0)t+=extent;t+=s[0].position;}
    if(t<s[0].position){memcpy(out,s[0].color,4*sizeof(*out));return;}
    if(t>=s[last].position){memcpy(out,s[last].color,4*sizeof(*out));return;}
    size_t lo=0,hi=last;
    while(lo+1<hi){size_t mid=lo+(hi-lo)/2;if(s[mid].position<=t)lo=mid;else hi=mid;}
    if(u->pairs&&t==s[lo].position){memcpy(out,s[lo].color,4*sizeof(*out));return;}
    double p=(t-s[lo].position)/(s[hi].position-s[lo].position);
    if(s[lo].exponent!=1)p=p<=0?0:p>=1?1:pow(p,s[lo].exponent);
    const float *from=u->pairs?u->pairs[lo].from:s[lo].color,*to=u->pairs?u->pairs[lo].to:s[hi].color;
    for(unsigned k=0;k<4;++k)out[k]=(float)(from[k]+p*(to[k]-from[k]));
    if(u->pairs)css_gradient_color_output(out);
}
bool css_gradient_pixel_mean(const CssGradientUsed *g,const CssGradientFootprint *f)
{
    if(g->solid)return true;if(!g->repeating || g->conic)return false;
    double scale=hypot(g->dx*f->dx+g->dy*f->dy,g->dx*f->ex+g->dy*f->ey);
    if(g->radial){double ratio=g->rx/g->ry,x=f->dx,y=f->dy*ratio,z=f->ex,w=f->ey*ratio,largest=fmax(hypot(x,y),hypot(z,w));
        scale=largest;if(largest&&isfinite(largest)){x/=largest;y/=largest;z/=largest;w/=largest;
            double p=x*x+y*y,q=z*z+w*w,dot=x*z+y*w;scale=largest*sqrt((p+q+hypot(p-q,2*dot))*.5);}}
    return !isfinite(scale)||g->stops[g->count-1].position-g->stops[0].position<scale;
}
