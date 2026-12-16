/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "shadow.h"
#include "background_paint.h"
#include "control.h"
#include "../css/document_style.h"
#include "../css/shadow.h"
#include "../graphics/gfx_internal.h"
#include "../graphics/shadow_mask.h"
#include <math.h>
struct ViewShadowDraw {
    struct ViewShadowDraw *next;
    AsterImage *image;
    AsterShadowMask mask;
    uint32_t node;
    double x,y;
    AsterColor color;
    bool inset;
};
struct ViewShadowSlot {
    struct ViewShadowSlot *next;
    AsterDrawNode *outset;
    AsterDrawNode *inset;
    uint32_t node;
    bool background;
};
struct ViewShadowMaskEntry {
    ViewShadowMaskEntry *prev,*next;
    uint64_t hash;
    AsterShadowShape shape;
    double sigma;
    AsterShadowMask mask;
    size_t bytes;
};
static uint64_t shadow_key_hash(const AsterShadowShape *s,double sigma)
{
    uint64_t h=UINT64_C(14695981039346656037);
    const uint8_t *p=(const uint8_t *)s;
    for(size_t i=0;i<sizeof(*s);++i){h^=p[i];h*=UINT64_C(1099511628211);}
    p=(const uint8_t *)&sigma;
    for(size_t i=0;i<sizeof(sigma);++i){h^=p[i];h*=UINT64_C(1099511628211);}
    return h;
}
static void shadow_cache_unlink(AsterView *v,ViewShadowMaskEntry *e)
{
    if(e->prev)e->prev->next=e->next;else v->shadow_first=e->next;
    if(e->next)e->next->prev=e->prev;else v->shadow_last=e->prev;
    e->prev=e->next=NULL;
}
static void shadow_cache_drop(AsterView *v,ViewShadowMaskEntry *e)
{
    shadow_cache_unlink(v,e);
    v->shadow_bytes-=e->bytes;
    aster_shadow_mask_clear(&e->mask);
    aster_free(v->owner,e);
}
void view_shadow_mask_cache_clear(AsterView *v)
{
    if(!v)return;
    while(v->shadow_last)shadow_cache_drop(v,v->shadow_last);
}
static AsterStatus shadow_mask_acquire(AsterView *v,const AsterShadowShape *shape,double sigma,AsterShadowMask *owned,const AsterShadowMask **borrowed)
{
    *owned=(AsterShadowMask){0};
    *borrowed=NULL;
    ViewCompositor *c=&v->compositor;
    if(c->limit<4096)return aster_shadow_mask_create(v->owner,shape,sigma,true,owned);
    AsterShadowShape key=*shape;
    aster_shadow_shape_normalize(&key);
    /* Canonicalize -0.0 to +0.0 for exact bitwise hashing/comparison. */
    if(key.width==0)key.width=0;
    if(key.height==0)key.height=0;
    for(unsigned i=0;i<4;++i)for(unsigned k=0;k<2;++k)if(key.radius[i][k]==0)key.radius[i][k]=0;
    if(sigma==0)sigma=0;
    uint64_t h=shadow_key_hash(&key,sigma);
    for(ViewShadowMaskEntry *e=v->shadow_first;e;e=e->next){
        if(e->hash==h && e->sigma==sigma && e->shape.width==key.width && e->shape.height==key.height &&
           !memcmp(e->shape.radius,key.radius,sizeof(key.radius))){
            if(v->shadow_first!=e){
                shadow_cache_unlink(v,e);
                e->next=v->shadow_first;
                if(v->shadow_first)v->shadow_first->prev=e;else v->shadow_last=e;
                v->shadow_first=e;
            }
            *borrowed=&e->mask;
            return ASTER_OK;
        }
    }
    AsterShadowMask created;
    AsterStatus st=aster_shadow_mask_create(v->owner,&key,sigma,true,&created);
    if(st!=ASTER_OK)return st;
    size_t budget=c->limit/4;
    if(budget>512*1024)budget=512*1024;
    size_t mask_bytes=sizeof(ViewShadowMaskEntry)+(created.pixels?(size_t)created.width*created.height:0);
    if(created.pixels && mask_bytes<=budget){
        while(v->shadow_last && v->shadow_bytes+mask_bytes>budget)shadow_cache_drop(v,v->shadow_last);
        ViewShadowMaskEntry *e=aster_allocate(v->owner,sizeof(*e));
        if(e){
            *e=(ViewShadowMaskEntry){.hash=h,.shape=key,.sigma=sigma,.mask=created,.bytes=mask_bytes};
            e->next=v->shadow_first;
            if(v->shadow_first)v->shadow_first->prev=e;else v->shadow_last=e;
            v->shadow_first=e;
            v->shadow_bytes+=mask_bytes;
            *borrowed=&e->mask;
            return ASTER_OK;
        }
    }
    *owned=created;
    return ASTER_OK;
}
static const CssShadowList *shadows(const ViewNode *n)
{return n->style->values[CSS_BOX_SHADOW].kind==CSS_COMPUTED_SHADOW?n->style->values[CSS_BOX_SHADOW].data.shadow:NULL;}
bool view_shadow_present(const ViewNode *n){return shadows(n)!=NULL;}
uint8_t view_shadow_dynamic_mask(const ViewNode *n)
{
    if(!view_node_real(n))return 0;
    uint8_t subject=css_document_shadow_subject(n->node);
    if(!subject)return 0;
    uint8_t mask=(uint8_t)(subject&3u);
    const CssShadowList *list=shadows(n);
    if(list)for(size_t i=0;i<list->count;++i)mask|=(uint8_t)(list->items[i].inset?1u:2u);
    return mask;
}
AsterStatus view_shadow_bind_slot(AsterView *v,uint32_t index,AsterDrawNode *outset,AsterDrawNode *inset,bool background)
{
    struct ViewShadowSlot *slot=aster_allocate(v->owner,sizeof(*slot));
    if(!slot)return ASTER_NOMEM;
    *slot=(struct ViewShadowSlot){.next=v->shadow_slots,.outset=outset,.inset=inset,.node=index,.background=background};
    v->shadow_slots=slot;
    return ASTER_OK;
}
AsterRect view_shadow_bounds(const ViewNode *n,AsterRect box)
{
    const CssShadowList *list=shadows(n);if(!list)return box;
    double x1=box.x,y1=box.y,x2=(double)box.x+box.width,y2=(double)box.y+box.height;
    for(size_t i=0;i<list->count;++i){const CssShadow *s=&list->items[i];if(s->inset)continue;
        /* Conservative finite convolution support plus raster/sampling fringe. */
        double grow=fmax(0,s->lengths[3])+s->lengths[2]*2+3;
        x1=fmin(x1,box.x+s->lengths[0]-grow);y1=fmin(y1,box.y+s->lengths[1]-grow);
        x2=fmax(x2,box.x+box.width+s->lengths[0]+grow);y2=fmax(y2,box.y+box.height+s->lengths[1]+grow);
    }
    return (AsterRect){(float)x1,(float)y1,(float)(x2-x1),(float)(y2-y1)};
}
static AsterColor shadow_color(const ViewNode *n,const CssShadow *s)
{
    if(s->current_color)return view_paint_color(n->style,CSS_COLOR);
    return (AsterColor){(uint8_t)lroundf(s->color[0]*255),(uint8_t)lroundf(s->color[1]*255),(uint8_t)lroundf(s->color[2]*255),(uint8_t)lroundf(s->color[3]*255)};
}
static AsterStatus make_path(AsterView *v,const AsterPathCommand *commands,size_t count,AsterPath **out)
{AsterStatus s=aster_path_create(v->graphics,out);return s==ASTER_OK?aster_path_set(*out,commands,count):s;}
static AsterStatus draw_path(AsterView *v,AsterDrawNode *parent,const AsterPathCommand *commands,size_t count,AsterFillRule rule,AsterColor color,uint32_t index,bool current)
{
    AsterPath *p=NULL;AsterDrawNode *draw=NULL;AsterStatus status=make_path(v,commands,count,&p);
    AsterPathStyle style={.fill={.kind=ASTER_BRUSH_SOLID,.color=color},.rule=rule};
    if(status==ASTER_OK)status=aster_draw_path(v->graphics,p,&style,&draw);
    if(status==ASTER_OK)status=aster_draw_append(parent,draw);
    if(status==ASTER_OK&&current)status=view_paint_bind_fill(v,draw,index,CSS_COLOR,0);
    return status;
}
static double outset_radius(double radius,double spread,double coverage)
{
    if(spread<=0||radius>=spread||coverage>=1)return fmax(0,radius+spread);
    double ratio=1-radius/spread;return radius+spread*(1-ratio*ratio*ratio*(1-coverage*coverage*coverage));
}
static AsterRect intersect(AsterRect a,AsterRect b)
{double x=fmax(a.x,b.x),y=fmax(a.y,b.y),right=fmin((double)a.x+a.width,(double)b.x+b.width),bottom=fmin((double)a.y+a.height,(double)b.y+b.height);return (AsterRect){x,y,fmax(0,right-x),fmax(0,bottom-y)};}
static AsterStatus paint_one(AsterView *v,const ViewNode *n,uint32_t index,AsterDrawNode *parent,double radius[4][2],const CssShadow *s,bool opaque_background,unsigned edges,const AsterRect *slice)
{
    if(!s->lengths[0]&&!s->lengths[1]&&!s->lengths[2]&&!s->lengths[3])return ASTER_OK;
    AsterColor color=shadow_color(n,s);bool active=s->current_color&&view_paint_color_active(n->style,CSS_COLOR);
    if(!color.a&&!active)return ASTER_OK;
    double x=n->x,y=n->y,w=view_box_border_width(&n->box),h=view_box_border_height(&n->box);
    AsterShadowShape clip={.width=w,.height=h};memcpy(clip.radius,radius,sizeof(clip.radius));
    if(s->inset){
        const unsigned horizontal[]={VIEW_LEFT,VIEW_RIGHT,VIEW_RIGHT,VIEW_LEFT},vertical[]={VIEW_TOP,VIEW_TOP,VIEW_BOTTOM,VIEW_BOTTOM};
        x+=n->box.border[VIEW_LEFT];y+=n->box.border[VIEW_TOP];
        clip.width=fmax(0,w-n->box.border[VIEW_LEFT]-n->box.border[VIEW_RIGHT]);clip.height=fmax(0,h-n->box.border[VIEW_TOP]-n->box.border[VIEW_BOTTOM]);
        for(unsigned i=0;i<4;++i){clip.radius[i][0]=fmax(0,clip.radius[i][0]-n->box.border[horizontal[i]]);clip.radius[i][1]=fmax(0,clip.radius[i][1]-n->box.border[vertical[i]]);}
    }
    if(s->inset&&(!clip.width||!clip.height))return ASTER_OK;
    AsterShadowShape shape=clip;double spread=s->inset?-s->lengths[3]:s->lengths[3];
    /* A line break is a slice, not another shadow-casting edge. Extend the
     * silhouette/hole past missing sides by the complete convolution support
     * and offset/spread, then clip the output at that fragment boundary. */
    double extension=s->lengths[2]*2+fabs(s->lengths[0])+fabs(spread)+3;
    double extend_left=(edges&VIEW_EDGE_LEFT)?0:extension,extend_right=(edges&VIEW_EDGE_RIGHT)?0:extension;
    shape.width=fmax(0,shape.width+extend_left+extend_right+2*spread);shape.height=fmax(0,shape.height+2*spread);
    bool empty=!shape.width||!shape.height;
    if(empty&&!s->inset)return ASTER_OK;
    for(unsigned i=0;i<4;++i){
        double coverage=clip.width>0&&clip.height>0?2*fmin(clip.radius[i][0]/clip.width,clip.radius[i][1]/clip.height):0;
        for(unsigned axis=0;axis<2;++axis)shape.radius[i][axis]=s->inset?fmax(0,clip.radius[i][axis]+spread):outset_radius(clip.radius[i][axis],spread,coverage);
    }
    aster_shadow_shape_normalize(&shape);
    double sx=x+s->lengths[0]-spread-extend_left,sy=y+s->lengths[1]-spread;
    AsterPathCommand commands[20];size_t count;AsterDrawNode *group=NULL;AsterPath *p=NULL;
    AsterStatus status=aster_draw_group(v->graphics,&group);
    if(status==ASTER_OK)status=aster_draw_append(parent,group);
    if(status!=ASTER_OK)return status;
    if(s->inset){count=view_round_rect(commands,x,y,clip.width,clip.height,clip.radius);}
    else if(!opaque_background){
        /* Even-odd outer contour surrounds both the box and all shadow ink. */
        AsterRect ink=view_shadow_bounds(n,(AsterRect){x,y,clip.width,clip.height});double square[4][2]={{0}};
        count=view_round_rect(commands,ink.x,ink.y,ink.width,ink.height,square);
        count+=view_round_rect(commands+count,x,y,clip.width,clip.height,clip.radius);
    }else count=0;
    /* An opaque background hides the shadow interior itself. Keeping that
     * interior avoids applying complementary AA coverages twice at their
     * common edge (a pale seam under rotated/rounded opaque boxes). */
    if(count){status=make_path(v,commands,count,&p);
        if(status==ASTER_OK)status=aster_draw_clip(group,p,s->inset?ASTER_FILL_NONZERO:ASTER_FILL_EVENODD);}
    if(status!=ASTER_OK)return status;
    if(!s->lengths[2]||empty){
        if(s->inset){
            double left=fmin(x,sx)-1,top=fmin(y,sy)-1,right=fmax(x+clip.width,sx+shape.width)+1,bottom=fmax(y+clip.height,sy+shape.height)+1,square[4][2]={{0}};
            count=view_round_rect(commands,left,top,right-left,bottom-top,square);
            if(!empty)count+=view_round_rect(commands+count,sx,sy,shape.width,shape.height,shape.radius);
        }else count=view_round_rect(commands,sx,sy,shape.width,shape.height,shape.radius);
        return draw_path(v,group,commands,count,s->inset?ASTER_FILL_EVENODD:ASTER_FILL_NONZERO,color,index,s->current_color);
    }
    /* Analytic GPU rounded-box Gaussian shadow (zero CPU blur / zero shadow texture) */
    if (!s->inset && !active && !slice && v->graphics->backend == ASTER_GPU &&
        shape.width > 0.0 && shape.height > 0.0 &&
        fabs(shape.radius[0][0] - shape.radius[0][1]) < 0.01 &&
        fabs(shape.radius[1][0] - shape.radius[1][1]) < 0.01 &&
        fabs(shape.radius[2][0] - shape.radius[2][1]) < 0.01 &&
        fabs(shape.radius[3][0] - shape.radius[3][1]) < 0.01) {
        float sr[4] = { (float)shape.radius[0][0], (float)shape.radius[1][0],
                        (float)shape.radius[2][0], (float)shape.radius[3][0] };
        AsterDrawNode *sdraw = NULL;
        status = aster_draw_rrect_shadow(v->graphics, (float)sx, (float)sy,
                                         (float)shape.width, (float)shape.height,
                                         sr, (float)(s->lengths[2] * 0.5), color, false, &sdraw);
        if (status == ASTER_OK) status = aster_draw_append(group, sdraw);
        return status;
    }
    double scale=v->pixel_ratio;
    shape.width*=scale;shape.height*=scale;
    for(unsigned i=0;i<4;++i){shape.radius[i][0]*=scale;shape.radius[i][1]*=scale;}
    AsterShadowMask owned_mask;const AsterShadowMask *cached_mask=NULL;
    status=shadow_mask_acquire(v,&shape,s->lengths[2]*scale*.5,&owned_mask,&cached_mask);
    if(status!=ASTER_OK)return status;
    const AsterShadowMask *mask=cached_mask?cached_mask:&owned_mask;
    double mx=sx-mask->padding/scale,my=sy-mask->padding/scale;
    AsterRect region=s->inset?(AsterRect){x,y,clip.width,clip.height}:(AsterRect){mx,my,mask->full_width/scale,mask->full_height/scale};
    if(slice)region=intersect(region,*slice);
    AsterRect visible;
    if(view_paint_visible_clip(v,index,false,&visible)){
        AsterRect limited=intersect(region,visible);if(memcmp(&limited,&region,sizeof(region)))view_raster_clipped(v,index);region=limited;
    }
    mx*=scale;my*=scale;
    region=(AsterRect){region.x*scale,region.y*scale,region.width*scale,region.height*scale};
    AsterImage *image=NULL;double ix=0,iy=0;status=aster_shadow_image(v->graphics,mask,mx,my,region,s->inset,color,&image,&ix,&iy);
    AsterDrawNode *draw=NULL;
    if(status==ASTER_OK&&image){
        status=aster_draw_image(v->graphics,image,&draw);
        if(status==ASTER_OK)status=aster_draw_transform(draw,(AsterTransform){1/scale,0,0,1/scale,ix/scale,iy/scale});
        if(status==ASTER_OK)status=aster_draw_append(group,draw);
        if(status==ASTER_OK&&active){
            struct ViewShadowDraw *record=aster_allocate(v->owner,sizeof(*record));if(!record)status=ASTER_NOMEM;
            else{
                AsterShadowMask copy=*mask;
                if(cached_mask && mask->pixels){
                    size_t bytes=(size_t)mask->width*mask->height;
                    copy.pixels=aster_allocate(v->owner,bytes);
                    if(!copy.pixels){aster_free(v->owner,record);status=ASTER_NOMEM;}
                    else memcpy(copy.pixels,mask->pixels,bytes);
                }else owned_mask=(AsterShadowMask){0};
                if(status==ASTER_OK){
                    *record=(struct ViewShadowDraw){.next=v->shadow_draws,.image=image,.mask=copy,.node=index,.x=ix-mx,.y=iy-my,.color=color,.inset=s->inset};
                    v->shadow_draws=record;
                }
            }
        }
    }
    aster_shadow_mask_clear(&owned_mask);return status;
}
AsterStatus view_shadow_paint(AsterView *v,const ViewNode *n,uint32_t index,AsterDrawNode *parent,double radius[4][2],bool inset,bool opaque_background,unsigned edges)
{
    const CssShadowList *list=shadows(n);if(!list)return ASTER_OK;
    AsterRect slice;const AsterRect *limit=NULL;bool any=false;
    for(size_t i=0;i<list->count;++i)any|=list->items[i].inset==inset;
    if(!any)return ASTER_OK;
    if(edges!=(VIEW_EDGE_LEFT|VIEW_EDGE_RIGHT)){
        AsterRect border={n->x,n->y,view_box_border_width(&n->box),view_box_border_height(&n->box)};
        slice=inset?border:view_shadow_bounds(n,border);
        if(!(edges&VIEW_EDGE_RIGHT))slice.width=fmax(0,(double)border.x+border.width-slice.x);
        if(!(edges&VIEW_EDGE_LEFT)){slice.width=fmax(0,(double)slice.x+slice.width-border.x);slice.x=border.x;}
        AsterDrawNode *group=NULL;AsterPath *p=NULL;AsterPathCommand commands[10];double square[4][2]={{0}};
        size_t count=view_round_rect(commands,slice.x,slice.y,slice.width,slice.height,square);
        AsterStatus status=aster_draw_group(v->graphics,&group);
        if(status==ASTER_OK)status=aster_draw_append(parent,group);
        if(status==ASTER_OK)status=make_path(v,commands,count,&p);
        if(status==ASTER_OK)status=aster_draw_clip(group,p,ASTER_FILL_NONZERO);
        if(status!=ASTER_OK)return status;parent=group;limit=&slice;
    }
    for(size_t i=list->count;i>0;--i)if(list->items[i-1].inset==inset){AsterStatus status=paint_one(v,n,index,parent,radius,&list->items[i-1],opaque_background,edges,limit);if(status!=ASTER_OK)return status;}
    return ASTER_OK;
}
static void unlink_shadow_draws_range(AsterView *v,uint32_t first,uint32_t end)
{
    struct ViewShadowDraw **link=&v->shadow_draws;
    while(*link){
        struct ViewShadowDraw *r=*link;
        if(r->node>=first && r->node<end){*link=r->next;aster_shadow_mask_clear(&r->mask);aster_free(v->owner,r);}
        else link=&r->next;
    }
}
static AsterStatus repaint_shadow_slot(AsterView *v,struct ViewShadowSlot *slot)
{
    uint32_t index=slot->node;
    if(index>=v->count || !v->nodes[index].style){v->paint_dirty=true;return ASTER_OK;}
    const ViewNode *n=&v->nodes[index];
    const CssShadowList *list=shadows(n);
    bool need_outset=false,need_inset=false;
    if(list)for(size_t i=0;i<list->count;++i){
        if(list->items[i].inset)need_inset=true;
        else need_outset=true;
    }
    if((need_outset && !slot->outset) || (need_inset && !slot->inset)){
        v->paint_dirty=true;return ASTER_OK;
    }
    if(slot->outset)view_paint_colors_unlink_draw(v,slot->outset);
    if(slot->inset)view_paint_colors_unlink_draw(v,slot->inset);
    unlink_shadow_draws_range(v,index,index+1);
    if(slot->outset)aster_draw_clear_children(slot->outset);
    if(slot->inset)aster_draw_clear_children(slot->inset);
    if(!css_computed_keyword(n->style,CSS_VISIBILITY,"visible"))return ASTER_OK;
    double r[4][2];view_corner_radii(n,r);
    if(view_choice_native(n) && !r[0][0] && !r[0][1] && !r[1][0] && !r[1][1] && !r[2][0] && !r[2][1] && !r[3][0] && !r[3][1]){
        double nr=view_choice_native_radius(n,view_box_border_width(&n->box),view_box_border_height(&n->box));
        for(unsigned i=0;i<4;++i)r[i][0]=r[i][1]=nr;
    }
    bool bg_anim=view_paint_color_active(n->style,CSS_BACKGROUND_COLOR) || (n->style->animation_inherited&8u);
    bool opaque_background=slot->background && view_background_border_clip(n->style) &&
        view_paint_color(n->style,CSS_BACKGROUND_COLOR).a==255 && !bg_anim;
    AsterStatus status=ASTER_OK;
    if(slot->outset)status=view_shadow_paint(v,n,index,slot->outset,r,false,opaque_background,VIEW_EDGE_LEFT|VIEW_EDGE_RIGHT);
    if(status==ASTER_OK && slot->inset)status=view_shadow_paint(v,n,index,slot->inset,r,true,opaque_background,VIEW_EDGE_LEFT|VIEW_EDGE_RIGHT);
    if(status!=ASTER_OK){
        if(slot->outset)view_paint_colors_unlink_draw(v,slot->outset);
        if(slot->inset)view_paint_colors_unlink_draw(v,slot->inset);
        unlink_shadow_draws_range(v,index,index+1);
        if(slot->outset)aster_draw_clear_children(slot->outset);
        if(slot->inset)aster_draw_clear_children(slot->inset);
        v->paint_dirty=true;
    }
    return status;
}
AsterStatus view_shadow_colors(AsterView *v)
{
    if(v->shadow_dirty_count){
        uint8_t handled=0;
        for(struct ViewShadowSlot *s=v->shadow_slots;s;s=s->next){
            for(unsigned k=0;k<v->shadow_dirty_count;++k){
                if(v->shadow_dirty_nodes[k]==s->node){
                    handled|=(uint8_t)(1u<<k);
                    AsterStatus status=repaint_shadow_slot(v,s);
                    if(status!=ASTER_OK){v->shadow_dirty_count=0;return status;}
                    break;
                }
            }
        }
        for(unsigned k=0;k<v->shadow_dirty_count;++k)if(!(handled&(1u<<k))){v->paint_dirty=true;break;}
        v->shadow_dirty_count=0;
        if(v->paint_dirty)return ASTER_OK;
    }
    for(struct ViewShadowDraw *r=v->shadow_draws;r;r=r->next){AsterColor color=view_paint_color(v->nodes[r->node].style,CSS_COLOR);if(!memcmp(&color,&r->color,sizeof(color)))continue;
        AsterStatus status=aster_shadow_image_recolor(r->image,&r->mask,r->x,r->y,r->inset,color);if(status!=ASTER_OK)return status;r->color=color;}
    return ASTER_OK;
}
void view_shadow_unlink_subtree(AsterView *v,uint32_t first,uint32_t end)
{
    unlink_shadow_draws_range(v,first,end);
    struct ViewShadowSlot **slink=&v->shadow_slots;
    while(*slink){
        struct ViewShadowSlot *s=*slink;
        if(s->node>=first && s->node<end){*slink=s->next;aster_free(v->owner,s);}
        else slink=&s->next;
    }
    for(unsigned k=0;k<v->shadow_dirty_count;){
        if(v->shadow_dirty_nodes[k]>=first && v->shadow_dirty_nodes[k]<end)
            v->shadow_dirty_nodes[k]=v->shadow_dirty_nodes[--v->shadow_dirty_count];
        else ++k;
    }
}
void view_shadow_remap_nodes(AsterView *v,uint32_t pos,int32_t delta)
{
    for(struct ViewShadowDraw *r=v->shadow_draws;r;r=r->next)if(r->node>=pos)r->node=(uint32_t)((int32_t)r->node+delta);
    for(struct ViewShadowSlot *s=v->shadow_slots;s;s=s->next)if(s->node>=pos)s->node=(uint32_t)((int32_t)s->node+delta);
    for(unsigned k=0;k<v->shadow_dirty_count;++k)if(v->shadow_dirty_nodes[k]>=pos)v->shadow_dirty_nodes[k]=(uint32_t)((int32_t)v->shadow_dirty_nodes[k]+delta);
}
void view_shadow_clear(AsterView *v)
{
    while(v->shadow_draws){struct ViewShadowDraw *r=v->shadow_draws;v->shadow_draws=r->next;aster_shadow_mask_clear(&r->mask);aster_free(v->owner,r);}
    while(v->shadow_slots){struct ViewShadowSlot *s=v->shadow_slots;v->shadow_slots=s->next;aster_free(v->owner,s);}
    v->shadow_dirty_count=0;
}
