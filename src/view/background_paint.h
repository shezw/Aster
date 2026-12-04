/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_VIEW_BACKGROUND_PAINT_H
#define ASTER_VIEW_BACKGROUND_PAINT_H
#include "view_internal.h"
#include "../css/background.h"
#include "../css/background_geometry.h"
#include "../dom/image_resource.h"
const CssBackgroundList *view_background_list(const CssComputed *,CssProperty);
bool view_has_mask(const CssComputed *);
AsterStatus view_paint_mask(AsterView *,uint32_t,AsterDrawNode *);
bool view_background_images(const CssComputed *);
AsterStatus view_background_resources_sync(AsterView *);
void view_background_resources_clear(AsterView *);
DomImageAsset *view_background_resource(const AsterView *,const CssBackgroundImages *,size_t);
#if SVG_ENABLE && XML_ENABLE
AsterStatus view_background_vector_dimensions(const AsterView *,const CssBackgroundImages *,size_t,CssImageDimensions *);
#endif
AsterStatus view_background_bands(AsterGraphics *,AsterPath *,const CssGradientUsed *,AsterRect,AsterDrawNode **);
AsterStatus view_background_gradient_path(AsterGraphics *,AsterPath *,const CssGradientUsed *,double,double,AsterDrawNode **);
AsterStatus view_background_tile_map(AsterDrawNode *,const CssBackgroundGeometry *,CssAffine);
bool view_background_border_clip(const CssComputed *);
AsterStatus view_background_paint(AsterView *,const ViewNode *,uint32_t,AsterDrawNode *,double radius[4][2],bool canvas);
typedef struct {uint32_t fragment,line;float x,width;double offset;} ViewBackgroundSlice;
typedef struct {ViewBackgroundSlice *items;size_t count;double width;} ViewBackgroundSlices;
AsterStatus view_background_slices(AsterView *,const ViewNode *,ViewBackgroundSlices *);
AsterStatus view_background_fragment(AsterView *,const ViewNode *,uint32_t,AsterDrawNode *,double offset,double width);
AsterStatus view_background_motion(AsterView *);
/* The graphics graph must be reset before releasing its borrowed sources. */
void view_background_clear(AsterView *);
#endif
