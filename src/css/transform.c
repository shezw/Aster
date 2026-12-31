/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "transform.h"
#include "serialize.h"
#include "length_blend.h"
#include "internal.h"
#include <math.h>
typedef enum {
    MATRIX,TRANSLATE,TRANSLATE_X,TRANSLATE_Y,SCALE,SCALE_X,SCALE_Y,
    ROTATE,SKEW,SKEW_X,SKEW_Y,ROTATE_X,ROTATE_Y,PERSPECTIVE_FN,
#if ASTER_CSS3D_ENABLE
    MATRIX_3D,TRANSLATE_3D,TRANSLATE_Z,SCALE_3D,SCALE_Z,ROTATE_3D,ROTATE_Z,
#endif
    ORIGIN
} Operation;
#if ASTER_CSS3D_ENABLE
enum { MAX_FN_ARGS = 16 };
#else
enum { MAX_FN_ARGS = 6 };
#endif
typedef CssLengthValue Argument;
typedef struct { uint32_t first;uint8_t kind,count; } Function;
/* Zero functions identifies the live payload. Authored/materialized values
 * have at least one function; none is NULL. Keep the ordinary header at 24B. */
struct CssTransformList { Aster *owner;size_t references;uint32_t count,arguments; };
typedef struct { CssTransformList *from,*to;double progress; } LiveTransform;
static Function *list_functions(const CssTransformList *list) { return (Function *)(list+1); }
static LiveTransform *live(const CssTransformList *list) { return (LiveTransform *)(list+1); }
bool css_transform_is_live(const CssTransformList *list) { return list && !list->count; }
static Argument *arguments(const CssTransformList *list) { return (Argument *)(list_functions(list)+list->count); }
static const char *const names[]={
    "matrix","translate","translateX","translateY","scale","scaleX","scaleY",
    "rotate","skew","skewX","skewY","rotateX","rotateY","perspective"
#if ASTER_CSS3D_ENABLE
    ,"matrix3d","translate3d","translateZ","scale3d","scaleZ","rotate3d","rotateZ"
#endif
};
static const char *const lookup[]={
    "matrix","translate","translatex","translatey","scale","scalex","scaley",
    "rotate","skew","skewx","skewy","rotatex","rotatey","perspective"
#if ASTER_CSS3D_ENABLE
    ,"matrix3d","translate3d","translatez","scale3d","scalez","rotate3d","rotatez"
#endif
};
static uint32_t skip(const CssSyntax *s,uint32_t at,uint32_t end)
{ uint32_t next=css_skip(s,at);return next>end && s->tokens[at].match==end && s->tokens[end].kind==CSS_EOF ? end : next; }
static CssRange trim(const CssSyntax *s,CssRange r)
{ r.begin=css_space(s,r.begin,r.end);while(r.end>r.begin && s->tokens[r.end-1].kind==CSS_SPACE)--r.end;return r; }
static bool word(const CssSyntax *s,CssRange r,const char *text)
{ return r.end==r.begin+1 && s->tokens[r.begin].kind==CSS_IDENT && css_equal(s,s->tokens[r.begin].text,text,true); }
static double finite_number(double n) { return isnan(n) ? 0 : fmax(-1e9,fmin(1e9,n)); }
static AsterStatus argument(Aster *a,const CssSyntax *s,CssRange r,CssNumericType type,bool percent,bool defer,const CssNumericContext *context,Argument *out)
{
    r=trim(s,r);CssNumeric n;
    bool zero=type==CSS_ANGLE_VALUE && r.end==r.begin+1 && s->tokens[r.begin].kind==CSS_NUMBER && s->tokens[r.begin].number==0;
    if(!context && type==CSS_LENGTH_VALUE)percent=false;
    if(zero)n=(CssNumeric){0};else if(!css_numeric(s,r,type,percent,context,&n))return ASTER_INVALID;
    if(!out)return ASTER_OK;
    *out=(Argument){.data.number=context?finite_number(n.value):n.value};
    if(n.percentage && defer){
        if(r.end==r.begin+1 && s->tokens[r.begin].kind==CSS_PERCENTAGE){out->kind=1;out->data.number=s->tokens[r.begin].number/100;}
        else {CssNumericExpression *expression;AsterStatus status=css_numeric_compile(a,s,r,type,true,context,&expression);
            if(status!=ASTER_OK)return status;out->kind=2;out->data.expression=expression;}
    }
    return ASTER_OK;
}
static void fn_arity(Operation kind,unsigned *min_out,unsigned *max_out)
{
    switch(kind){
    case MATRIX:*min_out=*max_out=6;return;
    case TRANSLATE:case SCALE:case SKEW:*min_out=1;*max_out=2;return;
#if ASTER_CSS3D_ENABLE
    case MATRIX_3D:*min_out=*max_out=16;return;
    case TRANSLATE_3D:case SCALE_3D:*min_out=*max_out=3;return;
    case ROTATE_3D:*min_out=*max_out=4;return;
#endif
    default:*min_out=*max_out=1;return;
    }
}
static void fn_arg_spec(Operation kind,unsigned index,CssNumericType *type,bool *percent,bool *defer)
{
    *percent=false;*defer=false;*type=CSS_NUMBER_VALUE;
    switch(kind){
    case TRANSLATE:case TRANSLATE_X:case TRANSLATE_Y:
        *type=CSS_LENGTH_VALUE;*percent=true;*defer=true;return;
    case SCALE:case SCALE_X:case SCALE_Y:
        *type=CSS_NUMBER_OR_PERCENTAGE_VALUE;*percent=true;return;
    case ROTATE:case SKEW:case SKEW_X:case SKEW_Y:case ROTATE_X:case ROTATE_Y:
        *type=CSS_ANGLE_VALUE;return;
#if ASTER_CSS3D_ENABLE
    case TRANSLATE_3D:
        *type=CSS_LENGTH_VALUE;
        if(index<2){*percent=true;*defer=true;}
        return;
    case TRANSLATE_Z:
        *type=CSS_LENGTH_VALUE;return;
    case SCALE_3D:case SCALE_Z:
        *type=CSS_NUMBER_OR_PERCENTAGE_VALUE;*percent=true;return;
    case ROTATE_3D:
        *type=index==3?CSS_ANGLE_VALUE:CSS_NUMBER_VALUE;return;
    case ROTATE_Z:
        *type=CSS_ANGLE_VALUE;return;
#endif
    default:(void)index;return;
    }
}
static AsterStatus function(Aster *a,const CssSyntax *s,CssRange r,Operation *op,uint8_t *count,const CssNumericContext *context,Argument *out,CssRange ranges[MAX_FN_ARGS])
{
    if(s->tokens[r.begin].kind!=CSS_FUNCTION || (s->tokens[r.begin].match!=r.end-1 && !(s->tokens[r.begin].match==r.end && s->tokens[r.end].kind==CSS_EOF)))return ASTER_INVALID;
    unsigned kind=0;while(kind<ORIGIN && !css_equal(s,s->tokens[r.begin].text,lookup[kind],true))++kind;
    if(kind==ORIGIN)return ASTER_INVALID;
    uint32_t close=s->tokens[r.begin].match,at=css_space(s,r.begin+1,close);unsigned used=0;
    while(at<close){
        if(used==MAX_FN_ARGS)return ASTER_INVALID;
        uint32_t end=skip(s,at,close);if(end>close)return ASTER_INVALID;
        ranges[used++]=(CssRange){at,end};at=css_space(s,end,close);
        if(at==close)break;
        if(s->tokens[at++].kind!=CSS_COMMA)return ASTER_INVALID;
        at=css_space(s,at,close);if(at==close)return ASTER_INVALID;
    }
    unsigned min_a=1,max_a=1;fn_arity((Operation)kind,&min_a,&max_a);
    if(used<min_a||used>max_a)return ASTER_INVALID;
    if(kind==PERSPECTIVE_FN){
        CssRange arg0=trim(s,ranges[0]);
        if(word(s,arg0,"none")){
            if(out)out[0]=(Argument){.kind=CSS_LENGTH_PX,.data.number=0.0};
        }else{
            CssNumeric n={0};
            if(!css_numeric(s,arg0,CSS_LENGTH_VALUE,false,context,&n))return ASTER_INVALID;
            if(!n.math && n.value<0.0)return ASTER_INVALID;
            if(out)out[0]=(Argument){.kind=CSS_LENGTH_PX,.data.number=fmax(0.0,context?finite_number(n.value):n.value)};
        }
        *op=(Operation)kind;*count=1;return ASTER_OK;
    }
    for(unsigned i=0;i<used;++i){
        CssNumericType type;bool percentage,defer;
        fn_arg_spec((Operation)kind,i,&type,&percentage,&defer);
        AsterStatus status=argument(a,s,ranges[i],type,percentage,defer,context,out?&out[i]:NULL);
        if(status!=ASTER_OK)return status;
    }
    *op=(Operation)kind;*count=(uint8_t)used;return ASTER_OK;
}
static AsterStatus origin(Aster *a,const CssSyntax *s,CssRange r,const CssNumericContext *context,Argument *out,CssRange ordered[3])
{
    CssRange parts[3];unsigned count=0;
    for(uint32_t at=r.begin;at<r.end;){if(count==3)return ASTER_INVALID;uint32_t end=skip(s,at,r.end);if(end>r.end)return ASTER_INVALID;
        parts[count++]=(CssRange){at,end};at=css_space(s,end,r.end);}
    if(!count)return ASTER_INVALID;
    int axis[2]={-1,-1};double values[2]={.5,.5};bool numeric[2]={false,false};
    for(unsigned i=0;i<(count<2?count:2);++i){
        if(word(s,parts[i],"left")||word(s,parts[i],"right")){axis[i]=0;values[i]=word(s,parts[i],"right")?1:0;}
        else if(word(s,parts[i],"top")||word(s,parts[i],"bottom")){axis[i]=1;values[i]=word(s,parts[i],"bottom")?1:0;}
        else if(!word(s,parts[i],"center")){axis[i]=(int)i;numeric[i]=true;}
    }
    if(count==1 && axis[0]==1){axis[1]=0;values[1]=.5;}else if(count==1)axis[1]=1;
    if(count>=2 && axis[0]>=0 && axis[0]==axis[1])return ASTER_INVALID;
    if(axis[0]<0)axis[0]=axis[1]>=0 ? 1-axis[1] : 0;
    if(axis[1]<0)axis[1]=1-axis[0];
    for(unsigned i=0;i<2;++i){
        if(ordered)ordered[axis[i]]=i<count?parts[i]:(CssRange){0};
        if(numeric[i]){AsterStatus status=argument(a,s,parts[i],CSS_LENGTH_VALUE,true,true,context,out?&out[axis[i]]:NULL);if(status!=ASTER_OK)return status;}
        else if(out)out[axis[i]]=(Argument){.kind=1,.data.number=values[i]};
    }
    if(ordered)ordered[2]=count==3?parts[2]:(CssRange){0};
    if(count==3)return argument(a,s,parts[2],CSS_LENGTH_VALUE,false,false,context,out?&out[2]:NULL);
    if(out)out[2]=(Argument){0};return ASTER_OK;
}
static AsterStatus parse(Aster *a,const CssSyntax *s,CssRange r,bool is_origin,const CssNumericContext *context,CssTransformList *list,uint32_t *functions,uint32_t *args)
{
    r=trim(s,r);*functions=*args=0;if(r.begin==r.end)return ASTER_INVALID;
    if(is_origin){*functions=1;*args=3;if(list)list_functions(list)[0]=(Function){0,ORIGIN,3};return origin(a,s,r,context,list?arguments(list):NULL,NULL);}
    for(uint32_t at=r.begin;at<r.end;){uint32_t end=skip(s,at,r.end);if(end>r.end)return ASTER_INVALID;
        Operation op;uint8_t count;CssRange ranges[MAX_FN_ARGS];AsterStatus status=function(a,s,(CssRange){at,end},&op,&count,context,list?arguments(list)+*args:NULL,ranges);
        if(status!=ASTER_OK)return status;
        if(list)list_functions(list)[*functions]=(Function){*args,(uint8_t)op,count};++*functions;*args+=count;at=css_space(s,end,r.end);
    }
    return ASTER_OK;
}
static AsterStatus allocate_list(Aster *a,uint32_t count,uint32_t args,CssTransformList **out)
{
    *out=NULL;
    if((size_t)count>(SIZE_MAX-sizeof(CssTransformList))/sizeof(Function) ||
        (size_t)args>(SIZE_MAX-sizeof(CssTransformList)-(size_t)count*sizeof(Function))/sizeof(Argument))return ASTER_LIMIT;
    size_t bytes=sizeof(CssTransformList)+(size_t)count*sizeof(Function)+(size_t)args*sizeof(Argument);
    CssTransformList *list=aster_allocate(a,bytes);if(!list)return ASTER_NOMEM;memset(list,0,bytes);
    list->owner=a;list->references=1;list->count=count;list->arguments=args;*out=list;return ASTER_OK;
}
/* Individual translations use the same retained length-percentage
 * representation as translate()/translate3d(). The separate property composes
 * before the transform list and never replaces an authored rotate/scale. */
