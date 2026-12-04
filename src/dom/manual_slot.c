/* Aster | HTML manual slot distribution | 2026-11-27
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "dom_internal.h"

/* Per-instance reverse index. Only explicitly assigned slottables have an
 * entry. Neither endpoint is retained; DOM disposal removes weak links. */
typedef struct DomManualLink {
    AsterNode *node;
    DomSlot *slot;
    struct DomManualLink *prev,*next,*bucket_next;
    bool selected;
} Link;
typedef struct DomManualMap {
    size_t capacity,count;
    Link *buckets[];
} Map;

static size_t bucket(const Map *m,const AsterNode *n)
{
    uintptr_t key=(uintptr_t)n>>3;
    key^=key>>13;
    return (size_t)(key*UINT32_C(0x9e3779b1)) & (m->capacity-1);
}
static Link *lookup(const AsterNode *n)
{
    Map *m=n->document->owner->manual_assignments;
    if(m)for(Link *v=m->buckets[bucket(m,n)];v;v=v->bucket_next)
        if(v->node==n)return v;
    return NULL;
}
static Link *ensure(Aster *a,AsterNode *n)
{
    Link *link=lookup(n);
    if(link)return link;
    Map *m=a->manual_assignments;
    link=aster_allocate(a,sizeof(*link));
    if(!link)return NULL;
    if(!m || m->count>=m->capacity){
        size_t capacity=m?2*m->capacity:8;
        Map *larger=capacity<=(SIZE_MAX-sizeof(Map))/sizeof(Link *)?
            aster_allocate(a,sizeof(Map)+capacity*sizeof(Link *)):NULL;
        if(!larger){aster_free(a,link);return NULL;}
        larger->capacity=capacity;larger->count=m?m->count:0;
        memset(larger->buckets,0,capacity*sizeof(Link *));
        if(m)for(size_t i=0;i<m->capacity;++i){
            for(Link *v=m->buckets[i],*next;v;v=next){
                next=v->bucket_next;
                size_t j=bucket(larger,v->node);
                v->bucket_next=larger->buckets[j];larger->buckets[j]=v;
            }
        }
        aster_free(a,m);a->manual_assignments=m=larger;
    }
    size_t i=bucket(m,n);
    *link=(Link){.node=n,.bucket_next=m->buckets[i]};
    m->buckets[i]=link;++m->count;
    return link;
}
static void unlink_slot(Link *v)
{
    if(!v->slot)return;
    if(v->prev)v->prev->next=v->next;else v->slot->first=v->next;
    if(v->next)v->next->prev=v->prev;else v->slot->last=v->prev;
    v->slot=NULL;
}
static void forget(Link *v)
{
    Aster *a=v->node->document->owner;Map *m=a->manual_assignments;
    Link **p=&m->buckets[bucket(m,v->node)];
    while(*p!=v)p=&(*p)->bucket_next;
    *p=v->bucket_next;
    unlink_slot(v);aster_free(a,v);
    if(!--m->count){aster_free(a,m);a->manual_assignments=NULL;}
}

static AsterNode *manual_host(AsterNode *slot)
{
    if(!slot->document->shadow_count)return NULL;
    AsterNode *host=dom_shadow_host(dom_tree_root(slot,false));
    return host && host->shadow->manual?host:NULL;
}
AsterNode *dom_manual_slot(AsterNode *n,AsterNode *root)
{
    Link *v=lookup(n);
    if(!v || !v->slot)return NULL;
    AsterNode *slot=&v->slot->node;
    return dom_tree_root(slot,false)==root?slot:NULL;
}
static AsterNode *host_child(Link *v,AsterNode *host)
{
    for(;v;v=v->next)if(v->node->parent==host)return v->node;
    return NULL;
}
AsterNode *dom_manual_first(AsterNode *slot,AsterNode *host)
{return host_child(((DomSlot *)slot)->first,host);}
AsterNode *dom_manual_next(AsterNode *n)
{
    Link *v=lookup(n);
    if(!v || !v->slot || !n->parent || manual_host(&v->slot->node)!=n->parent)return NULL;
    return host_child(v->next,n->parent);
}
void dom_manual_forget(AsterNode *node)
{
    Link *v=lookup(node);
    if(v)forget(v);
    if(dom_is(node,"slot")){
        DomSlot *slot=(DomSlot *)node;
        while(slot->first)forget(slot->first);
    }
}

