/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "../view/view_internal.h"
#include "../graphics/gfx_internal.h"
#include "render.h"
#include "element.h"
#include "viewport.h"
#include "query.h"
#include <math.h>
static AsterStatus reference(void *context,AsterNode *node,double width,double height)
{
    AsterView *v=context;
    css_document_style_reference(v->styles,node,width,height);return ASTER_OK;
}
struct ViewSvgDraw {
    struct ViewSvgDraw *next;
    AsterDrawNode *group;
    uint32_t node;
    AsterColor color;
    bool dirty;
};

static void mark_svg_draw_dirty(AsterView *v, uint32_t idx)
{
    for (struct ViewSvgDraw *r = v->svg_draws; r; r = r->next) {
        if (r->node == idx) r->dirty = true;
    }
}

void view_svg_clear(AsterView *v)
{
    v->svg_dirty=v->svg_dirty_all=false;
    if(v->svg_scene){svg_scene_free(v->svg_scene);aster_free(v->owner,v->svg_scene);v->svg_scene=NULL;}
}
void view_svg_changed(AsterView *v,AsterNode *node)
{
    if(!v->has_svg)return;
    bool referenced=false;
    for(AsterNode *p=node;p && p->ns==ASTER_NS_SVG;p=p->parent){
        if(aster_node_attribute(p,"id",NULL).length || svg_definition(p))referenced=true;
        if(p->view_slot){
            v->nodes[p->view_slot-1].svg_dirty=true;
            v->svg_dirty=true;v->svg_dirty_all|=referenced;
            if(!referenced){view_damage_box(v,p->view_slot-1);return;}
            /* A fragment identifier may be used by a different SVG viewport. */
            for(size_t i=1;i<v->count;++i)if(view_svg(v->nodes+i))view_damage_box(v,(uint32_t)i);
            return;
        }
    }
    v->svg_dirty=v->svg_dirty_all=true;
    view_damage_reason(v,"svg");
}
AsterStatus view_svg_layout(AsterView *v)
{
    v->svg_dirty_all=true;
    return view_svg_update(v);
}
AsterStatus view_svg_update(AsterView *v)
{
    if(!v->svg_scene){v->svg_scene=aster_allocate(v->owner,sizeof(*v->svg_scene));if(!v->svg_scene)return ASTER_NOMEM;
        *v->svg_scene=(SvgScene){.owner=v->owner};}
    SvgScene *scene=v->svg_scene;
    if(v->svg_dirty_all)svg_scene_reset(scene);
    else {
        /* Each embedded SVG occupies a contiguous preorder range. Compact
         * unaffected ranges and rebase their links before appending updates. */
        size_t write=0;
        for(size_t read=0;read<scene->count;){
            SvgSceneNode *root=&scene->nodes[read];
            size_t end=root->end;
            if(v->nodes[root->view_index].svg_dirty){
                for(size_t i=read;i<end;++i){svg_geometry_free(&scene->nodes[i].geometry);aster_node_release(scene->nodes[i].node);}
            }else{
                uint32_t delta=(uint32_t)(read-write);
                for(size_t i=read;i<end;++i){
                    SvgSceneNode n=scene->nodes[i];
                    if(n.parent!=UINT32_MAX)n.parent-=delta;
                    n.end-=delta;scene->nodes[write++]=n;
                }
            }
            read=end;
        }
        scene->count=write;
    }
    for(size_t i=1;i<v->count;++i){ViewNode *n=&v->nodes[i];if(!view_svg(n) || !n->laid_out)continue;
        if(!v->svg_dirty_all && !n->svg_dirty)continue;
        n->svg_dirty=false;++v->svg_measurements;
        mark_svg_draw_dirty(v,(uint32_t)i);
        AsterStatus status=svg_scene_measure(v->svg_scene,(uint32_t)i,v->styles,n->node,n->box.content_width,n->box.content_height,v->width,v->height,reference,v);
        if(status!=ASTER_OK){svg_scene_reset(scene);v->svg_dirty_all=v->svg_dirty=true;return status;}
    }
    v->svg_dirty=v->svg_dirty_all=false;
    return ASTER_OK;
}
bool view_svg_used_value(const AsterView *v,const AsterNode *node,unsigned property,double *out)
{
    if(property!=CSS_RESOLVED_REFERENCE_WIDTH && property!=CSS_RESOLVED_REFERENCE_HEIGHT)return false;
    if(!v->svg_scene)return false;
    for(size_t i=0;i<v->svg_scene->count;++i){const SvgSceneNode *n=&v->svg_scene->nodes[i];
        if(n->node==node && n->parent!=UINT32_MAX && !n->instance_host){
            *out=property==CSS_RESOLVED_REFERENCE_WIDTH?n->reference_width:n->reference_height;return true;}
    }
    return false;
}
static CssAffine screen_matrix(const AsterView *v,uint32_t index,SvgMatrix m)
{
    const ViewNode *outer=&v->nodes[index];
    m.e+=outer->x+outer->box.border[VIEW_LEFT]+outer->box.padding[VIEW_LEFT];
    m.f+=outer->y+outer->box.border[VIEW_TOP]+outer->box.padding[VIEW_TOP];
    return css_affine_multiply(view_client_matrix(v,index),(CssAffine){m.a,m.b,m.c,m.d,m.e,m.f});
}
bool view_svg_node_rect(const AsterView *v,const AsterNode *node,AsterRect *out)
{
    if(!v->svg_scene)return false;
    for(size_t i=0;i<v->svg_scene->count;++i){const SvgSceneNode *n=&v->svg_scene->nodes[i];
        if(n->node!=node || n->instance_host || n->parent==UINT32_MAX)continue;
        CssAffine matrix=screen_matrix(v,n->view_index,svg_scene_query_matrix(n));
        AsterRect local={n->bounds.x,n->bounds.y,n->bounds.width,n->bounds.height};
        /* An unresolved use has an empty object bbox, but its CSS client rect
         * still locates the translated instance origin. */
        if(!n->bounds.valid){local.x=n->use_x;local.y=n->use_y;}
        *out=view_matrix_rect(matrix,local);return true;
    }
    return false;
}
static bool viewport_size(void *context,const AsterNode *node,SvgViewport *out)
{
    const AsterView *v=context;
    for(size_t i=1;i<v->count;++i)if(v->nodes[i].node==node && v->nodes[i].laid_out){
        *out=(SvgViewport){v->nodes[i].box.content_width,v->nodes[i].box.content_height};return true;}
    return false;
}
AsterStatus view_svg_bbox(void *opaque,AsterNode *node,double out[4])
{
    AsterView *v=opaque;memset(out,0,4*sizeof(*out));
    if(!node || node->document!=v->document)return ASTER_INVALID;
    AsterStatus status=aster_view_update(v);if(status!=ASTER_OK)return status;
    SvgBounds bounds={0};bool found=false;
    if(v->svg_scene)for(size_t i=0;i<v->svg_scene->count;++i){const SvgSceneNode *entry=&v->svg_scene->nodes[i];
        if(entry->node==node && !entry->instance_host){bounds=entry->bounds;found=true;break;}}
    if(!found){Aster *owner=v->owner;v->busy=true;++owner->callback_depth;
        status=svg_object_bounds(v->styles,node,v->width,v->height,viewport_size,v,&bounds);
        v->busy=false;--owner->callback_depth;if(owner->closed){aster_close(owner);return ASTER_CLOSED;}
    }
    if(status==ASTER_OK && bounds.valid){out[0]=bounds.x;out[1]=bounds.y;out[2]=bounds.width;out[3]=bounds.height;}
    return status;
}
static uint32_t scene_node(const AsterView *v,const AsterNode *node)
{
    if(v->svg_scene)for(size_t i=0;i<v->svg_scene->count;++i){const SvgSceneNode *entry=&v->svg_scene->nodes[i];
        if(entry->node==node && !entry->instance_host)return (uint32_t)i;}
    return UINT32_MAX;
}
static AsterStatus node_matrix(AsterView *v,AsterNode *node,bool screen,SvgMatrix *out)
{
    SvgMatrix accumulated=SVG_IDENTITY;size_t work=0;unsigned depth=0;
    uint32_t index=scene_node(v,node);
    for(AsterNode *current=node;current && current->ns==ASTER_NS_SVG;current=current->parent){
        if(++depth>128)return ASTER_LIMIT;
        SvgMatrix local=SVG_IDENTITY,viewport=SVG_IDENTITY;uint32_t parent=UINT32_MAX;
        if(index==UINT32_MAX)index=scene_node(v,current);
        if(index!=UINT32_MAX){const SvgSceneNode *entry=&v->svg_scene->nodes[index];
            local=svg_scene_local_matrix(entry);viewport=entry->viewport;parent=entry->parent;
        }else{
            SvgObjectGeometry geometry;AsterStatus status=svg_object_geometry(v->styles,current,v->width,v->height,viewport_size,v,&work,&geometry);
            if(status!=ASTER_OK)return status;local=geometry.local;viewport=geometry.viewport;
        }
        bool outer=svg_outer(current);
        /* The outer SVG's CSS box transform belongs to the embedding plane.
         * CTM stops inside that plane, matching both engines; screen queries
         * include it exactly once through the same helper as client rects. */
        accumulated=svg_matrix_multiply(outer?viewport:local,accumulated);
        if(outer){
            if(screen){bool found=false;
                for(size_t i=1;i<v->count;++i)if(v->nodes[i].node==current && view_node_real(&v->nodes[i]) && v->nodes[i].laid_out){
                    CssAffine m=screen_matrix(v,(uint32_t)i,accumulated);accumulated=(SvgMatrix){m.a,m.b,m.c,m.d,m.e,m.f};found=true;break;}
                if(!found)return ASTER_NOT_FOUND; /* No resolved embedding box. */
            }
            *out=accumulated;return ASTER_OK;
        }
        if(!screen && current!=node && (svg_element(current,"svg") || svg_element(current,"symbol"))){*out=accumulated;return ASTER_OK;}
        index=parent;
    }
    return ASTER_NOT_FOUND;
}
static AsterStatus node_point(AsterView *v,AsterNode *node,double x,double y,bool stroke,bool *out)
{
    uint32_t index=scene_node(v,node);
    const SvgGeometry *cached=index==UINT32_MAX?NULL:&v->svg_scene->nodes[index].geometry;
    return svg_point_query(v->styles,node,v->width,v->height,viewport_size,v,cached,x,y,stroke,out);
}
AsterStatus view_svg_query(void *opaque,AsterNode *node,unsigned operation,double out[6])
{
    if(operation==0)return view_svg_bbox(opaque,node,out);
    AsterView *v=opaque;double x=operation>=3?out[0]:0,y=operation>=3?out[1]:0;memset(out,0,6*sizeof(*out));
    if(operation>4 || !node || node->document!=v->document)return ASTER_INVALID;
    AsterStatus status=aster_view_update(v);if(status!=ASTER_OK)return status;
    if(operation<3 && !svg_query_connected(node))return ASTER_NOT_FOUND;
    Aster *owner=v->owner;v->busy=true;++owner->callback_depth;SvgMatrix matrix;
    if(operation>=3){bool hit=false;status=node_point(v,node,x,y,operation==4,&hit);out[0]=hit;}
    else status=node_matrix(v,node,operation==2,&matrix);
    v->busy=false;--owner->callback_depth;if(owner->closed){aster_close(owner);return ASTER_CLOSED;}
    if(status==ASTER_OK && operation<3){const double values[]={matrix.a,matrix.b,matrix.c,matrix.d,matrix.e,matrix.f};
        for(unsigned i=0;i<6;++i){if(!isfinite(values[i]))return ASTER_LIMIT;out[i]=values[i];}}
    return status;
}
void view_svg_draws_free(AsterView *v)
{
    while (v->svg_draws) {
        struct ViewSvgDraw *next = v->svg_draws->next;
        aster_free(v->owner, v->svg_draws);
        v->svg_draws = next;
    }
}

