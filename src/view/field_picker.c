/* Aster | Native date, time and color controls | 2026-11-27
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "control.h"
#include "ui.h"
#include <math.h>

typedef struct {
    DomWidget widget;
    AsterView *view;
    AsterNode *node;
    DomInputType type;
    const char *keys[20];
    uint64_t revision;
    bool initially_connected;
} FieldPicker;

bool view_value_field(const AsterNode *node)
{
    if(!dom_is(node,"input"))return false;
    DomInputType type=dom_input_type(node);
    return type>=DOM_INPUT_COLOR && type<=DOM_INPUT_DATETIME;
}

static const char *field_format(DomInputType type)
{
    switch(type){
    case DOM_INPUT_DATE:return "YYYY-MM-DD";
    case DOM_INPUT_MONTH:return "YYYY-MM";
    case DOM_INPUT_WEEK:return "YYYY-Www";
    case DOM_INPUT_TIME:return "hh:mm";
    case DOM_INPUT_DATETIME:return "YYYY-MM-DDThh:mm";
    default:return "#RRGGBB";
    }
}

AsterStatus view_field_text(AsterNode *node,AsterStringView raw,bool measure,HtmlBuffer *out)
{
    Aster *a=node->document->owner;
    DomInputType type=dom_input_type(node);
    const char *format=field_format(type);
    size_t length=strlen(format);
    if(type!=DOM_INPUT_DATETIME && type!=DOM_INPUT_TIME){
        if(!raw.length || (measure && raw.length<=length))raw=(AsterStringView){format,length};
        return html_buffer_append(a,out,raw.data,raw.length)?ASTER_OK:ASTER_NOMEM;
    }
    size_t width;
    AsterStatus status=dom_temporal_clock_width(node,type,raw,&width);
    if(status!=ASTER_OK)return status;
    if(type==DOM_INPUT_DATETIME){
        size_t split=0;
        while(split<raw.length && raw.data[split]!='T')++split;
        if(!html_buffer_append(a,out,raw.length?raw.data:"YYYY-MM-DD",raw.length?split:10) ||
           !html_buffer_append(a,out," ",1))return ASTER_NOMEM;
        if(split<raw.length){raw.data+=split+1;raw.length-=split+1;}
    }
    if(!raw.length)return html_buffer_append(a,out,"hh:mm:ss.sss",width)?ASTER_OK:ASTER_NOMEM;
    char clock[]="00:00:00.000";
    memcpy(clock,raw.data,raw.length<width?raw.length:width);
    return html_buffer_append(a,out,clock,width)?ASTER_OK:ASTER_NOMEM;
}

double view_field_end_width(const ViewNode *n)
{
    return view_value_field(n->node) && dom_input_type(n->node)!=DOM_INPUT_COLOR?
        fmin(n->box.content_width,20):0;
}

static AsterRect field_part(const ViewNode *n)
{
    AsterRect rect={n->x+n->box.border[VIEW_LEFT]+n->box.padding[VIEW_LEFT],
                    n->y+n->box.border[VIEW_TOP]+n->box.padding[VIEW_TOP],
                    n->box.content_width,n->box.content_height};
    if(dom_input_type(n->node)!=DOM_INPUT_COLOR){
        rect.width=view_field_end_width(n);
        if(!css_computed_keyword(n->style,CSS_DIRECTION,"rtl"))
            rect.x+=n->box.content_width-rect.width;
    }
    return rect;
}

AsterStatus view_field_decoration(AsterView *v,ViewNode *n,AsterDrawNode *parent)
{
    AsterRect rect=field_part(n);
    if(rect.width<=0 || rect.height<=0)return ASTER_OK;
    if(dom_input_type(n->node)!=DOM_INPUT_COLOR)
        return view_control_arrow(v,parent,&rect,-1,view_paint_color(n->style,CSS_COLOR));
    AsterStringView value;
    AsterStatus status=dom_edit_get(n->node,&value);
    if(status!=ASTER_OK)return status;
    uint32_t rgb=0;
    dom_simple_color(value,&rgb);
    AsterColor color={(uint8_t)(rgb>>16),(uint8_t)(rgb>>8),(uint8_t)rgb,255};
    return view_fill_rectangle(v,parent,rect.x,rect.y,rect.width,rect.height,color,UINT32_MAX);
}

static bool editable_field(AsterView *v,AsterNode *node)
{
    return node && !v->owner->closed && node->document==v->document &&
           view_value_field(node) && dom_picker_mutable(node) && dom_dialog_allows(v->document,node);
}

static void release_picker(DomWidget *widget)
{
    FieldPicker *p=(FieldPicker *)widget;
    Aster *owner=p->view->owner;
    if(p->view->ui && p->view->ui->field_picker==widget)p->view->ui->field_picker=NULL;
    html_buffer_free(owner,&widget->value);
    html_buffer_free(owner,&widget->message);
    html_buffer_free(owner,&widget->preedit);
    aster_node_release(p->node);
    aster_free(owner,p);
}

static bool current(FieldPicker *p)
{
    return editable_field(p->view,p->node) && dom_input_type(p->node)==p->type &&
           (!p->initially_connected || view_ancestor(p->view->document->root,p->node)) &&
           p->node->edit && p->node->edit->value_revision==p->revision;
}

void view_field_refresh(AsterView *v)
{
    DomWidget *widget=v->ui?v->ui->field_picker:NULL;
    if(widget && !current((FieldPicker *)widget))view_ui_request(v,UI_REMOVE,widget);
}

static const char *const calendar_keys[20]={
    "1","2","3","-","Clear","4","5","6",":","Back","7","8","9",".","W","0","T",NULL,NULL,NULL};
static const uint32_t basic_colors[8]={
    0x000000,0xffffff,0xc52d48,0xee841b,0xf6c638,0x21875a,0x287ac8,0x8251b0};
static const char *const color_keys[20]={
    "1","2","3","A","Clear","4","5","6","B","Back","7","8","9","C","D","0","#","E","F",NULL};

AsterStatus view_field_open(AsterView *v,AsterNode *node,const AsterInput *e)
{
    if(!editable_field(v,node) || view_ui_modal(v->ui))return ASTER_OK;
    bool connected=view_ancestor(v->document->root,node);
    if(e && !connected)return ASTER_OK;
    DomInputType type=dom_input_type(node);
    if(e && e->type==ASTER_POINTER_UP && e->pointer_type!=ASTER_POINTER_TOUCH && type!=DOM_INPUT_COLOR){
        if(!node->view_slot || node->view_slot>v->count)return ASTER_OK;
        uint32_t i=node->view_slot-1;
        double x=e->x,y=e->y;
        AsterRect part=field_part(&v->nodes[i]);
        if(!view_local_point(v,i,&x,&y) || x<part.x || x>=part.x+part.width ||
           y<part.y || y>=part.y+part.height)return ASTER_OK;
    }
    if(e && e->type==ASTER_KEY_DOWN){
        if(e->modifiers&(ASTER_MOD_CONTROL|ASTER_MOD_META))return ASTER_OK;
        if(strcmp(e->key,"Enter") && strcmp(e->key," ") &&
           !(e->modifiers&ASTER_MOD_ALT && !strcmp(e->key,"ArrowDown")))return ASTER_OK;
    }
    if(e && e->type==ASTER_POINTER_UP && !aster_document_consume_user_activation(v->document))return ASTER_OK;
    if(e && e->type==ASTER_KEY_DOWN)(void)aster_document_consume_user_activation(v->document);
    AsterStringView raw;
    AsterStatus status=dom_edit_get(node,&raw);
    if(status!=ASTER_OK)return status;
    FieldPicker *p=aster_allocate(v->owner,sizeof(*p));
    if(!p)return ASTER_NOMEM;
    status=aster_node_retain(node);
    if(status!=ASTER_OK){aster_free(v->owner,p);return status;}
    *p=(FieldPicker){.initially_connected=connected,.view=v,.node=node,.type=type,.revision=node->edit->value_revision,
        .widget={.kind=UI_PROMPT,.finished=release_picker}};
    memcpy(p->keys,type==DOM_INPUT_COLOR?color_keys:calendar_keys,sizeof(p->keys));
    if(type!=DOM_INPUT_COLOR){
        bool clock=type==DOM_INPUT_TIME || type==DOM_INPUT_DATETIME;
        if(!clock){p->keys[8]=NULL;p->keys[13]=NULL;}
        if(type==DOM_INPUT_TIME)p->keys[3]=NULL;
        if(type!=DOM_INPUT_WEEK)p->keys[14]=NULL;
        if(type!=DOM_INPUT_DATETIME)p->keys[16]=NULL;
    }
    p->widget.keys=p->keys;
    if(type==DOM_INPUT_COLOR)p->widget.palette=basic_colors;
    const char *format=field_format(type);
    if(e && e->type==ASTER_TEXT_INPUT)raw=(AsterStringView){e->text,e->text_length};
    if(!html_buffer_append(v->owner,&p->widget.message,format,strlen(format)) ||
       !html_buffer_append(v->owner,&p->widget.value,raw.data,raw.length))status=ASTER_NOMEM;
    if(status==ASTER_OK)status=view_ui_request(v,UI_OPEN,&p->widget);
    if(status!=ASTER_OK){release_picker(&p->widget);return status;}
    v->ui->field_picker=&p->widget;
    if(e && e->type==ASTER_TEXT_INPUT)p->widget.selected=false;
    view_damage_full(v);
    return ASTER_OK;
}

AsterStatus view_show_picker(void *opaque,AsterNode *node)
{
    AsterView *v=opaque;
    if(dom_is(node,"select"))return view_select_open(v,node);
    return view_value_field(node)?view_field_open(v,node,NULL):ASTER_OK;
}

/* Validate while the editor owns the draft. Dismiss it before author
 * callbacks so removing the control or opening another dialog is safe. */
