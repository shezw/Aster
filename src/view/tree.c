/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "control.h"
#include "paragraph.h"
#include "computed_store.h"
#include "../css/sparse_style.h"
bool view_contains_paint(const ViewNode *n)
{
    if(!n->style || n->kind==VIEW_TEXT || n->kind==VIEW_INLINE || n->pseudo)return false;
    if(n->style->values[CSS_CONTENT_VISIBILITY].keyword!=CSS_CONTENT_VISIBLE)return true;
    return (css_sparse_value(n->style,CSS_CONTAIN)->modifier & CSS_CONTAIN_PAINT)!=0;
}
bool view_contains_contents(const ViewNode *n)
{
    if(!n->style || n->kind==VIEW_TEXT || n->kind==VIEW_INLINE || n->pseudo)return false;
    if(n->style->values[CSS_CONTENT_VISIBILITY].keyword!=CSS_CONTENT_VISIBLE)return true;
    if(css_sparse_value(n->style,CSS_CONTAIN)->modifier & (CSS_CONTAIN_LAYOUT|CSS_CONTAIN_PAINT))return true;
    return css_sparse_value(n->style,CSS_CONTAINER_TYPE)->keyword!=0;
}
bool view_floats(const AsterView *v,uint32_t i)
{
    const ViewNode *n=&v->nodes[i];
    return n->kind!=VIEW_TEXT && n->style && n->parent && n->parent!=UINT32_MAX &&
        n->style->values[CSS_FLOAT].keyword && !view_orders_items(&v->nodes[n->parent]);
}
static void clear_one(AsterView *v,uint32_t i)
{
    ViewNode *node=&v->nodes[i];
    while (node->paragraphs) {
        ViewParagraph *p=node->paragraphs; node->paragraphs=p->next;
        view_paragraph_free(v,p);
    }
    if (node->grid_used) { aster_free(v->owner,node->grid_used); node->grid_used=NULL; }
    if (node->control) view_control_free(v,node);
    if (node->transform) { aster_free(v->owner,node->transform); node->transform=NULL; }
    node->paragraphs_tail=NULL; node->has_bounds=node->has_baseline=node->through=false;
    node->x=node->y=node->relative_x=node->relative_y=0; node->laid_out=false; node->needs_clear=false;
    node->lc_valid=false; node->lc_inner_valid=false; node->classic_deferred=false; node->coords_global=false; node->local_x=node->local_y=0;
    node->before=node->after=(ViewMargin){0};
    node->paint_first=node->first; node->paint_next=node->next;
    node->fragment_first=node->fragment_last=UINT32_MAX;
}
void view_layout_clear(AsterView *v,uint32_t root)
{
    for (uint32_t i=root;i<v->nodes[root].subtree_end;++i) clear_one(v,i);
}
void view_layout_clear_self(AsterView *v,uint32_t root)
{
    clear_one(v,root);
    uint32_t end=v->nodes[root].subtree_end;
    for (uint32_t i=root+1;i<end;) {
        ViewNode *node=&v->nodes[i];
        if (node->lc_valid && (node->kind==VIEW_BLOCK || node->kind==VIEW_ATOMIC) && !view_out_of_flow(node)) {
            i=node->subtree_end;
            continue;
        }
        clear_one(v,i);
        ++i;
    }
}
void view_tree_clear_preserve_damage(AsterView *v)
{
    v->has_sticky=false;v->has_windows=false;v->window_port=0;v->overscan_node=0;
    v->has_owned_styles=false;v->has_user_scrollable=false;v->scroll_layout_dirty=false;v->has_hidden_layout_dirty=false;v->has_deferred_card_layout=false;
    view_changes_clear(v);
    view_paint_clear(v);
    aster_free(v->owner,v->paint_items);v->paint_items=NULL;v->paint_count=v->paint_capacity=0;
    aster_free(v->owner,v->classic_defers);v->classic_defers=NULL;v->classic_defer_count=v->classic_defer_capacity=0;
    aster_free(v->owner,v->classic_memos);v->classic_memos=NULL;v->classic_memo_count=v->classic_memo_capacity=0;
    v->classic_spec_depth=0;
    /* A failed tree build may not have finished subtree ranges yet. */
    if (v->count) { v->nodes[0].subtree_end=(uint32_t)v->count; view_layout_clear(v,0); }
    for (size_t i=0;i<v->count;++i) { if(v->nodes[i].node->view_slot==i+1)v->nodes[i].node->view_slot=0; aster_node_release(v->nodes[i].node); css_computed_destroy(v->nodes[i].owned_style); }
    aster_free(v->owner,v->sticky);v->sticky=NULL;v->sticky_count=v->sticky_capacity=0;
    aster_free(v->owner,v->nodes); v->nodes=NULL; v->count=v->capacity=0;
#if SVG_ENABLE
    v->has_svg=false;
    view_svg_clear(v);
#endif
    aster_free(v->owner,v->fragments); v->fragments=NULL; v->fragment_count=v->fragment_capacity=0;
}
void view_tree_clear(AsterView *v)
{
    view_damage_full(v);
    view_tree_clear_preserve_damage(v);
}
AsterStatus view_reserve_nodes(AsterView *v,size_t required)
{
    size_t cap=v->capacity;
    if(required<=cap)return ASTER_OK;
    size_t limit=SIZE_MAX/sizeof(*v->nodes);
    if(limit>UINT32_MAX)limit=UINT32_MAX;
    if(required>limit)return ASTER_LIMIT;
    size_t next=cap==0?32:cap>limit-cap?limit:cap*2;
    if(cap>=1024){
        /* During construction DOM count is a hint, not a bound: anonymous
         * boxes, pseudo-elements and display:none all change the ratio.
         * Live insertion must retain geometric growth even for one new node. */
        size_t hint=v->building_tree?aster_document_node_count(v->document):cap+cap/2;
        if(hint>cap && hint<next && hint<=SIZE_MAX-63){
            hint=(hint+63)&~(size_t)63;
            if(hint<next)next=hint;
        }
    }
    if(next<required)next=required;
    ViewNode *nodes=aster_reallocate(v->owner,v->nodes,next*sizeof(*nodes));
    if(!nodes)return ASTER_NOMEM;
    if(v->owner->update_probe){
        ++v->owner->update_probe->node_growths;
        v->owner->update_probe->node_copy_bytes+=cap*sizeof(*nodes);
    }
    v->nodes=nodes;v->capacity=next;
    return ASTER_OK;
}
static AsterStatus append(AsterView *v,AsterNode *node,const CssComputed *style,ViewNodeKind kind,uint32_t parent,uint32_t *out)
{
    if(v->count==v->capacity){
        AsterStatus reserve=view_reserve_nodes(v,v->count+1);
        if(reserve!=ASTER_OK)return reserve;
    }
    AsterStatus status=aster_node_retain(node); if (status!=ASTER_OK) return status;
    uint32_t index=(uint32_t)v->count++;
    v->nodes[index]=(ViewNode){.node=node,.style=style,.kind=kind,.parent=parent,.positioning_parent=parent,.subtree_end=index+1,.first=UINT32_MAX,.last=UINT32_MAX,.next=UINT32_MAX,.paint_first=UINT32_MAX,.paint_next=UINT32_MAX,.fragment_first=UINT32_MAX,.fragment_last=UINT32_MAX};
    if (parent!=UINT32_MAX) {
        ViewNode *p=&v->nodes[parent];
        if (p->last==UINT32_MAX) { p->first=index; p->paint_first=index; }
        else { v->nodes[p->last].next=index; v->nodes[p->last].paint_next=index; }
        p->last=index;
    }
    if(!v->has_sticky && style && kind!=VIEW_TEXT && style->values[CSS_POSITION].keyword==4)v->has_sticky=true;
    *out=index; return ASTER_OK;
}
static ViewNodeKind box_kind(const CssComputed *style)
{
    uint16_t d=style->values[CSS_DISPLAY].keyword;
    return d==1?VIEW_INLINE:(d==3 || d==5 || d==8 || d==CSS_DISPLAY_INLINE_TABLE)?VIEW_ATOMIC:VIEW_BLOCK;
}
/* CSS 2.2 §17.2.1. The table grid already supplies missing rows. An
 * ordinary run inside one of those rows still needs its own cell to host
 * inline layout, including fragment geometry, painting and hit testing. */
