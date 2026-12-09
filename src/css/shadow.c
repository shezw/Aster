/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "shadow.h"
#include "serialize.h"
#include <math.h>
typedef struct {CssRange lengths[4],color;unsigned count;bool inset;} Parsed;
static CssRange trim(const CssSyntax *s,CssRange r)
{r.begin=css_space(s,r.begin,r.end);while(r.end>r.begin&&s->tokens[r.end-1].kind==CSS_SPACE)--r.end;return r;}
static bool word(const CssSyntax *s,CssRange r,const char *name)
{return r.end==r.begin+1&&s->tokens[r.begin].kind==CSS_IDENT&&css_equal(s,s->tokens[r.begin].text,name,true);}
static uint32_t boundary(const CssSyntax *s,uint32_t at,uint32_t end)
{while(at<end&&s->tokens[at].kind!=CSS_COMMA)at=css_skip(s,at);return at;}
static bool item(const CssSyntax *s,CssRange r,const CssNumericContext *ctx,bool text,Parsed *parsed,CssShadow *out)
{
    *parsed=(Parsed){0};*out=(CssShadow){.color={0,0,0,1},.current_color=true};bool ended=false,has_color=false;
    for(uint32_t at=css_space(s,r.begin,r.end);at<r.end;){
        uint32_t end=css_skip(s,at);if(end>r.end)return false;CssRange part={at,end};CssColor color;CssNumeric number;
        if(word(s,part,"inset")){if(text||parsed->inset)return false;parsed->inset=out->inset=true;if(parsed->count)ended=true;}
        else if(css_color_for_scheme(s,part,ctx && ctx->dark_scheme,&color)){
            if(has_color)return false;has_color=true;parsed->color=part;out->current_color=color.space==CSS_CURRENT_COLOR;
            const float black[]={0,0,0,1};css_color_rgba(&color,black,out->color);if(parsed->count)ended=true;
        }else{
            if(ended||parsed->count==(text?3u:4u)||!css_numeric(s,part,CSS_LENGTH_VALUE,false,ctx,&number))return false;
            if(parsed->count==2&&!number.math&&number.value<0)return false;
            double v=isnan(number.value)?0:fmax(-1e9,fmin(1e9,number.value));
            if(parsed->count==2)v=fmax(0,v);out->lengths[parsed->count]=v;parsed->lengths[parsed->count++]=part;
        }
        at=css_space(s,end,r.end);
    }
    return parsed->count>=2;
}
bool css_drop_shadow(const CssSyntax *s,CssRange r,const CssNumericContext *ctx,CssShadow *shadow)
{
    Parsed parsed;
    return item(s,r,ctx,true,&parsed,shadow);
}
static bool scan(const CssSyntax *s,CssRange r,const CssNumericContext *ctx,bool text,size_t *count)
{
    r=trim(s,r);*count=0;if(word(s,r,"none"))return true;if(r.begin==r.end)return false;
    for(uint32_t at=r.begin;at<r.end;){uint32_t end=boundary(s,at,r.end);Parsed parsed;CssShadow value;
        if(end>r.end||!item(s,(CssRange){at,end},ctx,text,&parsed,&value))return false;++*count;
        if(end==r.end)break;at=css_space(s,end+1,r.end);if(at==r.end)return false;
    }
    return true;
}
static bool valid(const CssSyntax *s,CssRange r,bool text)
{
    const CssNumericContext ctx={.font_size=16,.root_font_size=16,.ex=8,.ch=8,.cap=12,.ic=16,.line_height=19.2,.root_line_height=19.2,.viewport_width=800,.viewport_height=480};
    size_t count;return scan(s,r,&ctx,text,&count);
}
bool css_shadow_valid(const CssSyntax *s,CssRange r){return valid(s,r,false);}
bool css_text_shadow_valid(const CssSyntax *s,CssRange r){return valid(s,r,true);}
static uint64_t hash_bytes(uint64_t hash,const void *data,size_t size)
{const unsigned char *p=data;while(size--){hash^=*p++;hash*=UINT64_C(1099511628211);}return hash;}
static AsterStatus compute(Aster *a,const CssSyntax *s,CssRange r,const CssNumericContext *ctx,bool text,CssShadowList **out)
{
    *out=NULL;size_t count;if(!scan(s,r,ctx,text,&count))return ASTER_INVALID;if(!count)return ASTER_OK;
    if(count>256||count>(SIZE_MAX-sizeof(CssShadowList))/sizeof(CssShadow))return ASTER_LIMIT;
    CssShadowList *list=aster_allocate(a,sizeof(*list)+count*sizeof(CssShadow));if(!list)return ASTER_NOMEM;
    *list=(CssShadowList){.owner=a,.references=1,.count=count,.hash=UINT64_C(14695981039346656037)};r=trim(s,r);
    uint32_t at=r.begin;
    for(size_t i=0;i<count;++i){uint32_t end=boundary(s,at,r.end);Parsed parsed;CssShadow *v=list->items+i;
        if(!item(s,(CssRange){at,end},ctx,text,&parsed,v)){aster_free(a,list);return ASTER_INVALID;}
        list->hash=hash_bytes(list->hash,v->lengths,sizeof(v->lengths));list->hash=hash_bytes(list->hash,v->color,sizeof(v->color));
        unsigned flags=(v->inset?1u:0u)|(v->current_color?2u:0u);list->hash=hash_bytes(list->hash,&flags,sizeof(flags));at=end<r.end?end+1:r.end;
    }
    *out=list;return ASTER_OK;
}
AsterStatus css_shadow_compute(Aster *a,const CssSyntax *s,CssRange r,const CssNumericContext *ctx,CssShadowList **out)
{return compute(a,s,r,ctx,false,out);}
AsterStatus css_text_shadow_compute(Aster *a,const CssSyntax *s,CssRange r,const CssNumericContext *ctx,CssShadowList **out)
{return compute(a,s,r,ctx,true,out);}
void css_shadow_retain(CssShadowList *s){if(s)++s->references;}
void css_shadow_release(CssShadowList *s){if(s&&!--s->references)aster_free(s->owner,s);}
bool css_shadow_equal(const CssShadowList *a,const CssShadowList *b)
{
    if(a==b)return true;if(!a||!b||a->count!=b->count||a->hash!=b->hash)return false;
    for(size_t i=0;i<a->count;++i){const CssShadow *x=a->items+i,*y=b->items+i;
        if(x->inset!=y->inset||x->current_color!=y->current_color||memcmp(x->lengths,y->lengths,sizeof(x->lengths))||memcmp(x->color,y->color,sizeof(x->color)))return false;}
    return true;
}
static AsterStatus put(Aster *a,HtmlBuffer *out,const char *s)
{return html_buffer_append(a,out,s,strlen(s))?ASTER_OK:ASTER_NOMEM;}
AsterStatus css_shadow_color(Aster *a,const float c[4],HtmlBuffer *out)
{
    AsterStatus status=put(a,out,c[3]==1?"rgb(":"rgba(");unsigned count=c[3]==1?3:4;
    for(unsigned i=0;i<count&&status==ASTER_OK;++i){if(i)status=put(a,out,", ");
        if(status==ASTER_OK)status=css_serialize_number(a,i==3?round(c[i]*1000000)/1000000:round(c[i]*255),out);}
    return status==ASTER_OK?put(a,out,")"):status;
}
AsterStatus css_shadow_serialize(const CssShadowList *s,const float current[4],bool text,HtmlBuffer *out)
{
    if(!s)return ASTER_INVALID;AsterStatus status=ASTER_OK;
    for(size_t i=0;i<s->count&&status==ASTER_OK;++i){const CssShadow *v=s->items+i;
        if(i)status=put(s->owner,out,", ");if(status==ASTER_OK)status=css_shadow_color(s->owner,v->current_color?current:v->color,out);
        for(unsigned j=0;j<(text?3u:4u)&&status==ASTER_OK;++j){status=put(s->owner,out," ");if(status==ASTER_OK)status=css_serialize_number(s->owner,v->lengths[j],out);if(status==ASTER_OK)status=put(s->owner,out,"px");}
        if(status==ASTER_OK&&v->inset)status=put(s->owner,out," inset");
    }
    return status;
}
static AsterStatus specified(Aster *a,const CssSyntax *s,CssRange r,bool text,HtmlBuffer *out)
{
    const CssNumericContext ctx={.font_size=16,.root_font_size=16,.ex=8,.ch=8,.cap=12,.ic=16,.line_height=19.2,.root_line_height=19.2,.viewport_width=800,.viewport_height=480};
    size_t count;if(!scan(s,r,&ctx,text,&count))return ASTER_INVALID;if(!count)return put(a,out,"none");r=trim(s,r);AsterStatus status=ASTER_OK;
    for(uint32_t at=r.begin;at<r.end&&status==ASTER_OK;){uint32_t end=boundary(s,at,r.end);Parsed p;CssShadow v;
        if(!item(s,(CssRange){at,end},&ctx,text,&p,&v))return ASTER_INVALID;if(at!=r.begin)status=put(a,out,", ");
        if(p.color.end>p.color.begin&&status==ASTER_OK){
            status=s->tokens[p.color.begin].kind==CSS_IDENT?css_serialize_tokens(a,s,p.color,true,false,out):css_shadow_color(a,v.color,out);
            if(status==ASTER_OK)status=put(a,out," ");
        }
        for(unsigned i=0;i<p.count&&status==ASTER_OK;++i){if(i)status=put(a,out," ");
            if(status==ASTER_OK)status=p.lengths[i].end==p.lengths[i].begin+1&&s->tokens[p.lengths[i].begin].kind==CSS_NUMBER?put(a,out,"0px"):css_serialize_tokens(a,s,p.lengths[i],true,false,out);}
        if(status==ASTER_OK&&p.inset)status=put(a,out," inset");at=end<r.end?end+1:r.end;
    }
    return status;
}
AsterStatus css_shadow_specified(Aster *a,const CssSyntax *s,CssRange r,HtmlBuffer *out)
{return specified(a,s,r,false,out);}
AsterStatus css_text_shadow_specified(Aster *a,const CssSyntax *s,CssRange r,HtmlBuffer *out)
{return specified(a,s,r,true,out);}
