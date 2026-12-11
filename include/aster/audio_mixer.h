/*
 * Aster | A S T E R
 * Zero-Dependency Fixed-Rate Integer Audio Mixer (PCM S16LE + IMA-ADPCM) | 2026-12-09
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 *
 * Designed for MCU (BK7258/ESP32-S3 ~2.5KB SRAM) and low-latency Linux ALSA hw:0,0:
 *   - 0 malloc / 0 float in the audio render callback (aster_audio_mixer_render)
 *   - Polyphonic SFX voice pool (PCM S16LE + 4-bit IMA-ADPCM, Q15 gain, optional linear rate)
 *   - Streaming PCM channels (BGM / TTS) fed via lock-free AsterRing
 */
#ifndef ASTER_AUDIO_MIXER_H
#define ASTER_AUDIO_MIXER_H

#include "aster.h"
#include "media.h"
#include "ring.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct AsterAudioMixer AsterAudioMixer;

#define ASTER_AUDIO_MIXER_MAX_VOICES  16u
#define ASTER_AUDIO_MIXER_MAX_STREAMS 4u

typedef struct {
    uint32_t sample_rate_hz; /* Output bus rate (e.g. 16000, 22050, 24000, 48000). */
    uint8_t  channels;       /* 1 (mono) or 2 (stereo). */
    uint8_t  max_voices;     /* 1..ASTER_AUDIO_MIXER_MAX_VOICES (0 -> default 8). */
    uint8_t  max_streams;    /* 1..ASTER_AUDIO_MIXER_MAX_STREAMS (0 -> default 2). */
    uint8_t  reserved;
    void   (*on_voice_ended)(void *user_ctx, uint64_t voice_id, uint64_t user_tag);
    void    *user_ctx;
} AsterAudioMixerConfig;

AsterStatus aster_audio_mixer_create(Aster *owner, const AsterAudioMixerConfig *cfg,
                                     AsterAudioMixer **out);
void        aster_audio_mixer_destroy(AsterAudioMixer *mixer);

/* Master output gain [0.0 .. 2.0] (thread-safe). */
void aster_audio_mixer_set_master_gain(AsterAudioMixer *mixer, float gain);

/* Polyphonic SFX voice control (thread-safe; safe to call from JS/UI thread). */
AsterStatus aster_audio_mixer_play_clip(AsterAudioMixer *mixer,
                                        const AsterAudioClipDesc *clip,
                                        const AsterAudioPlayParams *params,
                                        uint64_t *out_voice_id);
void aster_audio_mixer_stop_voice(AsterAudioMixer *mixer, uint64_t voice_id);
void aster_audio_mixer_set_voice_gain(AsterAudioMixer *mixer, uint64_t voice_id, float gain);
void aster_audio_mixer_stop_all_voices(AsterAudioMixer *mixer);

/* Streaming PCM channel control (for BGM / TTS decoders feeding an AsterRing of int16_t PCM). */
AsterStatus aster_audio_mixer_attach_stream(AsterAudioMixer *mixer,
                                            AsterRing *pcm_ring,
                                            uint32_t sample_rate_hz,
                                            uint8_t channels,
                                            float gain,
                                            uint32_t *out_stream_id);
void aster_audio_mixer_detach_stream(AsterAudioMixer *mixer, uint32_t stream_id);
void aster_audio_mixer_set_stream_gain(AsterAudioMixer *mixer, uint32_t stream_id, float gain);
void aster_audio_mixer_set_stream_paused(AsterAudioMixer *mixer, uint32_t stream_id, bool paused);

/* Real-time render entry (call from I2S DMA / ALSA / CoreAudio task).
 * Writes frame_count interleaved int16_t frames into out_pcm (frame_count * channels samples).
 * Guaranteed zero heap allocation; returns active voice + stream count mixed. */
uint32_t aster_audio_mixer_render(AsterAudioMixer *mixer, int16_t *out_pcm, uint32_t frame_count);

#ifdef __cplusplus
}
#endif

#endif /* ASTER_AUDIO_MIXER_H */
