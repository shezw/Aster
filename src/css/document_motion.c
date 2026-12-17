/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "document_style_internal.h"
#include "sparse_style.h"
#include "style_reuse.h"
#include "web_effect.h"
#include <math.h>
struct CssMotionEvent {
    struct CssMotionEvent *next;
    AsterNode *node;
    CssPseudo pseudo;
    uint64_t time;
    double elapsed;
    CssAnimationEventTime scheduled;
    uint64_t generation;
    size_t index;
    bool cancelled;
    CssProperty property;
    unsigned kind;
    const char *animation_type;
    size_t name_length;
    char name[];
};
/* CSS transition composite order for the supported property names. */
static const unsigned order[CSS_MOTION_VALUE_COUNT]={3,6,7,5,4,2,CSS_MOTION_FILTER_SLOT,CSS_MOTION_HEIGHT_SLOT,0,1,CSS_MOTION_TRANSLATE_SLOT,CSS_MOTION_WIDTH_SLOT};
static void event_free(CssDocumentStyle *d,CssMotionEvent *e)
{ aster_node_release(e->node);aster_free(d->owner,e); }
void css_document_style_cancel_events(CssDocumentStyle *d)
{
    if(!d)return;
    while(d->motion_events){CssMotionEvent *e=d->motion_events;d->motion_events=e->next;event_free(d,e);}
    while(d->motion_batch){CssMotionEvent *e=d->motion_batch;d->motion_batch=e->next;event_free(d,e);}
    d->motion_tail=NULL;
}
static AsterStatus queue(CssDocumentStyle *d,NodeStyle *node,CssProperty property,const CssTransitionChanges *changes)
{
    if(!d->document->script_ui_event)return ASTER_OK;
    for(size_t i=0;i<changes->count;++i){CssMotionEvent *e=aster_allocate(d->owner,sizeof(*e));if(!e)return ASTER_NOMEM;
        AsterStatus status=aster_node_retain(node->node);if(status!=ASTER_OK){aster_free(d->owner,e);return status;}
        *e=(CssMotionEvent){.node=node->node,.pseudo=node->pseudo,.time=d->frame_ns,.elapsed=changes->ordered[i].elapsed,
            .property=property,.kind=changes->ordered[i].kind,.scheduled=changes->ordered[i].scheduled,.generation=changes->ordered[i].generation};
        if(d->motion_tail)d->motion_tail->next=e;else d->motion_events=e;d->motion_tail=e;
    }
    return ASTER_OK;
}
AsterStatus css_document_animation_event(CssDocumentStyle *d,NodeStyle *node,AsterStringView name,const char *type,double elapsed,CssAnimationEventTime scheduled,size_t index,uint64_t identity)
{
    if(!d->document->script_ui_event)return ASTER_OK;
    if(name.length>SIZE_MAX-sizeof(CssMotionEvent))return ASTER_LIMIT;
    CssMotionEvent *e=aster_allocate(d->owner,sizeof(*e)+name.length);if(!e)return ASTER_NOMEM;
    AsterStatus status=aster_node_retain(node->node);if(status!=ASTER_OK){aster_free(d->owner,e);return status;}
    *e=(CssMotionEvent){.node=node->node,.pseudo=node->pseudo,.time=d->frame_ns,.elapsed=elapsed,.animation_type=type,.name_length=name.length,.scheduled=scheduled,.index=index,.generation=identity,.cancelled=!strcmp(type,"animationcancel")};
    memcpy(e->name,name.data,name.length);
    if(d->motion_tail)d->motion_tail->next=e;else d->motion_events=e;d->motion_tail=e;return ASTER_OK;
}
void css_document_animation_order(CssDocumentStyle *d,uint64_t identity,size_t index,bool cancelled)
{
    for(CssMotionEvent *e=d->motion_events;e;e=e->next)if(e->animation_type && e->generation==identity){
        e->index=index;e->cancelled=cancelled;
    }
}
void css_document_motion_track(CssDocumentStyle *d,NodeStyle *node)
{
    if(!d || !node || node->in_motion_list)return;
    node->motion_prev=d->motion_nodes_tail;
    node->motion_next=NULL;
    if(d->motion_nodes_tail)d->motion_nodes_tail->motion_next=node;
    else d->motion_nodes_head=node;
    d->motion_nodes_tail=node;
    node->in_motion_list=true;
    ++d->motion_count;
}
void css_document_motion_untrack(CssDocumentStyle *d,NodeStyle *node)
{
    if(!d || !node || !node->in_motion_list)return;
    if(node->motion_prev)node->motion_prev->motion_next=node->motion_next;
    else d->motion_nodes_head=node->motion_next;
    if(node->motion_next)node->motion_next->motion_prev=node->motion_prev;
    else d->motion_nodes_tail=node->motion_prev;
    node->motion_prev=node->motion_next=NULL;
    node->in_motion_list=false;
    --d->motion_count;
}
static void node_clear(CssDocumentStyle *d,NodeStyle *node)
{
    if(node->motion){css_document_animations_destroy(d,node->motion->animations);for(unsigned i=0;i<CSS_MOTION_VALUE_COUNT;++i)css_transition_destroy(node->motion->values[i]);aster_free(d->owner,node->motion);node->motion=NULL;}
    if(node->computed)node->computed->animation_active=0;
    node->motion_sync_needed=false;
    css_document_motion_untrack(d,node);
}
void css_document_motion_reset(CssDocumentStyle *d)
{
    ++d->reuse_epoch;
    css_document_style_cancel_events(d);
    for(AsterNode *n=d->document->nodes;n;n=n->all_next)if(n->style_data){NodeStyle *origin=n->style_data;
        for(NodeStyle *node=origin;node;node=node==origin?origin->pseudos:node->pseudo_next){node_clear(d,node);node->rendered=false;}}
    d->motion_active=false;d->frame_valid=false;d->motion_prev_inherited=false;
}
AsterStatus css_document_motion_take_error(CssDocumentStyle *d)
{AsterStatus status=d->motion_error;d->motion_error=ASTER_OK;return status;}
void css_document_motion_detach(void *opaque,AsterNode *root)
{
    CssDocumentStyle *d=opaque;
    if(d->document->destroying || d->owner->closed || root->type==ASTER_NODE_TEXT)return;
    AsterNode *top=root;while(top->parent)top=top->parent;
    if(top!=d->document->root)return;
    /* DOM removal ends motion immediately, even if reinserted before the next
     * style update. Queue only events here; never invoke JS during removal. */
    uint64_t previous=d->frame_ns;d->frame_ns=aster_render_now_ns(d->owner);
    AsterStatus status=d->motion_error;
    for(AsterNode *n=root;n;){
        NodeStyle *data=n->style_data;
        if(data)for(NodeStyle *item=data;item;item=item==data?data->pseudos:item->pseudo_next){item->rendered=false;css_reuse_forget(d,item);
            if(item->motion && status==ASTER_OK)status=css_document_motion_reconcile(d,item,NULL,false,&d->environment);}
        if(n->first)n=n->first;
        else{while(n!=root && !n->next)n=n->parent;n=n==root?NULL:n->next;}
    }
    if(status!=ASTER_OK)d->dirty=true;
    if(status!=ASTER_OK){
        /* Tree mutation proceeds. Report failure of its derived asynchronous
         * work at the next style access/render pump. */
        css_document_motion_reset(d);d->motion_error=status;
    }
    d->frame_ns=previous;
}
void css_document_motion_forget(CssDocumentStyle *d,NodeStyle *node)
{
    node_clear(d,node);
    if(d->document->destroying || d->destroying || d->owner->closed){
        if(d->owner->closed)d->ordered=d->ordered_tail=NULL;
        node->style_next=node->style_parent=NULL;node->rendered=false;
        return;
    }
    NodeStyle *previous=NULL,**slot=&d->ordered;
    while(*slot && *slot!=node){previous=*slot;slot=&(*slot)->style_next;}
    if(*slot){*slot=node->style_next;if(d->ordered_tail==node)d->ordered_tail=previous;}
    for(AsterNode *n=d->document->nodes;n;n=n->all_next){NodeStyle *s=n->style_data;if(s){if(s->style_parent==node)s->style_parent=NULL;
        for(NodeStyle *p=s->pseudos;p;p=p->pseudo_next)if(p->style_parent==node)p->style_parent=NULL;}}
    node->style_next=node->style_parent=NULL;node->rendered=false;
}
static AsterStatus commit_motion(CssDocumentStyle *d,NodeStyle *node,CssNodeMotion *fresh,AsterStatus status)
{
    CssNodeMotion *motion=node->motion?node->motion:fresh;bool any=motion->animations!=NULL;
    for(unsigned i=0;i<CSS_MOTION_VALUE_COUNT;++i)any|=motion->values[i]!=NULL;
    if(status==ASTER_OK && any && !node->motion){motion=aster_allocate(d->owner,sizeof(*motion));if(!motion)status=ASTER_NOMEM;
        else{*motion=*fresh;node->motion=motion;}}
    if(status!=ASTER_OK && !node->motion){css_document_animations_destroy(d,fresh->animations);
        for(unsigned i=0;i<CSS_MOTION_VALUE_COUNT;++i)css_transition_destroy(fresh->values[i]);}
    if(status==ASTER_OK && !any && node->motion){aster_free(d->owner,node->motion);node->motion=NULL;}
    if(node->motion)css_document_motion_track(d,node);
    return status;
}
AsterStatus css_document_motion_after(CssDocumentStyle *d,NodeStyle *node,const CssComputedValue *before,bool was_rendered,const CssComputeEnvironment *env)
{
    if(dom_is_image_document(d->document))return ASTER_OK;
    CssNodeMotion fresh={0},*motion=node->motion?node->motion:&fresh;AsterStatus status=ASTER_OK;
    /* CSS Transitions after-change style: new declarations, old animation
     * controls, no transition values, and the parent's after-change style. */
    if(node->rendered && motion->animations){bool ticking;
        status=css_document_animations_refresh(d,node,env);
        if(status==ASTER_OK)status=css_document_animations_cascade(d,node,motion->animations,env);
        if(status==ASTER_OK)status=css_document_animations_prepare(d,node,motion->animations,&ticking);
        for(unsigned i=0;i<CSS_MOTION_VALUE_COUNT && status==ASTER_OK;++i)
            status=css_document_animations_sample(motion->animations,node->computed,i,motion->width,motion->height);
    }
    for(unsigned k=0;k<CSS_MOTION_VALUE_COUNT && status==ASTER_OK;++k){unsigned i=order[k];CssProperty p=css_motion_property(i);
        CssTransitionParameters params;bool matched=node->rendered && css_transition_match(node->computed,p,&params);
        if(matched)params.generation=d->transition_generation;
        if(!motion->values[i] && (!was_rendered || !matched || params.duration+params.delay<=0 ||
            css_web_effect_covers(d,node->node,(int)node->pseudo,p,d->frame_ns)))continue;
        CssComputedValue empty={0};const CssComputedValue *after=node->computed?&node->computed->values[p]:&empty;
        /* Keyframes expose a mutable interpolation container. A transition
         * endpoint owns a stable value, never another effect's live sample. */
        CssComputedValue captured={0};
        if(after->kind==CSS_COMPUTED_TRANSFORM && css_transform_is_live(after->data.transform)){
            captured.kind=CSS_COMPUTED_TRANSFORM;
            status=css_transform_snapshot(d->owner,after->data.transform,motion->width,motion->height,&captured.data.transform);after=&captured;
        }
        CssTransitionChanges changes;
        if(status==ASTER_OK)status=css_transition_reconcile(d->owner,&motion->values[i],p,was_rendered && node->rendered?&before[i]:NULL,after,matched?&params:NULL,
            d->frame_ns,motion->width,motion->height,&changes);
        if(status==ASTER_OK)status=queue(d,node,p,&changes);
        css_transition_value_release(&captured);
    }
    return commit_motion(d,node,&fresh,status);
}
AsterStatus css_document_motion_actual(CssDocumentStyle *d,NodeStyle *node,const CssComputeEnvironment *env)
{
    if(dom_is_image_document(d->document))return ASTER_OK;
    CssNodeMotion fresh={0},*motion=node->motion?node->motion:&fresh;
    AsterStatus status=css_document_animations_reconcile(d,node,&motion->animations,env);
    if(status==ASTER_OK)status=css_document_animations_cascade(d,node,motion->animations,env);
    if(status==ASTER_OK && node->computed)for(unsigned i=0;i<CSS_MOTION_VALUE_COUNT;++i)
        css_transition_underlying(motion->values[i],&node->computed->values[css_motion_property(i)]);
    status=commit_motion(d,node,&fresh,status);
    if(status==ASTER_OK && node->computed && !node->motion && !node->computed->animation_active)
        css_computed_intern(node->computed,&d->value_pool);
    return status;
}
AsterStatus css_document_motion_reconcile(CssDocumentStyle *d,NodeStyle *node,const CssComputedValue *before,bool was_rendered,const CssComputeEnvironment *env)
{
    AsterStatus status=css_document_motion_after(d,node,before,was_rendered,env);
    return status==ASTER_OK?css_document_motion_actual(d,node,env):status;
}
static void assign(CssComputedValue *slot,CssComputedValue value)
{ css_transition_value_retain(&value);css_transition_value_release(slot);*slot=value; }
static bool context(const CssComputed *s)
{ return s->values[CSS_OPACITY].data.number<1 || (s->animation_active&1); }
static bool transformed(const CssComputed *s)
{ return !css_computed_keyword(s,CSS_TRANSFORM,"none") || !css_computed_keyword(s,CSS_TRANSLATE,"none") ||
         !css_computed_keyword(s,CSS_ROTATE,"none") || !css_computed_keyword(s,CSS_SCALE,"none"); }