AsterStatus view_svg_paint(AsterView *v,ViewNode *n,AsterDrawNode *parent)
{
    if(n->box.content_width<=0 || n->box.content_height<=0)return ASTER_OK;
    AsterDrawNode *group=NULL;AsterStatus status=aster_draw_group(v->graphics,&group);
    if(status==ASTER_OK){group->cache_subtree=true;status=aster_draw_append(parent,group);}
    if(status!=ASTER_OK){if(group)aster_draw_destroy_detached(group);return status;}
    status=aster_draw_transform(group,(AsterTransform){1,0,0,1,
        (float)(n->x+n->box.border[VIEW_LEFT]+n->box.padding[VIEW_LEFT]),(float)(n->y+n->box.border[VIEW_TOP]+n->box.padding[VIEW_TOP])});
    if(status!=ASTER_OK)return status;
    if(!v->filter_root && !v->layer_root && group->graphics==v->graphics){
        struct ViewSvgDraw *rec=aster_allocate(v->owner,sizeof(*rec));
        if(rec){
            *rec=(struct ViewSvgDraw){.next=v->svg_draws,.group=group,.node=(uint32_t)(n-v->nodes),
                .color=view_paint_color(n->style,CSS_COLOR),.dirty=false};
            v->svg_draws=rec;
        }
    }
    if(v->svg_scene)for(size_t i=0;i<v->svg_scene->count;++i){const SvgSceneNode *entry=&v->svg_scene->nodes[i];
        if(entry->parent==UINT32_MAX && entry->node==n->node)return svg_scene_render(v->svg_scene,(uint32_t)i,v->graphics,v->styles,
            n->box.content_width,n->box.content_height,v->width,v->height,group,viewport_size,v);}
    /* Lazily measure a laid-out SVG whose initial measurement was deferred (e.g. offscreen card). */
    if(n->laid_out && n->node){
        if(!v->svg_scene){
            v->svg_scene=aster_allocate(v->owner,sizeof(*v->svg_scene));
            if(!v->svg_scene)return ASTER_NOMEM;
            *v->svg_scene=(SvgScene){.owner=v->owner};
        }
        uint32_t idx=(uint32_t)(n-v->nodes);
        uint32_t start=(uint32_t)v->svg_scene->count;
        status=svg_scene_measure(v->svg_scene,idx,v->styles,n->node,n->box.content_width,n->box.content_height,v->width,v->height,reference,v);
        if(status!=ASTER_OK)return status;
        n->svg_dirty=false;++v->svg_measurements;
        if(start<v->svg_scene->count && v->svg_scene->nodes[start].parent==UINT32_MAX && v->svg_scene->nodes[start].node==n->node)
            return svg_scene_render(v->svg_scene,start,v->graphics,v->styles,
                n->box.content_width,n->box.content_height,v->width,v->height,group,viewport_size,v);
    }
    return ASTER_INVALID;
}

