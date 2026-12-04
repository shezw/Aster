/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "ws_internal.h"
#include "../core/base64.h"
void ws_base64(const unsigned char *p,size_t n,char *out)
{
    aster_base64_encode(p,n,(uint8_t *)out);
    out[4*((n+2)/3)]=0;
}
static uint32_t rotate(uint32_t x,unsigned n){return (x<<n)|(x>>(32-n));}
void ws_accept_key(const char key[24],char out[29])
{
    /* SHA-1 is only the RFC 6455 public handshake checksum, not a security API.
     * The 24-byte base64 nonce plus the 36-byte GUID always occupies 60 bytes. */
    unsigned char bytes[128]={0},digest[20];memcpy(bytes,key,24);memcpy(bytes+24,"258EAFA5-E914-47DA-95CA-C5AB0DC85B11",36);
    bytes[60]=128;bytes[126]=1;bytes[127]=224;
    uint32_t h[5]={0x67452301,0xefcdab89,0x98badcfe,0x10325476,0xc3d2e1f0};
    for(size_t block=0;block<2;++block){
        uint32_t w[16],a=h[0],b=h[1],c=h[2],d=h[3],e=h[4];
        for(unsigned t=0;t<80;++t){
            if(t<16){const unsigned char *p=bytes+block*64+t*4;w[t]=((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3];}
            else w[t&15]=rotate(w[(t-3)&15]^w[(t-8)&15]^w[(t-14)&15]^w[t&15],1);
            uint32_t f,k;if(t<20){f=(b&c)|(~b&d);k=0x5a827999;}else if(t<40){f=b^c^d;k=0x6ed9eba1;}
            else if(t<60){f=(b&c)|(b&d)|(c&d);k=0x8f1bbcdc;}else{f=b^c^d;k=0xca62c1d6;}
            uint32_t v=rotate(a,5)+f+e+k+w[t&15];e=d;d=c;c=rotate(b,30);b=a;a=v;
        }
        h[0]+=a;h[1]+=b;h[2]+=c;h[3]+=d;h[4]+=e;
    }
    for(unsigned i=0;i<20;++i)digest[i]=(unsigned char)(h[i/4]>>(24-8*(i%4)));
    ws_base64(digest,20,out);
}
bool ws_utf8(WSUTF8 *s,const void *data,size_t length,bool final)
{
    const unsigned char *p=data;
    for(size_t i=0;i<length;++i){unsigned c=p[i];
        if(s->remaining){if(c<128 || c>191)return false;s->value=(s->value<<6)|(c&63);
            if(!--s->remaining && (s->value<s->minimum || s->value>0x10ffff || (s->value>=0xd800 && s->value<=0xdfff)))return false;}
        else if(c<128)continue;
        else if(c>=194 && c<=223){s->remaining=1;s->value=c&31;s->minimum=128;}
        else if(c>=224 && c<=239){s->remaining=2;s->value=c&15;s->minimum=2048;}
        else if(c>=240 && c<=244){s->remaining=3;s->value=c&7;s->minimum=65536;}
        else return false;
    }
    return !final || !s->remaining;
}
bool ws_token(const char *p)
{
    if(!p || !*p)return false;
    for(;*p;++p){unsigned char c=(unsigned char)*p;if((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||strchr("!#$%&'*+-.^_`|~",c))continue;return false;}
    return true;
}
