/* Aster | Native number field spin buttons
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "control.h"
#include "number.h"
#include "ui_theme.h"
#include <math.h>

static bool mutable(AsterView *v,AsterNode *node)
{
    return node && dom_number_input(node) && v->window_focused &&
           view_editor_usable(v,node,true) && dom_dialog_allows(v->document,node);
}

AsterStatus view_number_step(AsterView *v,AsterNode *node,int direction,bool commit)
{
    if(!mutable(v,node))return ASTER_OK;
    bool apply=false,changed=false,cancelled=false;
    double value;
    AsterStatus status=dom_number_ui_step(node,direction<0,&value,&apply);
    if(status!=ASTER_OK || !apply)return status;
    char text[32];
    size_t size=dom_number_format(value,text);
    DomUIEvent before={.kind=DOM_UI_INPUT,.input_type="insertText",.data={text,size},
                       .bubbles=true,.composed=true,.cancelable=true};
    status=view_ui_event(v,node,"beforeinput",&before,&cancelled);
    if(status!=ASTER_OK || cancelled || v->owner->closed || !mutable(v,node))return status;
    status=dom_edit_user_set(node,text,size,&changed);
    if(status==ASTER_OK && changed){
        DomUIEvent input={.kind=DOM_UI_EVENT,.bubbles=true,.composed=true};
        status=view_ui_event(v,node,"input",&input,NULL);
    }
    if(status==ASTER_OK && changed && commit && !v->owner->closed && mutable(v,node))
        status=view_editor_commit(v,node);
    return status;
}

static AsterStatus spin_style(AsterView *v,ViewNode *n,const CssComputed **style)
{
    return css_document_pseudo_get(v->styles,n->node,CSS_PSEUDO_SPIN_BUTTON,false,style);
}

AsterStatus view_spin_width(AsterView *v,ViewNode *n,double *width)
{
    *width=0;
    bool readonly=false;
    view_control_attr(n->node,"readonly",&readonly);
    if(readonly || view_disabled(n->node))return ASTER_OK;
    const CssComputed *style;
    AsterStatus status=spin_style(v,n,&style);
    if(status==ASTER_NOT_FOUND)return ASTER_OK;
    if(status!=ASTER_OK)return status;
    if(css_computed_keyword(style,CSS_DISPLAY,"none") || css_computed_keyword(style,CSS_APPEARANCE,"none"))
        return ASTER_OK;
    double used=css_computed_length(style,CSS_WIDTH,n->box.content_width,0);
    if(!isnan(used)){
        *width=fmax(0,used);
        return ASTER_OK;
    }
    double pw=n->box.content_width+n->box.padding[VIEW_LEFT]+n->box.padding[VIEW_RIGHT];
    if(pw>0 && pw<72.0)
        *width=fmin(26.0,fmin(floor(pw*0.45),fmax(16.0,floor(pw*0.36))));
    else *width=26.0;
    return ASTER_OK;
}

/* The stepper is flush inside the inline-end padding box, so only the portion
 * extending past inline-end padding (plus a small gap) intrudes into content. */
double view_spin_text_inset(const ViewNode *n)
{
    if(!n || !n->control || n->control->spin_width<=0)return 0;
    bool rtl=css_computed_keyword(n->style,CSS_DIRECTION,"rtl");
    double end_pad=n->box.padding[rtl?VIEW_LEFT:VIEW_RIGHT];
    double gap=fmin(end_pad,4.0);
    double inset=fmax(0.0,n->control->spin_width+gap-end_pad);
    if(n->box.content_width-inset<18.0 && gap>2.0){
        gap=fmin(end_pad,2.0);
        inset=fmax(0.0,n->control->spin_width+gap-end_pad);
    }
    return fmin(n->box.content_width,inset);
}

/* Coordinates in the same untransformed border box used for text and hits.
 * Flush inside the padding box at inline-end, matching Stitch's porcelain stepper. */
static AsterRect bounds(const ViewNode *n)
{
    double px=n->x+n->box.border[VIEW_LEFT];
    double py=n->y+n->box.border[VIEW_TOP];
    double pw=n->box.content_width+n->box.padding[VIEW_LEFT]+n->box.padding[VIEW_RIGHT];
    double ph=n->box.content_height+n->box.padding[VIEW_TOP]+n->box.padding[VIEW_BOTTOM];
    double width=fmin(pw,n->control->spin_width);
    double x=css_computed_keyword(n->style,CSS_DIRECTION,"rtl")?px:px+pw-width;
    return (AsterRect){x,py,width,ph};
}

