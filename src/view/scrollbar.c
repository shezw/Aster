/* Aster | A S T E R | 2026-11-20
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "scrollbar.h"
#include "control.h"
#include "ui_theme.h"
#include "../css/sparse_style.h"
#include <math.h>

static const CssComputed *bar_style(const AsterView *view,uint32_t i)
{
    if (!i) i=view->nodes[0].first;
    return i==UINT32_MAX?NULL:view->nodes[i].style;
}

bool view_scrollbar_element_classic(const AsterView *view,uint32_t i)
{
    if (!view || !view->owner || view->owner->config.scrollbar_mode!=ASTER_SCROLLBAR_CLASSIC) return false;
    if (!i || i>=view->count) return false;
    const ViewNode *n=&view->nodes[i];
    if (!n->style || n->kind==VIEW_INLINE || n->kind==VIEW_TEXT) return false;
    if (view_replaced(n) || (!n->pseudo && view_control_supported(n->node))) return false;
    if (n->parent==0) return false;
    if (view_node_real(n) && dom_is(n->node,"body") && n->parent!=UINT32_MAX && view->nodes[n->parent].parent==0) {
        const ViewNode *html=&view->nodes[n->parent];
        if (html->style && view_node_real(html) && dom_is(html->node,"html") &&
            css_computed_keyword(html->style,CSS_OVERFLOW_X,"visible") &&
            css_computed_keyword(html->style,CSS_OVERFLOW_Y,"visible"))
            return false;
    }
    return true;
}

unsigned view_scrollbar_width(const AsterView *view,uint32_t i)
{
    const CssComputed *style=bar_style(view,i);
    if (style && css_computed_keyword(style,CSS_SCROLLBAR_WIDTH,"none")) return 0;
    bool thin=style && css_computed_keyword(style,CSS_SCROLLBAR_WIDTH,"thin");
    if (view_scrollbar_element_classic(view,i)) {
        unsigned base=view->owner->config.classic_scrollbar_width ? view->owner->config.classic_scrollbar_width : 15u;
        if (!thin) return base;
        return base<=8u ? (base>1u ? base-1u : 1u) : (base+1u)/2u;
    }
    return thin?4:6;
}

double view_scrollbar_classic_intrinsic_width(const AsterView *view,uint32_t i)
{
    if (!view_scrollbar_element_classic(view,i)) return 0.0;
    unsigned bar_w=view_scrollbar_width(view,i);
    if (!bar_w) return 0.0;
    const CssComputed *s=view->nodes[i].style;
    uint16_t oy=s->values[CSS_OVERFLOW_Y].keyword;
    const CssComputedValue *gv=s->sparse ? css_sparse_value(s,CSS_SCROLLBAR_GUTTER) : NULL;
    bool stable=gv && gv->kind==CSS_COMPUTED_KEYWORD && gv->keyword==1;
    bool fixed_v=(oy==3) || (stable && (oy==1 || oy==4));
    if (!fixed_v) return 0.0;
    return (stable && gv->modifier==1) ? (double)(bar_w*2u) : (double)bar_w;
}

void view_scrollbar_ranges(const AsterView *view,uint32_t i,float out[2])
{
    for (unsigned a=0;a<2;++a) {
        double low,high;
        out[a]=view_scrollbar_axis(view,i,a,&low,&high)?(float)(high-low):-1;
    }
}

void view_scrollbar_layout_changed(AsterView *view)
{
    for (size_t i=0;!view->damage_all && i<view->paint_count;++i) {
        ViewPaintItem *item=&view->paint_items[i];
        if (item->kind!=VIEW_PAINT_SCROLLBAR) continue;
        if (item->node && view_hidden_by_opacity(view,item->node)) continue;
        float now[2];
        view_scrollbar_ranges(view,item->node,now);
        if(now[0]!=item->scrollbar_range[0] || now[1]!=item->scrollbar_range[1]){
            view_damage_scroll(view,item->node);view->paint_dirty=true;
        }
    }
}

/* Overlay tracks do not consume CSS layout space. Classic element scrollbars
 * occupy their reserved gutter strip between the inner border edge and the
 * scrollport. Keep the handle usable for long documents and leave a corner
 * gap between perpendicular tracks. */
