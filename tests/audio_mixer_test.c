/*
 * Aster | A S T E R
 * Fixed-Rate Integer Audio Mixer Unit Tests (PCM S16LE, IMA-ADPCM, Ring Stream) | 2026-12-09
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 */
#include "aster/audio_mixer.h"
#include "posix.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        return 1; \
    } \
} while (0)

typedef struct {
    uint32_t ended_count;
    uint64_t last_voice_id;
    uint64_t last_tag;
} EndedTracker;

static void on_ended(void *ctx, uint64_t voice_id, uint64_t tag)
{
    EndedTracker *t = (EndedTracker *)ctx;
    ++t->ended_count;
    t->last_voice_id = voice_id;
    t->last_tag = tag;
}

/* Minimal IMA-ADPCM mono block encoder for verifying real 4-bit ADPCM decode accuracy. */
static const int16_t k_steps[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31,
    34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143,
    157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658,
    724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024,
    3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899,
    15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767
};
static const int8_t k_idx_tab[16] = { -1,-1,-1,-1,2,4,6,8,-1,-1,-1,-1,2,4,6,8 };

static size_t encode_ima_block(const int16_t *pcm, uint32_t frames, uint8_t *out)
{
    int32_t pred = pcm[0];
    int32_t idx = 0;
    out[0] = (uint8_t)(pred & 0xff);
    out[1] = (uint8_t)((pred >> 8) & 0xff);
    out[2] = (uint8_t)idx;
    out[3] = 0;
    size_t pos = 4u;
    for (uint32_t i = 1; i < frames; i += 2u) {
        uint8_t byte = 0;
        for (unsigned k = 0; k < 2u; ++k) {
            int16_t target = (i + k < frames) ? pcm[i + k] : pcm[frames - 1u];
            int32_t diff = (int32_t)target - pred;
            uint8_t nib = 0;
            if (diff < 0) { nib = 8u; diff = -diff; }
            int32_t step = k_steps[idx];
            int32_t delta = step >> 3;
            if (diff >= step) { nib |= 4u; diff -= step; delta += step; }
            if (diff >= (step >> 1)) { nib |= 2u; diff -= (step >> 1); delta += (step >> 1); }
            if (diff >= (step >> 2)) { nib |= 1u; delta += (step >> 2); }
            pred += (nib & 8u) ? -delta : delta;
            if (pred > 32767) pred = 32767;
            if (pred < -32768) pred = -32768;
            idx += k_idx_tab[nib];
            if (idx < 0) idx = 0;
            if (idx > 88) idx = 88;
            if (k == 0) byte = nib;
            else byte |= (uint8_t)(nib << 4);
        }
        out[pos++] = byte;
    }
    return pos;
}

