/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_DOM_IMAGE_H
#define ASTER_DOM_IMAGE_H
#include "dom_internal.h"
#include "aster/image.h"
/* Borrowed until the next mutation/task; callers retaining a draw resource
 * must use the immutable bitmap reference API. */
AsterBitmap *dom_image_bitmap(const AsterNode *);
AsterBitmap *dom_image_ensure_resolution(const AsterNode *,uint32_t need_w,uint32_t need_h);
#if SVG_ENABLE && XML_ENABLE
AsterDocument *dom_image_vector(const AsterNode *);
#endif
bool dom_image_has_content(const AsterNode *);
AsterStringView dom_image_source(const AsterNode *);
AsterNode *dom_image_dimensions(AsterNode *);
double dom_image_css_length(const AsterNode *,double pixels);
bool dom_image_complete(const AsterNode *);
bool dom_image_broken(const AsterNode *);
#endif
