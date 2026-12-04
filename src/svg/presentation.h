/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_SVG_PRESENTATION_H
#define ASTER_SVG_PRESENTATION_H
#include "element.h"
#include "../css/sheet.h"
/* Serialize individually validated attribute values, never a declaration-list
 * interpretation of an attribute. Output can be cached in a node-local sheet. */
AsterStatus svg_presentation_source(Aster *,const AsterNode *,HtmlBuffer *);
bool svg_is_presentation_attribute(const AsterNode *,const char *);
#endif
