/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CSS_CAPABILITIES_H
#define ASTER_CSS_CAPABILITIES_H
#include "properties.h"
/* The grammar compiler also covers work-in-progress properties. Application
 * declarations and feature queries share this usable-rendering filter. */
bool css_expansion_supported(const CssSyntax *,const CssExpansion *);
bool css_property_supported(CssProperty);
size_t css_supported_longhand_count(void);
size_t css_supported_longhands(CssProperty,CssProperty out[CSS_LONGHAND_COUNT]);
#endif
