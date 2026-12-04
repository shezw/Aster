/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_HOST_NETWORK_H
#define ASTER_HOST_NETWORK_H
#include "net.h"
#include <stdio.h>
/* Development-host setup only. Firmware supplies AsterNetTransport directly. */
static AsterStatus host_network_install(Aster *a,bool enabled,const char *ca_path,const char *proxy,uint64_t timeout_ms,const AsterConfig *config)
{
    if(!enabled)return ASTER_OK;
    AsterNetLimits limits;aster_net_limits_init(&limits);limits.timeout_ns=timeout_ms*UINT64_C(1000000);
    if(config->resource_limit_bytes)limits.response_bytes=config->resource_limit_bytes;
    if(config->memory_limit==SIZE_MAX){
        limits.header_count=128;
        limits.header_bytes=64u*1024u;
    }
    AsterPosixNetOptions options={.connect_proxy=proxy};
    AsterStatus status=aster_posix_network_install(a,&limits,&options);
    if(status==ASTER_OK && config->memory_limit==SIZE_MAX && aster_http_compiled())
        status=aster_http_set_idle_timeout(a,UINT64_C(15000000000));
    if(status!=ASTER_OK || !ca_path)return status;
    FILE *file=fopen(ca_path,"rb");if(!file)return ASTER_IO;
    long size=-1;if(!fseek(file,0,SEEK_END))size=ftell(file);
    unsigned char *ca=NULL;size_t length=0;
    if(size<=0 || size>262144 || fseek(file,0,SEEK_SET))status=ASTER_IO;
    else{ca=aster_allocate(a,(size_t)size);if(!ca)status=ASTER_NOMEM;else length=fread(ca,1,(size_t)size,file);}
    if(status==ASTER_OK && (ferror(file)||length!=(size_t)size))status=ASTER_IO;
    if(status==ASTER_OK){AsterTlsConfig tls={ca,length,ASTER_TLS_CA_PEM};status=aster_tls_configure(a,&tls);}
    aster_free(a,ca);fclose(file);return status;
}
#endif