AsterStatus view_control_arrow(AsterView *v,AsterDrawNode *parent,const AsterRect *half,int sign,AsterColor color)
{
    double cx=half->x+half->width*.5,cy=half->y+half->height*.5;
    double rx=fmin(3.6,fmin(half->width*.26,half->height*.30));
    double ry=rx*.55;
    AsterPathCommand chevron[]={
        {.op=ASTER_MOVE,.p={(float)(cx-rx),(float)(cy+sign*ry*.5)}},
        {.op=ASTER_LINE,.p={(float)cx,(float)(cy-sign*ry*.5)}},
        {.op=ASTER_LINE,.p={(float)(cx+rx),(float)(cy+sign*ry*.5)}},
    };
    AsterPath *path;
    AsterDrawNode *draw;
    AsterPathStyle style={
        .stroke={.kind=ASTER_BRUSH_SOLID,.color=color},
        .stroke_width=1.4f,
        .cap=ASTER_CAP_ROUND,
        .join=ASTER_JOIN_ROUND,
    };
    AsterStatus status=aster_path_create(v->graphics,&path);
    if(status==ASTER_OK)status=aster_path_set(path,chevron,3);
    if(status==ASTER_OK)status=aster_draw_path(v->graphics,path,&style,&draw);
    if(status==ASTER_OK)status=aster_draw_append(parent,draw);
    return status;
}

AsterStatus view_spin_paint(AsterView *v,ViewNode *n,AsterDrawNode *parent,double sx,double sy)
{
    bool readonly=false;
    view_control_attr(n->node,"readonly",&readonly);
    if(readonly || view_disabled(n->node))return ASTER_OK;
    const CssComputed *style;
    AsterStatus status=spin_style(v,n,&style);
    if(status==ASTER_NOT_FOUND)return ASTER_OK;
    if(status!=ASTER_OK || !css_computed_keyword(style,CSS_VISIBILITY,"visible"))return status;
    double opacity=style->values[CSS_OPACITY].data.number;
    if(opacity<=0)return ASTER_OK;
    /* Clip the flush stepper panel to the input's inner rounded padding box. */
    double px=n->x+n->box.border[VIEW_LEFT]+sx,py=n->y+n->box.border[VIEW_TOP]+sy;
    double pw=n->box.content_width+n->box.padding[VIEW_LEFT]+n->box.padding[VIEW_RIGHT];
    double ph=n->box.content_height+n->box.padding[VIEW_TOP]+n->box.padding[VIEW_BOTTOM];
    double radii[4][2];
    view_corner_radii(n,radii);
    radii[0][0]=fmax(0,radii[0][0]-n->box.border[VIEW_LEFT]);  radii[0][1]=fmax(0,radii[0][1]-n->box.border[VIEW_TOP]);
    radii[1][0]=fmax(0,radii[1][0]-n->box.border[VIEW_RIGHT]); radii[1][1]=fmax(0,radii[1][1]-n->box.border[VIEW_TOP]);
    radii[2][0]=fmax(0,radii[2][0]-n->box.border[VIEW_RIGHT]); radii[2][1]=fmax(0,radii[2][1]-n->box.border[VIEW_BOTTOM]);
    radii[3][0]=fmax(0,radii[3][0]-n->box.border[VIEW_LEFT]);  radii[3][1]=fmax(0,radii[3][1]-n->box.border[VIEW_BOTTOM]);
    AsterPathCommand clip_cmds[20];
    size_t clip_count=view_round_rect(clip_cmds,px,py,pw,ph,radii);
    AsterDrawNode *group=NULL;AsterPath *clip_path=NULL;
    status=aster_draw_group(v->graphics,&group);
    if(status==ASTER_OK)status=aster_draw_append(parent,group);
    if(status==ASTER_OK && opacity<1)status=aster_draw_opacity(group,(uint8_t)lround(255*opacity));
    if(status==ASTER_OK && clip_count){
        status=aster_path_create(v->graphics,&clip_path);
        if(status==ASTER_OK)status=aster_path_set(clip_path,clip_cmds,clip_count);
        if(status==ASTER_OK)status=aster_draw_clip(group,clip_path,ASTER_FILL_NONZERO);
    }
    if(status!=ASTER_OK)return status;
    const AsterUiTheme *t=aster_ui_theme_for_node(v,n);
    bool rtl=css_computed_keyword(n->style,CSS_DIRECTION,"rtl");
    AsterRect full=bounds(n);
    full.x+=sx;full.y+=sy;
    AsterRect half=full;
    half.height*=.5;
    for(int sign=1;sign>=-1 && status==ASTER_OK;sign-=2){
        bool pressed=v->spin_node==n->node && v->spin_direction==sign;
        bool hovered=!v->spin_node && view_spin_hover_part(v,n->node)==sign;
        AsterColor fill=pressed?t->spin_pressed_bg:hovered?t->spin_hover_bg:t->spin_idle_bg;
        AsterColor ink=pressed?t->spin_pressed_ink:hovered?t->spin_hover_ink:t->spin_idle_ink;
        status=view_fill_rectangle(v,group,half.x,half.y,half.width,half.height,fill,UINT32_MAX);
        if(status==ASTER_OK)status=view_control_arrow(v,group,&half,sign,ink);
        half.y+=half.height;
    }
    /* Crisp 1px porcelain hairline dividers separating stepper and up/down halves. */
    if(status==ASTER_OK)
        status=view_fill_rectangle(v,group,rtl?full.x+full.width-1:full.x,full.y,1,full.height,t->outline,UINT32_MAX);
    if(status==ASTER_OK)
        status=view_fill_rectangle(v,group,full.x,full.y+floor(full.height*.5),full.width,1,t->outline,UINT32_MAX);
    return status;
}

