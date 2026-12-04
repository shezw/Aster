/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_SVG_INSTANCE_H
#define ASTER_SVG_INSTANCE_H
#include "../css/document_style.h"
#include "../css/selector_internal.h"
/* Source document styles must be flushed first. The caller owns the temporary
 * computed style and destroys it after rendering the instance descendants.
 * The source node's cached computed style and DOM links are not modified. */
AsterStatus svg_instance_style(CssDocumentStyle *,AsterNode *,const CssSelectorTree *,const CssComputed *parent,CssComputed **);
/* Query-only style: shares cascade/variables/inline/presentation handling but
 * never enrolls a detached node in layout, animation or computed-style caches. */
AsterStatus svg_query_style(CssDocumentStyle *,AsterNode *,const CssSelectorTree *,
    const CssComputed *parent,const CssComputed *root,CssComputed **);
#endif
