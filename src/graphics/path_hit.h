/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_PATH_HIT_H
#define ASTER_PATH_HIT_H
#include "aster/graphics.h"
/* Shared geometric query, independent of paint colors, opacity and backend.
 * Coordinates are path-local; tolerance is a maximum curve flattening error
 * in that space. Caller maps screen precision through its inverse transform.
 * No allocation. Work/depth limits return LIMIT instead of guessing a hit.
 * Fill implicitly closes subpaths; stroke preserves open ends and cap/join.
 */
AsterStatus aster_path_geometry_hit(const AsterPathCommand *,size_t,
    const AsterPathStyle *,double x,double y,double tolerance,bool *fill,bool *stroke);
/* Composite queries share this work allowance across every member path. */
AsterStatus aster_path_geometry_hit_bounded(const AsterPathCommand *,size_t,
    const AsterPathStyle *,double,double,double,size_t *remaining,bool *,bool *);
#endif
