/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_VIEW_FONT_FAMILY_H
#define ASTER_VIEW_FONT_FAMILY_H
#include "fonts.h"
typedef struct {size_t offset,length;bool generic;} ViewFontFamily;
typedef struct ViewFontFamilies {
    Aster *owner;size_t references,count,capacity;
    HtmlBuffer source,names;
    ViewFontFamily *families;
} ViewFontFamilies;
typedef struct {ViewFontFamilies *entries[8];unsigned next;} ViewFontFamilyCache;
AsterStatus view_font_families(Aster *,ViewFontFamilyCache *,AsterStringView,ViewFontFamilies **);
void view_font_families_release(ViewFontFamilies *);
void view_font_families_clear(ViewFontFamilyCache *);
#endif
