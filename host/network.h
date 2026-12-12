/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_HOST_NETWORK_H
#define ASTER_HOST_NETWORK_H
#include "net.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static inline const char *host_default_env_proxy(void)
{
    const char *np = getenv("NO_PROXY");
    if (!np || !np[0]) np = getenv("no_proxy");
    if (np && strcmp(np, "*") == 0) return NULL;
    static const char *const vars[] = { "HTTPS_PROXY", "https_proxy", "HTTP_PROXY", "http_proxy" };
    for (size_t i = 0; i < sizeof(vars) / sizeof(vars[0]); ++i) {
        const char *v = getenv(vars[i]);
        if (v && strncmp(v, "http://", 7) == 0 && v[7] != '\0') return v;
    }
    return NULL;
}
static const char *host_default_ca_path(void)
{
    static const char *const candidates[] = {
        "/etc/ssl/cert.pem",
        "/etc/ssl/certs/ca-certificates.crt",
        "/etc/pki/tls/certs/ca-bundle.crt",
        "/etc/ssl/ca-bundle.pem"
    };
    const char *env = getenv("SSL_CERT_FILE");
    if (env && env[0]) {
        FILE *f = fopen(env, "rb");
        if (f) { fclose(f); return env; }
    }
    for (size_t i = 0; i < sizeof(candidates) / sizeof(candidates[0]); ++i) {
        FILE *f = fopen(candidates[i], "rb");
        if (f) { fclose(f); return candidates[i]; }
    }
    return NULL;
}
/* Development-host setup only. Firmware supplies AsterNetTransport directly. */
static AsterStatus host_network_install_ex(Aster *a,bool enabled,const char *ca_path,const char *proxy,bool proxy_bypass_loopback,AsterPosixDnsProfile dns_profile,uint64_t timeout_ms,const AsterConfig *config)
{
    if(!enabled)return ASTER_OK;
    AsterNetLimits limits;aster_net_limits_init(&limits);limits.timeout_ns=timeout_ms*UINT64_C(1000000);
    if(config->resource_limit_bytes)limits.response_bytes=config->resource_limit_bytes;
    if(config->memory_limit==SIZE_MAX){
        limits.requests=16;
        limits.header_count=128;
        limits.header_bytes=64u*1024u;
    }
    AsterPosixNetOptions options={.connect_proxy=proxy,.proxy_bypass_loopback=proxy_bypass_loopback,.dns_profile=dns_profile};
    AsterStatus status=aster_posix_network_install(a,&limits,&options);
    if(status==ASTER_OK && config->memory_limit==SIZE_MAX && aster_http_compiled())
        status=aster_http_set_idle_timeout(a,UINT64_C(15000000000));
    if(status!=ASTER_OK)return status;
    bool auto_ca=false;
    if(!ca_path && aster_tls_compiled()){
        ca_path=host_default_ca_path();
        auto_ca=true;
    }
    if(!ca_path)return status;
    FILE *file=fopen(ca_path,"rb");if(!file)return auto_ca?ASTER_OK:ASTER_IO;
    long size=-1;if(!fseek(file,0,SEEK_END))size=ftell(file);
    unsigned char *ca=NULL;size_t length=0;
    if(size<=0 || size>1048576 || fseek(file,0,SEEK_SET))status=ASTER_IO;
    else{ca=aster_allocate(a,(size_t)size);if(!ca)status=ASTER_NOMEM;else length=fread(ca,1,(size_t)size,file);}
    if(status==ASTER_OK && (ferror(file)||length!=(size_t)size))status=ASTER_IO;
    if(status==ASTER_OK){AsterTlsConfig tls={ca,length,ASTER_TLS_CA_PEM};status=aster_tls_configure(a,&tls);}
    aster_free(a,ca);fclose(file);
    return auto_ca?ASTER_OK:status;
}
static inline AsterStatus host_network_install(Aster *a,bool enabled,const char *ca_path,const char *proxy,uint64_t timeout_ms,const AsterConfig *config)
{
    return host_network_install_ex(a,enabled,ca_path,proxy,false,ASTER_POSIX_DNS_DEFAULT,timeout_ms,config);
}
#endif
