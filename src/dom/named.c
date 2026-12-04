/* Aster | Native names, form owners and past names | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "named.h"
#include "edit.h"

static bool same(AsterStringView a,AsterStringView b)
{return a.length==b.length && !memcmp(a.data,b.data,a.length);}
static AsterNode *next_node(AsterNode *n,const AsterNode *root)
{
    if(n->first)return n->first;
    while(n!=root && !n->next)n=n->parent;
    return n==root?NULL:n->next;
}
/* A live document collection only needs a count and a position for ordered
 * index reads. It never retains detached nodes or an array of JS wrappers. */
typedef struct {
    uint64_t epoch;
    AsterNode *position;
    size_t index,length;
    bool counted;
} ListCursor;
typedef struct DomDocumentLists {
    uint64_t epoch;
    ListCursor cursors[DOM_LIST_COUNT];
} DomDocumentLists;

void dom_lists_tree_changed(AsterDocument *d)
{
    ++d->lists->epoch;
}

void dom_lists_href_changed(AsterNode *node,const DomAttribute *attr)
{
    if(attr->ns==ASTER_NS_NONE && !strcmp(html_string(&attr->name),"href") && dom_name_in(node,"a area"))
        node->document->lists->cursors[DOM_LIST_LINKS]=(ListCursor){0};
}

static bool list_member(AsterNode *node,DomListKind kind)
{
    static const char *const tag[DOM_LIST_COUNT]={"form","img","embed",NULL,"script"};
    if(kind!=DOM_LIST_LINKS)return dom_is(node,tag[kind]);
    bool present=false;
    if(dom_name_in(node,"a area"))dom_control_attr(node,"href",&present);
    return present;
}

AsterStatus dom_list_lookup(AsterDocument *d,DomListKind kind,int64_t index,const AsterStringView *name,
                            size_t *length,AsterNode **out)
{
    *out=NULL;
    if(!d->lists){
        d->lists=aster_allocate(d->owner,sizeof(*d->lists));
        if(!d->lists)return ASTER_NOMEM;
        *d->lists=(DomDocumentLists){0};
    }
    ListCursor *cursor=&d->lists->cursors[kind];
    if(cursor->epoch!=d->lists->epoch)*cursor=(ListCursor){.epoch=d->lists->epoch};
    if(name && !name->length)return ASTER_OK;
    if(!name && cursor->counted){
        *length=cursor->length;
        if(index<0 || (uint64_t)index>=cursor->length)return ASTER_OK;
    }
    AsterNode *node=d->root->first;
    size_t count=0;
    if(!name && cursor->position && (index<0 || (uint64_t)index>=cursor->index)){
        if(index>=0 && (uint64_t)index==cursor->index){*out=cursor->position;return ASTER_OK;}
        node=next_node(cursor->position,d->root);
        count=cursor->index+1;
    }
    for(;node;node=next_node(node,d->root)){
        if(!list_member(node,kind))continue;
        if(name){
            if(same(dom_control_attr(node,"id",NULL),*name) || same(dom_control_attr(node,"name",NULL),*name)){
                *out=node;return ASTER_OK;
            }
        }else if(index>=0 && (uint64_t)index==count){
            cursor->position=*out=node;cursor->index=count;return ASTER_OK;
        }
        ++count;
    }
    cursor->counted=true;
    *length=cursor->length=count;
    return ASTER_OK;
}

