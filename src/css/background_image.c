/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "background_image.h"
#include "image_resource.h"
#include "../resource/data_url.h"
#include "serialize.h"
#include "aster/resource.h"
enum {MAX_LAYERS=256};
static CssRange trim(const CssSyntax *s,CssRange r)
{r.begin=css_space(s,r.begin,r.end);while(r.end>r.begin&&s->tokens[r.end-1].kind==CSS_SPACE)--r.end;return r;}
static bool none(const CssSyntax *s,CssRange r)
{return r.end==r.begin+1&&s->tokens[r.begin].kind==CSS_IDENT&&css_equal(s,s->tokens[r.begin].text,"none",true);}
bool css_background_image_url(const CssSyntax *s,CssRange r,AsterStringView *out)
{
    r=trim(s,r);if(r.begin==r.end)return false;
    const CssToken *t=s->tokens+r.begin;
    if(r.end==r.begin+1&&t->kind==CSS_URL){*out=css_text(s,t->text);return true;}
    if(t->kind!=CSS_FUNCTION||!css_equal(s,t->text,"url",true))return false;
    uint32_t close=t->match;if(close!=r.end-1&&!(close==r.end&&s->tokens[close].kind==CSS_EOF))return false;
    CssRange inner=trim(s,(CssRange){r.begin+1,close});
    if(inner.end!=inner.begin+1||s->tokens[inner.begin].kind!=CSS_STRING)return false;
    *out=css_text(s,s->tokens[inner.begin].text);return true;
}
AsterStatus css_background_image_item(Aster *a,const CssSyntax *s,CssRange r,const CssNumericContext *ctx,CssBackgroundImage *out)
{
    *out=(CssBackgroundImage){0};r=trim(s,r);if(r.begin==r.end||none(s,r))return ASTER_OK;AsterStringView value;
    if(css_background_image_url(s,r,&value)){out->has_url=true;return html_buffer_append(a,&out->url,value.data,value.length)?ASTER_OK:ASTER_NOMEM;}
    return css_gradient_compute(a,s,r,ctx,&out->gradient);
}
static AsterStatus scan(Aster *a,const CssSyntax *s,CssRange r,const CssNumericContext *ctx,CssBackgroundImages *out,size_t *count,bool *has_url)
{
    r=trim(s,r);if(r.begin==r.end)return ASTER_INVALID;size_t n=0;
    for(uint32_t at=r.begin;at<r.end;){
        if(n==MAX_LAYERS)return ASTER_LIMIT;uint32_t end=at;
        while(end<r.end&&s->tokens[end].kind!=CSS_COMMA){uint32_t next=css_skip(s,end);
            if(next>r.end&&s->tokens[end].match==r.end&&s->tokens[r.end].kind==CSS_EOF)next=r.end;
            if(next<=end||next>r.end)return ASTER_INVALID;end=next;}
        CssRange item=trim(s,(CssRange){at,end});if(item.begin==item.end)return ASTER_INVALID;
        CssBackgroundImage *image=out?out->items+n:NULL;AsterStringView value={0};
        if(css_background_image_url(s,item,&value)){
            if(has_url)*has_url=true;
            if(image){image->has_url=true;if(!html_buffer_append(a,&image->url,value.data,value.length))return ASTER_NOMEM;}
        }else if(!none(s,item)){
            if(image){AsterStatus status=css_gradient_compute(a,s,item,ctx,&image->gradient);if(status!=ASTER_OK)return status;}
            else if(!css_gradient_valid(s,item))return ASTER_INVALID;
        }
        ++n;if(end==r.end)break;at=css_space(s,end+1,r.end);if(at==r.end)return ASTER_INVALID;
    }
    if(count)*count=n;return ASTER_OK;
}
bool css_background_image_valid(const CssSyntax *s,CssRange r)
{return scan(NULL,s,r,NULL,NULL,NULL,NULL)==ASTER_OK;}
AsterStatus css_background_image_compute(Aster *a,const CssSyntax *s,CssRange r,const CssNumericContext *ctx,AsterStringView base,CssBackgroundImages **out)
{
    if(!out)return ASTER_INVALID;*out=NULL;if(!a||!s||!ctx||(!base.data&&base.length))return ASTER_INVALID;
    size_t count=0;bool has_url=false;AsterStatus status=scan(NULL,s,r,NULL,NULL,&count,&has_url);if(status!=ASTER_OK)return status;
    CssBackgroundImages *images=aster_allocate(a,sizeof(*images)+count*sizeof(*images->items));if(!images)return ASTER_NOMEM;
    memset(images,0,sizeof(*images)+count*sizeof(*images->items));images->owner=a;images->references=1;images->count=count;
    if(has_url&&!html_buffer_append(a,&images->base,base.data,base.length))status=ASTER_NOMEM;
    if(status==ASTER_OK)status=scan(a,s,r,ctx,images,NULL,NULL);
    if(status!=ASTER_OK){css_background_image_release(images);return status;}*out=images;return ASTER_OK;
}
void css_background_image_retain(CssBackgroundImages *images){if(images)++images->references;}
void css_background_image_release(CssBackgroundImages *images)
{
    if(!images||--images->references)return;Aster *a=images->owner;
    for(size_t i=0;i<images->count;++i){css_gradient_release(images->items[i].gradient);html_buffer_free(a,&images->items[i].url);html_buffer_free(a,&images->items[i].resolved);}
    html_buffer_free(a,&images->base);aster_free(a,images);
}
AsterStatus css_background_image_resolve(CssBackgroundImages *images)
{
    for(size_t i=0;i<images->count;++i){CssBackgroundImage *image=images->items+i;if(!image->has_url)continue;
        char *url=NULL;bool remote=false;html_buffer_clear(&image->resolved);
        image->resolution=web_data_url_name(images->owner,(AsterStringView){html_string(&image->url),image->url.length},&image->resolved);
        if(image->resolution==ASTER_OK)continue;
        if(image->resolution!=ASTER_NOT_FOUND)return image->resolution;
        image->resolution=image->url.length?aster_resource_resolve(images->owner,html_string(&images->base),html_string(&image->url),&url,&remote):ASTER_INVALID;
        if(image->resolution==ASTER_OK){const char *fragment=strchr(html_string(&image->url),'#');
            if(!html_buffer_append(images->owner,&image->resolved,url,strlen(url))||(fragment&&!html_buffer_append(images->owner,&image->resolved,fragment,strlen(fragment))))image->resolution=ASTER_NOMEM;}
        aster_free(images->owner,url);
        if(image->resolution==ASTER_NOMEM)return image->resolution;
    }
    return ASTER_OK;
}
static AsterStatus put(Aster *a,HtmlBuffer *out,const char *text)
{return html_buffer_append(a,out,text,strlen(text))?ASTER_OK:ASTER_NOMEM;}
AsterStatus css_background_image_serialize(const CssBackgroundImages *images,const float current[4],HtmlBuffer *out)
{
    if(!images||!out)return ASTER_INVALID;Aster *a=images->owner;AsterStatus status=ASTER_OK;
    for(size_t i=0;i<images->count&&status==ASTER_OK;++i){const CssBackgroundImage *image=images->items+i;
        if(i)status=put(a,out,", ");if(status!=ASTER_OK)break;
        if(image->gradient)status=css_gradient_serialize(image->gradient,current,out);
        else if(image->has_url){status=put(a,out,"url(");
            if(status==ASTER_OK)status=css_serialize_string(a,(AsterStringView){html_string(&image->url),image->url.length},out);
            if(status==ASTER_OK)status=put(a,out,")");}
        else status=put(a,out,"none");
    }
    return status;
}
