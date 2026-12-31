/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CSS_TRANSFORM_H
#define ASTER_CSS_TRANSFORM_H
#include "values.h"
typedef struct { double a,b,c,d,e,f; } CssAffine;
#define CSS_AFFINE_IDENTITY ((CssAffine){1,0,0,1,0,0})
typedef struct { double m[16]; } CssMatrix4;
#define CSS_MATRIX4_IDENTITY ((CssMatrix4){{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1}})
typedef struct CssTransformList CssTransformList;
/* Internal used-value requests; these are not CSS properties. */
enum { CSS_RESOLVED_REFERENCE_WIDTH=0x10000,CSS_RESOLVED_REFERENCE_HEIGHT };
AsterStatus css_transform_parse_matrix(Aster *,AsterStringView,CssAffine *);
#if ASTER_CSS3D_ENABLE
CssMatrix4 css_matrix4_multiply(CssMatrix4,CssMatrix4);
bool css_matrix4_inverse(CssMatrix4,CssMatrix4 *);
bool css_matrix4_is_2d(const CssMatrix4 *);
AsterStatus css_transform_parse_matrix4(Aster *,AsterStringView,CssMatrix4 *,bool *is_2d);
CssMatrix4 css_transform_matrix4(const CssTransformList *,double width,double height);
CssMatrix4 css_transform_sample4(const CssTransformList *from,const CssTransformList *to,double progress,double width,double height);
#endif
bool css_translate_valid(const CssSyntax *,CssRange);
AsterStatus css_translate_compute(Aster *,const CssSyntax *,CssRange,const CssNumericContext *,CssTransformList **);
AsterStatus css_translate_serialize(Aster *,const CssTransformList *,HtmlBuffer *);
bool css_rotate_valid(const CssSyntax *,CssRange);
AsterStatus css_rotate_compute(Aster *,const CssSyntax *,CssRange,const CssNumericContext *,CssTransformList **);
AsterStatus css_rotate_serialize(Aster *,const CssTransformList *,HtmlBuffer *);
bool css_scale_valid(const CssSyntax *,CssRange);
AsterStatus css_scale_compute(Aster *,const CssSyntax *,CssRange,const CssNumericContext *,CssTransformList **);
AsterStatus css_scale_serialize(Aster *,const CssTransformList *,HtmlBuffer *);
bool css_transform_valid(const CssSyntax *,CssRange,bool origin);
AsterStatus css_transform_compute(Aster *,const CssSyntax *,CssRange,bool,const CssNumericContext *,CssTransformList **);
void css_transform_retain(CssTransformList *);
void css_transform_release(CssTransformList *);
CssAffine css_transform_matrix(const CssTransformList *,double width,double height);
bool css_transform_has_3d(const CssTransformList *);
bool css_transform_homography(const CssTransformList *,double width,double height,
                              double origin_x,double origin_y,double parent_perspective,
                              double out_h[9]);
/* Resolve percentages against the current box, interpolate matching primitives
 * (preserving rotation turns), and decompose only mismatched matrix tails.
 * Endpoints must be materialized lists (snapshot live values first).
 * NULL is the identity list (none). No allocations or retained references.
 * A non-decomposable matrix causes discrete interpolation of the whole value. */
CssAffine css_transform_sample(const CssTransformList *from,const CssTransformList *to,double progress,double width,double height);
/* Owned computed-value snapshot, for retargeting an effect. Matching
 * primitives keep turns and percentage math; only the first unmatched tail
 * is captured as a matrix at the supplied box. This follows WebKit's
 * interruption behavior; it does not retain chains of prior transform lists.
 * Endpoint/discrete snapshots may share a list. NULL still means none. */
AsterStatus css_transform_capture(Aster *,const CssTransformList *from,const CssTransformList *to,double progress,double width,double height,CssTransformList **);
/* Live values retain only materialized endpoints. Changing progress is
 * allocation-free and visible to retained consumers. Snapshot before reuse as
 * an endpoint; a live value may not retain another live value. */
bool css_transform_is_live(const CssTransformList *);
bool css_transform_transitionable(const CssTransformList *,const CssTransformList *,double,double);
/* Canonical length comparison may allocate temporary math scratch storage. */
AsterStatus css_transform_equal(const CssTransformList *,const CssTransformList *,bool *);
AsterStatus css_transform_live_create(Aster *,CssTransformList *,CssTransformList *,CssTransformList **);
AsterStatus css_transform_live_progress(CssTransformList *,double);
/* Rebind one keyframe segment without allocating or retaining another live
 * container. The caller must snapshot a live underlying value first. */
AsterStatus css_transform_live_segment(CssTransformList *,CssTransformList *,CssTransformList *,double);
AsterStatus css_transform_snapshot(Aster *,const CssTransformList *,double,double,CssTransformList **);
void css_transform_origin(const CssTransformList *,double width,double height,double out[3]);
AsterStatus css_transform_serialize(Aster *,const CssTransformList *,bool origin,bool reference,double width,double height,HtmlBuffer *);
AsterStatus css_transform_specified(Aster *,const CssSyntax *,CssRange,bool origin,HtmlBuffer *);
CssAffine css_affine_multiply(CssAffine,CssAffine);
bool css_affine_inverse(CssAffine,CssAffine *);
void css_affine_point(CssAffine,double *x,double *y);
#endif
