/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CSS_CASCADE_H
#define ASTER_CSS_CASCADE_H
#include "sheet.h"
#include "properties.h"
#include "variables.h"
typedef enum { CSS_ORIGIN_UA,CSS_ORIGIN_USER,CSS_ORIGIN_AUTHOR } CssOrigin;
typedef struct CssCascade CssCascade;
typedef struct CssSubstitution CssSubstitution;
typedef struct {
    const CssSyntax *syntax;
    CssAssignment assignment;
    CssWide wide;
    int32_t context;
    bool important; /* Winning declaration, also if var() becomes invalid. */
    bool specified; /* Distinguishes invalid-at-computed-value from absence. */
} CssCascadedValue;
typedef struct {
    Aster *owner;
    CssCascade *pool_owner;
    CssCascadedValue values[CSS_PHYSICAL_COUNT];
    CssVariables *variables;
    CssSubstitution *substitutions;
    uint16_t specified_list[CSS_PHYSICAL_COUNT];
    uint16_t specified_count;
    bool inherits_noninherited,pooled;
    uint8_t non_core_mask; /* bit0=motion, bit1=sparse, bit2=svg */
    bool has_important;
} CssCascadeResult;
/* Reusable, budgeted workspace. Source arenas are borrowed until result use is
 * complete. Apply matched rules in source order; inline declarations have a
 * distinct rank above any selector specificity within their origin. */
AsterStatus css_cascade_create(Aster *,CssCascade **);
/* Native grammar/compiler tests may evaluate provisional values. Every
 * document enables this filter before admitting application declarations. */
void css_cascade_layer(CssCascade *,uint32_t order);
void css_cascade_context(CssCascade *,int32_t);
void css_cascade_require_supported(CssCascade *);
void css_cascade_reset(CssCascade *);
void css_cascade_trim(CssCascade *);
void css_cascade_destroy(CssCascade *);
AsterStatus css_cascade_apply(CssCascade *,CssOrigin,const CssSyntax *,const CssDeclaration *,size_t,uint64_t specificity,bool inline_style);
/* Matched stylesheet rule. Its supported declaration descriptors are shared
 * across elements; specificity, importance and values are applied per match. */
AsterStatus css_cascade_apply_rule(CssCascade *,CssOrigin,CssSheet *,const CssRule *,uint64_t specificity);
/* Already validated/expanded declaration, including pending shorthand values.
 * custom_name is only read for CSS_CUSTOM_PROPERTY. Source arena is borrowed. */
AsterStatus css_cascade_offer(CssCascade *,CssOrigin,const CssSyntax *,const CssAssignment *,AsterStringView custom_name,bool important,uint64_t specificity,bool inline_style);
/* Selected unregistered custom-property effects: later offers replace earlier
 * effects, between normal and important declarations. Borrowed until resolve. */
AsterStatus css_cascade_animate_custom(CssCascade *,const CssVariableInput *);
AsterStatus css_cascade_resolve_in_direction(CssCascade *,CssVariables *parent,bool inherited_rtl,CssCascadeResult **);
static inline AsterStatus css_cascade_resolve(CssCascade *c,CssVariables *parent,CssCascadeResult **out)
{return css_cascade_resolve_in_direction(c,parent,false,out);}
void css_cascade_result_destroy(CssCascadeResult *);
#endif
