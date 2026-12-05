/* Aster | A S T E R | 2026-11-21
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "ui.h"
#include "../dom/validation.h"
#include <math.h>
#include <stdio.h>

DomWidget *view_ui_modal(ViewUI *ui)
{
    for (DomWidget *w=ui?ui->first:NULL;w;w=w->next) if (w->kind<=UI_PROMPT) return w;
    return NULL;
}
static void finish(AsterView *v,DomWidget *w,bool accepted)
{
    ViewUI *ui=v->ui;
    DomWidget **slot=&ui->first;
    while (*slot && *slot!=w) slot=&(*slot)->next;
    if (!*slot) return;
    *slot=w->next;w->next=NULL;w->done=true;w->accepted=accepted;
    if (ui->captured==w) ui->captured=NULL;
    ui->dirty=true;view_damage_full(v);
    if (!ui->first) {
        aster_text_layout_destroy(ui->field_layout);aster_graphics_destroy(ui->scene);aster_free(v->owner,ui);v->ui=NULL;
    }
    if (w->finished) w->finished(w);
    aster_wake(v->owner);
}
void view_ui_clear(AsterView *v)
{
    while (v->ui) finish(v,v->ui->first,false);
}
AsterStatus view_ui_request(void *context,UiAction action,DomWidget *w)
{
    AsterView *v=context;
    if (action==UI_REMOVE) { if (v->ui && !w->done) finish(v,w,w->accepted);return ASTER_OK; }
    if (action==UI_UPDATE) { if (v->ui) v->ui->dirty=true;aster_wake(v->owner);return ASTER_OK; }
    if (w->synchronous && !v->wait_dialog) { w->done=true;return ASTER_OK; }
    if (!v->ui) {
        v->ui=aster_allocate(v->owner,sizeof(*v->ui));if (!v->ui) return ASTER_NOMEM;
        *v->ui=(ViewUI){.width=v->width,.height=v->height};
    }
    ViewUI *ui=v->ui;
    DomWidget **slot=&ui->first;
    if (!w->synchronous) while (*slot) slot=&(*slot)->next;
    w->next=*slot;*slot=w;w->selected=w->kind==UI_PROMPT;w->caret=w->value.length;
    w->focus=w->kind==UI_PROMPT?0:1;ui->dirty=true;
    aster_wake(v->owner);
    if (!w->synchronous) return ASTER_OK;
    AsterStatus status=v->wait_dialog(v->dialog_context,v);
    if (!w->done) finish(v,w,false);
    return status;
}
/* A validation notice borrows the existing non-modal display path. The view
 * owns at most one and retains the control until dismissal or view teardown. */
typedef struct ValidationNotice {
    DomWidget widget;
    AsterView *view;
    AsterNode *control;
    uint64_t revision;
} ValidationNotice;

static void release_notice(DomWidget *widget)
{
    ValidationNotice *notice=(ValidationNotice *)widget;
    AsterView *v=notice->view;
    if(v->ui && v->ui->validation==notice)v->ui->validation=NULL;
    html_buffer_free(v->owner,&widget->message);
    aster_node_release(notice->control);
    aster_free(v->owner,notice);
}

AsterStatus view_validation_notice(void *context,AsterNode *control,bool *shown)
{
    AsterView *v=context;
    *shown=false;
    if(!view_ancestor(v->document->root,control))return ASTER_OK;
    unsigned flags;
    if(!dom_control_will_validate(control))return ASTER_OK;
    AsterStatus status=dom_control_flags(control,DOM_ALL_CONSTRAINTS,&flags);
    if(status!=ASTER_OK || !flags)return status;
    status=view_focus(v,control,false,-1);
    if(status!=ASTER_OK || view_active(v)!=control)return status;
    AsterStringView message;
    status=dom_validation_message(control,&message);
    if(status!=ASTER_OK || !message.length)return status;
    ValidationNotice *notice=aster_allocate(v->owner,sizeof(*notice));
    if(!notice)return ASTER_NOMEM;
    *notice=(ValidationNotice){.view=v,.revision=v->document->revision,
        .widget={.kind=UI_TOAST,.finished=release_notice}};
    status=aster_node_retain(control);
    if(status!=ASTER_OK){aster_free(v->owner,notice);return status;}
    notice->control=control;
    if(!html_buffer_append(v->owner,&notice->widget.message,message.data,message.length)){
        release_notice(&notice->widget);return ASTER_NOMEM;
    }
    if(v->ui && v->ui->validation)finish(v,&v->ui->validation->widget,false);
    status=view_ui_request(v,UI_OPEN,&notice->widget);
    if(status!=ASTER_OK)release_notice(&notice->widget);
    else {v->ui->validation=notice;*shown=true;view_damage_full(v);}
    return status;
}

