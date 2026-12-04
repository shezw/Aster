/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CSS_BACKGROUND_IMAGE_H
#define ASTER_CSS_BACKGROUND_IMAGE_H
#include "gradient.h"
typedef struct {
    CssGradient *gradient;
    HtmlBuffer url;
    HtmlBuffer resolved;
    AsterStatus resolution;
    bool has_url; /* url("") is an invalid resource, not the keyword none. */
} CssBackgroundImage;
typedef struct {
    Aster *owner;
    size_t references,count;
    bool mask_source; /* CSS mask-image uses this list as coverage and requires anonymous CORS. */
    HtmlBuffer base; /* Consuming stylesheet URL; owned independently of syntax. */
    CssBackgroundImage items[];
} CssBackgroundImages;
/* Computed image payload shared by the CSS cascade and background painter.
 * URL normalization, access checks and loading belong to the resource user.
 * The original URL and consuming base survive syntax/stylesheet destruction. */
bool css_background_image_valid(const CssSyntax *,CssRange);
bool css_background_image_url(const CssSyntax *,CssRange,AsterStringView *);
AsterStatus css_background_image_item(Aster *,const CssSyntax *,CssRange,const CssNumericContext *,CssBackgroundImage *);
AsterStatus css_background_image_resolve(CssBackgroundImages *);
AsterStatus css_background_image_compute(Aster *,const CssSyntax *,CssRange,const CssNumericContext *,
    AsterStringView base,CssBackgroundImages **);
void css_background_image_retain(CssBackgroundImages *);
void css_background_image_release(CssBackgroundImages *);
/* Serialize the stored, unresolved URL. Final CSSOM integration must supply
 * resolved URLs; this helper alone is not a computed-style serializer. */
AsterStatus css_background_image_serialize(const CssBackgroundImages *,const float current[4],HtmlBuffer *);
#endif
