/* Aster | URL host parsing and canonical IP address serialization | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "web_url.h"
#include <stdio.h>

static int digit(char c)
{
    if(c>='0' && c<='9')return c-'0';
    c=(char)html_lower((unsigned char)c);
    return c>='a' && c<='f'?10+c-'a':-1;
}

static bool forbidden(unsigned c)
{
    return !c || c==9 || c==10 || c==13 || c==' ' || c=='#' || c=='/' ||
        c==':' || c=='<' || c=='>' || c=='?' || c=='@' || c=='[' ||
        c=='\\' || c==']' || c=='^' || c=='|';
}

/* The URL IPv4 number syntax allows octal, hexadecimal and a multi-byte last part. */
static bool ipv4_number(const char *s,size_t n,uint64_t *value)
{
    if(!n)return false;
    unsigned radix=10;
    if(n>=2 && s[0]=='0'){
        if(s[1]=='x' || s[1]=='X'){radix=16;s+=2;n-=2;}
        else {radix=8;++s;--n;}
    }
    uint64_t v=0;
    for(size_t i=0;i<n;++i){
        int d=digit(s[i]);
        if(d<0 || (unsigned)d>=radix)return false;
        if(v<=UINT32_MAX)v=v*radix+(unsigned)d;
    }
    *value=v;
    return true;
}

static bool ends_in_number(const char *s,size_t n)
{
    if(n && s[n-1]=='.')--n;
    size_t i=n;
    while(i && s[i-1]!='.')--i;
    if(i==n)return false;
    uint64_t value;
    if(ipv4_number(s+i,n-i,&value))return true;
    while(i<n && html_digit((unsigned char)s[i]))++i;
    return i==n;
}

static AsterStatus ipv4(Aster *a,const char *s,size_t n,HtmlBuffer *out)
{
    uint64_t address=0;
    if(n && s[n-1]=='.')--n;
    size_t begin=0;
    for(unsigned part=0;part<4;++part){
        size_t end=begin;
        while(end<n && s[end]!='.')++end;
        uint64_t value;
        if(!ipv4_number(s+begin,end-begin,&value))return ASTER_INVALID;
        if(end==n){
            if(value>=(UINT64_C(1)<<(8*(4-part))))return ASTER_INVALID;
            address+=value;
            char buf[16];
            int count=snprintf(buf,sizeof(buf),"%u.%u.%u.%u",(unsigned)(address>>24),
                (unsigned)(address>>16)&255,(unsigned)(address>>8)&255,(unsigned)address&255);
            return html_buffer_append(a,out,buf,(size_t)count)?ASTER_OK:ASTER_NOMEM;
        }
        if(value>255)return ASTER_INVALID;
        address+=value<<(24-8*part);
        begin=end+1;
    }
    return ASTER_INVALID;
}

static bool ipv6_tail(const char *s,size_t n,uint16_t words[2])
{
    unsigned bytes[4]={0};
    for(unsigned b=0;b<4;++b){
        if(!n || !html_digit((unsigned char)*s))return false;
        bool zero=*s=='0';
        size_t count=0;
        while(n && html_digit((unsigned char)*s)){
            if((count && zero) || ++count>3)return false;
            bytes[b]=bytes[b]*10+(unsigned)(*s++-'0');--n;
        }
        if(bytes[b]>255)return false;
        if(b<3){if(!n || *s++!='.')return false;--n;}
    }
    words[0]=(uint16_t)((bytes[0]<<8)|bytes[1]);
    words[1]=(uint16_t)((bytes[2]<<8)|bytes[3]);
    return !n;
}

static AsterStatus ipv6(Aster *a,const char *s,size_t n,HtmlBuffer *out)
{
    uint16_t words[8]={0};size_t count=0,gap=SIZE_MAX,pos=0;
    if(n>=2 && s[0]==':' && s[1]==':'){gap=0;pos=2;}
    while(pos<n){
        if(count==8)return ASTER_INVALID;
        size_t start=pos;
        while(pos<n && s[pos]!=':' && s[pos]!='.')++pos;
        if(pos<n && s[pos]=='.'){
            if(count>6 || !ipv6_tail(s+start,n-start,words+count))return ASTER_INVALID;
            count+=2;break;
        }
        if(pos==start || pos-start>4)return ASTER_INVALID;
        unsigned v=0;
        for(size_t i=start;i<pos;++i){int d=digit(s[i]);if(d<0)return ASTER_INVALID;v=16*v+(unsigned)d;}
        words[count++]=(uint16_t)v;
        if(pos==n)break;
        ++pos;
        if(pos==n)return ASTER_INVALID;
        if(s[pos]==':'){if(gap!=SIZE_MAX)return ASTER_INVALID;gap=count;++pos;}
    }
    if(gap!=SIZE_MAX){
        if(count>=8)return ASTER_INVALID;
        memmove(words+gap+8-count,words+gap,(count-gap)*sizeof(*words));
        memset(words+gap,0,(8-count)*sizeof(*words));
    }else if(count!=8)return ASTER_INVALID;
    size_t best=8,run=1;
    for(size_t i=0;i<8;){
        if(words[i]){++i;continue;}
        size_t start=i;
        while(i<8 && !words[i])++i;
        if(i-start>run){best=start;run=i-start;}
    }
    char buf[42];size_t used=0;buf[used++]='[';
    for(size_t i=0;i<8;){
        if(i==best){buf[used++]=':';buf[used++]=':';i+=run;continue;}
        if(i && buf[used-1]!=':')buf[used++]=':';
        used+=(size_t)snprintf(buf+used,sizeof(buf)-used,"%x",(unsigned)words[i++]);
    }
    buf[used++]=']';
    return html_buffer_append(a,out,buf,used)?ASTER_OK:ASTER_NOMEM;
}

AsterStatus web_url_host(Aster *a,const char *s,size_t n,bool special,HtmlBuffer *out)
{
    if(n && s[0]=='['){
        if(n<2 || s[n-1]!=']')return ASTER_INVALID;
        return ipv6(a,s+1,n-2,out);
    }
    if(!special){
        const char hex[]="0123456789ABCDEF";
        for(size_t i=0;i<n;++i){
            unsigned c=(unsigned char)s[i];
            if(forbidden(c))return ASTER_INVALID;
            char encoded[3]={'%',hex[c>>4],hex[c&15]};
            bool escape=c<32 || c>=127;
            if(!html_buffer_append(a,out,escape?encoded:s+i,escape?3:1))return ASTER_NOMEM;
        }
        return ASTER_OK;
    }
    HtmlBuffer decoded={0},domain={0};AsterStatus st=ASTER_OK;
    for(size_t i=0;i<n;++i){
        unsigned c=(unsigned char)s[i];
        if(c=='%' && i+2<n && digit(s[i+1])>=0 && digit(s[i+2])>=0){
            c=(unsigned)(digit(s[i+1])*16+digit(s[i+2]));i+=2;
        }
        char byte=(char)c;
        if(!html_buffer_append(a,&decoded,&byte,1)){st=ASTER_NOMEM;break;}
    }
    if(st==ASTER_OK)st=web_url_domain_ascii(a,html_string(&decoded),decoded.length,&domain);
    if(st==ASTER_OK){
        if(ends_in_number(html_string(&domain),domain.length))st=ipv4(a,domain.data,domain.length,out);
        else {html_buffer_free(a,out);*out=domain;domain=(HtmlBuffer){0};}
    }
    html_buffer_free(a,&decoded);html_buffer_free(a,&domain);
    return st;
}
