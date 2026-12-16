/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CSS_PROPERTIES_H
#define ASTER_CSS_PROPERTIES_H
#include "values.h"
typedef enum {
#define P(id,name,initial,grammar,flags,keywords) CSS_##id,
#include "properties.def"
#undef P
#define S(id,name) CSS_##id,
#include "shorthands.def"
#undef S
    CSS_PROPERTY_COUNT,CSS_CUSTOM_PROPERTY,CSS_UNKNOWN_PROPERTY,
    CSS_LONGHAND_COUNT=CSS_MARGIN
} CssProperty;
#define CSS_PHYSICAL_COUNT CSS_MARGIN_BLOCK_START
#define CSS_LOGICAL_SIDE_COUNT (CSS_LONGHAND_COUNT-CSS_PHYSICAL_COUNT)
static inline bool css_logical_side(CssProperty p)
{return p>=CSS_PHYSICAL_COUNT && p<CSS_LONGHAND_COUNT;}
CssProperty css_box_physical(CssProperty,bool rtl);
bool css_mapping_conflict(CssProperty,CssProperty);
#define CSS_CORE_PROPERTY_COUNT CSS_TRANSITION_PROPERTY
#define CSS_MOTION_PROPERTY_END (CSS_ANIMATION_PLAY_STATE+1)
#define CSS_MOTION_PROPERTY_COUNT (CSS_MOTION_PROPERTY_END-CSS_CORE_PROPERTY_COUNT)
#if SVG_ENABLE
#define CSS_SVG_PROPERTY_BEGIN CSS_FILL
#define CSS_SVG_PROPERTY_COUNT (CSS_PHYSICAL_COUNT-CSS_SVG_PROPERTY_BEGIN)
#endif
typedef enum { CSS_WIDE_NONE,CSS_INITIAL,CSS_INHERIT,CSS_UNSET,CSS_REVERT,CSS_REVERT_LAYER } CssWide;
typedef enum {
    CSS_GRAMMAR_KEYWORD,CSS_GRAMMAR_COLOR,CSS_GRAMMAR_LENGTH,CSS_GRAMMAR_NUMBER,CSS_GRAMMAR_INTEGER,
    CSS_GRAMMAR_RADIUS,CSS_GRAMMAR_ALIGN,CSS_GRAMMAR_FONT_FAMILY,CSS_GRAMMAR_FONT_WEIGHT,
    CSS_GRAMMAR_FONT_STYLE,CSS_GRAMMAR_LINE_HEIGHT,CSS_GRAMMAR_TRANSFORM,CSS_GRAMMAR_TRANSLATE,CSS_GRAMMAR_ROTATE,CSS_GRAMMAR_SCALE,CSS_GRAMMAR_ORIGIN,CSS_GRAMMAR_CONTENT,CSS_GRAMMAR_MOTION,CSS_GRAMMAR_SHADOW,CSS_GRAMMAR_TEXT_SHADOW,CSS_GRAMMAR_BACKGROUND,CSS_GRAMMAR_FILTER,CSS_GRAMMAR_GRID_TRACKS,CSS_GRAMMAR_GRID_LINE,CSS_GRAMMAR_GRID_FLOW,CSS_GRAMMAR_GRID_AREAS,CSS_GRAMMAR_POSITION,CSS_GRAMMAR_OBJECT_FIT,CSS_GRAMMAR_ASPECT_RATIO,CSS_GRAMMAR_SCROLLBAR_GUTTER,CSS_GRAMMAR_TEXT_DECORATION_LINE,CSS_GRAMMAR_CONTAIN,CSS_GRAMMAR_COLOR_SCHEME,CSS_GRAMMAR_CONTAINER_NAME,CSS_GRAMMAR_SCROLL_SNAP_TYPE,CSS_GRAMMAR_SCROLL_SNAP_ALIGN,CSS_GRAMMAR_CLIP_PATH,CSS_GRAMMAR_CLIP
#if SVG_ENABLE
    ,CSS_GRAMMAR_SVG_PAINT,CSS_GRAMMAR_SVG_LENGTH,CSS_GRAMMAR_SVG_REFERENCE
#endif
} CssGrammar;
enum { CSS_VALUE_PERCENTAGE=1,CSS_VALUE_NONNEGATIVE=2,CSS_VALUE_INHERITED=4 };
typedef struct { const char *name,*initial,*keywords; CssGrammar grammar; unsigned flags; } CssPropertyInfo;
const CssPropertyInfo *css_property_info(CssProperty);
typedef enum {
    CSS_STATIC_NONE=0,
    CSS_STATIC_INITIAL,
    CSS_STATIC_KEYWORD,
    CSS_STATIC_NUMBER,
    CSS_STATIC_PERCENT,
    CSS_STATIC_COLOR,
    CSS_STATIC_CURRENT_COLOR,
    CSS_STATIC_DYNAMIC
} CssStaticKind;
typedef struct {
    uint8_t kind; /* CssStaticKind */
    uint16_t keyword,modifier;
    union { double number; float color[4]; } data;
} CssStaticValue;
typedef struct CssAssignment {
    CssProperty property,source;
    CssRange value,second;
    const char *literal;
    uint8_t static_kind; /* CssStaticKind */
    bool pending; /* var() shorthand: parse only after substitution. */
    uint16_t static_keyword,static_modifier;
    union { double number; float color[4]; } static_data;
} CssAssignment;
typedef struct { CssAssignment entries[CSS_LONGHAND_COUNT]; size_t count; } CssExpansion;
/* The implemented writing mode is horizontal-tb. RTL reverses the inline
 * direction, but does not change the physical axis. Keep declared names
 * distinct in CSSOM and map before the origin/specificity cascade. */
static inline CssProperty css_overscroll_physical(CssProperty p)
{
    if(p==CSS_OVERSCROLL_BEHAVIOR_INLINE)return CSS_OVERSCROLL_BEHAVIOR_X;
    if(p==CSS_OVERSCROLL_BEHAVIOR_BLOCK)return CSS_OVERSCROLL_BEHAVIOR_Y;
    return p;
}
CssProperty css_property_find(AsterStringView);
const char *css_property_name(CssProperty);
typedef struct {
    CssProperty property;
    const char *css_name,*idl_name;
} CssPropertyAlias;
extern const CssPropertyAlias css_property_aliases[];
const char *css_property_initial(CssProperty);
bool css_property_inherited(CssProperty);
CssWide css_wide(const CssSyntax *,CssRange);
size_t css_property_longhands(CssProperty,CssProperty out[CSS_LONGHAND_COUNT]);
/* Validation/expansion allocates nothing. A false result means discard the
 * entire declaration. The syntax arena must outlive returned token ranges. */
bool css_font_expansion(const CssSyntax *,CssRange,CssAssignment out[5]);
bool css_expand(CssProperty,const CssSyntax *,CssRange,CssExpansion *);
/* Longhand grammar only; does not accept CSS-wide keywords or var(). */
bool css_property_value_valid(CssProperty,const CssSyntax *,CssRange);
#endif
