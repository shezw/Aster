/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "transform.h"
#include "serialize.h"
#include "length_blend.h"
#include "internal.h"
#include <math.h>
typedef enum { MATRIX,TRANSLATE,TRANSLATE_X,TRANSLATE_Y,SCALE,SCALE_X,SCALE_Y,ROTATE,SKEW,SKEW_X,SKEW_Y,ROTATE_X,ROTATE_Y,PERSPECTIVE_FN,ORIGIN } Operation;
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
static const char *const names[]={"matrix","translate","translateX","translateY","scale","scaleX","scaleY","rotate","skew","skewX","skewY","rotateX","rotateY","perspective"};
static const char *const lookup[]={"matrix","translate","translatex","translatey","scale","scalex","scaley","rotate","skew","skewx","skewy","rotatex","rotatey","perspective"};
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
static AsterStatus function(Aster *a,const CssSyntax *s,CssRange r,Operation *op,uint8_t *count,const CssNumericContext *context,Argument *out,CssRange ranges[6])
{
    if(s->tokens[r.begin].kind!=CSS_FUNCTION || (s->tokens[r.begin].match!=r.end-1 && !(s->tokens[r.begin].match==r.end && s->tokens[r.end].kind==CSS_EOF)))return ASTER_INVALID;
    unsigned kind=0;while(kind<ORIGIN && !css_equal(s,s->tokens[r.begin].text,lookup[kind],true))++kind;
    if(kind==ORIGIN)return ASTER_INVALID;
    uint32_t close=s->tokens[r.begin].match,at=css_space(s,r.begin+1,close);unsigned used=0;
    while(at<close){
        if(used==6)return ASTER_INVALID;
        uint32_t end=skip(s,at,close);if(end>close)return ASTER_INVALID;
        ranges[used++]=(CssRange){at,end};at=css_space(s,end,close);
        if(at==close)break;
        if(s->tokens[at++].kind!=CSS_COMMA)return ASTER_INVALID;
        at=css_space(s,at,close);if(at==close)return ASTER_INVALID;
    }
    unsigned min=kind==MATRIX?6:1,max=kind==MATRIX?6:kind==TRANSLATE||kind==SCALE||kind==SKEW?2:1;
    if(used<min||used>max)return ASTER_INVALID;
    if(kind==PERSPECTIVE_FN){
        CssRange arg0=trim(s,ranges[0]);
        if(word(s,arg0,"none")){
            if(out)out[0]=(Argument){.kind=CSS_LENGTH_PX,.data.number=0.0};
        }else{
            AsterStatus status=argument(a,s,ranges[0],CSS_LENGTH_VALUE,false,false,context,out?&out[0]:NULL);
            if(status!=ASTER_OK)return status;
            if(out && out[0].data.number<0.0)return ASTER_INVALID;
        }
        *op=(Operation)kind;*count=1;return ASTER_OK;
    }
    CssNumericType type=kind>=TRANSLATE && kind<=TRANSLATE_Y ? CSS_LENGTH_VALUE : kind>=ROTATE ? CSS_ANGLE_VALUE : kind>=SCALE ? CSS_NUMBER_OR_PERCENTAGE_VALUE : CSS_NUMBER_VALUE;
    bool percentage=(kind>=TRANSLATE && kind<=SCALE_Y);
    for(unsigned i=0;i<used;++i){AsterStatus status=argument(a,s,ranges[i],type,percentage,type==CSS_LENGTH_VALUE,context,out?&out[i]:NULL);if(status!=ASTER_OK)return status;}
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
        Operation op;uint8_t count;CssRange ranges[6];AsterStatus status=function(a,s,(CssRange){at,end},&op,&count,context,list?arguments(list)+*args:NULL,ranges);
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
/* Individual 2D translations use the same retained length-percentage
 * representation as translate(). The separate property composes before
 * the transform list and never replaces an authored rotate/scale. */
static AsterStatus translate_args(Aster *owner,const CssSyntax *s,CssRange r,const CssNumericContext *ctx,Argument *out,unsigned *count)
{
    *count=0;r=trim(s,r);
    for(uint32_t i=r.begin;i<r.end;){
        uint32_t end=skip(s,i,r.end);
        if(end>r.end || *count==2)return ASTER_INVALID;
        AsterStatus st=argument(owner,s,(CssRange){i,end},CSS_LENGTH_VALUE,true,true,ctx,out?out+*count:NULL);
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
    list_functions(list)[0]=(Function){0,TRANSLATE,(uint8_t)count};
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
    status=css_length_serialize(a,args,out);
    if(status==ASTER_OK && list_functions(materialized)[0].count>1 &&
       !(args[1].kind==CSS_LENGTH_PX && args[1].data.number==0)){
        if(!html_buffer_append(a,out," ",1))status=ASTER_NOMEM;
        else status=css_length_serialize(a,args+1,out);
    }
    css_transform_release(materialized);return status;
}
static AsterStatus rotate_args(Aster *owner,const CssSyntax *s,CssRange r,const CssNumericContext *ctx,Operation *op_out,Argument *out)
{
    CssRange parts[4];unsigned count=0;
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
        Argument ang={0},vec[3]={{0}};
        if(argument(owner,s,parts[3],CSS_ANGLE_VALUE,false,false,ctx,&ang)!=ASTER_OK){
            num_base=1;
            AsterStatus st=argument(owner,s,parts[0],CSS_ANGLE_VALUE,false,false,ctx,&ang);
            if(st!=ASTER_OK)return st;
        }
        for(unsigned k=0;k<3;++k){
            AsterStatus st=argument(owner,s,parts[num_base+k],CSS_NUMBER_VALUE,false,false,ctx,&vec[k]);
            if(st!=ASTER_OK)return st;
        }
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
    }
    return ASTER_INVALID;
}
bool css_rotate_valid(const CssSyntax *s,CssRange r)
{
    CssNumericContext env={.font_size=16,.root_font_size=16,.viewport_width=800,.viewport_height=480,.percent_basis=1};
    return rotate_args(NULL,s,r,&env,NULL,NULL)==ASTER_OK;
}
AsterStatus css_rotate_compute(Aster *a,const CssSyntax *s,CssRange r,const CssNumericContext *ctx,CssTransformList **out)
{
    *out=NULL;Operation op=ROTATE;Argument arg={0};
    AsterStatus status=rotate_args(NULL,s,r,ctx,&op,&arg);
    if(status!=ASTER_OK)return status;
    CssTransformList *list=NULL;
    status=allocate_list(a,1,1,&list);
    if(status!=ASTER_OK)return status;
    list_functions(list)[0]=(Function){0,(uint8_t)op,1};
    arguments(list)[0]=arg;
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
    if(f->kind==ROTATE_X && !html_buffer_append(a,out,"x ",2))status=ASTER_NOMEM;
    else if(f->kind==ROTATE_Y && !html_buffer_append(a,out,"y ",2))status=ASTER_NOMEM;
    if(status==ASTER_OK)status=css_serialize_number(a,args[0].data.number==0?0:args[0].data.number,out);
    if(status==ASTER_OK && !html_buffer_append(a,out,"deg",3))status=ASTER_NOMEM;
    css_transform_release(materialized);return status;
}
static AsterStatus scale_args(Aster *owner,const CssSyntax *s,CssRange r,const CssNumericContext *ctx,Argument *out,unsigned *count)
{
    *count=0;r=trim(s,r);
    for(uint32_t i=r.begin;i<r.end;){
        uint32_t end=skip(s,i,r.end);
        if(end>r.end || *count==3)return ASTER_INVALID;
        Argument tmp={0};
        AsterStatus st=argument(owner,s,(CssRange){i,end},CSS_NUMBER_OR_PERCENTAGE_VALUE,true,false,ctx,&tmp);
        if(st!=ASTER_OK)return st;
        if(out && *count<2)out[*count]=tmp;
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
    uint32_t stored=count>2?2:count;
    CssTransformList *list=NULL;
    status=allocate_list(a,1,stored,&list);
    if(status!=ASTER_OK)return status;
    list_functions(list)[0]=(Function){0,SCALE,(uint8_t)stored};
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
    double sx=args[0].data.number==0?0:args[0].data.number;
    status=css_serialize_number(a,sx,out);
    if(status==ASTER_OK && list_functions(materialized)[0].count>1){
        double sy=args[1].data.number==0?0:args[1].data.number;
        if(sy!=sx){
            if(!html_buffer_append(a,out," ",1))status=ASTER_NOMEM;
            else status=css_serialize_number(a,sy,out);
        }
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
static Operation primitive(Operation kind)
{
    if(kind>=TRANSLATE && kind<=TRANSLATE_Y)return TRANSLATE;
    if(kind>=SCALE && kind<=SCALE_Y)return SCALE;
    return kind;
}
static void normalize_components(Operation op,unsigned count,double out[6])
{
    if(op==TRANSLATE_Y){out[1]=out[0];out[0]=0;}
    else if(op==SCALE_Y){out[1]=out[0];out[0]=1;}
    else if(op==SCALE_X)out[1]=1;
    else if(op==SCALE && count==1)out[1]=out[0];
}
static void components(const CssTransformList *list,uint32_t index,Operation kind,double width,double height,double out[6])
{
    memset(out,0,6*sizeof(*out));
    if(kind==SCALE)out[0]=out[1]=1;
    if(kind==MATRIX)out[0]=out[3]=1;
    if(!list || index>=list->count)return;
    const Function *f=&list_functions(list)[index];const Argument *args=arguments(list)+f->first;
    for(unsigned i=0;i<f->count;++i)out[i]=value(&args[i],i==1?height:width);
    if(f->kind==TRANSLATE_Y)out[0]=value(args,height);
    normalize_components((Operation)f->kind,f->count,out);
}
static CssAffine operation_matrix(Operation kind,const double v[6])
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
    default:break;
    }
    return m;
}
/* DOMMatrix parses specified transforms without a reference box. Resolve each
 * function immediately, retaining double precision outside the paint path. */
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
    if(!word(&s,all,"none")){
        for(uint32_t at=all.begin;at<all.end && status==ASTER_OK;){
            uint32_t end=skip(&s,at,all.end);
            Operation op;uint8_t count;Argument args[6];CssRange ranges[6];
            if(end>all.end){status=ASTER_INVALID;break;}
            status=function(a,&s,(CssRange){at,end},&op,&count,NULL,args,ranges);
            if(status!=ASTER_OK)break;
            double values[6]={0};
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
        Operation kind=primitive((Operation)list_functions(list)[i].kind);double v[6];components(list,i,kind,width,height,v);
        result=css_affine_multiply(result,operation_matrix(kind,v));
    }
    return result;
}
CssAffine css_transform_matrix(const CssTransformList *list,double width,double height)
{ return css_transform_is_live(list) ? css_transform_sample(live(list)->from,live(list)->to,live(list)->progress,width,height) : matrix_tail(list,0,width,height); }

static void mat4_identity(double m[16])
{
    memset(m,0,16*sizeof(double));
    m[0]=m[5]=m[10]=m[15]=1.0;
}
static void mat4_mul(double out[16],const double a[16],const double b[16])
{
    double r[16]={0};
    for(int row=0;row<4;++row)
        for(int col=0;col<4;++col)
            r[row*4+col]=a[row*4+0]*b[0*4+col]+a[row*4+1]*b[1*4+col]+a[row*4+2]*b[2*4+col]+a[row*4+3]*b[3*4+col];
    memcpy(out,r,sizeof(r));
}
static void mat4_apply_op(double m[16],Operation kind,const double v[6])
{
    const double rad=3.14159265358979323846/180.0;
    double op[16];mat4_identity(op);
    switch(kind){
    case MATRIX:
        op[0]=v[0];op[1]=v[2];op[3]=v[4];
        op[4]=v[1];op[5]=v[3];op[7]=v[5];
        break;
    case TRANSLATE: op[3]=v[0];op[7]=v[1]; break;
    case SCALE: op[0]=v[0];op[5]=v[1]; break;
    case ROTATE:{double a=remainder(v[0],360)*rad,c=cos(a),s=sin(a);op[0]=c;op[1]=-s;op[4]=s;op[5]=c;break;}
    case SKEW: op[1]=tan(remainder(v[0],180)*rad);op[4]=tan(remainder(v[1],180)*rad); break;
    case SKEW_X: op[1]=tan(remainder(v[0],180)*rad); break;
    case SKEW_Y: op[4]=tan(remainder(v[0],180)*rad); break;
    case ROTATE_X:{double a=remainder(v[0],360)*rad,c=cos(a),s=sin(a);op[5]=c;op[6]=-s;op[9]=s;op[10]=c;break;}
    case ROTATE_Y:{double a=remainder(v[0],360)*rad,c=cos(a),s=sin(a);op[0]=c;op[2]=s;op[8]=-s;op[10]=c;break;}
    case PERSPECTIVE_FN:
        if(v[0]>1e-3)op[14]=-1.0/v[0];
        break;
    default: break;
    }
    mat4_mul(m,m,op);
}
static bool list_has_3d_raw(const CssTransformList *list)
{
    if(!list)return false;
    for(uint32_t i=0;i<list->count;++i){
        Operation op=(Operation)list_functions(list)[i].kind;
        if(op==ROTATE_X || op==ROTATE_Y || op==PERSPECTIVE_FN)return true;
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
bool css_transform_homography(const CssTransformList *list,double width,double height,
                              double origin_x,double origin_y,double parent_perspective,
                              double out_h[9])
{
    if(!list || !out_h || !css_transform_has_3d(list))return false;
    double m[16];mat4_identity(m);
    double t_pos[16],t_neg[16];mat4_identity(t_pos);mat4_identity(t_neg);
    t_pos[3]=origin_x;t_pos[7]=origin_y;
    t_neg[3]=-origin_x;t_neg[7]=-origin_y;
    mat4_mul(m,m,t_pos);
    if(parent_perspective>1e-3){
        double pm[16];mat4_identity(pm);pm[14]=-1.0/parent_perspective;
        mat4_mul(m,m,pm);
    }
    if(css_transform_is_live(list)){
        const LiveTransform *lv=live(list);
        uint32_t nf=lv->from?lv->from->count:0,nt=lv->to?lv->to->count:0,cnt=nf>nt?nf:nt;
        for(uint32_t i=0;i<cnt;++i){
            Operation a=primitive((Operation)(i<nf?list_functions(lv->from)[i].kind:list_functions(lv->to)[i].kind));
            Operation b=primitive((Operation)(i<nt?list_functions(lv->to)[i].kind:list_functions(lv->from)[i].kind));
            if(a!=b)break;
            double va[6],vb[6];
            components(lv->from,i,a,width,height,va);
            components(lv->to,i,b,width,height,vb);
            if(a==PERSPECTIVE_FN){
                double ia=va[0]>1e-3?1.0/va[0]:0.0,ib=vb[0]>1e-3?1.0/vb[0]:0.0;
                double ic=ia+(ib-ia)*lv->progress;
                va[0]=ic>1e-6?1.0/ic:0.0;
            }else{
                for(unsigned k=0;k<6;++k)va[k]=va[k]+(vb[k]-va[k])*lv->progress;
            }
            mat4_apply_op(m,a,va);
        }
    }else{
        for(uint32_t i=0;i<list->count;++i){
            Operation kind=primitive((Operation)list_functions(list)[i].kind);
            double v[6];components(list,i,kind,width,height,v);
            mat4_apply_op(m,kind,v);
        }
    }
    mat4_mul(m,m,t_neg);
    /* Planar z=0 homography: columns 0, 1, 3 of rows 0, 1, 3. */
    out_h[0]=m[0];  out_h[1]=m[1];  out_h[2]=m[3];
    out_h[3]=m[4];  out_h[4]=m[5];  out_h[5]=m[7];
    out_h[6]=m[12]; out_h[7]=m[13]; out_h[8]=m[15];
    if(fabs(out_h[8])<1e-9)return false;
    if(fabs(out_h[8]-1.0)>1e-12){
        double inv=1.0/out_h[8];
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
    double angle[6]={mix(x.angle,y.angle,progress)};
    r=css_affine_multiply(r,operation_matrix(ROTATE,angle));
    double sx=mix(x.sx,y.sx,progress),sy=mix(x.sy,y.sy,progress);
    r.a*=sx;r.b*=sx;r.c*=sy;r.d*=sy;*out=r;return true;
}
bool css_transform_transitionable(const CssTransformList *from,const CssTransformList *to,double width,double height)
{
    if(css_transform_is_live(from) || css_transform_is_live(to))return false;
    uint32_t n=from?from->count:0,m=to?to->count:0,count=n>m?n:m;
    for(uint32_t i=0;i<count;++i){
        Operation a=primitive((Operation)(i<n?list_functions(from)[i].kind:list_functions(to)[i].kind));
        Operation b=primitive((Operation)(i<m?list_functions(to)[i].kind:list_functions(from)[i].kind));
        CssAffine ignored;
        if(a!=b)return blend_matrix(matrix_tail(from,i,width,height),matrix_tail(to,i,width,height),.5,&ignored);
        if(a==MATRIX){double x[6],y[6];components(from,i,a,width,height,x);components(to,i,b,width,height,y);
            if(!blend_matrix(operation_matrix(a,x),operation_matrix(b,y),.5,&ignored))return false;}
        if(a==ORIGIN)return false;
    }
    return true;
}
CssAffine css_transform_sample(const CssTransformList *from,const CssTransformList *to,double progress,double width,double height)
{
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
        double va[6],vb[6];components(from,i,a,width,height,va);components(to,i,b,width,height,vb);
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
{ return op==MATRIX?6:op==TRANSLATE || op==SCALE || op==SKEW?2:1; }
static void raw_components(const CssTransformList *list,uint32_t i,Operation op,Argument out[6])
{
    memset(out,0,6*sizeof(*out));
    if(op==SCALE)out[0].data.number=out[1].data.number=1;
    if(op==MATRIX)out[0].data.number=out[3].data.number=1;
    if(!list || i>=list->count)return;
    const Function *f=&list_functions(list)[i];const Argument *v=arguments(list)+f->first;
    memcpy(out,v,f->count*sizeof(*out));
    if(f->kind==TRANSLATE_Y){out[1]=out[0];out[0]=(Argument){0};}
    else if(f->kind==SCALE_Y){out[1]=out[0];out[0]=(Argument){.data.number=1};}
    else if(f->kind==SCALE && f->count==1)out[1]=out[0];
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
    bool same_shape=from && to && from->count==to->count;
    for(uint32_t i=0;same_shape && i<from->count;++i)
        same_shape=primitive((Operation)list_functions(from)[i].kind)==primitive((Operation)list_functions(to)[i].kind);
    /* Padding/matrix conversion is part of the sampled value even at an
     * endpoint. In particular a delayed none -> translate has a transform
     * identity value, distinct from the keyword none during retargeting. */
    if(same_shape && (progress==0 || progress==1))return share(progress==1?to:from,out);
    uint32_t n=from?from->count:0,m=to?to->count:0,count=n>m?n:m,tail=count,args=0;CssAffine tail_value=CSS_AFFINE_IDENTITY;
    /* Preflight decomposability before constructing a prefix. A failed
     * matrix decomposition makes the entire interpolation discrete. */
    for(uint32_t i=0;i<count;++i){
        Operation a=primitive((Operation)(i<n?list_functions(from)[i].kind:list_functions(to)[i].kind));
        Operation b=primitive((Operation)(i<m?list_functions(to)[i].kind:list_functions(from)[i].kind));
        if(a==ORIGIN || b==ORIGIN)return ASTER_INVALID;
        if(a!=b){
            if(!blend_matrix(matrix_tail(from,i,width,height),matrix_tail(to,i,width,height),progress,&tail_value))return share(progress<.5?from:to,out);
            tail=i;count=i+1;a=MATRIX;
        }else if(a==MATRIX){double x[6],y[6];CssAffine matrix;
            components(from,i,a,width,height,x);components(to,i,b,width,height,y);
            if(!blend_matrix(operation_matrix(a,x),operation_matrix(b,y),progress,&matrix))return share(progress<.5?from:to,out);
        }
        unsigned extra=component_count(a);if(args>UINT32_MAX-extra)return ASTER_LIMIT;args+=extra;
    }
    CssTransformList *result=NULL;AsterStatus status=allocate_list(owner,count,args,&result);if(status!=ASTER_OK)return status;
    uint32_t at=0;
    for(uint32_t i=0;i<count && status==ASTER_OK;++i){
        Operation op=i==tail?MATRIX:primitive((Operation)(i<n?list_functions(from)[i].kind:list_functions(to)[i].kind));
        unsigned count=component_count(op);list_functions(result)[i]=(Function){at,(uint8_t)op,(uint8_t)count};Argument *dst=arguments(result)+at;at+=count;
        if(op==MATRIX){CssAffine matrix=tail_value;
            if(i!=tail){double x[6],y[6];components(from,i,op,width,height,x);components(to,i,op,width,height,y);
                blend_matrix(operation_matrix(op,x),operation_matrix(op,y),progress,&matrix);}
            const double values[6]={matrix.a,matrix.b,matrix.c,matrix.d,matrix.e,matrix.f};
            for(unsigned j=0;j<6;++j)dst[j].data.number=values[j];
        }else{Argument x[6],y[6];raw_components(from,i,op,x);raw_components(to,i,op,y);
            for(unsigned j=0;j<count && status==ASTER_OK;++j){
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
        Operation x=primitive((Operation)list_functions(a)[i].kind),y=primitive((Operation)list_functions(b)[i].kind);
        if(x!=y)return ASTER_OK;Argument av[6],bv[6];raw_components(a,i,x,av);raw_components(b,i,y,bv);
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
    double values[6];unsigned count;AsterStatus status=ASTER_OK;
    if(is_origin){css_transform_origin(list,width,height,values);count=values[2]!=0?3:2;}
    else {CssAffine m=css_transform_matrix(list,width,height);const double v[]={m.a,m.b,m.c,m.d,m.e,m.f};memcpy(values,v,sizeof(values));count=6;status=put(a,out,"matrix(");}
    for(unsigned i=0;i<count && status==ASTER_OK;++i){if(i)status=put(a,out,is_origin?" ":", ");
        double number=fabs(values[i])<1e-12?0:values[i];if(status==ASTER_OK)status=css_serialize_number(a,number,out);
        if(status==ASTER_OK && is_origin)status=put(a,out,"px");}
    return status==ASTER_OK && !is_origin?put(a,out,")"):status;
}
static AsterStatus specified_argument(Aster *a,const CssSyntax *s,CssRange r,Operation op,HtmlBuffer *out)
{
    const CssToken *t=&s->tokens[r.begin];
    if(r.end==r.begin+1 && t->kind==CSS_NUMBER && t->number==0 && (op==ORIGIN || op==PERSPECTIVE_FN || (op>=TRANSLATE && op<=TRANSLATE_Y) || op>=ROTATE))
        return put(a,out,(op>=ROTATE && op!=ORIGIN && op!=PERSPECTIVE_FN)?"0deg":"0px");
    if(r.end==r.begin+1 && t->kind==CSS_PERCENTAGE && op>=SCALE && op<=SCALE_Y)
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
            if(status==ASTER_OK)status=ordered[i].begin==ordered[i].end?put(a,out,"center"):specified_argument(a,s,ordered[i],ORIGIN,out);
        }
        return status;
    }
    for(uint32_t at=r.begin;at<r.end;){uint32_t end=skip(s,at,r.end);Operation op;uint8_t count;CssRange ranges[6];
        if(s->tokens[at].kind!=CSS_FUNCTION)return css_serialize_tokens(a,s,r,true,false,out);
        AsterStatus status=function(NULL,s,(CssRange){at,end},&op,&count,&context,NULL,ranges);
        if(status==ASTER_OK && at!=r.begin)status=put(a,out," ");
        if(status==ASTER_OK)status=put(a,out,names[op]);if(status==ASTER_OK)status=put(a,out,"(");
        for(unsigned i=0;i<count && status==ASTER_OK;++i){if(i)status=put(a,out,", ");
            if(status==ASTER_OK)status=specified_argument(a,s,ranges[i],op,out);}
        if(status==ASTER_OK)status=put(a,out,")");if(status!=ASTER_OK)return status;at=css_space(s,end,r.end);
    }
    return ASTER_OK;
}
