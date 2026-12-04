/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "path_data.h"
#include <float.h>
#include <math.h>
#include <string.h>
static const double pi=3.1415926535897932384626433832795;
void aster_path_data_free(AsterPathData *g)
{if(g){aster_free(g->owner,g->commands);*g=(AsterPathData){0};}}
AsterStatus aster_path_data_emit(AsterPathData *g,AsterPathOp op,const double *p,unsigned n)
{
    for(unsigned i=0;i<n;++i)if(!isfinite(p[i]) || fabs(p[i])>FLT_MAX)return ASTER_LIMIT;
    if(g->count==ASTER_PATH_DATA_COMMAND_LIMIT)return ASTER_LIMIT;
    if(g->count==g->capacity){
        size_t next=g->capacity?g->capacity*2:16;if(next>ASTER_PATH_DATA_COMMAND_LIMIT)next=ASTER_PATH_DATA_COMMAND_LIMIT;
        AsterPathCommand *commands=aster_allocate(g->owner,next*sizeof(*commands));if(!commands)return ASTER_NOMEM;
        if(g->count)memcpy(commands,g->commands,g->count*sizeof(*commands));
        aster_free(g->owner,g->commands);g->commands=commands;g->capacity=next;
    }
    AsterPathCommand command={.op=op};for(unsigned i=0;i<n;++i)command.p[i]=(float)p[i];
    g->commands[g->count++]=command;return ASTER_OK;
}
static AsterStatus point(AsterPathData *g,AsterPathOp op,double x,double y)
{double p[]={x,y};return aster_path_data_emit(g,op,p,2);}
/* SVG2 Appendix B endpoint-to-center conversion. Normalized coordinates avoid
 * squaring the raw radius/product four times and overflowing intermediates.
 * Subdivide at <=45 degrees: max relative radial error ~4.3e-6 before float
 * rounding. One input arc emits at most eight cubic segments. */
