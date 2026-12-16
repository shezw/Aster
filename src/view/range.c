/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "control.h"
#include "background_paint.h"
#include "number.h"
#include "ui_theme.h"
#include <math.h>
bool view_range(const AsterNode *n)
{return n&&dom_is(n,"input")&&dom_input_type(n)==DOM_INPUT_RANGE;}
bool view_range_usable(AsterView *v,AsterNode *n)
{return view_range(n)&&n->document==v->document&&view_ancestor(v->document->root,n)&&!view_disabled(n);}
typedef struct { double x,y,width,height,diameter,travel;bool rtl; } RangeGeometry;
static RangeGeometry geometry(const ViewNode *n)
{
    RangeGeometry r={.x=n->x+n->box.border[VIEW_LEFT]+n->box.padding[VIEW_LEFT],.y=n->y+n->box.border[VIEW_TOP]+n->box.padding[VIEW_TOP],
        .width=n->box.content_width,.height=n->box.content_height,.rtl=css_computed_keyword(n->style,CSS_DIRECTION,"rtl")};
    r.diameter=r.width>0&&r.height>0?fmin(VIEW_RANGE_THUMB_SIZE,r.width):0;
    r.travel=fmax(0,r.width-r.diameter);return r;
}
static bool range_custom_track(const ViewNode *n)
{
    if(!n||!n->style||!css_computed_keyword(n->style,CSS_APPEARANCE,"none"))return false;
    if(view_paint_color(n->style,CSS_BACKGROUND_COLOR).a!=0 || view_background_images(n->style))return true;
    for(unsigned s=0;s<4;++s)if(n->box.border[s]>0)return true;
    return false;
}
AsterRect view_range_bounds(const ViewNode *n,AsterRect bounds)
{
    if(!n||!view_range(n->node))return bounds;
    RangeGeometry r=geometry(n);
    if(r.diameter<=0)return bounds;
    double cy=r.y+r.height/2,half=r.diameter/2;
    double top=fmin(bounds.y,cy-half-1),bottom=fmax(bounds.y+bounds.height,cy+half+2);
    double left=fmin(bounds.x,r.x-1),right=fmax(bounds.x+bounds.width,r.x+r.width+1);
    return (AsterRect){left,top,right-left,bottom-top};
}
static double proportion(double value,const DomNumberConstraints *c)
{
    if(c->maximum<=c->minimum)return 0;
    double span=c->maximum-c->minimum;
    double p=isfinite(span)?(value-c->minimum)/span:(value/2-c->minimum/2)/(c->maximum/2-c->minimum/2);
    return fmin(1,fmax(0,p));
}
typedef struct ViewRangeDraw {
    struct ViewRangeDraw *next;
    uint32_t node;
    AsterPath *fill,*thumb_shadow,*thumb;
    bool dirty;
} ViewRangeDraw;
void view_range_draws_clear(AsterView *v)
{
    while(v->range_draws){ViewRangeDraw *r=v->range_draws;v->range_draws=r->next;aster_free(v->owner,r);}
}
void view_range_remap_nodes(AsterView *v,uint32_t pos,int32_t delta)
{
    for(ViewRangeDraw *r=v->range_draws;r;r=r->next)if(r->node>=pos)r->node=(uint32_t)((int32_t)r->node+delta);
}
void view_range_mark(AsterView *v,uint32_t node)
{
    if(!v->filters && !v->backdrop_painted)
        for(ViewRangeDraw *r=v->range_draws;r;r=r->next)if(r->node==node){r->dirty=true;return;}
    v->paint_dirty=true;
}
typedef struct {
    double thumb,cy,diameter;
    double track_x,track_width,h,fill_x,fill_width;
} RangePaint;
static AsterStatus dimensions(ViewNode *n,RangePaint *out)
{
    DomNumberConstraints c;double value;
    AsterStatus status=dom_number_constraints(n->node,&c);
    if(status==ASTER_OK)status=dom_number_get(n->node,&value);
    if(status!=ASTER_OK)return status;
    RangeGeometry r=geometry(n);
    double p=proportion(value,&c);
    if(r.rtl)p=1-p;
    double thumb=r.x+r.diameter/2+p*r.travel;
    /* The groove extends beneath both ends of the thumb's travel. */
    double inset=fmin(1,r.diameter/2);
    double start=r.x+inset,width=r.width-2*inset;
    double filled=width*(r.rtl?1-p:p);
    *out=(RangePaint){.thumb=thumb,.cy=r.y+r.height/2,.diameter=r.diameter,
        .track_x=start,.track_width=width,.h=fmin(6,fmin(r.diameter,r.height)),
        .fill_x=r.rtl?start+width-filled:start,.fill_width=filled};
    return ASTER_OK;
}
AsterStatus view_range_refresh(AsterView *v)
{
    for(ViewRangeDraw *r=v->range_draws;r;r=r->next)if(r->dirty){
        ViewNode *node=&v->nodes[r->node];
        RangePaint g;AsterStatus status=dimensions(node,&g);
        if(status!=ASTER_OK)return status;
        bool want_fill=!range_custom_track(node) && g.fill_width>0 && g.h>0;
        if((r->fill!=NULL)!=want_fill){v->paint_dirty=true;return ASTER_OK;}
        if(r->fill)status=aster_path_round_rect(r->fill,(float)g.fill_x,(float)(g.cy-g.h/2),(float)g.fill_width,(float)g.h,(float)(g.h/2));
        double td=fmax(0,g.diameter-1);
        if(status==ASTER_OK && r->thumb_shadow)status=aster_path_round_rect(r->thumb_shadow,(float)(g.thumb-td/2),(float)(g.cy-td/2+1),(float)td,(float)td,(float)(td/2));
        if(status==ASTER_OK)status=aster_path_round_rect(r->thumb,(float)(g.thumb-td/2),(float)(g.cy-td/2),(float)td,(float)td,(float)(td/2));
        if(status!=ASTER_OK)return status;
        r->dirty=false;
    }
    return ASTER_OK;
}
static AsterStatus rectangle(AsterView *v,AsterDrawNode *parent,double x,double y,double w,double h,double radius,AsterColor color,uint32_t index,AsterPath **out)
{
    if(w<=0||h<=0)return ASTER_OK;AsterPath *p;AsterDrawNode *draw;AsterStatus status=aster_path_create(v->graphics,&p);
    if(status==ASTER_OK)status=aster_path_round_rect(p,(float)x,(float)y,(float)w,(float)h,(float)radius);
    AsterPathStyle style={.fill={.kind=ASTER_BRUSH_SOLID,.color=color}};
    if(status==ASTER_OK)status=aster_draw_path(v->graphics,p,&style,&draw);
    if(status==ASTER_OK)status=aster_draw_append(parent,draw);
    if(status==ASTER_OK && index!=UINT32_MAX)status=view_paint_bind_fill(v,draw,index,CSS_COLOR,0);
    if(status==ASTER_OK && out)*out=p;
    return status;
}
AsterStatus view_range_paint(AsterView *v,ViewNode *n,AsterDrawNode *parent)
{
    RangePaint g;
    AsterStatus status=dimensions(n,&g);if(status!=ASTER_OK)return status;
    const AsterUiTheme *t=aster_ui_theme_for_node(v,n);
    bool dark=aster_ui_style_is_dark(v,n->style);
    bool custom_track=range_custom_track(n);
    bool bind=true;
    AsterColor color=view_accent_color(n,&bind);
    uint32_t node=(uint32_t)(n-v->nodes);AsterPath *fill=NULL,*thumb_shadow=NULL,*thumb=NULL;
    uint32_t bind_node=bind?node:UINT32_MAX;
    AsterDrawNode *shadow_draw=NULL,*thumb_draw=NULL;
    if(!custom_track && g.track_width>0 && g.h>0){
        AsterPath *track=NULL;AsterDrawNode *track_draw=NULL;
        status=aster_path_create(v->graphics,&track);
        if(status==ASTER_OK)status=aster_path_round_rect(track,(float)g.track_x,(float)(g.cy-g.h/2),(float)g.track_width,(float)g.h,(float)(g.h/2));
        AsterPathStyle track_style={.fill={.kind=ASTER_BRUSH_SOLID,.color=t->surface_recessed}};
        if(status==ASTER_OK)status=aster_draw_path(v->graphics,track,&track_style,&track_draw);
        if(status==ASTER_OK)status=aster_draw_append(parent,track_draw);
        if(status==ASTER_OK && g.track_width>1 && g.h>1){
            AsterPath *border=NULL;AsterDrawNode *border_draw=NULL;
            status=aster_path_create(v->graphics,&border);
            if(status==ASTER_OK)status=aster_path_round_rect(border,(float)(g.track_x+.5),(float)(g.cy-g.h/2+.5),(float)(g.track_width-1),(float)(g.h-1),(float)((g.h-1)/2));
            AsterPathStyle border_style={.stroke={.kind=ASTER_BRUSH_SOLID,.color=t->outline},.stroke_width=1.f};
            if(status==ASTER_OK)status=aster_draw_path(v->graphics,border,&border_style,&border_draw);
            if(status==ASTER_OK)status=aster_draw_append(parent,border_draw);
        }
        if(status==ASTER_OK)status=rectangle(v,parent,g.fill_x,g.cy-g.h/2,g.fill_width,g.h,g.h/2,color,bind_node,&fill);
    }
    double td=fmax(0,g.diameter-1);
    if(status==ASTER_OK && td>0){
        status=aster_path_create(v->graphics,&thumb_shadow);
        if(status==ASTER_OK)status=aster_path_round_rect(thumb_shadow,(float)(g.thumb-td/2),(float)(g.cy-td/2+1),(float)td,(float)td,(float)(td/2));
        AsterPathStyle shadow_style={.fill={.kind=ASTER_BRUSH_SOLID,.color=dark?(AsterColor){0,0,0,96}:(AsterColor){30,35,33,30}}};
        if(status==ASTER_OK)status=aster_draw_path(v->graphics,thumb_shadow,&shadow_style,&shadow_draw);
        if(status==ASTER_OK)status=aster_draw_append(parent,shadow_draw);
        if(status==ASTER_OK)status=aster_path_create(v->graphics,&thumb);
        if(status==ASTER_OK)status=aster_path_round_rect(thumb,(float)(g.thumb-td/2),(float)(g.cy-td/2),(float)td,(float)td,(float)(td/2));
        AsterPathStyle thumb_style={
            .fill={.kind=ASTER_BRUSH_SOLID,.color=dark?t->on_surface:t->surface},
            .stroke={.kind=ASTER_BRUSH_SOLID,.color=t->outline_strong},
            .stroke_width=1.f
        };
        if(status==ASTER_OK)status=aster_draw_path(v->graphics,thumb,&thumb_style,&thumb_draw);
        if(status==ASTER_OK)status=aster_draw_append(parent,thumb_draw);
    }
    if(status==ASTER_OK && thumb && !v->filter_root){
        ViewRangeDraw *r=aster_allocate(v->owner,sizeof(*r));
        if(!r)return ASTER_NOMEM;
        *r=(ViewRangeDraw){v->range_draws,node,fill,thumb_shadow,thumb,false};v->range_draws=r;
    }
    return status;
}
static ViewNode *box(AsterView *v,AsterNode *n,uint32_t *index)
{
    for(uint32_t i=1;i<v->count;++i)if(v->nodes[i].node==n&&view_node_real(&v->nodes[i])&&v->nodes[i].control){if(index)*index=i;return &v->nodes[i];}
    return NULL;
}
static AsterStatus set(AsterView *v,AsterNode *n,double value,bool commit)
{
    char text[32];size_t count=dom_number_format(value,text);bool changed=false;
    AsterStatus status=dom_edit_user_set(n,text,count,&changed);
    if(status==ASTER_OK&&changed){const DomUIEvent event={.kind=DOM_UI_EVENT,.bubbles=true,.composed=true};status=view_ui_event(v,n,"input",&event,NULL);}
    if(status==ASTER_OK&&commit)status=view_editor_commit(v,n);
    return status;
}
AsterStatus view_range_point(AsterView *v,AsterNode *n,const AsterInput *e,bool begin)
{
    if(!view_range_usable(v,n))return ASTER_OK;AsterStatus status=aster_view_update(v);if(status!=ASTER_OK)return status;
    uint32_t index;ViewNode *b=box(v,n,&index);if(!b)return ASTER_OK;
    RangeGeometry r=geometry(b);DomNumberConstraints c;status=dom_number_constraints(n,&c);if(status!=ASTER_OK)return status;
    if(!r.travel||c.maximum<=c.minimum)return ASTER_OK;
    double px=e->x,py=e->y;if(!view_local_point(v,index,&px,&py))return ASTER_OK;double left=r.x+r.diameter/2;
    if(begin){
        double value;status=dom_number_get(n,&value);if(status!=ASTER_OK)return status;
        double p=proportion(value,&c),thumb=left+(r.rtl?1-p:p)*r.travel;
        if(fabs(px-thumb)<=r.diameter/2 && fabs(py-(r.y+r.height/2))<=r.diameter/2)
            return ASTER_OK; /* A thumb press grabs it without changing its value. */
    }
    double p=fmin(1,fmax(0,(px-left)/r.travel));if(r.rtl)p=1-p;
    return set(v,n,c.minimum*(1-p)+c.maximum*p,false);
}
AsterStatus view_range_key(AsterView *v,AsterNode *n,const AsterInput *e)
{
    if(!view_range_usable(v,n)||v->focus!=n||(e->modifiers&(ASTER_MOD_CONTROL|ASTER_MOD_META|ASTER_MOD_ALT)))return ASTER_OK;
    bool left=!strcmp(e->key,"ArrowLeft"),right=!strcmp(e->key,"ArrowRight"),up=!strcmp(e->key,"ArrowUp"),down=!strcmp(e->key,"ArrowDown"),
        home=!strcmp(e->key,"Home"),end=!strcmp(e->key,"End"),page_up=!strcmp(e->key,"PageUp"),page_down=!strcmp(e->key,"PageDown");
    if(!left&&!right&&!up&&!down&&!home&&!end&&!page_up&&!page_down)return ASTER_OK;
    AsterStatus status=aster_view_update(v);if(status!=ASTER_OK)return status;ViewNode *b=box(v,n,NULL);if(!b)return ASTER_OK;
    DomNumberConstraints c;status=dom_number_constraints(n,&c);if(status!=ASTER_OK||c.maximum<=c.minimum)return status;
    double value;
    if(home||end)value=home?c.minimum:c.maximum;
    else {
        bool decreasing=down||page_down||(left&&!geometry(b).rtl)||(right&&geometry(b).rtl);
        if(c.any){
            status=dom_number_get(n,&value);if(status!=ASTER_OK)return status;
            double divisor=page_up||page_down?10:100,step=c.maximum/divisor-c.minimum/divisor;
            value=decreasing?value-step:value+step;
            value=fmin(c.maximum,fmax(c.minimum,value));
        }else{
            int32_t count=1;if(page_up||page_down){double count_value=(c.maximum/10-c.minimum/10)/c.step;count=(int32_t)fmin(INT32_MAX,fmax(1,round(count_value)));}
            bool apply;status=dom_number_step_value(n,count,decreasing,&value,&apply);if(status!=ASTER_OK||!apply)return status;
        }
    }
    return set(v,n,value,true);
}
