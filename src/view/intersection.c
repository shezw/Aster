/* Aster | Intersection of rendered target, containing blocks and scrollports | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "view_internal.h"
#include <math.h>

static uint32_t box_index(const AsterView *v,const AsterNode *node)
{
    uint32_t index=node->view_slot-1;
    return index<v->count && v->nodes[index].node==node && view_node_real(&v->nodes[index])?index:UINT32_MAX;
}

static AsterRect expand(AsterRect r,const DomIntersectionMargin *m,double width)
{
    double v[4];
    for(unsigned i=0;i<4;++i)v[i]=(m->percentages&(1u<<i))?m->side[i]*width/100:m->side[i];
    return (AsterRect){r.x-v[3],r.y-v[0],r.width+v[1]+v[3],r.height+v[0]+v[2]};
}
static bool clip(AsterRect *rect,AsterRect bounds,bool x,bool y)
{
    if(x){
        double left=fmax(rect->x,bounds.x),right=fmin(rect->x+rect->width,bounds.x+bounds.width);
        if(left>right)return false;
        rect->x=left;rect->width=right-left;
    }
    if(y){
        double top=fmax(rect->y,bounds.y),bottom=fmin(rect->y+rect->height,bounds.y+bounds.height);
        if(top>bottom)return false;
        rect->y=top;rect->height=bottom-top;
    }
    return true;
}
static bool scrollport(const ViewNode *n)
{
    return n->style &&
        ((!css_computed_keyword(n->style,CSS_OVERFLOW_X,"visible") && !css_computed_keyword(n->style,CSS_OVERFLOW_X,"clip")) ||
         (!css_computed_keyword(n->style,CSS_OVERFLOW_Y,"visible") && !css_computed_keyword(n->style,CSS_OVERFLOW_Y,"clip")));
}

AsterStatus view_intersection(void *opaque,AsterNode *root,AsterNode *target,const DomIntersectionMargin *root_margin,
                              const DomIntersectionMargin *scroll_margin,DomIntersectionGeometry *out)
{
    AsterView *v=opaque;
    *out=(DomIntersectionGeometry){0};
    uint32_t root_index=0;
    if(root && root->document!=v->document)return ASTER_OK;
    if(root && root->type!=ASTER_NODE_DOCUMENT){
        root_index=box_index(v,root);
        if(root_index==UINT32_MAX || !v->nodes[root_index].has_bounds)return ASTER_OK;
    }
    if(!root_index){
        AsterRect viewport={0,0,v->width,v->height};
        out->root=expand(expand(viewport,root_margin,viewport.width),scroll_margin,viewport.width);
    }else{
        const ViewNode *n=&v->nodes[root_index];
        bool clipped=view_clips(v,root_index,0) || view_clips(v,root_index,1);
        AsterRect r=clipped?view_padding_rect(n):n->bounds;
        double width=r.width;r=expand(r,root_margin,width);
        if(clipped && scrollport(n))r=expand(r,scroll_margin,width);
        out->root=view_client_rect(v,root_index,r);
    }

    if(target->document!=v->document || target==root){out->root=(AsterRect){0};return ASTER_OK;}
    uint32_t i=box_index(v,target);
    if(i!=UINT32_MAX && v->nodes[i].has_bounds)out->target=view_client_bounds(v,i);
#if SVG_ENABLE
    else if(view_svg_node_rect(v,target,&out->target)){
        for(AsterNode *n=target;n && i==UINT32_MAX;n=dom_flat_parent(n))i=box_index(v,n);
        if(i==UINT32_MAX)return ASTER_OK;
    }
#endif
    else {out->root=(AsterRect){0};return ASTER_OK;}
    AsterRect intersection=out->target;
    uint32_t p=view_effect_parent(v,i);
    while(p!=UINT32_MAX && p!=root_index && p){
        bool x=view_clips(v,p,0),y=view_clips(v,p,1);
        if(x || y){
            AsterRect r=view_padding_rect(&v->nodes[p]);
            if(scrollport(&v->nodes[p]))r=expand(r,scroll_margin,r.width);
            if(!clip(&intersection,view_client_rect(v,p,r),x,y))return ASTER_OK;
        }
        p=view_effect_parent(v,p);
    }
    if(root_index && p!=root_index){*out=(DomIntersectionGeometry){0};return ASTER_OK;}
    if(!clip(&intersection,out->root,true,true))return ASTER_OK;
    out->intersecting=true;out->intersection=intersection;
    return ASTER_OK;
}