static AsterStatus translate_args(Aster *owner,const CssSyntax *s,CssRange r,const CssNumericContext *ctx,Argument *out,unsigned *count)
{
    *count=0;r=trim(s,r);
    unsigned max_args=ASTER_CSS3D_ENABLE?3u:2u;
    for(uint32_t i=r.begin;i<r.end;){
        uint32_t end=skip(s,i,r.end);
        if(end>r.end || *count==max_args)return ASTER_INVALID;
        bool allow_pct=(*count<2);
        AsterStatus st=argument(owner,s,(CssRange){i,end},CSS_LENGTH_VALUE,allow_pct,allow_pct,ctx,out?out+*count:NULL);
        if(st!=ASTER_OK)return st;
        ++*count;
        uint32_t next=css_space(s,end,r.end);
        if(next==end && end<r.end)return ASTER_INVALID;
        i=next;
    }
    return *count?ASTER_OK:ASTER_INVALID;
}
bool css_translate_valid(const CssSyntax *s,CssRange r)
{
    CssNumericContext env={.font_size=16,.root_font_size=16,.viewport_width=800,.viewport_height=480,.percent_basis=1};
    unsigned count;
    return translate_args(NULL,s,r,&env,NULL,&count)==ASTER_OK;
}
AsterStatus css_translate_compute(Aster *a,const CssSyntax *s,CssRange r,const CssNumericContext *ctx,CssTransformList **out)
{
    unsigned count;*out=NULL;
    AsterStatus status=translate_args(NULL,s,r,ctx,NULL,&count);
    if(status!=ASTER_OK)return status;
    CssTransformList *list=NULL;
    status=allocate_list(a,1,count,&list);
    if(status!=ASTER_OK)return status;
#if ASTER_CSS3D_ENABLE
    uint8_t op_kind=count==3?(uint8_t)TRANSLATE_3D:(uint8_t)TRANSLATE;
#else
    uint8_t op_kind=(uint8_t)TRANSLATE;
#endif
    list_functions(list)[0]=(Function){0,op_kind,(uint8_t)count};
    status=translate_args(a,s,r,ctx,arguments(list),&count);
    if(status!=ASTER_OK){css_transform_release(list);return status;}
    *out=list;return ASTER_OK;
}
AsterStatus css_translate_serialize(Aster *a,const CssTransformList *list,HtmlBuffer *out)
{
    CssTransformList *materialized=NULL;
    AsterStatus status=css_transform_snapshot(a,list,0,0,&materialized);
    if(status!=ASTER_OK)return status;
    if(!materialized)return html_buffer_append(a,out,"none",4)?ASTER_OK:ASTER_NOMEM;
    const Argument *args=arguments(materialized);
    uint8_t cnt=list_functions(materialized)[0].count;
    bool has_z=cnt>2 && !(args[2].kind==CSS_LENGTH_PX && args[2].data.number==0);
    bool has_y=has_z || (cnt>1 && !(args[1].kind==CSS_LENGTH_PX && args[1].data.number==0));
    status=css_length_serialize(a,args,out);
    if(status==ASTER_OK && has_y){
        if(!html_buffer_append(a,out," ",1))status=ASTER_NOMEM;
        else if(cnt>1)status=css_length_serialize(a,args+1,out);
        else if(!html_buffer_append(a,out,"0px",3))status=ASTER_NOMEM;
    }
    if(status==ASTER_OK && has_z){
        if(!html_buffer_append(a,out," ",1))status=ASTER_NOMEM;
        else status=css_length_serialize(a,args+2,out);
    }
    css_transform_release(materialized);return status;
}
static AsterStatus rotate_args(Aster *owner,const CssSyntax *s,CssRange r,const CssNumericContext *ctx,Operation *op_out,Argument *out,unsigned *arg_cnt)
{
    CssRange parts[4];unsigned count=0;
    if(arg_cnt)*arg_cnt=1;
    r=trim(s,r);
    for(uint32_t i=r.begin;i<r.end;){
        uint32_t end=skip(s,i,r.end);
        if(end>r.end || count==4)return ASTER_INVALID;
        parts[count++]=(CssRange){i,end};
        uint32_t next=css_space(s,end,r.end);
        if(next==end && end<r.end)return ASTER_INVALID;
        i=next;
    }
    if(count==1){
        AsterStatus st=argument(owner,s,parts[0],CSS_ANGLE_VALUE,false,false,ctx,out);
        if(st!=ASTER_OK)return st;
        if(op_out)*op_out=ROTATE;
        return ASTER_OK;
    }
    if(count==2){
        unsigned axis_i=0,angle_i=1;
        if(!(word(s,parts[0],"x") || word(s,parts[0],"y") || word(s,parts[0],"z"))){
            axis_i=1;angle_i=0;
            if(!(word(s,parts[1],"x") || word(s,parts[1],"y") || word(s,parts[1],"z")))return ASTER_INVALID;
        }
        AsterStatus st=argument(owner,s,parts[angle_i],CSS_ANGLE_VALUE,false,false,ctx,out);
        if(st!=ASTER_OK)return st;
        if(op_out){
            if(word(s,parts[axis_i],"x"))*op_out=ROTATE_X;
            else if(word(s,parts[axis_i],"y"))*op_out=ROTATE_Y;
            else *op_out=ROTATE;
        }
        return ASTER_OK;
    }
    if(count==4){
        unsigned num_base=0;
        Argument ang={0},vec[3]={0};
        if(argument(owner,s,parts[3],CSS_ANGLE_VALUE,false,false,ctx,&ang)!=ASTER_OK){
            num_base=1;
            AsterStatus st=argument(owner,s,parts[0],CSS_ANGLE_VALUE,false,false,ctx,&ang);
            if(st!=ASTER_OK)return st;
        }
        for(unsigned k=0;k<3;++k){
            AsterStatus st=argument(owner,s,parts[num_base+k],CSS_NUMBER_VALUE,false,false,ctx,&vec[k]);
            if(st!=ASTER_OK)return st;
        }
#if ASTER_CSS3D_ENABLE
        double vx=vec[0].data.number,vy=vec[1].data.number,vz=vec[2].data.number;
        if(vx>0 && vy==0 && vz==0){
            if(out)*out=ang;
            if(op_out)*op_out=ROTATE_X;
            return ASTER_OK;
        }
        if(vy>0 && vx==0 && vz==0){
            if(out)*out=ang;
            if(op_out)*op_out=ROTATE_Y;
            return ASTER_OK;
        }
        if(vz>0 && vx==0 && vy==0){
            if(out)*out=ang;
            if(op_out)*op_out=ROTATE;
            return ASTER_OK;
        }
        if(arg_cnt)*arg_cnt=4;
        if(op_out)*op_out=ROTATE_3D;
        if(out){out[0]=vec[0];out[1]=vec[1];out[2]=vec[2];out[3]=ang;}
        return ASTER_OK;
#else
        Operation op=ROTATE;
        double deg=ang.data.number;
        if(vec[0].data.number!=0 && vec[1].data.number==0 && vec[2].data.number==0){
            op=ROTATE_X;if(vec[0].data.number<0)deg=-deg;
        }else if(vec[1].data.number!=0 && vec[0].data.number==0 && vec[2].data.number==0){
            op=ROTATE_Y;if(vec[1].data.number<0)deg=-deg;
        }else if(vec[2].data.number<0){
            deg=-deg;
        }
        if(out){*out=ang;out->data.number=deg;}
        if(op_out)*op_out=op;
        return ASTER_OK;
#endif
    }
    return ASTER_INVALID;
}
bool css_rotate_valid(const CssSyntax *s,CssRange r)
{
    CssNumericContext env={.font_size=16,.root_font_size=16,.viewport_width=800,.viewport_height=480,.percent_basis=1};
    return rotate_args(NULL,s,r,&env,NULL,NULL,NULL)==ASTER_OK;
}
AsterStatus css_rotate_compute(Aster *a,const CssSyntax *s,CssRange r,const CssNumericContext *ctx,CssTransformList **out)
{
    *out=NULL;Operation op=ROTATE;Argument args[4]={{0}};unsigned cnt=1;
    AsterStatus status=rotate_args(NULL,s,r,ctx,&op,args,&cnt);
    if(status!=ASTER_OK)return status;
    CssTransformList *list=NULL;
    status=allocate_list(a,1,cnt,&list);
    if(status!=ASTER_OK)return status;
    list_functions(list)[0]=(Function){0,(uint8_t)op,(uint8_t)cnt};
    memcpy(arguments(list),args,cnt*sizeof(*args));
    *out=list;return ASTER_OK;
}
AsterStatus css_rotate_serialize(Aster *a,const CssTransformList *list,HtmlBuffer *out)
{
    CssTransformList *materialized=NULL;
    AsterStatus status=css_transform_snapshot(a,list,0,0,&materialized);
    if(status!=ASTER_OK)return status;
    if(!materialized)return html_buffer_append(a,out,"none",4)?ASTER_OK:ASTER_NOMEM;
    const Function *f=list_functions(materialized);
    const Argument *args=arguments(materialized);
#if ASTER_CSS3D_ENABLE
    if(f->kind==ROTATE_3D && f->count==4){
        double vx=args[0].data.number,vy=args[1].data.number,vz=args[2].data.number,ang=args[3].data.number;
        double len=sqrt(vx*vx+vy*vy+vz*vz);
        if(len>1e-12){vx/=len;vy/=len;vz/=len;}
        const double v3[3]={fabs(vx)<1e-12?0:vx,fabs(vy)<1e-12?0:vy,fabs(vz)<1e-12?0:vz};
        for(unsigned k=0;k<3 && status==ASTER_OK;++k){
            status=css_serialize_number(a,v3[k],out);
            if(status==ASTER_OK && !html_buffer_append(a,out," ",1))status=ASTER_NOMEM;
        }
        if(status==ASTER_OK)status=css_serialize_number(a,ang==0?0:ang,out);
        if(status==ASTER_OK && !html_buffer_append(a,out,"deg",3))status=ASTER_NOMEM;
        css_transform_release(materialized);return status;
    }
#endif
    if(f->kind==ROTATE_X && !html_buffer_append(a,out,"x ",2))status=ASTER_NOMEM;
    else if(f->kind==ROTATE_Y && !html_buffer_append(a,out,"y ",2))status=ASTER_NOMEM;
    if(status==ASTER_OK)status=css_serialize_number(a,args[0].data.number==0?0:args[0].data.number,out);
    if(status==ASTER_OK && !html_buffer_append(a,out,"deg",3))status=ASTER_NOMEM;
    css_transform_release(materialized);return status;
}
static AsterStatus scale_args(Aster *owner,const CssSyntax *s,CssRange r,const CssNumericContext *ctx,Argument *out,unsigned *count)
{
    *count=0;r=trim(s,r);
    unsigned store_cap=ASTER_CSS3D_ENABLE?3u:2u;
    for(uint32_t i=r.begin;i<r.end;){
        uint32_t end=skip(s,i,r.end);
        if(end>r.end || *count==3)return ASTER_INVALID;
        Argument tmp={0};
        AsterStatus st=argument(owner,s,(CssRange){i,end},CSS_NUMBER_OR_PERCENTAGE_VALUE,true,false,ctx,&tmp);
        if(st!=ASTER_OK)return st;
        if(out && *count<store_cap)out[*count]=tmp;
        ++*count;
        uint32_t next=css_space(s,end,r.end);
        if(next==end && end<r.end)return ASTER_INVALID;
        i=next;
    }
    return *count?ASTER_OK:ASTER_INVALID;
}
bool css_scale_valid(const CssSyntax *s,CssRange r)
{
    CssNumericContext env={.font_size=16,.root_font_size=16,.viewport_width=800,.viewport_height=480,.percent_basis=1};
    unsigned count;
    return scale_args(NULL,s,r,&env,NULL,&count)==ASTER_OK;
}
AsterStatus css_scale_compute(Aster *a,const CssSyntax *s,CssRange r,const CssNumericContext *ctx,CssTransformList **out)
{
    unsigned count=0;*out=NULL;
    AsterStatus status=scale_args(NULL,s,r,ctx,NULL,&count);
    if(status!=ASTER_OK)return status;
#if ASTER_CSS3D_ENABLE
    uint32_t stored=count;
    uint8_t op_kind=count==3?(uint8_t)SCALE_3D:(uint8_t)SCALE;
#else
    uint32_t stored=count>2?2:count;
    uint8_t op_kind=(uint8_t)SCALE;
#endif
    CssTransformList *list=NULL;
    status=allocate_list(a,1,stored,&list);
    if(status!=ASTER_OK)return status;
    list_functions(list)[0]=(Function){0,op_kind,(uint8_t)stored};
    status=scale_args(a,s,r,ctx,arguments(list),&count);
    if(status!=ASTER_OK){css_transform_release(list);return status;}
    *out=list;return ASTER_OK;
}
AsterStatus css_scale_serialize(Aster *a,const CssTransformList *list,HtmlBuffer *out)
{
    CssTransformList *materialized=NULL;
    AsterStatus status=css_transform_snapshot(a,list,0,0,&materialized);
    if(status!=ASTER_OK)return status;
    if(!materialized)return html_buffer_append(a,out,"none",4)?ASTER_OK:ASTER_NOMEM;
    const Argument *args=arguments(materialized);
    uint8_t cnt=list_functions(materialized)[0].count;
    double sx=args[0].data.number==0?0:args[0].data.number;
    double sy=cnt>1?(args[1].data.number==0?0:args[1].data.number):sx;
    double sz=cnt>2?(args[2].data.number==0?0:args[2].data.number):1.0;
    status=css_serialize_number(a,sx,out);
    if(status==ASTER_OK && (sz!=1.0 || (cnt>1 && sy!=sx))){
        if(!html_buffer_append(a,out," ",1))status=ASTER_NOMEM;
        else status=css_serialize_number(a,sy,out);
    }
    if(status==ASTER_OK && sz!=1.0){
        if(!html_buffer_append(a,out," ",1))status=ASTER_NOMEM;
        else status=css_serialize_number(a,sz,out);
    }
    css_transform_release(materialized);return status;
}
bool css_transform_valid(const CssSyntax *s,CssRange r,bool is_origin)
{
    CssNumericContext context={.font_size=16,.root_font_size=16,.ex=8,.ch=8,.cap=12,.ic=16,.line_height=19.2,.root_line_height=19.2,.viewport_width=800,.viewport_height=480,.percent_basis=1};
    uint32_t count,args;return parse(NULL,s,r,is_origin,&context,NULL,&count,&args)==ASTER_OK;
}
AsterStatus css_transform_compute(Aster *a,const CssSyntax *s,CssRange r,bool is_origin,const CssNumericContext *context,CssTransformList **out)
{
    *out=NULL;uint32_t count,args;AsterStatus status=parse(NULL,s,r,is_origin,context,NULL,&count,&args);if(status!=ASTER_OK)return status;
    CssTransformList *list;status=allocate_list(a,count,args,&list);if(status!=ASTER_OK)return status;
    status=parse(a,s,r,is_origin,context,list,&count,&args);if(status!=ASTER_OK){css_transform_release(list);return status;}
    *out=list;return ASTER_OK;
}
void css_transform_retain(CssTransformList *list){if(list)++list->references;}
void css_transform_release(CssTransformList *list)
{
    if(!list || --list->references)return;
    if(css_transform_is_live(list)){css_transform_release(live(list)->from);css_transform_release(live(list)->to);}
    else {Argument *values=arguments(list);for(uint32_t i=0;i<list->arguments;++i)css_length_release(&values[i]);}
    aster_free(list->owner,list);
}
static double value(const Argument *arg,double basis)
{
    /* Keep the common authored scalar/percentage path local to the matrix
     * loop; captured mixed lengths use the supplemental resolver. */
    if(arg->kind==CSS_LENGTH_PX)return finite_number(arg->data.number);
    if(arg->kind==CSS_LENGTH_PERCENT)return finite_number(arg->data.number*basis);
    if(arg->kind==CSS_LENGTH_EXPRESSION)return finite_number(css_numeric_evaluate(arg->data.expression,basis));
    return finite_number(css_length_resolve(arg,basis));
}
CssAffine css_affine_multiply(CssAffine a,CssAffine b)
{ return (CssAffine){a.a*b.a+a.c*b.b,a.b*b.a+a.d*b.b,a.a*b.c+a.c*b.d,a.b*b.c+a.d*b.d,a.a*b.e+a.c*b.f+a.e,a.b*b.e+a.d*b.f+a.f}; }
void css_affine_point(CssAffine m,double *x,double *y)
{ double a=m.a**x+m.c**y+m.e,b=m.b**x+m.d**y+m.f;*x=a;*y=b; }
bool css_affine_inverse(CssAffine m,CssAffine *out)
{
    double determinant=m.a*m.d-m.b*m.c;if(!isfinite(determinant)||determinant==0)return false;
    *out=(CssAffine){m.d/determinant,-m.b/determinant,-m.c/determinant,m.a/determinant,(m.c*m.f-m.d*m.e)/determinant,(m.b*m.e-m.a*m.f)/determinant};
    return isfinite(out->a)&&isfinite(out->b)&&isfinite(out->c)&&isfinite(out->d)&&isfinite(out->e)&&isfinite(out->f);
}
static bool op_is_3d_syntax(Operation op)
{
    if(op==ROTATE_X || op==ROTATE_Y || op==PERSPECTIVE_FN)return true;
#if ASTER_CSS3D_ENABLE
    if(op>=MATRIX_3D && op<=ROTATE_Z)return true;
#endif
    return false;
}
static bool list_has_3d_raw(const CssTransformList *list)
{
    if(!list)return false;
    for(uint32_t i=0;i<list->count;++i){
        Operation op=(Operation)list_functions(list)[i].kind;
        if(op_is_3d_syntax(op))return true;
    }
    return false;
}
bool css_transform_has_3d(const CssTransformList *list)
{
    if(!list)return false;
    if(css_transform_is_live(list))
        return list_has_3d_raw(live(list)->from) || list_has_3d_raw(live(list)->to);
    return list_has_3d_raw(list);
}
static Operation primitive(Operation kind)
{
    if(kind>=TRANSLATE && kind<=TRANSLATE_Y)return TRANSLATE;
    if(kind>=SCALE && kind<=SCALE_Y)return SCALE;
#if ASTER_CSS3D_ENABLE
    if(kind==ROTATE_Z)return ROTATE;
#endif
    return kind;
}
static void normalize_components(Operation op,unsigned count,double out[MAX_FN_ARGS])
{
    if(op==TRANSLATE_Y){out[1]=out[0];out[0]=0;}
    else if(op==SCALE_Y){out[1]=out[0];out[0]=1;}
    else if(op==SCALE_X){out[1]=1;if(MAX_FN_ARGS>2)out[2]=1;}
    else if(op==SCALE && count==1){out[1]=out[0];if(MAX_FN_ARGS>2)out[2]=1;}
#if ASTER_CSS3D_ENABLE
    else if(op==SCALE && count==2){out[2]=1;}
    else if(op==TRANSLATE_Z){out[2]=out[0];out[0]=out[1]=0;}
    else if(op==SCALE_Z){out[2]=out[0];out[0]=out[1]=1;}
#endif
}
static void components(const CssTransformList *list,uint32_t index,Operation kind,double width,double height,double out[MAX_FN_ARGS])
{
    memset(out,0,MAX_FN_ARGS*sizeof(*out));
    if(kind==SCALE){out[0]=out[1]=1;if(MAX_FN_ARGS>2)out[2]=1;}
    if(kind==MATRIX)out[0]=out[3]=1;
#if ASTER_CSS3D_ENABLE
    if(kind==SCALE_3D || kind==SCALE_Z)out[0]=out[1]=out[2]=1;
    if(kind==MATRIX_3D)out[0]=out[5]=out[10]=out[15]=1;
#endif
    if(!list || index>=list->count)return;
    const Function *f=&list_functions(list)[index];const Argument *args=arguments(list)+f->first;
    for(unsigned i=0;i<f->count;++i)out[i]=value(&args[i],i==1?height:(i==0?width:0));
    if(f->kind==TRANSLATE_Y)out[0]=value(args,height);
#if ASTER_CSS3D_ENABLE
    if(f->kind==TRANSLATE_Z)out[0]=value(args,0);
#endif
    normalize_components((Operation)f->kind,f->count,out);
}
static CssAffine operation_matrix(Operation kind,const double v[MAX_FN_ARGS])
{
    const double radians=3.14159265358979323846/180;CssAffine m=CSS_AFFINE_IDENTITY;
    switch(kind){
    case MATRIX:m=(CssAffine){v[0],v[1],v[2],v[3],v[4],v[5]};break;
    case TRANSLATE:m.e=v[0];m.f=v[1];break;
    case SCALE:m.a=v[0];m.d=v[1];break;
    case ROTATE:{double angle=remainder(v[0],360)*radians;m.a=m.d=cos(angle);m.b=sin(angle);m.c=-m.b;break;}
    case SKEW:m.c=tan(remainder(v[0],180)*radians);m.b=tan(remainder(v[1],180)*radians);break;
    case SKEW_X:m.c=tan(remainder(v[0],180)*radians);break;
    case SKEW_Y:m.b=tan(remainder(v[0],180)*radians);break;
    case ROTATE_X:m.d=cos(remainder(v[0],360)*radians);break;
    case ROTATE_Y:m.a=cos(remainder(v[0],360)*radians);break;
    case PERSPECTIVE_FN:break;
#if ASTER_CSS3D_ENABLE
    case MATRIX_3D:m=(CssAffine){v[0],v[1],v[4],v[5],v[12],v[13]};break;
    case TRANSLATE_3D:case TRANSLATE_Z:m.e=v[0];m.f=v[1];break;
    case SCALE_3D:case SCALE_Z:m.a=v[0];m.d=v[1];break;
    case ROTATE_Z:{double angle=remainder(v[0],360)*radians;m.a=m.d=cos(angle);m.b=sin(angle);m.c=-m.b;break;}
    case ROTATE_3D:{
        double len=sqrt(v[0]*v[0]+v[1]*v[1]+v[2]*v[2]);
        if(len>1e-12){
            double x=v[0]/len,y=v[1]/len,z=v[2]/len,half=remainder(v[3],360)*radians*0.5;
            double s=sin(half),sc=s*cos(half),sq=s*s;
            m.a=1.0-2.0*(y*y+z*z)*sq; m.b=2.0*(x*y*sq+z*sc);
            m.c=2.0*(x*y*sq-z*sc);    m.d=1.0-2.0*(x*x+z*z)*sq;
        }
        break;
    }
#endif
    default:break;
    }
    return m;
}

