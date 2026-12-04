/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CANVAS_SURFACE_H
#define ASTER_CANVAS_SURFACE_H
#include "aster/image.h"

/* Private storage foundation, not the HTMLCanvasElement/2D context API.
 * A NULL bitmap represents initial black (transparent or opaque). Pixels are
 * allocated on a visible write, or a requested opaque source snapshot.
 * Each snapshot is immutable; the next write copies only if it is shared.
 * Owner-thread only. Dispose before destroying owner; release snapshots too. */
typedef struct {
    Aster *owner;
    AsterBitmap *bitmap;
    uint32_t width,height;
    uint64_t revision;
    bool opaque;
} CanvasSurface;

/* Init an uninitialized/disposed record. Failure leaves a disposable zero record. */
AsterStatus canvas_surface_init(CanvasSurface *,Aster *,uint32_t,uint32_t);
/* Reset always clears, including when dimensions are unchanged. Invalid size
 * leaves the old surface intact; accepted reset needs no pixel allocation. */
AsterStatus canvas_surface_reset(CanvasSurface *,uint32_t,uint32_t);
void canvas_surface_dispose(CanvasSurface *);
/* Retained immutable reference. A lazy opaque surface materializes once;
 * a transparent or zero-sized surface can return NULL without allocation. */
AsterStatus canvas_surface_snapshot(CanvasSurface *,AsterBitmap **);

/* Straight RGBA8 <-> native-endian premultiplied ARGB32. Origin is in canvas
 * pixels; input/output dimensions are nonnegative and already normalized by
 * the caller. Transparent black outside the surface; clipped writes are no-op.
 * Buffers must not overlap surface/snapshot storage. Stride/length in bytes.
 * These primitives ignore drawing state; clear is a raw pixel-region clear,
 * not the transformed/clipped Canvas clearRect operation. */
AsterStatus canvas_surface_read_rgba(const CanvasSurface *,int64_t,int64_t,
    uint32_t,uint32_t,uint8_t *,size_t stride,size_t length);
AsterStatus canvas_surface_put_rgba(CanvasSurface *,int64_t,int64_t,
    uint32_t,uint32_t,const uint8_t *,size_t stride,size_t length);
AsterStatus canvas_surface_clear(CanvasSurface *,int64_t,int64_t,uint32_t,uint32_t);
#endif