int main(void)
{
    AsterConfig cfg;
    aster_config_init(&cfg);
    cfg.platform = aster_posix_platform();
    cfg.memory_limit = 8u * 1024u * 1024u;
    Aster *a = NULL;
    CHECK(aster_create(&cfg, &a) == ASTER_OK);

    EndedTracker tracker = {0};
    AsterAudioMixerConfig mcfg = {
        .sample_rate_hz = 24000u,
        .channels = 2u,
        .max_voices = 6u,
        .max_streams = 2u,
        .on_voice_ended = on_ended,
        .user_ctx = &tracker
    };
    AsterAudioMixer *mx = NULL;
    CHECK(aster_audio_mixer_create(a, &mcfg, &mx) == ASTER_OK);

    /* 1. Polyphonic PCM S16LE mixing + stereo pan + saturation */
    int16_t dc_hi[64];
    for (int i = 0; i < 64; ++i) dc_hi[i] = 20000;
    AsterAudioClipDesc pcm_clip = {
        .format = ASTER_AUDIO_FMT_PCM_S16LE,
        .sample_rate_hz = 24000u,
        .channels = 1u,
        .frame_count = 64u,
        .data = (const uint8_t *)dc_hi,
        .data_bytes = sizeof(dc_hi),
        .flags = ASTER_AUDIO_CLIP_BORROWED
    };
    uint64_t v1 = 0, v2 = 0;
    AsterAudioPlayParams p_left  = { .gain = 1.0f, .pan = -1.0f, .playback_rate = 1.0f, .loop = false, .user_tag = 101 };
    AsterAudioPlayParams p_right = { .gain = 1.0f, .pan =  1.0f, .playback_rate = 1.0f, .loop = false, .user_tag = 202 };
    CHECK(aster_audio_mixer_play_clip(mx, &pcm_clip, &p_left, &v1) == ASTER_OK);
    CHECK(aster_audio_mixer_play_clip(mx, &pcm_clip, &p_right, &v2) == ASTER_OK);
    int16_t out[128 * 2];
    uint32_t active = aster_audio_mixer_render(mx, out, 32u);
    CHECK(active == 2u);
    /* Left pan -> L=20000, R=0; Right pan -> L=0, R=20000 => Sum: L=20000, R=20000 */
    CHECK(out[0] >= 19990 && out[0] <= 20010);
    CHECK(out[1] >= 19990 && out[1] <= 20010);

    /* Render past clip end -> both voices finish and notify callback */
    (void)aster_audio_mixer_render(mx, out, 64u);
    CHECK(tracker.ended_count == 2u);
    CHECK(tracker.last_tag == 101 || tracker.last_tag == 202);

    /* 2. Saturation clamping with 2 overlapping 24000-amplitude clips */
    int16_t hot[32];
    for (int i = 0; i < 32; ++i) hot[i] = 24000;
    AsterAudioClipDesc hot_clip = {
        .format = ASTER_AUDIO_FMT_PCM_S16LE, .sample_rate_hz = 24000u, .channels = 1u,
        .frame_count = 32u, .data = (const uint8_t *)hot, .data_bytes = sizeof(hot)
    };
    AsterAudioPlayParams p_center = { .gain = 1.0f, .pan = 0.0f, .playback_rate = 1.0f };
    CHECK(aster_audio_mixer_play_clip(mx, &hot_clip, &p_center, NULL) == ASTER_OK);
    CHECK(aster_audio_mixer_play_clip(mx, &hot_clip, &p_center, NULL) == ASTER_OK);
    (void)aster_audio_mixer_render(mx, out, 32u);
    CHECK(out[0] == 32767 && out[1] == 32767);
    (void)aster_audio_mixer_render(mx, out, 16u); /* drain completion */

    /* 3. 4-bit IMA-ADPCM real decode test (sine wave @ 24kHz) */
    int16_t sine[129];
    for (int i = 0; i < 129; ++i)
        sine[i] = (int16_t)(16000.0 * sin(2.0 * 3.14159265 * (double)i / 32.0));
    uint8_t adpcm_blk[128];
    size_t blk_sz = encode_ima_block(sine, 129u, adpcm_blk);
    AsterAudioClipDesc adpcm_clip = {
        .format = ASTER_AUDIO_FMT_IMA_ADPCM,
        .sample_rate_hz = 24000u,
        .channels = 1u,
        .block_align = (uint16_t)blk_sz,
        .frame_count = 129u,
        .data = adpcm_blk,
        .data_bytes = blk_sz,
        .flags = ASTER_AUDIO_CLIP_BORROWED
    };
    CHECK(aster_audio_mixer_play_clip(mx, &adpcm_clip, &p_center, NULL) == ASTER_OK);
    (void)aster_audio_mixer_render(mx, out, 128u);
    /* Verify decoded ADPCM waveform correlates closely with original sine */
    double err_sum = 0.0;
    for (int i = 0; i < 128; ++i) err_sum += fabs((double)out[i * 2] - (double)sine[i]);
    double mean_err = err_sum / 128.0;
    CHECK(mean_err < 1200.0);
    (void)aster_audio_mixer_render(mx, out, 16u);

    /* 4. Streaming BGM channel via AsterRing + concurrent SFX resampling (16kHz -> 24kHz) */
    AsterRingConfig rcfg;
    aster_ring_config_init(&rcfg);
    rcfg.frame_bytes = 2u; /* mono int16_t */
    rcfg.capacity_frames = 256u;
    rcfg.sample_format = ASTER_RING_FMT_I16_LE;
    AsterRing *bgm_ring = NULL;
    CHECK(aster_ring_create(a, &rcfg, &bgm_ring) == ASTER_OK);
    int16_t bgm_samples[128];
    for (int i = 0; i < 128; ++i) bgm_samples[i] = 5000;
    CHECK(aster_ring_write(bgm_ring, bgm_samples, 128u) == 128u);

    uint32_t sid = 0;
    CHECK(aster_audio_mixer_attach_stream(mx, bgm_ring, 24000u, 1u, 0.5f, &sid) == ASTER_OK);

    int16_t sfx_16k[64];
    for (int i = 0; i < 64; ++i) sfx_16k[i] = 4000;
    AsterAudioClipDesc clip_16k = {
        .format = ASTER_AUDIO_FMT_PCM_S16LE, .sample_rate_hz = 16000u, .channels = 1u,
        .frame_count = 64u, .data = (const uint8_t *)sfx_16k, .data_bytes = sizeof(sfx_16k)
    };
    CHECK(aster_audio_mixer_play_clip(mx, &clip_16k, &p_center, NULL) == ASTER_OK);
    active = aster_audio_mixer_render(mx, out, 48u);
    CHECK(active == 2u);
    /* Expected: 5000 * 0.5 (BGM) + 4000 * 1.0 (16kHz resampled SFX) = ~6500 */
    CHECK(out[10] >= 6400 && out[10] <= 6600);

    aster_audio_mixer_detach_stream(mx, sid);
    aster_ring_destroy(bgm_ring);
    aster_audio_mixer_destroy(mx);
    aster_destroy(a);
    printf("[audio_mixer_test] ALL 4 mixer suites (PCM, saturation, IMA-ADPCM mean_err=%.1f, Ring+SRC) PASSED\n", mean_err);
    return 0;
}
