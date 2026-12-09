/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "control.h"
#include "select.h"
#include "ui_theme.h"
#include <math.h>
struct ViewSelect {
    ViewSelect *next;
    AsterNode *node;
    uint32_t active,anchor,top;
    int32_t observed;
    uint64_t typed_at;
    size_t typed_length;
    char typed[128];
};
bool view_select_list(const AsterNode *n)
{return n&&dom_is(n,"select")&&(dom_select_multiple(n)||dom_select_size(n,true)>1);}
static ViewNode *box(AsterView *v,AsterNode *node,uint32_t *index)
{
    for(uint32_t i=1;i<v->count;++i)if(v->nodes[i].node==node&&view_node_real(&v->nodes[i])&&v->nodes[i].control){if(index)*index=i;return &v->nodes[i];}return NULL;
}
static bool usable(AsterView *v,AsterNode *n)
{return n&&dom_is(n,"select")&&n->document==v->document&&view_ancestor(v->document->root,n)&&!view_disabled(n);}
static ViewSelect *state(AsterView *v,AsterNode *n,bool create)
{
    for(ViewSelect *s=v->selects;s;s=s->next)if(s->node==n){int32_t current=dom_select_index(n);if(current!=s->observed){s->active=s->anchor=(uint32_t)current;s->observed=current;}return s;}
    if(!create)return NULL;ViewSelect *s=aster_allocate(v->owner,sizeof(*s));if(!s)return NULL;
    *s=(ViewSelect){.next=v->selects,.active=(uint32_t)dom_select_index(n),.anchor=(uint32_t)dom_select_index(n),.observed=dom_select_index(n)};
    view_node_assign(&s->node,n);v->selects=s;return s;
}
void view_select_dismiss(AsterView *v,AsterNode *except)
{if(v->picker&&v->picker->node!=except){v->picker=NULL;view_repaint_full(v);}}
void view_select_detach(AsterView *v,AsterNode *root)
{
    ViewSelect **p=&v->selects;
    while(*p){ViewSelect *s=*p;if(!root||view_ancestor(root,s->node)){
        if(v->picker==s){v->picker=NULL;view_repaint_full(v);}*p=s->next;view_node_assign(&s->node,NULL);aster_free(v->owner,s);
    }else p=&s->next;}
}
/* Group headers consume a row but cannot be selected. No row array is cached:
 * the DOM is the source of truth, and only visible text is rasterized. */
