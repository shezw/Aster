/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_SVG_RENDER_H
#define ASTER_SVG_RENDER_H
#include "geometry.h"
#include "shape.h"
#include "scene.h"
#include "../css/document_style.h"
/* Append a viewport's SVG content to a caller-owned drawing group. Root CSS
 * transform/opacity and its HTML border/background are applied by the view.
 * On error the caller resets the graphics transaction before retrying. */
AsterStatus svg_render(AsterGraphics *,CssDocumentStyle *,AsterNode *root,double width,double height,double css_viewport_width,double css_viewport_height,AsterDrawNode *,SvgViewportVisitor,void *);
#if XML_ENABLE
/* Image viewport is negotiated by the embedding img; root transforms and
 * opacity belong to the image rather than the HTML view's own effects. */
AsterStatus svg_render_image(AsterGraphics *,CssDocumentStyle *,AsterNode *,double,double,AsterDrawNode *);
#endif
typedef AsterStatus (*SvgReferenceVisitor)(void *,AsterNode *,double width,double height);
/* Same traversal without graphics allocation; supplies CSSOM/motion reference
 * sizes before any rendering. The visitor may fail with budget exhaustion. */
AsterStatus svg_measure(CssDocumentStyle *,AsterNode *,double width,double height,double css_viewport_width,double css_viewport_height,SvgReferenceVisitor,void *);
/* Retain the exact traversal geometry for page queries and subsequent paint. */
AsterStatus svg_scene_measure(SvgScene *,uint32_t view_index,CssDocumentStyle *,AsterNode *,double,double,double,double,SvgReferenceVisitor,void *);
AsterStatus svg_scene_render(SvgScene *,uint32_t root,AsterGraphics *,CssDocumentStyle *,double,double,double,double,AsterDrawNode *,SvgViewportVisitor,void *);
/* Query unrendered definitions with the same bounded geometry traversal. */
typedef struct {SvgBounds bounds;SvgMatrix local,viewport;} SvgObjectGeometry;
AsterStatus svg_object_geometry(CssDocumentStyle *,AsterNode *,double,double,SvgViewportVisitor,void *,size_t *work,SvgObjectGeometry *);
AsterStatus svg_object_bounds(CssDocumentStyle *,AsterNode *,double,double,SvgViewportVisitor,void *,SvgBounds *);
#endif
