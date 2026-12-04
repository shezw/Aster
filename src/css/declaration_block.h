/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CSS_DECLARATION_BLOCK_H
#define ASTER_CSS_DECLARATION_BLOCK_H
#include "cascade.h"
typedef struct CssDeclarationBlock CssDeclarationBlock;
AsterStatus css_block_parse(Aster *,const char *,size_t,CssDeclarationBlock **);
AsterStatus css_block_clone(const CssDeclarationBlock *,CssDeclarationBlock **);
void css_block_destroy(CssDeclarationBlock *);
size_t css_block_length(const CssDeclarationBlock *);
AsterStringView css_block_item(const CssDeclarationBlock *,size_t);
bool css_block_priority(const CssDeclarationBlock *,AsterStringView);
AsterStatus css_block_value(const CssDeclarationBlock *,AsterStringView,HtmlBuffer *);
AsterStatus css_block_serialize(const CssDeclarationBlock *,HtmlBuffer *);
/* Invalid declarations are ignored; allocation failure leaves the old block
 * intact. Empty setter value removes the property. clone() provides a cheap
 * transaction when the caller must also update a DOM attribute atomically. */
AsterStatus css_block_set(CssDeclarationBlock *,AsterStringView name,AsterStringView value,bool important,bool *changed);
AsterStatus css_block_set_prop(CssDeclarationBlock *,CssProperty prop,AsterStringView name,AsterStringView value,bool important,bool *changed);
bool css_block_remove(CssDeclarationBlock *,AsterStringView);
bool css_block_remove_prop(CssDeclarationBlock *,CssProperty prop,AsterStringView name);
AsterStatus css_block_apply(const CssDeclarationBlock *,CssCascade *,CssOrigin,uint64_t specificity,bool inline_style);
#endif
