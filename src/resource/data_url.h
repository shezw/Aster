/* Aster | Inline data resources | 2026-11-27
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_DATA_URL_H
#define ASTER_DATA_URL_H
#include "aster/document.h"
#include "../html/html_internal.h"
/* NOT_FOUND means the input has another scheme. Outputs are initially empty. */
AsterStatus web_data_url_name(Aster *,AsterStringView,HtmlBuffer *);
/* Canonical URL in, bounded binary body out. The MIME essence borrows the URL
 * or a static fallback. html_string() provides a terminator even for an empty body. */
AsterStatus web_data_url_decode(Aster *,const char *,HtmlBuffer *,AsterStringView *);
bool web_mime_is(AsterStringView,const char *lowercase_literal);
AsterStringView web_mime_essence(const char *,size_t);
#endif
