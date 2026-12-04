/* Aster | Live DOM ranges and mutation fixups | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "live_range.h"
#include "edit.h"

static bool character(const AsterNode *n)
{
    return n->type==ASTER_NODE_TEXT || n->type==ASTER_NODE_CDATA ||
           n->type==ASTER_NODE_COMMENT || n->type==ASTER_NODE_PI;
}
uint32_t dom_point_length(const AsterNode *node)
{
    if(character(node))return dom_string_units(html_string(&node->data),node->data.length);
    uint32_t length=0;
    for(const AsterNode *n=node->first;n;n=n->next)++length;
    return length;
}
uint32_t dom_node_index(const AsterNode *node)
{
    uint32_t index=0;
    for(const AsterNode *n=node->prev;n;n=n->prev)++index;
    return index;
}
AsterNode *dom_point_root(AsterNode *n)
{while(n->parent)n=n->parent;return n;}
AsterNode *dom_common_container(AsterNode *a,AsterNode *b)
{
    AsterNode *x=a,*y=b;
    while(x!=y){x=x?x->parent:b;y=y?y->parent:a;}
    return x;
}
int dom_point_order(DomPoint a,DomPoint b)
{
    if(a.node==b.node)return (a.offset>b.offset)-(a.offset<b.offset);
    AsterNode *common=dom_common_container(a.node,b.node),*x=a.node,*y=b.node;
    if(x!=common)while(x->parent!=common)x=x->parent;
    if(y!=common)while(y->parent!=common)y=y->parent;
    if(x==common)return a.offset<=dom_node_index(y)?-1:1;
    if(y==common)return dom_node_index(x)<b.offset?-1:1;
    for(AsterNode *n=x->next;n;n=n->next)if(n==y)return -1;
    return 1;
}
static void assign(DomPoint *dest,DomPoint value)
{
    if(value.node!=dest->node){
        (void)aster_node_retain(value.node);
        aster_node_release(dest->node);
    }
    *dest=value;
}
DomLiveRange *dom_range_new(AsterDocument *d)
{
    DomLiveRange *r=aster_allocate(d->owner,sizeof(*r));
    if(!r)return NULL;
    *r=(DomLiveRange){.owner=d->owner,.references=1,.next=d->owner->live_ranges};
    if(r->next)r->next->prev=r;
    d->owner->live_ranges=r;
    dom_range_assign(r,(DomPoint){d->root,0},(DomPoint){d->root,0});
    return r;
}
void dom_range_free(DomLiveRange *r)
{
    if(--r->references)return;
    if(r->prev)r->prev->next=r->next;else r->owner->live_ranges=r->next;
    if(r->next)r->next->prev=r->prev;
    aster_node_release(r->start.node);aster_node_release(r->end.node);
    aster_free(r->owner,r);
}
void dom_range_assign(DomLiveRange *r,DomPoint start,DomPoint end)
{
    bool changed=r->start.node!=start.node || r->start.offset!=start.offset ||
                 r->end.node!=end.node || r->end.offset!=end.offset;
    assign(&r->start,start);assign(&r->end,end);
    if(changed && r->selection_document)dom_selection_changed(r->selection_document);
}
void dom_range_set(DomLiveRange *r,bool end,DomPoint p)
{
    DomPoint other=end?r->start:r->end;
    if(dom_point_root(p.node)!=dom_point_root(other.node) ||
       (end?dom_point_order(p,other)<0:dom_point_order(p,other)>0))other=p;
    dom_range_assign(r,end?other:p,end?p:other);
}
static AsterNode *at_offset(DomPoint p)
{
    AsterNode *child=p.node->first;
    while(child && p.offset){--p.offset;child=child->next;}
    return child;
}
static AsterNode *after_subtree(AsterNode *n)
{
    while(n && !n->next)n=n->parent;
    return n?n->next:NULL;
}
static bool text_node(AsterNode *n)
{return n->type==ASTER_NODE_TEXT || n->type==ASTER_NODE_CDATA;}
AsterStatus dom_range_text(const DomLiveRange *r,HtmlBuffer *out)
{
    DomPoint a=r->start,b=r->end;
    if(a.node==b.node && a.offset==b.offset)return ASTER_OK;
    AsterNode *from=character(a.node)?a.node:at_offset(a);
    if(!from)from=after_subtree(a.node);
    AsterNode *stop=character(b.node)?after_subtree(b.node):at_offset(b);
    if(!stop && !character(b.node))stop=after_subtree(b.node);
    for(AsterNode *n=from;n && n!=stop;n=n->first?n->first:after_subtree(n)){
        if(!text_node(n))continue;
        uint32_t start=n==a.node?a.offset:0,end=n==b.node?b.offset:dom_point_length(n);
        if(!dom_string_slice(r->owner,out,html_string(&n->data),n->data.length,start,end))return ASTER_NOMEM;
    }
    return ASTER_OK;
}
static bool equal_point(DomPoint a,DomPoint b)
{return a.node==b.node && a.offset==b.offset;}
static void notify_mutation(DomLiveRange *r,DomPoint old_start,DomPoint old_end)
{
    if(r->selection_document && (!equal_point(old_start,r->start) || !equal_point(old_end,r->end)))
        dom_selection_changed(r->selection_document);
}
void dom_ranges_insert(AsterNode *parent,AsterNode *before)
{
    if(!before)return;
    uint32_t index=dom_node_index(before);
    for(DomLiveRange *r=parent->document->owner->live_ranges;r;r=r->next){
        DomPoint start=r->start,end=r->end;
        if(r->start.node==parent && r->start.offset>index)++r->start.offset;
        if(r->end.node==parent && r->end.offset>index)++r->end.offset;
        notify_mutation(r,start,end);
    }
}
static void remove_point(DomPoint *p,AsterNode *child,uint32_t index)
{
    if(p->node==child->parent){if(p->offset>index)--p->offset;return;}
    for(AsterNode *n=p->node;n;n=n->parent)if(n==child){
        assign(p,(DomPoint){child->parent,index});break;
    }
}
void dom_ranges_remove(AsterNode *child)
{
    uint32_t index=dom_node_index(child);
    for(DomLiveRange *r=child->document->owner->live_ranges;r;r=r->next){
        DomPoint start=r->start,end=r->end;
        remove_point(&r->start,child,index);remove_point(&r->end,child,index);
        notify_mutation(r,start,end);
    }
}
static void replace_point(DomPoint *p,AsterNode *n,uint32_t offset,uint32_t removed,uint32_t added)
{
    if(p->node==n && p->offset>offset)
        p->offset=p->offset-offset<=removed?offset:p->offset-removed+added;
}
void dom_ranges_text(AsterNode *n,uint32_t offset,uint32_t removed,uint32_t added)
{
    for(DomLiveRange *r=n->document->owner->live_ranges;r;r=r->next){
        DomPoint start=r->start,end=r->end;
        replace_point(&r->start,n,offset,removed,added);
        replace_point(&r->end,n,offset,removed,added);
        notify_mutation(r,start,end);
    }
}
static void merge_point(DomPoint *p,AsterNode *previous,AsterNode *removed,uint32_t index,uint32_t offset)
{
    if(p->node==removed)assign(p,(DomPoint){previous,offset+p->offset});
    else if(p->node==removed->parent && p->offset==index)assign(p,(DomPoint){previous,offset});
}
void dom_ranges_merge(AsterNode *previous,AsterNode *removed,uint32_t offset)
{
    uint32_t index=dom_node_index(removed);
    for(DomLiveRange *r=removed->document->owner->live_ranges;r;r=r->next){
        DomPoint start=r->start,end=r->end;
        merge_point(&r->start,previous,removed,index,offset);
        merge_point(&r->end,previous,removed,index,offset);
        notify_mutation(r,start,end);
    }
}
static void split_point(DomPoint *p,AsterNode *old,AsterNode *tail,uint32_t index,uint32_t offset)
{
    if(p->node==old && p->offset>offset)assign(p,(DomPoint){tail,p->offset-offset});
    else if(p->node==old->parent && p->offset==index)++p->offset;
}
void dom_ranges_split(AsterNode *old,AsterNode *tail,uint32_t offset)
{
    uint32_t index=dom_node_index(tail);
    for(DomLiveRange *r=old->document->owner->live_ranges;r;r=r->next){
        DomPoint start=r->start,end=r->end;
        split_point(&r->start,old,tail,index,offset);
        split_point(&r->end,old,tail,index,offset);
        notify_mutation(r,start,end);
    }
}

void dom_selection_changed(AsterDocument *d)
{
    if(d->selection_paint)d->selection_paint(d->view);
    if(d->selection_changed)d->selection_changed(d);
}
void dom_selection_use(AsterDocument *d,DomLiveRange *r,bool backward)
{
    if(d->selection==r && d->selection_backward==backward)return;
    if(r)++r->references;
    DomLiveRange *old=d->selection;
    if(old){old->selection_document=NULL;dom_range_free(old);}
    d->selection=r;d->selection_backward=backward;
    if(r)r->selection_document=d;
    dom_selection_changed(d);
}
AsterStatus dom_selection_points(AsterDocument *d,DomPoint anchor,DomPoint focus)
{
    DomLiveRange *r=dom_range_new(d);
    if(!r)return ASTER_NOMEM;
    bool backward=dom_point_order(anchor,focus)>0;
    dom_range_assign(r,backward?focus:anchor,backward?anchor:focus);
    dom_selection_use(d,r,backward);
    dom_range_free(r);return ASTER_OK;
}