static bool needs_cell(unsigned parent,unsigned child)
{
    if(parent==CSS_DISPLAY_TABLE_ROW)return child!=CSS_DISPLAY_TABLE_CELL;
    if(parent>=CSS_DISPLAY_TABLE_ROW_GROUP && parent<=CSS_DISPLAY_TABLE_FOOTER_GROUP)
        return child!=CSS_DISPLAY_TABLE_ROW && child!=CSS_DISPLAY_TABLE_CELL;
    return (parent==CSS_DISPLAY_TABLE || parent==CSS_DISPLAY_INLINE_TABLE) &&
        (child<CSS_DISPLAY_TABLE_ROW_GROUP || child>CSS_DISPLAY_TABLE_COLUMN_GROUP);
}
static AsterStatus anonymous_box(AsterView *v,AsterNode *origin,uint32_t parent,bool cell,uint32_t *index)
{
    if(*index!=UINT32_MAX)return ASTER_OK;
    CssComputeEnvironment env={.width=v->width,.height=v->height,.font_metrics=view_fonts_metrics,
        .font_require=view_fonts_require_metrics,.context=v->fonts};
    CssComputed *style=NULL;
    AsterStatus st=css_computed_create(v->owner,NULL,v->nodes[parent].style,NULL,&env,&style);
    if(st==ASTER_OK && cell){
        st=css_computed_make_writable(style);
        if(st==ASTER_OK)css_computed_mutable_values(style)[CSS_DISPLAY].keyword=CSS_DISPLAY_TABLE_CELL;
    }
    if(st==ASTER_OK)st=append(v,origin,style,VIEW_BLOCK,parent,index);
    if(st!=ASTER_OK){css_computed_destroy(style);return st;}
    v->nodes[*index].owned_style=style;
    v->has_owned_styles=true;
    return ASTER_OK;
}
static AsterStatus generated(AsterView *v,AsterNode *origin,uint32_t parent,CssPseudo pseudo,uint32_t *anonymous)
{
    if(origin->type!=ASTER_NODE_ELEMENT)return ASTER_OK;
    const CssComputed *style;AsterStatus status=css_document_pseudo_get(v->styles,origin,pseudo,false,&style);
    if(status==ASTER_NOT_FOUND)return ASTER_OK;if(status!=ASTER_OK)return status;
    bool file_button=pseudo==CSS_PSEUDO_FILE_BUTTON;
    if((!file_button && style->values[CSS_CONTENT].kind!=CSS_COMPUTED_TEXT) || style->values[CSS_DISPLAY].keyword==0)return ASTER_OK;
    const CssComputed *container=v->nodes[parent].style;
    if(container && needs_cell(container->values[CSS_DISPLAY].keyword,style->values[CSS_DISPLAY].keyword)){
        status=anonymous_box(v,v->nodes[parent].node,parent,true,anonymous);
        if(status!=ASTER_OK)return status;
        parent=*anonymous;
    }else *anonymous=UINT32_MAX;
    uint32_t box;status=append(v,origin,style,box_kind(style),parent,&box);if(status!=ASTER_OK)return status;
    v->nodes[box].pseudo=pseudo;
    if(*anonymous!=UINT32_MAX)v->nodes[*anonymous].subtree_end=(uint32_t)v->count;
    AsterStringView content=css_computed_text(style,CSS_CONTENT);
    if(file_button || content.length){
        uint32_t target=box;
        if(view_orders_items(&v->nodes[box])){
            bool visible=file_button;for(size_t i=0;i<content.length;++i)if(!html_space((unsigned char)content.data[i])){visible=true;break;}
            if(!visible)return ASTER_OK;
            target=UINT32_MAX;
            status=anonymous_box(v,origin,box,false,&target);if(status!=ASTER_OK)return status;
            v->nodes[target].pseudo=pseudo;style=v->nodes[target].style;
        }
        uint32_t text;status=append(v,origin,style,VIEW_TEXT,target,&text);if(status!=ASTER_OK)return status;
        v->nodes[text].pseudo=pseudo;v->nodes[target].subtree_end=(uint32_t)v->count;
    }
    v->nodes[box].subtree_end=(uint32_t)v->count;
    if(*anonymous!=UINT32_MAX)v->nodes[*anonymous].subtree_end=(uint32_t)v->count;
    return ASTER_OK;
}
static bool defer_hidden_pane(const AsterView *v,uint32_t index)
{
    const ViewNode *n=&v->nodes[index];
    if(n->kind!=VIEW_BLOCK || !n->style || !view_out_of_flow(n))return false;
    if(dom_name_in(n->node,"html body"))return false;
    const CssComputed *s=n->style;
    if(s->values[CSS_OPACITY].data.number>0 || (s->animation_active&1))return false;
    if(!css_computed_keyword(s,CSS_VISIBILITY,"hidden"))return false;
    bool fixed_w=(s->values[CSS_WIDTH].kind==CSS_COMPUTED_NUMBER || s->values[CSS_WIDTH].kind==CSS_COMPUTED_PERCENT) ||
        (!css_computed_keyword(s,CSS_LEFT,"auto") && !css_computed_keyword(s,CSS_RIGHT,"auto"));
    bool fixed_h=(s->values[CSS_HEIGHT].kind==CSS_COMPUTED_NUMBER || s->values[CSS_HEIGHT].kind==CSS_COMPUTED_PERCENT) ||
        (!css_computed_keyword(s,CSS_TOP,"auto") && !css_computed_keyword(s,CSS_BOTTOM,"auto"));
    if(!fixed_w || !fixed_h)return false;
    if(v->window_query && view_ancestor(n->node,v->window_query))return false;
    if(v->document->top_modal || v->document->popovers || v->document->fullscreen)return false;
    return true;
}
static AsterStatus descendants(AsterView *v,AsterNode *root,uint32_t parent,unsigned depth,uint32_t *anonymous)
{
    if (depth>256) return ASTER_LIMIT;
    if(v->nodes[parent].style && v->nodes[parent].style->values[CSS_DISPLAY].keyword==20){
        const CssComputed *marker_style=NULL;
        AsterStatus mst=css_document_pseudo_get(v->styles,root,CSS_PSEUDO_MARKER,false,&marker_style);
        if(mst==ASTER_OK && marker_style->values[CSS_CONTENT].kind==CSS_COMPUTED_TEXT){
            AsterStatus st=generated(v,root,parent,CSS_PSEUDO_MARKER,anonymous);
            if(st!=ASTER_OK)return st;
        }else if(mst==ASTER_OK || mst==ASTER_NOT_FOUND){
            if(dom_summary_owner(root)){
                uint32_t marker;
                AsterStatus st=append(v,root,marker_style?marker_style:v->nodes[parent].style,VIEW_TEXT,parent,&marker);
                if(st!=ASTER_OK)return st;
                v->nodes[marker].disclosure_marker=true;
            }
        }else return mst;
    }
    AsterStatus generated_status=generated(v,root,parent,CSS_PSEUDO_BEFORE,anonymous);if(generated_status!=ASTER_OK)return generated_status;
    const CssComputed *parent_style=v->nodes[parent].style;
    unsigned display=parent_style?parent_style->values[CSS_DISPLAY].keyword:0;
    bool grouped=view_orders_items(&v->nodes[parent]) || (display>=CSS_DISPLAY_TABLE && display<=CSS_DISPLAY_TABLE_ROW);
    for (AsterNode *node=dom_flat_first(root);node;node=dom_flat_next(node)) {
        if((v->document->top_modal && dom_modal(node)) || (v->document->popovers && dom_popover_open(node)) || (v->document->fullscreen && dom_fullscreen(node)))continue;
        if (node->type!=ASTER_NODE_ELEMENT && (node->type!=ASTER_NODE_TEXT && node->type!=ASTER_NODE_CDATA)) continue;
#if !SVG_ENABLE
        /* Preserve foreign DOM parsing, but do not reinterpret disabled SVG
         * text/foreignObject descendants as ordinary HTML layout boxes. */
        if(node->type==ASTER_NODE_ELEMENT && node->ns==ASTER_NS_SVG)continue;
#else
        if(node->type==ASTER_NODE_ELEMENT && node->ns==ASTER_NS_SVG && strcmp(html_string(&node->name),"svg"))continue;
#endif
        const CssComputed *style; AsterStatus status=css_document_style_get(v->styles,node,&style);
        if (status==ASTER_NOT_FOUND && (node->type==ASTER_NODE_TEXT || node->type==ASTER_NODE_CDATA)) continue;
        if (status!=ASTER_OK) return status;
        if (style->values[CSS_DISPLAY].keyword==0) continue;
        if(node->type==ASTER_NODE_ELEMENT && style->values[CSS_DISPLAY].keyword==9){
            status=descendants(v,node,parent,depth+1,anonymous);
            if(status!=ASTER_OK)return status;
            continue;
        }
        bool text=node->type!=ASTER_NODE_ELEMENT;
        bool cell=needs_cell(display,text?0:style->values[CSS_DISPLAY].keyword);
        if (grouped && text && *anonymous==UINT32_MAX) {
            bool visible=false;
            for (AsterNode *part=node;part && part->type!=ASTER_NODE_ELEMENT;part=dom_flat_next(part)) if ((part->type==ASTER_NODE_TEXT || part->type==ASTER_NODE_CDATA)) {
                AsterStringView text=aster_node_data(part);
                for (size_t i=0;i<text.length;++i) if (text.data[i]!=' ' && (text.data[i]<'\t' || text.data[i]>'\r')) { visible=true; break; }
            }
            if (!visible) continue;
        }
        if(cell || (grouped && text)){
            status=anonymous_box(v,cell?v->nodes[parent].node:root,parent,cell,anonymous);
            if(status!=ASTER_OK)return status;
        }else *anonymous=UINT32_MAX;
        ViewNodeKind kind=(node->type==ASTER_NODE_TEXT || node->type==ASTER_NODE_CDATA) ? VIEW_TEXT :
            box_kind(style);
        if ((dom_name_in(node,"img canvas input select textarea button progress")) && kind==VIEW_INLINE) kind=VIEW_ATOMIC;
        uint32_t index; status=append(v,node,style,kind,*anonymous==UINT32_MAX ? parent : *anonymous,&index); if (status!=ASTER_OK) return status;
        node->view_slot=index+1;
        if(view_svg(&v->nodes[index])){
            if(kind==VIEW_INLINE)v->nodes[index].kind=VIEW_ATOMIC;
#if SVG_ENABLE
            v->has_svg=true;
#endif
        }
        int window=css_document_window_state(node);
        if(window>=0)v->has_windows=true;
        if(view_contains_contents(&v->nodes[index]) &&
           style->values[CSS_CONTENT_VISIBILITY].keyword==CSS_CONTENT_HIDDEN)continue;
        if(dom_details_closed_content(node) && !((DomSlot *)node)->measure_details)continue;
        if(window!=0 && node->type==ASTER_NODE_ELEMENT && defer_hidden_pane(v,index)){
            v->nodes[index].hidden_tree_dirty=true;
            v->nodes[index].hidden_layout_dirty=true;
            v->has_hidden_layout_dirty=true;
            if (*anonymous!=UINT32_MAX) v->nodes[*anonymous].subtree_end=(uint32_t)v->count;
            continue;
        }
        if(window!=0 && dom_file_input(node)){
            uint32_t nested=UINT32_MAX;
            status=generated(v,node,index,CSS_PSEUDO_FILE_BUTTON,&nested);
            uint32_t text;
            if(status==ASTER_OK)status=append(v,node,style,VIEW_TEXT,index,&text);
            if(status!=ASTER_OK)return status;
            v->nodes[index].subtree_end=(uint32_t)v->count;
        }else if (window!=0 && node->type==ASTER_NODE_ELEMENT && !view_svg(&v->nodes[index]) && !dom_name_in(node,"img canvas input textarea select progress")) { uint32_t nested=UINT32_MAX; status=descendants(v,node,index,depth+1,&nested); if (status!=ASTER_OK) return status; }
        if (*anonymous!=UINT32_MAX) v->nodes[*anonymous].subtree_end=(uint32_t)v->count;
    }
    generated_status=generated(v,root,parent,CSS_PSEUDO_AFTER,anonymous);if(generated_status!=ASTER_OK)return generated_status;
    v->nodes[parent].subtree_end=(uint32_t)v->count;
    return ASTER_OK;
}
/* Top-layer boxes are siblings of the document element. Their style and
 * inherited values still come from their original place in the DOM. */
