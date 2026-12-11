/*
 * Aster | A S T E R
 * Fixed-Rate Integer Audio Mixer (PCM S16LE + 4-bit IMA-ADPCM) | 2026-12-09
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 */
#include "aster/audio_mixer.h"
#include "internal.h"
#include <string.h>

static const int8_t k_ima_index_table[16] = {
    -1, -1, -1, -1, 2, 4, 6, 8,
    -1, -1, -1, -1, 2, 4, 6, 8
};

static const int16_t k_ima_step_table[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31,
    34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143,
    157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658,
    724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024,
    3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899,
    15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767
};

static inline int16_t clamp_i16(int32_t v)
{
    if (v > 32767) return 32767;
    if (v < -32768) return -32768;
    return (int16_t)v;
}

static inline int32_t gain_to_q15(float g)
{
    if (!(g > 0.0f)) return 0;
    if (g > 2.0f) g = 2.0f;
    return (int32_t)(g * 32768.0f + 0.5f);
}

static inline int16_t ima_decode_nibble(uint8_t nibble, int32_t *predictor, int8_t *step_idx)
{
    int32_t step = k_ima_step_table[*step_idx];
    int32_t diff = step >> 3;
    if (nibble & 4u) diff += step;
    if (nibble & 2u) diff += step >> 1;
    if (nibble & 1u) diff += step >> 2;
    int32_t pred = *predictor + ((nibble & 8u) ? -diff : diff);
    if (pred > 32767) pred = 32767;
    if (pred < -32768) pred = -32768;
    *predictor = pred;
    int32_t idx = (int32_t)*step_idx + (int32_t)k_ima_index_table[nibble & 0x0Fu];
    if (idx < 0) idx = 0;
    if (idx > 88) idx = 88;
    *step_idx = (int8_t)idx;
    return (int16_t)pred;
}

typedef struct {
    bool             active;
    bool             loop;
    uint64_t         voice_id;
    uint64_t         user_tag;
    AsterAudioClipDesc clip;
    uint32_t         pos_frame;   /* Current integer source frame index. */
    uint32_t         frac_16;     /* 16-bit fractional position for linear resampling. */
    uint32_t         step_16_16;  /* Fixed-point 16.16 source frames per bus frame. */
    int32_t          gain_l_q15;
    int32_t          gain_r_q15;
    /* IMA-ADPCM sequential decode state (only 16 bytes for mono/stereo!) */
    int32_t          adpcm_pred[2];
    int8_t           adpcm_idx[2];
    uint32_t         adpcm_frame_in_blk;
    uint32_t         adpcm_blk_offset;
    int16_t          cur_s[2];
    int16_t          next_s[2];
    bool             have_cur;
} MixerVoice;

typedef struct {
    bool      active;
    bool      paused;
    uint32_t  stream_id;
    AsterRing *ring;
    uint32_t  sample_rate_hz;
    uint8_t   channels;
    int32_t   gain_q15;
    uint32_t  frac_16;
    uint32_t  step_16_16;
    int16_t   prev_s[2];
    int16_t   cur_s[2];
    bool      primed;
} MixerStream;

struct AsterAudioMixer {
    Aster    *owner;
    AsterLock lock;
    bool      has_lock;
    uint32_t sample_rate_hz;
    uint8_t  channels;
    uint8_t  max_voices;
    uint8_t  max_streams;
    int32_t  master_gain_q15;
    uint64_t next_voice_id;
    uint32_t next_stream_id;
    void   (*on_voice_ended)(void *user_ctx, uint64_t voice_id, uint64_t user_tag);
    void    *user_ctx;
    MixerVoice  voices[ASTER_AUDIO_MIXER_MAX_VOICES];
    MixerStream streams[ASTER_AUDIO_MIXER_MAX_STREAMS];
    int32_t     mix_buf[512]; /* Fixed stack/struct scratch: 256 stereo or 512 mono samples per chunk. */
};

static void voice_reset_decoder(MixerVoice *v)
{
    v->pos_frame = 0;
    v->frac_16 = 0;
    v->adpcm_pred[0] = v->adpcm_pred[1] = 0;
    v->adpcm_idx[0] = v->adpcm_idx[1] = 0;
    v->adpcm_frame_in_blk = 0;
    v->adpcm_blk_offset = 0;
    v->cur_s[0] = v->cur_s[1] = 0;
    v->next_s[0] = v->next_s[1] = 0;
    v->have_cur = false;
}

