/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_VIEW_BACKGROUND_SAMPLE_H
#define ASTER_VIEW_BACKGROUND_SAMPLE_H
#include "../css/background_geometry.h"
#include "../css/gradient.h"
#include "../css/transform.h"
#include "../graphics/raster.h"
#include "../graphics/vector_texture.h"
/* Bitmap/gradient inputs are prepared before submission. Vector sources may
 * populate a bounded budgeted cache and propagate render/allocation failures.
 * The enclosing paint record owns all source references and cache state. */
typedef struct {
    struct ViewCompositor *compositor;
    uint64_t version;
    CssBackgroundGeometry geometry;
    CssGradientUsed gradient;
    AsterBitmap *bitmap;
    AsterVectorTexture *vector;
    unsigned gradient_samples[2]; /* Native gradient texture density relative to the device. */
    CssAffine map; /* Path local coordinates -> positioning-area coordinates. */
} ViewBackgroundSample;
AsterStatus view_background_gradient_texture(AsterGraphics *,ViewBackgroundSample *,AsterDrawNode **,bool);
bool view_background_minify_span(const ViewBackgroundSample *,const AsterRasterSpan *,uint32_t *,AsterStatus *);
AsterStatus view_background_sample(const void *,const AsterRasterSpan *,uint32_t *);
#endif
