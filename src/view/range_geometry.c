/* Aster | Range rectangles in document order | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "document_selection.h"

typedef struct {
    AsterView *view;
    uint32_t index;
    double x,y;
    AsterStatus (*visit)(void *,const double[4]);
    void *context;
    AsterStatus status;
} TextRects;

static AsterStatus send_rect(TextRects *sink,AsterRect r)
{
    const double values[]={r.x,r.y,r.width,r.height};
    return sink->visit(sink->context,values);
}

static bool text_rect(void *opaque,const AsterTextSelectionRect *r)
{
    TextRects *sink=opaque;
    AsterRect rect={sink->x+r->x,sink->y+r->y,r->width,r->height};
    sink->status=send_rect(sink,view_client_rect(sink->view,sink->index,rect));
    return sink->status==ASTER_OK;
}

static AsterStatus text_fragments(TextRects *sink,AsterNode *node,DomPoint start,DomPoint end)
{
    if(!node->view_slot)return ASTER_OK;
    AsterView *v=sink->view;
    uint32_t index=node->view_slot-1;
    if(index>=v->count)return ASTER_OK;
    ViewNode *box=&v->nodes[index];
    if(box->node!=node || box->kind!=VIEW_TEXT || !box->text_paragraph)return ASTER_OK;
    uint32_t from=node==start.node?start.offset:0,to=node==end.node?end.offset:dom_point_length(node);
    if(from==to){
        AsterRect rect;
        AsterStatus st=view_caret_geometry(v,(DomPoint){node,from},&rect);
        return st==ASTER_OK && (rect.height || rect.width)?send_rect(sink,rect):st;
    }
    ViewParagraph *p=box->text_paragraph;
    AsterStatus st=view_prepare_caret_map(v,p);
    if(st!=ASTER_OK)return st;
    uint32_t first,last;
    if(!view_text_byte_range(p,index,from,to,&first,&last))return ASTER_OK;
    view_inline_shift(v,index,p->parent,&sink->x,&sink->y);
    sink->x+=p->x;sink->y+=p->y;sink->index=index;
    st=aster_text_selection(p->selection->layout,first,last,text_rect,sink);
    return st==ASTER_OK?sink->status:st;
}

static AsterNode *after_subtree(AsterNode *node)
{
    while(node && !node->next)node=node->parent;
    return node?node->next:NULL;
}

static bool text_node(const AsterNode *node)
{ return node->type==ASTER_NODE_TEXT || node->type==ASTER_NODE_CDATA; }

static AsterNode *boundary(DomPoint point,bool end)
{
    if(text_node(point.node))return end?after_subtree(point.node):point.node;
    AsterNode *child=point.node->first;
    for(uint32_t i=0;child && i<point.offset;++i)child=child->next;
    return child?child:after_subtree(point.node);
}

AsterStatus view_range_rects(void *opaque,DomPoint start,DomPoint end,
                             AsterStatus (*visit)(void *,const double[4]),void *context)
{
    AsterView *v=opaque;
    AsterStatus st=aster_view_update(v);
    if(st!=ASTER_OK)return st;
    TextRects sink={.view=v,.visit=visit,.context=context,.status=ASTER_OK};
    if(start.node==end.node && text_node(start.node))return text_fragments(&sink,start.node,start,end);
    AsterNode *stop=boundary(end,true),*covered_end=NULL;
    bool covered=false;
    for(AsterNode *n=boundary(start,false);n && n!=stop;n=n->first?n->first:after_subtree(n)){
        if(covered && n==covered_end)covered=false;
        if(text_node(n))st=text_fragments(&sink,n,start,end);
        else if(n->type==ASTER_NODE_ELEMENT && !covered){
            AsterNode *a=end.node;
            while(a && a!=n)a=a->parent;
            if(!a && n->view_slot){
                covered=true;covered_end=after_subtree(n);
                st=v->document->view_rects(v,n,visit,context);
            }
        }
        if(st!=ASTER_OK && st!=ASTER_NOT_FOUND)return st;
    }
    return ASTER_OK;
}
