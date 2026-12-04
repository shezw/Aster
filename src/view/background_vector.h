/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_VIEW_BACKGROUND_VECTOR_H
#define ASTER_VIEW_BACKGROUND_VECTOR_H
#include "background_paint.h"
#include "../css/background_geometry.h"
#include "../css/transform.h"
#include "../graphics/vector_texture.h"
/* The submitted graph owns copied geometry/styles; no SVG document or style
 * pointers escape the call. The returned image group can move independently
 * of the stationary background clip. No intermediate image is allocated. */
AsterStatus view_background_vector(AsterView *,AsterDocument *,AsterPath *,AsterDrawNode *,const CssBackgroundGeometry *,CssAffine,AsterDrawNode **);
AsterStatus view_background_vector_texture(AsterView *,AsterDocument *,const CssBackgroundGeometry *,AsterVectorTexture **);
#endif
