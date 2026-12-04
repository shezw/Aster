/* Aster | CSS table formatting context | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_VIEW_TABLE_H
#define ASTER_VIEW_TABLE_H
#include "view_internal.h"
static inline bool view_is_table(const ViewNode *node)
{
    return node->style && (node->kind==VIEW_BLOCK || node->kind==VIEW_ATOMIC) &&
        (node->style->values[CSS_DISPLAY].keyword==CSS_DISPLAY_TABLE || node->style->values[CSS_DISPLAY].keyword==CSS_DISPLAY_INLINE_TABLE);
}
AsterStatus view_table_intrinsics(AsterView *,uint32_t,unsigned);
AsterStatus view_table_layout(AsterView *,uint32_t,double,unsigned);
#endif
