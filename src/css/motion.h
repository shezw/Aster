/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CSS_MOTION_H
#define ASTER_CSS_MOTION_H
#include "properties.h"
#include "easing.h"
#include "timing.h"
typedef struct CssMotionList CssMotionList;
typedef struct { CssMotionList *values[CSS_MOTION_PROPERTY_COUNT]; } CssMotionStyle;
typedef uint16_t CssMotionMask;
enum { CSS_MOTION_WIDTH_SLOT=8, CSS_MOTION_HEIGHT_SLOT, CSS_MOTION_TRANSLATE_SLOT, CSS_MOTION_FILTER_SLOT, CSS_MOTION_VALUE_COUNT,
       CSS_MOTION_COLOR_MASK=0xfc, CSS_MOTION_TRANSFORM_MASK=2|(1u<<CSS_MOTION_TRANSLATE_SLOT) };
/* Alpha animatable properties share compact per-effect masks. */
int css_motion_slot(CssProperty);
CssProperty css_motion_property(unsigned slot);
/* Supplemental computed lists are allocated only when non-initial. NULL list
 * denotes the property's one-item initial value; list values own their data. */
bool css_motion_valid(CssProperty,const CssSyntax *,CssRange);
AsterStatus css_motion_compute(Aster *,CssProperty,CssProperty source,const CssSyntax *,CssRange,const CssNumericContext *,CssMotionList **);
bool css_motion_shorthand_valid(CssProperty,const CssSyntax *,CssRange);
/* One comma-list item. Empty projected range means that longhand's initial. */
bool css_motion_project(CssProperty source,CssProperty,const CssSyntax *,CssRange,CssRange *);
AsterStatus css_motion_specified(Aster *,const CssSyntax *,const CssAssignment *,HtmlBuffer *);
/* Serialized longhand lists in css_property_longhands order. Unequal lengths
 * cannot represent the same declarations and yield an empty shorthand. */
AsterStatus css_motion_join(Aster *,CssProperty,const HtmlBuffer *,size_t,HtmlBuffer *);
AsterStatus css_motion_name_serialize(Aster *,AsterStringView,bool quoted,HtmlBuffer *);
void css_motion_retain(CssMotionList *);
void css_motion_release(CssMotionList *);
size_t css_motion_count(const CssMotionList *);
/* transition-property entry at index < css_motion_count(list). */
CssProperty css_motion_transition_property(const CssMotionList *list,size_t index);
double css_motion_number(const CssMotionList *,CssProperty,size_t);
CssEasing css_motion_easing(const CssMotionList *,size_t);
unsigned css_motion_keyword(const CssMotionList *,size_t);
AsterStringView css_motion_name(const CssMotionList *,CssProperty,size_t,bool *quoted);
AsterStatus css_motion_serialize(Aster *,const CssMotionList *,CssProperty,HtmlBuffer *);
#endif
