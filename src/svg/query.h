/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_SVG_QUERY_H
#define ASTER_SVG_QUERY_H
#include "viewport.h"
typedef struct {
    AsterNode *node;
    CssComputed *style;
} SvgQueryAncestor;
typedef struct {
    SvgGeometryContext geometry;
    SvgViewport viewport;
    const CssComputed *style,*parent;
    SvgQueryAncestor *ancestors;
    size_t count;
    bool detached;
} SvgQueryContext;
/* Ancestor styles survive until end; they do not become render-tree entries. */
AsterStatus svg_query_begin(CssDocumentStyle *,AsterNode *,double,double,SvgViewportVisitor,void *,SvgQueryContext *);
void svg_query_end(SvgQueryContext *);
bool svg_query_connected(const AsterNode *);
/* Local shape predicate shared by view-backed and document-only callers.
 * cached may be NULL; temporary geometry always belongs to the query. */
AsterStatus svg_point_query(CssDocumentStyle *,AsterNode *,double,double,SvgViewportVisitor,void *,
    const SvgGeometry *cached,double x,double y,bool stroke,bool *);
/* No view, render target, or synthetic DOM attachment. Operations match the
 * document's view_svg_query bridge; matrix queries remain unresolved. */
AsterStatus svg_document_query(AsterNode *,unsigned,double out[6]);
#endif