AsterStatus view_field_accept(AsterView *v,DomWidget *w)
{
    FieldPicker *p=(FieldPicker *)w;
    if(!current(p))return view_ui_request(v,UI_REMOVE,w);
    AsterStringView raw={html_string(&w->value),w->value.length};
    HtmlBuffer canonical={0};
    AsterStatus status=ASTER_OK;
    bool valid;
    if(p->type==DOM_INPUT_COLOR)valid=dom_simple_color(raw,NULL);
    else{
        status=dom_temporal_sanitize(v->owner,p->type,raw.data,raw.length,&canonical);
        valid=!raw.length || canonical.length;
    }
    html_buffer_free(v->owner,&canonical);
    if(status!=ASTER_OK)return status;
    if(!valid){
        const char *format=field_format(p->type);
        html_buffer_clear(&w->message);
        if(!html_buffer_append(v->owner,&w->message,"Invalid value. Use ",19) ||
           !html_buffer_append(v->owner,&w->message,format,strlen(format)))return ASTER_NOMEM;
        w->focus=0;w->selected=true;
        return view_ui_request(v,UI_UPDATE,w);
    }
    AsterNode *node=p->node;
    DomInputType type=p->type;
    bool connected=p->initially_connected;
    status=aster_node_retain(node);
    if(status!=ASTER_OK)return status;
    bool changed=false;
    status=dom_edit_user_set(node,raw.data,raw.length,&changed);
    if(status==ASTER_OK){
        view_ui_request(v,UI_REMOVE,w);
        if(changed){
            const DomUIEvent input={.kind=DOM_UI_EVENT,.bubbles=true,.composed=true};
            bool was_dispatching=v->dispatching;
            v->dispatching=true;++v->owner->callback_depth;
            status=view_ui_event(v,node,"input",&input,NULL);
            if(status==ASTER_OK && editable_field(v,node) && dom_input_type(node)==type &&
               (!connected || view_ancestor(v->document->root,node)))
                status=view_editor_commit(v,node);
            else dom_edit_commit(node);
            --v->owner->callback_depth;v->dispatching=was_dispatching;
        }
    }
    aster_node_release(node);
    return status;
}
