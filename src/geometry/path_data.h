/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_PATH_DATA_H
#define ASTER_PATH_DATA_H
#include "aster/graphics.h"
/* SVG path-data grammar, shared by independent SVG and Canvas consumers.
 * No DOM, renderer, platform, locale, or NUL-termination dependency. */
#define ASTER_PATH_DATA_COMMAND_LIMIT 65536u
#define ASTER_PATH_DATA_BYTE_LIMIT 1048576u
typedef struct {
    Aster *owner;
    AsterPathCommand *commands;
    size_t count,capacity,error_offset;
} AsterPathData;
typedef struct {const char *data;size_t length,at;} AsterPathScan;
/* INVALID retains complete segments before the syntax error. LIMIT/NOMEM free
 * output; callers still own the result object and may always call free. */
AsterStatus aster_path_data_parse(Aster *,const char *,size_t,AsterPathData *);
void aster_path_data_free(AsterPathData *);
AsterStatus aster_path_data_emit(AsterPathData *,AsterPathOp,const double *,unsigned);
void aster_path_space(AsterPathScan *);
bool aster_path_number(AsterPathScan *,double *);
bool aster_path_separator(AsterPathScan *,bool comma);
#endif
