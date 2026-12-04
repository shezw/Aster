/* Aster | Live document-order traversal | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_DOM_NODE_ITERATOR_H
#define ASTER_DOM_NODE_ITERATOR_H
#include "dom_internal.h"

typedef struct {
    AsterNode *node;
    bool before;
} DomIteratorPosition;

typedef struct DomNodeIterator {
    struct DomNodeIterator *prev,*next;
    AsterNode *root;
    DomIteratorPosition reference,*pending;
} DomNodeIterator;

void dom_iterator_open(DomNodeIterator *,AsterNode *);
void dom_iterator_close(DomNodeIterator *);
AsterNode *dom_iterator_step(AsterNode *root,DomIteratorPosition *,bool forward);
void dom_iterators_remove(AsterNode *);
#endif
