/*
 * Aster | A S T E R
 * Portable C11 STUN (RFC 5389) & ICE-Lite/Full Connectivity + Demux (RFC 5764) | 2026-12-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 */
#include "rtc_stack.h"
#include <stdio.h>
#include <string.h>

enum {
    STUN_MAGIC_COOKIE       = 0x2112A442u,
    STUN_BINDING_REQUEST    = 0x0001u,
    STUN_BINDING_RESPONSE   = 0x0101u,
    STUN_ATTR_MAPPED_ADDR   = 0x0001u,
    STUN_ATTR_USERNAME      = 0x0006u,
    STUN_ATTR_MSG_INTEGRITY = 0x0008u,
    STUN_ATTR_XOR_MAPPED    = 0x0020u,
    STUN_ATTR_PRIORITY      = 0x0024u,
    STUN_ATTR_USE_CANDIDATE = 0x0025u,
    STUN_ATTR_FINGERPRINT   = 0x8028u,
    STUN_ATTR_ICE_CONTROLLED  = 0x8029u,
    STUN_ATTR_ICE_CONTROLLING = 0x802Au,
    STUN_FINGERPRINT_XOR    = 0x5354554Eu
};

AsterStatus rtc_random_bytes(Aster *owner, uint8_t *dst, size_t len)
{
    if (!owner || !dst || len == 0u) return ASTER_INVALID;
    if (owner->config.platform.random_bytes) {
        return owner->config.platform.random_bytes(owner->config.platform.context, dst, len);
    }
    /* Deterministic fallback only if host omitted RNG (tests always provide RNG). */
    uint64_t seed = aster_now_ns(owner) ^ 0x9E3779B97F4A7C15ULL;
    for (size_t i = 0; i < len; ++i) {
        seed = seed * 6364136223846793005ULL + 1442695040888963407ULL;
        dst[i] = (uint8_t)(seed >> 56);
    }
    return ASTER_OK;
}

void rtc_random_alnum(Aster *owner, char *dst, size_t len)
{
    static const char alphabet[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
    uint8_t rnd[64];
    size_t n = len < sizeof(rnd) ? len : sizeof(rnd);
    (void)rtc_random_bytes(owner, rnd, n);
    for (size_t i = 0; i < n; ++i) {
        dst[i] = alphabet[rnd[i] % (sizeof(alphabet) - 1u)];
    }
    dst[n] = '\0';
}

uint32_t rtc_crc32(const uint8_t *data, size_t len)
{
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; ++i) {
        crc ^= data[i];
        for (int b = 0; b < 8; ++b) {
            crc = (crc >> 1) ^ (0xEDB88320u & (uint32_t)(-(int32_t)(crc & 1u)));
        }
    }
    return ~crc;
}

uint32_t rtc_crc32c(const uint8_t *data, size_t len)
{
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; ++i) {
        crc ^= data[i];
        for (int b = 0; b < 8; ++b) {
            crc = (crc >> 1) ^ (0x82F63B78u & (uint32_t)(-(int32_t)(crc & 1u)));
        }
    }
    return ~crc;
}

bool rtc_udp_addr_equal(const AsterUdpAddr *a, const AsterUdpAddr *b)
{
    if (!a || !b || a->family != b->family || a->port != b->port) return false;
    size_t n = (a->family == 6u) ? 16u : 4u;
    return memcmp(a->ip, b->ip, n) == 0;
}

void rtc_format_ip(const AsterUdpAddr *addr, char *out, size_t cap)
{
    if (!addr || !out || cap == 0u) return;
    if (addr->family == 4u) {
        snprintf(out, cap, "%u.%u.%u.%u",
                 addr->ip[0], addr->ip[1], addr->ip[2], addr->ip[3]);
    } else {
        snprintf(out, cap, "0.0.0.0");
    }
}

bool rtc_parse_ipv4(const char *str, uint8_t out_ip[4])
{
    if (!str || !out_ip) return false;
    unsigned a = 0u, b = 0u, c = 0u, d = 0u;
    char extra = 0;
    if (sscanf(str, "%u.%u.%u.%u%c", &a, &b, &c, &d, &extra) != 4) return false;
    if (a > 255u || b > 255u || c > 255u || d > 255u) return false;
    out_ip[0] = (uint8_t)a;
    out_ip[1] = (uint8_t)b;
    out_ip[2] = (uint8_t)c;
    out_ip[3] = (uint8_t)d;
    return true;
}

RtcPacketClass rtc_demux_packet(const uint8_t *data, size_t len)
{
    if (!data || len == 0u) return RTC_PKT_UNKNOWN;
    uint8_t b0 = data[0];
    if (b0 <= 3u) {
        if (len >= 20u && rtc_be32_read(data + 4) == STUN_MAGIC_COOKIE) return RTC_PKT_STUN;
        return RTC_PKT_UNKNOWN;
    }
    if (b0 >= 20u && b0 <= 63u) return RTC_PKT_DTLS;
    if (b0 >= 128u && b0 <= 191u) {
        if (len >= 2u && data[1] >= 192u && data[1] <= 223u) return RTC_PKT_RTCP;
        return RTC_PKT_RTP;
    }
    return RTC_PKT_UNKNOWN;
}