/* Column-major 4x4 matrix primitives (m[col * 4 + row]). */
static CssMatrix4 mat4_mul_internal(CssMatrix4 a,CssMatrix4 b)
{
    CssMatrix4 r={{0}};
    for(int col=0;col<4;++col)
        for(int row=0;row<4;++row)
            r.m[col*4+row]=a.m[0*4+row]*b.m[col*4+0]+a.m[1*4+row]*b.m[col*4+1]+
                           a.m[2*4+row]*b.m[col*4+2]+a.m[3*4+row]*b.m[col*4+3];
    return r;
}
static CssMatrix4 mat4_from_op(Operation kind,const double v[MAX_FN_ARGS])
{
    const double rad=3.14159265358979323846/180.0;
    CssMatrix4 op=CSS_MATRIX4_IDENTITY;
    switch(kind){
    case MATRIX:
        op.m[0]=v[0];op.m[1]=v[1];op.m[4]=v[2];op.m[5]=v[3];op.m[12]=v[4];op.m[13]=v[5];
        break;
    case TRANSLATE:op.m[12]=v[0];op.m[13]=v[1];break;
    case SCALE:op.m[0]=v[0];op.m[5]=v[1];break;
    case ROTATE:{double a=remainder(v[0],360)*rad,c=cos(a),s=sin(a);op.m[0]=c;op.m[1]=s;op.m[4]=-s;op.m[5]=c;break;}
    case SKEW:op.m[4]=tan(remainder(v[0],180)*rad);op.m[1]=tan(remainder(v[1],180)*rad);break;
    case SKEW_X:op.m[4]=tan(remainder(v[0],180)*rad);break;
    case SKEW_Y:op.m[1]=tan(remainder(v[0],180)*rad);break;
    case ROTATE_X:{double a=remainder(v[0],360)*rad,c=cos(a),s=sin(a);op.m[5]=c;op.m[6]=s;op.m[9]=-s;op.m[10]=c;break;}
    case ROTATE_Y:{double a=remainder(v[0],360)*rad,c=cos(a),s=sin(a);op.m[0]=c;op.m[2]=-s;op.m[8]=s;op.m[10]=c;break;}
    case PERSPECTIVE_FN:if(v[0]>1e-3)op.m[11]=-1.0/v[0];break;
#if ASTER_CSS3D_ENABLE
    case MATRIX_3D:memcpy(op.m,v,16*sizeof(double));break;
    case TRANSLATE_3D:case TRANSLATE_Z:op.m[12]=v[0];op.m[13]=v[1];op.m[14]=v[2];break;
    case SCALE_3D:case SCALE_Z:op.m[0]=v[0];op.m[5]=v[1];op.m[10]=v[2];break;
    case ROTATE_Z:{double a=remainder(v[0],360)*rad,c=cos(a),s=sin(a);op.m[0]=c;op.m[1]=s;op.m[4]=-s;op.m[5]=c;break;}
    case ROTATE_3D:{
        double len=sqrt(v[0]*v[0]+v[1]*v[1]+v[2]*v[2]);
        if(len>1e-12){
            double x=v[0]/len,y=v[1]/len,z=v[2]/len,half=remainder(v[3],360)*rad*0.5;
            double s=sin(half),sc=s*cos(half),sq=s*s;
            op.m[0]=1.0-2.0*(y*y+z*z)*sq; op.m[1]=2.0*(x*y*sq+z*sc); op.m[2]=2.0*(x*z*sq-y*sc);
            op.m[4]=2.0*(x*y*sq-z*sc);    op.m[5]=1.0-2.0*(x*x+z*z)*sq; op.m[6]=2.0*(y*z*sq+x*sc);
            op.m[8]=2.0*(x*z*sq+y*sc);    op.m[9]=2.0*(y*z*sq-x*sc); op.m[10]=1.0-2.0*(x*x+y*y)*sq;
        }
        break;
    }
#endif
    default:break;
    }
    return op;
}

