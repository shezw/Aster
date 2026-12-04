/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "tls_internal.h"
#include "mbedtls/platform_time.h"
#include "mbedtls/platform_util.h"
#include <limits.h>
#include <time.h>
static _Thread_local NetTLS *active;
NetTLS *tls_enter(NetTLS *tls)
{NetTLS *previous=active;active=tls;tls->failure=ASTER_OK;tls->error=ASTER_TLS_ERROR_NONE;return previous;}
void tls_leave(NetTLS *previous){active=previous;}
void *aster_tls_global(unsigned index){return active->state[index];}
void *aster_tls_calloc(size_t count,size_t size)
{
    if(!active)return NULL;
    if(size && count>SIZE_MAX/size){active->failure=ASTER_NOMEM;return NULL;}
    size_t bytes=count*size;void *p=aster_allocate_tagged(active->owner,bytes,active);
    if(p)memset(p,0,bytes);else active->failure=ASTER_NOMEM;
    return p;
}
void aster_tls_free(void *p)
{if(p)aster_free(((AsterAllocation *)p-1)->data.owner,p);}
int64_t aster_tls_time(int64_t *out)
{
    int64_t seconds=-1;
    if(active){AsterPlatform *p=&active->owner->config.platform;
        int64_t ms=p->wall_time_ms?p->wall_time_ms(p->context):-1;
        if(ms>=0 && ms<INT64_C(253402300800000))seconds=ms/1000;
        else{active->failure=ASTER_DENIED;active->error=ASTER_TLS_ERROR_CLOCK;}}
    if(out)*out=seconds;return seconds;
}
mbedtls_ms_time_t mbedtls_ms_time(void)
{return active?(mbedtls_ms_time_t)(aster_now_ns(active->owner)/1000000):0;}
struct tm *mbedtls_platform_gmtime_r(const mbedtls_time_t *timep,struct tm *out)
{
    if(!timep || !out || *timep<0 || *timep>=INT64_C(253402300800))return NULL;
    int64_t days=*timep/86400,remaining=*timep%86400;
    memset(out,0,sizeof(*out));out->tm_hour=(int)(remaining/3600);out->tm_min=(int)(remaining%3600/60);out->tm_sec=(int)(remaining%60);
    out->tm_wday=(int)((days+4)%7);
    /* Gregorian 400-year eras avoid OS time conversion and locale state. */
    int64_t z=days+719468,era=z/146097;unsigned doe=(unsigned)(z-era*146097);
    unsigned yoe=(doe-doe/1460+doe/36524-doe/146096)/365;
    int year=(int)(yoe+era*400);unsigned doy=doe-(365*yoe+yoe/4-yoe/100),mp=(5*doy+2)/153;
    unsigned day=doy-(153*mp+2)/5+1;int month=(int)mp+(mp<10?3:-9);year+=month<=2;
    static const unsigned before_month[]={0,31,59,90,120,151,181,212,243,273,304,334};
    bool leap=year%4==0 && (year%100!=0 || year%400==0);
    out->tm_year=year-1900;out->tm_mon=month-1;out->tm_mday=(int)day;
    out->tm_yday=(int)(before_month[month-1]+day-1+(leap && month>2));return out;
}
psa_status_t mbedtls_psa_external_get_random(mbedtls_psa_external_random_context_t *context,
                                          uint8_t *output,size_t size,size_t *written)
{
    (void)context;*written=0;if(!active)return PSA_ERROR_BAD_STATE;
    AsterPlatform *p=&active->owner->config.platform;
    AsterStatus st=p->random_bytes?p->random_bytes(p->context,output,size):ASTER_UNSUPPORTED;
    if(st!=ASTER_OK){active->failure=st;active->error=ASTER_TLS_ERROR_ENTROPY;return PSA_ERROR_INSUFFICIENT_ENTROPY;}
    *written=size;return PSA_SUCCESS;
}

int aster_tls_sni_name(const char *host)
{
    if(strchr(host,':'))return 0; /* URL parser accepts colons only in bracketed IPv6. */
    const char *p=host;
    for(unsigned part=0;part<4;++part){
        unsigned value=0,digits=0;
        while(*p>='0' && *p<='9'){value=value*10+(unsigned)(*p++-'0');if(++digits>3)return 1;}
        if(!digits || value>255)return 1;
        if(part==3)return *p!=0;
        if(*p++!='.')return 1;
    }
    return 1;
}