static bool stun_hmac_sha1(NetTLS *tls_ctx, const char *password,
                           const uint8_t *msg, size_t msg_len, uint8_t out_mac[20])
{
    if (!tls_ctx || !password) return false;
    NetTLS *prev = tls_enter(tls_ctx);
    psa_key_attributes_t attr = PSA_KEY_ATTRIBUTES_INIT;
    psa_set_key_type(&attr, PSA_KEY_TYPE_HMAC);
    psa_set_key_usage_flags(&attr, PSA_KEY_USAGE_SIGN_MESSAGE);
    psa_set_key_algorithm(&attr, PSA_ALG_HMAC(PSA_ALG_SHA_1));
    psa_key_id_t key_id = 0;
    psa_status_t st = psa_import_key(&attr, (const uint8_t *)password, strlen(password), &key_id);
    size_t mac_len = 0u;
    if (st == PSA_SUCCESS) {
        st = psa_mac_compute(key_id, PSA_ALG_HMAC(PSA_ALG_SHA_1),
                             msg, msg_len, out_mac, 20u, &mac_len);
        (void)psa_destroy_key(key_id);
    }
    tls_leave(prev);
    return st == PSA_SUCCESS && mac_len == 20u;
}

static size_t append_attr(uint8_t *buf, size_t cap, size_t pos,
                          uint16_t type, const uint8_t *val, uint16_t vlen)
{
    size_t padded = (vlen + 3u) & ~3u;
    if (pos + 4u + padded > cap) return pos;
    rtc_be16_write(buf + pos, type);
    rtc_be16_write(buf + pos + 2, vlen);
    if (vlen > 0u && val) memcpy(buf + pos + 4, val, vlen);
    if (padded > vlen) memset(buf + pos + 4 + vlen, 0, padded - vlen);
    return pos + 4u + padded;
}

static size_t finalize_stun(NetTLS *tls_ctx, uint8_t *out, size_t cap, size_t pos,
                            const char *password)
{
    if (password && *password && tls_ctx) {
        if (pos + 24u > cap) return 0u;
        /* Length header during HMAC calculation includes MESSAGE-INTEGRITY (24 bytes). */
        rtc_be16_write(out + 2, (uint16_t)((pos - 20u) + 24u));
        uint8_t mac[20];
        if (!stun_hmac_sha1(tls_ctx, password, out, pos, mac)) return 0u;
        pos = append_attr(out, cap, pos, STUN_ATTR_MSG_INTEGRITY, mac, 20u);
    }

    if (pos + 8u > cap) return 0u;
    rtc_be16_write(out + 2, (uint16_t)((pos - 20u) + 8u));
    uint32_t fp = rtc_crc32(out, pos) ^ STUN_FINGERPRINT_XOR;
    uint8_t fp_bytes[4];
    rtc_be32_write(fp_bytes, fp);
    pos = append_attr(out, cap, pos, STUN_ATTR_FINGERPRINT, fp_bytes, 4u);
    rtc_be16_write(out + 2, (uint16_t)(pos - 20u));
    return pos;
}

size_t rtc_stun_build_binding_request(NetTLS *tls_ctx, uint8_t *out, size_t cap,
                                      const uint8_t txid[12],
                                      const char *username,
                                      const char *password,
                                      uint32_t priority,
                                      bool controlling,
                                      uint64_t tie_breaker,
                                      bool use_candidate)
{
    if (!out || cap < 64u || !txid) return 0u;
    rtc_be16_write(out, STUN_BINDING_REQUEST);
    rtc_be16_write(out + 2, 0u);
    rtc_be32_write(out + 4, STUN_MAGIC_COOKIE);
    memcpy(out + 8, txid, 12u);
    size_t pos = 20u;

    if (username && *username) {
        pos = append_attr(out, cap, pos, STUN_ATTR_USERNAME,
                          (const uint8_t *)username, (uint16_t)strlen(username));
        uint8_t prio_b[4];
        rtc_be32_write(prio_b, priority);
        pos = append_attr(out, cap, pos, STUN_ATTR_PRIORITY, prio_b, 4u);

        uint8_t tb[8];
        rtc_be64_write(tb, tie_breaker);
        pos = append_attr(out, cap, pos,
                          controlling ? STUN_ATTR_ICE_CONTROLLING : STUN_ATTR_ICE_CONTROLLED,
                          tb, 8u);
        if (use_candidate) {
            pos = append_attr(out, cap, pos, STUN_ATTR_USE_CANDIDATE, NULL, 0u);
        }
        return finalize_stun(tls_ctx, out, cap, pos, password);
    }

    /* Plain STUN Binding Request for srflx discovery (no credentials). */
    rtc_be16_write(out + 2, (uint16_t)(pos - 20u));
    return pos;
}

