/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "path.h"
#include "../geometry/path_data.h"
#include <float.h>
#include <math.h>
#include <string.h>
static const double pi=3.1415926535897932384626433832795;
static unsigned coordinates(AsterPathOp op){return op==ASTER_CUBIC?6:op==ASTER_CLOSE?0:2;}
void canvas_path_dispose(CanvasPath *p)
{Aster *a=p->owner;aster_free(a,p->commands);*p=(CanvasPath){.owner=a};}
void canvas_path_clear(CanvasPath *p)
{
    if(p->capacity>64){canvas_path_dispose(p);return;}
    p->count=0;p->has_point=p->has_segment=false;p->x=p->y=p->start_x=p->start_y=0;
}
static void transform(CanvasMatrix m,double *x,double *y)
{double a=*x,b=*y;*x=m.a*a+m.c*b+m.e;*y=m.b*a+m.d*b+m.f;}
bool canvas_matrix_inverse(CanvasMatrix m,CanvasMatrix *out)
{
    double scale=fmax(fmax(fabs(m.a),fabs(m.b)),fmax(fabs(m.c),fabs(m.d)));
    if(!scale || !isfinite(scale))return false;
    double a=m.a/scale,b=m.b/scale,c=m.c/scale,d=m.d/scale,det=a*d-b*c;
    if(!det)return false;
    CanvasMatrix inverse={d/det/scale,-b/det/scale,-c/det/scale,a/det/scale,0,0};
    inverse.e=-inverse.a*m.e-inverse.c*m.f;inverse.f=-inverse.b*m.e-inverse.d*m.f;
    if(!isfinite(inverse.a)||!isfinite(inverse.b)||!isfinite(inverse.c)||!isfinite(inverse.d)||!isfinite(inverse.e)||!isfinite(inverse.f))return false;
    *out=inverse;return true;
}
static AsterStatus grow(CanvasPath *p,size_t count)
{
    if(count>CANVAS_PAINT_PATH_COMMANDS-p->count)return ASTER_LIMIT;
    size_t required=p->count+count;
    if(required>p->capacity){
        size_t capacity=p->capacity?p->capacity*2:16;
        if(capacity<required)capacity=required;if(capacity>CANVAS_PAINT_PATH_COMMANDS)capacity=CANVAS_PAINT_PATH_COMMANDS;
        CanvasPathCommand *next=aster_reallocate(p->owner,p->commands,capacity*sizeof(*next));if(!next)return ASTER_NOMEM;
        p->commands=next;p->capacity=capacity;
    }
    return ASTER_OK;
}
static void follow(CanvasPath *p,const CanvasPathCommand *commands,size_t count)
{
    for(size_t i=0;i<count;++i){const CanvasPathCommand *c=&commands[i];
        if(c->op==ASTER_CLOSE){p->x=p->start_x;p->y=p->start_y;continue;}
        unsigned n=coordinates(c->op);p->x=c->p[n-2];p->y=c->p[n-1];
        if(c->op==ASTER_MOVE){p->start_x=p->x;p->start_y=p->y;p->has_point=true;p->has_segment=false;}
        else p->has_segment=true;
    }
}
static AsterStatus append(CanvasPath *p,const CanvasPathCommand *commands,size_t count)
{
    for(size_t i=0;i<count;++i)for(unsigned j=0;j<coordinates(commands[i].op);++j)
        if(!isfinite(commands[i].p[j]))return ASTER_LIMIT;
    AsterStatus status=grow(p,count);if(status!=ASTER_OK)return status;
    if(count)memcpy(p->commands+p->count,commands,count*sizeof(*commands));p->count+=count;
    follow(p,commands,count);return ASTER_OK;
}
static void map(CanvasPathCommand *c,CanvasMatrix m)
{for(unsigned i=0;i<coordinates(c->op);i+=2)transform(m,&c->p[i],&c->p[i+1]);}
AsterStatus canvas_path_add(CanvasPath *p,const CanvasPath *source,CanvasMatrix m,bool fresh)
{
    if(!p || !source || !p->owner || p->owner!=source->owner)return ASTER_INVALID;
    if(!source->count)return ASTER_OK;
    size_t count=source->count,base=p->count,extra=fresh?1:0;
    for(size_t i=0;i<count;++i){CanvasPathCommand c=source->commands[i];map(&c,m);
        for(unsigned j=0;j<coordinates(c.op);++j)if(!isfinite(c.p[j]))return ASTER_LIMIT;}
    AsterStatus status=grow(p,count+extra);if(status!=ASTER_OK)return status;
    /* source may be p: only write after the original commands, and read the
     * potentially relocated array via source again after grow. */
    for(size_t i=0;i<count;++i){CanvasPathCommand c=source->commands[i];map(&c,m);p->commands[base+i]=c;}
    follow(p,p->commands+base,count);p->count=base+count;
    if(fresh){CanvasPathCommand c={ASTER_MOVE,{p->x,p->y}};p->commands[p->count++]=c;follow(p,&c,1);}
    return ASTER_OK;
}
AsterStatus canvas_path_parse(CanvasPath *p,const char *text,size_t length)
{
    if(!p || !p->owner || (!text && length))return ASTER_INVALID;
    AsterPathData data={0};AsterStatus status=aster_path_data_parse(p->owner,text,length,&data);
    if(status!=ASTER_OK && status!=ASTER_INVALID)return status;
    CanvasPath result={.owner=p->owner};status=grow(&result,data.count+(data.count?1:0));
    if(status==ASTER_OK){
        for(size_t i=0;i<data.count;++i){CanvasPathCommand c={.op=data.commands[i].op};
            for(unsigned j=0;j<coordinates(c.op);++j)c.p[j]=data.commands[i].p[j];result.commands[result.count++]=c;}
        follow(&result,result.commands,result.count);
        if(result.count){CanvasPathCommand c={ASTER_MOVE,{result.x,result.y}};result.commands[result.count++]=c;follow(&result,&c,1);}
        canvas_path_dispose(p);*p=result;
    }
    aster_path_data_free(&data);return status;
}
/* Center parameterization, <=45 degree cubic segments. The approximation has
 * relative radial error <=4.3e-6 before backend float conversion. */
