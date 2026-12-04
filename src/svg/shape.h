/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_SVG_SHAPE_H
#define ASTER_SVG_SHAPE_H
#include "geometry.h"
#include "../css/computed.h"
typedef struct {double width,height;} SvgViewport;
typedef bool (*SvgViewportVisitor)(void *,const AsterNode *,SvgViewport *);
typedef struct {Aster *owner;const CssComputed *root_style;double css_width,css_height;} SvgGeometryContext;
AsterStatus svg_shape(const SvgGeometryContext *,AsterNode *,const CssComputed *,SvgViewport,SvgGeometry *);
AsterStatus svg_shape_measure(const SvgGeometryContext *,AsterNode *,const CssComputed *,SvgViewport,SvgGeometry *,SvgBounds *);
AsterStatus svg_shape_measure_cached(const SvgGeometryContext *,AsterNode *,const CssComputed *,SvgViewport,void **cache_slot,SvgGeometry *,SvgBounds *);
AsterStatus svg_shape_query(const SvgGeometryContext *,AsterNode *,const CssComputed *,SvgViewport,SvgGeometry *);
/* Shared fill-rule/stroke geometry for painting and geometric queries. Brushes
 * are deliberately absent: opacity and paint presence do not change geometry. */
AsterPathStyle svg_shape_style(const CssComputed *,SvgViewport);
SvgBounds svg_bounds_union(SvgBounds,SvgBounds);
SvgBounds svg_bounds_transform(SvgBounds,SvgMatrix);
SvgMatrix svg_style_matrix(const CssComputed *,SvgViewport,SvgBounds);
#endif
