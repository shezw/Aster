/* Aster | Forward named shadow parts through one exportparts mapping | 2026-11-27
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CSS_PART_NAMES_H
#define ASTER_CSS_PART_NAMES_H
#include "dom_internal.h"
AsterStatus css_forward_part_names(Aster *,AsterStringView names,AsterStringView mappings,HtmlBuffer *out);
#endif
