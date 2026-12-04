/* Aster | Named CSS Grid areas | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CSS_GRID_AREAS_H
#define ASTER_CSS_GRID_AREAS_H
#include "syntax.h"
typedef struct {
    size_t name,length;
    int start[2],end[2];
} CssGridArea;
typedef struct CssGridAreas {
    Aster *owner;
    size_t references,count;
    int columns,rows;
    CssGridArea *areas;
    HtmlBuffer names,serialization;
} CssGridAreas;
bool css_grid_template_area_rows_valid(const CssSyntax *,CssRange);
bool css_grid_areas_valid(const CssSyntax *,CssRange);
AsterStatus css_grid_areas_compute(Aster *,const CssSyntax *,CssRange,CssGridAreas **);
void css_grid_areas_release(CssGridAreas *);
const CssGridArea *css_grid_area(const CssGridAreas *,AsterStringView);
AsterStatus css_grid_areas_specified(Aster *,const CssSyntax *,CssRange,HtmlBuffer *);
#endif
