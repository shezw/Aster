/* Aster | Constructed author sheets and document adoption | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CSS_CONSTRUCTED_H
#define ASTER_CSS_CONSTRUCTED_H
#include "document_style.h"
typedef struct CssConstructed {
    AsterDocument *document;
    CssSheet *parsed;
    CssSyntax media;
    size_t references;
    bool disabled,associated,opaque;
    AsterNode *owner_node;
    HtmlBuffer href,title;
    void *binding; /* Weak, cleared by the realm when its wrapper dies. */
} CssConstructed;
AsterStatus css_constructed_create(AsterDocument *,AsterStringView base,AsterStringView media,bool disabled,CssConstructed **);
AsterStatus css_sheet_catalog(AsterNode *root,AsterNode ***items,size_t *count);
AsterStatus css_sheet_associate(AsterNode *owner,CssConstructed **out);
void css_constructed_release(CssConstructed *);
void css_constructed_changed(CssConstructed *);
AsterStatus css_constructed_parse(CssConstructed *,AsterStringView,CssSheet **);
void css_constructed_replace(CssConstructed *,CssSheet *);
/* Change one slot or truncate the list. Each duplicate is a separate cascade position. */
AsterStatus css_adopt_set(AsterNode *,size_t,CssConstructed *);
AsterStatus css_adopt_truncate(AsterNode *,size_t);
#endif
