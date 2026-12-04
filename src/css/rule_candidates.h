/* Aster | Stylesheet rule candidates in cascade order | 2026-11-27
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CSS_RULE_CANDIDATES_H
#define ASTER_CSS_RULE_CANDIDATES_H
#include "sheet.h"
/* Return candidate bits for one aligned block, intersected with the caller's
 * pseudo-element filter. Source order and selector specificity stay intact. */
uint64_t css_rule_candidates(CssSheet *,size_t first,uint64_t features,uint64_t subset);
#endif
