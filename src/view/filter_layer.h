/* Aster | A S T E R | 2026-11-20
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_VIEW_FILTER_LAYER_H
#define ASTER_VIEW_FILTER_LAYER_H
#include "view_internal.h"
#include "../css/filter.h"
typedef struct ViewFilterLayer ViewFilterLayer;
AsterStatus view_filter_scene(AsterView *,AsterGraphics **);
void view_filter_clear(AsterView *);
AsterStatus view_filter_composite(AsterView *,uint32_t,AsterGraphics *,const CssFilterList *,AsterDrawNode *);
static inline bool view_has_filter(const ViewNode *n)
{ return n->kind!=VIEW_TEXT && n->style && n->style->values[CSS_FILTER].kind==CSS_COMPUTED_FILTER; }
static inline bool view_has_backdrop(const ViewNode *n)
{
#if BACKDROP_FILTER_ENABLE
    return n->kind!=VIEW_TEXT && n->style && n->style->values[CSS_BACKDROP_FILTER].kind==CSS_COMPUTED_FILTER;
#else
    (void)n;return false;
#endif
}
double view_filter_scale(const AsterView *,uint32_t);
AsterStatus view_filter_ops(AsterView *,uint32_t,const CssFilterList *,double,const AsterFilterOp **,AsterFilterOp **);
AsterStatus view_filter_tiles(Aster *,const AsterFilterOp *,size_t,AsterFilterRead,AsterFilterEdge,void *,double,double,AsterImage *);
#endif