static AsterStatus append_modal(AsterView *v,AsterNode *node)
{
    const CssComputed *style,*backdrop;
    AsterStatus status=css_document_style_get(v->styles,node,&style);
    if(status==ASTER_NOT_FOUND)return ASTER_OK;
    if(status!=ASTER_OK)return status;
    if(css_computed_keyword(style,CSS_DISPLAY,"none"))return ASTER_OK;
    for(AsterNode *p=node->parent;p && p->type==ASTER_NODE_ELEMENT;p=p->parent){
        const CssComputed *parent_style;
        status=css_document_style_get(v->styles,p,&parent_style);
        if(status!=ASTER_OK)return status==ASTER_NOT_FOUND?ASTER_OK:status;
        if(css_computed_keyword(parent_style,CSS_DISPLAY,"none"))return ASTER_OK;
    }
    status=css_document_pseudo_get(v->styles,node,CSS_PSEUDO_BACKDROP,false,&backdrop);
    uint32_t index;
    if(status==ASTER_OK && !css_computed_keyword(backdrop,CSS_DISPLAY,"none")){
        status=append(v,node,backdrop,VIEW_BLOCK,0,&index);
        if(status!=ASTER_OK)return status;
        v->nodes[index].pseudo=CSS_PSEUDO_BACKDROP;
    }else if(status!=ASTER_OK && status!=ASTER_NOT_FOUND)return status;
    status=append(v,node,style,VIEW_BLOCK,0,&index);
    if(status!=ASTER_OK)return status;
    node->view_slot=index+1;
    if(dom_is(node,"video")) { v->nodes[index].subtree_end=(uint32_t)v->count; return ASTER_OK; }
    uint32_t anonymous=UINT32_MAX;
    return descendants(v,node,index,0,&anonymous);
}
AsterStatus view_tree_build_children(AsterView *v,uint32_t parent)
{
    uint32_t anonymous=UINT32_MAX;
    return descendants(v,v->nodes[parent].node,parent,0,&anonymous);
}
AsterStatus view_tree_build_node(AsterView *v,AsterNode *node,uint32_t parent,uint32_t *out)
{
    if(out)*out=UINT32_MAX;
    if(!v || !node || parent>=v->count)return ASTER_INVALID;
    if(node->type!=ASTER_NODE_ELEMENT && node->type!=ASTER_NODE_TEXT && node->type!=ASTER_NODE_CDATA)return ASTER_OK;
    const CssComputed *style=NULL;
    AsterStatus status=css_document_style_get(v->styles,node,&style);
    if(status==ASTER_NOT_FOUND && (node->type==ASTER_NODE_TEXT || node->type==ASTER_NODE_CDATA))return ASTER_OK;
    if(status!=ASTER_OK)return status;
    if(style->values[CSS_DISPLAY].keyword==0 || (node->type==ASTER_NODE_ELEMENT && style->values[CSS_DISPLAY].keyword==9))
        return ASTER_UNSUPPORTED;
    ViewNodeKind kind=(node->type==ASTER_NODE_TEXT || node->type==ASTER_NODE_CDATA) ? VIEW_TEXT : box_kind(style);
    if(dom_name_in(node,"img canvas input select textarea button progress") && kind==VIEW_INLINE) kind=VIEW_ATOMIC;
    uint32_t index=0;
    status=append(v,node,style,kind,parent,&index);
    if(status!=ASTER_OK)return status;
    node->view_slot=index+1;
    if(view_svg(&v->nodes[index])){
        if(kind==VIEW_INLINE)v->nodes[index].kind=VIEW_ATOMIC;
#if SVG_ENABLE
        v->has_svg=true;
        v->nodes[index].svg_dirty=true;
        v->svg_dirty=true;
#endif
    }
    int window=css_document_window_state(node);
    if(window>=0)v->has_windows=true;
    if(window!=0 && node->type==ASTER_NODE_ELEMENT &&
       !(view_contains_contents(&v->nodes[index]) && style->values[CSS_CONTENT_VISIBILITY].keyword==CSS_CONTENT_HIDDEN) &&
       !(dom_details_closed_content(node) && !((DomSlot *)node)->measure_details)){
        if(defer_hidden_pane(v,index)){
            v->nodes[index].hidden_tree_dirty=true;
            v->nodes[index].hidden_layout_dirty=true;
            v->has_hidden_layout_dirty=true;
        }else if(dom_file_input(node)){
            uint32_t nested=UINT32_MAX;
            status=generated(v,node,index,CSS_PSEUDO_FILE_BUTTON,&nested);
            uint32_t text;
            if(status==ASTER_OK)status=append(v,node,style,VIEW_TEXT,index,&text);
            if(status!=ASTER_OK)return status;
            v->nodes[index].subtree_end=(uint32_t)v->count;
        }else if(!view_svg(&v->nodes[index]) && !dom_name_in(node,"img canvas input textarea select progress")){
            uint32_t nested=UINT32_MAX;
            status=descendants(v,node,index,1,&nested);
            if(status!=ASTER_OK)return status;
        }
    }
    v->nodes[index].subtree_end=(uint32_t)v->count;
    if(out)*out=index;
    return ASTER_OK;
}
AsterStatus view_tree_build(AsterView *v)
{
    ++v->tree_builds;
    v->building_tree=true;
    uint32_t root; AsterStatus status=append(v,v->document->root,NULL,VIEW_BLOCK,UINT32_MAX,&root);
    if(status!=ASTER_OK){v->building_tree=false;return status;}
    uint32_t anonymous=UINT32_MAX;
    if(status==ASTER_OK)status=descendants(v,v->document->root,root,0,&anonymous);
    DomDialog *oldest=v->document->top_modal;
    if(oldest){
        while(oldest->older)oldest=oldest->older;
        for(DomDialog *d=oldest;d && status==ASTER_OK;d=d->newer)
            if(d->modal)status=append_modal(v,&d->node);
        v->nodes[root].subtree_end=(uint32_t)v->count;
    }
    DomPopover *pop=v->document->popovers;
    if(pop){
        while(pop->older)pop=pop->older;
        for(DomPopover *p=pop;p && status==ASTER_OK;p=p->newer)
            if(dom_popover_open(p->node))status=append_modal(v,p->node);
        v->nodes[root].subtree_end=(uint32_t)v->count;
    }
    if(status==ASTER_OK && v->document->fullscreen){
        status=append_modal(v,v->document->fullscreen);
        v->nodes[root].subtree_end=(uint32_t)v->count;
    }
    v->building_tree=false;
    v->built_nodes+=v->count;return status;
}
