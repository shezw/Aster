/* Aster | A S T E R | 2026-11-20
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "scrollbar.h"
#include "ui_theme.h"
#include <math.h>

static const CssComputed *bar_style(const AsterView *view,uint32_t i)
{
    if (!i) i=view->nodes[0].first;
    return i==UINT32_MAX?NULL:view->nodes[i].style;
}

unsigned view_scrollbar_width(const AsterView *view,uint32_t i)
{
    const CssComputed *style=bar_style(view,i);
    if (style && css_computed_keyword(style,CSS_SCROLLBAR_WIDTH,"none")) return 0;
    return style && css_computed_keyword(style,CSS_SCROLLBAR_WIDTH,"thin")?4:6;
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

/* Overlay tracks do not consume CSS layout space. Keep the handle usable
 * for long documents and leave a gap between perpendicular tracks. */
bool view_scrollbar_geometry(const AsterView *view,uint32_t i,unsigned axis,ViewScrollbar *bar)
{
    if (!view_scrollbar_axis(view,i,axis,&bar->minimum,&bar->maximum)) return false;
    const ViewNode *n=&view->nodes[i];
    AsterRect port={n->x+n->box.border[VIEW_LEFT],n->y+n->box.border[VIEW_TOP],
        n->box.content_width+n->box.padding[VIEW_LEFT]+n->box.padding[VIEW_RIGHT],
        n->box.content_height+n->box.padding[VIEW_TOP]+n->box.padding[VIEW_BOTTOM]};
    if (!i) port=(AsterRect){0,0,view->width,view->height};
    const CssComputed *style=bar_style(view,i);
    bool rtl=style && css_computed_keyword(style,CSS_DIRECTION,"rtl");
    double width=view_scrollbar_width(view,i);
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

static AsterStatus rounded(AsterView *view,AsterDrawNode *parent,AsterRect rect,AsterColor color,AsterDrawNode **out)
{
    AsterPath *path=NULL;
    float radius=(float)(fmin(rect.width,rect.height)*.5);
    AsterStatus status=aster_path_create(view->graphics,&path);
    if (status==ASTER_OK) status=aster_path_round_rect(path,(float)rect.x,(float)rect.y,(float)rect.width,(float)rect.height,radius);
    AsterPathStyle style={.fill={.kind=ASTER_BRUSH_SOLID,.color=color}};
    if (status==ASTER_OK) status=aster_draw_path(view->graphics,path,&style,out);
    if (status==ASTER_OK) status=aster_draw_append(parent,*out);
    return status;
}

AsterStatus view_scrollbar_paint(AsterView *view,uint32_t i,AsterDrawNode *parent)
{
    if (i && !css_computed_keyword(view->nodes[i].style,CSS_VISIBILITY,"visible")) return ASTER_OK;
    const AsterUiTheme *t=aster_ui_theme_for_style(view,bar_style(view,i));
    for (unsigned axis=0;axis<2;++axis) {
        ViewScrollbar bar;
        if (!view_scrollbar_geometry(view,i,axis,&bar)) continue;
        AsterDrawNode *draw=NULL;
        AsterStatus status=ASTER_OK;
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
    return ASTER_OK;
}
