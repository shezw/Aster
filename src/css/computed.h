/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CSS_COMPUTED_H
#define ASTER_CSS_COMPUTED_H
#include "cascade.h"
#include "transform.h"
#include "motion.h"
#include "length_blend.h"
/* Ordinals follow the grammar keyword lists in properties.def.
 * Guarded at compile time in properties.c and token-verified in css_computed_test.c. */
typedef enum {
    CSS_DISPLAY_NONE=0, CSS_DISPLAY_INLINE=1, CSS_DISPLAY_BLOCK=2, CSS_DISPLAY_INLINE_BLOCK=3,
    CSS_DISPLAY_FLEX=4, CSS_DISPLAY_INLINE_FLEX=5, CSS_DISPLAY_FLOW_ROOT=6,
    CSS_DISPLAY_GRID=7, CSS_DISPLAY_INLINE_GRID=8, CSS_DISPLAY_CONTENTS=9,
    CSS_DISPLAY_TABLE=10, CSS_DISPLAY_INLINE_TABLE, CSS_DISPLAY_TABLE_ROW_GROUP,
    CSS_DISPLAY_TABLE_HEADER_GROUP, CSS_DISPLAY_TABLE_FOOTER_GROUP, CSS_DISPLAY_TABLE_ROW,
    CSS_DISPLAY_TABLE_CELL, CSS_DISPLAY_TABLE_CAPTION, CSS_DISPLAY_TABLE_COLUMN, CSS_DISPLAY_TABLE_COLUMN_GROUP,
    CSS_DISPLAY_LIST_ITEM=20
} CssTableDisplay;
enum {
    CSS_POSITION_STATIC=0, CSS_POSITION_RELATIVE=1, CSS_POSITION_ABSOLUTE=2, CSS_POSITION_FIXED=3, CSS_POSITION_STICKY=4,
    CSS_BOX_SIZING_CONTENT_BOX=0, CSS_BOX_SIZING_BORDER_BOX=1,
    CSS_OVERFLOW_VISIBLE=0, CSS_OVERFLOW_HIDDEN=1, CSS_OVERFLOW_CLIP=2, CSS_OVERFLOW_SCROLL=3, CSS_OVERFLOW_AUTO=4,
    CSS_DIRECTION_LTR=0, CSS_DIRECTION_RTL=1,
    CSS_FLEX_DIRECTION_ROW=0, CSS_FLEX_DIRECTION_ROW_REVERSE=1, CSS_FLEX_DIRECTION_COLUMN=2, CSS_FLEX_DIRECTION_COLUMN_REVERSE=3,
    CSS_FLEX_WRAP_NOWRAP=0, CSS_FLEX_WRAP_WRAP=1, CSS_FLEX_WRAP_WRAP_REVERSE=2,
    CSS_ALIGN_ITEMS_NORMAL=0, CSS_ALIGN_ITEMS_STRETCH=1, CSS_ALIGN_ITEMS_START=2, CSS_ALIGN_ITEMS_END=3,
    CSS_ALIGN_ITEMS_CENTER=4, CSS_ALIGN_ITEMS_FLEX_START=5, CSS_ALIGN_ITEMS_FLEX_END=6,
    CSS_ALIGN_ITEMS_SELF_START=7, CSS_ALIGN_ITEMS_SELF_END=8, CSS_ALIGN_ITEMS_BASELINE=9,
    CSS_ALIGN_SELF_AUTO=0,
    CSS_ALIGN_CONTENT_NORMAL=0, CSS_ALIGN_CONTENT_SPACE_BETWEEN=6, CSS_ALIGN_CONTENT_STRETCH=9,
    CSS_JUSTIFY_CONTENT_SPACE_BETWEEN=8,
    CSS_TEXT_OVERFLOW_CLIP=0, CSS_TEXT_OVERFLOW_ELLIPSIS=1,
    CSS_TEXT_TRANSFORM_NONE=0,
    CSS_WHITE_SPACE_NORMAL=0, CSS_WHITE_SPACE_PRE=1, CSS_WHITE_SPACE_NOWRAP=2,
    CSS_WHITE_SPACE_PRE_WRAP=3, CSS_WHITE_SPACE_PRE_LINE=4, CSS_WHITE_SPACE_BREAK_SPACES=5,
    CSS_TEXT_ALIGN_START=0, CSS_TEXT_ALIGN_END=1, CSS_TEXT_ALIGN_LEFT=2, CSS_TEXT_ALIGN_RIGHT=3,
    CSS_TEXT_ALIGN_CENTER=4, CSS_TEXT_ALIGN_JUSTIFY=5, CSS_TEXT_ALIGN_MATCH_PARENT=6,
    CSS_VERTICAL_ALIGN_BASELINE=0, CSS_VERTICAL_ALIGN_TOP=3, CSS_VERTICAL_ALIGN_MIDDLE=5, CSS_VERTICAL_ALIGN_BOTTOM=6,
    CSS_SIZE_KW_AUTO=0, CSS_SIZE_KW_MIN_CONTENT=1, CSS_SIZE_KW_MAX_CONTENT=2, CSS_SIZE_KW_FIT_CONTENT=3
};
typedef struct CssComputed CssComputed;
typedef struct CssComputedText CssComputedText;
typedef struct CssComputedPair CssComputedPair;
typedef struct CssValueBlock CssValueBlock;
typedef struct CssGridAreas CssGridAreas;
typedef struct CssGridTracks CssGridTracks;
typedef struct CssFilterList CssFilterList;
typedef struct CssShadowList CssShadowList;
typedef struct CssComputedPosition CssComputedPosition;
typedef struct CssBackgroundList CssBackgroundList;
typedef struct CssClipShape CssClipShape;
typedef enum {
    ASTER_CONTAINER_NONE = 0,
    ASTER_CONTAINER_VIEWPORT = 1,
    ASTER_CONTAINER_STRIP_X = 2,
    ASTER_CONTAINER_STRIP_Y = 3,
    ASTER_CONTAINER_BOUNDARY = 4
} CssAsterContainer;
typedef enum {
    ASTER_ITEM_NONE = 0,
    ASTER_ITEM_CARD = 1,
    ASTER_ITEM_STATIC = 2
} CssAsterItem;
typedef enum {
    ASTER_ISOLATION_NONE = 0,
    ASTER_ISOLATION_LAYOUT = 1,
    ASTER_ISOLATION_PAINT = 2,
    ASTER_ISOLATION_STRICT = 3
} CssAsterIsolation;
typedef enum {
    ASTER_SURFACE_AUTO = 0,
    ASTER_SURFACE_HW = 1,
    ASTER_SURFACE_CPU = 2
} CssAsterSurface;
typedef enum {
    ASTER_OVERSCAN_AUTO = 0,
    ASTER_OVERSCAN_PX = 1,
    ASTER_OVERSCAN_ITEMS = 2
} CssAsterOverscanMode;
typedef enum {
    ASTER_BUDGET_AUTO = 0,
    ASTER_BUDGET_ITEMS = 1,
    ASTER_BUDGET_BYTES = 2
} CssAsterBudgetMode;
typedef enum {
    ASTER_SCROLL_POLICY_AUTO = 0,
    ASTER_SCROLL_POLICY_SKIP_EFFECTS = 1,
    ASTER_SCROLL_POLICY_FREEZE_CHILDREN = 2
} CssAsterScrollPolicy;
typedef enum {
    ASTER_LAYER_AUTO = 0,
    ASTER_LAYER_FORCE = 1,
    ASTER_LAYER_NONE = 2,
    ASTER_LAYER_PAGE = 3
} CssAsterLayerPolicy;
enum {
    ASTER_HINT_ISOLATION_EXPLICIT = 1u << 0,
    ASTER_HINT_INVALID = 1u << 1,
    ASTER_HINT_SCROLL_POLICY_EXPLICIT = 1u << 2
};
typedef enum {
    ASTER_SCROLL_EFFECT_NONE = 0,
    ASTER_SCROLL_EFFECT_PARALLAX = 1,
    ASTER_SCROLL_EFFECT_FADE_IN = 2,
    ASTER_SCROLL_EFFECT_SCALE_IN = 3,
    ASTER_SCROLL_EFFECT_SHRINK = 4
} CssAsterScrollEffect;
typedef struct {
    uint8_t container;
    uint8_t item;
    uint8_t isolation;
    uint8_t surface;
    uint8_t overscan_mode;
    uint8_t budget_mode;
    uint8_t prefetch;       /* 0 = sync (default), >0 = max new captures/frame */
    uint8_t flags;
    uint8_t scroll_policy;  /* CssAsterScrollPolicy */
    uint8_t layer;          /* CssAsterLayerPolicy */
    uint8_t scroll_trailing; /* 0=off, 1=auto/on, 2=subtle, 3=strong */
    uint8_t scroll_effect;   /* CssAsterScrollEffect */
    float overscan;         /* px when PX, item count when ITEMS */
    float trailing_stiffness; /* 0 = default (180) */
    float trailing_damping;   /* 0 = default (22) */
    float scroll_effect_factor; /* parallax speed / shrink amount */
    uint32_t cache_budget;  /* item count when ITEMS, byte size when BYTES */
} CssAsterHints;
#if SVG_ENABLE
typedef struct SvgComputedStyle SvgComputedStyle;
typedef struct SvgComputedPaint SvgComputedPaint;
#endif
typedef enum { CSS_COMPUTED_NUMBER,CSS_COMPUTED_PERCENT,CSS_COMPUTED_EXPRESSION,CSS_COMPUTED_KEYWORD,
    CSS_COMPUTED_COLOR,CSS_COMPUTED_TEXT,CSS_COMPUTED_PAIR,CSS_COMPUTED_CURRENT_COLOR,CSS_COMPUTED_TRANSFORM,CSS_COMPUTED_SHADOW,CSS_COMPUTED_BACKGROUND,CSS_COMPUTED_FILTER,CSS_COMPUTED_GRID_TRACKS,CSS_COMPUTED_GRID_AREAS,CSS_COMPUTED_POSITION,CSS_COMPUTED_RATIO,CSS_COMPUTED_LENGTH_BLEND,CSS_COMPUTED_CLIP_SHAPE
#if SVG_ENABLE
    ,CSS_COMPUTED_PAINT
#endif
} CssComputedKind;
typedef struct {
    CssComputedKind kind;
    uint16_t keyword,modifier;
    union { CssLengthValue length; double number; double ratio[2]; float color[4]; CssNumericExpression *expression; CssComputedText *text; CssComputedPair *pair; CssTransformList *transform; CssShadowList *shadow; CssFilterList *filter; CssGridTracks *grid_tracks; CssGridAreas *grid_areas; CssBackgroundList *background; CssComputedPosition *position; CssClipShape *clip_shape;
#if SVG_ENABLE
        SvgComputedPaint *paint;
#endif
    } data;
} CssComputedValue;
/* Colors use the existing four floats. keyword is the source color space for
 * modern colors, zero for legacy sRGB. Convert only at an sRGB consumer. */
