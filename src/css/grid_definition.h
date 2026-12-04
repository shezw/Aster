/* Aster | CSS Grid definition shorthands | 2026-11-27
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CSS_GRID_DEFINITION_H
#define ASTER_CSS_GRID_DEFINITION_H
#include "properties.h"
#include "computed.h"

/* Target order: explicit rows, columns, areas, implicit flow, rows, columns. */
bool css_grid_definition_expand(CssProperty,const CssSyntax *,CssRange,CssExpansion *);
AsterStatus css_grid_definition_join(Aster *,CssProperty,const HtmlBuffer *,HtmlBuffer *);
typedef AsterStatus (*CssGridTrackResolver)(void *, CssProperty, HtmlBuffer *);
AsterStatus css_grid_definition_resolved(const CssComputed *, CssProperty,
    CssGridTrackResolver, void *, HtmlBuffer *);
bool css_grid_has_area_rows(const CssSyntax *,CssRange);
AsterStatus css_grid_track_text(Aster *,const CssSyntax *,CssRange,HtmlBuffer *);
#endif
