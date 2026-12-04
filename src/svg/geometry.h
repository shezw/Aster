/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_SVG_GEOMETRY_H
#define ASTER_SVG_GEOMETRY_H
#include "../geometry/path_data.h"
/* Private shared SVG/Canvas geometry. No DOM, backend, locale or NUL dependency.
 * A single path is bounded independently of the instance allocation budget. */
#define SVG_PATH_COMMAND_LIMIT ASTER_PATH_DATA_COMMAND_LIMIT
#define SVG_ATTRIBUTE_BYTE_LIMIT ASTER_PATH_DATA_BYTE_LIMIT
typedef AsterPathData SvgGeometry;
#define svg_path_parse aster_path_data_parse
#define svg_geometry_free aster_path_data_free
#define svg_geometry_emit aster_path_data_emit
#define svg_space aster_path_space
#define svg_number aster_path_number
#define svg_separator aster_path_separator
typedef struct {double a,b,c,d,e,f;} SvgMatrix;
#define SVG_IDENTITY ((SvgMatrix){1,0,0,1,0,0})
typedef struct {double x,y,width,height;bool valid;} SvgBounds;
typedef AsterPathScan SvgScan;
/* On INVALID, complete segments preceding the error are retained (SVG2 path
 * error handling). error_offset is a byte position. LIMIT/NOMEM discard output.
 * Initialize output to zero; reuse only after svg_geometry_free(). */
AsterStatus svg_path_parse(Aster *,const char *,size_t,SvgGeometry *);
void svg_geometry_free(SvgGeometry *);
AsterStatus svg_geometry_emit(SvgGeometry *,AsterPathOp,const double *,unsigned);
AsterStatus svg_geometry_rect(Aster *,double x,double y,double width,double height,
    double rx,double ry,SvgGeometry *);
/* SVG2 equivalent path for geometry queries, including zero dimensions.
 * Rendering/clip/hit callers use svg_geometry_rect, which disables those shapes. */
AsterStatus svg_geometry_rect_path(Aster *,double x,double y,double width,double height,
    double rx,double ry,SvgGeometry *);
AsterStatus svg_geometry_ellipse(Aster *,double cx,double cy,double rx,double ry,SvgGeometry *);
AsterStatus svg_geometry_points(Aster *,const char *,size_t,bool close,SvgGeometry *);
/* Exact cubic extrema, excluding moveto-only subpaths. */
SvgBounds svg_geometry_bounds(const SvgGeometry *);
/* DOM geometric bounds preserve the last move-only path position. This is kept
 * separate from the ink/reference bounds used by existing paint effects. */
SvgBounds svg_geometry_object_bounds(const SvgGeometry *);
/* Transform attributes are all-or-nothing. Output remains identity on error. */
AsterStatus svg_transform_parse(const char *,size_t,SvgMatrix *);
SvgMatrix svg_matrix_multiply(SvgMatrix,SvgMatrix);
/* viewBox array is x/y/width/height; zero dimensions disable rendering. */
AsterStatus svg_viewbox_parse(const char *,size_t,double out[4]);
AsterStatus svg_viewbox_matrix(const double box[4],double width,double height,
    const char *aspect,size_t length,SvgMatrix *);
/* Scanner entry points never read past length; number is SVG number grammar,
 * not CSS dimension grammar. The value is finite and float-representable. */
void svg_space(SvgScan *);
bool svg_number(SvgScan *,double *);
bool svg_separator(SvgScan *,bool comma);
#endif