static void geometry(CssDocumentStyle *d,NodeStyle *n,const CssComputed *s,bool *changed)
{
    bool transform=transformed(s),stack=context(s);
    bool containing_block=n->geometry_transform!=transform;
    if(containing_block || n->geometry_context!=stack){
        AsterDocument *doc=d->document;
        if(!doc->view_motion_context || !doc->view_motion_context(doc->view,n->node,n->pseudo,containing_block))
            *changed=true;
    }
    n->geometry_transform=transform;n->geometry_context=stack;
}
/* Static siblings must remain shared while another node animates. Updating
 * their inheritance metadata needs no value-table copy if all values match. */
static bool unchanged_static(CssComputed *s,const CssComputed *parent)
{
    if(s->animation_active || (parent && (parent->animation_active&s->animation_inherited)))return false;
    CssMotionMask effective=0;
    for(unsigned i=0;i<CSS_MOTION_VALUE_COUNT;++i){CssMotionMask bit=(CssMotionMask)(1u<<i);CssProperty p=css_motion_property(i);
        const CssComputedValue *value=s->values+p,*next=value;
        if(parent && (s->animation_inherited&bit)){
            if(i>=3 && (parent->animation_effective_currentcolor&bit)){next=s->values+CSS_COLOR;effective|=bit;}
            else next=parent->values+p;
        }else if(s->animation_currentcolor&bit){next=s->values+CSS_COLOR;effective|=bit;}
        if(!css_computed_value_equal(value,next))return false;
    }
    s->animation_effective_currentcolor=effective;return true;
}
AsterStatus css_motion_sample_node(CssDocumentStyle *d,NodeStyle *n,uint64_t now,CssMotionMask *changed,bool *structural,bool *active)
{
    AsterStatus status=ASTER_OK;
    CssComputed *s=n->computed;
#if SVG_ENABLE
    bool svg_def_inherit=!n->rendered && !n->pseudo && n->node && n->node->ns==ASTER_NS_SVG;
    if(!s || (!n->rendered && !svg_def_inherit))return ASTER_OK;
#else
    bool svg_def_inherit=false;
    if(!s || !n->rendered)return ASTER_OK;
#endif
    CssComputed *parent=n->style_parent?n->style_parent->computed:NULL;
    if((!n->motion || svg_def_inherit) && unchanged_static(s,parent)){css_computed_intern(s,&d->value_pool);if(!svg_def_inherit)geometry(d,n,s,structural);return ASTER_OK;}
    status=css_computed_make_writable(s);if(status!=ASTER_OK)return status;
    CssComputedValue *values=css_computed_mutable_values(s);
    CssComputedValue old_width=values[CSS_WIDTH],old_height=values[CSS_HEIGHT];
    css_transition_value_retain(&old_width);css_transition_value_retain(&old_height);
    float old_bg_rgba[4], old_fg_rgba[4];
    const float *old_bg=css_used_rgba(&values[CSS_BACKGROUND_COLOR],old_bg_rgba);
    const float *old_fg=css_used_rgba(&values[CSS_COLOR],old_fg_rgba);
    bool had_solid_bg=!n->pseudo && old_bg[3]>0 && values[CSS_BOX_SHADOW].kind!=CSS_COMPUTED_SHADOW;
    uint8_t visible_border=0, had_solid_border=0;
    if (!n->pseudo) {
        for (unsigned side=0; side<4; ++side) {
            if (values[CSS_BORDER_TOP_STYLE+side].keyword>1 &&
                values[CSS_BORDER_TOP_WIDTH+side].data.number>0) {
                visible_border |= (uint8_t)(1u << side);
                float ob_rgba[4];
                const float *ob=css_used_rgba(&values[CSS_BORDER_TOP_COLOR+side],ob_rgba);
                if (ob[3]>0) had_solid_border |= (uint8_t)(1u << side);
            }
        }
    }
    CssMotionMask vis_cc = s->animation_currentcolor;
    for (unsigned side=0; side<4; ++side) {
        if (!(visible_border & (1u << side))) vis_cc &= (CssMotionMask)~(1u << (4 + side));
    }
    bool had_in_place_fg=!n->pseudo && (n->node->ns==ASTER_NS_SVG ||
        (old_fg[3]>0 && !(vis_cc & 8u) &&
         values[CSS_TEXT_SHADOW].kind!=CSS_COMPUTED_SHADOW &&
         values[CSS_BOX_SHADOW].kind!=CSS_COMPUTED_SHADOW &&
         !css_sparse_value(s,CSS_TEXT_DECORATION_LINE)->modifier &&
         n->node->ns==ASTER_NS_HTML &&
         !dom_name_in(n->node,"input textarea select")));
    CssMotionMask old_active=s->animation_active;s->animation_active=0;s->animation_effective_currentcolor=0;
    CssNodeAnimations *animations=(!svg_def_inherit && n->motion)?n->motion->animations:NULL;
    CssMotionMask covered=animations?css_document_animations_mask(animations,now):0;
    if(animations)css_document_animations_restore(animations,s);
    bool ticking=false;
    if(animations){status=css_document_animations_prepare(d,n,animations,&ticking);*active|=ticking;}
    CssComputedValue sampled[CSS_MOTION_VALUE_COUNT]={0};CssMotionMask own=0;
    /* Sample in event order, then apply in dependency order (color before
     * currentColor). Completed values restore the base, not a fill layer. */
    if(!svg_def_inherit)for(unsigned k=0;k<CSS_MOTION_VALUE_COUNT && status==ASTER_OK;++k){unsigned i=order[k];
        CssTransition *t=n->motion?n->motion->values[i]:NULL;if(!t)continue;
        CssComputedValue base;css_transition_base(t,&base);assign(&values[css_motion_property(i)],base);css_transition_value_release(&base);
        if(css_transition_running(t)){CssTransitionChanges events;status=css_transition_sample(t,now,&sampled[i],&events);
            if(css_transition_running(t))own|=(CssMotionMask)(1u<<i);
            if(status==ASTER_OK)status=queue(d,n,css_motion_property(i),&events);}
    }
    for(unsigned i=0;i<CSS_MOTION_VALUE_COUNT;++i){CssMotionMask bit=(CssMotionMask)(1u<<i);CssProperty p=css_motion_property(i);
        CssComputedValue *v=&values[p];
        if(parent && (s->animation_inherited&bit)){
            if(i>=3 && (parent->animation_effective_currentcolor&bit)){
                assign(v,s->values[CSS_COLOR]);s->animation_effective_currentcolor|=bit;if(s->animation_active&(1u<<2))s->animation_active|=bit;
            }else{assign(v,parent->values[p]);s->animation_active|=parent->animation_active&bit;}
        }else if(s->animation_currentcolor&bit){assign(v,s->values[CSS_COLOR]);s->animation_effective_currentcolor|=bit;if(s->animation_active&(1u<<2))s->animation_active|=bit;}
        if(status==ASTER_OK && animations)status=css_document_animations_sample(animations,s,i,n->motion?n->motion->width:0,n->motion?n->motion->height:0);
        if((own&bit) && !(covered&bit)){assign(v,sampled[i]);s->animation_active|=bit;s->animation_effective_currentcolor&=(CssMotionMask)~bit;}
        css_transition_value_release(&sampled[i]);
    }
    bool hidden_anc=false;
    for(const NodeStyle *anc=n->style_parent;anc;anc=anc->style_parent){
        if(anc->computed && anc->computed->values[CSS_OPACITY].data.number<=0 && !(anc->computed->animation_active&1)){
            hidden_anc=true;break;
        }
    }
    /* A step or forwards fill can hold the same size across many frames. */
    CssMotionMask affected=(old_active|s->animation_active)&((1u<<CSS_MOTION_WIDTH_SLOT)-1);
    if((old_active|s->animation_active)&(1u<<CSS_MOTION_TRANSLATE_SLOT))affected|=CSS_MOTION_TRANSFORM_MASK;
    if((old_active|s->animation_active)&(1u<<CSS_MOTION_FILTER_SLOT))affected|=1u<<CSS_MOTION_FILTER_SLOT;
    if(!css_computed_value_equal(&old_width,&values[CSS_WIDTH])){
        affected|=1u<<CSS_MOTION_WIDTH_SLOT;
        if(!hidden_anc)*structural=true;
    }
    if(!css_computed_value_equal(&old_height,&values[CSS_HEIGHT])){
        affected|=1u<<CSS_MOTION_HEIGHT_SLOT;
        if(!hidden_anc)*structural=true;
    }
    css_transition_value_release(&old_width);css_transition_value_release(&old_height);
    if(affected && d->document->view_style_damage){
        if(hidden_anc){
            if(affected & ((1u<<CSS_MOTION_WIDTH_SLOT)|(1u<<CSS_MOTION_HEIGHT_SLOT)))
                d->document->view_style_damage(d->document->view,n->node,n->pseudo,DOM_DAMAGE_MOTION_SIZE);
        }else{
            CssMotionMask added_color=(s->animation_active & ~old_active) & CSS_MOTION_COLOR_MASK;
            if((added_color & 8u) && (n->background_states || n->bg_color_states || (s->animation_inherited & 8u) || had_solid_bg))added_color&=~8u;
            if((added_color & 4u) && had_in_place_fg){
                float new_fg_rgba[4];
                const float *new_fg=css_used_rgba(&values[CSS_COLOR],new_fg_rgba);
                if(n->node->ns==ASTER_NS_SVG || new_fg[3]>0)added_color&=~4u;
            }
            if(added_color & 0xf0u){
                for(unsigned side=0;side<4;++side){
                    CssMotionMask bit=(CssMotionMask)(1u<<(4+side));
                    if(!(added_color & bit))continue;
                    if(!(visible_border & (1u<<side))){
                        /* Zero-width / border-style:none border draws nothing. */
                        added_color&=(CssMotionMask)~bit;
                    }else if(had_solid_border & (1u<<side)){
                        float nb_rgba[4];
                        const float *nb=css_used_rgba(&values[CSS_BORDER_TOP_COLOR+side],nb_rgba);
                        if(nb[3]>0)added_color&=(CssMotionMask)~bit;
                    }
                }
            }
            bool new_color=added_color!=0;
            bool filter_changed=(affected&(1u<<CSS_MOTION_FILTER_SLOT))!=0;
            unsigned scope=(affected&((1u<<CSS_MOTION_WIDTH_SLOT)|(1u<<CSS_MOTION_HEIGHT_SLOT)))?DOM_DAMAGE_MOTION_SIZE:(affected&2)?DOM_DAMAGE_TRANSFORM:(new_color||filter_changed)?DOM_DAMAGE_PAINT_REBUILD:DOM_DAMAGE_PAINT;
            d->document->view_style_damage(d->document->view,n->node,n->pseudo,scope);
            if((new_color||filter_changed) && scope!=DOM_DAMAGE_PAINT_REBUILD)
                d->document->view_style_damage(d->document->view,n->node,n->pseudo,DOM_DAMAGE_PAINT_REBUILD);
        }
    }
    if(!hidden_anc)*changed|=affected;
    *active|=own!=0;
    if(!svg_def_inherit){
        bool geom_structural=false;
        geometry(d,n,s,&geom_structural);
        if(geom_structural){*structural=true;++d->non_topo_geometry_revision;}
    }
    if(status==ASTER_OK && !n->motion && !s->animation_active)css_computed_intern(s,&d->value_pool);
    if(!svg_def_inherit && (n->motion || s->animation_active))css_document_motion_track(d,n);
    return status;
}
static AsterNode *motion_subtree_next(AsterNode *n,AsterNode *root,bool descend)
{
    if(descend){
        const NodeStyle *data=n->style_data;
        if(!data || !data->window_candidate || !data->window_explicit || data->window_open){
            AsterNode *child=dom_flat_first(n);if(child)return child;
        }
    }
    while(n && n!=root){
        AsterNode *sibling=dom_flat_next(n);if(sibling)return sibling;
        n=dom_flat_parent(n);
    }
    return NULL;
}
static AsterStatus motion_sample_pseudos(CssDocumentStyle *d,NodeStyle *origin,uint64_t now,uint64_t tick,
    CssMotionMask *changed,bool *structural,bool *active)
{
    AsterStatus status=ASTER_OK;
    for(NodeStyle *p=origin->pseudos;p && status==ASTER_OK;p=p->pseudo_next){
        if(!p->rendered || p->generation!=d->generation || p->motion_sample_tick==tick)continue;
        status=css_motion_sample_node(d,p,now,changed,structural,active);
        p->motion_sample_tick=tick;
        p->motion_sync_needed=false;
        if(!p->motion && (!p->computed || !p->computed->animation_active))css_document_motion_untrack(d,p);
    }
    return status;
}
static AsterStatus motion_propagate_subtree(CssDocumentStyle *d,NodeStyle *origin,uint64_t now,uint64_t tick,
    CssMotionMask *changed,bool *structural,bool *active)
{
    AsterStatus status=motion_sample_pseudos(d,origin,now,tick,changed,structural,active);
    if(status!=ASTER_OK || !origin->node)return status;
    AsterNode *root=origin->node;
    for(AsterNode *sub=motion_subtree_next(root,root,true);sub && status==ASTER_OK;){
        bool descend=true;
        if(sub->type==ASTER_NODE_ELEMENT){
            NodeStyle *sd=sub->style_data;
            if(!sd || sd->generation!=d->generation || !sd->computed){
                descend=false;
            }else if(!sd->rendered){
#if SVG_ENABLE
                if(sub->ns==ASTER_NS_SVG && sd->motion_sample_tick!=tick &&
                   (sd->computed->animation_active ||
                    (sd->style_parent && sd->style_parent->computed &&
                     (sd->style_parent->computed->animation_active & sd->computed->animation_inherited)))){
                    CssMotionMask old_s=sd->computed->animation_active;
                    status=css_motion_sample_node(d,sd,now,changed,structural,active);
                    sd->motion_sample_tick=tick;
                    sd->motion_sync_needed=false;
                    CssMotionMask new_s=sd->computed?sd->computed->animation_active:0;
                    if(!sd->motion && !new_s)css_document_motion_untrack(d,sd);
                    descend=(((old_s|new_s) & d->inherited_motion_bits)!=0);
                }else{
                    if(!sd->motion && !sd->computed->animation_active){
                        sd->motion_sync_needed=false;
                        css_document_motion_untrack(d,sd);
                    }
                    descend=false;
                }
#else
                if(!sd->motion && !sd->computed->animation_active){
                    sd->motion_sync_needed=false;
                    css_document_motion_untrack(d,sd);
                }
                descend=false;
#endif
            }else if(sd->motion_sample_tick!=tick){
                CssMotionMask old_s=sd->computed->animation_active;
                status=css_motion_sample_node(d,sd,now,changed,structural,active);
                sd->motion_sample_tick=tick;
                sd->motion_sync_needed=false;
                CssMotionMask new_s=sd->computed?sd->computed->animation_active:0;
                if(status==ASTER_OK)status=motion_sample_pseudos(d,sd,now,tick,changed,structural,active);
                if(!sd->motion && !new_s)css_document_motion_untrack(d,sd);
                descend=(((old_s|new_s) & d->inherited_motion_bits)!=0);
            }else{
                descend=((sd->computed->animation_active & d->inherited_motion_bits)!=0);
            }
        }
        sub=motion_subtree_next(sub,root,descend);
    }
    return status;
}
AsterStatus css_document_motion_apply(CssDocumentStyle *d,uint64_t now,bool force,CssMotionMask *changed,bool *structural)
{
    *changed=0;*structural=false;
    if(dom_is_image_document(d->document))return ASTER_OK;
    if(!force && d->frame_valid && d->frame_ns==now)return ASTER_OK;
    d->frame_ns=now;d->frame_valid=true;
    if(!force && !d->motion_active)return ASTER_OK;
    bool active=false;AsterStatus status=ASTER_OK;
    bool use_fast=!d->motion_prev_inherited && !d->web_effects && d->motion_count<=64;
    if(use_fast){
        NodeStyle *items[64];
        size_t cnt=0;
        for(NodeStyle *n=d->motion_nodes_head;n && cnt<64;n=n->motion_next)items[cnt++]=n;
        for(size_t i=1;i<cnt;++i){
            NodeStyle *key=items[i];uint32_t ko=key->order_index;size_t j=i;
            while(j>0 && items[j-1]->order_index>ko){items[j]=items[j-1];--j;}
            items[j]=key;
        }
        if(!force){
            for(size_t i=0;i<cnt;++i){
                NodeStyle *n=items[i];
                if(n->rendered && n->motion && css_document_animations_custom_dirty(n->motion->animations,now)){
                    d->animation_dirty=true;d->custom_animation_dirty=true;*structural=true;++d->non_topo_geometry_revision;break;
                }
            }
        }
        uint64_t tick=++d->motion_sample_tick;
        for(size_t i=0;i<cnt && status==ASTER_OK;++i){
            NodeStyle *n=items[i];
            if(!n->rendered || n->generation!=d->generation){
                if(!n->motion && (!n->computed || !n->computed->animation_active)){
                    n->motion_sync_needed=false;
                    css_document_motion_untrack(d,n);
                }
                continue;
            }
            if(n->motion_sample_tick==tick)continue;
            CssMotionMask old_act=n->computed?n->computed->animation_active:0;
            status=css_motion_sample_node(d,n,now,changed,structural,&active);
            n->motion_sample_tick=tick;
            n->motion_sync_needed=false;
            CssMotionMask new_act=n->computed?n->computed->animation_active:0;
            if(status==ASTER_OK && !n->pseudo && (((old_act|new_act) & d->inherited_motion_bits)!=0)){
                status=motion_propagate_subtree(d,n,now,tick,changed,structural,&active);
            }
            if(!n->motion && !new_act)css_document_motion_untrack(d,n);
        }
    }else{
        if(!force)for(NodeStyle *n=d->ordered;n;n=n->style_next)
            if(n->rendered && n->motion && css_document_animations_custom_dirty(n->motion->animations,now)){
                d->animation_dirty=true;d->custom_animation_dirty=true;*structural=true;++d->non_topo_geometry_revision;break;
            }
        bool any_inherited=false;
        for(NodeStyle *n=d->ordered;n && status==ASTER_OK;n=n->style_next){
            status=css_motion_sample_node(d,n,now,changed,structural,&active);
            n->motion_sync_needed=false;
            CssMotionMask new_act=n->computed?n->computed->animation_active:0;
            if((new_act & d->inherited_motion_bits)!=0)any_inherited=true;
            if(!n->motion && !new_act)css_document_motion_untrack(d,n);
        }
        for(NodeStyle *n=d->motion_nodes_head,*nx;n;n=nx){
            nx=n->motion_next;
            if(!n->motion && (!n->computed || !n->computed->animation_active)){
                n->motion_sync_needed=false;
                css_document_motion_untrack(d,n);
            }
        }
        d->motion_prev_inherited=any_inherited;
    }
    d->motion_active=active;
    if(*structural){++d->geometry_revision;++d->existing_geometry_revision;}
    if(status!=ASTER_OK){css_document_motion_reset(d);d->dirty=true;}
    return status;
}
void css_document_motion_present(CssDocumentStyle *d,uint64_t presented_ns)
{
    if(!d || !d->motion_active)return;
    for(NodeStyle *n=d->motion_nodes_head;n;n=n->motion_next){
        if(!n->motion)continue;
        for(unsigned i=0;i<CSS_MOTION_VALUE_COUNT;++i)
            css_transition_commit_present(n->motion->values[i],presented_ns);
    }
}
AsterStatus css_document_style_tick(CssDocumentStyle *d,uint64_t now,CssMotionMask *changed,bool *structural)
{
    if(!d || !changed || !structural)return ASTER_INVALID;
    if(d->owner->closed)return ASTER_CLOSED;if(d->busy)return ASTER_BUSY;
    AsterStatus deferred=css_document_motion_take_error(d);if(deferred!=ASTER_OK)return deferred;
    d->busy=true;AsterStatus status=css_document_motion_apply(d,now,false,changed,structural);d->busy=false;
    *changed|=d->local_motion_changes;*structural|=d->local_motion_structure;
    d->local_motion_changes=0;d->local_motion_structure=false;return status;
}
void css_document_pseudo_reference(CssDocumentStyle *d,AsterNode *node,CssPseudo pseudo,double width,double height)
{
    if(!d || !node || node->document!=d->document || !isfinite(width) || !isfinite(height) || width<0 || height<0)return;
    NodeStyle *data=node->style_data;if(data && pseudo){data=data->pseudos;while(data && data->pseudo!=pseudo)data=data->pseudo_next;}
    if(data && data->motion){data->motion->width=width;data->motion->height=height;}
}
void css_document_style_reference(CssDocumentStyle *d,AsterNode *node,double width,double height)
{css_document_pseudo_reference(d,node,CSS_PSEUDO_NONE,width,height);}
bool css_document_style_motion_active(const CssDocumentStyle *d){return d && d->motion_active;}
bool css_document_style_events_pending(const CssDocumentStyle *d){return d && (d->motion_events || d->motion_batch);}
static int compare(const CssMotionEvent *a,const CssMotionEvent *b)
{
    int time=css_animation_event_time_compare(a->scheduled,b->scheduled);if(time)return time;
    bool aa=a->animation_type!=NULL,ba=b->animation_type!=NULL;
    if(aa!=ba)return aa?1:-1; /* CSS Transitions precede CSS Animations. */
    if(a->node!=b->node)return dom_compare_position(a->node,b->node)&DOM_POSITION_PRECEDING?1:-1;
    if(a->pseudo!=b->pseudo)return a->pseudo<b->pseudo?-1:1;
    if(aa){if(a->cancelled!=b->cancelled)return a->cancelled?-1:1;
        return (a->index>b->index)-(a->index<b->index);}
    if(a->generation!=b->generation)return a->generation<b->generation?-1:1;
    return strcmp(css_property_name(a->property),css_property_name(b->property));
}
/* Stable bottom-up merge sort: no allocation and constant stack space. Freeze
 * this batch before callbacks; mutations and new events belong to a later one. */