void view_svg_remap_nodes(AsterView *v,uint32_t pos,int32_t delta)
{
    for(struct ViewSvgDraw *r=v->svg_draws;r;r=r->next)if(r->node>=pos)r->node=(uint32_t)((int32_t)r->node+delta);
    if(v->svg_scene){
        for(size_t i=0;i<v->svg_scene->count;++i){
            if(v->svg_scene->nodes[i].view_index>=pos)
                v->svg_scene->nodes[i].view_index=(uint32_t)((int32_t)v->svg_scene->nodes[i].view_index+delta);
        }
    }
}
void view_svg_remove_range(AsterView *v,uint32_t first,uint32_t end)
{
    bool removed_svg=false,remaining_svg=false;
    for(size_t i=1;i<v->count;++i){
        if(!view_svg(&v->nodes[i]))continue;
        if(i>=first && i<end)removed_svg=true;
        else remaining_svg=true;
    }
    view_svg_unlink_range(v,first,end);
    if(v->svg_scene && v->svg_scene->count){
        SvgScene *scene=v->svg_scene;
        size_t write=0;
        for(size_t read=0;read<scene->count;){
            SvgSceneNode *root=&scene->nodes[read];
            size_t se=root->end;
            if(root->view_index>=first && root->view_index<end){
                removed_svg=true;
                for(size_t i=read;i<se;++i){
                    svg_geometry_free(&scene->nodes[i].geometry);
                    aster_node_release(scene->nodes[i].node);
                }
            }else{
                uint32_t delta=(uint32_t)(read-write);
                for(size_t i=read;i<se;++i){
                    SvgSceneNode n=scene->nodes[i];
                    if(n.parent!=UINT32_MAX)n.parent-=delta;
                    n.end-=delta;
                    scene->nodes[write++]=n;
                }
            }
            read=se;
        }
        scene->count=write;
    }
    if(removed_svg && remaining_svg){
        v->svg_dirty=v->svg_dirty_all=true;
        for(size_t i=1;i<v->count;++i){
            if((i<first || i>=end) && view_svg(&v->nodes[i]))view_damage_box(v,(uint32_t)i);
        }
    }else if(!remaining_svg && (!v->svg_scene || !v->svg_scene->count)){
        view_svg_clear(v);
        v->has_svg=false;
    }
}
void view_svg_unlink_range(AsterView *v,uint32_t first,uint32_t end)
{
    struct ViewSvgDraw **link=&v->svg_draws;
    while(*link){
        struct ViewSvgDraw *r=*link;
        if(r->node>=first && r->node<end){
            if(v->svg_scene && r->node<v->count){
                AsterNode *dom=v->nodes[r->node].node;
                for(size_t i=0;i<v->svg_scene->count;++i){
                    if(v->svg_scene->nodes[i].parent==UINT32_MAX && v->svg_scene->nodes[i].node==dom){
                        size_t se=v->svg_scene->nodes[i].end;
                        for(size_t k=i;k<se;++k)v->svg_scene->nodes[k].draw=NULL;
                        break;
                    }
                }
            }
            *link=r->next;
            aster_free(v->owner,r);
        }else link=&r->next;
    }
}

