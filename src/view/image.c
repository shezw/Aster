/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "view_internal.h"
#include "image.h"
#include "media_internal.h"
#include "../dom/canvas.h"
#include "control.h"
#if SVG_ENABLE
#include "../svg/length.h"
#if XML_ENABLE
#include "../svg/image_style.h"
#endif
#endif
#include <math.h>
/* Alternative text shares the normal font/shape/raster path. A run-less
 * paragraph owns it so the existing layout teardown handles errors as well. */
static AsterStatus alternative(AsterView *v,ViewNode *n)
{
    if(view_svg(n) || dom_is(n->node,"canvas") || dom_is(n->node,"video")
#if ENABLE_IFRAME
       || dom_is(n->node,"iframe")
#endif
       || dom_image_has_content(n->node) || n->paragraphs)return ASTER_OK;
    AsterStringView raw=dom_control_attr(n->node,"alt",NULL);
    if(!raw.length && dom_image_input(n->node))raw=(AsterStringView){"Submit",6};
    if(!raw.length)return ASTER_OK;
    uint32_t fonts[32];AsterTextStyle style;
    HtmlBuffer text={0};AsterStatus status=view_control_display(v->owner,raw,false,&text);
    if(status==ASTER_OK)status=view_fonts_style(v->fonts,n->style,NULL,fonts,32,&style);
    if(status!=ASTER_OK){html_buffer_free(v->owner,&text);return status;}
    AsterTextLayout *layout=NULL;style.nowrap=true;style.pixel_metrics=true;
    if(status==ASTER_OK)status=view_fonts_layout(v->fonts,n->style,html_string(&text),text.length,&style,&layout);
    html_buffer_free(v->owner,&text);if(status!=ASTER_OK)return status;
    ViewParagraph *p=aster_allocate(v->owner,sizeof(*p));
    if(!p){aster_text_layout_destroy(layout);return ASTER_NOMEM;}
    *p=(ViewParagraph){.layout=layout,.empty=true};n->paragraphs=n->paragraphs_tail=p;return ASTER_OK;
}
static bool image_size_depends_on_resource(const ViewNode *box)
{
    const CssComputed *s=box->style;
    if(!s || s->values[CSS_WIDTH].kind!=CSS_COMPUTED_NUMBER ||
       s->values[CSS_HEIGHT].kind!=CSS_COMPUTED_NUMBER)return true;
    const CssProperty limits[]={CSS_MIN_WIDTH,CSS_MAX_WIDTH,CSS_MIN_HEIGHT,CSS_MAX_HEIGHT};
    for(size_t i=0;i<sizeof(limits)/sizeof(*limits);++i){
        CssProperty p=limits[i];
        if(css_computed_keyword(s,p,"min-content") || css_computed_keyword(s,p,"max-content") ||
           css_computed_keyword(s,p,"fit-content"))return true;
    }
    return false;
}
void view_image_changed(void *opaque,AsterNode *node)
{
    AsterView *v=opaque;
    ++v->image_change_gen;
    if(!node->view_slot || node->view_slot>v->count)return;
    uint32_t idx=node->view_slot-1;
    ViewNode *box=&v->nodes[idx];
    bool hidden=view_hidden_by_opacity(v,idx);
    if(!hidden){
        view_damage_node(v,node);
        v->paint_dirty=true;
    }
    /* Intrinsic measurements can contribute to flex and shrink-to-fit ancestors.
     * Rebuild fallback text on errors; fixed-size decoded images only need paint. */
    if(!dom_image_has_content(node) || image_size_depends_on_resource(box)){
        v->image_layout_dirty=v->dirty=true;
        if(!hidden)view_damage_full(v);
    }
}
static AsterStatus natural_size(AsterView *v,ViewNode *n,double basis,double *w,double *h,double *ratio)
{
    if(dom_is(n->node,"canvas")){*w=dom_canvas_dimension(n->node,false);*h=dom_canvas_dimension(n->node,true);*ratio=*h>0?*w / *h:0;return ASTER_OK;}
#if ENABLE_IFRAME
    if(dom_is(n->node,"iframe")){*w=300;*h=150;*ratio=0;return ASTER_OK;}
#endif
    if(dom_is(n->node,"video")){
        uint32_t vw=0,vh=0;
        if(aster_media_video_query(v->owner,n->node,&vw,&vh,NULL) && vw && vh){*w=vw;*h=vh;}
        else if(dom_image_has_content(n->node)){
            AsterImageSize psize=aster_bitmap_natural_size(dom_image_bitmap(n->node));
            if(psize.width && psize.height){
                *w=dom_image_css_length(n->node,psize.width);
                *h=dom_image_css_length(n->node,psize.height);
            }else{*w=300;*h=150;}
        }else {*w=300;*h=150;}
        *ratio=*h>0?*w / *h:0;
        return ASTER_OK;
    }
#if SVG_ENABLE
#if XML_ENABLE
    AsterDocument *image=dom_image_vector(n->node);
    if(image){
        AsterStatus status=svg_image_intrinsic(image,w,h,ratio);if(status!=ASTER_OK)return status;
        *w=dom_image_css_length(n->node,*w);*h=dom_image_css_length(n->node,*h);
        if(isnan(*w) && !isnan(*h) && *ratio>0)*w=*h * *ratio;
        if(isnan(*h) && !isnan(*w) && *ratio>0)*h=*w / *ratio;
        if(isnan(*w))*w=*ratio>0?(isfinite(basis)?fmax(0,basis):fmin(300,150 * *ratio)):300;
        if(isnan(*h))*h=*ratio>0?*w / *ratio:150;
        return ASTER_OK;
    }
#endif
    if(view_svg(n)){
        CssNumericContext c=svg_length_context(n->style,v->count>1?v->nodes[1].style:NULL,v->width,v->height);
        AsterStatus status=svg_intrinsic_size(v->owner,n->node,&c,w,h,ratio);if(status!=ASTER_OK)return status;
        if(isnan(*w) && !isnan(*h) && *ratio>0)*w=*h * *ratio;
        if(isnan(*h) && !isnan(*w) && *ratio>0)*h=*w / *ratio;
        if(isnan(*w))*w=*ratio>0 && isfinite(basis)?fmax(0,basis):300;
        if(isnan(*h))*h=*ratio>0?*w / *ratio:150;
        return ASTER_OK;
    }
#else
    (void)v;(void)basis;
#endif
    AsterImageSize size=aster_bitmap_natural_size(dom_image_bitmap(n->node));
    *w=dom_image_css_length(n->node,size.width);*h=dom_image_css_length(n->node,size.height);*ratio=size.height?(double)size.width/size.height:0;
    if(!size.width && n->paragraphs){AsterTextMetrics m=aster_text_metrics(n->paragraphs->layout);*w=m.width;*h=m.height;}
    return ASTER_OK;
}
static double decoration(const CssComputed *s,double basis,bool vertical)
{
    unsigned first=vertical?VIEW_TOP:VIEW_LEFT,second=vertical?VIEW_BOTTOM:VIEW_RIGHT;
    return css_computed_length(s,(CssProperty)(CSS_PADDING_TOP+first),basis,0)+css_computed_length(s,(CssProperty)(CSS_PADDING_TOP+second),basis,0)+
        css_computed_length(s,(CssProperty)(CSS_BORDER_TOP_WIDTH+first),basis,0)+css_computed_length(s,(CssProperty)(CSS_BORDER_TOP_WIDTH+second),basis,0);
}
static double dimension(const CssComputed *s,CssProperty p,double basis,double extra,double intrinsic)
{
    if(css_computed_keyword(s,p,"min-content") || css_computed_keyword(s,p,"max-content") || css_computed_keyword(s,p,"fit-content"))return intrinsic;
    double value=css_computed_length(s,p,basis,0);
    return isnan(value)?value:fmax(0,value-(css_computed_keyword(s,CSS_BOX_SIZING,"border-box")?extra:0));
}
static double clamp(double n,double low,double high){return fmax(low,fmin(high,n));}
static AsterStatus dimensions(AsterView *v,ViewNode *n,double wb,double hb,const ViewOverride *override,double *width,double *height)
{
    const CssComputed *s=n->style;double iw,ih,ratio;AsterStatus status=natural_size(v,n,wb,&iw,&ih,&ratio);if(status!=ASTER_OK)return status;
    double dx=decoration(s,isnan(wb)?0:wb,false),dy=decoration(s,isnan(wb)?0:wb,true);
    double w=dimension(s,CSS_WIDTH,wb,dx,iw),h=dimension(s,CSS_HEIGHT,hb,dy,ih);
    if(override && !isnan(override->width))w=override->width;
    if(override && !isnan(override->height))h=override->height;
    bool aw=isnan(w),ah=isnan(h);
    double minw=dimension(s,CSS_MIN_WIDTH,wb,dx,iw),maxw=dimension(s,CSS_MAX_WIDTH,wb,dx,iw);
    double minh=dimension(s,CSS_MIN_HEIGHT,hb,dy,ih),maxh=dimension(s,CSS_MAX_HEIGHT,hb,dy,ih);
    if(isnan(minw))minw=0;if(isnan(maxw))maxw=INFINITY;if(isnan(minh))minh=0;if(isnan(maxh))maxh=INFINITY;
    maxw=fmax(minw,maxw);maxh=fmax(minh,maxh);
    bool border_box;double natural=ratio;
    ratio=view_preferred_ratio(s,natural,&border_box);
    if(aw && ah){
        w=iw;
        h=ratio>0 && (ratio!=natural || border_box)?view_ratio_size(w,ratio,false,dx,dy,border_box):ih;
    }
    else if(aw){h=clamp(h,minh,maxh);w=ratio>0?view_ratio_size(h,ratio,true,dx,dy,border_box):iw;}
    else if(ah){w=clamp(w,minw,maxw);h=ratio>0?view_ratio_size(w,ratio,false,dx,dy,border_box):ih;}
    /* CSS2.2 10.4: paired automatic dimensions retain the natural ratio under
     * min/max constraints except when the constraints themselves conflict. */
    if(aw && ah && ratio>0 && w>0 && h>0){
        double original_w=w,original_h=h;
        if((w<minw && h>maxh) || (w>maxw && h<minh)){w=clamp(w,minw,maxw);h=clamp(h,minh,maxh);}
        else if(w>maxw || h>maxh){double scale=fmin(maxw/w,maxh/h);w=fmax(minw,original_w*scale);h=fmax(minh,original_h*scale);}
        else if(w<minw || h<minh){double scale=fmax(minw/w,minh/h);w=fmin(maxw,original_w*scale);h=fmin(maxh,original_h*scale);}
    }
    *width=clamp(w,minw,maxw);*height=clamp(h,minh,maxh);
    return ASTER_OK;
}
AsterStatus view_image_intrinsics(AsterView *v,ViewNode *n)
{
    AsterStatus status=alternative(v,n);if(status!=ASTER_OK)return status;
    double width,height,ratio;status=natural_size(v,n,NAN,&width,&height,&ratio);if(status!=ASTER_OK)return status;
    if(n->style->values[CSS_ASPECT_RATIO].kind==CSS_COMPUTED_RATIO){
        status=dimensions(v,n,NAN,NAN,NULL,&width,&height);
        if(status!=ASTER_OK)return status;
    }else if(ratio>0){
        double dy=decoration(n->style,0,true),h=dimension(n->style,CSS_HEIGHT,NAN,dy,height);
        double low=dimension(n->style,CSS_MIN_HEIGHT,NAN,dy,height),high=dimension(n->style,CSS_MAX_HEIGHT,NAN,dy,height);
        if(isnan(h))h=height;if(isnan(low))low=0;if(isnan(high))high=INFINITY;
        width=clamp(h,low,high)*ratio;
    }
    n->min_content=n->max_content=width;n->intrinsics_valid=true;return ASTER_OK;
}
AsterStatus view_image_layout(AsterView *v,ViewNode *n,double width,double height,const ViewOverride *override,bool normal_block)
{
    AsterStatus status=alternative(v,n);if(status!=ASTER_OK)return status;
    status=dimensions(v,n,width,height,override,&n->box.content_width,&n->box.content_height);if(status!=ASTER_OK)return status;n->box.height_definite=true;
    /* Only an in-flow block distributes remaining inline space to its margins.
     * A float keeps its actual margin box for placement and line wrapping. */
    if(normal_block){
        double left=css_computed_length(n->style,CSS_MARGIN_LEFT,width,0),right=css_computed_length(n->style,CSS_MARGIN_RIGHT,width,0);
        double extra=width-view_box_border_width(&n->box)-(isnan(left)?0:left)-(isnan(right)?0:right);
        n->box.margin[VIEW_LEFT]=isnan(left)?0:left;n->box.margin[VIEW_RIGHT]=isnan(right)?0:right;
        if(extra>=0 && (isnan(left)||isnan(right))){
            if(isnan(left)&&isnan(right))n->box.margin[VIEW_LEFT]=n->box.margin[VIEW_RIGHT]=extra/2;
            else n->box.margin[isnan(left)?VIEW_LEFT:VIEW_RIGHT]=extra;
        }else {bool rtl=n->parent && n->parent!=UINT32_MAX && css_computed_keyword(v->nodes[n->parent].style,CSS_DIRECTION,"rtl");n->box.margin[rtl?VIEW_LEFT:VIEW_RIGHT]+=extra;}
    }
    n->first_baseline=n->baseline=view_box_border_height(&n->box)+n->box.margin[VIEW_BOTTOM];n->has_baseline=true;n->through=false;return ASTER_OK;
}