#if ASTER_CSS3D_ENABLE
CssMatrix4 css_matrix4_multiply(CssMatrix4 a,CssMatrix4 b)
{ return mat4_mul_internal(a,b); }
bool css_matrix4_is_2d(const CssMatrix4 *m)
{
    return fabs(m->m[2])<1e-12 && fabs(m->m[3])<1e-12 &&
           fabs(m->m[6])<1e-12 && fabs(m->m[7])<1e-12 &&
           fabs(m->m[8])<1e-12 && fabs(m->m[9])<1e-12 &&
           fabs(m->m[10]-1.0)<1e-12 && fabs(m->m[11])<1e-12 &&
           fabs(m->m[14])<1e-12 && fabs(m->m[15]-1.0)<1e-12;
}
bool css_matrix4_inverse(CssMatrix4 in,CssMatrix4 *out)
{
    const double *m=in.m;
    double s0=m[0]*m[5]-m[4]*m[1], s1=m[0]*m[6]-m[4]*m[2], s2=m[0]*m[7]-m[4]*m[3];
    double s3=m[1]*m[6]-m[5]*m[2], s4=m[1]*m[7]-m[5]*m[3], s5=m[2]*m[7]-m[6]*m[3];
    double c5=m[10]*m[15]-m[14]*m[11], c4=m[9]*m[15]-m[13]*m[11], c3=m[9]*m[14]-m[13]*m[10];
    double c2=m[8]*m[15]-m[12]*m[11],  c1=m[8]*m[14]-m[12]*m[10],  c0=m[8]*m[13]-m[12]*m[9];
    double det=s0*c5-s1*c4+s2*c3+s3*c2-s4*c1+s5*c0;
    if(!isfinite(det) || det==0.0)return false;
    double inv=1.0/det;
    CssMatrix4 r;
    r.m[0] =( m[5]*c5-m[6]*c4+m[7]*c3)*inv;
    r.m[1] =(-m[1]*c5+m[2]*c4-m[3]*c3)*inv;
    r.m[2] =( m[13]*s5-m[14]*s4+m[15]*s3)*inv;
    r.m[3] =(-m[9]*s5+m[10]*s4-m[11]*s3)*inv;
    r.m[4] =(-m[4]*c5+m[6]*c2-m[7]*c1)*inv;
    r.m[5] =( m[0]*c5-m[2]*c2+m[3]*c1)*inv;
    r.m[6] =(-m[12]*s5+m[14]*s2-m[15]*s1)*inv;
    r.m[7] =( m[8]*s5-m[10]*s2+m[11]*s1)*inv;
    r.m[8] =( m[4]*c4-m[5]*c2+m[7]*c0)*inv;
    r.m[9] =(-m[0]*c4+m[1]*c2-m[3]*c0)*inv;
    r.m[10]=( m[12]*s4-m[13]*s2+m[15]*s0)*inv;
    r.m[11]=(-m[8]*s4+m[9]*s2-m[11]*s0)*inv;
    r.m[12]=(-m[4]*c3+m[5]*c1-m[6]*c0)*inv;
    r.m[13]=( m[0]*c3-m[1]*c1+m[2]*c0)*inv;
    r.m[14]=(-m[12]*s3+m[13]*s1-m[14]*s0)*inv;
    r.m[15]=( m[8]*s3-m[9]*s1+m[10]*s0)*inv;
    for(int i=0;i<16;++i)if(!isfinite(r.m[i]))return false;
    if(out)*out=r;
    return true;
}
AsterStatus css_transform_parse_matrix4(Aster *a,AsterStringView text,CssMatrix4 *out,bool *is_2d)
{
    if(is_2d)*is_2d=true;
    if(!text.length){*out=CSS_MATRIX4_IDENTITY;return ASTER_OK;}
    CssSyntax s;
    AsterStatus status=css_tokenize(a,text.data,text.length,false,&s);
    if(status!=ASTER_OK)return status;
    CssRange all=trim(&s,(CssRange){0,(uint32_t)s.count-1});
    CssMatrix4 result=CSS_MATRIX4_IDENTITY;
    bool two_d=true;
    if(all.begin<all.end && !word(&s,all,"none")){
        for(uint32_t at=all.begin;at<all.end && status==ASTER_OK;){
            uint32_t end=skip(&s,at,all.end);
            Operation op;uint8_t count;Argument args[MAX_FN_ARGS];CssRange ranges[MAX_FN_ARGS];
            if(end>all.end){status=ASTER_INVALID;break;}
            status=function(a,&s,(CssRange){at,end},&op,&count,NULL,args,ranges);
            if(status!=ASTER_OK)break;
            if(op_is_3d_syntax(op))two_d=false;
            double values[MAX_FN_ARGS]={0};
            for(unsigned i=0;i<count;++i)values[i]=args[i].data.number;
            normalize_components(op,count,values);
            Operation eff=(op==TRANSLATE_X||op==TRANSLATE_Y)?TRANSLATE:(op==SCALE_X||op==SCALE_Y)?SCALE:op;
            result=mat4_mul_internal(result,mat4_from_op(eff,values));
            at=css_space(&s,end,all.end);
        }
    }else if(all.begin==all.end && text.length){
        /* Whitespace-only strings are invalid standalone transforms per W3C Geometry Interfaces L1. */
        status=ASTER_INVALID;
    }
    css_syntax_destroy(&s);
    if(status==ASTER_OK){*out=result;if(is_2d)*is_2d=two_d;}
    return status;
}
#endif

