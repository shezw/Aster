/*
 * Aster | A S T E R
 * Portable C11 WebRTC SDP Generator & Parser (Unified Plan + BUNDLE) | 2026-12-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 */
#include "rtc_stack.h"
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *dir_to_str(AsterRtcDirection dir)
{
    switch (dir) {
    case ASTER_RTC_DIR_SENDONLY: return "sendonly";
    case ASTER_RTC_DIR_RECVONLY: return "recvonly";
    case ASTER_RTC_DIR_INACTIVE: return "inactive";
    case ASTER_RTC_DIR_STOPPED:  return "inactive";
    case ASTER_RTC_DIR_SENDRECV:
    default:                     return "sendrecv";
    }
}

static const char *setup_to_str(RtcDtlsRole role)
{
    switch (role) {
    case RTC_DTLS_ROLE_ACTIVE:  return "active";
    case RTC_DTLS_ROLE_PASSIVE: return "passive";
    case RTC_DTLS_ROLE_ACTPASS:
    default:                    return "actpass";
    }
}

static const char *cand_type_str(RtcCandType t)
{
    switch (t) {
    case RTC_CAND_SRFLX: return "srflx";
    case RTC_CAND_PRFLX: return "prflx";
    case RTC_CAND_HOST:
    default:             return "host";
    }
}

size_t rtc_sdp_format_candidate_attr(const RtcCandidate *c, char *out, size_t cap)
{
    if (!c || !out || cap == 0u) return 0u;
    char ip[64];
    rtc_format_ip(&c->addr, ip, sizeof(ip));
    int n = snprintf(out, cap, "candidate:%s 1 udp %u %s %u typ %s",
                     c->foundation[0] ? c->foundation : "1",
                     (unsigned)c->priority,
                     ip,
                     (unsigned)c->addr.port,
                     cand_type_str(c->type));
    if (n < 0) return 0u;
    return (size_t)n >= cap ? cap - 1u : (size_t)n;
}

static void sdp_append(char *out, size_t cap, size_t *pos, const char *fmt, ...)
{
    if (*pos >= cap) return;
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(out + *pos, cap - *pos, fmt, ap);
    va_end(ap);
    if (n > 0) {
        size_t adv = (size_t)n;
        if (*pos + adv >= cap) *pos = cap - 1u;
        else *pos += adv;
    }
}