bool view_scrollbar_geometry(const AsterView *view,uint32_t i,unsigned axis,ViewScrollbar *bar)
{
    if (!view_scrollbar_axis(view,i,axis,&bar->minimum,&bar->maximum)) return false;
    const ViewNode *n=&view->nodes[i];
    AsterRect port=i ? view_padding_rect(n) : (AsterRect){0,0,view->width,view->height};
    const CssComputed *style=bar_style(view,i);
    bool rtl=style && css_computed_keyword(style,CSS_DIRECTION,"rtl");
    double width=view_scrollbar_width(view,i);
    double reserved=0.0;
    if (view_scrollbar_element_classic(view,i)) {
        reserved=(double)(axis ? n->box.scrollbar[rtl?VIEW_LEFT:VIEW_RIGHT] : n->box.scrollbar[VIEW_BOTTOM]);
    }
    if (reserved>0.0) {
        double inner_x=n->x+n->box.border[VIEW_LEFT];
        double inner_y=n->y+n->box.border[VIEW_TOP];
        double inner_w=view_box_border_width(&n->box)-n->box.border[VIEW_LEFT]-n->box.border[VIEW_RIGHT];
        double inner_h=view_box_border_height(&n->box)-n->box.border[VIEW_TOP]-n->box.border[VIEW_BOTTOM];
        double length=0.0;
        if (axis) {
            double bottom_cut=(double)n->box.scrollbar[VIEW_BOTTOM];
            length=inner_h-bottom_cut;
            if (length<=0.0) return false;
            bar->track=(AsterRect){rtl ? inner_x : inner_x+inner_w-reserved,inner_y,reserved,length};
        } else {
            double left_cut=(double)n->box.scrollbar[VIEW_LEFT];
            double right_cut=(double)n->box.scrollbar[VIEW_RIGHT];
            length=inner_w-left_cut-right_cut;
            if (length<=0.0) return false;
            bar->track=(AsterRect){inner_x+left_cut,inner_y+inner_h-reserved,length,reserved};
        }
        bar->page=axis?port.height:port.width;
        double range=bar->maximum-bar->minimum;
        double total=bar->page+range;
        bar->thumb_length=fmin(length,fmax(18.0,total>0.0 ? length*bar->page/total : length));
        bar->travel=fmax(0.0,length-bar->thumb_length);
        double left,top;
        view_scroll_offset(view,i,&left,&top);
        bar->position=range>0.0 ? bar->travel*((axis?top:left)-bar->minimum)/range : 0.0;
        return true;
    }
    double other_min,other_max;
    double corner=view_scrollbar_axis(view,i,1-axis,&other_min,&other_max)?width+2:0;
    double length=(axis?port.height:port.width)-4-corner;
    if (length<=0 || (axis?port.width:port.height)<width+2) return false;
    if (axis) bar->track=(AsterRect){rtl?port.x+2:port.x+port.width-width-2,port.y+2,width,length};
    else bar->track=(AsterRect){port.x+2+(rtl?corner:0),port.y+port.height-width-2,length,width};
    bar->page=axis?port.height:port.width;
    double range=bar->maximum-bar->minimum;
    bar->thumb_length=fmin(length,fmax(18,length*bar->page/(bar->page+range)));
    bar->travel=length-bar->thumb_length;
    double left,top;
    view_scroll_offset(view,i,&left,&top);
    bar->position=range?bar->travel*((axis?top:left)-bar->minimum)/range:0;
    return true;
}

bool view_scrollbar_hit(const AsterView *view,uint32_t i,double x,double y,unsigned *axis,double *along)
{
    if (i && !view_local_point(view,i,&x,&y)) return false;
    for (unsigned a=0;a<2;++a) {
        ViewScrollbar bar;
        if (!view_scrollbar_geometry(view,i,a,&bar)) continue;
        AsterRect t=bar.track;
        if (x<t.x || y<t.y || x>=t.x+t.width || y>=t.y+t.height) continue;
        *axis=a; *along=a?y-t.y:x-t.x;
        return true;
    }
    return false;
}

AsterStatus view_scrollbar_transform(const AsterView *view,uint32_t i,unsigned axis,AsterDrawNode *thumb)
{
    ViewScrollbar bar;
    if (!view_scrollbar_geometry(view,i,axis,&bar)) return aster_draw_opacity(thumb,0);
    float offset=(float)bar.position;
    return aster_draw_transform(thumb,(AsterTransform){1,0,0,1,axis?0:offset,axis?offset:0});
}