/* DOMMatrix 2D parser without a reference box. */
AsterStatus css_transform_parse_matrix(Aster *a,AsterStringView text,CssAffine *out)
{
    if(!text.length || (text.length==4 && !memcmp(text.data,"none",4))){
        *out=CSS_AFFINE_IDENTITY;return ASTER_OK;
    }
    CssSyntax s;
    AsterStatus status=css_tokenize(a,text.data,text.length,false,&s);
    if(status!=ASTER_OK)return status;
    CssRange all=trim(&s,(CssRange){0,(uint32_t)s.count-1});
    CssAffine result=CSS_AFFINE_IDENTITY;
    if(all.begin==all.end)status=ASTER_INVALID;
    if(status==ASTER_OK && !word(&s,all,"none")){
        for(uint32_t at=all.begin;at<all.end && status==ASTER_OK;){
            uint32_t end=skip(&s,at,all.end);
            Operation op;uint8_t count;Argument args[MAX_FN_ARGS];CssRange ranges[MAX_FN_ARGS];
            if(end>all.end){status=ASTER_INVALID;break;}
            status=function(a,&s,(CssRange){at,end},&op,&count,NULL,args,ranges);
            if(status!=ASTER_OK)break;
            double values[MAX_FN_ARGS]={0};
            for(unsigned i=0;i<count;++i)values[i]=args[i].data.number;
            normalize_components(op,count,values);
            result=css_affine_multiply(result,operation_matrix(primitive(op),values));
            at=css_space(&s,end,all.end);
        }
    }
    css_syntax_destroy(&s);
    if(status==ASTER_OK)*out=result;
    return status;
}
static CssAffine matrix_tail(const CssTransformList *list,uint32_t start,double width,double height)
{
    CssAffine result=CSS_AFFINE_IDENTITY;if(!list)return result;
    for(uint32_t i=start;i<list->count;++i){
        Operation kind=primitive((Operation)list_functions(list)[i].kind);
        double v[MAX_FN_ARGS];components(list,i,kind,width,height,v);
        result=css_affine_multiply(result,operation_matrix(kind,v));
    }
    return result;
}

#if ASTER_CSS3D_ENABLE
static Operation primitive3d(Operation kind)
{
    if(kind==TRANSLATE || kind==TRANSLATE_X || kind==TRANSLATE_Y || kind==TRANSLATE_3D || kind==TRANSLATE_Z)return TRANSLATE_3D;
    if(kind==SCALE || kind==SCALE_X || kind==SCALE_Y || kind==SCALE_3D || kind==SCALE_Z)return SCALE_3D;
    if(kind==ROTATE || kind==ROTATE_Z)return ROTATE;
    return kind;
}
static CssMatrix4 matrix4_tail(const CssTransformList *list,uint32_t start,double width,double height)
{
    CssMatrix4 result=CSS_MATRIX4_IDENTITY;if(!list)return result;
    for(uint32_t i=start;i<list->count;++i){
        Operation raw=(Operation)list_functions(list)[i].kind;
        Operation kind=primitive3d(raw);
        double v[MAX_FN_ARGS];components(list,i,kind,width,height,v);
        result=mat4_mul_internal(result,mat4_from_op(kind,v));
    }
    return result;
}
typedef struct {
    double translate[3],scale[3],skew[3],perspective[4],quat[4];
} Decomposed3D;
static bool decompose4(CssMatrix4 m,Decomposed3D *out)
{
    if(!isfinite(m.m[15]) || fabs(m.m[15])<1e-12)return false;
    if(m.m[15]!=1.0){double inv_w=1.0/m.m[15];for(int i=0;i<16;++i)m.m[i]*=inv_w;}
    CssMatrix4 p=m;
    p.m[3]=p.m[7]=p.m[11]=0.0;p.m[15]=1.0;
    CssMatrix4 p_inv;
    if(!css_matrix4_inverse(p,&p_inv))return false;
    if(m.m[3]!=0.0 || m.m[7]!=0.0 || m.m[11]!=0.0){
        double rhs[4]={m.m[3],m.m[7],m.m[11],m.m[15]};
        /* perspective = (p_inv)^T * rhs; column c of p_inv dotted with rhs */
        for(int c=0;c<4;++c)
            out->perspective[c]=p_inv.m[c*4+0]*rhs[0]+p_inv.m[c*4+1]*rhs[1]+p_inv.m[c*4+2]*rhs[2]+p_inv.m[c*4+3]*rhs[3];
    }else{
        out->perspective[0]=out->perspective[1]=out->perspective[2]=0.0;out->perspective[3]=1.0;
    }
    out->translate[0]=p.m[12];out->translate[1]=p.m[13];out->translate[2]=p.m[14];
    double col[3][3]={
        {p.m[0],p.m[1],p.m[2]},
        {p.m[4],p.m[5],p.m[6]},
        {p.m[8],p.m[9],p.m[10]}
    };
    out->scale[0]=sqrt(col[0][0]*col[0][0]+col[0][1]*col[0][1]+col[0][2]*col[0][2]);
    if(out->scale[0]<1e-12)return false;
    for(int k=0;k<3;++k)col[0][k]/=out->scale[0];
    out->skew[0]=col[0][0]*col[1][0]+col[0][1]*col[1][1]+col[0][2]*col[1][2];
    for(int k=0;k<3;++k)col[1][k]-=out->skew[0]*col[0][k];
    out->scale[1]=sqrt(col[1][0]*col[1][0]+col[1][1]*col[1][1]+col[1][2]*col[1][2]);
    if(out->scale[1]<1e-12)return false;
    for(int k=0;k<3;++k)col[1][k]/=out->scale[1];
    out->skew[0]/=out->scale[1];
    out->skew[1]=col[0][0]*col[2][0]+col[0][1]*col[2][1]+col[0][2]*col[2][2];
    for(int k=0;k<3;++k)col[2][k]-=out->skew[1]*col[0][k];
    out->skew[2]=col[1][0]*col[2][0]+col[1][1]*col[2][1]+col[1][2]*col[2][2];
    for(int k=0;k<3;++k)col[2][k]-=out->skew[2]*col[1][k];
    out->scale[2]=sqrt(col[2][0]*col[2][0]+col[2][1]*col[2][1]+col[2][2]*col[2][2]);
    if(out->scale[2]<1e-12)return false;
    for(int k=0;k<3;++k)col[2][k]/=out->scale[2];
    out->skew[1]/=out->scale[2];
    out->skew[2]/=out->scale[2];
    double cx=col[1][1]*col[2][2]-col[1][2]*col[2][1];
    double cy=col[1][2]*col[2][0]-col[1][0]*col[2][2];
    double cz=col[1][0]*col[2][1]-col[1][1]*col[2][0];
    if(col[0][0]*cx+col[0][1]*cy+col[0][2]*cz<0.0){
        for(int i=0;i<3;++i){out->scale[i]=-out->scale[i];for(int k=0;k<3;++k)col[i][k]=-col[i][k];}
    }
    double trace=col[0][0]+col[1][1]+col[2][2];
    if(trace>0.0){
        double s=0.5/sqrt(trace+1.0);
        out->quat[3]=0.25/s;
        out->quat[0]=(col[1][2]-col[2][1])*s;
        out->quat[1]=(col[2][0]-col[0][2])*s;
        out->quat[2]=(col[0][1]-col[1][0])*s;
    }else if(col[0][0]>col[1][1] && col[0][0]>col[2][2]){
        double s=2.0*sqrt(fmax(0.0,1.0+col[0][0]-col[1][1]-col[2][2]));
        out->quat[0]=0.25*s;
        out->quat[1]=(col[0][1]+col[1][0])/s;
        out->quat[2]=(col[0][2]+col[2][0])/s;
        out->quat[3]=(col[1][2]-col[2][1])/s;
    }else if(col[1][1]>col[2][2]){
        double s=2.0*sqrt(fmax(0.0,1.0+col[1][1]-col[0][0]-col[2][2]));
        out->quat[0]=(col[0][1]+col[1][0])/s;
        out->quat[1]=0.25*s;
        out->quat[2]=(col[1][2]+col[2][1])/s;
        out->quat[3]=(col[2][0]-col[0][2])/s;
    }else{
        double s=2.0*sqrt(fmax(0.0,1.0+col[2][2]-col[0][0]-col[1][1]));
        out->quat[0]=(col[0][2]+col[2][0])/s;
        out->quat[1]=(col[1][2]+col[2][1])/s;
        out->quat[2]=0.25*s;
        out->quat[3]=(col[0][1]-col[1][0])/s;
    }
    return true;
}
static CssMatrix4 recompose4(const Decomposed3D *d)
{
    CssMatrix4 m=CSS_MATRIX4_IDENTITY;
    m.m[3]=d->perspective[0];m.m[7]=d->perspective[1];m.m[11]=d->perspective[2];m.m[15]=d->perspective[3];
    CssMatrix4 a=CSS_MATRIX4_IDENTITY;
    a.m[12]=d->translate[0];a.m[13]=d->translate[1];a.m[14]=d->translate[2];
    double x=d->quat[0],y=d->quat[1],z=d->quat[2],w=d->quat[3];
    double col[3][3]={
        {1.0-2.0*(y*y+z*z), 2.0*(x*y+z*w),     2.0*(x*z-y*w)},
        {2.0*(x*y-z*w),     1.0-2.0*(x*x+z*z), 2.0*(y*z+x*w)},
        {2.0*(x*z+y*w),     2.0*(y*z-x*w),     1.0-2.0*(x*x+y*y)}
    };
    if(d->skew[2]!=0.0)for(int k=0;k<3;++k)col[2][k]+=d->skew[2]*col[1][k];
    if(d->skew[1]!=0.0)for(int k=0;k<3;++k)col[2][k]+=d->skew[1]*col[0][k];
    if(d->skew[0]!=0.0)for(int k=0;k<3;++k)col[1][k]+=d->skew[0]*col[0][k];
    for(int c=0;c<3;++c)for(int r=0;r<3;++r)a.m[c*4+r]=col[c][r]*d->scale[c];
    return mat4_mul_internal(m,a);
}
static bool blend_matrix4(CssMatrix4 a,CssMatrix4 b,double progress,CssMatrix4 *out)
{
    if(progress==0.0){*out=a;return true;}
    if(progress==1.0){*out=b;return true;}
    Decomposed3D da,db,dr;
    if(!decompose4(a,&da) || !decompose4(b,&db))return false;
    for(int i=0;i<3;++i){
        dr.translate[i]=da.translate[i]+(db.translate[i]-da.translate[i])*progress;
        dr.scale[i]=da.scale[i]+(db.scale[i]-da.scale[i])*progress;
        dr.skew[i]=da.skew[i]+(db.skew[i]-da.skew[i])*progress;
    }
    for(int i=0;i<4;++i)dr.perspective[i]=da.perspective[i]+(db.perspective[i]-da.perspective[i])*progress;
    double qa[4]={da.quat[0],da.quat[1],da.quat[2],da.quat[3]};
    double qb[4]={db.quat[0],db.quat[1],db.quat[2],db.quat[3]};
    double dot=qa[0]*qb[0]+qa[1]*qb[1]+qa[2]*qb[2]+qa[3]*qb[3];
    if(dot<0.0){dot=-dot;for(int i=0;i<4;++i)qb[i]=-qb[i];}
    dot=fmin(1.0,dot);
    if(1.0-dot<1e-6){
        double len=0.0;
        for(int i=0;i<4;++i){dr.quat[i]=qa[i]+(qb[i]-qa[i])*progress;len+=dr.quat[i]*dr.quat[i];}
        len=sqrt(len);
        if(len>1e-12)for(int i=0;i<4;++i)dr.quat[i]/=len;
    }else{
        double theta=acos(dot),sin_t=sqrt(1.0-dot*dot);
        double w1=sin((1.0-progress)*theta)/sin_t,w2=sin(progress*theta)/sin_t;
        for(int i=0;i<4;++i)dr.quat[i]=qa[i]*w1+qb[i]*w2;
    }
    *out=recompose4(&dr);
    return true;
}
static bool same_rot3d_axis(const double va[MAX_FN_ARGS],const double vb[MAX_FN_ARGS],double *sign_b)
{
    double la=sqrt(va[0]*va[0]+va[1]*va[1]+va[2]*va[2]);
    double lb=sqrt(vb[0]*vb[0]+vb[1]*vb[1]+vb[2]*vb[2]);
    if(la<1e-12 || lb<1e-12)return false;
    double dot=(va[0]*vb[0]+va[1]*vb[1]+va[2]*vb[2])/(la*lb);
    if(fabs(dot-1.0)<1e-6){*sign_b=1.0;return true;}
    return false;
}
CssMatrix4 css_transform_sample4(const CssTransformList *from,const CssTransformList *to,double progress,double width,double height)
{
    uint32_t first=from?from->count:0,second=to?to->count:0,count=first>second?first:second;
    CssMatrix4 result=CSS_MATRIX4_IDENTITY;
    for(uint32_t i=0;i<count;++i){
        Operation a=primitive3d((Operation)(i<first?list_functions(from)[i].kind:list_functions(to)[i].kind));
        Operation b=primitive3d((Operation)(i<second?list_functions(to)[i].kind:list_functions(from)[i].kind));
        CssMatrix4 step;
        if(a!=b){
            if(!blend_matrix4(matrix4_tail(from,i,width,height),matrix4_tail(to,i,width,height),progress,&step))goto discrete;
            return mat4_mul_internal(result,step);
        }
        double va[MAX_FN_ARGS],vb[MAX_FN_ARGS];
        components(from,i,a,width,height,va);components(to,i,b,width,height,vb);
        if(a==MATRIX || a==MATRIX_3D){
            if(!blend_matrix4(mat4_from_op(a,va),mat4_from_op(b,vb),progress,&step))goto discrete;
        }else if(a==ROTATE_3D){
            double sgn=1.0;
            if((i<first && i<second) && !same_rot3d_axis(va,vb,&sgn)){
                if(!blend_matrix4(mat4_from_op(a,va),mat4_from_op(b,vb),progress,&step))goto discrete;
            }else{
                if(i>=first){va[0]=vb[0];va[1]=vb[1];va[2]=vb[2];va[3]=0.0;}
                if(i>=second){vb[3]=0.0;}
                va[3]=va[3]+(vb[3]*sgn-va[3])*progress;
                step=mat4_from_op(ROTATE_3D,va);
            }
        }else if(a==PERSPECTIVE_FN){
            double ia=(i<first && va[0]>1e-3)?1.0/va[0]:0.0;
            double ib=(i<second && vb[0]>1e-3)?1.0/vb[0]:0.0;
            double ic=ia+(ib-ia)*progress;
            step=CSS_MATRIX4_IDENTITY;
            if(ic>1e-9)step.m[11]=-ic;
        }else{
            for(unsigned k=0;k<MAX_FN_ARGS;++k)va[k]=va[k]+(vb[k]-va[k])*progress;
            step=mat4_from_op(a,va);
        }
        result=mat4_mul_internal(result,step);
    }
    return result;
discrete:
    return css_transform_matrix4(progress<0.5?from:to,width,height);
}
CssMatrix4 css_transform_matrix4(const CssTransformList *list,double width,double height)
{
    if(!list)return CSS_MATRIX4_IDENTITY;
    if(css_transform_is_live(list))
        return css_transform_sample4(live(list)->from,live(list)->to,live(list)->progress,width,height);
    return matrix4_tail(list,0,width,height);
}
#endif

