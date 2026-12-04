/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CSS_BACKGROUND_H
#define ASTER_CSS_BACKGROUND_H
#include "properties.h"
#include "background_geometry.h"
#include "background_image.h"
enum {CSS_BACKGROUND_SCROLL,CSS_BACKGROUND_FIXED,CSS_BACKGROUND_LOCAL};
enum {CSS_BACKGROUND_BORDER_BOX,CSS_BACKGROUND_PADDING_BOX,CSS_BACKGROUND_CONTENT_BOX};
enum {CSS_BACKGROUND_LONGHANDS=7,CSS_BACKGROUND_COLOR_SLOT=7,CSS_BACKGROUND_SLOTS=8};
typedef union {CssPosition position;CssBackgroundSize size;uint8_t repeat[2];uint8_t keyword;} CssBackgroundItem;
typedef struct CssBackgroundList {
    Aster *owner;
    size_t references,count;
    uint64_t hash;
    CssProperty property;
    CssBackgroundImages *images; /* IMAGE uses this payload and no items. */
    CssBackgroundItem items[];
} CssBackgroundList;
bool css_background_property(CssProperty);
CssProperty css_layer_grammar(CssProperty);
AsterStatus css_background_next(const CssSyntax *,CssRange *remaining,CssRange *item,bool *last);
bool css_background_layer(const CssSyntax *,CssRange,bool final_layer,CssRange out[CSS_BACKGROUND_SLOTS]);
bool css_mask_layer(const CssSyntax *,CssRange,CssRange out[6]);
bool css_background_valid(CssProperty,const CssSyntax *,CssRange);
bool css_background_shorthand(const CssSyntax *,CssRange,CssRange *final_color);
bool css_mask_shorthand(const CssSyntax *,CssRange);
AsterStatus css_background_compute(Aster *,CssProperty,bool shorthand,const CssSyntax *,CssRange,
    const CssNumericContext *,const AsterNode *,CssBackgroundList **);
void css_background_retain(CssBackgroundList *);
void css_background_release(CssBackgroundList *);
bool css_background_equal(const CssBackgroundList *,const CssBackgroundList *);
AsterStatus css_background_serialize(const CssBackgroundList *,const float current[4],HtmlBuffer *);
/* CSSOM resolved lists follow the image-layer count; stored computed lists
 * remain intact for inheritance and future changes to background-image. */
AsterStatus css_background_serialize_layers(const CssBackgroundList *,const float current[4],size_t,HtmlBuffer *);
AsterStatus css_background_specified(Aster *,const CssSyntax *,const CssAssignment *,HtmlBuffer *);
AsterStatus css_background_join(Aster *,const HtmlBuffer parts[CSS_BACKGROUND_SLOTS],bool computed,HtmlBuffer *);
AsterStatus css_mask_join(Aster *,const HtmlBuffer parts[6],bool computed,HtmlBuffer *);
#endif
