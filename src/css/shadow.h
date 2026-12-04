/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CSS_SHADOW_H
#define ASTER_CSS_SHADOW_H
#include "values.h"
typedef struct {
    double lengths[4]; /* x, y, blur, spread in CSS px. */
    float color[4];
    bool inset,current_color;
} CssShadow;
typedef struct CssShadowList {
    Aster *owner;
    size_t references,count;
    uint64_t hash;
    CssShadow items[];
} CssShadowList;
bool css_shadow_valid(const CssSyntax *,CssRange);
bool css_text_shadow_valid(const CssSyntax *,CssRange);
bool css_drop_shadow(const CssSyntax *,CssRange,const CssNumericContext *,CssShadow *);
AsterStatus css_shadow_color(Aster *,const float[4],HtmlBuffer *);
AsterStatus css_shadow_compute(Aster *,const CssSyntax *,CssRange,const CssNumericContext *,CssShadowList **);
AsterStatus css_text_shadow_compute(Aster *,const CssSyntax *,CssRange,const CssNumericContext *,CssShadowList **);
void css_shadow_retain(CssShadowList *);
void css_shadow_release(CssShadowList *);
bool css_shadow_equal(const CssShadowList *,const CssShadowList *);
AsterStatus css_shadow_serialize(const CssShadowList *,const float current[4],bool text,HtmlBuffer *);
AsterStatus css_shadow_specified(Aster *,const CssSyntax *,CssRange,HtmlBuffer *);
AsterStatus css_text_shadow_specified(Aster *,const CssSyntax *,CssRange,HtmlBuffer *);
#endif