CssAffine css_transform_matrix(const CssTransformList *list,double width,double height)
{
#if ASTER_CSS3D_ENABLE
    if(css_transform_has_3d(list)){
        CssMatrix4 m4=css_transform_matrix4(list,width,height);
        return (CssAffine){m4.m[0],m4.m[1],m4.m[4],m4.m[5],m4.m[12],m4.m[13]};
    }
#endif
    return css_transform_is_live(list) ? css_transform_sample(live(list)->from,live(list)->to,live(list)->progress,width,height) : matrix_tail(list,0,width,height);
}
bool css_transform_homography(const CssTransformList *list,double width,double height,
                              double origin_x,double origin_y,double parent_perspective,
                              double out_h[9])
{
    if(!list || !out_h || (!css_transform_has_3d(list) && parent_perspective<=1e-3))return false;
    CssMatrix4 m=CSS_MATRIX4_IDENTITY,t_pos=CSS_MATRIX4_IDENTITY,t_neg=CSS_MATRIX4_IDENTITY;
    t_pos.m[12]=origin_x;t_pos.m[13]=origin_y;
    t_neg.m[12]=-origin_x;t_neg.m[13]=-origin_y;
    m=mat4_mul_internal(m,t_pos);
    if(parent_perspective>1e-3){
        CssMatrix4 pm=CSS_MATRIX4_IDENTITY;pm.m[11]=-1.0/parent_perspective;
        m=mat4_mul_internal(m,pm);
    }
#if ASTER_CSS3D_ENABLE
    m=mat4_mul_internal(m,css_transform_matrix4(list,width,height));
#else
    if(css_transform_is_live(list)){
        const LiveTransform *lv=live(list);
        uint32_t nf=lv->from?lv->from->count:0,nt=lv->to?lv->to->count:0,cnt=nf>nt?nf:nt;
        for(uint32_t i=0;i<cnt;++i){
            Operation a=primitive((Operation)(i<nf?list_functions(lv->from)[i].kind:list_functions(lv->to)[i].kind));
            Operation b=primitive((Operation)(i<nt?list_functions(lv->to)[i].kind:list_functions(lv->from)[i].kind));
            if(a!=b)break;
            double va[MAX_FN_ARGS],vb[MAX_FN_ARGS];
            components(lv->from,i,a,width,height,va);
            components(lv->to,i,b,width,height,vb);
            if(a==PERSPECTIVE_FN){
                double ia=va[0]>1e-3?1.0/va[0]:0.0,ib=vb[0]>1e-3?1.0/vb[0]:0.0;
                double ic=ia+(ib-ia)*lv->progress;
                va[0]=ic>1e-6?1.0/ic:0.0;
            }else{
                for(unsigned k=0;k<MAX_FN_ARGS;++k)va[k]=va[k]+(vb[k]-va[k])*lv->progress;
            }
            m=mat4_mul_internal(m,mat4_from_op(a,va));
        }
    }else{
        for(uint32_t i=0;i<list->count;++i){
            Operation kind=primitive((Operation)list_functions(list)[i].kind);
            double v[MAX_FN_ARGS];components(list,i,kind,width,height,v);
            m=mat4_mul_internal(m,mat4_from_op(kind,v));
        }
    }
#endif
    m=mat4_mul_internal(m,t_neg);
    /* Planar z=0 homography: columns 0, 1, 3 of rows 0, 1, 3. */
    out_h[0]=m.m[0]; out_h[1]=m.m[4]; out_h[2]=m.m[12];
    out_h[3]=m.m[1]; out_h[4]=m.m[5]; out_h[5]=m.m[13];
    out_h[6]=m.m[3]; out_h[7]=m.m[7]; out_h[8]=m.m[15];
    double wc=out_h[6]*origin_x+out_h[7]*origin_y+out_h[8];
    if(wc<=1e-6)return false;
    if(fabs(wc-1.0)>1e-12){
        double inv=1.0/wc;
        for(int i=0;i<9;++i)out_h[i]*=inv;
    }
    return true;
}
typedef struct { CssAffine remainder;double sx,sy,angle; } Decomposed;
static bool decompose(CssAffine m,Decomposed *out)
{
    double det=m.a*m.d-m.b*m.c;
    if(!isfinite(det) || det==0)return false;
    double sx=hypot(m.a,m.b),sy=hypot(m.c,m.d);
    if(det<0){if(m.a<m.d)sx=-sx;else sy=-sy;}
    CssAffine normalized={m.a/sx,m.b/sx,m.c/sy,m.d/sy,0,0};
    double angle=atan2(normalized.b,normalized.a);
    CssAffine rotation={cos(angle),-sin(angle),sin(angle),cos(angle),0,0};
    CssAffine remainder=css_affine_multiply(normalized,rotation);
    remainder.e=m.e;remainder.f=m.f;
    *out=(Decomposed){remainder,sx,sy,angle*180/3.14159265358979323846};return true;
}
static double mix(double a,double b,double t){return a+(b-a)*t;}
static bool blend_matrix(CssAffine a,CssAffine b,double progress,CssAffine *out)
{
    if(progress==0){*out=a;return true;}if(progress==1){*out=b;return true;}
    Decomposed x,y;if(!decompose(a,&x) || !decompose(b,&y))return false;
    if((x.sx<0 && y.sy<0) || (x.sy<0 && y.sx<0)){
        x.sx=-x.sx;x.sy=-x.sy;x.angle+=x.angle<0?180:-180;
    }
    if(x.angle==0)x.angle=360;if(y.angle==0)y.angle=360;
    if(fabs(x.angle-y.angle)>180){if(x.angle>y.angle)x.angle-=360;else y.angle-=360;}
    CssAffine r={mix(x.remainder.a,y.remainder.a,progress),mix(x.remainder.b,y.remainder.b,progress),
        mix(x.remainder.c,y.remainder.c,progress),mix(x.remainder.d,y.remainder.d,progress),
        mix(a.e,b.e,progress),mix(a.f,b.f,progress)};
    double angle[MAX_FN_ARGS]={mix(x.angle,y.angle,progress)};
    r=css_affine_multiply(r,operation_matrix(ROTATE,angle));
    double sx=mix(x.sx,y.sx,progress),sy=mix(x.sy,y.sy,progress);
    r.a*=sx;r.b*=sx;r.c*=sy;r.d*=sy;*out=r;return true;
}
bool css_transform_transitionable(const CssTransformList *from,const CssTransformList *to,double width,double height)
{
    if(css_transform_is_live(from) || css_transform_is_live(to))return false;
    uint32_t n=from?from->count:0,m=to?to->count:0,count=n>m?n:m;
#if ASTER_CSS3D_ENABLE
    if(list_has_3d_raw(from) || list_has_3d_raw(to)){
        for(uint32_t i=0;i<count;++i){
            Operation a=primitive3d((Operation)(i<n?list_functions(from)[i].kind:list_functions(to)[i].kind));
            Operation b=primitive3d((Operation)(i<m?list_functions(to)[i].kind:list_functions(from)[i].kind));
            if(a==ORIGIN || b==ORIGIN)return false;
            CssMatrix4 ignored;
            if(a!=b)return blend_matrix4(matrix4_tail(from,i,width,height),matrix4_tail(to,i,width,height),0.5,&ignored);
            if(a==MATRIX || a==MATRIX_3D){
                double x[MAX_FN_ARGS],y[MAX_FN_ARGS];
                components(from,i,a,width,height,x);components(to,i,b,width,height,y);
                if(!blend_matrix4(mat4_from_op(a,x),mat4_from_op(b,y),0.5,&ignored))return false;
            }
        }
        return true;
    }
#endif
    for(uint32_t i=0;i<count;++i){
        Operation a=primitive((Operation)(i<n?list_functions(from)[i].kind:list_functions(to)[i].kind));
        Operation b=primitive((Operation)(i<m?list_functions(to)[i].kind:list_functions(from)[i].kind));
        CssAffine ignored;
        if(a!=b)return blend_matrix(matrix_tail(from,i,width,height),matrix_tail(to,i,width,height),.5,&ignored);
        if(a==MATRIX){double x[MAX_FN_ARGS],y[MAX_FN_ARGS];components(from,i,a,width,height,x);components(to,i,b,width,height,y);
            if(!blend_matrix(operation_matrix(a,x),operation_matrix(b,y),.5,&ignored))return false;}
        if(a==ORIGIN)return false;
    }
    return true;
}
CssAffine css_transform_sample(const CssTransformList *from,const CssTransformList *to,double progress,double width,double height)
{
#if ASTER_CSS3D_ENABLE
    if(list_has_3d_raw(from) || list_has_3d_raw(to)){
        CssMatrix4 m4=css_transform_sample4(from,to,progress,width,height);
        return (CssAffine){m4.m[0],m4.m[1],m4.m[4],m4.m[5],m4.m[12],m4.m[13]};
    }
#endif
    uint32_t first=from?from->count:0,second=to?to->count:0,count=first>second?first:second;
    CssAffine result=CSS_AFFINE_IDENTITY;
    for(uint32_t i=0;i<count;++i){
        Operation a=primitive((Operation)(i<first?list_functions(from)[i].kind:list_functions(to)[i].kind));
        Operation b=primitive((Operation)(i<second?list_functions(to)[i].kind:list_functions(from)[i].kind));
        CssAffine m;
        if(a!=b){
            if(!blend_matrix(matrix_tail(from,i,width,height),matrix_tail(to,i,width,height),progress,&m))goto discrete;
            return css_affine_multiply(result,m);
        }
        double va[MAX_FN_ARGS],vb[MAX_FN_ARGS];components(from,i,a,width,height,va);components(to,i,b,width,height,vb);
        if(a==MATRIX){
            if(!blend_matrix(operation_matrix(a,va),operation_matrix(b,vb),progress,&m))goto discrete;
        }else{
            for(unsigned n=0;n<6;++n)va[n]=mix(va[n],vb[n],progress);
            m=operation_matrix(a,va);
        }
        result=css_affine_multiply(result,m);
    }
    return result;
discrete:
    return css_transform_matrix(progress<.5?from:to,width,height);
}
static unsigned component_count(Operation op)
{
#if ASTER_CSS3D_ENABLE
    if(op==MATRIX_3D)return 16;
    if(op==ROTATE_3D)return 4;
    if(op==TRANSLATE_3D || op==SCALE_3D)return 3;
#endif
    return op==MATRIX?6:op==TRANSLATE || op==SCALE || op==SKEW?2:1;
}
static void raw_components(const CssTransformList *list,uint32_t i,Operation op,Argument out[MAX_FN_ARGS])
{
    memset(out,0,MAX_FN_ARGS*sizeof(*out));
    if(op==SCALE)out[0].data.number=out[1].data.number=1;
    if(op==MATRIX)out[0].data.number=out[3].data.number=1;
#if ASTER_CSS3D_ENABLE
    if(op==SCALE_3D)out[0].data.number=out[1].data.number=out[2].data.number=1;
    if(op==SCALE_Z)out[0].data.number=1;
    if(op==MATRIX_3D)out[0].data.number=out[5].data.number=out[10].data.number=out[15].data.number=1;
#endif
    if(!list || i>=list->count)return;
    const Function *f=&list_functions(list)[i];const Argument *v=arguments(list)+f->first;
    memcpy(out,v,f->count*sizeof(*out));
    if(f->kind==TRANSLATE_Y){out[1]=out[0];out[0]=(Argument){0};}
    else if(f->kind==SCALE_Y){out[1]=out[0];out[0]=(Argument){.data.number=1};}
    else if(f->kind==SCALE && f->count==1)out[1]=out[0];
#if ASTER_CSS3D_ENABLE
    else if(op==TRANSLATE_3D){
        if(f->kind==TRANSLATE_Z){out[2]=out[0];out[0]=out[1]=(Argument){0};}
        else if(f->kind==TRANSLATE_X){out[1]=out[2]=(Argument){0};}
        else if(f->kind==TRANSLATE){if(f->count<2)out[1]=(Argument){0};out[2]=(Argument){0};}
    }else if(op==SCALE_3D){
        if(f->kind==SCALE_Z){out[2]=out[0];out[0]=out[1]=(Argument){.data.number=1};}
        else if(f->kind==SCALE_X){out[1]=out[2]=(Argument){.data.number=1};}
        else if(f->kind==SCALE_Y){out[2]=(Argument){.data.number=1};}
        else if(f->kind==SCALE){if(f->count==1)out[1]=out[0];out[2]=(Argument){.data.number=1};}
    }
#endif
}
static AsterStatus share(const CssTransformList *list,CssTransformList **out)
{ *out=(CssTransformList *)list;css_transform_retain(*out);return ASTER_OK; }
AsterStatus css_transform_capture(Aster *owner,const CssTransformList *from,const CssTransformList *to,double progress,double width,double height,CssTransformList **out)
{
    if(out)*out=NULL;
    if(!owner || !out || !isfinite(progress) || !isfinite(width) || !isfinite(height) || width<0 || height<0 ||
        (from && from->owner!=owner) || (to && to->owner!=owner))return ASTER_INVALID;
    if(css_transform_is_live(from) || css_transform_is_live(to)){
        CssTransformList *x=NULL,*y=NULL;AsterStatus status=css_transform_snapshot(owner,from,width,height,&x);
        if(status==ASTER_OK)status=css_transform_snapshot(owner,to,width,height,&y);
        if(status==ASTER_OK)status=css_transform_capture(owner,x,y,progress,width,height,out);
        css_transform_release(x);css_transform_release(y);return status;
    }
    if(from==to)return share(from,out);
#if ASTER_CSS3D_ENABLE
    if(list_has_3d_raw(from) || list_has_3d_raw(to)){
        CssMatrix4 m4=css_transform_sample4(from,to,progress,width,height);
        CssTransformList *res=NULL;
        AsterStatus st=allocate_list(owner,1,16,&res);
        if(st!=ASTER_OK)return st;
        list_functions(res)[0]=(Function){0,MATRIX_3D,16};
        for(unsigned j=0;j<16;++j)arguments(res)[j].data.number=m4.m[j];
        *out=res;return ASTER_OK;
    }
#endif
    bool same_shape=from && to && from->count==to->count;
    for(uint32_t i=0;same_shape && i<from->count;++i)
        same_shape=primitive((Operation)list_functions(from)[i].kind)==primitive((Operation)list_functions(to)[i].kind);
    if(same_shape && (progress==0 || progress==1))return share(progress==1?to:from,out);
    uint32_t n=from?from->count:0,m=to?to->count:0,count=n>m?n:m,tail=count,args=0;CssAffine tail_value=CSS_AFFINE_IDENTITY;
    for(uint32_t i=0;i<count;++i){
        Operation a=primitive((Operation)(i<n?list_functions(from)[i].kind:list_functions(to)[i].kind));
        Operation b=primitive((Operation)(i<m?list_functions(to)[i].kind:list_functions(from)[i].kind));
        if(a==ORIGIN || b==ORIGIN)return ASTER_INVALID;
        if(a!=b){
            if(!blend_matrix(matrix_tail(from,i,width,height),matrix_tail(to,i,width,height),progress,&tail_value))return share(progress<.5?from:to,out);
            tail=i;count=i+1;a=MATRIX;
        }else if(a==MATRIX){double x[MAX_FN_ARGS],y[MAX_FN_ARGS];CssAffine matrix;
            components(from,i,a,width,height,x);components(to,i,b,width,height,y);
            if(!blend_matrix(operation_matrix(a,x),operation_matrix(b,y),progress,&matrix))return share(progress<.5?from:to,out);
        }
        unsigned extra=component_count(a);if(args>UINT32_MAX-extra)return ASTER_LIMIT;args+=extra;
    }
    CssTransformList *result=NULL;AsterStatus status=allocate_list(owner,count,args,&result);if(status!=ASTER_OK)return status;
    uint32_t at=0;
    for(uint32_t i=0;i<count && status==ASTER_OK;++i){
        Operation op=i==tail?MATRIX:primitive((Operation)(i<n?list_functions(from)[i].kind:list_functions(to)[i].kind));
        unsigned c_cnt=component_count(op);list_functions(result)[i]=(Function){at,(uint8_t)op,(uint8_t)c_cnt};Argument *dst=arguments(result)+at;at+=c_cnt;
        if(op==MATRIX){CssAffine matrix=tail_value;
            if(i!=tail){double x[MAX_FN_ARGS],y[MAX_FN_ARGS];components(from,i,op,width,height,x);components(to,i,op,width,height,y);
                blend_matrix(operation_matrix(op,x),operation_matrix(op,y),progress,&matrix);}
            const double values[6]={matrix.a,matrix.b,matrix.c,matrix.d,matrix.e,matrix.f};
            for(unsigned j=0;j<6;++j)dst[j].data.number=values[j];
        }else{Argument x[MAX_FN_ARGS],y[MAX_FN_ARGS];raw_components(from,i,op,x);raw_components(to,i,op,y);
            for(unsigned j=0;j<c_cnt && status==ASTER_OK;++j){
                if(op==TRANSLATE)status=css_length_blend(owner,&x[j],&y[j],progress,&dst[j]);
                else dst[j].data.number=mix(value(&x[j],0),value(&y[j],0),progress);}}
    }
    if(status!=ASTER_OK){css_transform_release(result);return status;}*out=result;return ASTER_OK;
}
AsterStatus css_transform_equal(const CssTransformList *a,const CssTransformList *b,bool *out)
{
    *out=a==b;if(*out)return ASTER_OK;
    if(!a || !b || css_transform_is_live(a) || css_transform_is_live(b) || a->count!=b->count)return ASTER_OK;
    for(uint32_t i=0;i<a->count;++i){
#if ASTER_CSS3D_ENABLE
        bool use3d=list_has_3d_raw(a) || list_has_3d_raw(b);
        Operation x=use3d?primitive3d((Operation)list_functions(a)[i].kind):primitive((Operation)list_functions(a)[i].kind);
        Operation y=use3d?primitive3d((Operation)list_functions(b)[i].kind):primitive((Operation)list_functions(b)[i].kind);
#else
        Operation x=primitive((Operation)list_functions(a)[i].kind),y=primitive((Operation)list_functions(b)[i].kind);
#endif
        if(x!=y)return ASTER_OK;
        Argument av[MAX_FN_ARGS],bv[MAX_FN_ARGS];raw_components(a,i,x,av);raw_components(b,i,y,bv);
        unsigned count=x==ORIGIN?3:component_count(x);
        for(unsigned j=0;j<count;++j){bool same;AsterStatus status=css_length_equivalent(&av[j],&bv[j],&same);
            if(status!=ASTER_OK || !same)return status;}
    }
    *out=true;return ASTER_OK;
}
AsterStatus css_transform_live_create(Aster *owner,CssTransformList *from,CssTransformList *to,CssTransformList **out)
{
    if(out)*out=NULL;
    if(!owner || !out || css_transform_is_live(from) || css_transform_is_live(to) ||
        (from && (from->owner!=owner || list_functions(from)[0].kind==ORIGIN)) ||
        (to && (to->owner!=owner || list_functions(to)[0].kind==ORIGIN)))return ASTER_INVALID;
    CssTransformList *list=aster_allocate(owner,sizeof(*list)+sizeof(LiveTransform));if(!list)return ASTER_NOMEM;
    *list=(CssTransformList){.owner=owner,.references=1};*live(list)=(LiveTransform){from,to,0};
    css_transform_retain(from);css_transform_retain(to);*out=list;return ASTER_OK;
}
AsterStatus css_transform_live_progress(CssTransformList *list,double progress)
{
    if(!css_transform_is_live(list) || !isfinite(progress))return ASTER_INVALID;
    live(list)->progress=progress;return ASTER_OK;
}
AsterStatus css_transform_live_segment(CssTransformList *list,CssTransformList *from,CssTransformList *to,double progress)
{
    if(!css_transform_is_live(list) || !isfinite(progress) || css_transform_is_live(from) || css_transform_is_live(to) ||
        (from && (from->owner!=list->owner || list_functions(from)[0].kind==ORIGIN)) ||
        (to && (to->owner!=list->owner || list_functions(to)[0].kind==ORIGIN)))return ASTER_INVALID;
    LiveTransform *v=live(list);css_transform_retain(from);css_transform_retain(to);
    css_transform_release(v->from);css_transform_release(v->to);*v=(LiveTransform){from,to,progress};return ASTER_OK;
}
AsterStatus css_transform_snapshot(Aster *owner,const CssTransformList *value,double width,double height,CssTransformList **out)
{
    if(out)*out=NULL;
    if(!owner || !out || (value && value->owner!=owner))return ASTER_INVALID;
    if(!css_transform_is_live(value))return share(value,out);
    const LiveTransform *v=live(value);return css_transform_capture(owner,v->from,v->to,v->progress,width,height,out);
}
void css_transform_origin(const CssTransformList *list,double width,double height,double out[3])
{ const Argument *args=arguments(list);out[0]=value(&args[0],width);out[1]=value(&args[1],height);out[2]=value(&args[2],0); }
static AsterStatus put(Aster *a,HtmlBuffer *out,const char *s){return html_buffer_append(a,out,s,strlen(s))?ASTER_OK:ASTER_NOMEM;}
AsterStatus css_transform_serialize(Aster *a,const CssTransformList *list,bool is_origin,bool reference,double width,double height,HtmlBuffer *out)
{
    if(!reference){
        if(!is_origin)return put(a,out,"none");
        const Argument *args=arguments(list);unsigned count=value(&args[2],0)!=0?3:2;AsterStatus status=ASTER_OK;
        for(unsigned i=0;i<count && status==ASTER_OK;++i){
            if(i)status=put(a,out," ");if(status!=ASTER_OK)break;
            if(args[i].kind==2)status=css_numeric_serialize(args[i].data.expression,out);
            else {status=css_serialize_number(a,args[i].data.number*(args[i].kind==1?100:1),out);
                if(status==ASTER_OK)status=put(a,out,args[i].kind==1?"%":"px");}
        }
        return status;
    }
    if(!is_origin && !list)return put(a,out,"none");
    double values[16];unsigned count;AsterStatus status=ASTER_OK;
    if(is_origin){css_transform_origin(list,width,height,values);count=values[2]!=0?3:2;}
#if ASTER_CSS3D_ENABLE
    else if(css_transform_has_3d(list)){
        CssMatrix4 m4=css_transform_matrix4(list,width,height);
        if(css_matrix4_is_2d(&m4)){
            const double v6[]={m4.m[0],m4.m[1],m4.m[4],m4.m[5],m4.m[12],m4.m[13]};
            memcpy(values,v6,sizeof(v6));count=6;status=put(a,out,"matrix(");
        }else{
            memcpy(values,m4.m,16*sizeof(double));count=16;status=put(a,out,"matrix3d(");
        }
    }
#endif
    else {CssAffine m=css_transform_matrix(list,width,height);const double v[]={m.a,m.b,m.c,m.d,m.e,m.f};memcpy(values,v,sizeof(v));count=6;status=put(a,out,"matrix(");}
    for(unsigned i=0;i<count && status==ASTER_OK;++i){if(i)status=put(a,out,is_origin?" ":", ");
        double number=fabs(values[i])<1e-12?0:values[i];if(status==ASTER_OK)status=css_serialize_number(a,number,out);
        if(status==ASTER_OK && is_origin)status=put(a,out,"px");}
    return status==ASTER_OK && !is_origin?put(a,out,")"):status;
}
static AsterStatus specified_argument(Aster *a,const CssSyntax *s,CssRange r,Operation op,unsigned idx,HtmlBuffer *out)
{
    const CssToken *t=&s->tokens[r.begin];
    if(op==ORIGIN){
        if(r.end==r.begin+1 && t->kind==CSS_NUMBER && t->number==0)return put(a,out,"0px");
        return css_serialize_tokens(a,s,r,true,false,out);
    }
    if(op==PERSPECTIVE_FN){
        if(r.end==r.begin+1 && t->kind==CSS_NUMBER && t->number==0)return put(a,out,"0px");
        return css_serialize_tokens(a,s,r,true,false,out);
    }
    CssNumericType type;bool pct,defer;
    fn_arg_spec(op,idx,&type,&pct,&defer);
    if(r.end==r.begin+1 && t->kind==CSS_NUMBER && t->number==0){
        if(type==CSS_LENGTH_VALUE)return put(a,out,"0px");
        if(type==CSS_ANGLE_VALUE)return put(a,out,"0deg");
    }
    if(r.end==r.begin+1 && t->kind==CSS_PERCENTAGE && type==CSS_NUMBER_OR_PERCENTAGE_VALUE)
        return css_serialize_number(a,t->number/100,out);
    return css_serialize_tokens(a,s,r,true,false,out);
}
AsterStatus css_transform_specified(Aster *a,const CssSyntax *s,CssRange r,bool is_origin,HtmlBuffer *out)
{
    const CssNumericContext context={.font_size=16,.root_font_size=16,.ex=8,.ch=8,.cap=12,.ic=16,.line_height=19.2,.root_line_height=19.2,.viewport_width=800,.viewport_height=480,.percent_basis=1};
    if(is_origin){
        CssRange ordered[3];AsterStatus status=origin(NULL,s,r,&context,NULL,ordered);if(status!=ASTER_OK)return status;
        unsigned count=2;
        if(ordered[2].begin<ordered[2].end){const CssToken *t=&s->tokens[ordered[2].begin];
            if(ordered[2].end!=ordered[2].begin+1 || (t->kind!=CSS_NUMBER && t->kind!=CSS_DIMENSION) || t->number!=0)count=3;}
        for(unsigned i=0;i<count && status==ASTER_OK;++i){
            if(i)status=put(a,out," ");
            if(status==ASTER_OK)status=ordered[i].begin==ordered[i].end?put(a,out,"center"):specified_argument(a,s,ordered[i],ORIGIN,i,out);
        }
        return status;
    }
    for(uint32_t at=r.begin;at<r.end;){uint32_t end=skip(s,at,r.end);Operation op;uint8_t count;CssRange ranges[MAX_FN_ARGS];
        if(s->tokens[at].kind!=CSS_FUNCTION)return css_serialize_tokens(a,s,r,true,false,out);
        AsterStatus status=function(NULL,s,(CssRange){at,end},&op,&count,&context,NULL,ranges);
        if(status==ASTER_OK && at!=r.begin)status=put(a,out," ");
        if(status==ASTER_OK)status=put(a,out,names[op]);if(status==ASTER_OK)status=put(a,out,"(");
        for(unsigned i=0;i<count && status==ASTER_OK;++i){if(i)status=put(a,out,", ");
            if(status==ASTER_OK)status=specified_argument(a,s,ranges[i],op,i,out);}
        if(status==ASTER_OK)status=put(a,out,")");if(status!=ASTER_OK)return status;at=css_space(s,end,r.end);
    }
    return ASTER_OK;
}
