/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "view_internal.h"
#include "../css/sparse_style.h"
#include <math.h>
bool view_has_transform(const ViewNode *n)
{ return n->style && n->kind!=VIEW_INLINE && n->kind!=VIEW_TEXT && (!css_computed_keyword(n->style,CSS_TRANSFORM,"none") || !css_computed_keyword(n->style,CSS_TRANSLATE,"none") || !css_computed_keyword(n->style,CSS_ROTATE,"none") || !css_computed_keyword(n->style,CSS_SCALE,"none")); }
bool view_viewport_fixed(const AsterView *v,uint32_t i)
{ return view_fixed(&v->nodes[i]) && !v->nodes[i].positioning_parent; }
AsterRect view_transform_reference(const ViewNode *n)
{
    bool content=css_computed_keyword(n->style,CSS_TRANSFORM_BOX,"content-box") || css_computed_keyword(n->style,CSS_TRANSFORM_BOX,"fill-box");
    if(content)return (AsterRect){n->x+n->box.border[VIEW_LEFT]+n->box.padding[VIEW_LEFT],n->y+n->box.border[VIEW_TOP]+n->box.padding[VIEW_TOP],n->box.content_width,n->box.content_height};
    return (AsterRect){n->x,n->y,view_box_border_width(&n->box),view_box_border_height(&n->box)};
}
AsterStatus view_transforms(AsterView *v,bool sampled_only)
{
    bool local=sampled_only && !v->damage_all;
    for(size_t i=1;i<v->count;++i){ViewNode *n=&v->nodes[i];
        if(local && !n->moved_damage)continue;
        if(!view_has_transform(n)){
            aster_free(v->owner,n->transform);n->transform=NULL;continue;
        }
        bool retained=n->transform!=NULL;
        if(!retained){n->transform=aster_allocate(v->owner,sizeof(*n->transform));if(!n->transform)return ASTER_NOMEM;}
        AsterRect reference=view_transform_reference(n);double origin[3];
        if(!n->owned_style && n->kind!=VIEW_TEXT)css_document_pseudo_reference(v->styles,n->node,n->pseudo,reference.width,reference.height);
        css_transform_origin(n->style->values[CSS_TRANSFORM_ORIGIN].data.transform,reference.width,reference.height,origin);
        CssAffine m=css_transform_matrix(n->style->values[CSS_TRANSFORM].data.transform,reference.width,reference.height);
        CssAffine scale=css_transform_matrix(n->style->values[CSS_SCALE].data.transform,reference.width,reference.height);
        CssAffine rotate=css_transform_matrix(n->style->values[CSS_ROTATE].data.transform,reference.width,reference.height);
        CssAffine translate=css_transform_matrix(n->style->values[CSS_TRANSLATE].data.transform,reference.width,reference.height);
        m=css_affine_multiply(scale,m);
        m=css_affine_multiply(rotate,m);
        m=css_affine_multiply(translate,m);
        double x=reference.x+origin[0],y=reference.y+origin[1];m.e+=x-m.a*x-m.c*y;m.f+=y-m.b*x-m.d*y;
        if(retained){
            CssAffine old=*n->transform;
            bool linear=old.a!=m.a || old.b!=m.b || old.c!=m.c || old.d!=m.d;
            if((linear && n->linear_clip_dependent) ||
               (n->clip_dependent && (linear || old.e!=m.e || old.f!=m.f)))v->paint_dirty=true;
        }
        *n->transform=m;
    }
    /* Descendant screen bounds depend on all ancestor matrices. */
    for(size_t i=1;i<v->count;++i)if(v->nodes[i].moved_damage){
        v->nodes[i].moved_damage=false;
        view_damage_box(v,(uint32_t)i);
    }
    return ASTER_OK;
}
AsterRect view_matrix_rect(CssAffine m,AsterRect r)
{
    double xs[]={r.x,r.x+r.width,r.x+r.width,r.x},ys[]={r.y,r.y,r.y+r.height,r.y+r.height};
    for(unsigned i=0;i<4;++i)css_affine_point(m,&xs[i],&ys[i]);
    double left=xs[0],right=xs[0],top=ys[0],bottom=ys[0];
    for(unsigned i=1;i<4;++i){left=fmin(left,xs[i]);right=fmax(right,xs[i]);top=fmin(top,ys[i]);bottom=fmax(bottom,ys[i]);}
    return (AsterRect){left,top,right-left,bottom-top};
}
CssAffine view_visual_matrix(const AsterView *v,uint32_t i)
{
    CssAffine m=v->nodes[i].transform ? *v->nodes[i].transform : CSS_AFFINE_IDENTITY;
    if(v->nodes[i].sticky_slot)view_sticky_offset(v,i,&m.e,&m.f);
    return m;
}
CssAffine view_scroll_destination_matrix(const AsterView *v,uint32_t index,uint32_t space,const void *request)
{
    if(index==space)return CSS_AFFINE_IDENTITY;
    CssAffine matrix=view_visual_matrix(v,index);
    for(uint32_t p=view_effect_parent(v,index);p!=UINT32_MAX;p=view_effect_parent(v,p)){
        double x,y;view_scroll_offset(v,p,&x,&y);
        if(request && p!=space){
            const ViewScroll *scroller=v->nodes[p].scroll;
            const ViewScrollMotion *motion=scroller?scroller->motion:NULL;
            if(motion && motion->completion.context==request){x=motion->target_x;y=motion->target_y;}
        }
        matrix.e-=x;matrix.f-=y;
        if(p==space)break;
        if(v->nodes[p].transform || v->nodes[p].sticky_slot)matrix=css_affine_multiply(view_visual_matrix(v,p),matrix);
    }
    return matrix;
}
CssAffine view_relative_matrix(const AsterView *v,uint32_t index,uint32_t space)
{ return view_scroll_destination_matrix(v,index,space,NULL); }
CssAffine view_client_matrix(const AsterView *v,uint32_t index)
{ return view_relative_matrix(v,index,UINT32_MAX); }
static bool project_persp_rect(const AsterView *v,uint32_t idx,AsterRect r,AsterRect *out)
{
    if(!idx || idx>=v->count)return false;
    const ViewNode *n=&v->nodes[idx];
    if(!n->style || n->style->values[CSS_TRANSFORM].kind!=CSS_COMPUTED_TRANSFORM)return false;
    const CssTransformList *tf=n->style->values[CSS_TRANSFORM].data.transform;
    if(!css_transform_has_3d(tf))return false;
    AsterRect ref=view_transform_reference(n);
    if(ref.width<=0.0 || ref.height<=0.0)return false;
    double origin[3]={0};
    css_transform_origin(n->style->values[CSS_TRANSFORM_ORIGIN].data.transform,ref.width,ref.height,origin);
    double parent_persp=0.0;
    if(n->parent!=UINT32_MAX && v->nodes[n->parent].style && v->nodes[n->parent].style->sparse){
        const CssComputedValue *pv=css_sparse_value(v->nodes[n->parent].style,CSS_PERSPECTIVE);
        if(pv && pv->kind==CSS_COMPUTED_NUMBER && pv->data.number>1e-3)parent_persp=pv->data.number;
    }
    double h[9];
    if(!css_transform_homography(tf,ref.width,ref.height,ref.x+origin[0],ref.y+origin[1],parent_persp,h))
        return false;
    double xs[4]={r.x,r.x+r.width,r.x+r.width,r.x};
    double ys[4]={r.y,r.y,r.y+r.height,r.y+r.height};
    double left=1e30,right=-1e30,top=1e30,bottom=-1e30;
    for(unsigned i=0;i<4;++i){
        double pw=h[6]*xs[i]+h[7]*ys[i]+h[8];
        if(pw<=1e-4)return false;
        double px=(h[0]*xs[i]+h[1]*ys[i]+h[2])/pw;
        double py=(h[3]*xs[i]+h[4]*ys[i]+h[5])/pw;
        if(px<left)left=px; if(px>right)right=px;
        if(py<top)top=py;   if(py>bottom)bottom=py;
    }
    *out=(AsterRect){left-4.0,top-4.0,(right-left)+8.0,(bottom-top)+8.0};
    return true;
}
AsterRect view_client_rect(const AsterView *v,uint32_t index,AsterRect r)
{
    AsterRect pr;
    if(project_persp_rect(v,index,r,&pr)){
        /* Transform projected parent-local rect through ancestor chain above index. */
        uint32_t p=view_effect_parent(v,index);
        if(p==UINT32_MAX)return pr;
        double sx=0,sy=0;view_scroll_offset(v,p,&sx,&sy);
        pr.x-=sx;pr.y-=sy;
        return view_matrix_rect(view_client_matrix(v,p),pr);
    }
    /* Also check if any ancestor has a 3D perspective transform. */
    for(uint32_t a=view_effect_parent(v,index);a && a!=UINT32_MAX;a=view_effect_parent(v,a)){
        if(v->nodes[a].style && v->nodes[a].style->values[CSS_TRANSFORM].kind==CSS_COMPUTED_TRANSFORM &&
           css_transform_has_3d(v->nodes[a].style->values[CSS_TRANSFORM].data.transform)){
            AsterRect local=view_matrix_rect(view_relative_matrix(v,index,a),r);
            return view_client_rect(v,a,local);
        }
    }
    return view_matrix_rect(view_client_matrix(v,index),r);
}
bool view_local_point(const AsterView *v,uint32_t index,double *x,double *y)
{
    CssAffine inverse;if(!css_affine_inverse(view_client_matrix(v,index),&inverse))return false;
    css_affine_point(inverse,x,y);return isfinite(*x)&&isfinite(*y);
}
