/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "background.h"
#include "serialize.h"
static const CssNumericContext context={.font_size=16,.root_font_size=16,.ex=8,.ch=8,.cap=12,.ic=16,.line_height=19.2,.root_line_height=19.2,.viewport_width=800,.viewport_height=480,.percent_basis=1};
static CssRange trim(const CssSyntax *s,CssRange r)
{r.begin=css_space(s,r.begin,r.end);while(r.end>r.begin&&s->tokens[r.end-1].kind==CSS_SPACE)--r.end;return r;}
static bool word(const CssSyntax *s,CssRange r,const char *text)
{return r.end==r.begin+1&&s->tokens[r.begin].kind==CSS_IDENT&&css_equal(s,s->tokens[r.begin].text,text,true);}
static uint32_t skip(const CssSyntax *s,uint32_t at,uint32_t end)
{uint32_t n=css_skip(s,at);return n>end&&s->tokens[at].match==end&&s->tokens[end].kind==CSS_EOF?end:n;}
CssProperty css_layer_grammar(CssProperty p)
{
    static const CssProperty grammar[]={CSS_BACKGROUND_IMAGE,CSS_BACKGROUND_POSITION,
        CSS_BACKGROUND_SIZE,CSS_BACKGROUND_REPEAT,CSS_BACKGROUND_ORIGIN,CSS_BACKGROUND_CLIP};
    return p>=CSS_MASK_IMAGE && p<=CSS_MASK_CLIP ? grammar[p-CSS_MASK_IMAGE] : p;
}
bool css_background_property(CssProperty p)
{return (p>=CSS_BACKGROUND_IMAGE && p<=CSS_BACKGROUND_CLIP) || (p>=CSS_MASK_IMAGE && p<=CSS_MASK_CLIP);}
AsterStatus css_background_next(const CssSyntax *s,CssRange *remaining,CssRange *item,bool *last)
{
    CssRange r=trim(s,*remaining);if(r.begin==r.end)return ASTER_NOT_FOUND;uint32_t end=r.begin;
    while(end<r.end&&s->tokens[end].kind!=CSS_COMMA){uint32_t n=skip(s,end,r.end);if(n<=end||n>r.end)return ASTER_INVALID;end=n;}
    *item=trim(s,(CssRange){r.begin,end});if(item->begin==item->end)return ASTER_INVALID;
    *last=end==r.end;*remaining=(CssRange){*last?end:css_space(s,end+1,r.end),r.end};
    if(!*last&&remaining->begin==remaining->end)return ASTER_INVALID;return ASTER_OK;
}
static int keyword(const CssSyntax *s,CssRange r,const char *const *names,unsigned count)
{for(unsigned i=0;i<count;++i)if(word(s,r,names[i]))return (int)i;return -1;}
static bool single(CssProperty p,const CssSyntax *s,CssRange r)
{
    if(r.begin==r.end)return false;
    if(p==CSS_MASK_POSITION)return css_object_position_parse(NULL,s,r,&context,NULL)==ASTER_OK;
    switch(css_layer_grammar(p)){
    case CSS_BACKGROUND_IMAGE:return css_background_image_valid(s,r);
    case CSS_BACKGROUND_POSITION:return css_position_parse(NULL,s,r,&context,NULL)==ASTER_OK;
    case CSS_BACKGROUND_SIZE:return css_background_size_parse(NULL,s,r,&context,NULL)==ASTER_OK;
    case CSS_BACKGROUND_REPEAT:return css_background_repeat_parse(s,r,NULL);
    case CSS_BACKGROUND_ATTACHMENT:{const char *const names[]={"scroll","fixed","local"};return keyword(s,r,names,3)>=0;}
    case CSS_BACKGROUND_ORIGIN:case CSS_BACKGROUND_CLIP:{const char *const names[]={"border-box","padding-box","content-box"};return keyword(s,r,names,3)>=0;}
    default:return false;
    }
}
bool css_background_valid(CssProperty p,const CssSyntax *s,CssRange r)
{
    if(!css_background_property(p))return false;CssRange item;bool last;size_t count=0;AsterStatus status;
    while((status=css_background_next(s,&r,&item,&last))==ASTER_OK){if(++count>256||!single(p,s,item))return false;}
    return status==ASTER_NOT_FOUND&&count;
}
bool css_background_layer(const CssSyntax *s,CssRange r,bool last,CssRange out[CSS_BACKGROUND_SLOTS])
{
    memset(out,0,sizeof(*out)*CSS_BACKGROUND_SLOTS);r=trim(s,r);if(r.begin==r.end)return false;
    CssRange parts[16];unsigned n=0;
    for(uint32_t at=r.begin;at<r.end;){if(n==16)return false;uint32_t end=skip(s,at,r.end);if(end<=at||end>r.end)return false;
        parts[n++]=(CssRange){at,end};at=css_space(s,end,r.end);}
    unsigned boxes=0;
    for(unsigned i=0;i<n;){CssRange value=parts[i];CssColor color;
        if(single(CSS_BACKGROUND_IMAGE,s,value)){if(out[0].end)return false;out[0]=value;++i;}
        else if(css_color(s,value,&color)){if(!last||out[7].end)return false;out[7]=value;++i;}
        else if(single(CSS_BACKGROUND_ATTACHMENT,s,value)){if(out[4].end)return false;out[4]=value;++i;}
        else if(single(CSS_BACKGROUND_ORIGIN,s,value)){if(boxes==2)return false;out[5+boxes++]=value;++i;}
        else if(single(CSS_BACKGROUND_REPEAT,s,value)){
            if(out[3].end)return false;
            if(i+1<n&&single(CSS_BACKGROUND_REPEAT,s,(CssRange){value.begin,parts[i+1].end}))value.end=parts[++i].end;
            out[3]=value;++i;
        }else if(single(CSS_BACKGROUND_POSITION,s,value)){
            if(out[1].end)return false;unsigned end=i+1;
            while(end<n&&single(CSS_BACKGROUND_POSITION,s,parts[end]))++end;
            value.end=parts[end-1].end;if(!single(CSS_BACKGROUND_POSITION,s,value))return false;out[1]=value;i=end;
            if(i<n&&s->tokens[parts[i].begin].kind==CSS_DELIM&&css_equal(s,s->tokens[parts[i].begin].text,"/",false)){
                if(++i==n)return false;value=parts[i];if(!single(CSS_BACKGROUND_SIZE,s,value))return false;
                if(i+1<n&&single(CSS_BACKGROUND_SIZE,s,(CssRange){value.begin,parts[i+1].end}))value.end=parts[++i].end;
                out[2]=value;++i;
            }
        }else return false;
    }
    if(boxes==1)out[6]=out[5];return true;
}
bool css_background_shorthand(const CssSyntax *s,CssRange r,CssRange *color)
{
    if(color)*color=(CssRange){0};CssRange item;bool last;size_t count=0;AsterStatus status;
    while((status=css_background_next(s,&r,&item,&last))==ASTER_OK){CssRange parts[8];
        if(++count>256||!css_background_layer(s,item,last,parts))return false;if(last&&color)*color=parts[7];}
    return status==ASTER_NOT_FOUND&&count;
}
bool css_mask_layer(const CssSyntax *s,CssRange r,CssRange out[6])
{
    memset(out,0,sizeof(*out)*6);r=trim(s,r);if(r.begin==r.end)return false;
    CssRange parts[16];unsigned n=0;
    for(uint32_t at=r.begin;at<r.end;){if(n==16)return false;uint32_t end=skip(s,at,r.end);if(end<=at||end>r.end)return false;
        parts[n++]=(CssRange){at,end};at=css_space(s,end,r.end);}
    unsigned boxes=0;
    for(unsigned i=0;i<n;){CssRange value=parts[i];
        if(single(CSS_MASK_IMAGE,s,value)){if(out[0].end)return false;out[0]=value;++i;}
        else if(single(CSS_MASK_ORIGIN,s,value)){if(boxes==2)return false;out[4+boxes++]=value;++i;}
        else if(single(CSS_MASK_REPEAT,s,value)){
            if(out[3].end)return false;
            if(i+1<n&&single(CSS_MASK_REPEAT,s,(CssRange){value.begin,parts[i+1].end}))value.end=parts[++i].end;
            out[3]=value;++i;
        }else if(single(CSS_MASK_POSITION,s,value)){
            if(out[1].end)return false;unsigned end=i+1;
            while(end<n&&single(CSS_MASK_POSITION,s,parts[end]))++end;
            value.end=parts[end-1].end;if(!single(CSS_MASK_POSITION,s,value))return false;out[1]=value;i=end;
            if(i<n&&s->tokens[parts[i].begin].kind==CSS_DELIM&&css_equal(s,s->tokens[parts[i].begin].text,"/",false)){
                if(++i==n)return false;value=parts[i];if(!single(CSS_MASK_SIZE,s,value))return false;
                if(i+1<n&&single(CSS_MASK_SIZE,s,(CssRange){value.begin,parts[i+1].end}))value.end=parts[++i].end;
                out[2]=value;++i;
            }
        }else return false;
    }
    if(boxes==1)out[5]=out[4];return true;
}
bool css_mask_shorthand(const CssSyntax *s,CssRange r)
{
    CssRange item;bool last;size_t count=0;AsterStatus status;
    while((status=css_background_next(s,&r,&item,&last))==ASTER_OK){CssRange parts[6];
        if(++count>256||!css_mask_layer(s,item,parts))return false;}
    return status==ASTER_NOT_FOUND&&count;
}