static CssMotionEvent *sort_events(CssMotionEvent *head)
{
    for(size_t width=1;head;){
        CssMotionEvent *left=head,*tail=NULL;head=NULL;size_t merges=0;
        while(left){++merges;CssMotionEvent *right=left;size_t lcount=0,rcount=width;
            for(size_t i=0;i<width && right;++i){++lcount;right=right->next;}
            while(lcount || (rcount && right)){
                CssMotionEvent *pick;
                if(!lcount){pick=right;right=right->next;--rcount;}
                else if(!rcount || !right || compare(left,right)<=0){pick=left;left=left->next;--lcount;}
                else{pick=right;right=right->next;--rcount;}
                if(tail)tail->next=pick;else head=pick;tail=pick;
            }
            left=right;
        }
        tail->next=NULL;if(merges<=1)return head;width*=2;
    }
    return head;
}
bool css_document_style_batch_pending(const CssDocumentStyle *d){return d && d->motion_batch;}
AsterStatus css_document_style_dispatch(CssDocumentStyle *d,size_t *remaining)
{
    if(!d || !remaining)return ASTER_INVALID;if(d->motion_dispatching)return ASTER_BUSY;
    d->motion_dispatching=true;++d->owner->callback_depth;AsterStatus status=ASTER_OK;
    if(!d->motion_batch){d->motion_batch=sort_events(d->motion_events);d->motion_events=d->motion_tail=NULL;}
    while(*remaining && d->motion_batch && !d->owner->closed && status==ASTER_OK){
        CssMotionEvent *e=d->motion_batch;d->motion_batch=e->next;--*remaining;
        if(d->owner->turn_ctx)++d->owner->turn_ctx->tasks_run;
        const char *property=css_property_name(e->property),*type=e->kind==CSS_TRANSITION_RUN?"transitionrun":e->kind==CSS_TRANSITION_START?"transitionstart":e->kind==CSS_TRANSITION_END?"transitionend":"transitioncancel";
        if(e->animation_type)type=e->animation_type;
        DomUIEvent event={.kind=e->animation_type?DOM_UI_ANIMATION:DOM_UI_TRANSITION,.bubbles=true,.elapsed_time=e->elapsed/1e9,.timestamp_ns=e->time,
            .pseudo_element=e->pseudo==CSS_PSEUDO_BEFORE?"::before":e->pseudo==CSS_PSEUDO_AFTER?"::after":e->pseudo==CSS_PSEUDO_PLACEHOLDER?"::placeholder":e->pseudo==CSS_PSEUDO_SPIN_BUTTON?"::-webkit-inner-spin-button":e->pseudo==CSS_PSEUDO_FILE_BUTTON?"::file-selector-button":e->pseudo==CSS_PSEUDO_BACKDROP?"::backdrop":e->pseudo==CSS_PSEUDO_DETAILS_CONTENT?"::details-content":e->pseudo==CSS_PSEUDO_MARKER?"::marker":"",
            .data=e->animation_type?(AsterStringView){e->name,e->name_length}:(AsterStringView){property,strlen(property)}};
        if(d->document->script_ui_event)status=d->document->script_ui_event(d->document->script,e->node,type,&event,NULL);
        event_free(d,e);if(status==ASTER_INVALID)status=ASTER_OK;
        if(status==ASTER_OK && !d->owner->closed && d->owner->script_checkpoint)status=d->owner->script_checkpoint(d->owner->script);
        if(status==ASTER_INVALID)status=ASTER_OK;
        if(status==ASTER_OK && !d->owner->closed && aster_turn_budget_exhausted(d->owner))break;
    }
    --d->owner->callback_depth;d->motion_dispatching=false;
    return d->owner->closed?ASTER_CLOSED:status;
}

AsterStatus css_transition_playback_cancel(CssDocumentStyle *d,NodeStyle *node,CssProperty property,uint64_t generation)
{
    int slot=css_motion_slot(property);
    CssTransitionChanges changes;
    if(slot<0 || !node->motion || !css_transition_stop(node->motion->values[slot],generation,d->frame_ns,&changes))
        return ASTER_NOT_FOUND;
    return queue(d,node,property,&changes);
}
