/* Aster | NodeIterator traversal and pre-removal steps | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "node_iterator.h"

void dom_iterator_open(DomNodeIterator *it,AsterNode *root)
{
    Aster *a=root->document->owner;
    *it=(DomNodeIterator){.root=root,.reference={root,true},.next=a->node_iterators};
    if(it->next)it->next->prev=it;
    a->node_iterators=it;
}

void dom_iterator_close(DomNodeIterator *it)
{
    if(it->prev)it->prev->next=it->next;
    else it->root->document->owner->node_iterators=it->next;
    if(it->next)it->next->prev=it->prev;
}

static AsterNode *following_subtree(AsterNode *root,AsterNode *node)
{
    while(node!=root && !node->next)node=node->parent;
    return node==root?NULL:node->next;
}

static AsterNode *preceding(AsterNode *node)
{
    if(!node->prev)return node->parent;
    node=node->prev;
    while(node->last)node=node->last;
    return node;
}

AsterNode *dom_iterator_step(AsterNode *root,DomIteratorPosition *p,bool forward)
{
    AsterNode *node=p->node;
    if(forward && !p->before)node=node->first?node->first:following_subtree(root,node);
    if(!forward && p->before)node=node==root?NULL:preceding(node);
    if(node)*p=(DomIteratorPosition){node,!forward};
    return node;
}

static void pre_remove(AsterNode *root,DomIteratorPosition *p,AsterNode *removed)
{
    /* Reaching root first also excludes removal of the root or its ancestors. */
    AsterNode *n=p->node;
    while(n!=root && n!=removed)n=n->parent;
    if(n==root)return;
    if(p->before){
        AsterNode *next=following_subtree(root,removed);
        if(next){p->node=next;return;}
    }
    *p=(DomIteratorPosition){preceding(removed),false};
}

void dom_iterators_remove(AsterNode *removed)
{
    for(DomNodeIterator *it=removed->document->owner->node_iterators;it;it=it->next){
        if(it->root->document!=removed->document)continue;
        pre_remove(it->root,&it->reference,removed);
        if(it->pending)pre_remove(it->root,it->pending,removed);
    }
}