uint32_t dom_name_hash(AsterStringView key)
{
    uint32_t h=2166136261u;
    for(size_t i=0;i<key.length;++i)h=(h^(unsigned char)key.data[i])*16777619u;
    return h;
}
static uint64_t bit(AsterStringView key)
{
    return UINT64_C(1)<<(dom_name_hash(key)>>26);
}
AsterStringView dom_named_key(const AsterNode *n,DomNameKind kind,bool id)
{
    if(id && kind==DOM_NAME_DOCUMENT && !dom_is(n,"object") &&
       !(dom_is(n,"img") && dom_control_attr(n,"name",NULL).length))return (AsterStringView){"",0};
    return dom_control_attr(n,id?"id":"name",NULL);
}
bool dom_named_matches(const AsterNode *n,DomNameKind kind,AsterStringView key)
{
    if(!key.length || (kind==DOM_NAME_CONTROL && dom_is(n,"img")) || (kind==DOM_NAME_IMAGE && !dom_is(n,"img")))return false;
    return same(dom_named_key(n,kind,false),key) || same(dom_named_key(n,kind,true),key);
}
bool dom_named_possible(const DomNamedIndex *index,AsterStringView key)
{return key.length && (index->filter & bit(key));}
static AsterStatus add(Aster *a,DomNamedIndex *index,AsterNode *n)
{
    if(index->count==index->capacity){
        size_t cap=index->capacity?index->capacity*2:8;
        if(cap<index->capacity || cap>UINT32_MAX || cap>SIZE_MAX/sizeof(*index->items))return ASTER_LIMIT;
        AsterNode **items=aster_reallocate(a,index->items,cap*sizeof(*items));
        if(!items)return ASTER_NOMEM;
        index->items=items;index->capacity=cap;
    }
    index->items[index->count++]=n;return ASTER_OK;
}
AsterStatus dom_named_index(AsterNode *root,DomNamedIndex **out)
{
    AsterDocument *d=root->document;
    bool doc=root->type==ASTER_NODE_DOCUMENT;
    if(doc && !d->named){
        d->named=aster_allocate(d->owner,sizeof(*d->named));if(!d->named)return ASTER_NOMEM;
        *d->named=(DomNamedIndex){0};
    }
    DomNamedIndex *index=doc?d->named:&((DomForm *)root)->index;
    if(index->document==d && index->epoch==d->named_epoch){*out=index;return ASTER_OK;}
    index->document=NULL;index->count=index->listed=index->filter=0;
    if(doc && !d->named_elements){
        aster_free(d->owner,index->items);index->items=NULL;index->capacity=0;
        index->document=d;index->epoch=d->named_epoch;*out=index;return ASTER_OK;
    }
    AsterNode *tree=root;
    if(!doc)while(tree->parent)tree=tree->parent;
    for(AsterNode *n=tree;n;n=next_node(n,tree)){
        if(doc){
            if(!(n->dom_flags & DOM_TAG_NAMED_DOC))continue;
        }else if(n->form_owner!=root || n->type!=ASTER_NODE_ELEMENT ||
                 ((n->dom_flags & DOM_TAG_INPUT) && dom_input_type(n)==DOM_INPUT_IMAGE))continue;
        DomNameKind kind=doc?DOM_NAME_DOCUMENT:DOM_NAME_CONTROL;
        AsterStringView id=dom_named_key(n,kind,true),name=dom_named_key(n,kind,false);
        if(doc && !id.length && !name.length)continue;
        AsterStatus st=add(d->owner,index,n);if(st!=ASTER_OK)return st;
        if(!doc && !dom_is(n,"img"))++index->listed;
        if(id.length)index->filter|=bit(id);
        if(name.length)index->filter|=bit(name);
    }
    if(!index->count){aster_free(d->owner,index->items);index->items=NULL;index->capacity=0;}
    else if(index->capacity>16 && index->count<index->capacity/4){
        AsterNode **items=aster_reallocate(d->owner,index->items,index->count*sizeof(*items));
        if(items){index->items=items;index->capacity=index->count;}
    }
    index->document=d;index->epoch=d->named_epoch;*out=index;return ASTER_OK;
}
static DomPastName **past_slot(DomForm *form,AsterStringView key)
{
    DomPastName **slot=&form->past;
    while(*slot && !same((AsterStringView){(*slot)->name,(*slot)->length},key))slot=&(*slot)->next;
    return slot;
}
AsterNode *dom_named_past(AsterNode *form,AsterStringView key)
{
    DomPastName *entry=*past_slot((DomForm *)form,key);
    return entry?entry->element:NULL;
}
AsterStatus dom_named_remember(AsterNode *form,AsterStringView key,AsterNode *element)
{
    DomPastName **slot=past_slot((DomForm *)form,key);
    if(!*slot){
        if(key.length>SIZE_MAX-sizeof(**slot))return ASTER_LIMIT;
        *slot=aster_allocate(form->document->owner,sizeof(**slot)+key.length);
        if(!*slot)return ASTER_NOMEM;
        **slot=(DomPastName){.length=key.length};memcpy((*slot)->name,key.data,key.length);
    }
    (*slot)->element=element;return ASTER_OK;
}
void dom_named_owner_changed(AsterNode *n)
{
    if(!n->form_owner)return;
    DomPastName **slot=&((DomForm *)n->form_owner)->past;
    while(*slot){
        DomPastName *entry=*slot;
        if(entry->element==n){*slot=entry->next;aster_free(n->document->owner,entry);}
        else slot=&entry->next;
    }
}
void dom_named_release(AsterNode *n)
{
    Aster *a=n->document->owner;
    if(dom_is(n,"form")){
        DomForm *f=(DomForm *)n;aster_free(a,f->index.items);
        while(f->past){DomPastName *p=f->past;f->past=p->next;aster_free(a,p);}
    }else if(n->type==ASTER_NODE_DOCUMENT && n->document->named){
        aster_free(a,n->document->named->items);aster_free(a,n->document->named);n->document->named=NULL;
    }
}