size_t rtc_sdp_generate(const RtcSdpBuildParams *p, char *out, size_t cap)
{
    if (!p || !out || cap < 64u) return 0u;
    size_t pos = 0u;
    out[0] = '\0';

    const char *audio_mid = (p->audio_mid && p->audio_mid[0]) ? p->audio_mid : "0";
    const char *app_mid = (p->app_mid && p->app_mid[0]) ? p->app_mid : (p->include_audio ? "1" : "0");
    uint8_t pt = p->audio_pt ? p->audio_pt : RTC_AUDIO_OPUS_PT;
    uint16_t sctp_port = p->sctp_port ? p->sctp_port : 5000u;

    sdp_append(out, cap, &pos,
               "v=0\r\n"
               "o=- 4294967297 2 IN IP4 127.0.0.1\r\n"
               "s=-\r\n"
               "t=0 0\r\n");

    if (p->include_audio && p->include_application) {
        sdp_append(out, cap, &pos, "a=group:BUNDLE %s %s\r\n", audio_mid, app_mid);
    } else if (p->include_audio) {
        sdp_append(out, cap, &pos, "a=group:BUNDLE %s\r\n", audio_mid);
    } else if (p->include_application) {
        sdp_append(out, cap, &pos, "a=group:BUNDLE %s\r\n", app_mid);
    }
    sdp_append(out, cap, &pos, "a=extmap-allow-mixed\r\n");
    sdp_append(out, cap, &pos, "a=msid-semantic: WMS aster-stream\r\n");

    if (p->include_audio) {
        sdp_append(out, cap, &pos,
                   "m=audio 9 UDP/TLS/RTP/SAVPF %u\r\n"
                   "c=IN IP4 0.0.0.0\r\n"
                   "a=rtcp:9 IN IP4 0.0.0.0\r\n"
                   "a=ice-ufrag:%s\r\n"
                   "a=ice-pwd:%s\r\n"
                   "a=ice-options:trickle\r\n"
                   "a=fingerprint:sha-256 %s\r\n"
                   "a=setup:%s\r\n"
                   "a=mid:%s\r\n"
                   "a=%s\r\n"
                   "a=rtcp-mux\r\n"
                   "a=rtpmap:%u opus/48000/2\r\n"
                   "a=fmtp:%u minptime=10;useinbandfec=1\r\n"
                   "a=ssrc:%u cname:aster\r\n"
                   "a=msid:aster-stream aster-audio-0\r\n",
                   (unsigned)pt,
                   p->ufrag ? p->ufrag : "",
                   p->pwd ? p->pwd : "",
                   p->fingerprint ? p->fingerprint : "",
                   setup_to_str(p->setup),
                   audio_mid,
                   dir_to_str(p->audio_dir),
                   (unsigned)pt,
                   (unsigned)pt,
                   (unsigned)(p->audio_ssrc ? p->audio_ssrc : 0x41535452u));

        for (size_t i = 0; i < p->candidate_count; ++i) {
            char line[160];
            if (rtc_sdp_format_candidate_attr(&p->candidates[i], line, sizeof(line)) > 0u) {
                sdp_append(out, cap, &pos, "a=%s\r\n", line);
            }
        }
        if (p->candidate_count > 0u) {
            sdp_append(out, cap, &pos, "a=end-of-candidates\r\n");
        }
    }

    if (p->include_application) {
        sdp_append(out, cap, &pos,
                   "m=application 9 UDP/DTLS/SCTP webrtc-datachannel\r\n"
                   "c=IN IP4 0.0.0.0\r\n"
                   "a=ice-ufrag:%s\r\n"
                   "a=ice-pwd:%s\r\n"
                   "a=ice-options:trickle\r\n"
                   "a=fingerprint:sha-256 %s\r\n"
                   "a=setup:%s\r\n"
                   "a=mid:%s\r\n"
                   "a=sctp-port:%u\r\n"
                   "a=max-message-size:262144\r\n",
                   p->ufrag ? p->ufrag : "",
                   p->pwd ? p->pwd : "",
                   p->fingerprint ? p->fingerprint : "",
                   setup_to_str(p->setup),
                   app_mid,
                   (unsigned)sctp_port);

        for (size_t i = 0; i < p->candidate_count; ++i) {
            char line[160];
            if (rtc_sdp_format_candidate_attr(&p->candidates[i], line, sizeof(line)) > 0u) {
                sdp_append(out, cap, &pos, "a=%s\r\n", line);
            }
        }
        if (p->candidate_count > 0u) {
            sdp_append(out, cap, &pos, "a=end-of-candidates\r\n");
        }
    }

    return pos;
}

static bool parse_hex_byte(char hi, char lo, uint8_t *out)
{
    int a = (hi >= '0' && hi <= '9') ? (hi - '0') :
            (hi >= 'a' && hi <= 'f') ? (hi - 'a' + 10) :
            (hi >= 'A' && hi <= 'F') ? (hi - 'A' + 10) : -1;
    int b = (lo >= '0' && lo <= '9') ? (lo - '0') :
            (lo >= 'a' && lo <= 'f') ? (lo - 'a' + 10) :
            (lo >= 'A' && lo <= 'F') ? (lo - 'A' + 10) : -1;
    if (a < 0 || b < 0) return false;
    *out = (uint8_t)((a << 4) | b);
    return true;
}

static bool parse_sha256_fp(const char *s, uint8_t out_bin[32], char out_str[RTC_FINGERPRINT_STR_LEN])
{
    size_t idx = 0u;
    const char *p = s;
    while (*p && idx < 32u) {
        if (*p == ':' || *p == ' ') { ++p; continue; }
        if (!p[1]) return false;
        if (!parse_hex_byte(p[0], p[1], &out_bin[idx])) return false;
        ++idx;
        p += 2;
    }
    if (idx != 32u) return false;
    static const char hex[] = "0123456789ABCDEF";
    size_t pos = 0u;
    for (size_t i = 0; i < 32u; ++i) {
        if (i > 0u) out_str[pos++] = ':';
        out_str[pos++] = hex[out_bin[i] >> 4];
        out_str[pos++] = hex[out_bin[i] & 0x0Fu];
    }
    out_str[pos] = '\0';
    return true;
}

