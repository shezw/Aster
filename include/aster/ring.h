/*
 * Aster | A S T E R
 * Parameterized SPSC RingBuffer for embedded high-rate sampling & streaming | 2026-12-06
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 */
#ifndef ASTER_RING_H
#define ASTER_RING_H

#include "aster/aster.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct AsterRing AsterRing;

typedef enum {
    /* Producer never stalls; oldest unread frames are overwritten when full.
     * Best for real-time waveforms, Mic PCM, and high-rate IMU telemetry. */
    ASTER_RING_OVERWRITE = 0,
    /* Producer keeps unread frames intact and drops incoming overflow frames. */
    ASTER_RING_DROP_NEW = 1,
    /* Lossless bounded buffer: producer receives actual written count (< req)
     * and records backpressure_count so UART/bus flow-control can pause. */
    ASTER_RING_BACKPRESSURE = 2
} AsterRingOverflow;

typedef enum {
    ASTER_RING_FMT_RAW_U8 = 0,
    ASTER_RING_FMT_I16_LE = 1,
    /* Compact 3-byte little-endian signed 24-bit samples (saves 25% RAM vs i32).
     * Unpacks sign-extended into int32_t on aster_ring_drain_i32(). */
    ASTER_RING_FMT_I24_LE = 2,
    ASTER_RING_FMT_I32_LE = 3,
    ASTER_RING_FMT_F32_LE = 4
} AsterRingSampleFormat;

typedef struct {
    /* Bytes per logical frame (>= 1). For I16_LE multiple of 2; I24_LE multiple
     * of 3; I32_LE / F32_LE multiple of 4. */
    uint32_t frame_bytes;
    /* Desired frame capacity. Rounded up to next power of two (>= 2). */
    uint32_t capacity_frames;
    /* Buffered frames threshold to trigger watermark wake (0 = disabled). */
    uint32_t watermark_frames;
    /* Hard ceiling on ring payload bytes (0 = no extra cap beyond AsterLimits). */
    size_t max_bytes;
    AsterRingOverflow overflow_policy;
    AsterRingSampleFormat sample_format;
    /* Optional ISR/cross-thread wake hook called once per watermark crossing. */
    void (*wake)(void *context);
    void *wake_context;
} AsterRingConfig;

typedef struct {
    uint64_t written_frames;
    uint64_t read_frames;
    uint64_t dropped_frames;
    uint64_t overrun_count;
    uint64_t backpressure_count;
    uint32_t high_watermark_frames;
    uint32_t buffered_frames;
    uint32_t capacity_frames;
    uint32_t frame_bytes;
    size_t capacity_bytes;
} AsterRingStats;

typedef struct {
    uint32_t frames_read;
    uint64_t dropped_delta;
    uint64_t overrun_delta;
    uint64_t total_dropped;
    uint64_t total_overruns;
    uint64_t total_backpressure;
} AsterRingDrainResult;

void aster_ring_config_init(AsterRingConfig *config);
AsterStatus aster_ring_create(Aster *instance, const AsterRingConfig *config,
                              AsterRing **out);
void aster_ring_destroy(AsterRing *ring);
const AsterRingConfig *aster_ring_config(const AsterRing *ring);

/* Producer-side (ISR or RTOS driver task safe; single producer only).
 * Returns the number of frames accepted into the ring. In OVERWRITE mode this
 * equals frame_count (capped to capacity_frames if frame_count > capacity). */
uint32_t aster_ring_write(AsterRing *ring, const void *frames, uint32_t frame_count);

/* Consumer-side (Aster owner-thread only; single consumer only).
 * Copies up to max_frames raw frames into out_frames without torn reads. */
uint32_t aster_ring_read(AsterRing *ring, void *out_frames, uint32_t max_frames,
                         AsterRingDrainResult *out_result);

/* Typed drain helpers (consumer-side). Sample counts are in scalar elements
 * (e.g. a 6-axis I16_LE IMU frame of 12 bytes holds 6 int16 samples).
 * aster_ring_drain_i32 unpacks I24_LE (3B/sample) or copies I32_LE (4B/sample). */
uint32_t aster_ring_drain_i16(AsterRing *ring, int16_t *out_samples,
                              uint32_t max_samples, AsterRingDrainResult *out_result);
uint32_t aster_ring_drain_i32(AsterRing *ring, int32_t *out_samples,
                              uint32_t max_samples, AsterRingDrainResult *out_result);
uint32_t aster_ring_drain_f32(AsterRing *ring, float *out_samples,
                              uint32_t max_samples, AsterRingDrainResult *out_result);

uint32_t aster_ring_available(const AsterRing *ring);
void aster_ring_stats(const AsterRing *ring, AsterRingStats *out);
void aster_ring_reset(AsterRing *ring);

/* Watermark notification latch (checked on Aster owner thread during pump). */
bool aster_ring_take_watermark(AsterRing *ring);
void aster_ring_rearm_watermark(AsterRing *ring);

const char *aster_ring_overflow_name(AsterRingOverflow policy);
bool aster_ring_overflow_from_name(const char *name, AsterRingOverflow *out);
const char *aster_ring_format_name(AsterRingSampleFormat fmt);
bool aster_ring_format_from_name(const char *name, AsterRingSampleFormat *out);

#ifdef __cplusplus
}
#endif

#endif /* ASTER_RING_H */
