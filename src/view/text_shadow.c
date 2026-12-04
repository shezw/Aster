/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "text_shadow.h"
#include "../css/shadow.h"
#include "../text/coverage.h"
#include "../graphics/shadow_mask.h"
#include <math.h>
#include <limits.h>
struct ViewTextShadowDraw {
    struct ViewTextShadowDraw *next;
    AsterImage *image;
    AsterShadowMask mask;
    uint32_t node;
    double x,y;
    AsterColor color;
};
static const CssShadowList *shadows(const CssComputed *style)
{return style->values[CSS_TEXT_SHADOW].kind==CSS_COMPUTED_SHADOW?style->values[CSS_TEXT_SHADOW].data.shadow:NULL;}
static AsterColor color(const CssComputed *style,const CssShadow *s)
{
    if(s->current_color)return view_paint_color(style,CSS_COLOR);
    return (AsterColor){(uint8_t)lroundf(s->color[0]*255),(uint8_t)lroundf(s->color[1]*255),(uint8_t)lroundf(s->color[2]*255),(uint8_t)lroundf(s->color[3]*255)};
}
static AsterRect intersect(AsterRect a,AsterRect b)
{double x=fmax(a.x,b.x),y=fmax(a.y,b.y),right=fmin((double)a.x+a.width,(double)b.x+b.width),bottom=fmin((double)a.y+a.height,(double)b.y+b.height);return (AsterRect){x,y,fmax(0,right-x),fmax(0,bottom-y)};}
static AsterRect source_clip(AsterRect visible,double x,double y,const CssShadow *s)
{
    double pad=2*s->lengths[2]+3;
    return (AsterRect){visible.x-x-s->lengths[0]-pad,visible.y-y-s->lengths[1]-pad,visible.width+2*pad,visible.height+2*pad};
}
bool view_text_shadow_visible(const AsterView *v,const ViewPaintItem *item,AsterRect visible)
{
    const CssShadowList *list=shadows(v->nodes[item->node].style);if(!list)return false;
    const ViewParagraph *p=item->paragraph;double x,y;view_inline_shift(v,item->node,p->parent,&x,&y);
    for(size_t i=0;i<list->count;++i){AsterRect clip=source_clip(visible,p->x+x,p->y+y,list->items+i);
        for(size_t run=0;run<p->count;++run)if(p->runs[run].node==item->node&&aster_text_span_may_intersect(p->layout,(uint32_t)run,clip))return true;
    }
    return false;
}
static AsterStatus paint(AsterView *v,uint32_t node,const CssComputed *style,AsterDrawNode *parent,AsterTextLayout *layout,const AsterTextPaint *paints,size_t count,double x,double y,const AsterRect *label_clip)
{
    const ViewNode *n=v->nodes+node;const CssShadowList *list=shadows(style);if(!list)return ASTER_OK;
    AsterRect visible;bool limited=view_paint_visible_clip(v,node,false,&visible);
    if(label_clip){AsterRect local=*label_clip;local.x+=x;local.y+=y;visible=limited?intersect(visible,local):local;limited=true;}
    if(limited&&(!visible.width||!visible.height)){view_raster_clipped(v,node);return ASTER_OK;}
    for(size_t at=list->count;at>0;--at){const CssShadow *s=&list->items[at-1];AsterColor ink=color(style,s);
        bool active=s->current_color&&style==n->style&&view_paint_color_active(style,CSS_COLOR);if(!ink.a&&!active)continue;
        AsterRect source;
        if(limited){source=source_clip(visible,x,y,s);
            /* The text rasterizer has a bounded integer coordinate domain.
             * A huge displaced shadow outside that domain contributes no ink. */
            const double bound=INT_MAX/4-4;
            source=intersect(source,(AsterRect){-bound,-bound,2*bound,2*bound});
            if(!source.width||!source.height){view_raster_clipped(v,node);continue;}
        }
        const double scale=v->pixel_ratio;
        TextCoverage coverage;AsterStatus status=text_scene_coverage(v->graphics,layout,paints,count,limited?&source:NULL,&coverage);
        if(status!=ASTER_OK)return status;if(coverage.clipped)view_raster_clipped(v,node);
        if(!coverage.pixels){text_coverage_clear(&coverage);continue;}
        double mx=(x+s->lengths[0])*scale+coverage.x,my=(y+s->lengths[1])*scale+coverage.y;
        AsterShadowMask mask={0};
        if(!s->lengths[2]){
            mask=(AsterShadowMask){.owner=v->owner,.pixels=coverage.pixels,.width=coverage.width,.height=coverage.height,.full_width=coverage.width,.full_height=coverage.height};coverage.pixels=NULL;
        }else status=aster_shadow_mask_from_coverage(v->owner,coverage.pixels,coverage.width,coverage.height,s->lengths[2]*scale*.5,&mask);
        text_coverage_clear(&coverage);if(status!=ASTER_OK)return status;
        mx-=mask.padding;my-=mask.padding;
        AsterRect region={mx,my,mask.full_width,mask.full_height};
        if(limited){AsterRect cut=intersect(region,(AsterRect){visible.x*scale,visible.y*scale,visible.width*scale,visible.height*scale});if(memcmp(&cut,&region,sizeof(cut)))view_raster_clipped(v,node);region=cut;}
        AsterImage *image=NULL;double ix=0,iy=0;
        status=aster_shadow_image(v->graphics,&mask,mx,my,region,false,ink,&image,&ix,&iy);
        if(status==ASTER_OK&&image){AsterDrawNode *draw=NULL;status=aster_draw_image(v->graphics,image,&draw);
            if(status==ASTER_OK)status=aster_draw_transform(draw,(AsterTransform){1/scale,0,0,1/scale,ix/scale,iy/scale});
            if(status==ASTER_OK)status=aster_draw_append(parent,draw);
            if(status==ASTER_OK&&active){
                struct ViewTextShadowDraw *record=aster_allocate(v->owner,sizeof(*record));if(!record)status=ASTER_NOMEM;
                else{*record=(struct ViewTextShadowDraw){.next=v->text_shadow_draws,.image=image,.mask=mask,.node=node,.x=ix-mx,.y=iy-my,.color=ink};v->text_shadow_draws=record;mask=(AsterShadowMask){0};}
            }
        }
        aster_shadow_mask_clear(&mask);if(status!=ASTER_OK)return status;
    }
    return ASTER_OK;
}
AsterStatus view_text_shadow_paragraph(AsterView *v,const ViewPaintItem *item,AsterDrawNode *parent)
{
    if(!shadows(v->nodes[item->node].style))return ASTER_OK;ViewParagraph *p=item->paragraph;
    AsterStatus status=view_text_paints(v,p,item->node,true);
    return status==ASTER_OK?paint(v,item->node,v->nodes[item->node].style,parent,view_ink_layout(p),v->text_paints,p->count,p->x,p->y,NULL):status;
}
AsterStatus view_text_shadow_label(AsterView *v,uint32_t node,const CssComputed *style,AsterDrawNode *parent,AsterTextLayout *layout,AsterRect clip,double x,double y)
{return paint(v,node,style,parent,layout,NULL,0,x,y,&clip);}
AsterStatus view_text_shadow_colors(AsterView *v)
{
    for(struct ViewTextShadowDraw *r=v->text_shadow_draws;r;r=r->next){AsterColor ink=view_paint_color(v->nodes[r->node].style,CSS_COLOR);if(!memcmp(&ink,&r->color,sizeof(ink)))continue;
        AsterStatus status=aster_shadow_image_recolor(r->image,&r->mask,r->x,r->y,false,ink);if(status!=ASTER_OK)return status;r->color=ink;}
    return ASTER_OK;
}
void view_text_shadow_unlink_range(AsterView *v,uint32_t first,uint32_t end)
{
    struct ViewTextShadowDraw **link=&v->text_shadow_draws;
    while(*link){
        struct ViewTextShadowDraw *r=*link;
        if(r->node>=first && r->node<end){*link=r->next;aster_shadow_mask_clear(&r->mask);aster_free(v->owner,r);}
        else link=&r->next;
    }
}
void view_text_shadow_remap_nodes(AsterView *v,uint32_t pos,int32_t delta)
{
    for(struct ViewTextShadowDraw *r=v->text_shadow_draws;r;r=r->next)if(r->node>=pos)r->node=(uint32_t)((int32_t)r->node+delta);
}
void view_text_shadow_clear(AsterView *v)
{while(v->text_shadow_draws){struct ViewTextShadowDraw *r=v->text_shadow_draws;v->text_shadow_draws=r->next;aster_shadow_mask_clear(&r->mask);aster_free(v->owner,r);}}
