/*
 * Aster | A S T E R
 * Portable C11 RFC 3711 SRTP (AES_CM_128_HMAC_SHA1_80) via PSA Crypto | 2026-12-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 */
#include "rtc_stack.h"
#include "mbedtls/platform_util.h"
#include <string.h>

/* RFC 3711 Section 4.3.1: Key Derivation using AES-128-CTR with 0-filled plaintext. */
static bool srtp_kdf(NetTLS *tls_ctx, const uint8_t master_key[16], const uint8_t master_salt[14],
                     uint8_t label, uint8_t *out, size_t out_len)
{
    uint8_t iv[16];
    memset(iv, 0, sizeof(iv));
    memcpy(iv, master_salt, 14u);
    iv[7] ^= label; /* label placed at byte 7 (bit offset 48 from LSB of 112-bit salt) */

    uint8_t zeros[32];
    if (out_len > sizeof(zeros)) return false;
    memset(zeros, 0, out_len);

    NetTLS *prev = tls_enter(tls_ctx);
    psa_key_attributes_t attr = PSA_KEY_ATTRIBUTES_INIT;
    psa_set_key_type(&attr, PSA_KEY_TYPE_AES);
    psa_set_key_bits(&attr, 128u);
    psa_set_key_usage_flags(&attr, PSA_KEY_USAGE_ENCRYPT);
    psa_set_key_algorithm(&attr, PSA_ALG_CTR);

    psa_key_id_t key_id = 0;
    psa_status_t st = psa_import_key(&attr, master_key, 16u, &key_id);
    if (st == PSA_SUCCESS) {
        psa_cipher_operation_t op = PSA_CIPHER_OPERATION_INIT;
        size_t part1 = 0u, part2 = 0u;
        st = psa_cipher_encrypt_setup(&op, key_id, PSA_ALG_CTR);
        if (st == PSA_SUCCESS) st = psa_cipher_set_iv(&op, iv, 16u);
        if (st == PSA_SUCCESS) st = psa_cipher_update(&op, zeros, out_len, out, out_len, &part1);
        if (st == PSA_SUCCESS) st = psa_cipher_finish(&op, out + part1, out_len - part1, &part2);
        (void)psa_cipher_abort(&op);
        (void)psa_destroy_key(key_id);
    }
    tls_leave(prev);
    return st == PSA_SUCCESS;
}

static bool srtp_init_dir(NetTLS *tls_ctx, RtcSrtpDir *dir,
                          const uint8_t master_key[16], const uint8_t master_salt[14])
{
    memset(dir, 0, sizeof(*dir));
    if (!srtp_kdf(tls_ctx, master_key, master_salt, 0x00u, dir->cipher_key, 16u)) return false;
    if (!srtp_kdf(tls_ctx, master_key, master_salt, 0x01u, dir->auth_key,   20u)) return false;
    if (!srtp_kdf(tls_ctx, master_key, master_salt, 0x02u, dir->salt,       14u)) return false;
    if (!srtp_kdf(tls_ctx, master_key, master_salt, 0x03u, dir->srtcp_cipher_key, 16u)) return false;
    if (!srtp_kdf(tls_ctx, master_key, master_salt, 0x04u, dir->srtcp_auth_key,   20u)) return false;
    if (!srtp_kdf(tls_ctx, master_key, master_salt, 0x05u, dir->srtcp_salt,       14u)) return false;

    /* Pre-import persistent PSA AES-CTR and HMAC-SHA1 keys once per SRTP session
     * so the 100 pkt/s RTP hot path never calls psa_import_key / psa_destroy_key. */
    NetTLS *prev = tls_enter(tls_ctx);
    psa_key_attributes_t cattr = PSA_KEY_ATTRIBUTES_INIT;
    psa_set_key_type(&cattr, PSA_KEY_TYPE_AES);
    psa_set_key_bits(&cattr, 128u);
    psa_set_key_usage_flags(&cattr, PSA_KEY_USAGE_ENCRYPT);
    psa_set_key_algorithm(&cattr, PSA_ALG_CTR);
    psa_status_t st1 = psa_import_key(&cattr, dir->cipher_key, 16u, &dir->cipher_key_id);

    psa_key_attributes_t aattr = PSA_KEY_ATTRIBUTES_INIT;
    psa_set_key_type(&aattr, PSA_KEY_TYPE_HMAC);
    psa_set_key_usage_flags(&aattr, PSA_KEY_USAGE_SIGN_MESSAGE);
    psa_set_key_algorithm(&aattr, PSA_ALG_HMAC(PSA_ALG_SHA_1));
    psa_status_t st2 = psa_import_key(&aattr, dir->auth_key, 20u, &dir->auth_key_id);
    tls_leave(prev);

    if (st1 != PSA_SUCCESS || st2 != PSA_SUCCESS) {
        prev = tls_enter(tls_ctx);
        if (dir->cipher_key_id != 0) { (void)psa_destroy_key(dir->cipher_key_id); dir->cipher_key_id = 0; }
        if (dir->auth_key_id != 0) { (void)psa_destroy_key(dir->auth_key_id); dir->auth_key_id = 0; }
        tls_leave(prev);
        return false;
    }
    dir->ready = true;
    return true;
}

