/* Aster | CSS Grid layout | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_VIEW_GRID_H
#define ASTER_VIEW_GRID_H
#include "view_internal.h"
#include "grid_tracks.h"
#include "grid_areas.h"
#include <limits.h>
#define VIEW_GRID_AUTO INT_MIN
enum { GRID_COLUMNS,GRID_ROWS };
typedef struct { int start,span; } ViewGridRange;
typedef struct { uint32_t node; int order; ViewGridRange axis[2]; } ViewGridItem;
typedef struct {
    int explicit_count,first,end;
    unsigned axis;
    const CssGridTracks *list;
    const CssGridAreas *areas;
} ViewGridExtent;
ViewGridRange view_grid_range(const CssComputed *,CssProperty start,const ViewGridExtent *);
AsterStatus view_grid_place(Aster *,ViewGridItem *,size_t,ViewGridExtent axes[2],bool columns_first,bool dense);
AsterStatus view_grid_used_value(void *,AsterNode *,unsigned pseudo,unsigned property,HtmlBuffer *);
AsterStatus view_grid_intrinsics(AsterView *,uint32_t,unsigned);
AsterStatus view_grid_layout(AsterView *,uint32_t,double,const ViewOverride *,unsigned);
#endif
