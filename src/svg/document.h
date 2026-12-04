/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_SVG_DOCUMENT_H
#define ASTER_SVG_DOCUMENT_H
#include "../dom/dom_internal.h"
/* No styles, renderer or JS dependency. Resource owns this private document;
 * it must be destroyed before its Aster instance, even after an OOM. */
typedef struct {
    AsterDocument document;
    uint64_t intrinsic_revision;
    double intrinsic_width,intrinsic_height,intrinsic_ratio;
    bool intrinsic_known;
} SvgImageDocument;
AsterStatus svg_document_decode(Aster *,const void *,size_t,const char *,AsterDocument **);
AsterStatus svg_document_load(Aster *,const char *,const char *,AsterDocument **);
bool svg_document_mime(const char *);
AsterNode *svg_document_root(AsterDocument *);
#endif
