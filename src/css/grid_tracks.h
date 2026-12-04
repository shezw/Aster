/* Aster | CSS Grid track sizing functions | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CSS_GRID_TRACKS_H
#define ASTER_CSS_GRID_TRACKS_H
#include "properties.h"
typedef enum { GRID_AUTO, GRID_MIN_CONTENT, GRID_MAX_CONTENT, GRID_LENGTH, GRID_PERCENT, GRID_MATH, GRID_FLEX } CssGridBreadthKind;
typedef struct { CssGridBreadthKind kind; double amount; CssNumericExpression *expression; } CssGridBreadth;
typedef struct { CssGridBreadth minimum,maximum; } CssGridTrack;
typedef struct {size_t offset,length;int line;} CssGridName;
typedef struct CssGridTracks {
    Aster *owner;
    size_t references,count;
    HtmlBuffer serialization,names;
    CssGridName *lines;size_t line_count,line_capacity;
    CssGridTrack tracks[];
} CssGridTracks;
bool css_grid_ident(const CssSyntax *,uint32_t);
bool css_grid_tracks_valid(const CssSyntax *,CssRange);
AsterStatus css_grid_tracks_compute(Aster *,const CssSyntax *,CssRange,const CssNumericContext *,CssGridTracks **);
void css_grid_tracks_release(CssGridTracks *);
AsterStatus css_grid_join(Aster *,const HtmlBuffer *parts,size_t count,HtmlBuffer *);
typedef struct { int number;bool span;AsterStringView name;CssRange math; } CssGridLine;
bool css_grid_line(const CssSyntax *,CssRange,const CssNumericContext *,CssGridLine *);
AsterStatus css_grid_line_specified(Aster *,const CssSyntax *,CssRange,HtmlBuffer *);
AsterStatus css_grid_flow_specified(Aster *,const CssSyntax *,CssRange,HtmlBuffer *);
bool css_grid_tracks_equal(const CssGridTracks *,const CssGridTracks *);
#endif
