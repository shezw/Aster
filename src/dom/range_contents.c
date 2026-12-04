/* Aster | DOM Range deletion, extraction and cloning | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "live_range.h"
#include "edit.h"

/* Snapshot the top-level nodes of each selected run. A whole subtree needs
 * only one entry when moved. Allocate partial copies and both replacement
 * strings before changing the source tree. */
typedef struct {
    AsterNode *node,*destination;
    bool cloned;
} Transfer;
typedef struct {
    AsterNode *node;
    uint32_t offset,count;
    HtmlBuffer remaining;
} TextCut;
typedef struct {
    Aster *owner;
    DomRangeContents mode;
    Transfer *items;
    size_t length,capacity;
    TextCut start,end;
} Contents;
typedef struct {
    AsterNode *original,*copy;
} Edge;

static AsterNode *child_at(DomPoint point)
{
    AsterNode *n=point.node->first;
    while(n && point.offset){n=n->next;--point.offset;}
    return n;
}
static AsterStatus reserve_item(Contents *p)
{
    if(p->length==p->capacity){
        size_t cap=p->capacity?p->capacity*2:8;
        if(cap<p->capacity || cap>SIZE_MAX/sizeof(*p->items))return ASTER_LIMIT;
        Transfer *items=aster_reallocate(p->owner,p->items,cap*sizeof(*items));
        if(!items)return ASTER_NOMEM;
        p->items=items;p->capacity=cap;
    }
    return ASTER_OK;
}
static AsterStatus remember(Contents *p,AsterNode *node,AsterNode *destination,bool cloned)
{
    if(!node)return ASTER_NOMEM;
    AsterStatus st=reserve_item(p);
    if(st==ASTER_OK)st=aster_node_retain(node);
    if(st==ASTER_OK)p->items[p->length++]=(Transfer){node,destination,cloned};
    else if(cloned)dom_discard(node);
    return st;
}
static AsterStatus whole(Contents *p,AsterNode *first,AsterNode *stop,AsterNode *dest)
{
    for(AsterNode *n=first;n!=stop;n=n->next){
        if(n->type==ASTER_NODE_DOCTYPE && p->mode!=DOM_RANGE_DELETE)return ASTER_INVALID;
        bool clone=p->mode==DOM_RANGE_COPY;
        AsterStatus st=remember(p,clone?dom_clone_tree(n):n,dest,clone);
        if(st!=ASTER_OK)return st;
    }
    return ASTER_OK;
}
static bool character(const AsterNode *n)
{
    return n->type==ASTER_NODE_TEXT || n->type==ASTER_NODE_CDATA ||
           n->type==ASTER_NODE_COMMENT || n->type==ASTER_NODE_PI;
}
static AsterStatus characters(Contents *p,AsterNode *n,uint32_t from,uint32_t to,AsterNode *dest,TextCut *cut)
{
    const char *s=html_string(&n->data);
    if(p->mode!=DOM_RANGE_COPY){
        AsterStatus st=aster_node_retain(n);
        if(st!=ASTER_OK)return st;
        cut->node=n;cut->offset=from;cut->count=to-from;
        if(!dom_string_slice(p->owner,&cut->remaining,s,n->data.length,0,from) ||
           !dom_string_slice(p->owner,&cut->remaining,s,n->data.length,to,UINT32_MAX))return ASTER_NOMEM;
        dom_join_surrogates(&cut->remaining);
    }
    if(p->mode==DOM_RANGE_DELETE)return ASTER_OK;
    AsterNode *copy=dom_new(n->document,n->type,n->ns,n->name.length?html_string(&n->name):NULL,NULL,0);
    if(!copy)return ASTER_NOMEM;
    if(!dom_string_slice(p->owner,&copy->data,s,n->data.length,from,to)){
        dom_discard(copy);return ASTER_NOMEM;
    }
    return remember(p,copy,dest,true);
}
/* Only the two boundary paths need partial shells. Walk them on the heap so
 * selecting a deeply nested region does not consume the C task stack. */
