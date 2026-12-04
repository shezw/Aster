/* Aster | International domain mapping, NFC and RFC 3492 encoding | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "web_url.h"
#include "cutils.h"
#include "libunicode.h"
#include <limits.h>
#include "web_url_idna.inc"
#include "web_url_props.inc"

static void *resize(void *owner,void *p,size_t n){return aster_reallocate(owner,p,n);}

static bool scalar(const unsigned char *p,size_t remaining,uint32_t *cp,size_t *length)
{
    unsigned lead=*p;
    if(lead<128){*cp=lead;*length=1;return true;}
    unsigned n=lead>=0xf0?4:lead>=0xe0?3:2;
    if(lead<0xc2 || lead>0xf4 || remaining<n)return false;
    unsigned value=lead&((1u<<(7-n))-1);
    for(unsigned i=1;i<n;++i){
        if((p[i]&0xc0)!=0x80)return false;
        value=(value<<6)|(p[i]&63);
    }
    if((n==3 && value<0x800) || (n==4 && value<0x10000) ||
       (value>=0xd800 && value<=0xdfff) || value>0x10ffff)return false;
    *cp=value;*length=n;return true;
}

static int32_t mapping(uint32_t cp)
{
    size_t lo=0,hi=sizeof(domain_rules)/sizeof(domain_rules[0]);
    while(lo+1<hi){
        size_t mid=lo+(hi-lo)/2;
        if(domain_rules[mid].start>cp)hi=mid;else lo=mid;
    }
    return domain_rules[lo].action;
}
static bool forbidden_ascii(uint32_t c)
{
    return c<=32 || c==127 || strchr("#%/:<>?@[\\]^|",(int)c)!=NULL;
}

static AsterStatus map_domain(Aster *a,HtmlBuffer *out,const char *s,size_t n)
{
    for(size_t i=0;i<n;){
        uint32_t cp;size_t used;
        if(!scalar((const unsigned char *)s+i,n-i,&cp,&used))return ASTER_INVALID;
        i+=used;
        int32_t rule=mapping(cp);
        if(rule==-0x200000)return ASTER_INVALID;
        if(rule==-0x200001)continue;
        const uint32_t *values=&cp;size_t length=1;
        if(rule>=0x200000){
            values=domain_sequences+(rule-0x200000);
            length=*values++;
        }else cp=(uint32_t)((int32_t)cp+rule);
        if(!html_buffer_append(a,out,(const char *)values,length*sizeof(*values)))return ASTER_NOMEM;
    }
    return ASTER_OK;
}

static unsigned bias_for(uint64_t delta,size_t points,bool first)
{
    delta/=first?700:2;
    delta+=delta/points;
    unsigned k=0;
    while(delta>455){delta/=35;k+=36;}
    return k+(unsigned)(36*delta/(delta+38));
}
static bool emit_digit(Aster *a,HtmlBuffer *out,unsigned value)
{
    char c=(char)(value<26?'a'+value:'0'+value-26);
    return html_buffer_append(a,out,&c,1);
}
enum { DIR_L, DIR_R, DIR_AL, DIR_EN, DIR_AN, DIR_ES, DIR_CS, DIR_ET, DIR_ON, DIR_BN, DIR_NSM };
enum { JOIN_U, JOIN_L, JOIN_R, JOIN_D, JOIN_T };
typedef struct { bool has_rtl,all_labels_valid; } BidiDomain;
static unsigned properties(uint32_t cp)
{
    size_t lo=0,hi=sizeof(domain_properties)/sizeof(*domain_properties);
    while(lo+1<hi){
        size_t mid=lo+(hi-lo)/2;
        if((domain_properties[mid]>>9)>cp)hi=mid;else lo=mid;
    }
    return domain_properties[lo]&511;
}
static bool joiner_valid(const uint32_t *c,size_t n,size_t i)
{
    if(i && (properties(c[i-1])&32))return true; /* Virama */
    if(c[i]==0x200d)return false;
    size_t left=i,right=i+1;
    while(left && (properties(c[left-1])>>6)==JOIN_T)--left;
    while(right<n && (properties(c[right])>>6)==JOIN_T)++right;
    if(!left || right==n)return false;
    unsigned a=properties(c[left-1])>>6,b=properties(c[right])>>6;
    return (a==JOIN_L || a==JOIN_D) && (b==JOIN_R || b==JOIN_D);
}
static bool validate(const uint32_t *c,size_t n,BidiDomain *domain)
{
    if(!n)return true;
    unsigned first=properties(c[0]);
    if(first&16)return false; /* Leading combining mark */
    bool rtl=(first&15)==DIR_R || (first&15)==DIR_AL;
    bool bidi_ok=rtl || (first&15)==DIR_L;
    unsigned last=first&15;bool arabic=false,european=false;
    for(size_t i=0;i<n;++i){
        if(mapping(c[i])!=0 || c[i]=='.' || (c[i]<128 && forbidden_ascii(c[i])))return false;
        if((c[i]==0x200c || c[i]==0x200d) && !joiner_valid(c,n,i))return false;
        unsigned d=properties(c[i])&15;
        if(d==DIR_R || d==DIR_AL || d==DIR_AN)domain->has_rtl=true;
        if(d==DIR_AN)arabic=true;
        if(d==DIR_EN)european=true;
        if(d!=DIR_NSM)last=d;
        if(d>DIR_NSM || (rtl?d==DIR_L:(d==DIR_R || d==DIR_AL || d==DIR_AN)))bidi_ok=false;
    }
    if(rtl)bidi_ok=bidi_ok && !(arabic && european) && (last==DIR_R || last==DIR_AL || last==DIR_EN || last==DIR_AN);
    else bidi_ok=bidi_ok && (last==DIR_L || last==DIR_EN);
    if(!bidi_ok)domain->all_labels_valid=false;
    return true;
}
static unsigned puny_digit(uint32_t c)
{
    if(c>='a' && c<='z')return c-'a';
    return c>='0' && c<='9'?26+c-'0':36;
}
static AsterStatus ace_label(Aster *a,const uint32_t *s,size_t n,BidiDomain *domain)
{
    if(!n || n>SIZE_MAX/sizeof(uint32_t))return ASTER_INVALID;
    uint32_t *decoded=aster_allocate(a,n*sizeof(*decoded));if(!decoded)return ASTER_NOMEM;
    size_t basic=0;
    for(size_t k=0;k<n;++k){
        if(s[k]>=128){aster_free(a,decoded);return ASTER_INVALID;}
        if(s[k]=='-')basic=k;
    }
    memcpy(decoded,s,basic*sizeof(*decoded));
    size_t used=basic,offset=basic?basic+1:0;
    uint64_t index=0;uint32_t cp=128;unsigned bias=72;
    AsterStatus st=ASTER_INVALID;
    while(offset<n){
        uint64_t old=index,w=1;
        for(unsigned k=36;;k+=36){
            if(offset==n)goto done;
            unsigned d=puny_digit(s[offset++]);
            if(d>=36 || (d && w>(UINT64_MAX-index)/d))goto done;
            index+=d*w;
            unsigned t=k<=bias?1:k-bias>=26?26:k-bias;
            if(d<t)break;
            if(w>UINT64_MAX/(36-t))goto done;
            w*=36-t;
        }
        if(index-old>UINT32_MAX || index/(used+1)>0x10ffffu-cp)goto done;
        bias=bias_for(index-old,used+1,old==0);
        cp+=(uint32_t)(index/(used+1));index%=used+1;
        if(cp>=0xd800 && cp<=0xdfff)goto done;
        memmove(decoded+index+1,decoded+index,(used-(size_t)index)*sizeof(*decoded));
        decoded[index++]=cp;++used;
    }
    if(used==basic || used>(size_t)INT_MAX || !validate(decoded,used,domain))goto done;
    uint32_t *normalized=NULL;
    int length=unicode_normalize(&normalized,decoded,(int)used,UNICODE_NFC,a,resize);
    if(length<0)st=ASTER_NOMEM;
    else if((size_t)length==used && !memcmp(normalized,decoded,used*sizeof(*decoded)))st=ASTER_OK;
    aster_free(a,normalized);
done:
    aster_free(a,decoded);return st;
}
static AsterStatus label(Aster *a,HtmlBuffer *out,const uint32_t *cp,size_t n)
{
    size_t basic=0;
    for(size_t i=0;i<n;++i){
        if(cp[i]<128){
            if(forbidden_ascii(cp[i]))return ASTER_INVALID;
            ++basic;
        }
    }
    if(basic<n && !html_buffer_append(a,out,"xn--",4))return ASTER_NOMEM;
    for(size_t i=0;i<n;++i)if(cp[i]<128){
        char c=(char)cp[i];
        if(!html_buffer_append(a,out,&c,1))return ASTER_NOMEM;
    }
    if(n==basic)return ASTER_OK;
    if(basic && !html_buffer_append(a,out,"-",1))return ASTER_NOMEM;
    size_t done=basic;
    unsigned next=128,bias=72;
    uint64_t delta=0;
    while(done<n){
        unsigned smallest=UINT_MAX;
        for(size_t i=0;i<n;++i)if(cp[i]>=next && cp[i]<smallest)smallest=cp[i];
        delta+=(uint64_t)(smallest-next)*(done+1);
        next=smallest;
        for(size_t i=0;i<n;++i){
            if(cp[i]<next)++delta;
            if(cp[i]!=next)continue;
            uint64_t q=delta;
            for(unsigned k=36;;k+=36){
                unsigned t=k<=bias?1:(k-bias>=26?26:k-bias);
                if(q<t)break;
                if(!emit_digit(a,out,t+(unsigned)((q-t)%(36-t))))return ASTER_NOMEM;
                q=(q-t)/(36-t);
            }
            if(!emit_digit(a,out,(unsigned)q))return ASTER_NOMEM;
            bias=bias_for(delta,done+1,done==basic);
            delta=0;++done;
        }
        ++next;++delta;
    }
    return ASTER_OK;
}

