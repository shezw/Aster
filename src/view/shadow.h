/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_VIEW_SHADOW_H
#define ASTER_VIEW_SHADOW_H
#include "view_internal.h"
bool view_shadow_present(const ViewNode *);
uint8_t view_shadow_dynamic_mask(const ViewNode *);
static inline bool view_shadow_dynamic(const ViewNode *n){return view_shadow_dynamic_mask(n)!=0;}
AsterRect view_shadow_bounds(const ViewNode *,AsterRect);
AsterStatus view_shadow_bind_slot(AsterView *,uint32_t,AsterDrawNode *outset,AsterDrawNode *inset,bool background);
AsterStatus view_shadow_paint(AsterView *,const ViewNode *,uint32_t,AsterDrawNode *,double radius[4][2],bool inset,bool opaque_background,unsigned edges);
AsterStatus view_shadow_colors(AsterView *);
void view_shadow_unlink_subtree(AsterView *,uint32_t first,uint32_t end);
void view_shadow_clear(AsterView *);
#endif
