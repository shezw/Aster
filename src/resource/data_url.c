/* Aster | A S T E R | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "data_url.h"
#include "../core/internal.h"
#include "../core/base64.h"
#include "web_url.h"

/* Absolute data URLs do not depend on their caller's base URL. Strip the
 * URL parser's tab/newline characters before interpreting the data payload. */
static bool url_newline(unsigned char c)
{return c=='\t' || c=='\r' || c=='\n';}

AsterStatus web_data_url_name(Aster *a,AsterStringView input,HtmlBuffer *out)
{
    size_t i=0,end=input.length;
    while(i<end && (unsigned char)input.data[i]<=32)++i;
    const char scheme[]="data:";
    for(size_t n=0;n<sizeof(scheme)-1;++n){
        while(i<end && url_newline((unsigned char)input.data[i]))++i;
        if(i==end || html_lower((unsigned char)input.data[i++])!=(unsigned char)scheme[n])return ASTER_NOT_FOUND;
    }
    while(end>i && (unsigned char)input.data[end-1]<=32)--end;
    while(i<end && url_newline((unsigned char)input.data[i]))++i;
    /* Opaque ASCII paths need no component escaping. Hierarchical forms,
     * query, fragment and non-ASCII bytes use the ordinary URL serializer. */
    for(size_t n=i;n<end;++n){
        unsigned char c=(unsigned char)input.data[n];
        if((c<32 && !url_newline(c)) || c>=127 || c=='?' || c=='#' || (n==i && c=='/')){
            WebUrl url={0};
            AsterStatus st=web_url_parse(a,input.data,input.length,NULL,&url);
            if(st==ASTER_OK)st=web_url_read(a,&url,WEB_HREF,out);
            web_url_free(a,&url);return st;
        }
    }
    if(!html_buffer_append(a,out,scheme,5))return ASTER_NOMEM;
    while(i<end){
        size_t start=i;
        while(i<end && !url_newline((unsigned char)input.data[i]))++i;
        if(!html_buffer_append(a,out,input.data+start,i-start))return ASTER_NOMEM;
        while(i<end && url_newline((unsigned char)input.data[i]))++i;
    }
    return ASTER_OK;
}

static bool ascii_equal(const char *start,const char *end,const char *match)
{
    while(start<end && *match && html_lower((unsigned char)*start)==(unsigned char)*match){++start;++match;}
    return start==end && !*match;
}
bool web_mime_is(AsterStringView type,const char *literal)
{
    return type.data && ascii_equal(type.data,type.data+type.length,literal);
}
static int hex(unsigned char c)
{
    if(c>='0' && c<='9')return c-'0';
    c=html_lower(c);
    return c>='a' && c<='f'?c-'a'+10:-1;
}
/* Percent-decode first, then apply forgiving-base64. The size pass keeps an
 * oversized or malformed URL from reserving a second, input-sized buffer. */
static AsterStatus payload(const char *p,const char *end,bool base64,size_t limit,
                           unsigned char *out,size_t *length)
{
    size_t used=0;
    AsterBase64Decoder decoder={0};
    while(p<end){
        unsigned char c=(unsigned char)*p++;
        if(c=='%' && end-p>=2){
            int hi=hex((unsigned char)p[0]),lo=hex((unsigned char)p[1]);
            if(hi>=0 && lo>=0){c=(unsigned char)((hi<<4)|lo);p+=2;}
        }
        if(base64){
            int byte=aster_base64_feed(&decoder,c);
            if(byte==ASTER_BASE64_INVALID)return ASTER_CORRUPT;
            if(byte==ASTER_BASE64_PENDING)continue;
            c=(unsigned char)byte;
        }
        if(used==limit)return ASTER_LIMIT;
        if(out)out[used]=c;
        ++used;
    }
    if(base64 && !aster_base64_finished(&decoder))return ASTER_CORRUPT;
    *length=used;
    return ASTER_OK;
}

/* Consumers compare the MIME essence. Parameters do not change the type or subtype. */
static bool token_char(unsigned char c)
{
    return html_alpha(c) || (c>='0' && c<='9') ||
           (c && strchr("!#$%&'*+-.^_`|~",c)!=NULL);
}
AsterStringView web_mime_essence(const char *text,size_t length)
{
    if(!text)return (AsterStringView){0};
    const char *limit=text+length;
    while(text<limit && html_space((unsigned char)*text))++text;
    const char *p=text;
    while(p<limit && token_char((unsigned char)*p))++p;
    if(p==text || p==limit || *p!='/')return (AsterStringView){0};
    const char *subtype=++p;
    while(p<limit && token_char((unsigned char)*p))++p;
    if(p==subtype)return (AsterStringView){0};
    const char *end=p;
    while(p<limit && html_space((unsigned char)*p))++p;
    if(p<limit && *p!=';')return (AsterStringView){0};
    return (AsterStringView){text,(size_t)(end-text)};
}
AsterStatus web_data_url_decode(Aster *a,const char *url,HtmlBuffer *out,AsterStringView *type)
{
    const char *start=url+5,*end=start+strcspn(start,"#");
    const char *comma=memchr(start,',',(size_t)(end-start));
    if(!comma)return ASTER_CORRUPT;
    const char *mime_end=comma;
    while(start<mime_end && html_space((unsigned char)*start))++start;
    while(mime_end>start && html_space((unsigned char)mime_end[-1]))--mime_end;
    bool base64=false;
    if(mime_end-start>=7 && ascii_equal(mime_end-6,mime_end,"base64")){
        const char *flag=mime_end-6;
        while(flag>start && flag[-1]==' ')--flag;
        if(flag>start && flag[-1]==';'){base64=true;mime_end=flag-1;}
    }
    *type=web_mime_essence(start,(size_t)(mime_end-start));
    if(!type->length)*type=(AsterStringView){"text/plain",10};
    size_t size=0;
    AsterStatus status=payload(comma+1,end,base64,a->config.resource_limit_bytes,NULL,&size);
    if(status!=ASTER_OK || !size)return status;
    if(size==SIZE_MAX)return ASTER_LIMIT;
    unsigned char *bytes=aster_allocate(a,size+1);
    if(!bytes)return ASTER_NOMEM;
    status=payload(comma+1,end,base64,size,bytes,&size);
    if(status==ASTER_OK){
        bytes[size]=0;
        *out=(HtmlBuffer){(char *)bytes,size,size+1};
    }else aster_free(a,bytes);
    return status;
}
