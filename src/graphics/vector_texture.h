/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_VECTOR_TEXTURE_H
#define ASTER_VECTOR_TEXTURE_H
#include "raster.h"
typedef struct AsterVectorTexture AsterVectorTexture;
/* A virtual bitmap of a prepared retained scene. Four LRU pixel tiles use at
 * most 64 KiB, independent of virtual dimensions and repetition count. Small
 * images allocate only their needed cells. The scene is owned by the texture;
 * callers populate it before sampling and must not change its root transform.
 * Pixel tiles and the offscreen scene belong to the instance memory budget. */
AsterStatus aster_vector_texture_create(AsterGraphics *,double,double,AsterVectorTexture **);
AsterGraphics *aster_vector_texture_scene(AsterVectorTexture *);
void aster_vector_texture_destroy(AsterVectorTexture *);
/* A pixel footprint in source coordinates selects a sufficient raster scale.
 * Does not paint. Call before fetching texels for that footprint. */
AsterStatus aster_vector_texture_prepare(AsterVectorTexture *,const AsterRasterSpan *);
AsterStatus aster_vector_texture_samples(AsterVectorTexture *,uint32_t **);
void aster_vector_texture_invalidate(AsterVectorTexture *);
AsterImageSize aster_vector_texture_size(const AsterVectorTexture *);
/* May render one bounded tile into a distinct scene. Propagate all failures;
 * a failed tile is never marked valid. Indices must lie inside virtual size. */
/* Borrowed until the next texture fetch or prepare. */
AsterStatus aster_vector_texture_row(AsterVectorTexture *,uint32_t,uint32_t,const uint32_t **,uint32_t *);
AsterStatus aster_vector_texture_texel(AsterVectorTexture *,uint32_t,uint32_t,uint32_t *);
#endif