static ViewNode *spin_box(AsterView *v,AsterNode *node)
{
    if(!node || !node->view_slot || node->view_slot>v->count)return NULL;
    ViewNode *n=&v->nodes[node->view_slot-1];
    return n->node==node && n->control && n->control->spin_width>0 && dom_number_input(node)?n:NULL;
}

static void repaint(AsterView *v,AsterNode *node)
{
    view_damage_node(v,node);
    v->paint_dirty=true;
}

int view_spin_hit(AsterView *v,AsterNode *node,double x,double y)
{
    ViewNode *n=spin_box(v,node);
    if(!n || !view_local_point(v,node->view_slot-1,&x,&y))return 0;
    AsterRect rect=bounds(n);
    if(x<rect.x || x>=rect.x+rect.width || y<rect.y || y>=rect.y+rect.height)return 0;
    bool readonly=false;
    view_control_attr(node,"readonly",&readonly);
    if(readonly || view_disabled(node))return 0;
    const CssComputed *style;
    if(spin_style(v,n,&style)!=ASTER_OK || css_computed_keyword(style,CSS_DISPLAY,"none") ||
       css_computed_keyword(style,CSS_APPEARANCE,"none") || !css_computed_keyword(style,CSS_VISIBILITY,"visible") ||
       css_computed_keyword(style,CSS_POINTER_EVENTS,"none"))return 0;
    return y<rect.y+rect.height*.5?1:-1;
}

void view_spin_move(AsterView *v,double x,double y)
{
    ViewNode *n=spin_box(v,v->spin_node);
    if(!n || !view_local_point(v,n->node->view_slot-1,&x,&y))return;
    AsterRect rect=bounds(n);
    int direction=y<rect.y+rect.height*.5?1:-1;
    if(v->spin_direction!=direction){
        v->spin_direction=direction;
        repaint(v,n->node);
    }
}

void view_spin_stop(AsterView *v)
{
    if(!v->spin_node)return;
    aster_timer_cancel(v->owner,v->spin_timer);
    v->spin_timer=0;
    repaint(v,v->spin_node);
    view_node_assign(&v->spin_node,NULL);
    v->spin_direction=0;
}

static void repeat(Aster *owner,void *context)
{
    AsterView *v=context;
    AsterNode *node=v->spin_node;
    if(!node)return;
    (void)aster_node_retain(node);
    AsterStatus status=aster_view_update(v);
    if(status==ASTER_OK && !owner->closed && mutable(v,node) && spin_box(v,node))
        status=view_number_step(v,node,v->spin_direction,false);
    else view_spin_stop(v);
    if(status!=ASTER_OK)view_spin_stop(v);
    aster_node_release(node);
}

AsterStatus view_spin_start(AsterView *v,AsterNode *node,int direction)
{
    view_spin_stop(v);
    AsterStatus status=view_composition_finish(v);
    if(status!=ASTER_OK || !mutable(v,node))return status;
    status=aster_timer_start(v->owner,500000000,50000000,repeat,v,&v->spin_timer);
    if(status!=ASTER_OK)return status;
    view_node_assign(&v->spin_node,node);
    v->spin_direction=direction;
    repaint(v,node);
    status=view_number_step(v,node,direction,false);
    if(status!=ASTER_OK || !mutable(v,node))view_spin_stop(v);
    return status;
}