static void refresh_notice(AsterView *v,ValidationNotice *notice)
{
    if(view_active(v)!=notice->control){
        finish(v,&notice->widget,false);
        return;
    }
    if(notice->revision==v->document->revision)return;
    AsterStringView message;
    AsterStatus status=dom_validation_message(notice->control,&message);
    HtmlBuffer *old=&notice->widget.message;
    if(status!=ASTER_OK || !message.length || message.length!=old->length ||
       memcmp(message.data,old->data,message.length)){
        finish(v,&notice->widget,false);
        return;
    }
    notice->revision=v->document->revision;
}
void view_ui_tick(AsterView *v)
{
    if (!v->ui) return;
    view_field_refresh(v);
    if(!v->ui)return;
    if(v->ui->validation){
        refresh_notice(v,v->ui->validation);
        if(!v->ui)return;
    }
    uint64_t now=aster_now_ns(v->owner);
    for (DomWidget *w=v->ui->first,*next;w;w=next) {
        next=w->next;if (w->expires && w->expires<=now) finish(v,w,true);
    }
}
uint64_t view_ui_delay(AsterView *v)
{
    if (!v->ui) return UINT64_MAX;
    uint64_t now=aster_now_ns(v->owner),delay=UINT64_MAX;
    for (DomWidget *w=v->ui->first;w;w=w->next)
        if (w->expires) { uint64_t d=w->expires>now?w->expires-now:0;if (d<delay) delay=d; }
    if (!view_ui_modal(v->ui)) {
        DomWidget *visible=v->ui->first;while (visible->next) visible=visible->next;
        if (visible->kind==UI_PROGRESS && visible->fraction<0 && delay>UINT64_C(16000000)) delay=UINT64_C(16000000);
    }
    return delay;
}
static bool inside(AsterRect r,const AsterInput *e)
{ return e->x>=r.x && e->y>=r.y && e->x<r.x+r.width && e->y<r.y+r.height; }

