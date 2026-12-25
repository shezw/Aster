/*
 * Aster | A S T E R
 * Portable C11 WebRTC Audio / Opus Codec & Media Bridge | 2026-12-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 */
#include "rtc_stack.h"
#include "aster/ring.h"
#if defined(ASTER_RTC_OPUS_ENABLE) && ASTER_RTC_OPUS_ENABLE
#include "opus.h"
#endif
#include <string.h>

enum {
    AUDIO_CAP_RING_BYTES = 16384,
    AUDIO_OPUS_MAX_FRAME = 960,  /* 20 ms @ 48 kHz mono */
    AUDIO_WORK_RATE      = 16000 /* 16 kHz mono: ideal for voice AI + ESP32-S3 CPU, RTP TS still 960/20ms per RFC 7587 */
};

struct RtcAudioBridge {
    Aster *owner;
    uint32_t codec_rate_hz;
    uint8_t  channels;

    /* Capture (Mic -> Encoder -> RTP) */
    const AsterMediaAudioIn *audio_in;
    AsterMediaAudioTrack    *in_track;
    uint32_t                 in_rate_hz;
    uint8_t                  in_channels;
    AsterRing               *cap_ring;
    bool                     capturing;

    /* Playback (RTP -> Decoder -> Speaker / LiveStream) */
    const AsterMediaAudioOut *audio_out;
    AsterMediaAudioTrack     *out_track;
    uint32_t                  out_rate_hz;
    uint8_t                   out_channels;
    bool                      playing;
    char                      remote_stream_id[64];

#if defined(ASTER_RTC_OPUS_ENABLE) && ASTER_RTC_OPUS_ENABLE
    OpusEncoder *enc;
    OpusDecoder *dec;
#endif
    uint64_t encoded_frames;
    uint64_t decoded_frames;
    uint64_t lost_packets;
    uint64_t plc_frames;
    uint16_t expected_rx_seq;
    bool     has_rx_seq;
    uint64_t last_rx_ns;
};

static size_t resample_mono_s16(const int16_t *src, size_t src_frames, uint32_t src_rate,
                                int16_t *dst, size_t dst_cap, uint32_t dst_rate)
{
    if (!src || !dst || src_frames == 0u || src_rate == 0u || dst_rate == 0u) return 0u;
    if (src_rate == dst_rate) {
        size_t n = src_frames < dst_cap ? src_frames : dst_cap;
        memcpy(dst, src, n * sizeof(int16_t));
        return n;
    }
    size_t out_frames = (size_t)(((uint64_t)src_frames * (uint64_t)dst_rate) / (uint64_t)src_rate);
    if (out_frames > dst_cap) out_frames = dst_cap;
    for (size_t i = 0; i < out_frames; ++i) {
        uint64_t pos_fp = ((uint64_t)i * (uint64_t)src_rate * 256u) / (uint64_t)dst_rate;
        size_t idx = (size_t)(pos_fp >> 8);
        uint32_t frac = (uint32_t)(pos_fp & 0xFFu);
        if (idx >= src_frames) idx = src_frames - 1u;
        size_t next = (idx + 1u < src_frames) ? (idx + 1u) : idx;
        int32_t a = src[idx];
        int32_t b = src[next];
        dst[i] = (int16_t)(a + (((b - a) * (int32_t)frac) >> 8));
    }
    return out_frames;
}

