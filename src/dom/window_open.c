/* Aster | Script-initiated top-level navigation | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "dom_internal.h"
#include "../resource/web_url.h"
#if ENABLE_IFRAME
#include "iframe.h"
#endif

static bool match(AsterStringView s,const char *word)
{
    if(strlen(word)!=s.length)return false;
    for(size_t i=0;i<s.length;++i)
        if(html_lower((unsigned char)s.data[i])!=(unsigned char)word[i])return false;
    return true;
}
static bool separator(unsigned char c){return html_space(c)||c==','||c=='=';}
static bool enabled(AsterStringView v)
{
    if(!v.length || match(v,"yes") || match(v,"true"))return true;
    size_t i=(v.data[0]=='+' || v.data[0]=='-')?1:0;
    while(i<v.length && v.data[i]=='0')++i;
    return i<v.length && v.data[i]>='1' && v.data[i]<='9';
}
static void parse_features(AsterStringView f,bool *noopener,bool *noreferrer)
{
    size_t i=0;
    while(i<f.length){
        while(i<f.length && separator((unsigned char)f.data[i]))++i;
        size_t start=i;
        while(i<f.length && !separator((unsigned char)f.data[i]))++i;
        AsterStringView name={f.data+start,i-start};
        while(i<f.length && html_space((unsigned char)f.data[i]))++i;
        AsterStringView value={0};
        if(i<f.length && f.data[i]=='='){
            while(i<f.length && f.data[i]!=',' && separator((unsigned char)f.data[i]))++i;
            start=i;
            while(i<f.length && !separator((unsigned char)f.data[i]))++i;
            value=(AsterStringView){f.data+start,i-start};
        }
        if(match(name,"noopener"))*noopener=enabled(value);
        if(match(name,"noreferrer"))*noreferrer=enabled(value);
    }
}

AsterStatus dom_window_open(AsterDocument *d,AsterStringView url,AsterStringView target,
                            AsterStringView features,uint32_t *id,bool *self)
{
    *id=0;*self=false;
    Aster *owner=d->owner;
    HtmlBuffer fallback={0},absolute={0};
    WebUrl base={0},result={0};
    AsterStatus st=ASTER_OK;
    if(url.length){
        st=dom_address_base(d,&fallback);
        if(st==ASTER_OK)st=web_url_parse(owner,html_string(&fallback),fallback.length,NULL,&base);
        if(st==ASTER_OK)st=web_url_parse(owner,url.data,url.length,&base,&result);
        if(st==ASTER_OK)st=web_url_read(owner,&result,WEB_HREF,&absolute);
    }
    if(!target.length)target=(AsterStringView){"_blank",6};
    const char *dest=url.length?html_string(&absolute):NULL;
    AsterTargetNavigation request={.target=target};
    parse_features(features,&request.noopener,&request.noreferrer);
    request.noopener|=request.noreferrer;
    if(st==ASTER_OK && (match(target,"_self") || match(target,"_top") || match(target,"_parent"))){
#if ENABLE_IFRAME
        if(d->host_iframe && (match(target,"_top") || match(target,"_parent"))){
            AsterStatus rst=ASTER_OK;
            if(dest && dom_iframe_route_navigation(d,dest,false,target,NULL,request.noreferrer,&rst)){
                st=rst;
            }
        } else
#endif
        {
            *self=true;
            if(dest)st=dom_address_navigate(d,dest,false,false,request.noreferrer);
        }
    }else if(st==ASTER_OK && d->window_host.open){
        bool remote=match((AsterStringView){result.scheme.data,result.scheme.length},"http") ||
                    match((AsterStringView){result.scheme.data,result.scheme.length},"https");
        bool loadable=!dest || remote || !strncmp(dest,"file:///",8) || !strcmp(dest,"about:blank");
        if(loadable){
            st=dom_navigation_source(d,dest,remote,&request.source);
            if(request.noreferrer)request.source.referrer_policy=ASTER_REFERRER_NONE;
            if(st==ASTER_OK)st=d->window_host.open(d->window_host.context,&request,id);
            if(request.noopener)*id=0;
        }
    }
    web_url_free(owner,&result);web_url_free(owner,&base);
    html_buffer_free(owner,&absolute);html_buffer_free(owner,&fallback);
    return st;
}
