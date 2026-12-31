/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "view_internal.h"
#include "scrollbar.h"
#include <math.h>
static bool rect_contains(AsterRect r,double x,double y)
{ return r.width>0 && r.height>0 && x>=r.x && y>=r.y && x<r.x+r.width && y<r.y+r.height; }
static bool rounded_contains(AsterRect r,const double radii[4][2],double x,double y)
{
    if(!rect_contains(r,x,y))return false;
    for(unsigned i=0;i<4;++i){
        double rx=radii[i][0],ry=radii[i][1];if(rx<=0||ry<=0)continue;
        bool right=i==1||i==2,bottom=i>=2;double cx=right?r.x+r.width-rx:r.x+rx,cy=bottom?r.y+r.height-ry:r.y+ry;
        if((right?x>cx:x<cx)&&(bottom?y>cy:y<cy)){
            double dx=(x-cx)/rx,dy=(y-cy)/ry;if(dx*dx+dy*dy>1)return false;
        }
    }
    return true;
}
static bool clips(AsterView *v,uint32_t index,double x,double y)
{
    for(uint32_t p=index;p && p!=UINT32_MAX;p=v->nodes[p].parent){
        if(!view_has_clip_path(&v->nodes[p]))continue;
        double px=x,py=y;
        if(!view_local_point(v,p,&px,&py) || !view_clip_path_contains(v,p,px,py))return false;
    }
    if(index && view_has_clip_rect(&v->nodes[index])){
        double lx=x,ly=y;
        if(!view_local_point(v,index,&lx,&ly) || !view_clip_rect_contains(v,index,lx,ly))return false;
    }
    for(uint32_t p=view_effect_parent(v,index);p && p!=UINT32_MAX;p=view_effect_parent(v,p)){
        bool cx=view_clips(v,p,0),cy=view_clips(v,p,1),cr=view_has_clip_rect(&v->nodes[p]);
        if(!cx&&!cy&&!cr)continue;
        double px=x,py=y;if(!view_local_point(v,p,&px,&py))return false;
        if(cr && !view_clip_rect_contains(v,p,px,py))return false;
        if(!cx&&!cy)continue;
        const ViewNode *n=&v->nodes[p];AsterRect r=view_padding_rect(n);
        if((cx&&(px<r.x||px>=r.x+r.width))||(cy&&(py<r.y||py>=r.y+r.height)))return false;
        if(cx&&cy){
            double radii[4][2];view_corner_radii(n,radii);
            const unsigned horizontal[]={VIEW_LEFT,VIEW_RIGHT,VIEW_RIGHT,VIEW_LEFT},vertical[]={VIEW_TOP,VIEW_TOP,VIEW_BOTTOM,VIEW_BOTTOM};
            for(unsigned i=0;i<4;++i){
                radii[i][0]=fmax(0,radii[i][0]-n->box.border[horizontal[i]]-(double)n->box.scrollbar[horizontal[i]]);
                radii[i][1]=fmax(0,radii[i][1]-n->box.border[vertical[i]]-(double)n->box.scrollbar[vertical[i]]);
            }
            if(!rounded_contains(r,(const double (*)[2])radii,px,py))return false;
        }
    }
    return true;
}
static bool hits_fragment(const AsterView *v,uint32_t index,double x,double y)
{
    const ViewNode *n=&v->nodes[index];
    if(!view_local_point(v,index,&x,&y))return false;
    for(uint32_t f=n->fragment_first;f!=UINT32_MAX;f=v->fragments[f].next){
        const ViewFragment *part=&v->fragments[f];if(n->kind==VIEW_INLINE&&!part->line)continue;
        AsterRect r=part->rect;if(!rect_contains(r,x,y))continue;
        ViewNode piece=*n;memset(piece.box.scrollbar,0,sizeof(piece.box.scrollbar));
        piece.box.content_width=fmax(0,r.width-n->box.border[VIEW_LEFT]-n->box.border[VIEW_RIGHT]-n->box.padding[VIEW_LEFT]-n->box.padding[VIEW_RIGHT]);
        piece.box.content_height=fmax(0,r.height-n->box.border[VIEW_TOP]-n->box.border[VIEW_BOTTOM]-n->box.padding[VIEW_TOP]-n->box.padding[VIEW_BOTTOM]);
        double radii[4][2];
        if(dom_fullscreen(n->node))memset(radii,0,sizeof(radii));
        else view_corner_radii(&piece,radii);
        if(n->kind==VIEW_INLINE){if(!(part->edges&VIEW_EDGE_LEFT))radii[0][0]=radii[0][1]=radii[3][0]=radii[3][1]=0;
            if(!(part->edges&VIEW_EDGE_RIGHT))radii[1][0]=radii[1][1]=radii[2][0]=radii[2][1]=0;}
        if(rounded_contains(r,(const double (*)[2])radii,x,y))return true;
    }
    return false;
}
#if ASTER_CSS3D_ENABLE
extern bool view_node_backface_hidden(const AsterView *,uint32_t);
#endif
static bool contains(AsterView *v,uint32_t index,uint32_t target,double client_x,double client_y)
{
    const ViewNode *item=&v->nodes[index],*element=&v->nodes[target];
    if(element->owned_style || element->node->type!=ASTER_NODE_ELEMENT)return false;
#if ASTER_CSS3D_ENABLE
    if(view_node_backface_hidden(v,index))return false;
#endif
    /* Reject misses in fragment coordinates before walking clip and DOM ancestors.
     * Each clip maps the original client point into its own coordinate space. */
    if(!hits_fragment(v,index,client_x,client_y))return false;
    if(!css_computed_keyword(item->style,CSS_VISIBILITY,"visible") ||
       css_computed_keyword(item->style,CSS_POINTER_EVENTS,"none") || !clips(v,index,client_x,client_y))return false;
    for(const AsterNode *p=element->node;p;p=p->parent?p->parent:dom_shadow_host(p)){
        bool inert=false;
        if(p->ns==ASTER_NS_HTML)aster_node_attribute(p,"inert",&inert);
        if(inert)return false;
        if(dom_modal(p) || dom_fullscreen(p))break;
    }
    return true;
}
typedef struct { double x,y;AsterHitVisitor visit;void *context;AsterNode *last;bool more;AsterStatus status; } Hit;
#if SVG_ENABLE
static bool svg_visit(void *opaque,AsterNode *node)
{Hit *h=opaque;h->last=node;h->more=h->visit(h->context,node);return h->more;}
#endif
#if ASTER_CSS3D_ENABLE
typedef struct {
    uint32_t node,item_begin,item_end,order;
    bool is_slice;
    double z_depth,h[9];
    AsterRect box;
} ViewPlane3D;
extern bool view_is_3d_context_root(const AsterView *,uint32_t);
extern AsterStatus view_collect_3d_planes(const AsterView *,uint32_t,bool,ViewPlane3D **,size_t *);
#endif
static void hit_group(AsterView *,uint32_t,Hit *);
static void hit_group_range(AsterView *v,uint32_t begin,uint32_t end,Hit *h)
{
    for(uint32_t at=end;at>begin && h->more && h->status==ASTER_OK && !v->owner->closed;){
        const ViewPaintItem *item=&v->paint_items[--at];
        if(item->kind==VIEW_PAINT_GROUP){hit_group(v,item->node,h);continue;}
        if(item->kind==VIEW_PAINT_OUTLINE || item->kind==VIEW_PAINT_ELLIPSIS)continue;
        const ViewNode *box=&v->nodes[item->node];
        if(box->pseudo==CSS_PSEUDO_BACKDROP){
            if(item->kind==VIEW_PAINT_BOX && h->last!=box->node &&
               css_computed_keyword(box->style,CSS_VISIBILITY,"visible") &&
               !css_computed_keyword(box->style,CSS_POINTER_EVENTS,"none") &&
               hits_fragment(v,item->node,h->x,h->y)){
                h->last=box->node;h->more=h->visit(h->context,h->last);
            }
            continue;
        }
        if(v->document->top_modal && !dom_dialog_allows(v->document,box->node))continue;
        if(!v->document->top_modal && v->document->fullscreen && !dom_fullscreen_allows(v->document,box->node))continue;
        if(item->kind==VIEW_PAINT_SCROLLBAR){
            uint32_t target=item->node;
            unsigned axis;double along;
            if(!view_scrollbar_hit(v,target,h->x,h->y,&axis,&along))continue;
            if(!target)target=v->nodes[0].first;
            if(target!=UINT32_MAX && !v->nodes[target].hit_seen &&
               (!item->node || contains(v,target,target,h->x,h->y))){
                v->nodes[target].hit_seen=true;h->last=v->nodes[target].node;h->more=h->visit(h->context,h->last);
            }
            continue;
        }
#if SVG_ENABLE
        if(item->kind==VIEW_PAINT_SVG){
            if(clips(v,item->node,h->x,h->y))h->status=view_svg_hit(v,item->node,h->x,h->y,svg_visit,h);
            continue;
        }
#endif
        uint32_t target=item->node;
        while(target && (v->nodes[target].kind==VIEW_TEXT || !view_node_real(&v->nodes[target])))target=v->nodes[target].parent;
        if(target && !v->nodes[target].hit_seen && contains(v,item->node,target,h->x,h->y)){
#if SVG_ENABLE
            if(view_svg(&v->nodes[target])){bool accepted=false;h->status=view_svg_box_hit(v,target,h->x,h->y,&accepted);
                if(h->status!=ASTER_OK || !accepted)continue;}
#endif
            v->nodes[target].hit_seen=true;h->last=v->nodes[target].node;h->more=h->visit(h->context,h->last);}
    }
}
static void hit_group(AsterView *v,uint32_t index,Hit *h)
{
    const ViewNode *n=&v->nodes[index];
    if(index && (!dom_dialog_allows(v->document,n->node) || (!v->document->top_modal && !dom_fullscreen_allows(v->document,n->node))))return;
#if ASTER_CSS3D_ENABLE
    if(index && view_is_3d_context_root(v,index)){
        ViewPlane3D *planes=NULL;size_t count=0;
        AsterStatus st=view_collect_3d_planes(v,index,false,&planes,&count);
        if(st!=ASTER_OK){h->status=st;return;}
        for(size_t k=count;k>0 && h->more && h->status==ASTER_OK && !v->owner->closed;--k){
            const ViewPlane3D *pl=&planes[k-1];
            if(pl->is_slice)hit_group_range(v,pl->item_begin,pl->item_end,h);
            else hit_group(v,pl->node,h);
        }
        aster_free(v->owner,planes);
        return;
    }
#endif
    hit_group_range(v,n->paint_begin,n->paint_end,h);
}
AsterStatus aster_view_hit_nodes(AsterView *v,double x,double y,AsterHitVisitor visit,void *context)
{
    if(!v||!visit||!isfinite(x)||!isfinite(y))return ASTER_INVALID;
    AsterStatus status=aster_view_update(v);if(status!=ASTER_OK)return status;
    if(x<0||y<0||x>=v->width||y>=v->height)return ASTER_OK;
    Aster *a=v->owner;++a->callback_depth;v->busy=true;
#if SVG_ENABLE
    view_svg_hit_reset(v);
#endif
    for(size_t i=0;i<v->count;++i)v->nodes[i].hit_seen=false;
    Hit h={x,y,visit,context,NULL,true,status};if(status==ASTER_OK)hit_group(v,0,&h);status=h.status;
    AsterNode *root=v->document->root->first;while(root&&root->type!=ASTER_NODE_ELEMENT)root=root->next;
    if(status==ASTER_OK && h.more&&!a->closed&&root&&root!=h.last)visit(context,root);
    v->busy=false;--a->callback_depth;if(a->closed){aster_close(a);return ASTER_CLOSED;}return status;
}
static bool first(void *opaque,AsterNode *node){*(AsterNode **)opaque=node;return false;}
AsterStatus aster_view_hit_test(AsterView *v,double x,double y,AsterNode **out)
{ if(!out)return ASTER_INVALID;*out=NULL;return aster_view_hit_nodes(v,x,y,first,out); }
