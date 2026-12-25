/*
 * Aster | A S T E R
 * Portable C11 DTLS 1.2 + DTLS-SRTP Engine (MbedTLS 4.1.2 / PSA Crypto) | 2026-12-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 */
#include "rtc_stack.h"
#include "mbedtls/platform_util.h"
#include "mbedtls/x509.h"
#include <string.h>

static void format_sha256_colon(const uint8_t hash[32], char out[RTC_FINGERPRINT_STR_LEN])
{
    static const char hex[] = "0123456789ABCDEF";
    size_t pos = 0u;
    for (size_t i = 0; i < 32u; ++i) {
        if (i > 0u) out[pos++] = ':';
        out[pos++] = hex[hash[i] >> 4];
        out[pos++] = hex[hash[i] & 0x0Fu];
    }
    out[pos] = '\0';
}

static NetTLS *create_isolated_tls_ctx(Aster *owner)
{
    NetTLS *tls = (NetTLS *)aster_allocate(owner, sizeof(*tls));
    if (!tls) return NULL;
    memset(tls, 0, sizeof(*tls));
    tls->owner = owner;

    NetTLS *prev = tls_enter(tls);
    tls->state[0] = aster_tls_calloc(1u, aster_tls_psa_state_size());
    tls->state[1] = aster_tls_calloc(1u, aster_tls_slots_state_size());
    bool ok = (tls->state[0] != NULL && tls->state[1] != NULL);
    if (ok) {
        aster_tls_psa_state_init();
        tls->psa_initialized = true;
        ok = (psa_crypto_init() == PSA_SUCCESS);
    }
    tls_leave(prev);

    if (!ok) {
        if (tls->psa_initialized) {
            prev = tls_enter(tls);
            mbedtls_psa_crypto_free();
            tls_leave(prev);
        }
        if (tls->state[0]) aster_free(owner, tls->state[0]);
        if (tls->state[1]) aster_free(owner, tls->state[1]);
        aster_free(owner, tls);
        return NULL;
    }
    return tls;
}

static void destroy_isolated_tls_ctx(NetTLS *tls)
{
    if (!tls) return;
    Aster *owner = tls->owner;
    NetTLS *prev = tls_enter(tls);
    if (tls->psa_initialized) mbedtls_psa_crypto_free();
    tls_leave(prev);
    if (tls->state[0]) aster_free(owner, tls->state[0]);
    if (tls->state[1]) aster_free(owner, tls->state[1]);
    aster_free(owner, tls);
}

static int dtls_bio_send(void *ctx, const unsigned char *buf, size_t len)
{
    RtcDtls *d = (RtcDtls *)ctx;
    if (!d || !d->send_fn) return MBEDTLS_ERR_SSL_INTERNAL_ERROR;
    int r = d->send_fn(d->send_ctx, buf, len);
    if (r < 0) return MBEDTLS_ERR_SSL_WANT_WRITE;
    return r;
}

static int dtls_bio_recv(void *ctx, unsigned char *buf, size_t len)
{
    RtcDtls *d = (RtcDtls *)ctx;
    if (!d || d->rx_count == 0u) return MBEDTLS_ERR_SSL_WANT_READ;
    RtcDatagram *dg = &d->rx_queue[d->rx_head];
    size_t n = dg->len < len ? dg->len : len;
    if (n > 0u) memcpy(buf, dg->data, n);
    d->rx_head = (d->rx_head + 1u) % RTC_DTLS_RX_QUEUE;
    --d->rx_count;
    return (int)n;
}

static void dtls_timer_set(void *data, uint32_t int_ms, uint32_t fin_ms)
{
    RtcDtls *d = (RtcDtls *)data;
    if (!d) return;
    d->timer_int_ms = int_ms;
    d->timer_fin_ms = fin_ms;
    d->timer_start_ms = aster_now_ns(d->owner) / UINT64_C(1000000);
}

static int dtls_timer_get(void *data)
{
    RtcDtls *d = (RtcDtls *)data;
    if (!d || d->timer_fin_ms == 0u) return -1;
    uint64_t now_ms = aster_now_ns(d->owner) / UINT64_C(1000000);
    uint64_t elapsed = now_ms >= d->timer_start_ms ? (now_ms - d->timer_start_ms) : 0u;
    if (elapsed >= (uint64_t)d->timer_fin_ms) return 2;
    if (elapsed >= (uint64_t)d->timer_int_ms) return 1;
    return 0;
}