size_t rtc_stun_build_binding_response(NetTLS *tls_ctx, uint8_t *out, size_t cap,
                                       const uint8_t txid[12],
                                       const AsterUdpAddr *mapped_addr,
                                       const char *password)
{
    if (!out || cap < 64u || !txid || !mapped_addr || mapped_addr->family != 4u) return 0u;
    rtc_be16_write(out, STUN_BINDING_RESPONSE);
    rtc_be16_write(out + 2, 0u);
    rtc_be32_write(out + 4, STUN_MAGIC_COOKIE);
    memcpy(out + 8, txid, 12u);
    size_t pos = 20u;

    uint8_t xaddr[8];
    xaddr[0] = 0u;
    xaddr[1] = 0x01u; /* IPv4 */
    uint16_t xport = (uint16_t)(mapped_addr->port ^ (uint16_t)(STUN_MAGIC_COOKIE >> 16));
    rtc_be16_write(xaddr + 2, xport);
    uint32_t ip32 = rtc_be32_read(mapped_addr->ip) ^ STUN_MAGIC_COOKIE;
    rtc_be32_write(xaddr + 4, ip32);
    pos = append_attr(out, cap, pos, STUN_ATTR_XOR_MAPPED, xaddr, 8u);

    return finalize_stun(tls_ctx, out, cap, pos, password);
}

bool rtc_stun_parse(NetTLS *tls_ctx, const uint8_t *data, size_t len,
                    const char *verify_password, RtcStunParsed *out)
{
    if (!data || len < 20u || !out) return false;
    if (rtc_be32_read(data + 4) != STUN_MAGIC_COOKIE) return false;
    uint16_t msg_len = rtc_be16_read(data + 2);
    if (20u + (size_t)msg_len > len) return false;

    memset(out, 0, sizeof(*out));
    out->msg_type = rtc_be16_read(data);
    memcpy(out->txid, data + 8, 12u);

    size_t pos = 20u;
    size_t end = 20u + (size_t)msg_len;
    while (pos + 4u <= end) {
        uint16_t atype = rtc_be16_read(data + pos);
        uint16_t alen = rtc_be16_read(data + pos + 2);
        const uint8_t *aval = data + pos + 4u;
        size_t padded = (alen + 3u) & ~3u;
        if (pos + 4u + alen > end) break;

        if (atype == STUN_ATTR_XOR_MAPPED && alen >= 8u && aval[1] == 0x01u) {
            out->has_mapped_addr = true;
            out->mapped_addr.family = 4u;
            out->mapped_addr.port = (uint16_t)(rtc_be16_read(aval + 2) ^ (uint16_t)(STUN_MAGIC_COOKIE >> 16));
            uint32_t ip32 = rtc_be32_read(aval + 4) ^ STUN_MAGIC_COOKIE;
            rtc_be32_write(out->mapped_addr.ip, ip32);
        } else if (atype == STUN_ATTR_MAPPED_ADDR && alen >= 8u && aval[1] == 0x01u && !out->has_mapped_addr) {
            out->has_mapped_addr = true;
            out->mapped_addr.family = 4u;
            out->mapped_addr.port = rtc_be16_read(aval + 2);
            memcpy(out->mapped_addr.ip, aval + 4, 4u);
        } else if (atype == STUN_ATTR_USERNAME && alen > 0u) {
            size_t cpy = alen < sizeof(out->username) - 1u ? alen : sizeof(out->username) - 1u;
            memcpy(out->username, aval, cpy);
            out->username[cpy] = '\0';
            out->has_username = true;
        } else if (atype == STUN_ATTR_PRIORITY && alen == 4u) {
            out->has_priority = true;
            out->priority = rtc_be32_read(aval);
        } else if (atype == STUN_ATTR_USE_CANDIDATE) {
            out->use_candidate = true;
        } else if (atype == STUN_ATTR_MSG_INTEGRITY && alen == 20u && verify_password && *verify_password && tls_ctx) {
            /* Compute HMAC over header with length adjusted to end of MESSAGE-INTEGRITY */
            uint8_t scratch[512];
            if (pos <= sizeof(scratch)) {
                memcpy(scratch, data, pos);
                rtc_be16_write(scratch + 2, (uint16_t)((pos - 20u) + 24u));
                uint8_t expected[20];
                if (stun_hmac_sha1(tls_ctx, verify_password, scratch, pos, expected) &&
                    memcmp(expected, aval, 20u) == 0) {
                    out->integrity_ok = true;
                }
            }
        }

        pos += 4u + padded;
    }
    return true;
}