AsterStatus rtc_srtp_init(RtcSrtp *srtp, NetTLS *tls_ctx,
                          const uint8_t tx_key[16], const uint8_t tx_salt[14],
                          const uint8_t rx_key[16], const uint8_t rx_salt[14])
{
    if (!srtp || !tls_ctx || !tx_key || !tx_salt || !rx_key || !rx_salt) return ASTER_INVALID;
    memset(srtp, 0, sizeof(*srtp));
    srtp->tls_ctx = tls_ctx;
    if (!srtp_init_dir(tls_ctx, &srtp->tx, tx_key, tx_salt) ||
        !srtp_init_dir(tls_ctx, &srtp->rx, rx_key, rx_salt)) {
        rtc_srtp_reset(srtp);
        return ASTER_IO;
    }
    return ASTER_OK;
}

void rtc_srtp_reset(RtcSrtp *srtp)
{
    if (!srtp) return;
    if (srtp->tls_ctx) {
        NetTLS *prev = tls_enter(srtp->tls_ctx);
        if (srtp->tx.cipher_key_id != 0) (void)psa_destroy_key(srtp->tx.cipher_key_id);
        if (srtp->tx.auth_key_id != 0) (void)psa_destroy_key(srtp->tx.auth_key_id);
        if (srtp->rx.cipher_key_id != 0) (void)psa_destroy_key(srtp->rx.cipher_key_id);
        if (srtp->rx.auth_key_id != 0) (void)psa_destroy_key(srtp->rx.auth_key_id);
        tls_leave(prev);
    }
    mbedtls_platform_zeroize(&srtp->tx, sizeof(srtp->tx));
    mbedtls_platform_zeroize(&srtp->rx, sizeof(srtp->rx));
    srtp->tls_ctx = NULL;
}

static size_t rtp_header_len(const uint8_t *pkt, size_t len)
{
    if (len < 12u) return 0u;
    uint8_t cc = pkt[0] & 0x0Fu;
    size_t hlen = 12u + (size_t)cc * 4u;
    if (hlen > len) return 0u;
    if (pkt[0] & 0x10u) {
        if (hlen + 4u > len) return 0u;
        uint16_t ext_words = rtc_be16_read(pkt + hlen + 2u);
        hlen += 4u + (size_t)ext_words * 4u;
        if (hlen > len) return 0u;
    }
    return hlen;
}

/* RFC 3711 Section 4.1.1: IV = (k_s * 2^16) XOR (SSRC * 2^64) XOR (i * 2^16) */
static void build_srtp_iv(const uint8_t salt[14], uint32_t ssrc, uint64_t pkt_index, uint8_t iv[16])
{
    memset(iv, 0, 16u);
    memcpy(iv, salt, 14u);
    iv[4]  ^= (uint8_t)(ssrc >> 24);
    iv[5]  ^= (uint8_t)(ssrc >> 16);
    iv[6]  ^= (uint8_t)(ssrc >> 8);
    iv[7]  ^= (uint8_t)(ssrc);
    iv[8]  ^= (uint8_t)(pkt_index >> 40);
    iv[9]  ^= (uint8_t)(pkt_index >> 32);
    iv[10] ^= (uint8_t)(pkt_index >> 24);
    iv[11] ^= (uint8_t)(pkt_index >> 16);
    iv[12] ^= (uint8_t)(pkt_index >> 8);
    iv[13] ^= (uint8_t)(pkt_index);
}

static bool srtp_aes_ctr_inplace(NetTLS *tls_ctx, psa_key_id_t key_id, const uint8_t iv[16],
                                 uint8_t *data, size_t len)
{
    if (len == 0u) return true;
    NetTLS *prev = tls_enter(tls_ctx);
    psa_cipher_operation_t op = PSA_CIPHER_OPERATION_INIT;
    size_t p1 = 0u, p2 = 0u;
    psa_status_t st = psa_cipher_encrypt_setup(&op, key_id, PSA_ALG_CTR);
    if (st == PSA_SUCCESS) st = psa_cipher_set_iv(&op, iv, 16u);
    if (st == PSA_SUCCESS) st = psa_cipher_update(&op, data, len, data, len, &p1);
    if (st == PSA_SUCCESS) st = psa_cipher_finish(&op, data + p1, len - p1, &p2);
    (void)psa_cipher_abort(&op);
    tls_leave(prev);
    return st == PSA_SUCCESS;
}

