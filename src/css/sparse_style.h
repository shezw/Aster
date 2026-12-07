/* Aster | Sparse computed style data | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CSS_SPARSE_STYLE_H
#define ASTER_CSS_SPARSE_STYLE_H
#include "computed.h"
enum { CSS_TEXT_DECORATION_UNDERLINE=1, CSS_TEXT_DECORATION_OVERLINE=2, CSS_TEXT_DECORATION_LINE_THROUGH=4 };
enum { CSS_CONTAIN_SIZE=1, CSS_CONTAIN_INLINE_SIZE=2, CSS_CONTAIN_LAYOUT=4, CSS_CONTAIN_STYLE=8, CSS_CONTAIN_PAINT=16 };
enum { CSS_SCHEME_LIGHT=1, CSS_SCHEME_DARK=2, CSS_SCHEME_DARK_FIRST=4, CSS_SCHEME_ONLY=8 };
enum { CSS_SNAP_AXIS_NONE=0, CSS_SNAP_AXIS_X=1, CSS_SNAP_AXIS_Y=2, CSS_SNAP_AXIS_BLOCK=3, CSS_SNAP_AXIS_INLINE=4, CSS_SNAP_AXIS_BOTH=5 };
enum { CSS_SNAP_STRICT_PROXIMITY=0, CSS_SNAP_STRICT_MANDATORY=1 };
enum { CSS_SNAP_ALIGN_NONE=0, CSS_SNAP_ALIGN_START=1, CSS_SNAP_ALIGN_END=2, CSS_SNAP_ALIGN_CENTER=3 };
#define CSS_SPARSE_END CSS_VIEW_TRANSITION_NAME
typedef struct CssSparseStyle {
    Aster *owner;
    size_t references,count;
    uint64_t mask;
    CssComputedValue values[];
} CssSparseStyle;
const CssComputedValue *css_sparse_value(const CssComputed *,CssProperty);
AsterStatus css_sparse_style_compute(CssComputed *,const CssCascadeResult *,const CssComputed *,const CssNumericContext *,const AsterNode *);
void css_sparse_style_release(CssSparseStyle *);
bool css_sparse_style_equal(const CssSparseStyle *,const CssSparseStyle *);
#endif