RtcAudioBridge *rtc_audio_create(Aster *owner, uint32_t codec_rate_hz, uint8_t channels)
{
    if (!owner) return NULL;
    RtcAudioBridge *ab = (RtcAudioBridge *)aster_allocate(owner, sizeof(*ab));
    if (!ab) return NULL;
    memset(ab, 0, sizeof(*ab));
    ab->owner = owner;
    ab->codec_rate_hz = (codec_rate_hz == 16000u || codec_rate_hz == 24000u || codec_rate_hz == 48000u)
                        ? codec_rate_hz : AUDIO_WORK_RATE;
    ab->channels = (channels == 2u) ? 2u : 1u;

    AsterRingConfig rcfg;
    aster_ring_config_init(&rcfg);
    rcfg.frame_bytes = sizeof(int16_t);
    /* Keep uplink capture ring tight (~128ms @ 16kHz) so mic audio never queues stale latency! */
    rcfg.capacity_frames = 2048u;
    rcfg.overflow_policy = ASTER_RING_OVERWRITE;
    rcfg.sample_format = ASTER_RING_FMT_I16_LE;
    if (aster_ring_create(owner, &rcfg, &ab->cap_ring) != ASTER_OK) {
        aster_free(owner, ab);
        return NULL;
    }

#if defined(ASTER_RTC_OPUS_ENABLE) && ASTER_RTC_OPUS_ENABLE
    int enc_size = opus_encoder_get_size(1);
    int dec_size = opus_decoder_get_size(1);
    ab->enc = (OpusEncoder *)aster_allocate(owner, (size_t)enc_size);
    ab->dec = (OpusDecoder *)aster_allocate(owner, (size_t)dec_size);
    if (!ab->enc || !ab->dec) {
        rtc_audio_destroy(ab);
        return NULL;
    }
    if (opus_encoder_init(ab->enc, (opus_int32)ab->codec_rate_hz, 1, OPUS_APPLICATION_VOIP) != OPUS_OK ||
        opus_decoder_init(ab->dec, (opus_int32)ab->codec_rate_hz, 1) != OPUS_OK) {
        rtc_audio_destroy(ab);
        return NULL;
    }
    (void)opus_encoder_ctl(ab->enc, OPUS_SET_BITRATE(24000));
#if defined(MCU_OPTIMIZE) && MCU_OPTIMIZE
    (void)opus_encoder_ctl(ab->enc, OPUS_SET_COMPLEXITY(1)); /* Lowest CPU on ESP32-S3 */
#else
    (void)opus_encoder_ctl(ab->enc, OPUS_SET_COMPLEXITY(3));
#endif
    (void)opus_encoder_ctl(ab->enc, OPUS_SET_SIGNAL(OPUS_SIGNAL_VOICE));
    (void)opus_encoder_ctl(ab->enc, OPUS_SET_INBAND_FEC(1));
#endif
    return ab;
}

void rtc_audio_destroy(RtcAudioBridge *ab)
{
    if (!ab) return;
    rtc_audio_stop_capture(ab);
    rtc_audio_stop_playback(ab);
#if defined(ASTER_RTC_OPUS_ENABLE) && ASTER_RTC_OPUS_ENABLE
    if (ab->enc) { aster_free(ab->owner, ab->enc); ab->enc = NULL; }
    if (ab->dec) { aster_free(ab->owner, ab->dec); ab->dec = NULL; }
#endif
    if (ab->cap_ring) { aster_ring_destroy(ab->cap_ring); ab->cap_ring = NULL; }
    aster_free(ab->owner, ab);
}

AsterStatus rtc_audio_start_capture(RtcAudioBridge *ab)
{
    if (!ab) return ASTER_INVALID;
    if (ab->capturing) return ASTER_OK;
    const AsterMediaAudioIn *ain = aster_media_get_audio_in(ab->owner);
    if (!ain || !ain->open_track) {
        /* No hardware mic registered (e.g. headless test); ring still accepts push_test_pcm(). */
        ab->in_rate_hz = ab->codec_rate_hz;
        ab->in_channels = 1u;
        ab->capturing = true;
        return ASTER_OK;
    }
    AsterMediaAudioTrackConfig cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.sample_rate_hz = ain->preferred_rate_hz ? ain->preferred_rate_hz : ab->codec_rate_hz;
    cfg.channels = 1u;
    cfg.format = ASTER_AUDIO_FMT_PCM_S16LE;
    cfg.period_frames = (cfg.sample_rate_hz * RTC_AUDIO_FRAME_MS) / 1000u;

    AsterStatus st = ain->open_track(ain->context, &cfg, ab->cap_ring, &ab->in_track);
    if (st != ASTER_OK) return st;
    if (ain->start) {
        st = ain->start(ain->context, ab->in_track);
        if (st != ASTER_OK) {
            if (ain->close_track) ain->close_track(ain->context, ab->in_track);
            ab->in_track = NULL;
            return st;
        }
    }
    ab->audio_in = ain;
    ab->in_rate_hz = cfg.sample_rate_hz;
    ab->in_channels = cfg.channels;
    ab->capturing = true;
    return ASTER_OK;
}

