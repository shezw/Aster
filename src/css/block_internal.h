/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CSS_BLOCK_INTERNAL_H
#define ASTER_CSS_BLOCK_INTERNAL_H
#include "declaration_block.h"
typedef struct { Aster *owner; size_t references; CssSyntax syntax; } CssValueArena;
typedef struct {
    CssValueArena *arena;
    CssAssignment assignment;
    CssSpan custom_name,raw_custom;
    bool important;
} CssBlockEntry;
struct CssDeclarationBlock { Aster *owner; CssBlockEntry *entries; size_t count,capacity; };
size_t css_block_find(const CssDeclarationBlock *,CssProperty,AsterStringView);
AsterStatus css_entry_serialize(const CssDeclarationBlock *,const CssBlockEntry *,bool original_pending,HtmlBuffer *);
#endif