static AsterNode *row_next(AsterNode *select,AsterNode *n)
{
    if(!n)n=select->first;
    else if(dom_is(n,"optgroup")&&n->first)n=n->first;
    else {while(n!=select&&!n->next)n=n->parent;n=n==select?NULL:n->next;}
    while(n){
        if(dom_is(n,"option")&&dom_select_owner(n)==select)return n;
        if(dom_is(n,"optgroup")){
            bool nested=false;for(AsterNode *p=n->parent;p&&p!=select;p=p->parent)if(dom_is(p,"optgroup"))nested=true;
            if(!nested&&dom_select_owner(n)==select)return n;
        }
        bool descend=!dom_name_in(n,"option optgroup select hr datalist");
        if(descend&&n->first)n=n->first;
        else {while(n!=select&&!n->next)n=n->parent;n=n==select?NULL:n->next;}
    }
    return NULL;
}
static uint32_t row_count(AsterNode *n)
{uint32_t count=0;for(AsterNode *r=row_next(n,NULL);r;r=row_next(n,r))++count;return count;}
static uint32_t row_index(AsterNode *select,AsterNode *node)
{uint32_t i=0;for(AsterNode *r=row_next(select,NULL);r;r=row_next(select,r),++i)if(r==node)return i;return 0;}
static AsterNode *row_item(AsterNode *select,uint32_t index)
{for(AsterNode *r=row_next(select,NULL);r;r=row_next(select,r))if(!index--)return r;return NULL;}
static AsterStatus font(AsterView *v,ViewNode *n,uint32_t ids[32],AsterTextStyle *style)
{
    AsterStatus status=view_fonts_require_metrics(v->fonts,n->style);
    if(status==ASTER_OK)status=view_fonts_style(v->fonts,n->style,NULL,ids,32,style);
    style->nowrap=true;style->pixel_metrics=true;return status;
}
static AsterStatus label(AsterNode *n,HtmlBuffer *text)
{
    if(!n)return ASTER_OK;HtmlBuffer raw={0};AsterStringView value;AsterStatus status=ASTER_OK;
    if(dom_is(n,"option")){status=dom_option_string(n,3,&raw);value=(AsterStringView){html_string(&raw),raw.length};}
    else value=dom_control_attr(n,"label",NULL);
    if(status==ASTER_OK)status=view_control_display(n->document->owner,value,false,text);
    html_buffer_free(n->document->owner,&raw);return status;
}
AsterStatus view_select_intrinsics(AsterView *v,ViewNode *n)
{
    uint32_t ids[32];AsterTextStyle style;AsterStatus status=font(v,n,ids,&style);double width=0;
    for(AsterNode *r=row_next(n->node,NULL);r&&status==ASTER_OK;r=row_next(n->node,r)){
        HtmlBuffer text={0};AsterTextLayout *layout=NULL;status=label(r,&text);
        if(status==ASTER_OK)status=view_fonts_layout(v->fonts,n->style,html_string(&text),text.length,&style,&layout);
        if(status==ASTER_OK)width=fmax(width,aster_text_metrics(layout).width+(dom_select_owner(r)&&dom_is(r->parent,"optgroup")?12:0));
        aster_text_layout_destroy(layout);html_buffer_free(v->owner,&text);
    }
    if(status==ASTER_OK){n->min_content=n->max_content=fmax(20,width+(view_select_list(n->node)?12:24));n->intrinsics_valid=true;}return status;
}
AsterStatus view_select_layout(AsterView *v,ViewNode *n,double height,const ViewOverride *override)
{
    ViewControl *c=aster_allocate(v->owner,sizeof(*c));if(!c)return ASTER_NOMEM;*c=(ViewControl){0};n->control=c;
    uint32_t ids[32];AsterTextStyle style;AsterStatus status=font(v,n,ids,&style);if(status!=ASTER_OK)return status;
    /* Fixed width can skip intrinsic measurement. Resolve option text before
     * painting too, so no new face changes metrics midway through a frame. */
    for(AsterNode *r=row_next(n->node,NULL);r && status==ASTER_OK;r=row_next(n->node,r)){
        HtmlBuffer text={0};status=label(r,&text);
        if(status==ASTER_OK)status=view_fonts_require_text(v->fonts,n->style,html_string(&text),text.length);
        html_buffer_free(v->owner,&text);
    }
    if(status==ASTER_OK)status=font(v,n,ids,&style);if(status!=ASTER_OK)return status;
    c->row_height=fmax(1,style.line_height+4);double natural=c->row_height*(view_select_list(n->node)?dom_select_size(n->node,true):1);
    if(override&&override->measure_height)n->box.content_height=natural;
    else if(!override||isnan(override->height))view_box_height(n->style,height,natural,&n->box);
    n->first_baseline=n->baseline=view_box_border_height(&n->box)-n->box.border[VIEW_BOTTOM]-n->box.padding[VIEW_BOTTOM]-4;n->has_baseline=true;
    return ASTER_OK;
}
typedef struct {AsterRect rect;uint32_t rows,total,top;double line;} Menu;
static Menu geometry(AsterView *v,ViewNode *n,uint32_t index,bool popup)
{
    Menu m={.line=n->control->row_height,.total=row_count(n->node)};
    AsterRect content={n->x+n->box.border[VIEW_LEFT]+n->box.padding[VIEW_LEFT],n->y+n->box.border[VIEW_TOP]+n->box.padding[VIEW_TOP],n->box.content_width,n->box.content_height};
    m.rect=content;
    if(popup){
        double edge=v->width>=120 && v->height>=120?12.0:0.0;
        AsterRect b=view_client_rect(v,index,n->bounds);double below=fmax(0,v->height-edge-b.y-b.height),above=fmax(0,b.y-edge);
        double available=fmax(below,above);m.rows=(uint32_t)fmin(8,fmax(1,floor(fmax(0,available-4)/m.line)));
        if(m.total<m.rows)m.rows=m.total;
        m.rect.height=m.rows*m.line;m.rect.width=fmin(fmax(1,v->width-2*edge),fmax(80,b.width));
        m.rect.x=fmax(edge,fmin(b.x,v->width-edge-m.rect.width));
        m.rect.y=below>=m.rect.height+6?b.y+b.height+6:fmax(edge,b.y-m.rect.height-6);
    }else m.rows=(uint32_t)fmax(1,floor(fmax(0,m.rect.height)/m.line));
    ViewSelect *s=state(v,n->node,false);m.top=s?s->top:0;
    uint32_t max=m.total>m.rows?m.total-m.rows:0;if(m.top>max)m.top=max;if(s)s->top=m.top;
    return m;
}
static void reveal(AsterView *v,ViewSelect *s)
{
    uint32_t index;ViewNode *n=box(v,s->node,&index);if(!n)return;
    Menu m=geometry(v,n,index,v->picker==s);uint32_t row=row_index(s->node,dom_select_item(s->node,s->active));
    if(row<s->top)s->top=row;else if(row>=s->top+m.rows)s->top=row+1-m.rows;view_repaint_full(v);
}
static bool inside(AsterRect r,double x,double y)
{return r.width>0&&r.height>0&&x>=r.x&&x<r.x+r.width&&y>=r.y&&y<r.y+r.height;}
AsterNode *view_select_hit(AsterView *v,double x,double y)
{
    if(!v->picker)return NULL;uint32_t index;ViewNode *n=box(v,v->picker->node,&index);
    if(!n||!usable(v,n->node)||view_select_list(n->node)){view_select_dismiss(v,NULL);return NULL;}
    return inside(geometry(v,n,index,true).rect,x,y)?n->node:NULL;
}
void view_select_hover(AsterView *v,const AsterInput *e)
{
    if(!v->picker||e->pointer_type!=ASTER_POINTER_MOUSE)return;
    uint32_t index;ViewNode *n=box(v,v->picker->node,&index);if(!n)return;Menu m=geometry(v,n,index,true);
    if(!inside(m.rect,e->x,e->y))return;AsterNode *r=row_item(n->node,m.top+(uint32_t)((e->y-m.rect.y)/m.line));
    if(!r||!dom_is(r,"option")||dom_control_disabled(r))return;
    uint32_t i=0;for(AsterNode *p=dom_select_next(n->node,NULL);p&&p!=r;p=dom_select_next(n->node,p))++i;
    if(v->picker->active!=i){v->picker->active=i;view_repaint_full(v);}
}
static AsterStatus rounded_rect(AsterView *v,AsterDrawNode *parent,AsterRect r,float radius,AsterColor color)
{
    if(r.width<=0||r.height<=0)return ASTER_OK;AsterPath *p;AsterDrawNode *draw;AsterStatus status=aster_path_create(v->graphics,&p);
    if(status==ASTER_OK)status=aster_path_round_rect(p,(float)r.x,(float)r.y,(float)r.width,(float)r.height,radius);
    AsterPathStyle style={.fill={.kind=ASTER_BRUSH_SOLID,.color=color}};
    if(status==ASTER_OK)status=aster_draw_path(v->graphics,p,&style,&draw);return status==ASTER_OK?aster_draw_append(parent,draw):status;
}
static AsterStatus rect(AsterView *v,AsterDrawNode *parent,AsterRect r,AsterColor color)
{ return rounded_rect(v,parent,r,0,color); }
static AsterColor color(ViewNode *n)
{const float *c=css_used_rgba(&n->style->values[CSS_COLOR], (float[4]){0});return (AsterColor){(uint8_t)lroundf(c[0]*255),(uint8_t)lroundf(c[1]*255),(uint8_t)lroundf(c[2]*255),(uint8_t)lroundf(c[3]*255)};}
static AsterStatus draw_label(AsterView *v,ViewNode *n,AsterNode *option,AsterDrawNode *parent,AsterRect clip,AsterColor ink,bool current_color)
{
    uint32_t ids[32];AsterTextStyle style;AsterStatus status=font(v,n,ids,&style);HtmlBuffer text={0};AsterTextLayout *layout=NULL;
    if(status==ASTER_OK)status=label(option,&text);
    style.max_width=(float)fmax(.001,clip.width);if(style.direction==ASTER_DIRECTION_RTL)style.align=ASTER_TEXT_RIGHT;
    if(status==ASTER_OK)status=view_fonts_layout(v->fonts,n->style,html_string(&text),text.length,&style,&layout);
    if(status==ASTER_OK){status=view_paint_label(v,(uint32_t)(n-v->nodes),parent,layout,true,ink,current_color,
        (AsterRect){0,0,clip.width,clip.height},clip.x,clip.y);layout=NULL;}
    aster_text_layout_destroy(layout);html_buffer_free(v->owner,&text);return status;
}
static AsterStatus draw_check(AsterView *v,AsterDrawNode *parent,double cx,double cy,AsterColor ink)
{
    AsterPathCommand cmds[]={
        {.op=ASTER_MOVE,.p={(float)(cx-3.8),(float)(cy+0.2)}},
        {.op=ASTER_LINE,.p={(float)(cx-1.2),(float)(cy+2.8)}},
        {.op=ASTER_LINE,.p={(float)(cx+4.0),(float)(cy-2.6)}},
    };
    AsterPath *p=NULL;AsterDrawNode *draw=NULL;
    AsterPathStyle style={.stroke={.kind=ASTER_BRUSH_SOLID,.color=ink},.stroke_width=1.5f,.cap=ASTER_CAP_ROUND,.join=ASTER_JOIN_ROUND};
    AsterStatus status=aster_path_create(v->graphics,&p);
    if(status==ASTER_OK)status=aster_path_set(p,cmds,3);
    if(status==ASTER_OK)status=aster_draw_path(v->graphics,p,&style,&draw);
    if(status==ASTER_OK)status=aster_draw_append(parent,draw);
    return status;
}
static AsterStatus draw_rows(AsterView *v,ViewNode *n,AsterDrawNode *parent,Menu m,bool popup)
{
    const AsterUiTheme *t=aster_ui_theme_for_node(v,n);
    ViewSelect *s=state(v,n->node,false);AsterNode *active=s?dom_select_item(n->node,s->active):NULL;
    AsterColor ink=color(n);bool disabled=view_disabled(n->node);AsterStatus status=ASTER_OK;
    bool rtl=css_computed_keyword(n->style,CSS_DIRECTION,"rtl");
    double bar_pad=m.total>m.rows?8:0;
    AsterNode *r=row_item(n->node,m.top);double y=m.rect.y;
    while(r&&y<m.rect.y+m.rect.height&&status==ASTER_OK){
        AsterRect area={m.rect.x,y,m.rect.width,fmin(m.line,m.rect.y+m.rect.height-y)};
        bool highlighted=dom_is(r,"option")&&(popup?r==active:r->selected);
        bool checked=dom_is(r,"option")&&r->selected;
        if(highlighted){
            AsterRect hl={area.x+(popup?4:0),area.y+1,fmax(0,area.width-(popup?8:bar_pad)),fmax(0,area.height-2)};
            status=rounded_rect(v,parent,hl,4,disabled?t->surface_recessed:t->primary_tint);
        }
        bool group=dom_is(r,"optgroup"),off=disabled||dom_control_disabled(r);
        double inset=dom_is(r->parent,"optgroup")?(popup?18:14):(popup?12:8);
        AsterRect text={area.x+inset,area.y+2,fmax(0,area.width-inset-bar_pad-(checked?20:8)),fmax(0,area.height-2)};
        AsterColor row_ink=off?t->on_surface_muted:highlighted?t->primary:group?t->on_surface_muted:ink;
        if(status==ASTER_OK)status=draw_label(v,n,r,parent,text,row_ink,!off&&!highlighted&&!group);
        if(status==ASTER_OK&&checked&&area.width>=28&&area.height>=10){
            double cx=rtl?area.x+12:area.x+area.width-(popup?14:bar_pad+10);
            status=draw_check(v,parent,cx,area.y+area.height*.5,off?t->on_surface_muted:t->primary);
        }
        if(status==ASTER_OK&&!popup&&v->focus==n->node&&r==active)status=rect(v,parent,(AsterRect){area.x+2,area.y+area.height-1,fmax(0,area.width-4-bar_pad),1},t->primary);
        y+=m.line;r=row_next(n->node,r);
    }
    if(status==ASTER_OK&&m.total>m.rows){double h=fmax(16,m.rect.height*m.rows/m.total);
        status=rounded_rect(v,parent,(AsterRect){m.rect.x+m.rect.width-6,m.rect.y+m.rect.height*m.top/m.total,4,h},2,t->scrollbar_thumb);}
    return status;
}
AsterStatus view_select_paint(AsterView *v,uint32_t index,AsterDrawNode *parent)
{
    ViewNode *n=&v->nodes[index];Menu m=geometry(v,n,index,false);
    const AsterUiTheme *t=aster_ui_theme_for_node(v,n);
    /* parent already carries ancestor scroll transforms. Paint in document
     * coordinates here; the popup at the graphics root uses viewport pixels. */
    m.rect.x=n->x+n->box.border[VIEW_LEFT]+n->box.padding[VIEW_LEFT];m.rect.y=n->y+n->box.border[VIEW_TOP]+n->box.padding[VIEW_TOP];
    if(view_select_list(n->node))return draw_rows(v,n,parent,m,false);
    AsterNode *option=dom_select_item(n->node,(uint32_t)dom_select_index(n->node));AsterColor ink=view_disabled(n->node)?t->on_surface_muted:color(n);
    bool rtl=css_computed_keyword(n->style,CSS_DIRECTION,"rtl");AsterRect text={m.rect.x+(rtl?20:0),m.rect.y+fmax(0,(m.rect.height-m.line)/2)+2,fmax(0,m.rect.width-20),m.rect.height-2};
    AsterStatus status=draw_label(v,n,option,parent,text,ink,!view_disabled(n->node));
    if(status==ASTER_OK&&m.rect.width>=20&&m.rect.height>=8){
        bool open=v->picker&&v->picker->node==n->node;
        AsterRect arrow_box={m.rect.x+(rtl?0:m.rect.width-16),m.rect.y,16,m.rect.height};
        status=view_control_arrow(v,parent,&arrow_box,open?1:-1,open?t->primary:t->on_surface_muted);
    }
    return status;
}
AsterStatus view_select_overlay(AsterView *v)
{
    if(!v->picker)return ASTER_OK;uint32_t index;ViewNode *n=box(v,v->picker->node,&index);
    if(!n||!usable(v,n->node)||view_select_list(n->node)){view_select_dismiss(v,NULL);return ASTER_OK;}
    const AsterUiTheme *t=aster_ui_theme_for_node(v,n);
    Menu m=geometry(v,n,index,true);AsterDrawNode *root=aster_graphics_root(v->graphics);
    AsterRect card={m.rect.x,m.rect.y-3,m.rect.width,m.rect.height+6};
    AsterStatus status=rounded_rect(v,root,(AsterRect){card.x-1,card.y+3,card.width+2,card.height+2},11,t->shadow);
    if(status==ASTER_OK)status=rounded_rect(v,root,(AsterRect){card.x-1,card.y-1,card.width+2,card.height+2},10,t->outline);
    if(status==ASTER_OK)status=rounded_rect(v,root,card,9,t->surface);
    return status==ASTER_OK?draw_rows(v,n,root,m,true):status;
}
static AsterStatus pick(AsterView *v,AsterNode *select,uint32_t index,uint32_t modifiers,ViewSelect *s)
{
    AsterNode *option=dom_select_item(select,index);if(!option||dom_control_disabled(option))return ASTER_OK;
    bool multiple=dom_select_multiple(select),toggle=multiple&&(modifiers&(ASTER_MOD_CONTROL|ASTER_MOD_META)),extend=multiple&&(modifiers&ASTER_MOD_SHIFT),changed=false;
    uint32_t anchor=s->anchor;if(anchor==UINT32_MAX)anchor=index;uint32_t lo=index<anchor?index:anchor,hi=index>anchor?index:anchor,i=0;
    for(AsterNode *p=dom_select_next(select,NULL);p;p=dom_select_next(select,p),++i){
        bool selected=p->selected;
        if(extend){if(i>=lo&&i<=hi&&!dom_control_disabled(p))selected=true;else if(!toggle)selected=false;}
        else if(toggle){if(p==option)selected=!selected;}
        else selected=p==option;
        if(selected!=p->selected){p->selected=selected;p->selection_dirty=true;changed=true;}
    }
    s->active=index;s->observed=dom_select_index(select);if(!extend)s->anchor=index;reveal(v,s);
    if(!changed)return ASTER_OK;dom_select_pending(select);dom_changed(select->document);
    const DomUIEvent input={.kind=DOM_UI_EVENT,.bubbles=true,.composed=true},change={.kind=DOM_UI_EVENT,.bubbles=true};
    AsterStatus status=dom_controls_flush(select->document);
    if(status==ASTER_OK)status=view_ui_event(v,select,"input",&input,NULL);
    if(status==ASTER_OK&&usable(v,select))status=view_ui_event(v,select,"change",&change,NULL);return status;
}
AsterNode *view_select_popup_target(const AsterView *v)
{
    return v->picker?v->picker->node:NULL;
}
static void open_menu(AsterView *v,ViewSelect *s)
{
    s->active=(uint32_t)dom_select_index(s->node);
    s->typed_length=0;
    v->picker=s;
    reveal(v,s);
}
AsterStatus view_select_open(AsterView *v,AsterNode *node)
{
    if(!usable(v,node) || view_select_list(node) || !dom_dialog_allows(v->document,node))return ASTER_OK;
    ViewSelect *s=state(v,node,true);
    if(!s)return ASTER_NOMEM;
    open_menu(v,s);
    return ASTER_OK;
}
AsterStatus view_select_click(AsterView *v,AsterNode *node,const AsterInput *e)
{
    if(!usable(v,node))return ASTER_OK;AsterStatus status=aster_view_update(v);if(status!=ASTER_OK)return status;uint32_t index;ViewNode *n=box(v,node,&index);if(!n)return ASTER_OK;
    ViewSelect *s=state(v,node,true);if(!s)return ASTER_NOMEM;
    bool list=view_select_list(node),open=v->picker==s;Menu m=geometry(v,n,index,open);
    double px=e->x,py=e->y;if(!open && !view_local_point(v,index,&px,&py))return ASTER_OK;
    if(list||open){
        if(!inside(m.rect,px,py)){if(open)view_select_dismiss(v,NULL);return ASTER_OK;}
        if(px>=m.rect.x+m.rect.width-7&&m.total>m.rows){s->top=(uint32_t)((py-m.rect.y)/m.rect.height*(m.total-m.rows));view_repaint_full(v);return ASTER_OK;}
        AsterNode *r=row_item(node,m.top+(uint32_t)((py-m.rect.y)/m.line));if(!r||!dom_is(r,"option")||dom_control_disabled(r))return ASTER_OK;
        uint32_t choice=0;for(AsterNode *p=dom_select_next(node,NULL);p&&p!=r;p=dom_select_next(node,p))++choice;
        if(open)view_select_dismiss(v,NULL);return pick(v,node,choice,e->modifiers|((e->pointer_type==ASTER_POINTER_TOUCH&&dom_select_multiple(node))?ASTER_MOD_CONTROL:0),s);
    }
    open_menu(v,s);return ASTER_OK;
}
AsterStatus view_select_key(AsterView *v,AsterNode *node,const AsterInput *e)
{
    if(!usable(v,node)||(v->focus!=node && view_select_popup_target(v)!=node))return ASTER_OK;ViewSelect *s=state(v,node,true);if(!s)return ASTER_NOMEM;
    bool open=v->picker==s,list=view_select_list(node),enter=!strcmp(e->key,"Enter"),space=!strcmp(e->key," ");
    if(!strcmp(e->key,"Escape")){view_select_dismiss(v,NULL);return ASTER_OK;}
    if((space||enter)&&!list){if(open){view_select_dismiss(v,NULL);return pick(v,node,s->active,0,s);}open_menu(v,s);return ASTER_OK;}
    if(space&&list)return pick(v,node,s->active,e->modifiers|ASTER_MOD_CONTROL,s);
    bool up=!strcmp(e->key,"ArrowUp"),down=!strcmp(e->key,"ArrowDown"),home=!strcmp(e->key,"Home"),end=!strcmp(e->key,"End"),pu=!strcmp(e->key,"PageUp"),pd=!strcmp(e->key,"PageDown");
    if(!up&&!down&&!home&&!end&&!pu&&!pd)return ASTER_OK;
    if(e->modifiers&ASTER_MOD_ALT){if(!list){if(open)view_select_dismiss(v,NULL);else open_menu(v,s);}return ASTER_OK;}
    uint32_t count=dom_select_count(node);if(!count)return ASTER_OK;
    int64_t at=s->active==UINT32_MAX?(int64_t)dom_select_index(node):s->active,step=up||pu||end?-1:1;
    if(home)at=0;else if(end)at=count-1;else {if(at<0)at=step<0?(int64_t)count-1:0;else at+=step*(pu||pd?fmax(1,dom_select_size(node,true)-1):1);}
    if(at<0)at=0;if(at>=count)at=count-1;
    for(;at>=0&&at<count;at+=step){AsterNode *option=dom_select_item(node,(uint32_t)at);if(!dom_control_disabled(option)){
        s->active=(uint32_t)at;reveal(v,s);
        if(open||(list&&(e->modifiers&(ASTER_MOD_CONTROL|ASTER_MOD_META))&&!(e->modifiers&ASTER_MOD_SHIFT)))return ASTER_OK;
        return pick(v,node,(uint32_t)at,e->modifiers,s);
    }}return ASTER_OK;
}
AsterStatus view_select_text(AsterView *v,AsterNode *node,const AsterInput *e)
{
    if(!usable(v,node)||(v->focus!=node && view_select_popup_target(v)!=node)||!e->text_length||e->text_length>=128)return ASTER_OK;
    ViewSelect *s=state(v,node,true);if(!s)return ASTER_NOMEM;
    if(e->timestamp_ns-s->typed_at>UINT64_C(1000000000)||s->typed_length+e->text_length>=sizeof(s->typed))s->typed_length=0;
    if(!s->typed_length&&e->text_length==1&&e->text[0]==' ')return ASTER_OK;
    memcpy(s->typed+s->typed_length,e->text,e->text_length);s->typed_length+=e->text_length;s->typed_at=e->timestamp_ns;
    uint32_t count=dom_select_count(node);HtmlBuffer text={0};AsterStatus status=ASTER_OK;
    for(uint32_t i=0;i<count;++i){uint32_t at=(s->active==UINT32_MAX?i:(s->active+i+(s->typed_length==e->text_length?1:0))%count);AsterNode *p=dom_select_item(node,at);if(dom_control_disabled(p))continue;
        text.length=0;if(text.data)text.data[0]=0;status=dom_option_string(p,3,&text);if(status!=ASTER_OK)break;
        bool match=text.length>=s->typed_length;for(size_t k=0;match&&k<s->typed_length;++k)match=html_lower((unsigned char)text.data[k])==html_lower((unsigned char)s->typed[k]);
        if(match){html_buffer_free(v->owner,&text);s->active=at;reveal(v,s);return v->picker==s?ASTER_OK:pick(v,node,at,0,s);}
    }
    html_buffer_free(v->owner,&text);return status;
}
AsterStatus view_select_wheel(AsterView *v,AsterNode *node,const AsterInput *e,bool *handled)
{
    *handled=false;if(!usable(v,node)||(!view_select_list(node)&&(!v->picker||v->picker->node!=node)))return ASTER_OK;
    uint32_t index;ViewNode *n=box(v,node,&index);if(!n)return ASTER_OK;*handled=true;ViewSelect *s=state(v,node,true);if(!s)return ASTER_NOMEM;
    Menu m=geometry(v,n,index,v->picker==s);int64_t top=(int64_t)s->top+(int64_t)(e->delta_y/m.line+(e->delta_y>0?1:e->delta_y<0?-1:0));
    s->top=(uint32_t)fmax(0,fmin(m.total>m.rows?m.total-m.rows:0,top));view_repaint_full(v);return ASTER_OK;
}
