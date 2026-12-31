/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "view_internal.h"
#include "background_paint.h"
#include "filter_layer.h"
#include "../css/sparse_style.h"
#include <math.h>
#if ASTER_CSS3D_ENABLE
typedef struct {
    uint32_t node;
    uint32_t item_begin;
    uint32_t item_end;
    uint32_t order;
    bool is_slice;
    double z_depth;
    double h[9];
    AsterRect box;
} ViewPlane3D;
bool view_used_preserve_3d(const AsterView *v,uint32_t idx);
bool view_is_3d_context_root(const AsterView *v,uint32_t idx);
bool view_node_has_3d_local(const AsterView *v,uint32_t idx);
bool view_node_3d_plane(const AsterView *v,uint32_t idx,double out_h[9],AsterRect *out_box,double *out_z_depth,bool *out_culled);
bool view_node_backface_hidden(const AsterView *v,uint32_t idx);
AsterStatus view_collect_3d_planes(const AsterView *v,uint32_t root_idx,bool visible_only,ViewPlane3D **out_planes,size_t *out_count);
static bool style_has_3d_group_prop(const CssComputed *s)
{
    if(!s || !s->sparse)return false;
    if(css_computed_keyword(s,CSS_TRANSFORM_STYLE,"preserve-3d"))return true;
    const CssComputedValue *pv=css_sparse_value(s,CSS_PERSPECTIVE);
    return pv && pv->kind==CSS_COMPUTED_NUMBER;
}
#endif
bool view_has_transform(const ViewNode *n)
{
    if(!n->style || n->kind==VIEW_INLINE || n->kind==VIEW_TEXT)return false;
    if(!css_computed_keyword(n->style,CSS_TRANSFORM,"none") ||
       !css_computed_keyword(n->style,CSS_TRANSLATE,"none") ||
       !css_computed_keyword(n->style,CSS_ROTATE,"none") ||
       !css_computed_keyword(n->style,CSS_SCALE,"none"))return true;
#if ASTER_CSS3D_ENABLE
    if(style_has_3d_group_prop(n->style))return true;
#endif
    return false;
}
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
#if ASTER_CSS3D_ENABLE
static CssMatrix4 mat4_translate(double tx,double ty,double tz)
{
    CssMatrix4 m=CSS_MATRIX4_IDENTITY;
    m.m[12]=tx;m.m[13]=ty;m.m[14]=tz;
    return m;
}
static void mat3_identity(double h[9])
{
    h[0]=1.0;h[1]=0.0;h[2]=0.0;
    h[3]=0.0;h[4]=1.0;h[5]=0.0;
    h[6]=0.0;h[7]=0.0;h[8]=1.0;
}
static void mat3_from_affine(CssAffine a,double h[9])
{
    h[0]=a.a;h[1]=a.c;h[2]=a.e;
    h[3]=a.b;h[4]=a.d;h[5]=a.f;
    h[6]=0.0;h[7]=0.0;h[8]=1.0;
}
static void mat3_multiply(const double a[9],const double b[9],double out[9])
{
    double r[9];
    for(unsigned i=0;i<3;++i)
        for(unsigned j=0;j<3;++j)
            r[i*3+j]=a[i*3+0]*b[0*3+j]+a[i*3+1]*b[1*3+j]+a[i*3+2]*b[2*3+j];
    memcpy(out,r,sizeof(r));
}
static double mat3_det(const double h[9])
{
    return h[0]*(h[4]*h[8]-h[5]*h[7])+
           h[1]*(h[5]*h[6]-h[3]*h[8])+
           h[2]*(h[3]*h[7]-h[4]*h[6]);
}
static bool mat3_inverse(const double h[9],double inv[9])
{
    double c00=h[4]*h[8]-h[5]*h[7],c01=h[5]*h[6]-h[3]*h[8],c02=h[3]*h[7]-h[4]*h[6];
    double det=h[0]*c00+h[1]*c01+h[2]*c02;
    if(!isfinite(det) || fabs(det)<=1e-12)return false;
    double id=1.0/det;
    inv[0]=c00*id;                 inv[1]=(h[2]*h[7]-h[1]*h[8])*id; inv[2]=(h[1]*h[5]-h[2]*h[4])*id;
    inv[3]=c01*id;                 inv[4]=(h[0]*h[8]-h[2]*h[6])*id; inv[5]=(h[2]*h[3]-h[0]*h[5])*id;
    inv[6]=c02*id;                 inv[7]=(h[1]*h[6]-h[0]*h[7])*id; inv[8]=(h[0]*h[4]-h[1]*h[3])*id;
    return true;
}
static void mat3_from_matrix4_plane(const CssMatrix4 *m,double h[9])
{
    h[0]=m->m[0];h[1]=m->m[4];h[2]=m->m[12];
    h[3]=m->m[1];h[4]=m->m[5];h[5]=m->m[13];
    h[6]=m->m[3];h[7]=m->m[7];h[8]=m->m[15];
}
static AsterRect rect_union_nonempty(AsterRect a,AsterRect b)
{
    if(a.width<=0.0 || a.height<=0.0)return b;
    if(b.width<=0.0 || b.height<=0.0)return a;
    double x0=fmin(a.x,b.x),y0=fmin(a.y,b.y);
    double x1=fmax(a.x+a.width,b.x+b.width),y1=fmax(a.y+a.height,b.y+b.height);
    return (AsterRect){x0,y0,x1-x0,y1-y0};
}
bool view_used_preserve_3d(const AsterView *v,uint32_t idx)
{
    if(!idx || idx>=v->count)return false;
    const ViewNode *n=&v->nodes[idx];
    if(!n->style || !n->style->sparse || n->kind==VIEW_INLINE || n->kind==VIEW_TEXT)return false;
    if(!css_computed_keyword(n->style,CSS_TRANSFORM_STYLE,"preserve-3d"))return false;
    if(view_clips(v,idx,0) || view_clips(v,idx,1) || view_contains_paint(n))return false;
    if(n->style->values[CSS_OPACITY].data.number<1.0 || (n->style->animation_active&1u))return false;
    if(view_has_filter(n) || view_has_backdrop(n) || view_has_mask(n->style) || view_has_clip_shape(n))return false;
    if(!css_computed_keyword(n->style,CSS_ISOLATION,"auto"))return false;
    if(!css_computed_keyword(n->style,CSS_MIX_BLEND_MODE,"normal"))return false;
    return true;
}
bool view_is_3d_context_root(const AsterView *v,uint32_t idx)
{
    if(!view_used_preserve_3d(v,idx))return false;
    for(uint32_t p=view_effect_parent(v,idx);p && p!=UINT32_MAX;p=view_effect_parent(v,p)){
        if(view_used_preserve_3d(v,p))return false;
        if(v->nodes[p].paint_group==p)break;
    }
    return true;
}
bool view_node_has_3d_local(const AsterView *v,uint32_t idx)
{
    if(!idx || idx>=v->count)return false;
    const ViewNode *n=&v->nodes[idx];
    if(!n->style || n->kind==VIEW_INLINE || n->kind==VIEW_TEXT)return false;
    const CssProperty tf_props[4]={CSS_TRANSFORM,CSS_TRANSLATE,CSS_ROTATE,CSS_SCALE};
    for(unsigned k=0;k<4;++k){
        const CssComputedValue *val=&n->style->values[tf_props[k]];
        if(val->kind==CSS_COMPUTED_TRANSFORM && css_transform_has_3d(val->data.transform))return true;
    }
    if(n->transform && n->style->values[CSS_TRANSFORM_ORIGIN].kind==CSS_COMPUTED_TRANSFORM){
        double origin[3]={0};
        css_transform_origin(n->style->values[CSS_TRANSFORM_ORIGIN].data.transform,0.0,0.0,origin);
        if(fabs(origin[2])>1e-9)return true;
    }
    if(n->style->sparse){
        if(css_computed_keyword(n->style,CSS_TRANSFORM_STYLE,"preserve-3d"))return true;
        if(n->transform && !css_computed_keyword(n->style,CSS_BACKFACE_VISIBILITY,"visible"))return true;
    }
    uint32_t p=view_effect_parent(v,idx);
    if(p && p!=UINT32_MAX && v->nodes[p].style && v->nodes[p].style->sparse){
        if(view_used_preserve_3d(v,p))return true;
        const CssComputedValue *pv=css_sparse_value(v->nodes[p].style,CSS_PERSPECTIVE);
        if(pv && pv->kind==CSS_COMPUTED_NUMBER && n->transform)return true;
    }
    return false;
}
static bool view_has_3d_chain(const AsterView *v,uint32_t idx)
{
    for(uint32_t cur=idx;cur && cur!=UINT32_MAX;cur=view_effect_parent(v,cur))
        if(view_node_has_3d_local(v,cur))return true;
    return false;
}
static uint32_t enclosing_3d_context_root(const AsterView *v,uint32_t idx)
{
    uint32_t root=0;
    for(uint32_t p=view_effect_parent(v,idx);p && p!=UINT32_MAX;p=view_effect_parent(v,p)){
        if(view_used_preserve_3d(v,p))root=p;
        else if(v->nodes[p].paint_group==p)break;
    }
    return root;
}
static CssMatrix4 view_node_local_matrix4(const AsterView *v,uint32_t idx)
{
    if(!idx || idx>=v->count)return CSS_MATRIX4_IDENTITY;
    const ViewNode *n=&v->nodes[idx];
    CssMatrix4 m=CSS_MATRIX4_IDENTITY;
    if(n->style && n->kind!=VIEW_INLINE && n->kind!=VIEW_TEXT && view_has_transform(n)){
        AsterRect ref=view_transform_reference(n);
        double origin[3]={0};
        css_transform_origin(n->style->values[CSS_TRANSFORM_ORIGIN].data.transform,ref.width,ref.height,origin);
        CssMatrix4 tf=css_transform_matrix4(n->style->values[CSS_TRANSFORM].data.transform,ref.width,ref.height);
        CssMatrix4 sc=css_transform_matrix4(n->style->values[CSS_SCALE].data.transform,ref.width,ref.height);
        CssMatrix4 ro=css_transform_matrix4(n->style->values[CSS_ROTATE].data.transform,ref.width,ref.height);
        CssMatrix4 tr=css_transform_matrix4(n->style->values[CSS_TRANSLATE].data.transform,ref.width,ref.height);
        m=css_matrix4_multiply(sc,tf);
        m=css_matrix4_multiply(ro,m);
        m=css_matrix4_multiply(tr,m);
        double ox=ref.x+origin[0],oy=ref.y+origin[1],oz=origin[2];
        m=css_matrix4_multiply(mat4_translate(ox,oy,oz),css_matrix4_multiply(m,mat4_translate(-ox,-oy,-oz)));
    }
    if(n->sticky_slot){
        double sx=0.0,sy=0.0;
        view_sticky_offset(v,idx,&sx,&sy);
        if(sx!=0.0 || sy!=0.0)m=css_matrix4_multiply(mat4_translate(sx,sy,0.0),m);
    }
    return m;
}
static bool view_node_perspective_matrix4(const AsterView *v,uint32_t p,bool include_scroll,CssMatrix4 *out)
{
    if(!p || p>=v->count)return false;
    const ViewNode *pn=&v->nodes[p];
    if(!pn->style || !pn->style->sparse)return false;
    const CssComputedValue *pv=css_sparse_value(pn->style,CSS_PERSPECTIVE);
    if(!pv || pv->kind!=CSS_COMPUTED_NUMBER)return false;
    double d=fmax(1.0,pv->data.number);
    AsterRect pref=view_transform_reference(pn);
    const CssComputedValue *pov=css_sparse_value(pn->style,CSS_PERSPECTIVE_ORIGIN);
    double pox=(pov && pov->kind==CSS_COMPUTED_POSITION)?css_position_resolve(&pov->data.position->value,0,pref.width):0.5*pref.width;
    double poy=(pov && pov->kind==CSS_COMPUTED_POSITION)?css_position_resolve(&pov->data.position->value,1,pref.height):0.5*pref.height;
    double sx=0.0,sy=0.0;
    if(include_scroll)view_scroll_offset(v,p,&sx,&sy);
    double vx=pref.x+pox+sx,vy=pref.y+poy+sy;
    CssMatrix4 pm=CSS_MATRIX4_IDENTITY;
    pm.m[11]=-1.0/d;
    *out=css_matrix4_multiply(mat4_translate(vx,vy,0.0),css_matrix4_multiply(pm,mat4_translate(-vx,-vy,0.0)));
    return true;
}
static CssMatrix4 view_node_context_matrix4_to_root(const AsterView *v,uint32_t idx,uint32_t ctx_root,uint32_t *out_space_parent)
{
    CssMatrix4 m=view_node_local_matrix4(v,idx);
    uint32_t cur=idx;
    for(unsigned guard=0;guard<256;++guard){
        uint32_t p=view_effect_parent(v,cur);
        bool at_boundary=ctx_root ? (cur==ctx_root || p==UINT32_MAX) : (p==UINT32_MAX || !view_used_preserve_3d(v,p));
        CssMatrix4 pm;
        if(p!=UINT32_MAX && view_node_perspective_matrix4(v,p,at_boundary,&pm))
            m=css_matrix4_multiply(pm,m);
        if(at_boundary){
            if(out_space_parent)*out_space_parent=p;
            return m;
        }
        if(!view_used_preserve_3d(v,p)){
            m.m[2]=m.m[6]=m.m[10]=m.m[14]=0.0;
        }
        m=css_matrix4_multiply(view_node_local_matrix4(v,p),m);
        cur=p;
    }
    if(out_space_parent)*out_space_parent=UINT32_MAX;
    return m;
}
static bool corners_in_front(const double h[9],AsterRect b)
{
    double xs[4]={b.x,b.x+b.width,b.x+b.width,b.x};
    double ys[4]={b.y,b.y,b.y+b.height,b.y+b.height};
    for(unsigned k=0;k<4;++k)
        if(!(h[6]*xs[k]+h[7]*ys[k]+h[8]>1e-4))return false;
    return true;
}
static bool evaluate_3d_plane(const AsterView *v,uint32_t idx,uint32_t ctx_root,AsterRect base_box,
                              double out_h[9],AsterRect *out_box,double *out_z_depth,bool *out_culled)
{
    *out_culled=false;
    *out_z_depth=0.0;
    const ViewNode *n=&v->nodes[idx];
    if(base_box.width<=1e-4 || base_box.height<=1e-4){*out_culled=true;return false;}
    CssMatrix4 m4=view_node_context_matrix4_to_root(v,idx,ctx_root,NULL);
    double h[9];
    mat3_from_matrix4_plane(&m4,h);
    double cx=base_box.x+0.5*base_box.width,cy=base_box.y+0.5*base_box.height;
    double wc=h[6]*cx+h[7]*cy+h[8];
    if(!isfinite(wc) || wc<=1e-6){*out_culled=true;return false;}
    *out_z_depth=(m4.m[2]*cx+m4.m[6]*cy+m4.m[14])/wc;
    if(fabs(wc-1.0)>1e-12){
        double inv_wc=1.0/wc;
        for(unsigned k=0;k<9;++k)h[k]*=inv_wc;
    }
    AsterRect box=base_box;
    if(n->has_bounds && !view_clips(v,idx,0) && !view_clips(v,idx,1)){
        AsterRect ubox=rect_union_nonempty(box,n->bounds);
        if(ubox.width<=4096.0 && ubox.height<=4096.0 && corners_in_front(h,ubox))box=ubox;
    }
    if((fabs(h[6])>=1e-11 || fabs(h[7])>=1e-11) && !corners_in_front(h,box)){
        *out_culled=true;
        return false;
    }
    double det=mat3_det(h);
    if(!isfinite(det) || fabs(det)<=1e-8){
        *out_culled=true;
        return false;
    }
    if(det<0.0 && n->style && n->style->sparse && !css_computed_keyword(n->style,CSS_BACKFACE_VISIBILITY,"visible"))
        *out_culled=true;
    memcpy(out_h,h,sizeof(h));
    *out_box=box;
    return true;
}
bool view_node_3d_plane(const AsterView *v,uint32_t idx,double out_h[9],AsterRect *out_box,double *out_z_depth,bool *out_culled)
{
    if(!idx || idx>=v->count){*out_culled=true;return false;}
    const ViewNode *n=&v->nodes[idx];
    AsterRect box=view_transform_reference(n);
    if((box.width<=0.0 || box.height<=0.0) && n->has_bounds)box=n->bounds;
    if(box.width<=0.0 || box.height<=0.0){
        for(uint32_t j=idx+1;j<n->subtree_end;++j){
            if(v->nodes[j].has_bounds && v->nodes[j].bounds.width>0.0 && v->nodes[j].bounds.height>0.0)
                box=rect_union_nonempty(box,view_matrix_rect(view_relative_matrix(v,j,idx),v->nodes[j].bounds));
        }
    }
    return evaluate_3d_plane(v,idx,enclosing_3d_context_root(v,idx),box,out_h,out_box,out_z_depth,out_culled);
}
static bool node_plane_backfacing(const AsterView *v,uint32_t idx)
{
    const ViewNode *n=&v->nodes[idx];
    AsterRect ref=view_transform_reference(n);
    double cx=ref.x+0.5*ref.width,cy=ref.y+0.5*ref.height;
    uint32_t root=enclosing_3d_context_root(v,idx);
    CssMatrix4 m4=view_node_context_matrix4_to_root(v,idx,root,NULL);
    double h[9];
    mat3_from_matrix4_plane(&m4,h);
    double wc=h[6]*cx+h[7]*cy+h[8];
    if(!isfinite(wc) || wc<=1e-6)return true;
    double inv_wc=1.0/wc;
    for(unsigned k=0;k<9;++k)h[k]*=inv_wc;
    double det=mat3_det(h);
    return !isfinite(det) || det<=1e-8;
}
bool view_node_backface_hidden(const AsterView *v,uint32_t idx)
{
    if(!idx || idx>=v->count)return false;
    uint32_t leaf_group=v->nodes[idx].paint_group;
    bool passed_leaf_group=false;
    for(uint32_t cur=idx;cur && cur!=UINT32_MAX;cur=view_effect_parent(v,cur)){
        const ViewNode *n=&v->nodes[cur];
        bool check=!passed_leaf_group || !view_used_preserve_3d(v,cur);
        if(check && n->style && n->style->sparse &&
           !css_computed_keyword(n->style,CSS_BACKFACE_VISIBILITY,"visible")){
            if(node_plane_backfacing(v,cur))return true;
        }
        if(cur==leaf_group)passed_leaf_group=true;
    }
    return false;
}
typedef struct {
    ViewPlane3D *items;
    size_t count,cap;
    uint32_t root_idx,order;
    bool visible_only;
} PlaneCollector;
static AsterStatus push_plane(Aster *owner,PlaneCollector *c,ViewPlane3D pl)
{
    if(c->count==c->cap){
        size_t next=c->cap?c->cap*2:16;
        ViewPlane3D *buf=aster_reallocate(owner,c->items,next*sizeof(*buf));
        if(!buf)return ASTER_NOMEM;
        c->items=buf;
        c->cap=next;
    }
    pl.order=c->order++;
    c->items[c->count++]=pl;
    return ASTER_OK;
}
static AsterStatus flush_slice_plane(const AsterView *v,PlaneCollector *c,uint32_t group_idx,uint32_t begin,uint32_t end)
{
    if(begin>=end)return ASTER_OK;
    AsterRect box=view_transform_reference(&v->nodes[group_idx]);
    bool any_item=false;
    for(uint32_t i=begin;i<end;++i){
        const ViewPaintItem *it=&v->paint_items[i];
        if(c->visible_only && !it->visible)continue;
        any_item=true;
        const ViewNode *in=&v->nodes[it->node];
        if(in->has_bounds)box=rect_union_nonempty(box,in->bounds);
    }
    if(!any_item)return ASTER_OK;
    ViewPlane3D pl={.node=group_idx,.item_begin=begin,.item_end=end,.is_slice=true};
    bool culled=false;
    if(!evaluate_3d_plane(v,group_idx,c->root_idx,box,pl.h,&pl.box,&pl.z_depth,&culled) || culled)
        return ASTER_OK;
    return push_plane(v->owner,c,pl);
}
static bool child_extends_preserve_3d(const AsterView *v,uint32_t child,uint32_t parent_group)
{
    if(!view_used_preserve_3d(v,child))return false;
    for(uint32_t p=view_effect_parent(v,child);p!=parent_group && p && p!=UINT32_MAX;p=view_effect_parent(v,p))
        if(!view_used_preserve_3d(v,p))return false;
    return true;
}
static AsterStatus collect_planes_rec(const AsterView *v,PlaneCollector *c,uint32_t group_idx,unsigned depth)
{
    if(depth>128)return ASTER_LIMIT;
    const ViewNode *gn=&v->nodes[group_idx];
    uint32_t slice_start=gn->paint_begin;
    for(uint32_t i=gn->paint_begin;i<gn->paint_end;++i){
        const ViewPaintItem *it=&v->paint_items[i];
        if(it->kind!=VIEW_PAINT_GROUP)continue;
        AsterStatus st=flush_slice_plane(v,c,group_idx,slice_start,i);
        if(st!=ASTER_OK)return st;
        slice_start=i+1;
        if(c->visible_only && !it->visible)continue;
        uint32_t child=it->node;
        if(child_extends_preserve_3d(v,child,group_idx)){
            st=collect_planes_rec(v,c,child,depth+1);
            if(st!=ASTER_OK)return st;
        }else{
            ViewPlane3D pl={.node=child,.is_slice=false};
            bool culled=false;
            AsterRect box=view_transform_reference(&v->nodes[child]);
            if((box.width<=0.0 || box.height<=0.0) && v->nodes[child].has_bounds)box=v->nodes[child].bounds;
            if(box.width<=0.0 || box.height<=0.0){
                for(uint32_t j=child+1;j<v->nodes[child].subtree_end;++j)
                    if(v->nodes[j].has_bounds && v->nodes[j].bounds.width>0.0 && v->nodes[j].bounds.height>0.0)
                        box=rect_union_nonempty(box,view_matrix_rect(view_relative_matrix(v,j,child),v->nodes[j].bounds));
            }
            if(evaluate_3d_plane(v,child,c->root_idx,box,pl.h,&pl.box,&pl.z_depth,&culled) && !culled){
                st=push_plane(v->owner,c,pl);
                if(st!=ASTER_OK)return st;
            }
        }
    }
    return flush_slice_plane(v,c,group_idx,slice_start,gn->paint_end);
}
static bool plane_after(const ViewPlane3D *a,const ViewPlane3D *b)
{
    if(fabs(a->z_depth-b->z_depth)>1e-6)return a->z_depth>b->z_depth;
    return a->order>b->order;
}
static void plane_sift(ViewPlane3D *items,size_t count,size_t root)
{
    while(root<count/2){
        size_t child=root*2+1;
        if(child+1<count && plane_after(&items[child+1],&items[child]))++child;
        if(!plane_after(&items[child],&items[root]))break;
        ViewPlane3D tmp=items[root];items[root]=items[child];items[child]=tmp;
        root=child;
    }
}
AsterStatus view_collect_3d_planes(const AsterView *v,uint32_t root_idx,bool visible_only,ViewPlane3D **out_planes,size_t *out_count)
{
    *out_planes=NULL;*out_count=0;
    PlaneCollector c={.root_idx=root_idx,.visible_only=visible_only};
    AsterStatus st=collect_planes_rec(v,&c,root_idx,0);
    if(st!=ASTER_OK){
        aster_free(v->owner,c.items);
        return st;
    }
    if(c.count>1){
        for(size_t i=c.count/2;i;--i)plane_sift(c.items,c.count,i-1);
        for(size_t end=c.count-1;end;--end){
            ViewPlane3D tmp=c.items[0];c.items[0]=c.items[end];c.items[end]=tmp;
            plane_sift(c.items,end,0);
        }
    }
    *out_planes=c.items;
    *out_count=c.count;
    return ASTER_OK;
}
static bool view_client_homography(const AsterView *v,uint32_t idx,double out_h[9])
{
    mat3_identity(out_h);
    uint32_t cur=idx;
    for(unsigned guard=0;cur!=UINT32_MAX && guard<256;++guard){
        uint32_t ctx_root=cur ? enclosing_3d_context_root(v,cur) : 0;
        if(cur && (ctx_root || view_node_has_3d_local(v,cur))){
            uint32_t space_parent=UINT32_MAX;
            CssMatrix4 m4=view_node_context_matrix4_to_root(v,cur,ctx_root,&space_parent);
            double h_step[9];
            mat3_from_matrix4_plane(&m4,h_step);
            AsterRect ref=view_transform_reference(&v->nodes[cur]);
            double cx=ref.x+0.5*ref.width,cy=ref.y+0.5*ref.height;
            double wc=h_step[6]*cx+h_step[7]*cy+h_step[8];
            if(!isfinite(wc) || wc<=1e-6)return false;
            if(fabs(wc-1.0)>1e-12){
                double inv_wc=1.0/wc;
                for(unsigned k=0;k<9;++k)h_step[k]*=inv_wc;
            }
            mat3_multiply(h_step,out_h,out_h);
            if(space_parent==UINT32_MAX)break;
            double sx=0.0,sy=0.0;
            view_scroll_offset(v,space_parent,&sx,&sy);
            if(sx!=0.0 || sy!=0.0){
                for(unsigned k=0;k<3;++k){
                    out_h[k]-=sx*out_h[6+k];
                    out_h[3+k]-=sy*out_h[6+k];
                }
            }
            cur=space_parent;
        }else{
            if(cur){
                double h_vis[9];
                mat3_from_affine(view_visual_matrix(v,cur),h_vis);
                mat3_multiply(h_vis,out_h,out_h);
            }
            uint32_t p=cur ? view_effect_parent(v,cur) : UINT32_MAX;
            if(p==UINT32_MAX)break;
            double sx=0.0,sy=0.0;
            view_scroll_offset(v,p,&sx,&sy);
            if(sx!=0.0 || sy!=0.0){
                for(unsigned k=0;k<3;++k){
                    out_h[k]-=sx*out_h[6+k];
                    out_h[3+k]-=sy*out_h[6+k];
                }
            }
            cur=p;
        }
    }
    return true;
}
#endif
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
#if ASTER_CSS3D_ENABLE
    if(view_has_3d_chain(v,index)){
        double h[9];
        if(!view_client_homography(v,index,h))return (AsterRect){0,0,0,0};
        double xs[4]={r.x,r.x+r.width,r.x+r.width,r.x};
        double ys[4]={r.y,r.y,r.y+r.height,r.y+r.height};
        double left=1e30,right=-1e30,top=1e30,bottom=-1e30;
        for(unsigned i=0;i<4;++i){
            double pw=h[6]*xs[i]+h[7]*ys[i]+h[8];
            if(pw<=1e-4)return (AsterRect){0,0,(double)v->width,(double)v->height};
            double px=(h[0]*xs[i]+h[1]*ys[i]+h[2])/pw;
            double py=(h[3]*xs[i]+h[4]*ys[i]+h[5])/pw;
            if(px<left)left=px; if(px>right)right=px;
            if(py<top)top=py;   if(py>bottom)bottom=py;
        }
        return (AsterRect){left,top,right-left,bottom-top};
    }
#endif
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
#if ASTER_CSS3D_ENABLE
    if(view_has_3d_chain(v,index)){
        double h[9],inv[9];
        if(!view_client_homography(v,index,h) || !mat3_inverse(h,inv))return false;
        double sx=*x,sy=*y;
        double sw=inv[6]*sx+inv[7]*sy+inv[8];
        if(!isfinite(sw) || fabs(sw)<=1e-12)return false;
        double lx=(inv[0]*sx+inv[1]*sy+inv[2])/sw;
        double ly=(inv[3]*sx+inv[4]*sy+inv[5])/sw;
        if(!isfinite(lx) || !isfinite(ly))return false;
        if(!(h[6]*lx+h[7]*ly+h[8]>1e-5))return false;
        *x=lx;*y=ly;
        return true;
    }
#endif
    CssAffine inverse;if(!css_affine_inverse(view_client_matrix(v,index),&inverse))return false;
    css_affine_point(inverse,x,y);return isfinite(*x)&&isfinite(*y);
}
