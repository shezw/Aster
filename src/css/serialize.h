/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CSS_SERIALIZE_H
#define ASTER_CSS_SERIALIZE_H
#include "syntax.h"
AsterStatus css_serialize_identifier(Aster *,AsterStringView,HtmlBuffer *);
AsterStatus css_serialize_string(Aster *,AsterStringView,HtmlBuffer *);
AsterStatus css_serialize_color_channels(Aster *,unsigned space,unsigned missing,const float channels[4],HtmlBuffer *);
AsterStatus css_serialize_number(Aster *,double,HtmlBuffer *);
AsterStatus css_serialize_family(Aster *,const CssSyntax *,CssRange,HtmlBuffer *);
AsterStatus css_serialize_tokens(Aster *,const CssSyntax *,CssRange,bool fold_names,bool preserve_number_type,HtmlBuffer *);
AsterStatus css_serialize_media_tokens(Aster *,const CssSyntax *,CssRange,HtmlBuffer *);
AsterStatus css_serialize_font(Aster *,const HtmlBuffer parts[5],bool computed,HtmlBuffer *);
AsterStatus css_serialize_join(Aster *,const HtmlBuffer *,size_t,bool four_sides,HtmlBuffer *);
#endif
