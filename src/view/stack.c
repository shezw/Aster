/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "view_internal.h"
#include "filter_layer.h"
#include "background_paint.h"
#include "scrollbar.h"
/* CSS painting ownership is independent of the containing-block clip chain.
 * A pseudo context orders its in-flow content atomically, but does not contain
 * descendant positioned/real contexts (CSS 2 Appendix E). */
static inline bool positioned(const ViewNode *n)
{ return n->kind!=VIEW_TEXT && n->style->values[CSS_POSITION].keyword!=0; }
static inline bool flex_item(const AsterView *v,uint32_t i)
{ return i && view_orders_items(&v->nodes[v->nodes[i].parent]) && !view_out_of_flow(&v->nodes[i]); }
static bool context(const AsterView *v,uint32_t i)
{
    const ViewNode *n=&v->nodes[i];if(!i)return true;if(n->kind==VIEW_TEXT)return false;
    const CssComputed *s=n->style;
    if(!n->parent || view_has_transform(n) || view_has_filter(n) || view_has_backdrop(n) ||
       view_fixed(n) || n->sticky_slot ||
       s->values[CSS_OPACITY].data.number<1 || (s->animation_active&1))return true;
    if(s->values[CSS_CONTENT_VISIBILITY].keyword!=CSS_CONTENT_VISIBLE)return true;
    if(s->sparse){
        if(view_contains_contents(n) || view_has_mask(s) ||
           css_computed_keyword(s,CSS_ISOLATION,"isolate") ||
           !css_computed_keyword(s,CSS_MIX_BLEND_MODE,"normal") ||
           !css_computed_keyword(s,CSS_CLIP_PATH,"none"))return true;
    }
    if(s->aster.scroll_effect)return true;
    if(n->parent!=UINT32_MAX && v->nodes[n->parent].style && v->nodes[n->parent].style->aster.scroll_trailing)return true;
    if(view_aster_z_wrap(s))return true;
    return (positioned(n)||flex_item(v,i)) && !view_kw_is(s,CSS_Z_INDEX,0);
}
static double level(const AsterView *v,uint32_t i)
{
    const ViewNode *n=&v->nodes[i];
    return i && (positioned(n)||flex_item(v,i)) && !view_kw_is(n->style,CSS_Z_INDEX,0) ? n->style->values[CSS_Z_INDEX].data.number : 0;
}
static double item_order(const ViewNode *n)
{
    return !view_out_of_flow(n) ? n->style->values[CSS_ORDER].data.number : 0;
}
static bool child_later(const AsterView *v,uint32_t ai,uint32_t bi)
{
    double ao=item_order(&v->nodes[ai]),bo=item_order(&v->nodes[bi]);
    return ao!=bo ? ao>bo : ai>bi;
}
static void child_sift(const AsterView *v,uint32_t *order,size_t count,size_t root)
{
    while(root<count/2){size_t child=root*2+1;
        if(child+1<count && child_later(v,order[child+1],order[child]))++child;
        if(!child_later(v,order[child],order[root]))break;
        uint32_t swap=order[root];order[root]=order[child];order[child]=swap;root=child;}
}
static AsterStatus preorder(AsterView *v)
{
    bool any_reordered=false;
    for(uint32_t i=0;i<v->count;++i){
        v->nodes[i].paint_first=v->nodes[i].first;
        v->nodes[i].paint_next=v->nodes[i].next;
    }
    for(uint32_t p=0;p<v->count;++p){
        if(v->nodes[p].first==UINT32_MAX || !view_orders_items(&v->nodes[p]))continue;
        size_t count=0;double first_ord=0;bool varies=false;
        for(uint32_t c=v->nodes[p].first;c!=UINT32_MAX;c=v->nodes[c].next){
            double o=item_order(&v->nodes[c]);
            if(!count)first_ord=o;
            else if(o!=first_ord)varies=true;
            ++count;
        }
        if(!varies || count<2)continue;
        any_reordered=true;
        uint32_t stack_buf[64],*order=stack_buf;
        if(count>64){
            if(count>SIZE_MAX/sizeof(uint32_t))return ASTER_LIMIT;
            order=aster_allocate(v->owner,count*sizeof(*order));
            if(!order)return ASTER_NOMEM;
        }
        size_t k=0;
        for(uint32_t c=v->nodes[p].first;c!=UINT32_MAX;c=v->nodes[c].next)order[k++]=c;
        for(size_t i=count/2;i;--i)child_sift(v,order,count,i-1);
        for(size_t end=count;end>1;--end){uint32_t swap=order[0];order[0]=order[end-1];order[end-1]=swap;child_sift(v,order,end-1,0);}
        v->nodes[p].paint_first=order[0];
        for(size_t i=0;i+1<count;++i)v->nodes[order[i]].paint_next=order[i+1];
        v->nodes[order[count-1]].paint_next=UINT32_MAX;
        if(order!=stack_buf)aster_free(v->owner,order);
    }
    if(!any_reordered){
        for(uint32_t i=0;i<v->count;++i)v->nodes[i].paint_order=i;
        return ASTER_OK;
    }
    uint32_t rank=0,index=0;
    while(index!=UINT32_MAX){
        v->nodes[index].paint_order=rank++;
        if(v->nodes[index].paint_first!=UINT32_MAX){index=v->nodes[index].paint_first;continue;}
        while(index!=UINT32_MAX && v->nodes[index].paint_next==UINT32_MAX)index=v->nodes[index].parent;
        if(index!=UINT32_MAX)index=v->nodes[index].paint_next;
    }
    return ASTER_OK;
}
static AsterStatus add(AsterView *v,uint32_t node,uint32_t group,ViewPaintKind kind,unsigned phase,ViewParagraph *p)
{
    if(v->paint_count==v->paint_capacity){size_t next=v->paint_capacity ? v->paint_capacity*2 : 64;
        if(next<v->paint_capacity || next>UINT32_MAX || next>SIZE_MAX/sizeof(*v->paint_items))return ASTER_LIMIT;
        ViewPaintItem *items=aster_reallocate(v->owner,v->paint_items,next*sizeof(*items));if(!items)return ASTER_NOMEM;
        v->paint_items=items;v->paint_capacity=next;}
    v->paint_items[v->paint_count]=(ViewPaintItem){.paragraph=p,.node=node,.group=group,.serial=(uint32_t)v->paint_count,.kind=(uint8_t)kind,.phase=(uint8_t)phase};
    /* Style and geometry may be flushed twice before the next paint. Keep
     * a valid range even while the newly ordered scene awaits preflight. */
    if(kind==VIEW_PAINT_SCROLLBAR){
        if(node && view_hidden_by_opacity(v,node)){
            v->paint_items[v->paint_count].scrollbar_range[0]=-1;
            v->paint_items[v->paint_count].scrollbar_range[1]=-1;
        }else view_scrollbar_ranges(v,node,v->paint_items[v->paint_count].scrollbar_range);
    }
    ++v->paint_count;return ASTER_OK;
}
static bool item_later_in_group(const AsterView *v,const ViewPaintItem *a,const ViewPaintItem *b)
{
    if(a->phase!=b->phase)return a->phase>b->phase;
    if(a->phase==1 || a->phase==6){double az=level(v,a->node),bz=level(v,b->node);if(az!=bz)return az>bz;}
    uint32_t ao=v->nodes[a->node].paint_order,bo=v->nodes[b->node].paint_order;
    if(a->kind==VIEW_PAINT_SCROLLBAR)ao+=v->nodes[a->node].subtree_end-a->node-1;
    if(b->kind==VIEW_PAINT_SCROLLBAR)bo+=v->nodes[b->node].subtree_end-b->node-1;
    if(ao!=bo)return ao>bo;
    if(a->kind==VIEW_PAINT_SCROLLBAR && b->kind==VIEW_PAINT_SCROLLBAR && a->node!=b->node)return a->node<b->node;
    if(a->kind!=b->kind)return a->kind>b->kind;
    return a->serial>b->serial;
}
static void item_sift_slice(const AsterView *v,ViewPaintItem *items,size_t count,size_t root)
{
    while(root<count/2){size_t child=root*2+1;
        if(child+1<count && item_later_in_group(v,&items[child+1],&items[child]))++child;
        if(!item_later_in_group(v,&items[child],&items[root]))break;
        ViewPaintItem swap=items[root];items[root]=items[child];items[child]=swap;root=child;}
}
AsterStatus view_paint_order(AsterView *v)
{
    AsterStatus status=preorder(v);if(status!=ASTER_OK)return status;
    v->has_ellipsis=false;v->paint_count=0;v->nodes[0].paint_group=v->nodes[0].stack_context=0;
    for(uint32_t i=0;i<v->count;++i){v->nodes[i].paint_begin=v->nodes[i].paint_end=0;v->nodes[i].geometry_content=UINT32_MAX;v->nodes[i].text_run_first=UINT32_MAX;v->nodes[i].text_run_last=0;}
    status=add(v,0,0,VIEW_PAINT_SCROLLBAR,7,NULL);
    bool has_details=v->document->details_elements!=0;
    for(uint32_t i=1;i<v->count && status==ASTER_OK;++i){
        ViewNode *n=&v->nodes[i],*p=&v->nodes[n->parent];
        if(n->kind==VIEW_TEXT){
            n->stack_context=p->stack_context;
            n->paint_group=p->paint_group;
            continue;
        }
        if(has_details && dom_details_closed_content(n->node)){i=n->subtree_end-1;continue;}
        bool real=context(v,i);
        bool floating=view_floats(v,i);
        bool pos=positioned(n);
        bool aster_grp=view_aster_z_wrap(n->style);
        bool group=real || floating || pos || n->kind==VIEW_ATOMIC || flex_item(v,i) || aster_grp;
        n->stack_context=real ? i : p->stack_context;
        n->paint_group=group ? i : p->paint_group;
        if(group){double z=real ? level(v,i) : 0;
            unsigned phase=z<0 ? 1 : z>0 ? 6 : (real || pos) ? 5 : floating ? 3 : (n->kind==VIEW_ATOMIC || flex_item(v,i)) ? 4 : 2;
            if(n->parent==0 && (dom_modal(n->node) || dom_popover_open(n->node) || dom_fullscreen(n->node)))phase=9;
            status=add(v,i,real || pos ? p->stack_context : p->paint_group,VIEW_PAINT_GROUP,phase,NULL);}
        if(status==ASTER_OK)
            status=add(v,i,n->paint_group,VIEW_PAINT_BOX,group ? 0 : n->kind==VIEW_INLINE ? 4 : 2,NULL);
        if(status==ASTER_OK && view_bitmap_box(n))status=add(v,i,n->paint_group,VIEW_PAINT_IMAGE,4,NULL);
#if SVG_ENABLE
        if(status==ASTER_OK && view_svg(n))status=add(v,i,n->paint_group,VIEW_PAINT_SVG,4,NULL);
#endif
        if(status==ASTER_OK && n->control)status=add(v,i,n->paint_group,VIEW_PAINT_CONTROL,4,NULL);
        if(status==ASTER_OK && n->style->values[CSS_OUTLINE_STYLE].keyword!=0 && view_outline_width(n)>0)
            status=add(v,i,n->paint_group,VIEW_PAINT_OUTLINE,8,NULL);
        if(status==ASTER_OK && view_node_real(n) &&
           (n->style->values[CSS_OVERFLOW_X].keyword!=0 || n->style->values[CSS_OVERFLOW_Y].keyword!=0) &&
           (view_user_scrollable(v,i,0)||view_user_scrollable(v,i,1)))
            status=add(v,i,n->paint_group,VIEW_PAINT_SCROLLBAR,n->paint_group==i?7:5,NULL);
    }
    uint32_t serial=0;
    for(uint32_t i=0;i<v->count && status==ASTER_OK;++i){
        if(has_details && dom_details_closed_content(v->nodes[i].node)){i=v->nodes[i].subtree_end-1;continue;}
        for(ViewParagraph *p=v->nodes[i].paragraphs;p && status==ASTER_OK;p=p->next){
            if(serial==UINT32_MAX)return ASTER_LIMIT;
            for(size_t r=0;r<p->count && status==ASTER_OK;++r){uint32_t at=p->runs[r].node;ViewNode *n=&v->nodes[at];
                if(n->kind==VIEW_TEXT){
                    if(n->geometry_content!=serial){
                        n->geometry_content=serial;
                        n->text_run_first=n->text_run_last=(uint32_t)r;
                        status=add(v,at,n->paint_group,VIEW_PAINT_TEXT,4,p);
                    }else{
                        n->text_run_last=(uint32_t)r;
                    }
                }
            }
            if(status==ASTER_OK && v->nodes[i].style && v->nodes[i].style->values[CSS_TEXT_OVERFLOW].keyword==1 && view_clips(v,i,0)){
                v->has_ellipsis=true;
                status=add(v,i,v->nodes[i].paint_group,VIEW_PAINT_ELLIPSIS,4,p);
            }
            ++serial;
        }
    }
    if(status!=ASTER_OK)return status;
    if(v->paint_count>1){
        ViewPaintItem stack_tmp[64],*tmp=stack_tmp;
        if(v->paint_count>64){
            tmp=aster_allocate(v->owner,v->paint_count*sizeof(*tmp));
            if(!tmp)return ASTER_NOMEM;
        }
        for(size_t i=0;i<v->paint_count;++i)++v->nodes[v->paint_items[i].group].paint_end;
        uint32_t off=0;
        for(uint32_t g=0;g<v->count;++g){
            uint32_t cnt=v->nodes[g].paint_end;
            v->nodes[g].paint_begin=off;
            v->nodes[g].paint_end=off;
            off+=cnt;
        }
        for(size_t i=0;i<v->paint_count;++i){
            uint32_t g=v->paint_items[i].group;
            tmp[v->nodes[g].paint_end++]=v->paint_items[i];
        }
        memcpy(v->paint_items,tmp,v->paint_count*sizeof(*tmp));
        if(tmp!=stack_tmp)aster_free(v->owner,tmp);
        for(uint32_t g=0;g<v->count;++g){
            uint32_t begin=v->nodes[g].paint_begin,end=v->nodes[g].paint_end;
            size_t cnt=end-begin;
            if(cnt<2)continue;
            ViewPaintItem *slice=v->paint_items+begin;
            if(cnt<=32){
                for(size_t i=1;i<cnt;++i){
                    ViewPaintItem key=slice[i];
                    size_t j=i;
                    while(j>0 && item_later_in_group(v,&slice[j-1],&key)){slice[j]=slice[j-1];--j;}
                    slice[j]=key;
                }
            }else{
                for(size_t i=cnt/2;i;--i)item_sift_slice(v,slice,cnt,i-1);
                for(size_t e=cnt;e>1;--e){
                    ViewPaintItem swap=slice[0];slice[0]=slice[e-1];slice[e-1]=swap;
                    item_sift_slice(v,slice,e-1,0);
                }
            }
        }
    }else if(v->paint_count==1){
        uint32_t group=v->paint_items[0].group;
        v->nodes[group].paint_begin=0;
        v->nodes[group].paint_end=1;
    }
    return ASTER_OK;
}
