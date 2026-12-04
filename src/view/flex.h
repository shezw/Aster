/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_VIEW_FLEX_H
#define ASTER_VIEW_FLEX_H
#include "view_internal.h"
typedef struct {
    uint32_t node;
    double order,base,hypothetical,minimum,maximum,grow,shrink,target,violation;
    double decoration[2],margin[4],cross,measured_width,measured_height;
    bool auto_margin[4],frozen,basis_definite,measured_layout;
} ViewFlexItem;
/* Resolves one line. All dimensions are inner content sizes; decoration and
 * margin are added only for free-space accounting. No allocation. */
void view_flex_resolve(ViewFlexItem *,size_t count,double main,double gap,unsigned start,unsigned end);
#endif