static bool svg_box_intersects_clip(AsterRect a, AsterRect b)
{
    return a.x + a.width + 1 >= b.x && a.x - 1 <= b.x + b.width &&
           a.y + a.height + 1 >= b.y && a.y - 1 <= b.y + b.height;
}

bool view_svg_has_color_motion(const AsterView *v)
{
    for (const struct ViewSvgDraw *rec = v->svg_draws; rec; rec = rec->next) {
        if (rec->node >= v->count) continue;
        const ViewNode *n = &v->nodes[rec->node];
        if (!n->style) continue;
        if (n->style->animation_active & CSS_MOTION_COLOR_MASK) return true;
        AsterColor cur = view_paint_color(n->style, CSS_COLOR);
        if (memcmp(&cur, &rec->color, sizeof(cur)) != 0) return true;
    }
    for (size_t i = 1; i < v->count; ++i) {
        const ViewNode *n = &v->nodes[i];
        if (view_svg(n) && n->style && (n->style->animation_active & CSS_MOTION_COLOR_MASK)) return true;
    }
    return false;
}

bool view_svg_subtree_drawn(const AsterView *v, uint32_t first, uint32_t end)
{
    for (const struct ViewSvgDraw *rec = v->svg_draws; rec; rec = rec->next) {
        if (rec->node >= first && rec->node < end && rec->group &&
            aster_node_local_bounds(rec->group).valid) {
            return true;
        }
    }
    return false;
}

