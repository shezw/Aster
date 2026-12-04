/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "gradient.h"
#include "serialize.h"
#include <math.h>
enum {MAX_STOPS=1024};
static CssRange trim(const CssSyntax *s,CssRange r)
{r.begin=css_space(s,r.begin,r.end);while(r.end>r.begin&&s->tokens[r.end-1].kind==CSS_SPACE)--r.end;return r;}
static bool word(const CssSyntax *s,CssRange r,const char *value)
{return r.end==r.begin+1&&s->tokens[r.begin].kind==CSS_IDENT&&css_equal(s,s->tokens[r.begin].text,value,true);}
static uint32_t skip(const CssSyntax *s,uint32_t at,uint32_t end)
{uint32_t next=css_skip(s,at);return next>end&&s->tokens[at].match==end&&s->tokens[end].kind==CSS_EOF?end:next;}
static unsigned parts(const CssSyntax *s,CssRange r,CssRange *out,unsigned capacity)
{
    unsigned count=0;for(uint32_t at=css_space(s,r.begin,r.end);at<r.end;){if(count==capacity)return capacity+1;uint32_t end=skip(s,at,r.end);if(end>r.end)return capacity+1;
        out[count++]=(CssRange){at,end};at=css_space(s,end,r.end);}return count;
}
static bool chunk(const CssSyntax *s,uint32_t *at,uint32_t end,CssRange *out)
{
    uint32_t first=css_space(s,*at,end),last=first;if(first==end)return false;
    while(last<end&&s->tokens[last].kind!=CSS_COMMA){uint32_t next=skip(s,last,end);if(next<=last||next>end)return false;last=next;}
    *out=trim(s,(CssRange){first,last});*at=last<end?last+1:end;
    if(last<end&&css_space(s,*at,end)==end)*at=end+1;
    return true;
}
static bool name(const CssSyntax *s,CssRange r,bool *radial,bool *conic,bool *repeating,uint32_t *close)
{
    r=trim(s,r);if(r.begin==r.end||s->tokens[r.begin].kind!=CSS_FUNCTION)return false;
    const char *const names[]={"linear-gradient","radial-gradient","conic-gradient","repeating-linear-gradient","repeating-radial-gradient","repeating-conic-gradient"};unsigned i=0;
    while(i<6&&!css_equal(s,s->tokens[r.begin].text,names[i],true))++i;if(i==6)return false;
    uint32_t match=s->tokens[r.begin].match;if(match!=r.end-1&&!(match==r.end&&s->tokens[match].kind==CSS_EOF))return false;
    *radial=(i%3)==1;*conic=(i%3)==2;*repeating=i>=3;*close=match;return true;
}
static bool angle_value(const CssSyntax *s,CssRange r,const CssNumericContext *ctx,double *out)
{
    if(s->tokens[r.begin].kind==CSS_NUMBER&&r.end==r.begin+1&&s->tokens[r.begin].number==0){if(out)*out=0;return true;}
    CssNumeric n;if(!css_numeric(s,r,CSS_ANGLE_VALUE,false,ctx,&n))return false;
    if(out)*out=isfinite(n.value)?n.value:0;return true;
}
static AsterStatus conic_prelude(Aster *a,const CssSyntax *s,CssRange r,const CssNumericContext *ctx,CssGradient *g)
{
    CssRange p[8];unsigned count=parts(s,r,p,8);if(!count||count>8)return ASTER_INVALID;
    unsigned i=0;bool seen=false;
    if(word(s,p[0],"from")){
        if(count<2)return ASTER_INVALID;
        double ang=0;if(!angle_value(s,p[1],ctx,&ang))return ASTER_INVALID;
        if(g)g->angle=ang;
        i=2;seen=true;
    }
    if(i<count){
        if(!word(s,p[i],"at")||i+1>=count)return ASTER_INVALID;
        AsterStatus status=css_position_parse(a,s,(CssRange){p[i+1].begin,r.end},ctx,g?&g->center:NULL);
        if(status!=ASTER_OK)return status;
        seen=true;
    }
    return seen?ASTER_OK:ASTER_INVALID;
}
static AsterStatus conic_pos(Aster *a,const CssSyntax *s,CssRange r,const CssNumericContext *ctx,CssGradientStop *out)
{
    double ang=0;
    if(angle_value(s,r,ctx,&ang)){
        if(out){out->is_angle=true;out->position=(CssLengthValue){.kind=CSS_LENGTH_PX,.data.number=ang};}
        return ASTER_OK;
    }
    /* Reject plain lengths; allow percentages and percentage-only calc(). */
    CssLengthValue tmp={0};
    AsterStatus status=css_length_parse(a,s,r,ctx,true,false,out?&out->position:&tmp);
    if(status!=ASTER_OK)return status;
    CssLengthValue *v=out?&out->position:&tmp;
    bool ok=v->kind==CSS_LENGTH_PERCENT;
    if(!out)css_length_release(&tmp);
    else if(!ok){css_length_release(&out->position);out->position=(CssLengthValue){0};}
    return ok?ASTER_OK:ASTER_INVALID;
}
static AsterStatus linear(const CssSyntax *s,CssRange r,const CssNumericContext *ctx,CssGradient *g)
{
    CssRange p[3];unsigned count=parts(s,r,p,3);if(!count||count>3)return ASTER_INVALID;
    if(count==1){CssNumeric n;bool zero=s->tokens[p[0].begin].kind==CSS_NUMBER&&p[0].end==p[0].begin+1&&s->tokens[p[0].begin].number==0;
        if(zero)n=(CssNumeric){0};else if(!css_numeric(s,p[0],CSS_ANGLE_VALUE,false,ctx,&n))return ASTER_INVALID;
        /* CSSOM preserves complete turns; reduce only during used geometry. */
        if(g)g->angle=isfinite(n.value)?n.value:0;return ASTER_OK;}
    if(!word(s,p[0],"to"))return ASTER_INVALID;int dx=0,dy=0;
    for(unsigned i=1;i<count;++i){
        if(word(s,p[i],"left")||word(s,p[i],"right")){if(dx)return ASTER_INVALID;dx=word(s,p[i],"right")?1:-1;}
        else if(word(s,p[i],"top")||word(s,p[i],"bottom")){if(dy)return ASTER_INVALID;dy=word(s,p[i],"bottom")?1:-1;}
        else return ASTER_INVALID;
    }
    if(g){g->direction[0]=(int8_t)dx;g->direction[1]=(int8_t)dy;}
    return ASTER_OK;
}
static AsterStatus radial(Aster *a,const CssSyntax *s,CssRange r,const CssNumericContext *ctx,CssGradient *g)
{
    CssRange p[8];unsigned count=parts(s,r,p,8);if(!count||count>8)return ASTER_INVALID;
    unsigned end=count,center=0;for(unsigned i=0;i<count;++i)if(word(s,p[i],"at")){end=i;center=i+1;break;}
    int shape=-1,extent=-1;CssRange sizes[2];unsigned n=0;AsterStatus status=ASTER_OK;
    for(unsigned i=0;i<end;++i){
        if(word(s,p[i],"circle")||word(s,p[i],"ellipse")){if(shape>=0)return ASTER_INVALID;shape=word(s,p[i],"circle")?1:0;continue;}
        const char *const names[]={"farthest-corner","closest-side","farthest-side","closest-corner"};unsigned k=0;while(k<4&&!word(s,p[i],names[k]))++k;
        if(k<4){if(extent>=0||n)return ASTER_INVALID;extent=(int)k;continue;}
        if(extent>=0||n==2)return ASTER_INVALID;
        if(css_length_parse(NULL,s,p[i],ctx,true,true,NULL)!=ASTER_OK)return ASTER_INVALID;sizes[n++]=p[i];
    }
    if(center==count || (!end&&!center))return ASTER_INVALID;
    bool circle=shape>=0?shape!=0:n==1;
    if((circle&&n==2)||(!circle&&n==1))return ASTER_INVALID;
    if(n==1&&css_length_parse(NULL,s,sizes[0],ctx,false,true,NULL)!=ASTER_OK)return ASTER_INVALID;
    if(g){g->circle=circle;g->extent=n?CSS_GRADIENT_EXPLICIT:extent<0?CSS_GRADIENT_FARTHEST_CORNER:(uint8_t)extent;}
    for(unsigned i=0;i<n&&status==ASTER_OK;++i)status=css_length_parse(a,s,sizes[i],ctx,!circle,true,g?g->radius+i:NULL);
    if(center&&status==ASTER_OK)status=css_position_parse(a,s,(CssRange){p[center].begin,r.end},ctx,g?&g->center:NULL);
    return status;
}
static AsterStatus stop(Aster *a,const CssSyntax *s,CssRange r,const CssNumericContext *ctx,bool conic,CssGradientStop *out,unsigned *count,bool *hint)
{
    CssRange p[3];unsigned n=parts(s,r,p,3);if(!n||n>3)return ASTER_INVALID;CssColor color;
    if(!css_gradient_color(s,p[0],&color)){
        if(n!=1)return ASTER_INVALID;*hint=true;*count=1;
        if(out){out->specified=out->hint=true;}
        return conic?conic_pos(a,s,p[0],ctx,out):css_length_parse(a,s,p[0],ctx,true,false,out?&out->position:NULL);
    }
    *hint=false;*count=n==3?2:1;AsterStatus status=ASTER_OK;
    for(unsigned i=0;i<*count&&status==ASTER_OK;++i){
        if(out){css_gradient_stop_color(&color,out+i);out[i].specified=n>1;}
        if(n>1)status=conic?conic_pos(a,s,p[i+1],ctx,out?out+i:NULL):css_length_parse(a,s,p[i+1],ctx,true,false,out?&out[i].position:NULL);
    }
    return status;
}
static AsterStatus parse(Aster *a,const CssSyntax *s,CssRange r,const CssNumericContext *ctx,CssGradient *g,size_t *count)
{
    r=trim(s,r);bool is_radial,is_conic,repeating;uint32_t end;if(!name(s,r,&is_radial,&is_conic,&repeating,&end))return ASTER_INVALID;
    if(g){g->radial=is_radial;g->conic=is_conic;g->repeating=repeating;g->angle=is_conic?0:180;
        g->center.offset[0]=(CssLengthValue){.kind=CSS_LENGTH_PERCENT,.data.number=.5};g->center.offset[1]=g->center.offset[0];}
    uint32_t at=r.begin+1;CssRange piece;size_t used=0;bool previous_hint=false,first=true;
    while(at<end&&css_space(s,at,end)<end){
        if(!chunk(s,&at,end,&piece))return ASTER_INVALID;
        unsigned n=0;bool hint=false;AsterStatus status=stop(NULL,s,piece,ctx,is_conic,NULL,&n,&hint);
        if(first&&(status!=ASTER_OK||hint)){
            status=is_conic?conic_prelude(a,s,piece,ctx,g):is_radial?radial(a,s,piece,ctx,g):linear(s,piece,ctx,g);if(status!=ASTER_OK)return status;first=false;
            if(at>=end)return ASTER_INVALID;continue;
        }
        first=false;if(status!=ASTER_OK)return status;
        if(hint&&(!used||previous_hint))return ASTER_INVALID;
        if(used+n>MAX_STOPS)return ASTER_LIMIT;
        if(g){status=stop(a,s,piece,ctx,is_conic,g->stops+used,&n,&hint);if(status!=ASTER_OK)return status;}
        used+=n;previous_hint=hint;
        /* A consumed trailing comma must not become an implicit empty stop. */
        if(at>end)return ASTER_INVALID;
    }
    if(!used||previous_hint)return ASTER_INVALID;
    if(count)*count=used;return ASTER_OK;
}
bool css_gradient_valid(const CssSyntax *s,CssRange r)
{
    CssNumericContext c={.font_size=16,.root_font_size=16,.ex=8,.ch=8,.cap=12,.ic=16,.line_height=19.2,.root_line_height=19.2,.viewport_width=800,.viewport_height=480,.percent_basis=1};
    return parse(NULL,s,r,&c,NULL,NULL)==ASTER_OK;
}
AsterStatus css_gradient_compute(Aster *a,const CssSyntax *s,CssRange r,const CssNumericContext *c,CssGradient **out)
{
    if(!out)return ASTER_INVALID;*out=NULL;size_t count=0;AsterStatus status=parse(NULL,s,r,c,NULL,&count);if(status!=ASTER_OK)return status;
    CssGradient *g=aster_allocate(a,sizeof(*g)+count*sizeof(*g->stops));if(!g)return ASTER_NOMEM;
    memset(g,0,sizeof(*g)+count*sizeof(*g->stops));g->owner=a;g->references=1;g->count=count;
    status=parse(a,s,r,c,g,NULL);if(status!=ASTER_OK){css_gradient_release(g);return status;}*out=g;return ASTER_OK;
}
void css_gradient_retain(CssGradient *g){if(g)++g->references;}
void css_gradient_release(CssGradient *g)
{if(g&&!--g->references){css_position_clear(&g->center);css_length_release(g->radius);css_length_release(g->radius+1);for(size_t i=0;i<g->count;++i)css_length_release(&g->stops[i].position);aster_free(g->owner,g);}}
static AsterStatus put(Aster *a,HtmlBuffer *out,const char *s)
{return html_buffer_append(a,out,s,strlen(s))?ASTER_OK:ASTER_NOMEM;}
AsterStatus css_gradient_serialize(const CssGradient *g,const float current[4],HtmlBuffer *out)
{
    Aster *a=g->owner;AsterStatus status=ASTER_OK;if(g->repeating)status=put(a,out,"repeating-");
    if(status==ASTER_OK)status=put(a,out,g->conic?"conic-gradient(":g->radial?"radial-gradient(":"linear-gradient(");
    bool header=false;
    if(g->conic){
        if(g->angle!=0){
            if(status==ASTER_OK)status=put(a,out,"from ");
            if(status==ASTER_OK)status=css_serialize_number(a,g->angle==0?0:g->angle,out);
            if(status==ASTER_OK)status=put(a,out,"deg");
            header=true;
        }
        bool center=true;for(unsigned k=0;k<2;++k)center&=g->center.offset[k].kind==CSS_LENGTH_PERCENT&&g->center.offset[k].data.number==.5;
        if(!center){if(status==ASTER_OK)status=put(a,out,header?" at ":"at ");if(status==ASTER_OK)status=css_position_serialize(a,&g->center,out);header=true;}
    }else if(g->radial){
        if(g->extent==CSS_GRADIENT_EXPLICIT){for(unsigned i=0;i<(g->circle?1u:2u)&&status==ASTER_OK;++i){if(i)status=put(a,out," ");if(status==ASTER_OK)status=css_length_serialize(a,g->radius+i,out);}}
        else{
            if(g->circle&&status==ASTER_OK)status=put(a,out,"circle");
            if(g->extent!=CSS_GRADIENT_FARTHEST_CORNER){const char *const names[]={"farthest-corner","closest-side","farthest-side","closest-corner"};
                if(g->circle&&status==ASTER_OK)status=put(a,out," ");if(status==ASTER_OK)status=put(a,out,names[g->extent]);}}
        header=g->extent!=CSS_GRADIENT_FARTHEST_CORNER||g->circle;
        bool center=true;for(unsigned k=0;k<2;++k)center&=g->center.offset[k].kind==CSS_LENGTH_PERCENT&&g->center.offset[k].data.number==.5;
        if(!center){if(status==ASTER_OK)status=put(a,out,header?" at ":"at ");if(status==ASTER_OK)status=css_position_serialize(a,&g->center,out);header=true;}
    }else if(g->direction[0]||g->direction[1]){
        if(g->direction[0]||g->direction[1]!=1){
            header=true;if(status==ASTER_OK)status=put(a,out,"to ");
            if(g->direction[0]&&status==ASTER_OK)status=put(a,out,g->direction[0]>0?"right":"left");
            if(g->direction[0]&&g->direction[1]&&status==ASTER_OK)status=put(a,out," ");
            if(g->direction[1]&&status==ASTER_OK)status=put(a,out,g->direction[1]>0?"bottom":"top");}
    }else if(g->angle!=180){header=true;if(status==ASTER_OK)status=css_serialize_number(a,g->angle==0?0:g->angle,out);if(status==ASTER_OK)status=put(a,out,"deg");}
    for(size_t i=0;i<g->count&&status==ASTER_OK;++i){const CssGradientStop *s=g->stops+i;if(i||header)status=put(a,out,", ");
        if(!s->hint&&status==ASTER_OK)status=css_gradient_stop_serialize(a,s,current,out);
        if(s->specified&&status==ASTER_OK){if(!s->hint)status=put(a,out," ");
            if(status==ASTER_OK){
                if(s->is_angle){double deg=s->position.data.number==0?0:s->position.data.number;status=css_serialize_number(a,deg,out);if(status==ASTER_OK)status=put(a,out,"deg");}
                else status=css_length_serialize(a,&s->position,out);
            }
        }
    }
    return status==ASTER_OK?put(a,out,")"):status;
}