void css_computed_color(const CssColor *,CssComputedValue *);
const float *css_used_rgba(const CssComputedValue *,float scratch[4]);
struct CssComputedText { Aster *owner; size_t references,length; char data[]; };
struct CssComputedPair { Aster *owner; size_t references; CssComputedValue x,y; };
typedef struct { double ex,ch,cap,ic,normal_line_height; } CssFontMetrics;
typedef struct {
    double width,height,initial_font_size,root_font_size,root_line_height;
    AsterStatus (*font_metrics)(void *,const CssComputed *,CssFontMetrics *);
    void *context;
    /* Optional resource demand for an actually used font metric. Ordinary
     * style computation can query cached/fallback metrics without loading. */
    AsterStatus (*font_require)(void *,const CssComputed *);
    AsterStatus (*font_local_demand)(void *,const CssComputed *,const char *,size_t);
    const CssComputed *root_style;
    const AsterNode *element; /* Originating element for attr() generated content. */
    double container_width,container_height;
    bool scripting,parent_rendered;
    double device_pixel_ratio;
} CssComputeEnvironment;
struct CssComputed {
    Aster *owner;
    CssVariables *variables;
    const CssComputedValue *values; /* Shared immutable table; writes require computed_store.h. */
    CssValueBlock *value_block;
    CssMotionStyle *motion;
    struct CssSparseStyle *sparse; /* Optional Grid and masking declarations. */
#if SVG_ENABLE
    SvgComputedStyle *svg; /* Sparse; NULL is the shared initial SVG style. */
#endif
    CssFontMetrics metrics;
    double used_line_height;
    int32_t animation_name_context;
    CssMotionMask animation_inherited,animation_currentcolor,animation_active;
    CssMotionMask animation_effective_currentcolor; /* Current frame, after own/inherited effects. */
    CssMotionMask animation_important; /* Local winners, not inherited importance. */
    bool inline_before_blockification:1,blockifies_children:1,inherits_noninherited:1;
    bool inherits_visibility:1,inherits_pointer_events:1,uses_variables:1;
#if SVG_ENABLE
    bool svg_transform_specified:1; /* Explicit none also overrides a template attribute. */
#endif
    CssAsterHints aster; /* Non-inherited own-element --aster-* acceleration hints. */
};
/* Pass NULL cascade/parent/initial to create reusable UA initial values. These
 * do not borrow stylesheet memory. Each style owns a value-table reference;
 * tables retain expression/text resources. Variables and effect state remain
 * per style. Standalone results begin with a private writable table. */