AsterStatus web_url_domain_ascii(Aster *a,const char *s,size_t n,HtmlBuffer *out)
{
    size_t i=0;
    while(i<n && (unsigned char)s[i]<128)++i;
    if(i==n){
        if(n && !html_buffer_append(a,out,s,n))return ASTER_NOMEM;
        for(i=0;i<n;++i){
            if(forbidden_ascii((unsigned char)out->data[i]))return ASTER_INVALID;
            out->data[i]=(char)html_lower((unsigned char)out->data[i]);
        }
        return ASTER_OK;
    }
    HtmlBuffer mapped={0};
    AsterStatus st=map_domain(a,&mapped,s,n);
    uint32_t *normalized=NULL;
    if(st==ASTER_OK){
        size_t count=mapped.length/sizeof(uint32_t);
        if(!count)st=ASTER_INVALID;
        else if(count>(size_t)INT_MAX)st=ASTER_NOMEM;
        else{
            int length=unicode_normalize(&normalized,(const uint32_t *)(const void *)mapped.data,
                (int)count,UNICODE_NFC,a,resize);
            if(length<0)st=ASTER_NOMEM;
            BidiDomain bidi={.all_labels_valid=true};
            for(int start=0,end=0;st==ASTER_OK && end<=length;++end)if(end==length || normalized[end]=='.'){
                const uint32_t *run=normalized+start;size_t size=(size_t)(end-start);
                if(size>=4 && run[0]=='x' && run[1]=='n' && run[2]=='-' && run[3]=='-')
                    st=ace_label(a,run+4,size-4,&bidi);
                else if(!validate(run,size,&bidi))st=ASTER_INVALID;
                if(st==ASTER_OK)st=label(a,out,run,size);
                if(st!=ASTER_OK)break;
                if(end!=length && !html_buffer_append(a,out,".",1)){st=ASTER_NOMEM;break;}
                start=end+1;
            }
            if(st==ASTER_OK && bidi.has_rtl && !bidi.all_labels_valid)st=ASTER_INVALID;
        }
    }
    aster_free(a,normalized);html_buffer_free(a,&mapped);
    return st;
}
