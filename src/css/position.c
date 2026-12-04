/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "position.h"
#include "serialize.h"
#include <math.h>
enum {NUMERIC=-1,CENTER,LEFT,RIGHT,TOP,BOTTOM};
static int keyword(const CssSyntax *s,CssRange r)
{
    const char *const words[]={"center","left","right","top","bottom"};
    if(r.end!=r.begin+1||s->tokens[r.begin].kind!=CSS_IDENT)return NUMERIC;
    for(int i=0;i<5;++i)if(css_equal(s,s->tokens[r.begin].text,words[i],true))return i;
    return NUMERIC;
}
static CssLengthValue fraction(double n)
{return (CssLengthValue){.kind=CSS_LENGTH_PERCENT,.data.number=n};}
static int axis(int kind){return kind==LEFT||kind==RIGHT?0:kind==TOP||kind==BOTTOM?1:-1;}
static AsterStatus coordinate(Aster *a,const CssSyntax *s,CssRange r,int kind,const CssNumericContext *ctx,CssLengthValue *out)
{
    if(kind==NUMERIC)return css_length_parse(a,s,r,ctx,true,false,out);
    if(out)*out=fraction(kind==CENTER?.5:kind==RIGHT||kind==BOTTOM?1:0);
    return ASTER_OK;
}
static AsterStatus parse(Aster *a,const CssSyntax *s,CssRange r,const CssNumericContext *ctx,bool allow_three,CssPosition *out)
{
    if(out)*out=(CssPosition){0};CssRange parts[4];int kinds[4];unsigned count=0;
    for(uint32_t at=css_space(s,r.begin,r.end);at<r.end;){
        if(count==4)return ASTER_INVALID;uint32_t end=css_skip(s,at);if(end>r.end)return ASTER_INVALID;
        parts[count]=(CssRange){at,end};kinds[count++]=keyword(s,(CssRange){at,end});at=css_space(s,end,r.end);
    }
    if(!count || (count==3 && !allow_three))return ASTER_INVALID;
    CssPosition result={.offset={fraction(.5),fraction(.5)}};AsterStatus status=ASTER_OK;
    if(count<=2){
        int x=0,y=1;
        if(count==1){x=axis(kinds[0])==1?1:0;status=coordinate(a,s,parts[0],kinds[0],ctx,out?result.offset+x:NULL);}
        else {
            /* Only two keywords can exchange order. top 10px is not the
             * two-value grammar; top 10px left is a valid edge-offset form. */
            if(kinds[0]!=NUMERIC&&kinds[1]!=NUMERIC){
                int ax=axis(kinds[0]),ay=axis(kinds[1]);
                if(ax>=0&&ax==ay)return ASTER_INVALID;
                if(ax==1||ay==0){x=1;y=0;}
            }else if(axis(kinds[0])==1||axis(kinds[1])==0)return ASTER_INVALID;
            status=coordinate(a,s,parts[0],kinds[0],ctx,out?result.offset+x:NULL);
            if(status==ASTER_OK)status=coordinate(a,s,parts[1],kinds[1],ctx,out?result.offset+y:NULL);
        }
    }else{
        bool assigned[2]={false,false};unsigned at=0;int center=-1;
        while(at<count&&status==ASTER_OK){int kind=kinds[at],which=axis(kind);++at;
            if(kind==CENTER){if(center>=0){status=ASTER_INVALID;break;}center=0;continue;}
            if(which<0||assigned[which]){status=ASTER_INVALID;break;}assigned[which]=true;
            result.offset[which]=fraction(kind==RIGHT||kind==BOTTOM?1:0);
            if(at<count&&kinds[at]==NUMERIC){
                result.end[which]=kind==RIGHT||kind==BOTTOM;
                status=css_length_parse(a,s,parts[at++],ctx,true,false,out?result.offset+which:NULL);
            }
        }
        if(status==ASTER_OK && ((center>=0 && assigned[0]&&assigned[1]) || (center<0 && (!assigned[0]||!assigned[1]))))status=ASTER_INVALID;
    }
    if(status!=ASTER_OK){css_position_clear(&result);return status;}
    if(out)*out=result;return ASTER_OK;
}
AsterStatus css_position_parse(Aster *a,const CssSyntax *s,CssRange r,const CssNumericContext *ctx,CssPosition *out)
{return parse(a,s,r,ctx,true,out);}
AsterStatus css_object_position_parse(Aster *a,const CssSyntax *s,CssRange r,const CssNumericContext *ctx,CssPosition *out)
{return parse(a,s,r,ctx,false,out);}
uint64_t css_position_hash(uint64_t hash,const CssPosition *position)
{
    for(unsigned i=0;i<2;++i){
        hash=(hash^css_length_hash(position->offset+i))*UINT64_C(1099511628211);
        hash=(hash^position->end[i])*UINT64_C(1099511628211);
    }
    return hash;
}
bool css_position_equal(const CssPosition *a,const CssPosition *b)
{
    for(unsigned i=0;i<2;++i)
        if(a->end[i]!=b->end[i] || a->offset[i].kind!=b->offset[i].kind ||
           !css_length_equal(a->offset+i,b->offset+i))return false;
    return true;
}
void css_position_clear(CssPosition *p)
{if(p){css_length_release(p->offset);css_length_release(p->offset+1);*p=(CssPosition){0};}}
double css_position_resolve(const CssPosition *p,unsigned which,double basis)
{double n=css_length_resolve(p->offset+which,basis);return p->end[which]?basis-n:n;}
AsterStatus css_position_serialize(Aster *a,const CssPosition *p,HtmlBuffer *out)
{
    AsterStatus status=ASTER_OK;
    for(unsigned i=0;i<2&&status==ASTER_OK;++i){
        if(i&&!html_buffer_append(a,out," ",1))return ASTER_NOMEM;
        const CssLengthValue *v=p->offset+i;
        if(!p->end[i])status=css_length_serialize(a,v,out);
        else if(v->kind==CSS_LENGTH_PERCENT){CssLengthValue n=fraction(1-v->data.number);status=css_length_serialize(a,&n,out);}
        else if(v->kind==CSS_LENGTH_PX&&v->data.number==0){
            if(!html_buffer_append(a,out,"100%",4))status=ASTER_NOMEM;
        }else if(v->kind==CSS_LENGTH_EXPRESSION){
            double px=0,pct=0;bool affine=false;status=css_numeric_affine(v->data.expression,&px,&pct,&affine);
            if(status!=ASTER_OK)return status;
            if(affine){
                if(!html_buffer_append(a,out,"calc(",5))return ASTER_NOMEM;
                status=css_serialize_number(a,(1-pct)*100,out);
                if(status==ASTER_OK&&!html_buffer_append(a,out,px<0?"% + ":"% - ",4))status=ASTER_NOMEM;
                if(status==ASTER_OK)status=css_serialize_number(a,fabs(px),out);
                if(status==ASTER_OK&&!html_buffer_append(a,out,"px)",3))status=ASTER_NOMEM;
            }else{
                if(!html_buffer_append(a,out,"calc(100% - ",12))return ASTER_NOMEM;
                status=css_length_serialize(a,v,out);
                if(status==ASTER_OK&&!html_buffer_append(a,out,")",1))status=ASTER_NOMEM;
            }
        }else {
            bool negative=v->kind==CSS_LENGTH_PX&&v->data.number<0;
            if(!html_buffer_append(a,out,negative?"calc(100% + ":"calc(100% - ",12))return ASTER_NOMEM;
            CssLengthValue value=*v;if(negative)value.data.number=-value.data.number;
            status=css_length_serialize(a,&value,out);
            if(status==ASTER_OK&&!html_buffer_append(a,out,")",1))status=ASTER_NOMEM;
        }
    }
    return status;
}

