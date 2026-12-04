/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CSS_BACKGROUND_RESOURCE_H
#define ASTER_CSS_BACKGROUND_RESOURCE_H
#include "background_image.h"
#include "../dom/image_resource.h"
/* URL layers only. The caller owns the request independently of the immutable
 * computed style, releases it on replacement/removal, and invalidates paint
 * on completion. No hidden img node, JS load/error event or layout is created. */
AsterStatus css_background_resource_load(AsterDocument *,const CssBackgroundImages *,size_t layer,
    DomImageLoaded,void *,DomImageLoad **);
#endif