static int dtls_verify_cb(void *data, mbedtls_x509_crt *crt, int depth, uint32_t *flags)
{
    RtcDtls *d = (RtcDtls *)data;
    /* WebRTC authenticates peer certificates exclusively by SDP SHA-256 fingerprint,
     * not by CA trust chains. Clear X.509 chain flags and check exact DER digest. */
    if (flags) *flags = 0u;
    if (!d || !crt || depth != 0) return 0;

    uint8_t digest[32];
    size_t dlen = 0u;
    if (psa_hash_compute(PSA_ALG_SHA_256, crt->raw.p, crt->raw.len,
                         digest, sizeof(digest), &dlen) != PSA_SUCCESS || dlen != 32u) {
        return MBEDTLS_ERR_X509_CERT_VERIFY_FAILED;
    }

    if (d->has_expected_remote_fp) {
        if (memcmp(digest, d->expected_remote_fp, 32u) != 0) {
            d->peer_fp_verified = false;
            return MBEDTLS_ERR_X509_CERT_VERIFY_FAILED;
        }
    }
    d->peer_fp_verified = true;
    return 0;
}

AsterStatus rtc_dtls_init(RtcDtls *d, Aster *owner)
{
    if (!d || !owner) return ASTER_INVALID;
    memset(d, 0, sizeof(*d));
    d->owner = owner;

    d->tls_ctx = create_isolated_tls_ctx(owner);
    if (!d->tls_ctx) return ASTER_NOMEM;

    NetTLS *prev = tls_enter(d->tls_ctx);
    mbedtls_ssl_init(&d->ssl);
    mbedtls_ssl_config_init(&d->conf);
    mbedtls_x509_crt_init(&d->cert);
    mbedtls_pk_init(&d->pk);

    AsterStatus status = ASTER_OK;

    /* 1. Generate ephemeral ECDSA P-256 keypair inside isolated PSA realm. */
    psa_key_attributes_t attr = PSA_KEY_ATTRIBUTES_INIT;
    psa_set_key_type(&attr, PSA_KEY_TYPE_ECC_KEY_PAIR(PSA_ECC_FAMILY_SECP_R1));
    psa_set_key_bits(&attr, 256u);
    psa_set_key_usage_flags(&attr, PSA_KEY_USAGE_SIGN_HASH | PSA_KEY_USAGE_SIGN_MESSAGE |
                                   PSA_KEY_USAGE_VERIFY_HASH | PSA_KEY_USAGE_EXPORT);
    psa_set_key_algorithm(&attr, PSA_ALG_ECDSA(PSA_ALG_ANY_HASH));
    if (psa_generate_key(&attr, &d->psa_key) != PSA_SUCCESS) {
        status = ASTER_IO;
    }

    if (status == ASTER_OK && mbedtls_pk_wrap_psa(&d->pk, d->psa_key) != 0) {
        status = ASTER_IO;
    }

    /* 2. Build self-signed X.509 v3 DER certificate for WebRTC DTLS. */
    if (status == ASTER_OK) {
        mbedtls_x509write_cert crt;
        mbedtls_x509write_crt_init(&crt);
        mbedtls_x509write_crt_set_version(&crt, MBEDTLS_X509_CRT_VERSION_3);
        mbedtls_x509write_crt_set_md_alg(&crt, MBEDTLS_MD_SHA256);
        mbedtls_x509write_crt_set_subject_key(&crt, &d->pk);
        mbedtls_x509write_crt_set_issuer_key(&crt, &d->pk);

        uint8_t serial[8];
        (void)rtc_random_bytes(owner, serial, sizeof(serial));
        serial[0] &= 0x7Fu;
        if (serial[0] == 0u) serial[0] = 1u;

        int r = mbedtls_x509write_crt_set_serial_raw(&crt, serial, sizeof(serial));
        if (r == 0) r = mbedtls_x509write_crt_set_subject_name(&crt, "CN=AsterWebRTC");
        if (r == 0) r = mbedtls_x509write_crt_set_issuer_name(&crt, "CN=AsterWebRTC");
        if (r == 0) r = mbedtls_x509write_crt_set_validity(&crt, "20240101000000", "20360101000000");

        uint8_t der_buf[1024];
        int der_len = (r == 0) ? mbedtls_x509write_crt_der(&crt, der_buf, sizeof(der_buf)) : r;
        mbedtls_x509write_crt_free(&crt);

        if (der_len <= 0) {
            status = ASTER_IO;
        } else {
            const uint8_t *der_start = der_buf + (sizeof(der_buf) - (size_t)der_len);
            if (mbedtls_x509_crt_parse_der(&d->cert, der_start, (size_t)der_len) != 0) {
                status = ASTER_IO;
            } else {
                size_t hash_len = 0u;
                if (psa_hash_compute(PSA_ALG_SHA_256, der_start, (size_t)der_len,
                                     d->local_fp_bin, sizeof(d->local_fp_bin), &hash_len) != PSA_SUCCESS ||
                    hash_len != 32u) {
                    status = ASTER_IO;
                } else {
                    format_sha256_colon(d->local_fp_bin, d->local_fp_str);
                }
            }
        }
    }

    tls_leave(prev);

    if (status != ASTER_OK) {
        rtc_dtls_destroy(d);
        return status;
    }
    d->initialized = true;
    return ASTER_OK;
}

