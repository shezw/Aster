/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "view_internal.h"
#include <math.h>
static uint32_t offset_parent(AsterView *v,uint32_t index)
{
    const ViewNode *node=&v->nodes[index];
    if (dom_is(node->node,"body") || node->node->parent==v->document->root || view_viewport_fixed(v,index)) return UINT32_MAX;
    for (uint32_t p=node->parent;p!=UINT32_MAX && p;p=v->nodes[p].parent) {
        const ViewNode *ancestor=&v->nodes[p]; if (ancestor->owned_style) continue;
        if (view_contains_contents(ancestor) || view_has_transform(ancestor) || (!view_fixed(node) && (dom_is(ancestor->node,"body") || !css_computed_keyword(ancestor->style,CSS_POSITION,"static")))) return p;
    }
    return UINT32_MAX;
}
static AsterRect offset_bounds(AsterView *v,const ViewNode *node)
{
    AsterRect bounds={0}; bool found=false;
    for (uint32_t f=node->fragment_first;f!=UINT32_MAX;f=v->fragments[f].next) {
        const ViewFragment *fragment=&v->fragments[f]; AsterRect r=fragment->rect;
        if (node->kind==VIEW_INLINE && !fragment->line && (!r.width || !r.height)) continue;
        if (!found) { bounds=r; found=true; }
        else {
            double right=fmax(bounds.x+bounds.width,r.x+r.width),bottom=fmax(bounds.y+bounds.height,r.y+r.height);
            bounds.x=fmin(bounds.x,r.x); bounds.y=fmin(bounds.y,r.y); bounds.width=right-bounds.x; bounds.height=bottom-bounds.y;
        }
    }
    return bounds;
}
AsterStatus aster_view_node_metrics(AsterView *v,AsterNode *element,AsterBoxMetrics *out)
{
    if (!v || !element || !out || element->document!=v->document || element->type!=ASTER_NODE_ELEMENT) return ASTER_INVALID;
    *out=(AsterBoxMetrics){0}; AsterStatus status=view_update_for_box(v,element); if (status!=ASTER_OK) return status;
    uint32_t index=1;
    while (index<v->count && (!view_node_real(&v->nodes[index]) || v->nodes[index].node!=element)) ++index;
    if (index==v->count || v->nodes[index].fragment_first==UINT32_MAX) return ASTER_OK;
    const ViewNode *node=&v->nodes[index]; const AsterRect first=v->fragments[node->fragment_first].rect;
    out->offset=offset_bounds(v,node); out->offset.x=first.x; out->offset.y=first.y;
    uint32_t parent=offset_parent(v,index);
    if (parent!=UINT32_MAX) {
        const ViewNode *p=&v->nodes[parent]; out->offset_parent=p->node;
        /* Body-origin compatibility is also required by layout WPT fixtures.
         * CSSWG issue 10549 resolves static body against the root border edge. */
        bool body=dom_is(p->node,"body");
        if (body && !view_has_transform(p) && css_computed_keyword(p->style,CSS_POSITION,"static")) {
            for (uint32_t i=p->parent;i && i!=UINT32_MAX;i=v->nodes[i].parent)
                if (view_node_real(&v->nodes[i]) && v->nodes[i].node->parent==v->document->root) { p=&v->nodes[i]; break; }
        }
        if (p->fragment_first!=UINT32_MAX) {
            const AsterRect rect=v->fragments[p->fragment_first].rect;
            out->offset.x-=rect.x+(body ? 0 : p->box.border[VIEW_LEFT]); out->offset.y-=rect.y+(body ? 0 : p->box.border[VIEW_TOP]);
        }
    }
    if(v->sticky_count)for(uint32_t i=index;i!=parent && i!=UINT32_MAX;i=view_effect_parent(v,i))
        if(v->nodes[i].sticky_slot)view_sticky_offset(v,i,&out->offset.x,&out->offset.y);
    if (dom_is(element,"body")) out->offset.x=out->offset.y=0;
    if (node->kind!=VIEW_INLINE) {
        out->client=(AsterRect){node->box.border[VIEW_LEFT]+(double)node->box.scrollbar[VIEW_LEFT],
            node->box.border[VIEW_TOP]+(double)node->box.scrollbar[VIEW_TOP],
            node->box.content_width+node->box.padding[VIEW_LEFT]+node->box.padding[VIEW_RIGHT],
            node->box.content_height+node->box.padding[VIEW_TOP]+node->box.padding[VIEW_BOTTOM]};
        bool quirks=v->document->mode==ASTER_QUIRKS;
        if ((!quirks && element->parent==v->document->root) || (quirks && dom_is(element,"body"))) {
            out->client.width=v->width; out->client.height=v->height;
        }
    }
    return ASTER_OK;
}