void rtc_audio_stop_capture(RtcAudioBridge *ab)
{
    if (!ab || !ab->capturing) return;
    if (ab->audio_in && ab->in_track) {
        if (ab->audio_in->stop) (void)ab->audio_in->stop(ab->audio_in->context, ab->in_track);
        if (ab->audio_in->close_track) ab->audio_in->close_track(ab->audio_in->context, ab->in_track);
    }
    ab->audio_in = NULL;
    ab->in_track = NULL;
    ab->capturing = false;
}

AsterStatus rtc_audio_start_playback(RtcAudioBridge *ab, const char *remote_stream_id)
{
    if (!ab) return ASTER_INVALID;
    if (remote_stream_id) {
        size_t n = strlen(remote_stream_id);
        if (n >= sizeof(ab->remote_stream_id)) n = sizeof(ab->remote_stream_id) - 1u;
        memcpy(ab->remote_stream_id, remote_stream_id, n);
        ab->remote_stream_id[n] = '\0';
    }
    if (ab->playing) return ASTER_OK;

    const AsterMediaAudioOut *aout = aster_media_get_audio_out(ab->owner);
    if (aout && aout->open_track && aout->write_frames) {
        AsterMediaAudioTrackConfig cfg;
        memset(&cfg, 0, sizeof(cfg));
        cfg.sample_rate_hz = aout->preferred_rate_hz ? aout->preferred_rate_hz : ab->codec_rate_hz;
        cfg.channels = 1u;
        cfg.format = ASTER_AUDIO_FMT_PCM_S16LE;
        cfg.period_frames = (cfg.sample_rate_hz * RTC_AUDIO_FRAME_MS) / 1000u;

        if (aout->open_track(aout->context, &cfg, NULL, NULL, &ab->out_track) == ASTER_OK) {
            if (aout->start) (void)aout->start(aout->context, ab->out_track);
            ab->audio_out = aout;
            ab->out_rate_hz = cfg.sample_rate_hz;
            ab->out_channels = cfg.channels;
        }
    }
    ab->playing = true;
    return ASTER_OK;
}

void rtc_audio_stop_playback(RtcAudioBridge *ab)
{
    if (!ab || !ab->playing) return;
    if (ab->audio_out && ab->out_track) {
        if (ab->audio_out->stop) (void)ab->audio_out->stop(ab->audio_out->context, ab->out_track);
        if (ab->audio_out->close_track) ab->audio_out->close_track(ab->audio_out->context, ab->out_track);
    }
    ab->audio_out = NULL;
    ab->out_track = NULL;
    ab->playing = false;
}

AsterStatus rtc_audio_push_test_pcm(RtcAudioBridge *ab, const int16_t *pcm,
                                    uint32_t frames, uint32_t sample_rate_hz)
{
    if (!ab || !ab->cap_ring || !pcm || frames == 0u) return ASTER_INVALID;
    if (sample_rate_hz == 0u) sample_rate_hz = ab->codec_rate_hz;
    ab->in_rate_hz = sample_rate_hz;
    uint32_t w = aster_ring_write(ab->cap_ring, pcm, frames);
    return w > 0u ? ASTER_OK : ASTER_BUSY;
}

