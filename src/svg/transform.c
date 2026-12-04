/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "geometry.h"
#include <float.h>
#include <math.h>
#include <string.h>
static const double radians=.017453292519943295769;
SvgMatrix svg_matrix_multiply(SvgMatrix x,SvgMatrix y)
{
    return (SvgMatrix){x.a*y.a+x.c*y.b,x.b*y.a+x.d*y.b,x.a*y.c+x.c*y.d,x.b*y.c+x.d*y.d,
        x.a*y.e+x.c*y.f+x.e,x.b*y.e+x.d*y.f+x.f};
}
static bool valid(SvgMatrix m)
{
    double v[]={m.a,m.b,m.c,m.d,m.e,m.f};
    for(unsigned i=0;i<6;++i)if(!isfinite(v[i]) || fabs(v[i])>FLT_MAX)return false;return true;
}
static bool name(const char *s,size_t n,const char *word){return n==strlen(word) && !memcmp(s,word,n);}
static bool separation(SvgScan *s)
{
    size_t at=s->at;svg_space(s);
    if(s->at<s->length && s->data[s->at]==','){++s->at;svg_space(s);return true;}
    return s->at>at;
}
AsterStatus svg_transform_parse(const char *data,size_t length,SvgMatrix *out)
{
    if(!out || (!data && length))return ASTER_INVALID;
    *out=SVG_IDENTITY;if(length>SVG_ATTRIBUTE_BYTE_LIMIT)return ASTER_LIMIT;
    SvgScan s={data,length,0};SvgMatrix result=SVG_IDENTITY;
    for(;;){
        svg_space(&s);if(s.at==length)break;
        size_t start=s.at;
        while(s.at<length && ((data[s.at]>='a' && data[s.at]<='z') || (data[s.at]>='A' && data[s.at]<='Z')))++s.at;
        size_t n=s.at-start;svg_space(&s);
        if(!n || s.at==length || data[s.at++]!='(')return ASTER_INVALID;
        double p[6];unsigned count=0;
        for(;;){
            svg_space(&s);if(count==6 || !svg_number(&s,&p[count++]))return ASTER_INVALID;
            size_t before=s.at;svg_space(&s);
            if(s.at<length && data[s.at]==')'){++s.at;break;}
            s.at=before;if(!separation(&s))return ASTER_INVALID;
        }
        SvgMatrix m=SVG_IDENTITY;
        if(name(data+start,n,"matrix") && count==6)m=(SvgMatrix){p[0],p[1],p[2],p[3],p[4],p[5]};
        else if(name(data+start,n,"translate") && (count==1 || count==2)){m.e=p[0];m.f=count==2?p[1]:0;}
        else if(name(data+start,n,"scale") && (count==1 || count==2)){m.a=p[0];m.d=count==2?p[1]:p[0];}
        else if(name(data+start,n,"rotate") && (count==1 || count==3)){
            double angle=fmod(p[0],360)*radians;m.a=m.d=cos(angle);m.b=sin(angle);m.c=-m.b;
            if(count==3){m.e=p[1]-m.a*p[1]-m.c*p[2];m.f=p[2]-m.b*p[1]-m.d*p[2];}
        }else if((name(data+start,n,"skewX") || name(data+start,n,"skewY")) && count==1){
            double tangent=tan(fmod(p[0],180)*radians);if(data[start+4]=='X')m.c=tangent;else m.b=tangent;
        }else return ASTER_INVALID;
        result=svg_matrix_multiply(result,m);if(!valid(result))return ASTER_LIMIT;
        svg_space(&s);
        if(s.at<length && data[s.at]==','){++s.at;svg_space(&s);if(s.at==length)return ASTER_INVALID;}
    }
    *out=result;return ASTER_OK;
}
AsterStatus svg_viewbox_parse(const char *data,size_t length,double out[4])
{
    if(!out || (!data && length))return ASTER_INVALID;
    if(length>SVG_ATTRIBUTE_BYTE_LIMIT)return ASTER_LIMIT;
    SvgScan s={data,length,0};double p[4];svg_space(&s);
    for(unsigned i=0;i<4;++i){if(i && !separation(&s))return ASTER_INVALID;if(!svg_number(&s,p+i))return ASTER_INVALID;}
    svg_space(&s);if(s.at!=length || p[2]<0 || p[3]<0)return ASTER_INVALID;
    memcpy(out,p,sizeof(p));return ASTER_OK;
}
static bool token(SvgScan *s,const char *word)
{
    size_t n=strlen(word);if(s->length-s->at<n || memcmp(s->data+s->at,word,n))return false;
    size_t end=s->at+n;if(end<s->length && s->data[end]!=' ' && s->data[end]!='\t' && s->data[end]!='\n' && s->data[end]!='\r')return false;
    s->at=end;svg_space(s);return true;
}
AsterStatus svg_viewbox_matrix(const double box[4],double width,double height,const char *aspect,size_t length,SvgMatrix *out)
{
    if(!out || !box || (!aspect && length))return ASTER_INVALID;
    *out=SVG_IDENTITY;
    if(length>SVG_ATTRIBUTE_BYTE_LIMIT)return ASTER_LIMIT;
    for(unsigned i=0;i<4;++i)if(!isfinite(box[i]))return ASTER_INVALID;
    if(!isfinite(width) || !isfinite(height) || width<0 || height<0 || box[2]<0 || box[3]<0)return ASTER_INVALID;
    SvgScan s={aspect,length,0};svg_space(&s);bool none=false,slice=false;unsigned ax=1,ay=1;
    if(s.at<length){
        /* SVG 1.1 defer is retained for authored assets; it has no effect here. */
        token(&s,"defer");
        if(token(&s,"none"))none=true;
        else{
            static const char *const names[]={"xMinYMin","xMidYMin","xMaxYMin","xMinYMid","xMidYMid","xMaxYMid","xMinYMax","xMidYMax","xMaxYMax"};
            unsigned i;for(i=0;i<9;++i)if(token(&s,names[i])){ax=i%3;ay=i/3;break;}
            if(i==9)return ASTER_INVALID;
        }
        if(s.at<length){slice=token(&s,"slice");if(!slice && !token(&s,"meet"))return ASTER_INVALID;}
        if(s.at!=length)return ASTER_INVALID;
    }
    if(!box[2] || !box[3] || !width || !height){*out=(SvgMatrix){0};return ASTER_OK;}
    double x=width/box[2],y=height/box[3];
    if(!none)x=y=slice?fmax(x,y):fmin(x,y);
    SvgMatrix result={x,0,0,y,-box[0]*x,-box[1]*y};
    if(!none){result.e+=(width-box[2]*x)*ax/2;result.f+=(height-box[3]*y)*ay/2;}
    if(!valid(result))return ASTER_LIMIT;*out=result;return ASTER_OK;
}
