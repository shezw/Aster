/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CSS_MEDIA_H
#define ASTER_CSS_MEDIA_H
#include "computed.h"
void css_sheet_evaluate_conditions(CssSheet *,const CssComputeEnvironment *);
bool css_media_matches(const CssSyntax *,CssRange,const CssComputeEnvironment *);
bool css_container_parse_prelude(const CssSyntax *,CssRange,AsterStringView *name,CssRange *condition);
bool css_container_matches(const CssSyntax *,CssRange condition,double width,double height,bool has_block,const CssComputeEnvironment *);
AsterStatus css_media_text(Aster *,const CssSyntax *,CssRange,HtmlBuffer *);
#endif
