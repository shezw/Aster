/* Aster | Document and form named properties | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_DOM_NAMED_H
#define ASTER_DOM_NAMED_H
#include "dom_internal.h"

/* Weak candidates in tree order. Attribute views never outlive a lookup.
 * A document revision or adoption invalidates all borrowed node pointers. */
typedef struct DomNamedIndex {
    AsterDocument *document;
    uint64_t epoch,filter;
    AsterNode **items;
    size_t count,capacity,listed;
} DomNamedIndex;
typedef struct DomPastName {
    struct DomPastName *next;
    AsterNode *element;
    size_t length;
    char name[];
} DomPastName;
typedef struct { AsterNode node; DomNamedIndex index; DomPastName *past; } DomForm;
typedef enum { DOM_NAME_DOCUMENT, DOM_NAME_CONTROL, DOM_NAME_IMAGE } DomNameKind;

typedef enum { DOM_LIST_FORMS, DOM_LIST_IMAGES, DOM_LIST_EMBEDS, DOM_LIST_LINKS, DOM_LIST_SCRIPTS, DOM_LIST_COUNT } DomListKind;
void dom_lists_tree_changed(AsterDocument *);
void dom_lists_href_changed(AsterNode *,const DomAttribute *);
AsterStatus dom_list_lookup(AsterDocument *,DomListKind,int64_t,const AsterStringView *,size_t *,AsterNode **);
AsterStatus dom_named_index(AsterNode *,DomNamedIndex **);
void dom_named_release(AsterNode *);
void dom_named_owner_changed(AsterNode *);
uint32_t dom_name_hash(AsterStringView);
bool dom_named_possible(const DomNamedIndex *,AsterStringView);
bool dom_named_matches(const AsterNode *,DomNameKind,AsterStringView);
AsterStringView dom_named_key(const AsterNode *,DomNameKind,bool id);
AsterNode *dom_named_past(AsterNode *,AsterStringView);
AsterStatus dom_named_remember(AsterNode *,AsterStringView,AsterNode *);
#endif
