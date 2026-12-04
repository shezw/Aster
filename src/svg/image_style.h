/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_SVG_IMAGE_STYLE_H
#define ASTER_SVG_IMAGE_STYLE_H
#include "document.h"
#include "../css/document_style.h"
#include "aster/image.h"
/* A shared image's style environment is reconfigured per concrete viewport.
 * No pointers to these computed styles may outlive a render transaction. */
AsterStatus svg_image_styles(AsterDocument *,double,double,CssDocumentStyle **);
AsterStatus svg_image_intrinsic(AsterDocument *,double *,double *,double *);
AsterStatus svg_image_natural_size(AsterDocument *,AsterImageSize *);
AsterStatus svg_image_concrete_size(AsterDocument *,double default_width,double default_height,double *width,double *height);
#endif