size_t rtc_audio_poll_encode(RtcAudioBridge *ab, uint8_t *out_payload, size_t cap,
                             uint32_t *out_ts_delta)
{
    if (!ab || !ab->cap_ring || !out_payload || cap < 64u) return 0u;
    uint32_t in_rate = ab->in_rate_hz ? ab->in_rate_hz : ab->codec_rate_hz;
    uint32_t need_in_frames = (in_rate * RTC_AUDIO_FRAME_MS) / 1000u;
    if (need_in_frames > AUDIO_OPUS_MAX_FRAME) return 0u;
    if (aster_ring_available(ab->cap_ring) < need_in_frames) return 0u;

    int16_t raw_in[AUDIO_OPUS_MAX_FRAME];
    int16_t resampled[AUDIO_OPUS_MAX_FRAME];
    uint32_t got = aster_ring_read(ab->cap_ring, raw_in, need_in_frames, NULL);
    if (got < need_in_frames) return 0u;

    size_t enc_frames = (size_t)((ab->codec_rate_hz * RTC_AUDIO_FRAME_MS) / 1000u);
    size_t got_res = resample_mono_s16(raw_in, need_in_frames, in_rate,
                                       resampled, enc_frames, ab->codec_rate_hz);
    if (got_res < enc_frames) {
        memset(resampled + got_res, 0, (enc_frames - got_res) * sizeof(int16_t));
    }
#if defined(MCU_OPTIMIZE) && MCU_OPTIMIZE
    /* Half-duplex echo gate ONLY on MCUs without local AEC; when the AudioIn
     * provider advertises ASTER_AUDIO_IN_CAP_AEC, keep mic continuously open for
     * true full-duplex voice barge-in! */
    if (ab->audio_in && (ab->audio_in->caps & ASTER_AUDIO_IN_CAP_AEC) == 0u &&
        ab->last_rx_ns != 0u &&
        aster_now_ns(ab->owner) - ab->last_rx_ns < UINT64_C(500000000)) {
        memset(resampled, 0, enc_frames * sizeof(int16_t));
    }
#endif

    /* RFC 7587: Opus RTP clock is always 48000 Hz, so 20 ms = 960 ticks regardless of encode rate. */
    if (out_ts_delta) *out_ts_delta = 960u;

#if defined(ASTER_RTC_OPUS_ENABLE) && ASTER_RTC_OPUS_ENABLE
    int n = opus_encode(ab->enc, resampled, (int)enc_frames, out_payload, (opus_int32)cap);
    if (n > 0) {
        ++ab->encoded_frames;
        return (size_t)n;
    }
    return 0u;
#else
    /* Compact PCM16 fallback when Opus is disabled at build time. */
    size_t bytes = enc_frames * sizeof(int16_t);
    if (bytes > cap) bytes = cap;
    memcpy(out_payload, resampled, bytes);
    ++ab->encoded_frames;
    return bytes;
#endif
}

static void play_decoded_pcm(RtcAudioBridge *ab, const int16_t *pcm, size_t frames)
{
    if (!ab || !pcm || frames == 0u) return;
    ab->decoded_frames += (uint64_t)frames;
    if (ab->audio_out && ab->out_track && ab->audio_out->write_frames) {
        int16_t out_pcm[AUDIO_OPUS_MAX_FRAME * 3];
        size_t out_n = resample_mono_s16(pcm, frames, ab->codec_rate_hz,
                                         out_pcm, sizeof(out_pcm) / sizeof(out_pcm[0]),
                                         ab->out_rate_hz ? ab->out_rate_hz : ab->codec_rate_hz);
        uint32_t written = 0u;
        (void)ab->audio_out->write_frames(ab->audio_out->context, ab->out_track,
                                          out_pcm, (uint32_t)out_n, &written);
    } else if (ab->remote_stream_id[0]) {
        (void)aster_media_live_stream_push_audio_pcm(ab->owner, ab->remote_stream_id,
                                                     ab->codec_rate_hz, 1u,
                                                     pcm, (uint32_t)frames);
    }
}