static size_t ellipse(CanvasPathCommand *out,AsterPathOp first,double x,double y,double rx,double ry,
                      double rotation,double start,double sweep)
{
    double cs=cos(rotation),sn=sin(rotation),ct=cos(start),st=sin(start);
    out[0]=(CanvasPathCommand){first,{x+rx*cs*ct-ry*sn*st,y+rx*sn*ct+ry*cs*st}};
    unsigned segments=(unsigned)ceil(fabs(sweep)/(pi/4));if(segments>8)segments=8;
    if(!segments)return 1;
    double step=sweep/segments;
    for(unsigned i=0;i<segments;++i){
        double t=start+i*step,u=t+step,k=4*tan(step/4)/3;
        double a=cos(t)-k*sin(t),b=sin(t)+k*cos(t),c=cos(u)+k*sin(u),d=sin(u)-k*cos(u);
        out[i+1]=(CanvasPathCommand){ASTER_CUBIC,{x+rx*cs*a-ry*sn*b,y+rx*sn*a+ry*cs*b,
            x+rx*cs*c-ry*sn*d,y+rx*sn*c+ry*cs*d,x+rx*cs*cos(u)-ry*sn*sin(u),y+rx*sn*cos(u)+ry*cs*sin(u)}};
    }
    if(fabs(sweep)==2*pi){out[segments].p[4]=out[0].p[0];out[segments].p[5]=out[0].p[1];}
    return segments+1;
}
AsterStatus canvas_path_build(CanvasPath *p,CanvasMatrix m,CanvasPathOperation op,const double *v)
{
    if(!p || !p->owner)return ASTER_INVALID;
    static const unsigned arity[]={0,0,2,2,4,6,4,8,5,12};
    if((unsigned)op>=sizeof(arity)/sizeof(*arity) || (arity[op] && !v))return ASTER_INVALID;
    for(unsigned i=0;i<arity[op];++i)if(!isfinite(v[i]))return ASTER_OK;
    if(op==CANVAS_PATH_BEGIN){canvas_path_clear(p);return ASTER_OK;}
    CanvasPathCommand out[16];size_t count=0;bool mapped=false;
    if(op==CANVAS_PATH_CLOSE){
        if(!p->has_segment)return ASTER_OK;
        out[0]=(CanvasPathCommand){ASTER_CLOSE,{0}};out[1]=(CanvasPathCommand){ASTER_MOVE,{p->start_x,p->start_y}};count=2;mapped=true;
    }else if(op==CANVAS_PATH_MOVE || op==CANVAS_PATH_LINE){
        out[0]=(CanvasPathCommand){op==CANVAS_PATH_MOVE || !p->has_point?ASTER_MOVE:ASTER_LINE,{v[0],v[1]}};count=1;
    }else if(op==CANVAS_PATH_CUBIC){
        if(!p->has_point)out[count++]=(CanvasPathCommand){ASTER_MOVE,{v[0],v[1]}};
        out[count]=(CanvasPathCommand){.op=ASTER_CUBIC};memcpy(out[count++].p,v,6*sizeof(*v));
    }else if(op==CANVAS_PATH_QUADRATIC){
        double cx=v[0],cy=v[1],x=v[2],y=v[3];transform(m,&cx,&cy);transform(m,&x,&y);
        double px=p->has_point?p->x:cx,py=p->has_point?p->y:cy;
        if(!p->has_point)out[count++]=(CanvasPathCommand){ASTER_MOVE,{cx,cy}};
        out[count++]=(CanvasPathCommand){ASTER_CUBIC,{px+(cx-px)*2/3,py+(cy-py)*2/3,x+(cx-x)*2/3,y+(cy-y)*2/3,x,y}};mapped=true;
    }else if(op==CANVAS_PATH_RECT){
        double x=v[0],y=v[1],w=v[2],h=v[3];
        out[0]=(CanvasPathCommand){ASTER_MOVE,{x,y}};out[1]=(CanvasPathCommand){ASTER_LINE,{x+w,y}};
        out[2]=(CanvasPathCommand){ASTER_LINE,{x+w,y+h}};out[3]=(CanvasPathCommand){ASTER_LINE,{x,y+h}};
        out[4]=(CanvasPathCommand){ASTER_CLOSE,{0}};out[5]=out[0];count=6;
    }else if(op==CANVAS_PATH_ROUND_RECT){
        double r[8],largest=0,w=fabs(v[2]),h=fabs(v[3]);
        for(unsigned i=0;i<8;++i){if(v[i+4]<0)return ASTER_INVALID;largest=fmax(largest,v[i+4]);r[i]=v[i+4];}
        if(largest){
            for(unsigned i=0;i<8;++i)r[i]/=largest;
            double scale=largest,sums[]={r[0]+r[2],r[3]+r[5],r[4]+r[6],r[7]+r[1]};
            for(unsigned i=0;i<4;++i)if(sums[i])scale=fmin(scale,(i%2?h:w)/sums[i]);
            for(unsigned i=0;i<8;++i)r[i]*=scale;
        }
        out[count++]=(CanvasPathCommand){ASTER_MOVE,{r[0],0}};
        count+=ellipse(out+count,ASTER_LINE,w-r[2],r[3],r[2],r[3],0,-pi/2,pi/2);
        count+=ellipse(out+count,ASTER_LINE,w-r[4],h-r[5],r[4],r[5],0,0,pi/2);
        count+=ellipse(out+count,ASTER_LINE,r[6],h-r[7],r[6],r[7],0,pi/2,pi/2);
        count+=ellipse(out+count,ASTER_LINE,r[0],r[1],r[0],r[1],0,pi,pi/2);
        out[count++]=(CanvasPathCommand){ASTER_CLOSE,{0}};
        out[count++]=(CanvasPathCommand){ASTER_MOVE,{0,0}};
        CanvasMatrix box={v[2]<0?-1:1,0,0,v[3]<0?-1:1,v[0],v[1]};
        for(size_t i=0;i<count;++i)map(&out[i],box);
    }else if(op==CANVAS_PATH_ELLIPSE){
        if(v[2]<0 || v[3]<0)return ASTER_INVALID;
        double start=fmod(v[5],2*pi),end=fmod(v[6],2*pi),sweep=fmod(end-start,2*pi);bool ccw=v[7]!=0;
        if((!ccw && v[6]>=v[5] && v[6]-v[5]>=2*pi) || (ccw && v[5]>=v[6] && v[5]-v[6]>=2*pi))sweep=ccw?-2*pi:2*pi;
        else{if(ccw && sweep>0)sweep-=2*pi;else if(!ccw && sweep<0)sweep+=2*pi;}
        count=ellipse(out,p->has_point?ASTER_LINE:ASTER_MOVE,v[0],v[1],v[2],v[3],fmod(v[4],2*pi),start,sweep);
    }else if(op==CANVAS_PATH_ARC_TO){
        if(v[4]<0){
            /* HTML ensures the initial subpath before the radius exception. */
            if(!p->has_point){CanvasPathCommand point={ASTER_MOVE,{v[0],v[1]}};map(&point,m);
                AsterStatus status=append(p,&point,1);if(status!=ASTER_OK)return status;}
            return ASTER_INVALID;
        }
        if(!p->has_point){out[0]=(CanvasPathCommand){ASTER_MOVE,{v[0],v[1]}};count=1;}
        else{
            CanvasMatrix inverse;if(!canvas_matrix_inverse(m,&inverse))return ASTER_OK;
            double x=p->x,y=p->y;transform(inverse,&x,&y);
            double ux=x-v[0],uy=y-v[1],vx=v[2]-v[0],vy=v[3]-v[1],ul=hypot(ux,uy),vl=hypot(vx,vy);
            if(!ul || !vl || !v[4]){out[0]=(CanvasPathCommand){ASTER_LINE,{v[0],v[1]}};count=1;}
            else{
                ux/=ul;uy/=ul;vx/=vl;vy/=vl;double cross=ux*vy-uy*vx,dot=ux*vx+uy*vy;
                if(!cross){out[0]=(CanvasPathCommand){ASTER_LINE,{v[0],v[1]}};count=1;}
                else{
                    double distance=v[4]*(1+dot)/fabs(cross),tx=v[0]+ux*distance,ty=v[1]+uy*distance;
                    double side=cross<0?-1:1,cx=tx-uy*v[4]*side,cy=ty+ux*v[4]*side;
                    double ex=v[0]+vx*distance,ey=v[1]+vy*distance,start=atan2(ty-cy,tx-cx),end=atan2(ey-cy,ex-cx),sweep=end-start;
                    if(cross<0 && sweep<0)sweep+=2*pi;else if(cross>0 && sweep>0)sweep-=2*pi;
                    count=ellipse(out,ASTER_LINE,cx,cy,v[4],v[4],0,start,sweep);
                    out[0].p[0]=tx;out[0].p[1]=ty;out[count-1].p[4]=ex;out[count-1].p[5]=ey;
                }
            }
        }
    }else return ASTER_INVALID;
    if(!mapped)for(size_t i=0;i<count;++i)map(&out[i],m);
    return append(p,out,count);
}
AsterStatus canvas_path_raster_into(const CanvasPath *p,CanvasMatrix m,AsterPathCommand *commands)
{
    for(size_t i=0;i<p->count;++i){
        commands[i]=(AsterPathCommand){.op=p->commands[i].op};
        for(unsigned j=0;j<coordinates(commands[i].op);j+=2){double x=p->commands[i].p[j],y=p->commands[i].p[j+1];transform(m,&x,&y);
            if(!isfinite(x)||!isfinite(y)||fabs(x)>FLT_MAX||fabs(y)>FLT_MAX)return ASTER_LIMIT;
            commands[i].p[j]=(float)x;commands[i].p[j+1]=(float)y;
        }
    }
    return ASTER_OK;
}
AsterStatus canvas_path_raster(const CanvasPath *p,CanvasMatrix m,AsterPathCommand **out)
{
    *out=NULL;if(!p->count)return ASTER_OK;
    AsterPathCommand *commands=aster_allocate(p->owner,p->count*sizeof(*commands));if(!commands)return ASTER_NOMEM;
    AsterStatus status=canvas_path_raster_into(p,m,commands);
    if(status!=ASTER_OK){aster_free(p->owner,commands);return status;}
    *out=commands;return ASTER_OK;
}