static AsterStatus arc(AsterPathData *g,double x,double y,const double p[7])
{
    double rx=fabs(p[0]),ry=fabs(p[1]),endx=p[5],endy=p[6];
    if(x==endx && y==endy)return ASTER_OK;
    if((float)rx==0 || (float)ry==0)return point(g,ASTER_LINE,endx,endy);
    double phi=fmod(p[2],360)*(pi/180),cs=cos(phi),sn=sin(phi);
    double dx=(x-endx)/2,dy=(y-endy)/2,px=cs*dx+sn*dy,py=-sn*dx+cs*dy;
    double ux=px/rx,uy=py/ry,norm=hypot(ux,uy);
    if(norm>1){rx*=norm;ry*=norm;ux=px/rx;uy=py/ry;}
    double square=ux*ux+uy*uy;
    double factor=square>0?sqrt(fmax(0,(1-square)/square)):0;
    if(p[3]==p[4])factor=-factor;
    double cxn=factor*uy,cyn=-factor*ux;
    double cx=cs*rx*cxn-sn*ry*cyn+(x+endx)/2,cy=sn*rx*cxn+cs*ry*cyn+(y+endy)/2;
    double ax=ux-cxn,ay=uy-cyn,bx=-ux-cxn,by=-uy-cyn;
    double start=atan2(ay,ax),sweep=atan2(ax*by-ay*bx,ax*bx+ay*by);
    if(!p[4] && sweep>0)sweep-=2*pi;else if(p[4] && sweep<0)sweep+=2*pi;
    unsigned count=(unsigned)ceil(fabs(sweep)/(pi/4));if(!count)return point(g,ASTER_LINE,endx,endy);
    if(count>8)count=8;
    double step=sweep/count;
    for(unsigned i=0;i<count;++i){
        double t=start+i*step,u=t+step,k=4*tan(step/4)/3;
        double ct=cos(t),st=sin(t),cu=cos(u),su=sin(u);
        double a=ct-k*st,b=st+k*ct,c=cu+k*su,d=su-k*cu;
        double commands[]={cx+rx*cs*a-ry*sn*b,cy+rx*sn*a+ry*cs*b,
            cx+rx*cs*c-ry*sn*d,cy+rx*sn*c+ry*cs*d,
            cx+rx*cs*cu-ry*sn*su,cy+rx*sn*cu+ry*cs*su};
        if(i+1==count){commands[4]=endx;commands[5]=endy;}
        AsterStatus status=aster_path_data_emit(g,ASTER_CUBIC,commands,6);if(status!=ASTER_OK)return status;
    }
    return ASTER_OK;
}
static unsigned arguments(char c)
{
    switch(c){case 'M':case 'L':case 'T':return 2;case 'H':case 'V':return 1;
        case 'C':return 6;case 'S':case 'Q':return 4;case 'A':return 7;default:return 0;}
}
static bool letter(char c){return (c>='A' && c<='Z') || (c>='a' && c<='z');}
AsterStatus aster_path_data_parse(Aster *a,const char *data,size_t length,AsterPathData *out)
{
    if(!a || !out || (!data && length))return ASTER_INVALID;
    *out=(AsterPathData){.owner=a};if(length>ASTER_PATH_DATA_BYTE_LIMIT)return ASTER_LIMIT;
    AsterPathScan s={data,length,0};double x=0,y=0,mx=0,my=0,cx=0,cy=0;char command=0,previous=0;
    AsterStatus status=ASTER_OK;bool repeated=false;
    for(;;){
        aster_path_space(&s);if(s.at==length)break;
        if(letter(data[s.at])){command=data[s.at++];repeated=false;}
        bool relative=command>='a' && command<='z';char op=relative?(char)(command-'a'+'A'):command;
        if(!out->count && op!='M'){status=ASTER_INVALID;break;}
        if(op=='Z'){
            status=aster_path_data_emit(out,ASTER_CLOSE,NULL,0);if(status!=ASTER_OK)break;
            x=mx;y=my;previous='Z';command=0;continue;
        }
        unsigned count=arguments(op);if(!count){status=ASTER_INVALID;break;}
        double p[7]={0};
        for(unsigned i=0;i<count;++i){
            if(!aster_path_separator(&s,i>0 || repeated)){status=ASTER_INVALID;break;}
            if(op=='A' && (i==3 || i==4)){
                if(data[s.at]!='0' && data[s.at]!='1'){status=ASTER_INVALID;break;}
                p[i]=data[s.at++]-'0';
            }else if(!aster_path_number(&s,&p[i])){status=ASTER_INVALID;break;}
        }
        if(status!=ASTER_OK)break;
        if(relative){
            if(op=='H')p[0]+=x;else if(op=='V')p[0]+=y;
            else if(op=='A'){p[5]+=x;p[6]+=y;}
            else for(unsigned i=0;i<count;i+=2){p[i]+=x;p[i+1]+=y;}
        }
        if(op=='M' || op=='L'){
            status=point(out,op=='M'?ASTER_MOVE:ASTER_LINE,p[0],p[1]);x=p[0];y=p[1];
            if(op=='M'){mx=x;my=y;command=relative?'l':'L';}
        }else if(op=='H' || op=='V'){
            if(op=='H')x=p[0];else y=p[0];status=point(out,ASTER_LINE,x,y);
        }else if(op=='C' || op=='S'){
            if(op=='S'){
                memmove(p+2,p,4*sizeof(*p));
                p[0]=(previous=='C' || previous=='S')?2*x-cx:x;
                p[1]=(previous=='C' || previous=='S')?2*y-cy:y;
            }
            status=aster_path_data_emit(out,ASTER_CUBIC,p,6);cx=p[2];cy=p[3];x=p[4];y=p[5];
        }else if(op=='Q' || op=='T'){
            if(op=='T'){
                p[2]=p[0];p[3]=p[1];p[0]=(previous=='Q' || previous=='T')?2*x-cx:x;
                p[1]=(previous=='Q' || previous=='T')?2*y-cy:y;
            }
            double cubic[]={x+(p[0]-x)*2/3,y+(p[1]-y)*2/3,p[2]+(p[0]-p[2])*2/3,p[3]+(p[1]-p[3])*2/3,p[2],p[3]};
            status=aster_path_data_emit(out,ASTER_CUBIC,cubic,6);cx=p[0];cy=p[1];x=p[2];y=p[3];
        }else{status=arc(out,x,y,p);x=p[5];y=p[6];}
        if(status!=ASTER_OK)break;previous=op;repeated=true;
    }
    out->error_offset=s.at;
    if(status!=ASTER_OK && status!=ASTER_INVALID){size_t offset=s.at;aster_path_data_free(out);out->error_offset=offset;}
    return status;
}