AsterStatus css_computed_create(Aster *,const CssCascadeResult *,const CssComputed *parent,const CssComputed *initial,const CssComputeEnvironment *,CssComputed **);
void css_computed_destroy(CssComputed *);
/* Resolve one supported keyframe value against this element's font/viewport
 * environment. currentColor remains symbolic for the sampled color layer.
 * Absence returns NOT_FOUND; invalid-at-computed-value uses initial/inherit.
 * inherited marks a value that must follow the current parent during playback. */
AsterStatus css_computed_keyframe(const CssCascadeResult *,CssProperty,const CssComputed *base,
    const CssComputed *parent,const CssComputed *initial,const CssComputeEnvironment *,CssComputedValue *,bool *inherited);
AsterStatus css_computed_keyframe_easing(const CssCascadeResult *,const CssComputed *,
    const CssComputed *,const CssComputeEnvironment *,CssEasing fallback,CssEasing *);
/* The direction grammar orders ltr before rtl. */
static inline bool css_computed_rtl(const CssComputed *s)
{return s && s->values[CSS_DIRECTION].keyword!=0;}
typedef struct { const char *ptr; uint8_t len; } CssKwEntry;
extern uint16_t css_kw_start[CSS_LONGHAND_COUNT];
extern uint8_t css_kw_count[CSS_LONGHAND_COUNT];
extern CssKwEntry css_kw_entries[768];
extern bool css_kw_ready;
void css_kw_init(void);
bool css_computed_keyword_slow(const CssComputed *,CssProperty,const char *);
static inline bool css_computed_keyword(const CssComputed *s,CssProperty p,const char *text)
{
    if(!s)return false;
    if(p<CSS_CORE_PROPERTY_COUNT){
        const CssComputedValue *v=s->values+p;
        if(v->kind!=CSS_COMPUTED_KEYWORD)return false;
        if(!css_kw_ready)css_kw_init();
        if(v->keyword>=css_kw_count[p])return false;
        const CssKwEntry *e=&css_kw_entries[css_kw_start[p]+v->keyword];
        size_t n=e->len;
        if(!n || e->ptr[0]!=text[0])return false;
        return strncmp(e->ptr,text,n)==0 && text[n]=='\0';
    }
    return css_computed_keyword_slow(s,p,text);
}
AsterStringView css_computed_text(const CssComputed *,CssProperty);
/* Returns NAN for a keyword (auto/none/etc). Callers handle those in layout.
 * Axis selects horizontal/vertical radius; ignored for scalar dimensions. */
double css_computed_length(const CssComputed *,CssProperty,double percent_basis,unsigned axis);
typedef bool (*CssResolvedValue)(void *,CssProperty,double *);
AsterStatus css_computed_serialize(const CssComputed *,AsterStringView,CssResolvedValue,void *,HtmlBuffer *);
bool css_computed_needs_layout(CssProperty);
#endif
