/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "gradient_area_oracle.h"
#include "../src/css/gradient.h"
#include <math.h>
#include "../src/geometry/coverage.h"
typedef AsterCoveragePoint Point;
#define clip aster_clip_plane
static double moments(const Point *p,unsigned n,Point *center)
{
    double area=0,x=0,y=0;for(unsigned i=0;i<n;++i){Point a=p[i],b=p[(i+1)%n];double cross=a.x*b.y-a.y*b.x;
        area+=cross;x+=(a.x+b.x)*cross;y+=(a.y+b.y)*cross;}
    if(!(area>0)){*center=(Point){0};return 0;}*center=(Point){x/(3*area),y/(3*area)};return area*.5;
}
static uint32_t packed(const double c[4])
{
    unsigned alpha=(unsigned)lround(fmax(0,fmin(1,c[3]))*255),v[3];
    for(unsigned k=0;k<3;++k){v[k]=(unsigned)lround(fmax(0,fmin(1,c[k]))*255);if(v[k]>alpha)v[k]=alpha;}
    return (alpha<<24)|(v[0]<<16)|(v[1]<<8)|v[2];
}
static double next_boundary(const CssGradientUsed *g,double t)
{
    const CssGradientUsedStop *s=g->stops;double shift=0,local=t;
    if(g->repeating){double period=s[g->count-1].position-s[0].position;
        shift=floor((t-s[0].position)/period)*period;local=t-shift;}
    size_t lo=0,hi=g->count;while(lo<hi){size_t m=lo+(hi-lo)/2;if(s[m].position<=local)lo=m+1;else hi=m;}
    if(lo==g->count)return INFINITY;double next=s[lo].position+shift;
    return next>t?next:INFINITY; /* Sub-ULP boundaries cannot advance. */
}
/* A band never crosses a stop. Return its sRGB slope, or infinity for a
 * nonlinear color curve. Constant extensions need no integration. */
static double slope(const CssGradientUsed *g,double t)
{
    const CssGradientUsedStop *s=g->stops;size_t last=g->count-1;
    if(g->repeating){double period=s[last].position-s[0].position;t=fmod(t-s[0].position,period);if(t<0)t+=period;t+=s[0].position;}
    if(t<s[0].position||t>=s[last].position)return 0;
    size_t lo=0,hi=last;while(lo+1<hi){size_t m=lo+(hi-lo)/2;if(s[m].position<=t)lo=m;else hi=m;}
    const float *from=g->pairs?g->pairs[lo].from:s[lo].color,*to=g->pairs?g->pairs[lo].to:s[hi].color;
    double delta=0;for(unsigned k=0;k<4;++k)delta=fmax(delta,fabs(to[k]-from[k]));
    if(!delta||s[lo].exponent==0||isinf(s[lo].exponent))return 0;
    return g->pairs||s[lo].exponent!=1?INFINITY:delta/(s[hi].position-s[lo].position);
}
/* Curvature estimate for a smooth interval. It only admits a small portion
 * of a stop interval; boundaries and compressed transitions take the area
 * path. The radial term accounts for curvature of the distance field. */
static bool quiet(const CssGradientUsed *g,double t,double reach,double near)
{
    const CssGradientUsedStop *s=g->stops;size_t last=g->count-1;double local=t;
    if(g->repeating){double period=s[last].position-s[0].position;local=fmod(t-s[0].position,period);if(local<0)local+=period;local+=s[0].position;}
    if(local+reach<s[0].position||local-reach>s[last].position)return true;
    size_t lo=0,hi=last;while(lo+1<hi){size_t m=lo+(hi-lo)/2;if(s[m].position<=local)lo=m;else hi=m;}
    if(local-reach<=s[lo].position||local+reach>=s[hi].position||reach*32>s[hi].position-s[lo].position)return false;
    float a[4],b[4],c[4];css_gradient_sample_line(g,t-reach,a);css_gradient_sample_line(g,t,b);css_gradient_sample_line(g,t+reach,c);
    for(unsigned k=0;k<4;++k){double curvature=fabs(a[k]+c[k]-2*b[k]);
        double radial=isfinite(near)?fmax(fabs(a[k]-b[k]),fabs(c[k]-b[k]))*reach/(2*near):0;
        if(curvature+radial>1./2048)return false;}
    return true;
}
static double cross(Point a,Point b){return a.x*b.y-a.y*b.x;}
static double dot(Point a,Point b){return a.x*b.x+a.y*b.y;}
/* Signed circle/polygon intersection, edge by edge. Split each edge at its
 * circle intersections; an interior piece contributes its triangle, an
 * exterior piece its circular sector. Using cross(a, b-a) avoids subtracting
 * two large nearly equal products when the circle center is distant. */
