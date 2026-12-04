/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CSS_BACKGROUND_GEOMETRY_H
#define ASTER_CSS_BACKGROUND_GEOMETRY_H
#include "position.h"
enum {CSS_BACKGROUND_EXPLICIT,CSS_BACKGROUND_CONTAIN,CSS_BACKGROUND_COVER};
enum {CSS_BACKGROUND_TILE_REPEAT,CSS_BACKGROUND_NO_REPEAT,CSS_BACKGROUND_SPACE,CSS_BACKGROUND_ROUND};
typedef struct {
    CssLengthValue axis[2];
    bool automatic[2];
    uint8_t mode;
} CssBackgroundSize;
/* Missing natural dimensions are NAN; zero is a real natural dimension.
 * A ratio of zero means absent, as does a nonfinite/degenerate ratio. */
typedef struct {double width,height,ratio;} CssImageDimensions;
/* Keyword order follows object-fit in properties.def. The same CSS Images
 * sizing algorithms are used for background-size and replaced content. */
typedef enum {CSS_FIT_FILL,CSS_FIT_CONTAIN,CSS_FIT_COVER,CSS_FIT_NONE,CSS_FIT_SCALE_DOWN,CSS_FIT_COVER_SCALE_DOWN} CssObjectFit;
bool css_object_fit_pair(const CssSyntax *,CssRange,CssObjectFit *);
void css_image_concrete_size(CssObjectFit,CssImageDimensions,const double area[2],double size[2]);
typedef struct {
    double size[2],origin[2],step[2];
    bool repeat[2];
} CssBackgroundGeometry;
/* Single-layer values. A NULL size output validates without allocating. */
AsterStatus css_background_size_parse(Aster *,const CssSyntax *,CssRange,const CssNumericContext *,CssBackgroundSize *);
void css_background_size_clear(CssBackgroundSize *);
AsterStatus css_background_size_serialize(Aster *,const CssBackgroundSize *,HtmlBuffer *);
bool css_background_repeat_parse(const CssSyntax *,CssRange,uint8_t out[2]);
AsterStatus css_background_repeat_serialize(Aster *,const uint8_t repeat[2],HtmlBuffer *);
/* Positioning-area coordinates; painting clip/origin/attachment are supplied
 * separately by the view. Tile count never creates per-tile allocations. */
AsterStatus css_background_geometry(const CssBackgroundSize *,const CssPosition *,const uint8_t repeat[2],
    CssImageDimensions,double area_width,double area_height,CssBackgroundGeometry *);
/* Map a point to the sized image; false means outside a nonrepeated axis or
 * in a space gap. Sampling/filtering and rounded clipping remain renderer work. */
bool css_background_point(const CssBackgroundGeometry *,double x,double y,double out[2]);
#endif