static AsterStatus boundary(Contents *p,DomPoint point,AsterNode *common,bool left,AsterNode *dest)
{
    size_t count=0;
    for(AsterNode *n=point.node;n!=common;n=n->parent)++count;
    if(!count)return ASTER_OK;
    if(count>SIZE_MAX/sizeof(Edge))return ASTER_LIMIT;
    Edge *path=aster_allocate(p->owner,count*sizeof(*path));
    if(!path)return ASTER_NOMEM;
    AsterNode *n=point.node;
    for(size_t i=0;i<count;++i,n=n->parent)path[i]=(Edge){.original=n};
    AsterStatus st=ASTER_OK;
    for(size_t i=count;i-- && st==ASTER_OK;){
        n=path[i].original;
        if(character(n)){
            st=characters(p,n,left?point.offset:0,left?dom_point_length(n):point.offset,dest,left?&p->start:&p->end);
            break;
        }
        if(p->mode!=DOM_RANGE_DELETE){
            path[i].copy=dom_clone(n);
            st=remember(p,path[i].copy,dest,true);
            dest=path[i].copy;
        }
        if(!left && st==ASTER_OK)st=whole(p,n->first,i?path[i-1].original:child_at(point),dest);
    }
    if(left)for(size_t i=0;i<count && st==ASTER_OK;++i){
        if(i || !character(point.node))
            st=whole(p,i?path[i-1].original->next:child_at(point),NULL,path[i].copy);
    }
    aster_free(p->owner,path);return st;
}
static void cut_data(TextCut *cut)
{
    if(cut->node)dom_commit_data(cut->node,&cut->remaining,cut->offset,cut->count,0);
}
AsterStatus dom_range_contents(DomLiveRange *r,DomRangeContents mode,AsterNode *fragment,
                               DomRangeCloneHook cloned,void *context)
{
    DomPoint a=r->start,b=r->end,collapse=a;
    if(a.node==b.node && a.offset==b.offset)return ASTER_OK;
    Contents p={.owner=r->owner,.mode=mode};
    AsterStatus st;
    if(a.node==b.node && character(a.node)){
        st=characters(&p,a.node,a.offset,b.offset,fragment,&p.start);
    }else{
        AsterNode *common=dom_common_container(a.node,b.node);
        AsterNode *left=a.node,*right=b.node;
        while(left!=common && left->parent!=common)left=left->parent;
        while(right!=common && right->parent!=common)right=right->parent;
        AsterNode *first=left==common?child_at(a):left->next;
        AsterNode *stop=right==common?child_at(b):right;
        if(left!=common)collapse=(DomPoint){common,dom_node_index(left)+1};
        st=boundary(&p,a,common,true,fragment);
        if(st==ASTER_OK)st=whole(&p,first,stop,fragment);
        if(st==ASTER_OK)st=boundary(&p,b,common,false,fragment);
        if(st==ASTER_OK && mode!=DOM_RANGE_COPY)dom_range_assign(r,collapse,collapse);
    }
    if(st==ASTER_OK){
        cut_data(&p.start);
        for(size_t i=0;i<p.length;++i){
            Transfer *t=&p.items[i];
            if(t->cloned && cloned)cloned(context,t->node);
            if(t->destination)dom_insert(t->destination,t->node,NULL);
            else dom_unlink(t->node);
        }
        cut_data(&p.end);
    }
    for(size_t i=0;i<p.length;++i){
        aster_node_release(p.items[i].node);
        /* Before commit, each private copy is still an independent tree. */
        if(st!=ASTER_OK && p.items[i].cloned)dom_discard(p.items[i].node);
    }
    aster_free(p.owner,p.items);
    aster_node_release(p.start.node);aster_node_release(p.end.node);
    html_buffer_free(p.owner,&p.start.remaining);html_buffer_free(p.owner,&p.end.remaining);
    return st;
}
