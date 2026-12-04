/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_TLS_INTERNAL_H
#define ASTER_TLS_INTERNAL_H
#include "net_internal.h"
#include "tls_platform.h"
#include "mbedtls/ssl.h"
#include "mbedtls/x509_crt.h"
#include "psa/crypto.h"
#include "psa/crypto_extra.h"
struct NetTLS {
    Aster *owner;
    void *state[2];
    mbedtls_x509_crt ca;
    mbedtls_ssl_config config;
    AsterStatus failure;
    AsterTlsError error;
    bool psa_initialized;
};
struct NetTLSConnection {
    NetTLS *tls;
    NetSystem *system;
    void *transport;
    mbedtls_ssl_context ssl;
};
NetTLS *tls_enter(NetTLS *);
void tls_leave(NetTLS *);
#endif