static AsterStatus put(Aster *a,HtmlBuffer *out,const char *s)
{return html_buffer_append(a,out,s,strlen(s))?ASTER_OK:ASTER_NOMEM;}
static bool word(const CssSyntax *s,CssRange r,const char *text)
{return r.end==r.begin+1&&s->tokens[r.begin].kind==CSS_IDENT&&css_equal(s,s->tokens[r.begin].text,text,true);}
AsterStatus css_position_specified(Aster *a,const CssSyntax *s,CssRange r,HtmlBuffer *out)
{
    CssRange parts[4];unsigned n=0;
    for(uint32_t at=r.begin;at<r.end;){if(n==4)return ASTER_INVALID;uint32_t end=css_skip(s,at);
        if(end>r.end)return ASTER_INVALID;parts[n++]=(CssRange){at,end};at=css_space(s,end,r.end);}
    if(!n)return ASTER_INVALID;
    bool vertical=word(s,parts[0],"top")||word(s,parts[0],"bottom");
    if(n==1){AsterStatus status=vertical?put(a,out,"center "):ASTER_OK;
        if(status==ASTER_OK)status=css_length_specified(a,s,parts[0],out);
        return !vertical&&status==ASTER_OK?put(a,out," center"):status;}
    unsigned split=1;while(split<n&&s->tokens[parts[split].begin].kind!=CSS_IDENT)++split;
    bool last_horizontal=word(s,parts[n-1],"left")||word(s,parts[n-1],"right");
    bool swap=vertical||(word(s,parts[0],"center")&&last_horizontal);
    if(n>2&&word(s,parts[0],"center")&&(word(s,parts[1],"left")||word(s,parts[1],"right")))swap=true;
    AsterStatus status=ASTER_OK;
    for(unsigned i=0;i<n&&status==ASTER_OK;++i){unsigned k=swap?(i+split)%n:i;
        if(i)status=put(a,out," ");if(status==ASTER_OK)status=css_length_specified(a,s,parts[k],out);}
    return status;
}