bool rtc_sdp_parse_candidate_attr(const char *attr, RtcCandidate *out)
{
    if (!attr || !out) return false;
    memset(out, 0, sizeof(*out));
    const char *p = attr;
    if (strncmp(p, "a=", 2) == 0) p += 2;
    if (strncmp(p, "candidate:", 10) == 0) p += 10;

    char found[32] = {0}, proto[16] = {0}, ip[64] = {0}, typ_kw[16] = {0}, typ[16] = {0};
    unsigned comp = 0u, prio = 0u, port = 0u;
    int matched = sscanf(p, "%31s %u %15s %u %63s %u %15s %15s",
                         found, &comp, proto, &prio, ip, &port, typ_kw, typ);
    if (matched < 6 || comp != 1u || port == 0u || port > 65535u) return false;

    /* Only UDP IPv4 candidates for now (portable across desktop + ESP32 lwIP). */
    for (char *c = proto; *c; ++c) *c = (char)tolower((unsigned char)*c);
    if (strcmp(proto, "udp") != 0) return false;

    uint8_t ip4[4];
    if (!rtc_parse_ipv4(ip, ip4)) return false;

    memcpy(out->addr.ip, ip4, 4);
    out->addr.family = 4u;
    out->addr.port = (uint16_t)port;
    out->priority = prio;
    snprintf(out->foundation, sizeof(out->foundation), "%.15s", found);
    if (matched >= 8 && strcmp(typ, "srflx") == 0) out->type = RTC_CAND_SRFLX;
    else if (matched >= 8 && strcmp(typ, "prflx") == 0) out->type = RTC_CAND_PRFLX;
    else out->type = RTC_CAND_HOST;
    return true;
}

static bool starts_with(const char *line, size_t len, const char *prefix)
{
    size_t plen = strlen(prefix);
    return len >= plen && strncmp(line, prefix, plen) == 0;
}

static void copy_trimmed(char *dst, size_t cap, const char *src, size_t len)
{
    while (len > 0u && (*src == ' ' || *src == '\t')) { ++src; --len; }
    while (len > 0u && (src[len - 1u] == '\r' || src[len - 1u] == '\n' || src[len - 1u] == ' ')) --len;
    if (len >= cap) len = cap - 1u;
    if (len > 0u) memcpy(dst, src, len);
    dst[len] = '\0';
}