static AsterStatus rounded_rect(AsterView *view,AsterDrawNode *parent,AsterRect rect,float radius,AsterColor color,AsterDrawNode **out)
{
    AsterPath *path=NULL;
    AsterStatus status=aster_path_create(view->graphics,&path);
    if (status==ASTER_OK) status=aster_path_round_rect(path,(float)rect.x,(float)rect.y,(float)rect.width,(float)rect.height,radius);
    AsterPathStyle style={.fill={.kind=ASTER_BRUSH_SOLID,.color=color}};
    if (status==ASTER_OK) status=aster_draw_path(view->graphics,path,&style,out);
    if (status==ASTER_OK) status=aster_draw_append(parent,*out);
    return status;
}

static AsterStatus rounded(AsterView *view,AsterDrawNode *parent,AsterRect rect,AsterColor color,AsterDrawNode **out)
{
    return rounded_rect(view,parent,rect,(float)(fmin(rect.width,rect.height)*.5),color,out);
}

AsterStatus view_scrollbar_paint(AsterView *view,uint32_t i,AsterDrawNode *parent)
{
    if (i && !css_computed_keyword(view->nodes[i].style,CSS_VISIBILITY,"visible")) return ASTER_OK;
    const CssComputed *style=bar_style(view,i);
    const AsterUiTheme *t=aster_ui_theme_for_style(view,style);
    bool classic_el=view_scrollbar_element_classic(view,i);
    bool rtl=style && css_computed_keyword(style,CSS_DIRECTION,"rtl");
    bool painted_classic[2]={false,false};
    AsterColor classic_track=t->scrollbar_track.a ? t->scrollbar_track : t->surface_recessed;
    for (unsigned axis=0;axis<2;++axis) {
        ViewScrollbar bar;
        if (!view_scrollbar_geometry(view,i,axis,&bar)) continue;
        AsterDrawNode *draw=NULL;
        AsterStatus status=ASTER_OK;
        double reserved=classic_el ? (double)(axis ? view->nodes[i].box.scrollbar[rtl?VIEW_LEFT:VIEW_RIGHT]
                                                   : view->nodes[i].box.scrollbar[VIEW_BOTTOM]) : 0.0;
        if (reserved>0.0) {
            painted_classic[axis]=true;
            if (classic_track.a) {
                status=rounded_rect(view,parent,bar.track,0.0f,classic_track,&draw);
                if (status!=ASTER_OK) return status;
            }
            if (!bar.travel) continue;
            double inset=fmin(2.0,reserved*0.25);
            AsterRect thumb=bar.track;
            if (axis) {
                thumb.x+=inset;
                thumb.width=fmax(1.0,thumb.width-2.0*inset);
                thumb.height=bar.thumb_length;
            } else {
                thumb.y+=inset;
                thumb.height=fmax(1.0,thumb.height-2.0*inset);
                thumb.width=bar.thumb_length;
            }
            status=rounded(view,parent,thumb,t->scrollbar_thumb,&draw);
            if (status==ASTER_OK) status=view_scrollbar_bind(view,i,axis,draw);
            if (status!=ASTER_OK) return status;
            continue;
        }
        if (t->scrollbar_track.a) {
            status=rounded(view,parent,bar.track,t->scrollbar_track,&draw);
            if (status!=ASTER_OK) return status;
        }
        if (!bar.travel) continue;
        AsterRect thumb=bar.track;
        if (axis) thumb.height=bar.thumb_length; else thumb.width=bar.thumb_length;
        status=rounded(view,parent,thumb,t->scrollbar_thumb,&draw);
        if (status==ASTER_OK) status=view_scrollbar_bind(view,i,axis,draw);
        if (status!=ASTER_OK) return status;
    }
    if (painted_classic[0] && painted_classic[1] && classic_track.a) {
        const ViewNode *n=&view->nodes[i];
        double cw=(double)n->box.scrollbar[rtl?VIEW_LEFT:VIEW_RIGHT];
        double ch=(double)n->box.scrollbar[VIEW_BOTTOM];
        if (cw>0.0 && ch>0.0) {
            double inner_x=n->x+n->box.border[VIEW_LEFT];
            double inner_y=n->y+n->box.border[VIEW_TOP];
            double inner_w=view_box_border_width(&n->box)-n->box.border[VIEW_LEFT]-n->box.border[VIEW_RIGHT];
            double inner_h=view_box_border_height(&n->box)-n->box.border[VIEW_TOP]-n->box.border[VIEW_BOTTOM];
            AsterRect corner={rtl?inner_x:inner_x+inner_w-cw,inner_y+inner_h-ch,cw,ch};
            AsterDrawNode *draw=NULL;
            AsterStatus status=rounded_rect(view,parent,corner,0.0f,classic_track,&draw);
            if (status!=ASTER_OK) return status;
        }
    }
    return ASTER_OK;
}
