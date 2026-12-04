/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "clip.h"
#include <math.h>
#include <string.h>
void canvas_clip_retain(CanvasClip *p){if(p)++p->references;}
void canvas_clip_release(CanvasClip *p)
{
    while(p && !--p->references){CanvasClip *parent=p->parent;Aster *a=p->owner;
        aster_free(a,p->commands);aster_free(a,p);p=parent;}
}
static bool rectangle(const AsterPathCommand *c,size_t n)
{
    if(n!=5 && n!=6)return false;
    if(c[0].op!=ASTER_MOVE || c[1].op!=ASTER_LINE || c[2].op!=ASTER_LINE || c[3].op!=ASTER_LINE || c[4].op!=ASTER_CLOSE)return false;
    if(n==6 && (c[5].op!=ASTER_MOVE || c[5].p[0]!=c[0].p[0] || c[5].p[1]!=c[0].p[1]))return false;
    bool horizontal=c[0].p[1]==c[1].p[1] && c[1].p[0]==c[2].p[0] && c[2].p[1]==c[3].p[1] && c[3].p[0]==c[0].p[0];
    bool vertical=c[0].p[0]==c[1].p[0] && c[1].p[1]==c[2].p[1] && c[2].p[0]==c[3].p[0] && c[3].p[1]==c[0].p[1];
    return horizontal || vertical;
}
AsterStatus canvas_clip_intersect(CanvasClip **current,const CanvasPath *path,AsterFillRule rule,
                                  uint32_t width,uint32_t height,uint64_t *serial)
{return canvas_clip_intersect_matrix(current,path,CANVAS_MATRIX_IDENTITY,rule,width,height,serial);}
AsterStatus canvas_clip_intersect_matrix(CanvasClip **current,const CanvasPath *path,CanvasMatrix matrix,AsterFillRule rule,
                                  uint32_t width,uint32_t height,uint64_t *serial)
{
    if(!current || !path || !path->owner || !serial || (unsigned)rule>ASTER_FILL_EVENODD)return ASTER_INVALID;
    CanvasClip *old=*current;if(old && old->empty)return ASTER_OK;
    if(*serial==UINT64_MAX)return ASTER_LIMIT;
    AsterPathCommand *commands=NULL;AsterStatus status=canvas_path_raster(path,matrix,&commands);
    if(status!=ASTER_OK)return status;
    size_t count=path->count;Aster *a=path->owner;
    for(const CanvasClip *p=old;p;p=p->parent)
        if(p->rule==rule && p->count==count && (!count || !memcmp(p->commands,commands,count*sizeof(*commands)))){
            aster_free(a,commands);return ASTER_OK;
        }
    CanvasClip value={.owner=a,.parent=old,.commands=commands,.count=count,.references=1,.id=*serial+1,
        .left=INFINITY,.top=INFINITY,.right=-INFINITY,.bottom=-INFINITY,.rule=rule};
    bool segment=false;
    for(size_t i=0;i<count;++i){
        unsigned n=commands[i].op==ASTER_CUBIC?6:commands[i].op==ASTER_CLOSE?0:2;
        if(commands[i].op==ASTER_LINE || commands[i].op==ASTER_CUBIC)segment=true;
        for(unsigned j=0;j<n;j+=2){double x=commands[i].p[j],y=commands[i].p[j+1];
            value.left=fmin(value.left,x);value.top=fmin(value.top,y);value.right=fmax(value.right,x);value.bottom=fmax(value.bottom,y);}
    }
    value.rectangle=rectangle(commands,count) && (!old || old->rectangle);
    value.left=fmax(value.left,old?old->left:0);value.top=fmax(value.top,old?old->top:0);
    value.right=fmin(value.right,old?old->right:width);value.bottom=fmin(value.bottom,old?old->bottom:height);
    value.empty=!segment || value.left>=value.right || value.top>=value.bottom;
    if(value.empty){aster_free(a,commands);commands=NULL;value.commands=NULL;value.count=0;value.parent=NULL;value.rectangle=false;}
    else if(value.rectangle){
        if(old && value.left==old->left && value.top==old->top && value.right==old->right && value.bottom==old->bottom){
            aster_free(a,commands);return ASTER_OK;
        }
        /* Intersection of axis-aligned rectangles is one rectangle. Reuse the
         * already allocated >=5 commands; don't retain the old chain. */
        float l=(float)value.left,t=(float)value.top,r=(float)value.right,b=(float)value.bottom;
        commands[0]=(AsterPathCommand){ASTER_MOVE,{l,t}};commands[1]=(AsterPathCommand){ASTER_LINE,{r,t}};
        commands[2]=(AsterPathCommand){ASTER_LINE,{r,b}};commands[3]=(AsterPathCommand){ASTER_LINE,{l,b}};
        commands[4]=(AsterPathCommand){ASTER_CLOSE,{0}};value.count=5;value.parent=NULL;
    }
    value.depth=value.parent?value.parent->depth+1:1;
    value.payload=value.count*sizeof(*commands)+sizeof(value);
    if(value.depth>CANVAS_CLIP_DEPTH || (value.parent && value.parent->payload>SIZE_MAX-value.payload)){aster_free(a,commands);return ASTER_LIMIT;}
    if(value.parent)value.payload+=value.parent->payload;
    CanvasClip *next=aster_allocate(a,sizeof(*next));if(!next){aster_free(a,commands);return ASTER_NOMEM;}
    *next=value;canvas_clip_retain(value.parent);canvas_clip_release(old);*current=next;*serial=value.id;return ASTER_OK;
}