void rtc_dtls_destroy(RtcDtls *d)
{
    if (!d) return;
    if (d->tls_ctx) {
        NetTLS *prev = tls_enter(d->tls_ctx);
        mbedtls_ssl_free(&d->ssl);
        mbedtls_ssl_config_free(&d->conf);
        mbedtls_x509_crt_free(&d->cert);
        mbedtls_pk_free(&d->pk);
        if (d->psa_key != 0) {
            (void)psa_destroy_key(d->psa_key);
            d->psa_key = 0;
        }
        tls_leave(prev);
        destroy_isolated_tls_ctx(d->tls_ctx);
        d->tls_ctx = NULL;
    }
    d->initialized = false;
    d->started = false;
    d->handshake_done = false;
}

static void dtls_export_keys_cb(void *p_expkey,
                                mbedtls_ssl_key_export_type type,
                                const unsigned char *secret,
                                size_t secret_len,
                                const unsigned char client_random[32],
                                const unsigned char server_random[32],
                                mbedtls_tls_prf_types tls_prf_type)
{
    RtcDtls *d = (RtcDtls *)p_expkey;
    if (!d || type != MBEDTLS_SSL_KEY_EXPORT_TLS12_MASTER_SECRET) return;
    unsigned char randbytes[64];
    memcpy(randbytes, client_random, 32u);
    memcpy(randbytes + 32u, server_random, 32u);

    uint8_t km[60];
    if (mbedtls_ssl_tls_prf(tls_prf_type, secret, secret_len,
                            "EXTRACTOR-dtls_srtp", randbytes, sizeof(randbytes),
                            km, sizeof(km)) == 0) {
        /* RFC 5764 Section 4.2:
         * client_write_SRTP_master_key  (16)
         * server_write_SRTP_master_key  (16)
         * client_write_SRTP_master_salt (14)
         * server_write_SRTP_master_salt (14) */
        if (d->is_client) {
            memcpy(d->srtp_tx_key,  km + 0,  16u);
            memcpy(d->srtp_rx_key,  km + 16, 16u);
            memcpy(d->srtp_tx_salt, km + 32, 14u);
            memcpy(d->srtp_rx_salt, km + 46, 14u);
        } else {
            memcpy(d->srtp_rx_key,  km + 0,  16u);
            memcpy(d->srtp_tx_key,  km + 16, 16u);
            memcpy(d->srtp_rx_salt, km + 32, 14u);
            memcpy(d->srtp_tx_salt, km + 46, 14u);
        }
        d->has_srtp_keys = true;
    }
    mbedtls_platform_zeroize(km, sizeof(km));
    mbedtls_platform_zeroize(randbytes, sizeof(randbytes));
}

AsterStatus rtc_dtls_start(RtcDtls *d, bool is_client,
                           const uint8_t *expected_remote_fp, bool has_remote_fp,
                           RtcDtlsSendFn send_fn, void *send_ctx)
{
    if (!d || !d->initialized || !send_fn) return ASTER_INVALID;
    if (d->started) return ASTER_OK;

    d->is_client = is_client;
    d->send_fn = send_fn;
    d->send_ctx = send_ctx;
    d->has_expected_remote_fp = has_remote_fp && (expected_remote_fp != NULL);
    if (d->has_expected_remote_fp) {
        memcpy(d->expected_remote_fp, expected_remote_fp, 32u);
    }

    static const mbedtls_ssl_srtp_profile srtp_profiles[] = {
        MBEDTLS_TLS_SRTP_AES128_CM_HMAC_SHA1_80,
        MBEDTLS_TLS_SRTP_UNSET
    };

    NetTLS *prev = tls_enter(d->tls_ctx);
    int r = mbedtls_ssl_config_defaults(
        &d->conf,
        is_client ? MBEDTLS_SSL_IS_CLIENT : MBEDTLS_SSL_IS_SERVER,
        MBEDTLS_SSL_TRANSPORT_DATAGRAM,
        MBEDTLS_SSL_PRESET_DEFAULT);

    if (r == 0) {
        mbedtls_ssl_conf_min_tls_version(&d->conf, MBEDTLS_SSL_VERSION_TLS1_2);
        mbedtls_ssl_conf_max_tls_version(&d->conf, MBEDTLS_SSL_VERSION_TLS1_2);
        mbedtls_ssl_conf_authmode(&d->conf, MBEDTLS_SSL_VERIFY_OPTIONAL);
        mbedtls_ssl_conf_verify(&d->conf, dtls_verify_cb, d);
        mbedtls_ssl_conf_handshake_timeout(&d->conf, 200u, 10000u);
        if (!is_client) {
            /* ICE has already authenticated the peer 5-tuple; skip HelloVerifyRequest cookie round-trip. */
            mbedtls_ssl_conf_dtls_cookies(&d->conf, NULL, NULL, NULL);
        }
        r = mbedtls_ssl_conf_own_cert(&d->conf, &d->cert, &d->pk);
    }
    if (r == 0) {
        r = mbedtls_ssl_conf_dtls_srtp_protection_profiles(&d->conf, srtp_profiles);
    }
    if (r == 0) {
        r = mbedtls_ssl_setup(&d->ssl, &d->conf);
    }
    if (r == 0) {
        mbedtls_ssl_set_mtu(&d->ssl, 1200u);
        mbedtls_ssl_set_bio(&d->ssl, d, dtls_bio_send, dtls_bio_recv, NULL);
        mbedtls_ssl_set_timer_cb(&d->ssl, d, dtls_timer_set, dtls_timer_get);
        mbedtls_ssl_set_export_keys_cb(&d->ssl, dtls_export_keys_cb, d);
    }
    tls_leave(prev);

    if (r != 0) {
        d->failed = true;
        return ASTER_IO;
    }
    d->started = true;
    return ASTER_OK;
}

