/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CSS_KEYFRAMES_H
#define ASTER_CSS_KEYFRAMES_H
#include "computed.h"
#include "layers.h"
bool css_keyframes_find_layered(CssSheet *,AsterStringView,const CssComputeEnvironment *,const CssLayerBinding *,uint32_t *order,uint32_t *rule);
typedef struct CssKeyframeEffect CssKeyframeEffect;
/* Last active matching definition in this sheet; names compare case-sensitively
 * after CSS escape/string decoding. Does not retain or copy the syntax arena. */
bool css_keyframes_find(CssSheet *,AsterStringView,const CssComputeEnvironment *,uint32_t *);
/* Compile only the eight Alpha motion values. No full computed-style copies
 * are retained, and output owns every transform/numeric expression it needs.
 * Variable-dependent effects retain the immutable sheet arena; plain effects
 * only own their computed stops. Caller may release its sheet after this call. */
AsterStatus css_keyframes_resolve(const CssSheet *,uint32_t,const CssComputed *,
    const CssComputed *parent,const CssComputed *initial,const CssComputeEnvironment *,CssEasing,CssKeyframeEffect **);
/* Call once per frame before sampling properties. Recompute dependent values
 * only when discrete custom values or the immutable input variable maps change.
 * Allocation failure preserves the previous sample for retry. Re-resolve on
 * changes to non-variable computation context (fonts, viewport, declarations).
 * Returned variable map is borrowed until prepare/destroy. */
AsterStatus css_keyframes_prepare(CssKeyframeEffect *,const CssComputed *,const CssComputed *,
    const CssComputed *,const CssComputeEnvironment *,double progress,bool before);
/* Document integration composes custom declarations across all effects in the
 * ordinary cascade, then resolves every effect against that one final map. */
size_t css_keyframes_custom_count(const CssKeyframeEffect *);
bool css_keyframes_custom_changed(const CssKeyframeEffect *,double,bool);
bool css_keyframes_custom_input(const CssKeyframeEffect *,size_t,double,bool,const CssComputed *,CssVariableInput *);
AsterStatus css_keyframes_prepare_computed(CssKeyframeEffect *,const CssComputed *,const CssComputed *,
    const CssComputed *,const CssComputeEnvironment *,double,bool);
const CssVariables *css_keyframes_variables(const CssKeyframeEffect *);
CssMotionMask css_keyframes_properties(const CssKeyframeEffect *);
CssEasing css_keyframes_easing(const CssKeyframeEffect *);
/* Directed progress from the existing timing model, with per-segment easing.
 * Missing 0/1 endpoints use underlying at sample time. currentColor is supplied
 * after applying color effects. Underlying transforms must be materialized;
 * output owns a reference, which the caller releases with value_release.
 * Sampling, including crossing a segment boundary, performs no allocations. */
AsterStatus css_keyframes_sample(CssKeyframeEffect *,unsigned slot,double progress,bool before,
    const CssComputedValue *underlying,const CssComputedValue *current_color,CssComputedValue *);
/* At a real reference box, a lower live transform is materialized without
 * retaining a history chain; this uncommon composition path may allocate. */
AsterStatus css_keyframes_sample_at(CssKeyframeEffect *,unsigned,double,bool,
    const CssComputedValue *,const CssComputedValue *,double width,double height,CssComputedValue *);
void css_keyframes_destroy(CssKeyframeEffect *);
#endif