static bool voice_read_pcm_frame(const MixerVoice *v, uint32_t idx, int16_t out[2])
{
    if (idx >= v->clip.frame_count) return false;
    size_t ch = v->clip.channels;
    size_t byte_off = (size_t)idx * ch * 2u;
    if (byte_off + ch * 2u > v->clip.data_bytes) return false;
    const uint8_t *p = v->clip.data + byte_off;
    int16_t l = (int16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
    out[0] = l;
    out[1] = (ch == 2u) ? (int16_t)((uint16_t)p[2] | ((uint16_t)p[3] << 8)) : l;
    return true;
}

/* Decode next mono IMA-ADPCM frame sequentially (WAV IMA-ADPCM block format: 4B header + nibbles). */
static bool voice_step_adpcm_frame(MixerVoice *v, int16_t out[2])
{
    if (v->pos_frame >= v->clip.frame_count) return false;
    uint32_t blk_align = v->clip.block_align ? v->clip.block_align : (uint32_t)v->clip.data_bytes;
    if (blk_align < 4u) return false;
    uint32_t frames_per_blk = 1u + (blk_align - 4u) * 2u;
    if (v->adpcm_frame_in_blk == 0) {
        if (v->adpcm_blk_offset + 4u > v->clip.data_bytes) return false;
        const uint8_t *hdr = v->clip.data + v->adpcm_blk_offset;
        int16_t pred = (int16_t)((uint16_t)hdr[0] | ((uint16_t)hdr[1] << 8));
        int8_t idx = (int8_t)hdr[2];
        if (idx < 0) idx = 0;
        if (idx > 88) idx = 88;
        v->adpcm_pred[0] = pred;
        v->adpcm_idx[0] = idx;
        out[0] = out[1] = pred;
    } else {
        uint32_t nib_idx = v->adpcm_frame_in_blk - 1u;
        uint32_t byte_off = v->adpcm_blk_offset + 4u + (nib_idx >> 1);
        if (byte_off >= v->clip.data_bytes) return false;
        uint8_t byte = v->clip.data[byte_off];
        uint8_t nib = (nib_idx & 1u) ? (uint8_t)(byte >> 4) : (uint8_t)(byte & 0x0Fu);
        int16_t s = ima_decode_nibble(nib, &v->adpcm_pred[0], &v->adpcm_idx[0]);
        out[0] = out[1] = s;
    }
    ++v->pos_frame;
    ++v->adpcm_frame_in_blk;
    if (v->adpcm_frame_in_blk >= frames_per_blk) {
        v->adpcm_frame_in_blk = 0;
        v->adpcm_blk_offset += blk_align;
    }
    return true;
}

static bool voice_next_frame(MixerVoice *v, int16_t out[2])
{
    if (v->clip.format == ASTER_AUDIO_FMT_PCM_S16LE) {
        if (!voice_read_pcm_frame(v, v->pos_frame, out)) {
            if (!v->loop) return false;
            voice_reset_decoder(v);
            if (!voice_read_pcm_frame(v, 0, out)) return false;
        }
        ++v->pos_frame;
        return true;
    }
    if (v->clip.format == ASTER_AUDIO_FMT_IMA_ADPCM) {
        if (!voice_step_adpcm_frame(v, out)) {
            if (!v->loop) return false;
            voice_reset_decoder(v);
            if (!voice_step_adpcm_frame(v, out)) return false;
        }
        return true;
    }
    return false;
}

static void compute_pan_gains(float gain, float pan, uint8_t bus_ch, int32_t *gl, int32_t *gr)
{
    int32_t g = gain_to_q15(gain);
    if (bus_ch == 1u) {
        *gl = g;
        *gr = g;
        return;
    }
    if (pan < -1.0f) pan = -1.0f;
    if (pan > 1.0f) pan = 1.0f;
    float l_scale = (pan > 0.0f) ? (1.0f - pan) : 1.0f;
    float r_scale = (pan < 0.0f) ? (1.0f + pan) : 1.0f;
    *gl = (int32_t)((float)g * l_scale + 0.5f);
    *gr = (int32_t)((float)g * r_scale + 0.5f);
}

AsterStatus aster_audio_mixer_create(Aster *owner, const AsterAudioMixerConfig *cfg,
                                     AsterAudioMixer **out)
{
    if (!owner || !cfg || !out) return ASTER_INVALID;
    *out = NULL;
    if (cfg->sample_rate_hz < 8000u || cfg->sample_rate_hz > 192000u) return ASTER_INVALID;
    if (cfg->channels != 1u && cfg->channels != 2u) return ASTER_INVALID;

    AsterAudioMixer *m = (AsterAudioMixer *)aster_allocate(owner, sizeof(*m));
    if (!m) return ASTER_NOMEM;
    memset(m, 0, sizeof(*m));
    m->owner = owner;
    m->sample_rate_hz = cfg->sample_rate_hz;
    m->channels = cfg->channels;
    m->max_voices = (cfg->max_voices && cfg->max_voices <= ASTER_AUDIO_MIXER_MAX_VOICES)
                        ? cfg->max_voices : 8u;
    m->max_streams = (cfg->max_streams && cfg->max_streams <= ASTER_AUDIO_MIXER_MAX_STREAMS)
                         ? cfg->max_streams : 2u;
    m->master_gain_q15 = 32768;
    m->next_voice_id = 1u;
    m->next_stream_id = 1u;
    m->on_voice_ended = cfg->on_voice_ended;
    m->user_ctx = cfg->user_ctx;
    m->has_lock = aster_lock_init(owner, &m->lock, ASTER_LOCK_MUTEX);
    *out = m;
    return ASTER_OK;
}

void aster_audio_mixer_destroy(AsterAudioMixer *mixer)
{
    if (!mixer) return;
    Aster *owner = mixer->owner;
    if (mixer->has_lock) aster_lock_destroy(owner, &mixer->lock);
    aster_free(owner, mixer);
}

static inline void mixer_lock(AsterAudioMixer *m)
{
    if (m->has_lock) aster_lock_acquire(m->owner, &m->lock);
}

static inline void mixer_unlock(AsterAudioMixer *m)
{
    if (m->has_lock) aster_lock_release(m->owner, &m->lock);
}

void aster_audio_mixer_set_master_gain(AsterAudioMixer *mixer, float gain)
{
    if (!mixer) return;
    mixer_lock(mixer);
    mixer->master_gain_q15 = gain_to_q15(gain);
    mixer_unlock(mixer);
}

AsterStatus aster_audio_mixer_play_clip(AsterAudioMixer *mixer,
                                        const AsterAudioClipDesc *clip,
                                        const AsterAudioPlayParams *params,
                                        uint64_t *out_voice_id)
{
    if (!mixer || !clip || !clip->data || !clip->frame_count || !clip->sample_rate_hz)
        return ASTER_INVALID;
    if (clip->channels != 1u && clip->channels != 2u) return ASTER_INVALID;
    if (clip->format == ASTER_AUDIO_FMT_IMA_ADPCM && clip->channels != 1u) return ASTER_UNSUPPORTED;

    AsterAudioPlayParams p = { .gain = 1.0f, .pan = 0.0f, .playback_rate = 1.0f, .loop = false, .user_tag = 0 };
    if (params) p = *params;
    if (!(p.playback_rate > 0.0f)) p.playback_rate = 1.0f;
    if (p.playback_rate > 4.0f) p.playback_rate = 4.0f;

    mixer_lock(mixer);
    MixerVoice *slot = NULL;
    for (uint8_t i = 0; i < mixer->max_voices; ++i) {
        if (!mixer->voices[i].active) { slot = &mixer->voices[i]; break; }
    }
    if (!slot) {
        /* Voice stealing: evict oldest non-looping voice, else voice 0. */
        uint64_t oldest = UINT64_MAX;
        for (uint8_t i = 0; i < mixer->max_voices; ++i) {
            if (!mixer->voices[i].loop && mixer->voices[i].voice_id < oldest) {
                oldest = mixer->voices[i].voice_id;
                slot = &mixer->voices[i];
            }
        }
        if (!slot) slot = &mixer->voices[0];
    }

    uint64_t vid = mixer->next_voice_id++;
    memset(slot, 0, sizeof(*slot));
    slot->active = true;
    slot->loop = p.loop;
    slot->voice_id = vid;
    slot->user_tag = p.user_tag;
    slot->clip = *clip;
    double ratio = ((double)clip->sample_rate_hz * (double)p.playback_rate) / (double)mixer->sample_rate_hz;
    uint32_t step = (uint32_t)(ratio * 65536.0 + 0.5);
    if (!step) step = 1u;
    slot->step_16_16 = step;
    compute_pan_gains(p.gain, p.pan, mixer->channels, &slot->gain_l_q15, &slot->gain_r_q15);
    voice_reset_decoder(slot);
    if (out_voice_id) *out_voice_id = vid;
    mixer_unlock(mixer);
    return ASTER_OK;
}

void aster_audio_mixer_stop_voice(AsterAudioMixer *mixer, uint64_t voice_id)
{
    if (!mixer || !voice_id) return;
    mixer_lock(mixer);
    for (uint8_t i = 0; i < mixer->max_voices; ++i) {
        if (mixer->voices[i].active && mixer->voices[i].voice_id == voice_id) {
            mixer->voices[i].active = false;
            break;
        }
    }
    mixer_unlock(mixer);
}

void aster_audio_mixer_set_voice_gain(AsterAudioMixer *mixer, uint64_t voice_id, float gain)
{
    if (!mixer || !voice_id) return;
    mixer_lock(mixer);
    for (uint8_t i = 0; i < mixer->max_voices; ++i) {
        if (mixer->voices[i].active && mixer->voices[i].voice_id == voice_id) {
            compute_pan_gains(gain, 0.0f, mixer->channels,
                              &mixer->voices[i].gain_l_q15, &mixer->voices[i].gain_r_q15);
            break;
        }
    }
    mixer_unlock(mixer);
}

void aster_audio_mixer_stop_all_voices(AsterAudioMixer *mixer)
{
    if (!mixer) return;
    mixer_lock(mixer);
    for (uint8_t i = 0; i < mixer->max_voices; ++i) mixer->voices[i].active = false;
    mixer_unlock(mixer);
}

AsterStatus aster_audio_mixer_attach_stream(AsterAudioMixer *mixer,
                                            AsterRing *pcm_ring,
                                            uint32_t sample_rate_hz,
                                            uint8_t channels,
                                            float gain,
                                            uint32_t *out_stream_id)
{
    if (!mixer || !pcm_ring || !sample_rate_hz || (channels != 1u && channels != 2u))
        return ASTER_INVALID;
    mixer_lock(mixer);
    MixerStream *slot = NULL;
    for (uint8_t i = 0; i < mixer->max_streams; ++i) {
        if (!mixer->streams[i].active) { slot = &mixer->streams[i]; break; }
    }
    if (!slot) {
        mixer_unlock(mixer);
        return ASTER_LIMIT;
    }
    uint32_t sid = mixer->next_stream_id++;
    memset(slot, 0, sizeof(*slot));
    slot->active = true;
    slot->stream_id = sid;
    slot->ring = pcm_ring;
    slot->sample_rate_hz = sample_rate_hz;
    slot->channels = channels;
    slot->gain_q15 = gain_to_q15(gain);
    double ratio = (double)sample_rate_hz / (double)mixer->sample_rate_hz;
    uint32_t step = (uint32_t)(ratio * 65536.0 + 0.5);
    slot->step_16_16 = step ? step : 1u;
    if (out_stream_id) *out_stream_id = sid;
    mixer_unlock(mixer);
    return ASTER_OK;
}

void aster_audio_mixer_detach_stream(AsterAudioMixer *mixer, uint32_t stream_id)
{
    if (!mixer || !stream_id) return;
    mixer_lock(mixer);
    for (uint8_t i = 0; i < mixer->max_streams; ++i) {
        if (mixer->streams[i].active && mixer->streams[i].stream_id == stream_id) {
            mixer->streams[i].active = false;
            break;
        }
    }
    mixer_unlock(mixer);
}

void aster_audio_mixer_set_stream_gain(AsterAudioMixer *mixer, uint32_t stream_id, float gain)
{
    if (!mixer || !stream_id) return;
    mixer_lock(mixer);
    for (uint8_t i = 0; i < mixer->max_streams; ++i) {
        if (mixer->streams[i].active && mixer->streams[i].stream_id == stream_id) {
            mixer->streams[i].gain_q15 = gain_to_q15(gain);
            break;
        }
    }
    mixer_unlock(mixer);
}

void aster_audio_mixer_set_stream_paused(AsterAudioMixer *mixer, uint32_t stream_id, bool paused)
{
    if (!mixer || !stream_id) return;
    mixer_lock(mixer);
    for (uint8_t i = 0; i < mixer->max_streams; ++i) {
        if (mixer->streams[i].active && mixer->streams[i].stream_id == stream_id) {
            mixer->streams[i].paused = paused;
            break;
        }
    }
    mixer_unlock(mixer);
}

static bool stream_pull_frame(MixerStream *s, int16_t out[2])
{
    int16_t tmp[2] = {0, 0};
    uint32_t got = aster_ring_drain_i16(s->ring, tmp, (uint32_t)s->channels, NULL);
    if (got < (uint32_t)s->channels) return false;
    out[0] = tmp[0];
    out[1] = (s->channels == 2u) ? tmp[1] : tmp[0];
    return true;
}

uint32_t aster_audio_mixer_render(AsterAudioMixer *mixer, int16_t *out_pcm, uint32_t frame_count)
{
    if (!mixer || !out_pcm || !frame_count) return 0;

    uint64_t ended_ids[ASTER_AUDIO_MIXER_MAX_VOICES];
    uint64_t ended_tags[ASTER_AUDIO_MIXER_MAX_VOICES];
    uint32_t ended_cnt = 0;
    uint32_t active_sources = 0;

    uint32_t bus_ch = mixer->channels;
    uint32_t max_chunk = (uint32_t)(sizeof(mixer->mix_buf) / sizeof(mixer->mix_buf[0])) / bus_ch;

    mixer_lock(mixer);
    int32_t master = mixer->master_gain_q15;

    uint32_t done = 0;
    while (done < frame_count) {
        uint32_t chunk = frame_count - done;
        if (chunk > max_chunk) chunk = max_chunk;
        memset(mixer->mix_buf, 0, (size_t)chunk * bus_ch * sizeof(int32_t));

        /* 1. Mix polyphonic SFX voices */
        for (uint8_t i = 0; i < mixer->max_voices; ++i) {
            MixerVoice *v = &mixer->voices[i];
            if (!v->active) continue;
            if (done == 0) ++active_sources;

            if (v->step_16_16 == 65536u) {
                /* Fast path: exact native bus sample rate (0 resampling overhead!) */
                for (uint32_t f = 0; f < chunk; ++f) {
                    int16_t s[2];
                    if (!voice_next_frame(v, s)) {
                        v->active = false;
                        if (ended_cnt < ASTER_AUDIO_MIXER_MAX_VOICES) {
                            ended_ids[ended_cnt] = v->voice_id;
                            ended_tags[ended_cnt] = v->user_tag;
                            ++ended_cnt;
                        }
                        break;
                    }
                    if (bus_ch == 1u) {
                        int32_t mono = ((int32_t)s[0] + (int32_t)s[1]) >> 1;
                        mixer->mix_buf[f] += (mono * v->gain_l_q15) >> 15;
                    } else {
                        mixer->mix_buf[f * 2u]     += ((int32_t)s[0] * v->gain_l_q15) >> 15;
                        mixer->mix_buf[f * 2u + 1] += ((int32_t)s[1] * v->gain_r_q15) >> 15;
                    }
                }
            } else {
                /* Lightweight 16.16 fixed-point linear interpolation */
                if (!v->have_cur) {
                    if (!voice_next_frame(v, v->cur_s)) {
                        v->active = false;
                        if (ended_cnt < ASTER_AUDIO_MIXER_MAX_VOICES) {
                            ended_ids[ended_cnt] = v->voice_id;
                            ended_tags[ended_cnt] = v->user_tag;
                            ++ended_cnt;
                        }
                        continue;
                    }
                    if (!voice_next_frame(v, v->next_s)) {
                        v->next_s[0] = v->cur_s[0];
                        v->next_s[1] = v->cur_s[1];
                    }
                    v->have_cur = true;
                }
                for (uint32_t f = 0; f < chunk; ++f) {
                    int32_t frac = (int32_t)(v->frac_16 & 0xFFFFu);
                    int32_t l = (int32_t)v->cur_s[0] + ((((int32_t)v->next_s[0] - (int32_t)v->cur_s[0]) * frac) >> 16);
                    int32_t r = (int32_t)v->cur_s[1] + ((((int32_t)v->next_s[1] - (int32_t)v->cur_s[1]) * frac) >> 16);
                    if (bus_ch == 1u) {
                        int32_t mono = (l + r) >> 1;
                        mixer->mix_buf[f] += (mono * v->gain_l_q15) >> 15;
                    } else {
                        mixer->mix_buf[f * 2u]     += (l * v->gain_l_q15) >> 15;
                        mixer->mix_buf[f * 2u + 1] += (r * v->gain_r_q15) >> 15;
                    }
                    uint32_t adv = v->frac_16 + v->step_16_16;
                    uint32_t whole = adv >> 16;
                    v->frac_16 = adv & 0xFFFFu;
                    bool eof = false;
                    while (whole > 0) {
                        v->cur_s[0] = v->next_s[0];
                        v->cur_s[1] = v->next_s[1];
                        if (!voice_next_frame(v, v->next_s)) { eof = true; break; }
                        --whole;
                    }
                    if (eof) {
                        v->active = false;
                        if (ended_cnt < ASTER_AUDIO_MIXER_MAX_VOICES) {
                            ended_ids[ended_cnt] = v->voice_id;
                            ended_tags[ended_cnt] = v->user_tag;
                            ++ended_cnt;
                        }
                        break;
                    }
                }
            }
        }

        /* 2. Mix streaming PCM channels (BGM / TTS) */
        for (uint8_t i = 0; i < mixer->max_streams; ++i) {
            MixerStream *s = &mixer->streams[i];
            if (!s->active || s->paused) continue;
            if (done == 0) ++active_sources;

            if (s->step_16_16 == 65536u) {
                for (uint32_t f = 0; f < chunk; ++f) {
                    int16_t smp[2];
                    if (!stream_pull_frame(s, smp)) break;
                    if (bus_ch == 1u) {
                        int32_t mono = ((int32_t)smp[0] + (int32_t)smp[1]) >> 1;
                        mixer->mix_buf[f] += (mono * s->gain_q15) >> 15;
                    } else {
                        mixer->mix_buf[f * 2u]     += ((int32_t)smp[0] * s->gain_q15) >> 15;
                        mixer->mix_buf[f * 2u + 1] += ((int32_t)smp[1] * s->gain_q15) >> 15;
                    }
                }
            } else {
                if (!s->primed) {
                    if (!stream_pull_frame(s, s->prev_s)) continue;
                    if (!stream_pull_frame(s, s->cur_s)) { s->cur_s[0] = s->prev_s[0]; s->cur_s[1] = s->prev_s[1]; }
                    s->primed = true;
                }
                for (uint32_t f = 0; f < chunk; ++f) {
                    int32_t frac = (int32_t)(s->frac_16 & 0xFFFFu);
                    int32_t l = (int32_t)s->prev_s[0] + ((((int32_t)s->cur_s[0] - (int32_t)s->prev_s[0]) * frac) >> 16);
                    int32_t r = (int32_t)s->prev_s[1] + ((((int32_t)s->cur_s[1] - (int32_t)s->prev_s[1]) * frac) >> 16);
                    if (bus_ch == 1u) {
                        int32_t mono = (l + r) >> 1;
                        mixer->mix_buf[f] += (mono * s->gain_q15) >> 15;
                    } else {
                        mixer->mix_buf[f * 2u]     += (l * s->gain_q15) >> 15;
                        mixer->mix_buf[f * 2u + 1] += (r * s->gain_q15) >> 15;
                    }
                    uint32_t adv = s->frac_16 + s->step_16_16;
                    uint32_t whole = adv >> 16;
                    s->frac_16 = adv & 0xFFFFu;
                    bool underrun = false;
                    while (whole > 0) {
                        s->prev_s[0] = s->cur_s[0];
                        s->prev_s[1] = s->cur_s[1];
                        if (!stream_pull_frame(s, s->cur_s)) { underrun = true; break; }
                        --whole;
                    }
                    if (underrun) break;
                }
            }
        }

        /* 3. Apply master gain & saturate to int16_t */
        int16_t *dst = out_pcm + (size_t)done * bus_ch;
        uint32_t n_samples = chunk * bus_ch;
        for (uint32_t k = 0; k < n_samples; ++k) {
            int32_t v = (master == 32768) ? mixer->mix_buf[k] : ((mixer->mix_buf[k] * master) >> 15);
            dst[k] = clamp_i16(v);
        }
        done += chunk;
    }

    void (*cb)(void *, uint64_t, uint64_t) = mixer->on_voice_ended;
    void *cb_ctx = mixer->user_ctx;
    mixer_unlock(mixer);

    if (cb) {
        for (uint32_t i = 0; i < ended_cnt; ++i)
            cb(cb_ctx, ended_ids[i], ended_tags[i]);
    }
    return active_sources;
}
