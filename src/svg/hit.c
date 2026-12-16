/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "../view/view_internal.h"
#include "scene.h"
#include "element.h"
#include "../graphics/gfx_internal.h"
#include "../graphics/path_hit.h"
#include <math.h>
extern void view_svg_draws_free(AsterView *);
void view_svg_paint_clear(AsterView *v)
{
    view_svg_draws_free(v);
    if(v->svg_scene)for(size_t i=0;i<v->svg_scene->count;++i)v->svg_scene->nodes[i].draw=NULL;
}
void view_svg_hit_reset(AsterView *v)
{if(v->svg_scene)for(size_t i=0;i<v->svg_scene->count;++i)v->svg_scene->nodes[i].hit_seen=false;}
bool view_svg_focusable(const AsterView *v,const AsterNode *node)
{
    const SvgScene *s=v->svg_scene;if(!s)return false;
    for(size_t i=0;i<s->count;++i)if(s->nodes[i].node==node && !s->nodes[i].instance_host){
        if(!s->nodes[i].hit.visible)return false;
        for(uint32_t p=(uint32_t)i;p!=UINT32_MAX;p=s->nodes[p].parent)if(!s->nodes[p].viewport_active)return false;
        return true;
    }
    return false;
}
bool view_svg_offset(const AsterView *v,const AsterNode *node,double *x,double *y)
{
    /* Mouse offset coordinates use the outer SVG's CSS padding edge, not the
     * target shape's user-space/viewBox coordinates (verified in Blink). */
    for(const AsterNode *p=node;p && p->ns==ASTER_NS_SVG;p=p->parent)if(svg_outer(p)){
        for(uint32_t i=1;i<v->count;++i)if(v->nodes[i].node==p && view_node_real(&v->nodes[i])){
            if(!view_local_point(v,i,x,y))return false;
            *x-=v->nodes[i].x+v->nodes[i].box.border[VIEW_LEFT];
            *y-=v->nodes[i].y+v->nodes[i].box.border[VIEW_TOP];return true;
        }
        break;
    }
    return false;
}
static bool inert(const AsterNode *node)
{
    for(;node;node=node->parent?node->parent:dom_shadow_host(node)){bool present=false;if(node->ns==ASTER_NS_HTML)aster_node_attribute(node,"inert",&present);if(present)return true;}
    return false;
}
static bool local(SvgMatrix m,double x,double y,double *px,double *py)
{
    double det=m.a*m.d-m.b*m.c;if(!det || !isfinite(det))return false;
    x-=m.e;y-=m.f;*px=(m.d*x-m.c*y)/det;*py=(m.a*y-m.b*x)/det;
    return isfinite(*px) && isfinite(*py);
}
AsterStatus view_svg_box_hit(AsterView *v,uint32_t index,double x,double y,bool *out)
{
    *out=true;const SvgScene *scene=v->svg_scene;if(!scene)return ASTER_OK;
    const ViewNode *outer=&v->nodes[index];
    if(css_computed_keyword(outer->style,CSS_CLIP_PATH,"none"))return ASTER_OK;
    if(v->paint_dirty){AsterStatus status=view_prepare_paint(v);if(status!=ASTER_OK)return status;}
    for(size_t i=0;i<scene->count;++i){const SvgSceneNode *root=&scene->nodes[i];
        if(root->view_index!=index || root->parent!=UINT32_MAX)continue;
        if(!root->draw){
            AsterStatus status=view_prepare_paint(v);if(status!=ASTER_OK)return status;
            if(!root->draw)return ASTER_OK;
        }
        if(!root->draw->clip_region)continue;
        if(!view_local_point(v,index,&x,&y)){*out=false;return ASTER_OK;}
        x-=outer->x+outer->box.border[VIEW_LEFT]+outer->box.padding[VIEW_LEFT];
        y-=outer->y+outer->box.border[VIEW_TOP]+outer->box.padding[VIEW_TOP];
        double px,py;if(!local(root->physical,x,y,&px,&py)){*out=false;return ASTER_OK;}
        /* The root's explicit clipPath clips its CSS hit box as well. Its
         * viewport overflow clip does not remove the root's border/padding. */
        return aster_clip_contains(root->draw->clip_region,px,py,1e-5,out);
    }
    return ASTER_OK;
}
static AsterStatus shape_hit(const SvgSceneNode *node,double x,double y,size_t *work,bool *out)
{
    *out=false;SvgHitStyle s=node->hit;unsigned policy=s.policy;
    if(policy==SVG_POINTER_NONE)return ASTER_OK;
    if((policy==SVG_POINTER_AUTO || (policy>=SVG_POINTER_VISIBLE_PAINTED && policy<=SVG_POINTER_VISIBLE)) && !s.visible)return ASTER_OK;
    if(policy==SVG_POINTER_BOX){SvgBounds b=node->bounds;
        if(svg_element(node->node,"use")){b.x-=node->use_x;b.y-=node->use_y;}
        *out=b.valid && b.width>0 && b.height>0 && x>=b.x && y>=b.y && x<=b.x+b.width && y<=b.y+b.height;return ASTER_OK;}
    bool fill=policy!=SVG_POINTER_STROKE && policy!=SVG_POINTER_VISIBLE_STROKE;
    bool stroke=policy!=SVG_POINTER_FILL && policy!=SVG_POINTER_VISIBLE_FILL;
    if(policy==SVG_POINTER_AUTO || policy==SVG_POINTER_PAINTED || policy==SVG_POINTER_VISIBLE_PAINTED){fill&=s.fill;stroke&=s.stroke;}
    if((!fill && !stroke) || !node->geometry.count)return ASTER_OK;
    AsterPathStyle style={.rule=(AsterFillRule)s.rule,.cap=(AsterLineCap)s.cap,.join=(AsterLineJoin)s.join,
        .stroke_width=stroke?s.width:0,.miter_limit=s.miter};bool f=false,t=false;
    AsterStatus status=aster_path_geometry_hit_bounded(node->geometry.commands,node->geometry.count,&style,x,y,1e-5,work,&f,&t);
    if(status==ASTER_OK)*out=(fill && f)||(stroke && t);return status;
}
AsterStatus view_svg_hit(AsterView *v,uint32_t index,double x,double y,AsterHitVisitor visit,void *context)
{
    SvgScene *scene=v->svg_scene;if(!scene || inert(v->nodes[index].node))return ASTER_OK;
    if(!view_local_point(v,index,&x,&y))return ASTER_OK;
    const ViewNode *outer=&v->nodes[index];x-=outer->x+outer->box.border[VIEW_LEFT]+outer->box.padding[VIEW_LEFT];
    y-=outer->y+outer->box.border[VIEW_TOP]+outer->box.padding[VIEW_TOP];
    uint32_t root=UINT32_MAX;
    for(size_t i=0;i<scene->count;++i)if(scene->nodes[i].parent==UINT32_MAX && scene->nodes[i].view_index==index){root=(uint32_t)i;break;}
    if(root==UINT32_MAX)return ASTER_OK;
    size_t work=1048576;
    for(uint32_t i=scene->nodes[root].end;i>root+1 && !v->owner->closed;){
        SvgSceneNode *node=&scene->nodes[--i];
        if(!v->paint_dirty && scene->nodes[root].draw && !node->draw)continue;
        uint32_t target=i;bool active=true;
        for(uint32_t p=i;p!=UINT32_MAX;p=scene->nodes[p].parent){
            if(!work)return ASTER_LIMIT;--work;const SvgSceneNode *parent=&scene->nodes[p];
            if(!parent->viewport_active){active=false;break;}
            bool disabled=false;if(parent->node->ns==ASTER_NS_HTML)aster_node_attribute(parent->node,"inert",&disabled);if(disabled){active=false;break;}
            if(node->instance_host==parent->node)target=p;
        }
        if(!active || scene->nodes[target].hit_seen)continue;
        double px,py;if(!local(node->physical,x,y,&px,&py))continue;
        bool hit=false;AsterStatus status=shape_hit(node,px,py,&work,&hit);if(status!=ASTER_OK)return status;
        if(!hit)continue;
        if(!node->draw || v->paint_dirty){
            status=view_prepare_paint(v);if(status!=ASTER_OK)return status;
            if(!node->draw)continue;
            status=shape_hit(node,px,py,&work,&hit);if(status!=ASTER_OK)return status;
            if(!hit)continue;
        }
        status=aster_draw_clips_contains(node->draw,px,py,1e-5,&work,&hit);if(status!=ASTER_OK)return status;
        if(!hit)continue;
        scene->nodes[target].hit_seen=true;
        if(!visit(context,scene->nodes[target].node))break;
    }
    return ASTER_OK;
}