static double circle_edge(Point a,Point b,double radius)
{
    Point d={b.x-a.x,b.y-a.y};double square=dot(d,d),cuts[4]={0,1};unsigned count=2;
    if(square){double closest=-dot(a,d)/square;Point p={a.x+closest*d.x,a.y+closest*d.y};
        double distance=hypot(p.x,p.y),gap=(radius-distance)*(radius+distance)/square;
        if(gap>0){double offset=sqrt(gap),lo=closest-offset,hi=closest+offset;
            if(lo>0&&lo<1)cuts[count++]=lo;if(hi>0&&hi<1)cuts[count++]=hi;}}
    for(unsigned i=1;i<count;++i){double value=cuts[i];unsigned j=i;while(j&&cuts[j-1]>value){cuts[j]=cuts[j-1];--j;}cuts[j]=value;}
    double sum=0;
    for(unsigned i=0;i+1<count;++i){double left=cuts[i],right=cuts[i+1],middle=(left+right)*.5;
        Point p={a.x+left*d.x,a.y+left*d.y},q={a.x+right*d.x,a.y+right*d.y},delta={(right-left)*d.x,(right-left)*d.y};
        double area=cross(p,delta);
        if(hypot(a.x+middle*d.x,a.y+middle*d.y)>=radius)area=radius*radius*atan2(area,dot(p,q));
        sum+=area*.5;}
    return sum;
}
static double circle_area(const Point *p,unsigned n,double radius,double determinant,double total,double low,double high)
{
    if(radius<=low)return 0;if(radius>=high)return total;
    double sum=0,correction=0;for(unsigned i=0;i<n;++i){double value=circle_edge(p[i],p[(i+1)%n],radius)-correction;
        double next=sum+value;correction=(next-sum)-value;sum=next;}
    return fmax(0,fmin(total,fabs(sum)/determinant));
}
typedef struct {
    const Point *p;
    unsigned count;
    bool radial;
    double t,a,b,determinant,total,low,high;
} Footprint;
typedef struct {double low,high,area;float color[4];unsigned depth;} Band;
static Band band(const CssGradientUsed *g,const Footprint *f,double low,double high,unsigned depth)
{
    Band result={.low=low,.high=high,.depth=depth};double t=low+(high-low)*.5;
    if(f->radial){
        double before=circle_area(f->p,f->count,low,f->determinant,f->total,f->low,f->high);
        double after=circle_area(f->p,f->count,high,f->determinant,f->total,f->low,f->high);
        result.area=fmax(0,after-before);
    }else{
        Point q[12],r[12],center;unsigned n=clip(f->p,f->count,q,f->a,f->b,low-f->t);
        n=clip(q,n,r,-f->a,-f->b,f->t-high);result.area=moments(r,n,&center);
        if(result.area)t=f->t+f->a*center.x+f->b*center.y;
    }
    if(result.area)css_gradient_sample_line(g,t,result.color);return result;
}
static void integrate(const CssGradientUsed *g,const Footprint *f,double low,double high,double sum[4])
{
    Band pending[13],current=band(g,f,low,high,0);unsigned count=0;
    double rate=slope(g,low+(high-low)*.5);
    if(!rate||(!f->radial&&isfinite(rate))){for(unsigned k=0;k<4;++k)sum[k]+=current.area*current.color[k];return;}
    /* Depth-first adaptive area quadrature. Stops are already split, so a
     * thin hard band cannot disappear between probes. Twelve levels bound
     * work and stack use; the difference estimate targets 1/8 output code.
     * This is a numerical estimate, not a proof for arbitrary color curves. */
    for(;;){double middle=current.low+(current.high-current.low)*.5;
        Band left=band(g,f,current.low,middle,current.depth+1),right=band(g,f,middle,current.high,current.depth+1);
        double fine[4],error=0;for(unsigned k=0;k<4;++k){fine[k]=left.area*left.color[k]+right.area*right.color[k];
            error=fmax(error,fabs(fine[k]-current.area*current.color[k]));}
        if(!current.area||current.depth>=12||middle==current.low||middle==current.high||
           error<=current.area/2048){
            for(unsigned k=0;k<4;++k)sum[k]+=fine[k];if(!count)break;current=pending[--count];
        }else{pending[count++]=right;current=left;}
    }
}
static uint32_t radial_pixel(const CssGradientUsed *g,const CssGradientFootprint *f,const Point *p,unsigned n)
{
    Point center;double total=moments(p,n,&center);if(!total)return 0;
    double ratio=g->rx/g->ry,determinant=fabs((f->dx*f->ey-f->dy*f->ex)*ratio);
    Point q[12];double low=INFINITY,high=0;bool positive=false,negative=false;
    if(!(determinant>0)||!isfinite(determinant))goto centroid;
    if(!g->repeating){
        /* Conservative radius interval for the whole device square. Most
         * nonrepeating pixels cross no stop: avoid polygon/circle work. */
        double distance=hypot(f->x-g->x+f->dx*center.x+f->ex*center.y,(f->y-g->y+f->dy*center.x+f->ey*center.y)*ratio);
        double reach=(.5+fabs(center.x))*(fabs(f->dx)+fabs(f->dy*ratio))+(.5+fabs(center.y))*(fabs(f->ex)+fabs(f->ey*ratio));
        double near=fmax(0,distance-reach);
        if(next_boundary(g,near)>=distance+reach){double rate=slope(g,distance);
            /* The Hessian norm of radius is <=1/near. Linear-color error
             * at the polygon centroid is bounded by rate*reach^2/(2*near). */
            if(!rate||(near>0&&(rate*reach*reach/(2*near)<1./2048||(!isfinite(rate)&&quiet(g,distance,reach,near)))))goto centroid;}}
    for(unsigned i=0;i<n;++i){q[i]=(Point){f->x-g->x+f->dx*p[i].x+f->ex*p[i].y,(f->y-g->y+f->dy*p[i].x+f->ey*p[i].y)*ratio};
        double distance=hypot(q[i].x,q[i].y);if(!isfinite(distance)||distance>1e100)goto centroid;high=fmax(high,distance);}
    for(unsigned i=0;i<n;++i){Point a=q[i],b=q[(i+1)%n],d={b.x-a.x,b.y-a.y};double square=dot(d,d),t=square?fmax(0,fmin(1,-dot(a,d)/square)):0;
        low=fmin(low,hypot(a.x+t*d.x,a.y+t*d.y));double side=cross(a,d);positive|=side>0;negative|=side<0;}
    if(!positive||!negative)low=0;
    double next=next_boundary(g,low);
    Footprint shape={.p=q,.count=n,.radial=true,.determinant=determinant,.total=total,.low=low,.high=high};
    double sum[4]={0},start=low;size_t limit=g->count*3+4;
    for(size_t step=0;start<high&&step<limit;++step){double end=fmin(high,next);
        integrate(g,&shape,start,end,sum);
        start=end;if(start>=high)break;next=next_boundary(g,start);}
    return packed(sum);
centroid:;
    uint32_t value=css_gradient_sample(g,f->x+f->dx*center.x+f->ex*center.y,f->y+f->dy*center.x+f->ey*center.y);
    double color[]={((value>>16)&255)/255.*total,((value>>8)&255)/255.*total,(value&255)/255.*total,(value>>24)/255.*total};return packed(color);
}
uint32_t css_gradient_sample_pixel(const CssGradientUsed *g,const CssGradientFootprint *f)
{
    if(!g||!g->count||!f||!(f->width>0)||!(f->height>0)||!isfinite(f->x)||!isfinite(f->y))return 0;
    double hx=.5*(fabs(f->dx)+fabs(f->ex)),hy=.5*(fabs(f->dy)+fabs(f->ey));
    if(!isfinite(hx)||!isfinite(hy))return 0;
    bool inside=f->x>=hx&&f->x+hx<=f->width&&f->y>=hy&&f->y+hy<=f->height;
    double t=(f->x-g->x)*g->dx+(f->y-g->y)*g->dy,a=g->dx*f->dx+g->dy*f->dy,b=g->dx*f->ex+g->dy*f->ey;
    double low=t-.5*(fabs(a)+fabs(b)),high=t+.5*(fabs(a)+fabs(b)),next=INFINITY;
    bool mean=css_gradient_pixel_mean(g,f);
    if(!g->radial&&!mean)next=next_boundary(g,low);
    bool linear_fast=!g->radial&&next>=high&&(low==high||!g->nonlinear||isfinite(slope(g,t))||quiet(g,t,(high-low)*.5,INFINITY));
    if(inside&&(mean||linear_fast)){
        if(mean){double c[]={g->average[0],g->average[1],g->average[2],g->average[3]};return packed(c);}
        return css_gradient_sample(g,f->x,f->y);}
    Point p[12]={{-.5,-.5},{.5,-.5},{.5,.5},{-.5,.5}},q[12];unsigned n=4;
    if(!inside){
        n=clip(p,n,q,f->dx,f->ex,-f->x);n=clip(q,n,p,-f->dx,-f->ex,f->x-f->width);
        n=clip(p,n,q,f->dy,f->ey,-f->y);n=clip(q,n,p,-f->dy,-f->ey,f->y-f->height);}
    if(!n)return 0;
    if(g->radial&&!mean)return radial_pixel(g,f,p,n);
    if(mean||(!g->radial&&next>=high&&(low==high||!g->nonlinear||isfinite(slope(g,t))))){Point center;double weight=moments(p,n,&center);if(!weight)return 0;
        float color[4];if(mean)memcpy(color,g->average,sizeof(color));
        else if(g->radial){uint32_t v=css_gradient_sample(g,f->x+f->dx*center.x+f->ex*center.y,f->y+f->dy*center.x+f->ey*center.y);
            color[0]=((v>>16)&255)/255.f;color[1]=((v>>8)&255)/255.f;color[2]=(v&255)/255.f;color[3]=(v>>24)/255.f;}
        else css_gradient_sample_line(g,t+a*center.x+b*center.y,color);
        double c[4];for(unsigned k=0;k<4;++k)c[k]=color[k]*weight;return packed(c);}
    Footprint shape={.p=p,.count=n,.t=t,.a=a,.b=b};
    double sum[4]={0};size_t limit=g->count*3+4;
    for(size_t step=0;low<high&&step<limit;++step){double end=fmin(high,next);
        integrate(g,&shape,low,end,sum);
        low=end;if(low>=high)break;next=next_boundary(g,low);
    }
    return packed(sum);
}

static uint32_t pixel(const float color[4])
{
    unsigned c[4];for(unsigned k=0;k<4;++k)c[k]=(unsigned)lround(fmax(0,fmin(1,color[k]))*255);
    for(unsigned k=0;k<3;++k)if(c[k]>c[3])c[k]=c[3];
    return (c[3]<<24)|(c[0]<<16)|(c[1]<<8)|c[2];
}
uint32_t css_gradient_sample(const CssGradientUsed *u,double x,double y)
{
    if(!u||!u->count||!isfinite(x)||!isfinite(y))return 0;if(u->solid)return pixel(u->average);
    double t;
    if(u->radial){double dy=fabs(y-u->y),ratio=u->rx/u->ry;
        /* Avoid 0*infinity at a very flat ellipse's center and intermediate
         * overflow for a tiny circle whose radius cancels out. */
        double scaled=dy==0?0:isfinite(ratio)?dy*ratio:(dy/u->ry)*u->rx;
        t=hypot(x-u->x,scaled);
    }else t=(x-u->x)*u->dx+(y-u->y)*u->dy;
    float color[4];css_gradient_sample_line(u,t,color);return pixel(color);
}
