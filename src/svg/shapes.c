/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "geometry.h"
#include <math.h>
static AsterStatus finish(SvgGeometry *out,AsterStatus status)
{if(status!=ASTER_OK && status!=ASTER_INVALID)svg_geometry_free(out);return status;}
static AsterStatus rectangle(Aster *a,double x,double y,double w,double h,double rx,double ry,bool query,SvgGeometry *out)
{
    if(!a || !out)return ASTER_INVALID;*out=(SvgGeometry){.owner=a};
    if(!isfinite(x) || !isfinite(y) || !isfinite(w) || !isfinite(h) || !isfinite(rx) || !isfinite(ry) || w<0 || h<0 || rx<0 || ry<0)return ASTER_INVALID;
    if(!query && (!w || !h))return ASTER_OK;
    rx=fmin(rx,w/2);ry=fmin(ry,h/2);
    if(!rx || !ry)rx=ry=0;
    /* Two cubics per rounded corner use the same <=45 degree arc accuracy as
     * path A; avoid rendering visibly different rect and equivalent path data. */
    const double pi=3.14159265358979323846;double p[]={x+rx,y};
    AsterStatus status=svg_geometry_emit(out,ASTER_MOVE,p,2);
    double centers[][2]={{x+w-rx,y+ry},{x+w-rx,y+h-ry},{x+rx,y+h-ry},{x+rx,y+ry}};
    for(unsigned corner=0;corner<4 && status==ASTER_OK;++corner){
        double start=(-.5+corner*.5)*pi,cx=centers[corner][0],cy=centers[corner][1];
        p[0]=cx+rx*cos(start);p[1]=cy+ry*sin(start);status=svg_geometry_emit(out,ASTER_LINE,p,2);
        if(rx && ry)for(unsigned half=0;half<2 && status==ASTER_OK;++half){
            double t=start+half*pi/4,u=t+pi/4,k=4*tan(pi/16)/3;
            double c[]={cx+rx*(cos(t)-k*sin(t)),cy+ry*(sin(t)+k*cos(t)),
                cx+rx*(cos(u)+k*sin(u)),cy+ry*(sin(u)-k*cos(u)),cx+rx*cos(u),cy+ry*sin(u)};
            status=svg_geometry_emit(out,ASTER_CUBIC,c,6);
        }
    }
    if(status==ASTER_OK)status=svg_geometry_emit(out,ASTER_CLOSE,NULL,0);return finish(out,status);
}
AsterStatus svg_geometry_rect(Aster *a,double x,double y,double w,double h,double rx,double ry,SvgGeometry *out)
{return rectangle(a,x,y,w,h,rx,ry,false,out);}
AsterStatus svg_geometry_rect_path(Aster *a,double x,double y,double w,double h,double rx,double ry,SvgGeometry *out)
{return rectangle(a,x,y,w,h,rx,ry,true,out);}
AsterStatus svg_geometry_ellipse(Aster *a,double cx,double cy,double rx,double ry,SvgGeometry *out)
{
    if(!a || !out)return ASTER_INVALID;*out=(SvgGeometry){.owner=a};
    if(!isfinite(cx) || !isfinite(cy) || !isfinite(rx) || !isfinite(ry) || rx<0 || ry<0)return ASTER_INVALID;
    if(!rx || !ry)return ASTER_OK;
    const double pi=3.14159265358979323846;double p[]={cx+rx,cy};
    AsterStatus status=svg_geometry_emit(out,ASTER_MOVE,p,2);
    for(unsigned i=0;i<8 && status==ASTER_OK;++i){
        double t=i*pi/4,u=t+pi/4,k=4*tan(pi/16)/3;
        double c[]={cx+rx*(cos(t)-k*sin(t)),cy+ry*(sin(t)+k*cos(t)),
            cx+rx*(cos(u)+k*sin(u)),cy+ry*(sin(u)-k*cos(u)),cx+rx*cos(u),cy+ry*sin(u)};
        if(i==7){c[4]=cx+rx;c[5]=cy;}
        status=svg_geometry_emit(out,ASTER_CUBIC,c,6);
    }
    if(status==ASTER_OK)status=svg_geometry_emit(out,ASTER_CLOSE,NULL,0);return finish(out,status);
}
AsterStatus svg_geometry_points(Aster *a,const char *data,size_t length,bool close,SvgGeometry *out)
{
    if(!a || !out || (!data && length))return ASTER_INVALID;*out=(SvgGeometry){.owner=a};
    if(length>SVG_ATTRIBUTE_BYTE_LIMIT)return ASTER_LIMIT;
    SvgScan s={data,length,0};AsterStatus status=ASTER_OK;bool first=true;
    for(;;){
        svg_space(&s);if(s.at==length)break;double p[2];
        if(!svg_separator(&s,!first) || !svg_number(&s,p) || !svg_separator(&s,true) || !svg_number(&s,p+1)){status=ASTER_INVALID;break;}
        status=svg_geometry_emit(out,first?ASTER_MOVE:ASTER_LINE,p,2);if(status!=ASTER_OK)break;first=false;
    }
    out->error_offset=s.at;
    if((status==ASTER_OK || status==ASTER_INVALID) && close && out->count){
        AsterStatus ended=svg_geometry_emit(out,ASTER_CLOSE,NULL,0);if(ended!=ASTER_OK)status=ended;
    }
    return finish(out,status);
}