static bool srtp_auth_tag80(NetTLS *tls_ctx, psa_key_id_t key_id,
                            const uint8_t *pkt, size_t auth_len, uint32_t roc, uint8_t out_tag[10])
{
    uint8_t roc_be[4];
    rtc_be32_write(roc_be, roc);

    NetTLS *prev = tls_enter(tls_ctx);
    uint8_t full_mac[20];
    size_t mac_len = 0u;
    psa_mac_operation_t op = PSA_MAC_OPERATION_INIT;
    psa_status_t st = psa_mac_sign_setup(&op, key_id, PSA_ALG_HMAC(PSA_ALG_SHA_1));
    if (st == PSA_SUCCESS) st = psa_mac_update(&op, pkt, auth_len);
    if (st == PSA_SUCCESS) st = psa_mac_update(&op, roc_be, 4u);
    if (st == PSA_SUCCESS) st = psa_mac_sign_finish(&op, full_mac, sizeof(full_mac), &mac_len);
    (void)psa_mac_abort(&op);
    tls_leave(prev);
    if (st != PSA_SUCCESS || mac_len < 10u) return false;
    memcpy(out_tag, full_mac, 10u);
    return true;
}

/* RFC 3711 Appendix A ROC estimation */
static uint32_t estimate_roc(const RtcSrtpDir *dir, uint16_t seq)
{
    if (!dir->has_s_l) return dir->roc;
    uint32_t v = dir->roc;
    if (dir->s_l < 32768u) {
        if ((int32_t)seq - (int32_t)dir->s_l > 32768) {
            v = dir->roc > 0u ? dir->roc - 1u : 0u;
        }
    } else {
        if ((int32_t)dir->s_l - 32768 > (int32_t)seq) {
            v = dir->roc + 1u;
        }
    }
    return v;
}

static void update_roc(RtcSrtpDir *dir, uint16_t seq, uint32_t v)
{
    if (!dir->has_s_l) {
        dir->s_l = seq;
        dir->roc = v;
        dir->has_s_l = true;
        return;
    }
    if (v == dir->roc) {
        if (seq > dir->s_l) dir->s_l = seq;
    } else if (v > dir->roc) {
        dir->roc = v;
        dir->s_l = seq;
    }
}

AsterStatus rtc_srtp_protect(RtcSrtp *srtp, uint8_t *pkt, size_t rtp_len,
                             size_t cap, size_t *out_len)
{
    if (!srtp || !srtp->tx.ready || !pkt || !out_len) return ASTER_INVALID;
    if (rtp_len + 10u > cap) return ASTER_LIMIT;
    size_t hlen = rtp_header_len(pkt, rtp_len);
    if (hlen == 0u) return ASTER_INVALID;

    uint16_t seq = rtc_be16_read(pkt + 2u);
    uint32_t ssrc = rtc_be32_read(pkt + 8u);
    uint32_t roc = estimate_roc(&srtp->tx, seq);
    uint64_t idx = ((uint64_t)roc << 16) | (uint64_t)seq;

    uint8_t iv[16];
    build_srtp_iv(srtp->tx.salt, ssrc, idx, iv);
    if (!srtp_aes_ctr_inplace(srtp->tls_ctx, srtp->tx.cipher_key_id, iv,
                              pkt + hlen, rtp_len - hlen)) {
        return ASTER_IO;
    }
    if (!srtp_auth_tag80(srtp->tls_ctx, srtp->tx.auth_key_id, pkt, rtp_len, roc, pkt + rtp_len)) {
        return ASTER_IO;
    }
    update_roc(&srtp->tx, seq, roc);
    *out_len = rtp_len + 10u;
    return ASTER_OK;
}

AsterStatus rtc_srtp_unprotect(RtcSrtp *srtp, uint8_t *pkt, size_t srtp_len,
                               size_t *out_rtp_len)
{
    if (!srtp || !srtp->rx.ready || !pkt || !out_rtp_len) return ASTER_INVALID;
    if (srtp_len < 22u) return ASTER_CORRUPT;
    size_t rtp_len = srtp_len - 10u;
    size_t hlen = rtp_header_len(pkt, rtp_len);
    if (hlen == 0u) return ASTER_CORRUPT;

    uint16_t seq = rtc_be16_read(pkt + 2u);
    uint32_t ssrc = rtc_be32_read(pkt + 8u);
    uint32_t roc = estimate_roc(&srtp->rx, seq);

    uint8_t expected_tag[10];
    if (!srtp_auth_tag80(srtp->tls_ctx, srtp->rx.auth_key_id, pkt, rtp_len, roc, expected_tag)) {
        return ASTER_IO;
    }
    uint8_t diff = 0u;
    for (size_t i = 0; i < 10u; ++i) diff |= (uint8_t)(expected_tag[i] ^ pkt[rtp_len + i]);
    if (diff != 0u) return ASTER_DENIED;

    uint64_t idx = ((uint64_t)roc << 16) | (uint64_t)seq;
    uint8_t iv[16];
    build_srtp_iv(srtp->rx.salt, ssrc, idx, iv);
    if (!srtp_aes_ctr_inplace(srtp->tls_ctx, srtp->rx.cipher_key_id, iv,
                              pkt + hlen, rtp_len - hlen)) {
        return ASTER_IO;
    }
    update_roc(&srtp->rx, seq, roc);
    *out_rtp_len = rtp_len;
    return ASTER_OK;
}
