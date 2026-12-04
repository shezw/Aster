/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_SVG_WALK_H
#define ASTER_SVG_WALK_H
#include "render.h"
#include "reference.h"
#include "instance.h"
/* Geometry traversal has no graphics entry-point references. A renderer
 * supplies these callbacks only when a drawing target exists. */
typedef struct SvgWalk SvgWalk;
typedef struct {
    AsterStatus (*group)(SvgWalk *,AsterDrawNode *,AsterDrawNode **);
    AsterStatus (*viewport_clip)(SvgWalk *,AsterDrawNode *,double,double);
    AsterStatus (*clip)(SvgWalk *,const CssComputed *,SvgViewport,SvgBounds,AsterDrawNode *);
    AsterStatus (*shape)(SvgWalk *,const CssComputed *,SvgViewport,SvgBounds,const SvgGeometry *,AsterDrawNode *);
    AsterStatus (*transform)(AsterDrawNode *,SvgMatrix);
    AsterStatus (*opacity)(AsterDrawNode *,double);
} SvgDrawOps;
typedef struct Ancestor {const AsterNode *node;const struct Ancestor *parent;} Ancestor;
typedef struct SvgWalk {Aster *owner;AsterGraphics *graphics;CssDocumentStyle *styles;const CssComputed *root_style;double css_width,css_height;size_t visited;SvgReferenceVisitor reference;void *context;
    const CssSelectorTree *instance;const Ancestor *ancestor;SvgReferences references;SvgViewportVisitor viewport;void *viewport_context;
    AsterNode *query_target;
    const CssComputed *query_style;
    bool detached;
    SvgScene *record,*cached;uint32_t current,parent,view_index,cursor;
#if XML_ENABLE
    bool image;
#endif
    const SvgDrawOps *draw;
} SvgWalk;
typedef SvgWalk Render;
typedef SvgViewport Viewport;
AsterStatus svg_walk_traverse(SvgWalk *,AsterNode *,double,double,AsterDrawNode *);
#endif
