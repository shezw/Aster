/* Aster | Cascade layer names and source order | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CSS_LAYERS_H
#define ASTER_CSS_LAYERS_H
#include "sheet.h"
typedef struct CssLayerBinding CssLayerBinding;
struct CssDocumentStyle;
struct CssShadowStyles;
bool css_layer_names(const CssSyntax *,CssRange,bool list,bool anonymous);
AsterStatus css_layers_build(struct CssDocumentStyle *,struct CssShadowStyles *);
void css_layers_clear(Aster *,struct CssShadowStyles *);
uint32_t css_layer_order(const CssLayerBinding *,const CssSheet *,uint32_t block);
#endif
