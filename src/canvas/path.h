/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CANVAS_PATH_H
#define ASTER_CANVAS_PATH_H
#include "paint.h"
typedef struct {AsterPathOp op;double p[6];} CanvasPathCommand;
struct CanvasPath {
    Aster *owner;
    CanvasPathCommand *commands;
    size_t count,capacity;
    double x,y,start_x,start_y;
    bool has_point,has_segment;
};
void canvas_path_clear(CanvasPath *);
void canvas_path_dispose(CanvasPath *);
/* Atomic append: coordinates are transformed now, in double precision. */
AsterStatus canvas_path_build(CanvasPath *,CanvasMatrix,CanvasPathOperation,const double *);
/* Atomic append/copy, including self-add. Optional fresh subpath implements
 * Path2D.addPath continuation. No renderer or source lifetime dependency. */
AsterStatus canvas_path_add(CanvasPath *,const CanvasPath *,CanvasMatrix,bool new_subpath);
AsterStatus canvas_path_parse(CanvasPath *,const char *,size_t);
bool canvas_matrix_inverse(CanvasMatrix,CanvasMatrix *);
AsterStatus canvas_path_raster(const CanvasPath *,CanvasMatrix,AsterPathCommand **);
AsterStatus canvas_path_raster_into(const CanvasPath *,CanvasMatrix,AsterPathCommand *);
#endif
