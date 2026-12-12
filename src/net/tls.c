/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "tls_internal.h"
#include "mbedtls/platform_util.h"

void net_tls_destroy(NetTLS *tls)
{
    if(!tls)return;
    Aster *a=tls->owner;NetTLS *previous=tls_enter(tls);
    mbedtls_ssl_config_free(&tls->config);mbedtls_x509_crt_free(&tls->ca);
    if(tls->psa_initialized)mbedtls_psa_crypto_free();
    tls_leave(previous);
    aster_free(a,tls->state[0]);aster_free(a,tls->state[1]);aster_free(a,tls);
}
AsterStatus aster_tls_configure(Aster *a,const AsterTlsConfig *config)
{
    if(!a || !config || !config->ca_data || !config->ca_length)return ASTER_INVALID;
    if(a->closed)return ASTER_CLOSED;
    if(!a->config.policy.network)return ASTER_DENIED;
    NetSystem *s=a->network;if(!s)return ASTER_UNSUPPORTED;
    if(s->in_hook || s->stats.requests)return ASTER_BUSY;
    if(!a->config.platform.random_bytes || !a->config.platform.wall_time_ms)return ASTER_UNSUPPORTED;
    if(config->ca_length>1048576)return ASTER_LIMIT;
    if(config->format!=ASTER_TLS_CA_DER && config->format!=ASTER_TLS_CA_PEM)return ASTER_INVALID;
    NetTLS *tls=aster_allocate(a,sizeof(*tls));if(!tls)return ASTER_NOMEM;
    *tls=(NetTLS){.owner=a};
    net_enter(s);NetTLS *previous=tls_enter(tls);AsterStatus status=ASTER_OK;
    tls->state[0]=aster_tls_calloc(1,aster_tls_psa_state_size());tls->state[1]=aster_tls_calloc(1,aster_tls_slots_state_size());
    if(!tls->state[0] || !tls->state[1])status=ASTER_NOMEM;
    if(status==ASTER_OK){
        aster_tls_psa_state_init();tls->psa_initialized=true;
        if(psa_crypto_init()!=PSA_SUCCESS)status=tls->failure!=ASTER_OK?tls->failure:ASTER_IO;
    }
    if(status==ASTER_OK && aster_tls_time(NULL)<0)status=ASTER_DENIED;
    if(status==ASTER_OK){
        int result;
        if(config->format==ASTER_TLS_CA_PEM){
            unsigned char *pem=aster_tls_calloc(config->ca_length+1,1);
            if(!pem)result=MBEDTLS_ERR_X509_ALLOC_FAILED;
            else{memcpy(pem,config->ca_data,config->ca_length);result=mbedtls_x509_crt_parse(&tls->ca,pem,config->ca_length+1);aster_tls_free(pem);}
            if(result<0 || !tls->ca.raw.len)status=tls->failure!=ASTER_OK?tls->failure:ASTER_CORRUPT;
        }else{
            result=mbedtls_x509_crt_parse_der(&tls->ca,config->ca_data,config->ca_length);
            if(result!=0)status=tls->failure!=ASTER_OK?tls->failure:ASTER_CORRUPT;
        }
    }
    if(status==ASTER_OK){
        int result=mbedtls_ssl_config_defaults(&tls->config,MBEDTLS_SSL_IS_CLIENT,MBEDTLS_SSL_TRANSPORT_STREAM,MBEDTLS_SSL_PRESET_DEFAULT);
        if(result)status=tls->failure!=ASTER_OK?tls->failure:ASTER_IO;
        else{
            mbedtls_ssl_conf_authmode(&tls->config,MBEDTLS_SSL_VERIFY_REQUIRED);
            mbedtls_ssl_conf_ca_chain(&tls->config,&tls->ca,NULL);
            mbedtls_ssl_conf_min_tls_version(&tls->config,MBEDTLS_SSL_VERSION_TLS1_2);
            mbedtls_ssl_conf_max_tls_version(&tls->config,MBEDTLS_SSL_VERSION_TLS1_3);
        }
    }
    tls_leave(previous);
    if(a->closed)status=ASTER_CLOSED;
    if(status!=ASTER_OK)net_tls_destroy(tls);
    else{
#if HTTP_ENABLE
        http_idle_clear(s);
#endif
        NetTLS *old=s->tls;s->tls=tls;net_tls_destroy(old);
    }
    net_leave(s);return status;
}
static int send_bytes(void *context,const unsigned char *data,size_t length)
{
    NetTLSConnection *c=context;size_t count=0;
    AsterStatus st=c->system->transport.write(c->system->transport.context,c->transport,data,length,&count);
    if(st==ASTER_BUSY)return MBEDTLS_ERR_SSL_WANT_WRITE;
    if(st==ASTER_OK && count && count<=length)return (int)count;
    c->tls->failure=st==ASTER_OK?ASTER_IO:st;c->tls->error=ASTER_TLS_ERROR_TRANSPORT;return MBEDTLS_ERR_SSL_INTERNAL_ERROR;
}
static int receive_bytes(void *context,unsigned char *data,size_t capacity)
{
    NetTLSConnection *c=context;size_t count=0;
    AsterStatus st=c->system->transport.read(c->system->transport.context,c->transport,data,capacity,&count);
    if(st==ASTER_BUSY)return MBEDTLS_ERR_SSL_WANT_READ;
    /* A raw EOF is not an authenticated TLS close_notify. */
    if(st==ASTER_EOF){c->tls->failure=ASTER_IO;c->tls->error=ASTER_TLS_ERROR_TRANSPORT;return MBEDTLS_ERR_SSL_CONN_EOF;}
    if(st==ASTER_OK && count && count<=capacity)return (int)count;
    c->tls->failure=st==ASTER_OK?ASTER_IO:st;c->tls->error=ASTER_TLS_ERROR_TRANSPORT;return MBEDTLS_ERR_SSL_INTERNAL_ERROR;
}
static AsterStatus result_status(NetTLSConnection *c,int result,AsterTlsError *error)
{
    NetTLS *tls=c->tls;*error=ASTER_TLS_ERROR_NONE;
    if(tls->failure!=ASTER_OK){*error=tls->error;return tls->failure;}
    if(result>=0)return ASTER_OK;
    if(result==MBEDTLS_ERR_SSL_WANT_READ || result==MBEDTLS_ERR_SSL_WANT_WRITE || result==MBEDTLS_ERR_SSL_CRYPTO_IN_PROGRESS)return ASTER_BUSY;
    if(result==MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY)return ASTER_EOF;
    uint32_t flags=mbedtls_ssl_get_verify_result(&c->ssl);
    if((flags && flags!=UINT32_MAX) || result==MBEDTLS_ERR_X509_CERT_VERIFY_FAILED){*error=ASTER_TLS_ERROR_CERTIFICATE;return ASTER_DENIED;}
    *error=ASTER_TLS_ERROR_PROTOCOL;return ASTER_IO;
}
AsterStatus net_tls_connect(NetSystem *s,void *transport,const char *host,NetTLSConnection **out,AsterTlsError *error)
{
    *out=NULL;if(!s->tls)return ASTER_DENIED;
    NetTLS *tls=s->tls;NetTLS *previous=tls_enter(tls);
    NetTLSConnection *c=aster_tls_calloc(1,sizeof(*c));AsterStatus status=ASTER_NOMEM;
    if(c){
        c->tls=tls;c->system=s;c->transport=transport;mbedtls_ssl_init(&c->ssl);
        int result=mbedtls_ssl_setup(&c->ssl,&tls->config);
        if(!result)result=mbedtls_ssl_set_hostname(&c->ssl,host);
        status=result_status(c,result,error);
        if(status==ASTER_OK){mbedtls_ssl_set_bio(&c->ssl,c,send_bytes,receive_bytes,NULL);*out=c;}
        else{mbedtls_ssl_free(&c->ssl);aster_tls_free(c);}
    }
    tls_leave(previous);return status;
}
AsterStatus net_tls_handshake(NetTLSConnection *c,AsterTlsError *error)
{
    NetTLS *previous=tls_enter(c->tls);
    uint64_t started=aster_now_ns(c->system->owner);
    AsterStatus st=ASTER_BUSY;
    /* A successful step can leave the next message buffered or require only
     * a local state transition. Yield on I/O, pending crypto, or our slice. */
    for(unsigned steps=0;steps<8;++steps){
        int result=mbedtls_ssl_handshake_step(&c->ssl);
        st=result_status(c,result,error);
        if(st!=ASTER_OK || mbedtls_ssl_is_handshake_over(&c->ssl))break;
        st=ASTER_BUSY;
        if(aster_now_ns(c->system->owner)-started>=UINT64_C(1000000))break;
    }
    tls_leave(previous);return st;
}
AsterStatus net_tls_read(NetTLSConnection *c,void *data,size_t capacity,size_t *count,AsterTlsError *error)
{
    NetTLS *previous=tls_enter(c->tls);*count=0;
    int result=mbedtls_ssl_read(&c->ssl,data,capacity);AsterStatus st=result_status(c,result,error);
    if(st==ASTER_OK){if(result)*count=(size_t)result;else{st=ASTER_IO;*error=ASTER_TLS_ERROR_TRANSPORT;}}
    tls_leave(previous);return st;
}
AsterStatus net_tls_write(NetTLSConnection *c,const void *data,size_t length,size_t *count,AsterTlsError *error)
{
    NetTLS *previous=tls_enter(c->tls);*count=0;
    int result=mbedtls_ssl_write(&c->ssl,data,length);AsterStatus st=result_status(c,result,error);
    if(st==ASTER_OK){if(result)*count=(size_t)result;else st=ASTER_IO;}
    tls_leave(previous);return st;
}
void net_tls_close(NetTLSConnection *c)
{
    if(!c)return;NetTLS *previous=tls_enter(c->tls);
    /* Closing/cancelling never waits for a peer; HTTP completion has already
     * validated framing. A future reusable connection can drain close_notify. */
    mbedtls_ssl_free(&c->ssl);aster_tls_free(c);tls_leave(previous);
}