AsterStatus rtc_audio_decode_and_play(RtcAudioBridge *ab, uint8_t payload_type,
                                      uint16_t rtp_seq,
                                      const uint8_t *payload, size_t len)
{
    (void)payload_type;
    if (!ab || !payload || len == 0u) return ASTER_INVALID;

    int16_t pcm[AUDIO_OPUS_MAX_FRAME];
    size_t frames = 0u;
    size_t frame_samples = (size_t)((ab->codec_rate_hz * RTC_AUDIO_FRAME_MS) / 1000u);
    if (frame_samples == 0u || frame_samples > AUDIO_OPUS_MAX_FRAME) frame_samples = 320u;

    /* Detect RTP sequence gaps and recover via Opus In-Band FEC / PLC (RFC 6716) */
    if (ab->has_rx_seq) {
        int16_t diff = (int16_t)(rtp_seq - ab->expected_rx_seq);
        if (diff < 0 && diff > -64) {
            /* Late duplicate / out-of-order old packet; drop cleanly. */
            return ASTER_OK;
        }
        if (diff > 0 && diff <= 32) {
            ab->lost_packets += (uint64_t)diff;
#if defined(ASTER_RTC_OPUS_ENABLE) && ASTER_RTC_OPUS_ENABLE
            int conceal = diff > 4 ? 4 : (int)diff;
            for (int c = 0; c < conceal; ++c) {
                int n = 0;
                if (c == conceal - 1 && diff == 1) {
                    /* Attempt Opus In-Band FEC recovery from current packet first */
                    n = opus_decode(ab->dec, payload, (opus_int32)len, pcm, (int)frame_samples, 1);
                } else {
                    n = opus_decode(ab->dec, NULL, 0, pcm, (int)frame_samples, 0);
                }
                if (n > 0) {
                    ab->plc_frames += (uint64_t)n;
                    play_decoded_pcm(ab, pcm, (size_t)n);
                }
            }
#endif
        }
    }
    ab->expected_rx_seq = (uint16_t)(rtp_seq + 1u);
    ab->has_rx_seq = true;

#if defined(ASTER_RTC_OPUS_ENABLE) && ASTER_RTC_OPUS_ENABLE
    int dec_n = opus_decode(ab->dec, payload, (opus_int32)len, pcm, AUDIO_OPUS_MAX_FRAME, 0);
    if (dec_n <= 0) return ASTER_CORRUPT;
    frames = (size_t)dec_n;
#else
    frames = len / sizeof(int16_t);
    if (frames > AUDIO_OPUS_MAX_FRAME) frames = AUDIO_OPUS_MAX_FRAME;
    memcpy(pcm, payload, frames * sizeof(int16_t));
#endif

    /* Only trigger MCU echo gate when remote AI audio actually has audible speech
     * (peak > 600 / -35 dBFS), never on silent comfort-noise / DTX RTP packets! */
    int32_t peak = 0;
    for (size_t i = 0; i < frames; i += 4u) {
        int32_t v = pcm[i];
        if (v < 0) v = -v;
        if (v > peak) peak = v;
    }
    if (peak > 600) {
        ab->last_rx_ns = aster_now_ns(ab->owner);
    }
    play_decoded_pcm(ab, pcm, frames);
    return ASTER_OK;
}

uint64_t rtc_audio_decoded_frames(const RtcAudioBridge *ab)
{
    return ab ? ab->decoded_frames : 0u;
}

uint64_t rtc_audio_lost_packets(const RtcAudioBridge *ab)
{
    return ab ? ab->lost_packets : 0u;
}

uint64_t rtc_audio_plc_frames(const RtcAudioBridge *ab)
{
    return ab ? ab->plc_frames : 0u;
}
