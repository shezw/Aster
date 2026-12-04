/* Aster | A S T E R | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_GEOMETRY_COVERAGE_H
#define ASTER_GEOMETRY_COVERAGE_H
#ifdef __cplusplus
extern "C" {
#endif
typedef struct { double x,y; } AsterCoveragePoint;
/* Clip a convex polygon to a*x+b*y >= cut. Caller provides n+1 points. */
unsigned aster_clip_plane(const AsterCoveragePoint *,unsigned,AsterCoveragePoint *,double,double,double);
double aster_polygon_area(const AsterCoveragePoint *,unsigned);
void aster_sample_grid_row(AsterCoveragePoint *,unsigned,unsigned,unsigned,double,double,double,double,double,double);
int aster_stroke_segment_contains(AsterCoveragePoint,AsterCoveragePoint,AsterCoveragePoint,double);
int aster_stroke_disc_contains(AsterCoveragePoint,AsterCoveragePoint,double);
int aster_stroke_join_contains(AsterCoveragePoint,AsterCoveragePoint,AsterCoveragePoint,double,double,int);
#ifdef __cplusplus
}
#endif
#endif
