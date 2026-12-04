/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_SVG_REFERENCE_H
#define ASTER_SVG_REFERENCE_H
#include "element.h"
/* Borrowed nodes in a traversal-local ID index; no DOM mutation or I/O may
 * occur while it is in use. The first duplicate in document order wins. */
typedef struct {
    AsterDocument *document;
    AsterNode **slots;
    size_t capacity;
    char *url;
    bool indexed;
} SvgReferences;
AsterStringView svg_href(const AsterNode *);
/* NOT_FOUND: absent/empty ID; UNSUPPORTED: another document or non-SVG target.
 * A reference never starts a resource request. All allocated storage is owned
 * by the document's Aster instance and must be released after the traversal. */
AsterStatus svg_reference_find(SvgReferences *,AsterStringView,AsterNode **);
void svg_references_destroy(SvgReferences *);
#endif