static void signal(AsterNode *slot)
{
    Aster *owner=slot->document->owner;
    if(owner->signal_slot)owner->signal_slot(owner->script,slot);
}
static void mark(DomSlot **list,DomSlot *slot)
{
    if(slot->changed)return;
    slot->changed=true;slot->changed_next=*list;*list=slot;
}
static void announce(DomSlot *list)
{
    while(list){
        AsterNode *root=dom_tree_root(&list->node,false);
        dom_changed(list->node.document);
        if(!list->changed_next){signal(&list->node);list->changed=false;return;}
        /* Multiple slots in one root are signalled in tree order, regardless
         * of argument or listener registration order. */
        for(AsterNode *n=root;n;n=dom_subtree_next(n,root)){
            if(dom_is(n,"slot") && ((DomSlot *)n)->changed){signal(n);((DomSlot *)n)->changed=false;}
        }
        while(list && !list->changed)list=list->changed_next;
    }
}

AsterStatus dom_manual_assign(AsterNode *slot,AsterNode **nodes,size_t count)
{
    Aster *owner=slot->document->owner;
    DomSlot *target=(DomSlot *)slot;
    size_t unique=0;
    /* The binding validates the whole sequence before entry. Prepare all
     * edges before changing membership so budget failures are atomic. */
    for(size_t i=0;i<count;++i){
        Link *v=ensure(owner,nodes[i]);
        if(!v){
            for(size_t j=0;j<unique;++j){
                v=lookup(nodes[j]);v->selected=false;
                if(!v->slot)forget(v);
            }
            return ASTER_NOMEM;
        }
        if(!v->selected){nodes[unique++]=nodes[i];v->selected=true;}
    }

    DomSlot *changed=NULL;
    AsterNode *host=manual_host(slot);
    AsterNode *prior=host?dom_manual_first(slot,host):NULL;
    for(size_t i=0;host && i<unique;++i){
        if(nodes[i]->parent!=host)continue;
        if(nodes[i]!=prior){mark(&changed,target);break;}
        prior=dom_manual_next(prior);
    }
    if(prior)mark(&changed,target);
    for(Link *v=target->first,*next;v;v=next){
        next=v->next;
        if(!v->selected)forget(v);
    }
    for(size_t i=0;i<unique;++i){
        Link *v=lookup(nodes[i]);
        if(v->slot && v->slot!=target && nodes[i]->parent &&
           manual_host(&v->slot->node)==nodes[i]->parent)mark(&changed,v->slot);
        unlink_slot(v);
        v->slot=target;v->selected=false;v->prev=target->last;v->next=NULL;
        if(target->last)target->last->next=v;else target->first=v;
        target->last=v;
    }
    announce(changed);
    return ASTER_OK;
}

/* Called with the old tree still intact on removal, or the new tree already
 * linked on insertion. Moving a light child does not erase its manual link. */
void dom_manual_tree_change(AsterNode *parent,AsterNode *child)
{
    if(dom_shadow_root(parent) && parent->shadow->manual){
        AsterNode *slot=dom_manual_slot(child,parent->shadow->root);
        if(slot)signal(slot);
    }
    if(!parent->document->shadow_count)return;
    AsterNode *host=dom_shadow_host(dom_tree_root(parent,false));
    if(!host)return;
    if(dom_is(parent,"slot") && dom_flat_first(parent)==parent->first)signal(parent);
    if(!host->shadow->manual || !parent->document->owner->manual_assignments)return;
    for(AsterNode *n=child;n;n=dom_subtree_next(n,child)){
        if(dom_is(n,"slot") && dom_manual_first(n,host))signal(n);
    }
}
