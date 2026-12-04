/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CSS_FONT_FACE_H
#define ASTER_CSS_FONT_FACE_H
#include "sheet.h"
typedef struct {uint32_t first,last;} CssFontRange;
typedef enum {CSS_FACE_NORMAL,CSS_FACE_ITALIC,CSS_FACE_OBLIQUE} CssFontSlant;
typedef enum {CSS_FONT_AUTO,CSS_FONT_BLOCK,CSS_FONT_SWAP,CSS_FONT_FALLBACK,CSS_FONT_OPTIONAL} CssFontDisplay;
typedef struct {HtmlBuffer value;bool local,supported;} CssFontSource;
typedef struct {
    Aster *owner;
    HtmlBuffer family;
    CssFontSource *sources;size_t source_count;
    CssFontRange *ranges;size_t range_count;
    double weight[2],angle[2],stretch[2];
    CssFontSlant style;
    CssFontDisplay display;
    bool valid;
} CssFontFace;
typedef enum { CSS_FACE_FAMILY, CSS_FACE_SRC, CSS_FACE_WEIGHT, CSS_FACE_STYLE, CSS_FACE_STRETCH,
    CSS_FACE_RANGE, CSS_FACE_DISPLAY, CSS_FACE_DESCRIPTOR_COUNT } CssFaceDescriptor;
AsterStatus css_font_descriptor(CssFontFace *,CssFaceDescriptor,AsterStringView);
/* Descriptors are independent from element properties. Invalid declarations
 * are ignored; a missing family/src disables the rule. All owned data is
 * budgeted and survives destruction of the parsed sheet. */
AsterStatus css_font_face_parse(const CssSheet *,uint32_t rule,CssFontFace *);
bool css_font_format_supported(const CssSyntax *,const CssToken *);
bool css_font_tech_supported(const CssSyntax *,const CssToken *);
void css_font_face_destroy(CssFontFace *);
#endif