static unsigned button_at(const DomWidget *w,UiGeometry g,const AsterInput *e)
{
    if (w->kind==UI_PROMPT && inside(g.field,e)) return 3;
    if(w->palette && g.palette.height>=4 && inside(g.palette,e))
        for(unsigned i=0;i<8;++i)
            if(inside(view_ui_swatch_rect(g,i),e))return 24+i;
    if(w->keys && g.keypad.height>=12 && inside(g.keypad,e))
        for(unsigned i=0;i<20;++i)
            if(w->keys[i] && inside(view_ui_key_rect(g,i),e))return 4+i;
    if (inside(g.primary,e)) return 1;
    if (inside(g.secondary,e)) return 2;
    return 0;
}
static AsterStatus replace_selection(AsterView *v,DomWidget *w,const char *bytes,size_t n)
{
    size_t start=w->selected?0:w->caret,end=w->selected?w->value.length:w->caret;
    if (start==end && end==w->value.length) {
        if (n && !html_buffer_append(v->owner,&w->value,bytes,n)) return ASTER_NOMEM;
    } else {
        HtmlBuffer result={0};
        if (!html_buffer_append(v->owner,&result,html_string(&w->value),start) ||
            !html_buffer_append(v->owner,&result,bytes,n) ||
            !html_buffer_append(v->owner,&result,html_string(&w->value)+end,w->value.length-end)) {
            html_buffer_free(v->owner,&result);return ASTER_NOMEM;
        }
        html_buffer_free(v->owner,&w->value);w->value=result;
    }
    w->caret=start+n;w->selected=false;return ASTER_OK;
}
typedef struct { size_t pos,prev,next; } Boundaries;
static AsterStatus cluster(void *context,uint32_t begin,uint32_t end)
{
    Boundaries *b=context;
    if (begin<b->pos && end>=b->pos) b->prev=begin;
    if (begin<=b->pos && end>b->pos) b->next=end;
    return ASTER_OK;
}
static AsterStatus edit_key(AsterView *v,DomWidget *w,const AsterInput *e)
{
    if ((e->modifiers&(ASTER_MOD_META|ASTER_MOD_CONTROL)) && (!strcmp(e->key,"a") || !strcmp(e->key,"A"))) {
        w->selected=true;w->caret=w->value.length;return ASTER_OK;
    }
    if (!strcmp(e->key,"Home") || !strcmp(e->key,"End")) {
        w->caret=!strcmp(e->key,"Home")?0:w->value.length;w->selected=false;return ASTER_OK;
    }
    bool left=!strcmp(e->key,"ArrowLeft"),right=!strcmp(e->key,"ArrowRight");
    bool back=!strcmp(e->key,"Backspace"),del=!strcmp(e->key,"Delete");
    if (!(left || right || back || del)) return ASTER_OK;
    if (w->selected) {
        if (back || del) return replace_selection(v,w,NULL,0);
        w->caret=left?0:w->value.length;w->selected=false;return ASTER_OK;
    }
    Boundaries b={w->caret,0,w->value.length};
    AsterStatus status=aster_text_graphemes(v->text,html_string(&w->value),w->value.length,cluster,&b);
    if (status!=ASTER_OK) return status;
    if (left || right) { w->caret=left?b.prev:b.next;return ASTER_OK; }
    size_t start=back?b.prev:w->caret,end=back?w->caret:b.next;
    if (end>start) {
        memmove(w->value.data+start,w->value.data+end,w->value.length-end+1);
        w->value.length-=end-start;w->caret=start;
    }
    return ASTER_OK;
}
static AsterStatus edit(AsterView *v,DomWidget *w,const AsterInput *e)
{
    if (e->type==ASTER_COMPOSITION_START) { w->editing=true;return ASTER_OK; }
    if (e->type==ASTER_COMPOSITION_UPDATE) {
        HtmlBuffer value={0};if (!html_buffer_append(v->owner,&value,e->text,e->text_length)) return ASTER_NOMEM;
        html_buffer_free(v->owner,&w->preedit);w->preedit=value;w->editing=true;return ASTER_OK;
    }
    if (e->type==ASTER_COMPOSITION_END) {
        html_buffer_clear(&w->preedit);w->editing=false;
        return e->text_length?replace_selection(v,w,e->text,e->text_length):ASTER_OK;
    }
    if (e->type==ASTER_TEXT_INPUT) return replace_selection(v,w,e->text,e->text_length);
    if (e->type==ASTER_KEY_DOWN && !w->editing) return edit_key(v,w,e);
    return ASTER_OK;
}
AsterStatus view_ui_input(AsterView *v,const AsterInput *e,bool *used)
{
    *used=false;
    if (e->type==ASTER_KEY_UP && v->dialog_release_key[0] && !strcmp(e->key,v->dialog_release_key)) {
        v->dialog_release_key[0]=0;*used=true;return ASTER_OK;
    }
    view_field_refresh(v);
    ViewUI *ui=v->ui;if (!ui) return ASTER_OK;
    DomWidget *w=view_ui_modal(ui);bool modal=w!=NULL;
    if(w && w==ui->field_picker && e->type==ASTER_FOCUS_OUT)
        return view_ui_request(v,UI_REMOVE,w);
    if (e->type==ASTER_VIEWPORT_RESIZE) return ASTER_OK;
    if (!w) { w=ui->first;while (w->next) w=w->next; }
    UiGeometry g=view_ui_geometry(w,ui->width,ui->height);
    *used=modal;
    if (e->type<=ASTER_POINTER_CANCEL) {
        unsigned button=button_at(w,g,e);
        if (e->type==ASTER_POINTER_DOWN && (modal || button) && e->button==0 && !ui->captured) {
            ui->captured=w;ui->pointer=e->pointer_id;ui->button=button;ui->touch_y=e->y;*used=true;
        } else if (ui->captured && ui->pointer==e->pointer_id) {
            *used=true;
            if (e->type==ASTER_POINTER_MOVE && e->pointer_type==ASTER_POINTER_TOUCH && !ui->button && ui->message_limit>0) {
                w->message_scroll=fmin(ui->message_limit,fmax(0,w->message_scroll+ui->touch_y-e->y));
                ui->touch_y=e->y;ui->dirty=true;
            }
            if (e->type==ASTER_POINTER_UP || e->type==ASTER_POINTER_CANCEL) {
                bool click=e->type==ASTER_POINTER_UP && ui->captured==w && ui->button==button && button;
                ui->captured=NULL;
                if (click && button==3) {
                    w->focus=0;ui->dirty=true;
                    AsterTextPosition pos;
                    if (ui->field_layout && !w->editing &&
                        aster_text_hit_test(ui->field_layout,e->x-ui->field_x,e->y-ui->field_y,&pos)==ASTER_OK &&
                        pos.offset<=w->value.length) {w->caret=pos.offset;w->selected=false;}
                }
                else if(click && button>=24 && w->palette){
                    char hex[8];
                    snprintf(hex,sizeof(hex),"#%06x",(unsigned)w->palette[button-24]);
                    w->focus=0;w->selected=true;ui->dirty=true;
                    return replace_selection(v,w,hex,7);
                }
                else if(click && button>=4 && button<24 && w->keys){
                    const char *key=w->keys[button-4];
                    w->focus=0;ui->dirty=true;
                    if(!strcmp(key,"Clear")){w->selected=true;return replace_selection(v,w,"",0);}
                    if(!strcmp(key,"Back")){
                        AsterInput del={.type=ASTER_KEY_DOWN,.key="Backspace"};
                        return edit_key(v,w,&del);
                    }
                    return replace_selection(v,w,key,strlen(key));
                }
                else if(click && button==1 && ui->field_picker==w)return view_field_accept(v,w);
                else if (click) finish(v,w,button==1);
            }
        }
        return ASTER_OK;
    }
    if (!modal) return ASTER_OK;
    if (ui->message_limit>0 && (e->type==ASTER_WHEEL || e->type==ASTER_KEY_DOWN)) {
        double delta=e->type==ASTER_WHEEL?e->delta_y:!strcmp(e->key,"PageDown")?g.message.height:
            !strcmp(e->key,"PageUp")?-g.message.height:0;
        if (delta) {w->message_scroll=fmin(ui->message_limit,fmax(0,w->message_scroll+delta));ui->dirty=true;return ASTER_OK;}
    }
    if (e->type==ASTER_FOCUS_OUT) { ui->captured=NULL;w->editing=false;html_buffer_clear(&w->preedit);ui->dirty=true; }
    if (e->type==ASTER_KEY_DOWN && !w->editing) {
        if (!strcmp(e->key,"Tab")) {
            unsigned first=w->kind==UI_PROMPT?0:1,last=w->kind==UI_ALERT?1:2;
            w->focus=(e->modifiers&ASTER_MOD_SHIFT)?(w->focus==first?last:w->focus-1):(w->focus==last?first:w->focus+1);
            ui->dirty=true;return ASTER_OK;
        }
        if (!e->repeat && (!strcmp(e->key,"Escape") || !strcmp(e->key,"Enter") || (!strcmp(e->key," ") && w->focus))) {
            memcpy(v->dialog_release_key,e->key,sizeof(v->dialog_release_key));
            bool accepted=strcmp(e->key,"Escape") && w->focus!=2;
            if(accepted && ui->field_picker==w)return view_field_accept(v,w);
            finish(v,w,accepted);return ASTER_OK;
        }
    }
    if (w->kind==UI_PROMPT && !w->focus) {
        ui->dirty=true;return edit(v,w,e);
    }
    return ASTER_OK;
}
static AsterStatus route_modal(void *context,const AsterInput *e)
{
    bool used;return view_ui_input(context,e,&used);
}
AsterStatus aster_view_modal_frame(AsterView *v,AsterDrawTarget target,bool *pending)
{
    if (!v || !pending) return ASTER_INVALID;
    *pending=false;DomWidget *w=view_ui_modal(v->ui);
    if (!w || !w->synchronous) return ASTER_OK;
    view_ui_size(v,target);
    AsterStatus status=ASTER_OK;
    while (!w->done && v->owner->input_head && status==ASTER_OK)
        status=aster_input_modal_one(v->owner,route_modal,v);
    if (status!=ASTER_OK || w->done) return status;
    /* A parser-blocking script can prompt before the first page paint.
     * Never run layout, timers, event listeners, or a JS checkpoint here. */
    if (v->busy) {
        if (!target.pixels || target.stride_pixels<target.width) return ASTER_INVALID;
        for (uint32_t y=0;y<target.height;++y) for (uint32_t x=0;x<target.width;++x)
            target.pixels[(size_t)y*target.stride_pixels+x]=0xffffffff;
    } else {
        status=aster_graphics_target(v->graphics,target);
        if (status==ASTER_OK) status=aster_graphics_render(v->graphics,v->transparent_background?(AsterColor){0,0,0,0}:(AsterColor){255,255,255,255});
    }
    if (status==ASTER_OK) status=view_ui_paint(v,target);
    *pending=status==ASTER_OK;return status;
}
