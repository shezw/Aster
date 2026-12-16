/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "capabilities.h"
bool css_property_supported(CssProperty p)
{
    switch (p) {
    case CSS_CURSOR:
    case CSS_UNKNOWN_PROPERTY: return false;
    default: return p<CSS_PROPERTY_COUNT || p==CSS_CUSTOM_PROPERTY;
    }
}
size_t css_supported_longhand_count(void)
{
    size_t count=0;
    for (CssProperty p=0;p<CSS_LONGHAND_COUNT;++p) if (css_property_supported(p)) ++count;
    return count;
}
size_t css_supported_longhands(CssProperty p,CssProperty out[CSS_LONGHAND_COUNT])
{
    if (!css_property_supported(p)) return 0;
    size_t count=css_property_longhands(p,out),write=0;
    for (size_t i=0;i<count;++i) if (css_property_supported(out[i])) out[write++]=out[i];
    return write;
}
static bool keyword(const CssSyntax *s,const CssAssignment *a,const char *word)
{
    if (a->literal) return !strcmp(a->literal,word);
    CssRange r=a->value; r.begin=css_space(s,r.begin,r.end);
    while (r.end>r.begin && s->tokens[r.end-1].kind==CSS_SPACE) --r.end;
    return r.end==r.begin+1 && s->tokens[r.begin].kind==CSS_IDENT && css_equal(s,s->tokens[r.begin].text,word,true);
}
static bool supported(const CssSyntax *s,const CssAssignment *a)
{
    /* all resets recognized properties; absent rendering features have no
     * effect to reset. It must not become invalid as the registry expands. */
    if (a->source==CSS_ALL) return true;
    if (!css_property_supported(a->property)) return false;
    if (a->pending || (!a->literal && css_wide(s,a->value)!=CSS_WIDE_NONE)) return true;
    switch (css_box_physical(a->property,false)) {
    case CSS_OVERFLOW_X: case CSS_OVERFLOW_Y:
        return keyword(s,a,"visible") || keyword(s,a,"hidden") || keyword(s,a,"clip") || keyword(s,a,"auto") || keyword(s,a,"scroll") || keyword(s,a,"overlay");
    case CSS_VISIBILITY: return !keyword(s,a,"collapse");
    case CSS_TEXT_ALIGN: return !keyword(s,a,"justify");
    case CSS_TEXT_TRANSFORM: return keyword(s,a,"none");
    case CSS_WORD_BREAK: case CSS_OVERFLOW_WRAP: case CSS_UNICODE_BIDI: return keyword(s,a,"normal");
    case CSS_VERTICAL_ALIGN: return keyword(s,a,"middle") || keyword(s,a,"baseline") || keyword(s,a,"top") || keyword(s,a,"bottom");
    case CSS_TEXT_DECORATION_STYLE: return keyword(s,a,"solid");
    default: return true;
    }
}
bool css_expansion_supported(const CssSyntax *s,const CssExpansion *expansion)
{
    for (size_t i=0;i<expansion->count;++i) if (!supported(s,&expansion->entries[i])) return false;
    return true;
}