bool view_svg_repaint_in_place(AsterView *v, AsterStatus *out_status)
{
    *out_status = ASTER_OK;
    if (!v->svg_scene || v->svg_dirty_all) return false;
    for (size_t idx = 1; idx < v->count; ++idx) {
        ViewNode *n = &v->nodes[idx];
        if (!view_svg(n) || !n->laid_out) continue;
        struct ViewSvgDraw *rec = v->svg_draws;
        while (rec && rec->node != (uint32_t)idx) rec = rec->next;
        AsterColor cur_color = n->style ? view_paint_color(n->style, CSS_COLOR) : (AsterColor){0};
        bool color_changed = rec && n->style && memcmp(&cur_color, &rec->color, sizeof(cur_color)) != 0;
        bool need = n->svg_dirty || (rec && rec->dirty) || color_changed ||
                    (n->style && (n->style->animation_active & CSS_MOTION_COLOR_MASK));
        if (!need) continue;
        if (!rec) {
            if (view_hidden_by_opacity(v, (uint32_t)idx)) {
                n->svg_dirty = false;
                continue;
            }
            AsterRect clip;
            if (view_clips(v, (uint32_t)idx, 0) && view_clips(v, (uint32_t)idx, 1) &&
                view_paint_visible_clip(v, (uint32_t)idx, true, &clip)) {
                AsterRect box = {
                    n->x + n->box.border[VIEW_LEFT] + n->box.padding[VIEW_LEFT],
                    n->y + n->box.border[VIEW_TOP] + n->box.padding[VIEW_TOP],
                    n->box.content_width, n->box.content_height
                };
                if (!svg_box_intersects_clip(box, clip)) {
                    n->svg_dirty = false;
                    continue;
                }
            }
            return false;
        }
        if (!rec->group || rec->group->graphics != v->graphics) return false;
        size_t scene_root = SIZE_MAX;
        for (size_t i = 0; i < v->svg_scene->count; ++i) {
            const SvgSceneNode *entry = &v->svg_scene->nodes[i];
            if (entry->parent == UINT32_MAX && entry->node == n->node) { scene_root = i; break; }
        }
        if (scene_root == SIZE_MAX) return false;
        size_t end = v->svg_scene->nodes[scene_root].end;
        for (size_t i = scene_root; i < end; ++i) v->svg_scene->nodes[i].draw = NULL;
        bool prev_topo = v->graphics->topology_changed;
        aster_draw_clear_children(rec->group);
        AsterStatus st = svg_scene_render(v->svg_scene, (uint32_t)scene_root, v->graphics, v->styles,
            n->box.content_width, n->box.content_height, v->width, v->height, rec->group, viewport_size, v);
        /* For stateless walkers (Cairo, Roman), in-place SVG child replacement only
         * invalidates any backing that actually contains rec->group (via rec->group->revision);
         * avoid discarding unrelated ViewGroupBackings via global topology_changed. */
        if (v->graphics->backend == ASTER_CAIRO || v->graphics->backend == ASTER_ROMAN) {
            v->graphics->topology_changed = prev_topo;
            ++rec->group->revision;
        }
        if (st != ASTER_OK) {
            aster_draw_clear_children(rec->group);
            for (size_t i = scene_root; i < end; ++i) v->svg_scene->nodes[i].draw = NULL;
            *out_status = st;
            return true;
        }
        n->svg_dirty = false;
        rec->dirty = false;
        rec->color = cur_color;
        view_damage_box(v, (uint32_t)idx);
    }
    v->svg_dirty = false;
    return true;
}