bool rtc_sdp_parse(const char *sdp, size_t len, RtcSdpInfo *out)
{
    if (!sdp || !out) return false;
    if (len == 0u) len = strlen(sdp);
    memset(out, 0, sizeof(*out));
    out->audio_pt = RTC_AUDIO_OPUS_PT;
    out->audio_clock_rate = RTC_AUDIO_OPUS_RATE;
    out->audio_channels = 2u;
    out->sctp_port = 5000u;

    enum { SEC_SESSION = 0, SEC_AUDIO = 1, SEC_VIDEO = 2, SEC_APP = 3 } section = SEC_SESSION;

    size_t pos = 0u;
    while (pos < len) {
        size_t start = pos;
        while (pos < len && sdp[pos] != '\n') ++pos;
        size_t l = pos - start;
        if (pos < len && sdp[pos] == '\n') ++pos;
        while (l > 0u && sdp[start + l - 1u] == '\r') --l;
        const char *line = sdp + start;
        if (l < 2u) continue;

        if (starts_with(line, l, "m=audio ")) {
            section = SEC_AUDIO;
            out->has_audio = true;
            out->audio_dir = ASTER_RTC_DIR_SENDRECV;
            continue;
        }
        if (starts_with(line, l, "m=video ")) {
            section = SEC_VIDEO;
            out->has_video = true;
            out->video_dir = ASTER_RTC_DIR_SENDRECV;
            continue;
        }
        if (starts_with(line, l, "m=application ")) {
            section = SEC_APP;
            out->has_application = true;
            continue;
        }

        if (starts_with(line, l, "a=ice-ufrag:")) {
            if (!out->ufrag[0]) copy_trimmed(out->ufrag, sizeof(out->ufrag), line + 12, l - 12);
        } else if (starts_with(line, l, "a=ice-pwd:")) {
            if (!out->pwd[0]) copy_trimmed(out->pwd, sizeof(out->pwd), line + 10, l - 10);
        } else if (starts_with(line, l, "a=fingerprint:sha-256 ") || starts_with(line, l, "a=fingerprint:SHA-256 ")) {
            char tmp[128];
            copy_trimmed(tmp, sizeof(tmp), line + 22, l - 22);
            if (!out->has_fingerprint && parse_sha256_fp(tmp, out->fingerprint_bin, out->fingerprint)) {
                out->has_fingerprint = true;
            }
        } else if (starts_with(line, l, "a=setup:")) {
            char tmp[16];
            copy_trimmed(tmp, sizeof(tmp), line + 8, l - 8);
            if (strcmp(tmp, "active") == 0) out->setup = RTC_DTLS_ROLE_ACTIVE;
            else if (strcmp(tmp, "passive") == 0) out->setup = RTC_DTLS_ROLE_PASSIVE;
            else out->setup = RTC_DTLS_ROLE_ACTPASS;
        } else if (starts_with(line, l, "a=mid:")) {
            if (section == SEC_AUDIO && !out->audio_mid[0]) {
                copy_trimmed(out->audio_mid, sizeof(out->audio_mid), line + 6, l - 6);
            } else if (section == SEC_VIDEO && !out->video_mid[0]) {
                copy_trimmed(out->video_mid, sizeof(out->video_mid), line + 6, l - 6);
            } else if (section == SEC_APP && !out->app_mid[0]) {
                copy_trimmed(out->app_mid, sizeof(out->app_mid), line + 6, l - 6);
            }
        } else if (starts_with(line, l, "a=sctp-port:")) {
            char tmp[16];
            copy_trimmed(tmp, sizeof(tmp), line + 12, l - 12);
            unsigned p = (unsigned)strtoul(tmp, NULL, 10);
            if (p > 0u && p <= 65535u) out->sctp_port = (uint16_t)p;
        } else if (starts_with(line, l, "a=rtpmap:") && section == SEC_AUDIO) {
            char tmp[64];
            copy_trimmed(tmp, sizeof(tmp), line + 9, l - 9);
            unsigned pt = 0u, rate = 48000u, ch = 2u;
            char codec[32] = {0};
            if (sscanf(tmp, "%u %31[^/]/%u/%u", &pt, codec, &rate, &ch) >= 2) {
                for (char *c = codec; *c; ++c) *c = (char)tolower((unsigned char)*c);
                if (strcmp(codec, "opus") == 0 && pt < 128u) {
                    out->audio_pt = (uint8_t)pt;
                    out->audio_clock_rate = rate;
                    out->audio_channels = (uint8_t)ch;
                }
            }
        } else if (starts_with(line, l, "a=ssrc:") && section == SEC_AUDIO && out->remote_audio_ssrc == 0u) {
            char tmp[32];
            copy_trimmed(tmp, sizeof(tmp), line + 7, l - 7);
            out->remote_audio_ssrc = (uint32_t)strtoul(tmp, NULL, 10);
        } else if (starts_with(line, l, "a=candidate:")) {
            char tmp[192];
            copy_trimmed(tmp, sizeof(tmp), line, l);
            RtcCandidate cand;
            if (rtc_sdp_parse_candidate_attr(tmp, &cand) && out->candidate_count < RTC_MAX_CANDIDATES) {
                bool dup = false;
                for (size_t i = 0; i < out->candidate_count; ++i) {
                    if (rtc_udp_addr_equal(&out->candidates[i].addr, &cand.addr)) { dup = true; break; }
                }
                if (!dup) out->candidates[out->candidate_count++] = cand;
            }
        } else if (section == SEC_AUDIO) {
            if (l == 10u && strncmp(line, "a=sendrecv", 10) == 0) out->audio_dir = ASTER_RTC_DIR_SENDRECV;
            else if (l == 10u && strncmp(line, "a=sendonly", 10) == 0) out->audio_dir = ASTER_RTC_DIR_SENDONLY;
            else if (l == 10u && strncmp(line, "a=recvonly", 10) == 0) out->audio_dir = ASTER_RTC_DIR_RECVONLY;
            else if (l == 10u && strncmp(line, "a=inactive", 10) == 0) out->audio_dir = ASTER_RTC_DIR_INACTIVE;
        }
    }

    return out->ufrag[0] != '\0' && out->pwd[0] != '\0';
}