void rtc_dtls_feed_packet(RtcDtls *d, const uint8_t *data, size_t len)
{
    if (!d || !data || len == 0u || len > RTC_MAX_DATAGRAM) return;
    if (d->rx_count >= RTC_DTLS_RX_QUEUE) {
        /* Drop oldest to keep handshake/SCTP responsive */
        d->rx_head = (d->rx_head + 1u) % RTC_DTLS_RX_QUEUE;
        --d->rx_count;
    }
    size_t idx = (d->rx_head + d->rx_count) % RTC_DTLS_RX_QUEUE;
    memcpy(d->rx_queue[idx].data, data, len);
    d->rx_queue[idx].len = len;
    ++d->rx_count;
}

AsterStatus rtc_dtls_step(RtcDtls *d)
{
    if (!d || !d->started) return ASTER_INVALID;
    if (d->failed) return ASTER_IO;
    if (d->handshake_done) return ASTER_OK;

    NetTLS *prev = tls_enter(d->tls_ctx);
    int r = mbedtls_ssl_handshake(&d->ssl);
    if (r == 0) {
        /* Handshake complete: verify peer cert fingerprint & export SRTP keying material! */
        const mbedtls_x509_crt *peer_crt = mbedtls_ssl_get_peer_cert(&d->ssl);
        if (d->has_expected_remote_fp && peer_crt) {
            uint8_t digest[32];
            size_t dlen = 0u;
            if (psa_hash_compute(PSA_ALG_SHA_256, peer_crt->raw.p, peer_crt->raw.len,
                                 digest, sizeof(digest), &dlen) != PSA_SUCCESS ||
                dlen != 32u || memcmp(digest, d->expected_remote_fp, 32u) != 0) {
                d->failed = true;
                tls_leave(prev);
                return ASTER_DENIED;
            }
            d->peer_fp_verified = true;
        }

        d->handshake_done = true;
        tls_leave(prev);
        return ASTER_OK;
    }
    tls_leave(prev);

    if (r == MBEDTLS_ERR_SSL_WANT_READ || r == MBEDTLS_ERR_SSL_WANT_WRITE ||
        r == MBEDTLS_ERR_SSL_CRYPTO_IN_PROGRESS) {
        return ASTER_BUSY;
    }
    d->failed = true;
    return ASTER_IO;
}

int rtc_dtls_read_app(RtcDtls *d, uint8_t *buf, size_t cap)
{
    if (!d || !d->handshake_done || !buf || cap == 0u) return 0;
    NetTLS *prev = tls_enter(d->tls_ctx);
    int r = mbedtls_ssl_read(&d->ssl, buf, cap);
    tls_leave(prev);
    if (r == MBEDTLS_ERR_SSL_WANT_READ || r == MBEDTLS_ERR_SSL_WANT_WRITE) return 0;
    return r;
}

int rtc_dtls_write_app(RtcDtls *d, const uint8_t *buf, size_t len)
{
    if (!d || !d->handshake_done || !buf || len == 0u) return -1;
    NetTLS *prev = tls_enter(d->tls_ctx);
    int r = mbedtls_ssl_write(&d->ssl, buf, len);
    tls_leave(prev);
    if (r == MBEDTLS_ERR_SSL_WANT_READ || r == MBEDTLS_ERR_SSL_WANT_WRITE) return 0;
    return r;
}
