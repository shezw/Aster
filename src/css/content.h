/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CSS_CONTENT_H
#define ASTER_CSS_CONTENT_H
#include "syntax.h"
#include "aster/document.h"
bool css_content_valid(const CssSyntax *,CssRange);
/* Non-keyword content resolves to plain text at computed-value time. attr()
 * reads the originating element. Strings never become markup or URLs. */
AsterStatus css_content_compute(Aster *,const CssSyntax *,CssRange,const AsterNode *,HtmlBuffer *);
#endif
