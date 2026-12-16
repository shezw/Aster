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
    ui->dirty=true;ui->presented=false;view_damage_full(v);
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
    w->focus=w->kind==UI_PROMPT?0:1;ui->dirty=true;ui->presented=false;
    if (w->kind<=UI_PROMPT) view_input_clear_hover(v);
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
    html_buffer_free(v->owner,&widget->title);
    html_buffer_free(v->owner,&widget->message);
    aster_node_release(notice->control);
    aster_free(v->owner,notice);
}

AsterNode *view_ui_validation_control(const AsterView *v,const DomWidget *w)
{
    if(!v || !v->ui || !v->ui->validation || &v->ui->validation->widget!=w)return NULL;
    return v->ui->validation->control;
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
        .widget={.kind=UI_TOAST,.tone=UI_TONE_WARNING,.closable=true,.finished=release_notice}};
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
static AsterStatus write_temporal_value(AsterView *v,DomWidget *w);
static void reset_wheel_state(ViewUI *ui)
{
    if (!ui) return;
    ui->wheel_off[0]=ui->wheel_off[1]=0;
    ui->wheel_vel[0]=ui->wheel_vel[1]=0;
    ui->wheel_last_ns=ui->drag_last_ns=0;
    ui->drum_dragged=false;
}
static bool wheel_active(const ViewUI *ui)
{
    if (!ui) return false;
    return fabs(ui->wheel_off[0])>0.002 || fabs(ui->wheel_off[1])>0.002 ||
           fabs(ui->wheel_vel[0])>0.05 || fabs(ui->wheel_vel[1])>0.05;
}
static bool wrap_wheel_column(DomWidget *w,ViewUI *ui,int col)
{
    bool changed=false;
    int mod=col==0?24:60;
    int *val=col==0?&w->time_hour:&w->time_min;
    while (ui->wheel_off[col]>=0.5) {
        ui->wheel_off[col]-=1.0;
        *val=(*val+1)%mod;
        changed=true;
    }
    while (ui->wheel_off[col]<-0.5) {
        ui->wheel_off[col]+=1.0;
        *val=(*val+mod-1)%mod;
        changed=true;
    }
    return changed;
}
static void step_wheel_physics(AsterView *v)
{
    ViewUI *ui=v->ui;
    if (!ui) return;
    DomWidget *w=view_ui_modal(ui);
    if (!w || w->picker_mode!=UI_PICKER_TIME) {
        if (wheel_active(ui)) reset_wheel_state(ui);
        return;
    }
    if (!wheel_active(ui)) return;
    uint64_t now=aster_now_ns(v->owner);
    double dt=ui->wheel_last_ns && now>ui->wheel_last_ns?(double)(now-ui->wheel_last_ns)/1e9:0.016;
    if (dt>0.05) dt=0.05;
    if (dt<0.001) dt=0.001;
    ui->wheel_last_ns=now;
    int dragged_col=-1;
    if (ui->captured==w && ui->drum_dragged) {
        if (ui->button>=110 && ui->button<=114) dragged_col=0;
        else if (ui->button>=120 && ui->button<=124) dragged_col=1;
    }
    bool value_changed=false;
    for (int col=0;col<2;++col) {
        if (col==dragged_col) continue;
        if (fabs(ui->wheel_vel[col])>0.35) {
            ui->wheel_off[col]+=ui->wheel_vel[col]*dt;
            ui->wheel_vel[col]*=exp(-dt*5.8);
            if (wrap_wheel_column(w,ui,col)) value_changed=true;
            ui->dirty=true;
        } else if (fabs(ui->wheel_off[col])>0.002 || fabs(ui->wheel_vel[col])>0.0) {
            ui->wheel_vel[col]=0;
            ui->wheel_off[col]*=exp(-dt*18.0);
            if (fabs(ui->wheel_off[col])<0.004) ui->wheel_off[col]=0;
            ui->dirty=true;
        }
    }
    if (value_changed) (void)write_temporal_value(v,w);
}
bool view_ui_motion_active(const AsterView *v)
{
    if (!v || !v->ui) return false;
    if (v->ui->moving) return true;
    DomWidget *modal=view_ui_modal(v->ui);
    return modal && modal->picker_mode==UI_PICKER_TIME && wheel_active(v->ui);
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
    if (!v->owner->rendering || aster_view_frame_due(v->owner)) step_wheel_physics(v);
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
    uint64_t frame_delay=aster_view_frame_delay_ns(v->owner);
    DomWidget *modal=view_ui_modal(v->ui);
    if (modal && modal->picker_mode==UI_PICKER_TIME && wheel_active(v->ui) && delay>frame_delay)
        delay=frame_delay;
    if (!modal) {
        DomWidget *visible=v->ui->first;while (visible->next) visible=visible->next;
        if (visible->kind==UI_PROGRESS && visible->fraction<0 && delay>frame_delay) delay=frame_delay;
    }
    return delay;
}
static bool inside(AsterRect r,const AsterInput *e)
{ return e->x>=r.x && e->y>=r.y && e->x<r.x+r.width && e->y<r.y+r.height; }

static unsigned button_at(const DomWidget *w,UiGeometry g,const AsterInput *e)
{
    if (w->picker_mode==UI_PICKER_COLOR_2D) {
        if (g.color_plane.width>0 && inside(g.color_plane,e)) return 40;
        if (g.hue_bar.width>0 && inside((AsterRect){g.hue_bar.x,g.hue_bar.y-4,g.hue_bar.width,g.hue_bar.height+8},e)) return 41;
    }
    if (w->picker_mode==UI_PICKER_CALENDAR || w->picker_mode==UI_PICKER_DATETIME) {
        if (g.cal_prev.width>0 && inside(g.cal_prev,e)) return 50;
        if (g.cal_next.width>0 && inside(g.cal_next,e)) return 51;
        if (g.cal_grid.width>0 && inside(g.cal_grid,e)) {
            int col=(int)((e->x-g.cal_grid.x)/(g.cal_grid.width/7.0));
            int row=(int)((e->y-g.cal_grid.y)/(g.cal_grid.height/6.0));
            if (col>=0 && col<7 && row>=0 && row<6) return (unsigned)(60+row*7+col);
        }
        if (w->picker_mode==UI_PICKER_DATETIME) {
            if (g.time_hour_col.width>0 && inside(g.time_hour_col,e))
                return e->x<g.time_hour_col.x+g.time_hour_col.width*.5?110:114;
            if (g.time_min_col.width>0 && inside(g.time_min_col,e))
                return e->x<g.time_min_col.x+g.time_min_col.width*.5?120:124;
        }
    }
    if (w->picker_mode==UI_PICKER_MONTH) {
        if (g.cal_prev.width>0 && inside(g.cal_prev,e)) return 50;
        if (g.cal_next.width>0 && inside(g.cal_next,e)) return 51;
        if (g.cal_grid.width>0 && inside(g.cal_grid,e)) {
            int col=(int)((e->x-g.cal_grid.x)/(g.cal_grid.width/4.0));
            int row=(int)((e->y-g.cal_grid.y)/(g.cal_grid.height/3.0));
            if (col>=0 && col<4 && row>=0 && row<3) return (unsigned)(60+row*4+col);
        }
    }
    if (w->picker_mode==UI_PICKER_TIME) {
        if (g.time_hour_col.width>0 && inside(g.time_hour_col,e)) {
            int z=(int)((e->y-g.time_hour_col.y)/(g.time_hour_col.height/5.0));
            if (z>=0 && z<5) return (unsigned)(110+z);
        }
        if (g.time_min_col.width>0 && inside(g.time_min_col,e)) {
            int z=(int)((e->y-g.time_min_col.y)/(g.time_min_col.height/5.0));
            if (z>=0 && z<5) return (unsigned)(120+z);
        }
        if (g.time_presets.width>0 && inside(g.time_presets,e)) {
            int i=(int)((e->x-g.time_presets.x)/(g.time_presets.width/4.0));
            if (i>=0 && i<4) return (unsigned)(130+i);
        }
    }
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
static bool ui_clipboard_primary(AsterView *v,const AsterInput *e)
{
    const char *platform=v->owner->config.platform.platform_name;
    unsigned primary=platform && !strncmp(platform,"Mac",3)?ASTER_MOD_META:ASTER_MOD_CONTROL;
    return (e->modifiers&(ASTER_MOD_ALT|ASTER_MOD_SHIFT|ASTER_MOD_CONTROL|ASTER_MOD_META))==primary;
}
static AsterStatus ui_paste(AsterView *v,DomWidget *w)
{
    AsterPlatform *p=&v->owner->config.platform;
    if (!p->clipboard_read_text) return ASTER_OK;
    char stack_buf[1024];
    size_t len=0;
    AsterStatus st=p->clipboard_read_text(p->context,stack_buf,sizeof(stack_buf),&len);
    char *buf=stack_buf;
    char *heap=NULL;
    if (st==ASTER_LIMIT && len) {
        if (len>65536u) len=65536u;
        heap=aster_allocate(v->owner,len);
        if (!heap) return ASTER_NOMEM;
        size_t actual=0;
        st=p->clipboard_read_text(p->context,heap,len,&actual);
        if (st==ASTER_OK || st==ASTER_LIMIT) { len=actual<len?actual:len; buf=heap; st=ASTER_OK; }
    } else if (st==ASTER_OK && len>sizeof(stack_buf)) {
        len=sizeof(stack_buf);
    }
    if (st==ASTER_OK && len) {
        HtmlBuffer clean={0};
        for (size_t i=0;i<len;) {
            unsigned char c=(unsigned char)buf[i];
            if (c==0) { ++i; continue; }
            if (c=='\r' || c=='\n') { ++i; continue; }
            if (c<0x80) {
                if (!html_buffer_append(v->owner,&clean,buf+i,1)) { st=ASTER_NOMEM; break; }
                ++i; continue;
            }
            size_t seq=0; unsigned low=0x80,high=0xbf;
            if (c>=0xc2 && c<=0xdf) seq=2;
            else if (c>=0xe0 && c<=0xef) { seq=3; if (c==0xe0) low=0xa0; if (c==0xed) high=0x9f; }
            else if (c>=0xf0 && c<=0xf4) { seq=4; if (c==0xf0) low=0x90; if (c==0xf4) high=0x8f; }
            bool ok=seq && i+seq<=len;
            if (ok) {
                unsigned d=(unsigned char)buf[i+1];
                if (d<low || d>high) ok=false;
                for (size_t k=2;ok && k<seq;++k) { unsigned x=(unsigned char)buf[i+k]; if (x<0x80 || x>0xbf) ok=false; }
            }
            if (ok) { if (!html_buffer_append(v->owner,&clean,buf+i,seq)) { st=ASTER_NOMEM; break; } i+=seq; }
            else { if (!html_buffer_append(v->owner,&clean,"\xef\xbf\xbd",3)) { st=ASTER_NOMEM; break; } ++i; }
        }
        if (st==ASTER_OK && clean.length) st=replace_selection(v,w,html_string(&clean),clean.length);
        html_buffer_free(v->owner,&clean);
    }
    if (heap) aster_free(v->owner,heap);
    return (st==ASTER_DENIED || st==ASTER_UNSUPPORTED || st==ASTER_IO || st==ASTER_LIMIT)?ASTER_OK:st;
}
static AsterStatus edit_key(AsterView *v,DomWidget *w,const AsterInput *e)
{
    if (ui_clipboard_primary(v,e) && e->key[0] && !e->key[1]) {
        unsigned char k=html_lower((unsigned char)e->key[0]);
        if (k=='a') { w->selected=true;w->caret=w->value.length;return ASTER_OK; }
        if ((k=='c' || k=='x') && v->owner->config.platform.clipboard_write_text) {
            if (w->value.length) {
                AsterStatus st=v->owner->config.platform.clipboard_write_text(
                    v->owner->config.platform.context,html_string(&w->value),w->value.length);
                if (st==ASTER_OK && k=='x') { w->selected=true; return replace_selection(v,w,NULL,0); }
                return (st==ASTER_DENIED || st==ASTER_UNSUPPORTED || st==ASTER_IO)?ASTER_OK:st;
            }
            return ASTER_OK;
        }
        if (k=='v') return ui_paste(v,w);
    }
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
static AsterStatus apply_color_drag(AsterView *v,DomWidget *w,UiGeometry g,unsigned part,const AsterInput *e)
{
    if (part==40 && g.color_plane.width>0 && g.color_plane.height>0) {
        w->color_s=(float)fmin(1.0,fmax(0.0,(e->x-g.color_plane.x)/g.color_plane.width));
        w->color_v=(float)fmin(1.0,fmax(0.0,1.0-(e->y-g.color_plane.y)/g.color_plane.height));
    } else if (part==41 && g.hue_bar.width>0) {
        w->color_h=(float)(fmin(1.0,fmax(0.0,(e->x-g.hue_bar.x)/g.hue_bar.width))*360.0);
    } else return ASTER_OK;
    uint32_t c=view_ui_hsv_to_rgb(w->color_h,w->color_s,w->color_v);
    char hex[8];
    snprintf(hex,sizeof(hex),"#%06x",(unsigned)c);
    w->focus=0;w->selected=true;v->ui->dirty=true;
    return replace_selection(v,w,hex,7);
}
static AsterStatus write_temporal_value(AsterView *v,DomWidget *w)
{
    char buf[32];
    int n=0;
    if (w->picker_mode==UI_PICKER_TIME)
        n=snprintf(buf,sizeof(buf),"%02d:%02d",w->time_hour,w->time_min);
    else if (w->picker_mode==UI_PICKER_MONTH)
        n=snprintf(buf,sizeof(buf),"%04d-%02d",w->cal_year,w->cal_month);
    else if (w->picker_mode==UI_PICKER_DATETIME)
        n=snprintf(buf,sizeof(buf),"%04d-%02d-%02dT%02d:%02d",w->cal_year,w->cal_month,w->cal_day,w->time_hour,w->time_min);
    else
        n=snprintf(buf,sizeof(buf),"%04d-%02d-%02d",w->cal_year,w->cal_month,w->cal_day);
    w->focus=0;w->selected=true;v->ui->dirty=true;
    return n>0?replace_selection(v,w,buf,(size_t)n):ASTER_OK;
}
static AsterStatus apply_cal_click(AsterView *v,DomWidget *w,unsigned button)
{
    if (w->picker_mode==UI_PICKER_MONTH) {
        if (button==50) { if (w->cal_year>1) --w->cal_year; v->ui->dirty=true; return ASTER_OK; }
        if (button==51) { if (w->cal_year<9999) ++w->cal_year; v->ui->dirty=true; return ASTER_OK; }
        w->cal_month=(int)(button-60)+1;
        return write_temporal_value(v,w);
    }
    if (button==50) {
        if (--w->cal_month<1) { w->cal_month=12; if (w->cal_year>1) --w->cal_year; }
        v->ui->dirty=true;
        return ASTER_OK;
    }
    if (button==51) {
        if (++w->cal_month>12) { w->cal_month=1; if (w->cal_year<9999) ++w->cal_year; }
        v->ui->dirty=true;
        return ASTER_OK;
    }
    int cell=(int)(button-60);
    int first=view_ui_cal_first_weekday(w->cal_year,w->cal_month);
    int days=view_ui_cal_days(w->cal_year,w->cal_month);
    int y=w->cal_year,m=w->cal_month,d=cell-first+1;
    if (d<1) {
        if (--m<1) { m=12; if (y>1) --y; }
        d+=view_ui_cal_days(y,m);
    } else if (d>days) {
        d-=days;
        if (++m>12) { m=1; if (y<9999) ++y; }
    }
    w->cal_year=y;w->cal_month=m;w->cal_day=d;
    return write_temporal_value(v,w);
}
static AsterStatus apply_time_click(AsterView *v,DomWidget *w,unsigned button)
{
    static const int mins[4]={0,15,30,45};
    ViewUI *ui=v->ui;
    if (button==110 || button==111) {
        w->time_hour=(w->time_hour+23)%24;
        if (ui && w->picker_mode==UI_PICKER_TIME) { ui->wheel_off[0]=0.85; ui->wheel_vel[0]=0; ui->wheel_last_ns=aster_now_ns(v->owner); }
    } else if (button==113 || button==114) {
        w->time_hour=(w->time_hour+1)%24;
        if (ui && w->picker_mode==UI_PICKER_TIME) { ui->wheel_off[0]=-0.85; ui->wheel_vel[0]=0; ui->wheel_last_ns=aster_now_ns(v->owner); }
    } else if (button==120 || button==121) {
        w->time_min=(w->time_min+59)%60;
        if (ui && w->picker_mode==UI_PICKER_TIME) { ui->wheel_off[1]=0.85; ui->wheel_vel[1]=0; ui->wheel_last_ns=aster_now_ns(v->owner); }
    } else if (button==123 || button==124) {
        w->time_min=(w->time_min+1)%60;
        if (ui && w->picker_mode==UI_PICKER_TIME) { ui->wheel_off[1]=-0.85; ui->wheel_vel[1]=0; ui->wheel_last_ns=aster_now_ns(v->owner); }
    } else if (button>=130 && button<=133) {
        w->time_min=mins[button-130];
        if (ui) { ui->wheel_off[1]=0; ui->wheel_vel[1]=0; }
    } else return ASTER_OK;
    return write_temporal_value(v,w);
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
    UiGeometry g=view_ui_geometry(v,w,ui->width,ui->height);
    *used=modal;
    if (e->type<=ASTER_POINTER_CANCEL) {
        unsigned button=button_at(w,g,e);
        if (e->type==ASTER_POINTER_DOWN && (modal || button) && e->button==0 && !ui->captured) {
            ui->captured=w;ui->pointer=e->pointer_id;ui->button=button;ui->touch_y=e->y;ui->drag_start_y=e->y;ui->drag_last_ns=aster_now_ns(v->owner);ui->drum_dragged=false;*used=true;
            if (w->picker_mode==UI_PICKER_TIME) {
                if (button>=110 && button<=114) ui->wheel_vel[0]=0;
                else if (button>=120 && button<=124) ui->wheel_vel[1]=0;
            }
            if ((button==40 || button==41) && w->picker_mode==UI_PICKER_COLOR_2D)
                return apply_color_drag(v,w,g,button,e);
        } else if (ui->captured && ui->pointer==e->pointer_id) {
            *used=true;
            if (e->type==ASTER_POINTER_MOVE && (ui->button==40 || ui->button==41) && w->picker_mode==UI_PICKER_COLOR_2D)
                return apply_color_drag(v,w,g,ui->button,e);
            if (e->type==ASTER_POINTER_MOVE && w->picker_mode==UI_PICKER_TIME &&
                ((ui->button>=110 && ui->button<=114) || (ui->button>=120 && ui->button<=124))) {
                int col=ui->button<=114?0:1;
                if (!ui->drum_dragged && fabs(e->y-ui->drag_start_y)>4.0) ui->drum_dragged=true;
                if (ui->drum_dragged) {
                    double row_px=fmax(20.0,g.time_hour_col.height*0.26);
                    double dy=e->y-ui->touch_y;
                    double drow=-dy/row_px;
                    uint64_t now=aster_now_ns(v->owner);
                    double dt=ui->drag_last_ns && now>ui->drag_last_ns?(double)(now-ui->drag_last_ns)/1e9:0.016;
                    if (dt<0.004) dt=0.004;
                    double inst=fmax(-28.0,fmin(28.0,drow/dt));
                    ui->wheel_vel[col]=0.65*inst+0.35*ui->wheel_vel[col];
                    ui->wheel_off[col]+=drow;
                    ui->touch_y=e->y;
                    ui->drag_last_ns=now;
                    ui->wheel_last_ns=now;
                    ui->dirty=true;
                    if (wrap_wheel_column(w,ui,col)) return write_temporal_value(v,w);
                    return ASTER_OK;
                }
            }
            if (e->type==ASTER_POINTER_MOVE && e->pointer_type==ASTER_POINTER_TOUCH && !ui->button && ui->message_limit>0) {
                w->message_scroll=fmin(ui->message_limit,fmax(0,w->message_scroll+ui->touch_y-e->y));
                ui->touch_y=e->y;ui->dirty=true;
            }
            if (e->type==ASTER_POINTER_UP || e->type==ASTER_POINTER_CANCEL) {
                bool click=e->type==ASTER_POINTER_UP && ui->captured==w && ui->button==button && button;
                unsigned cap_btn=ui->button;
                bool dragged=ui->drum_dragged;
                ui->captured=NULL;
                ui->drum_dragged=false;
                if (dragged && w->picker_mode==UI_PICKER_TIME) {
                    int col=cap_btn<=114?0:1;
                    uint64_t now=aster_now_ns(v->owner);
                    if (e->type==ASTER_POINTER_CANCEL || (ui->drag_last_ns && now>ui->drag_last_ns+UINT64_C(90000000)))
                        ui->wheel_vel[col]=0;
                    ui->wheel_last_ns=now;
                    ui->dirty=true;
                    return ASTER_OK;
                }
                if (cap_btn==40 || cap_btn==41) return ASTER_OK;
                if (e->type==ASTER_POINTER_UP && cap_btn==0 && w==ui->field_picker && !inside(g.panel,e))
                    return view_ui_request(v,UI_REMOVE,w);
                if (click && button==3) {
                    w->focus=0;ui->dirty=true;
                    AsterTextPosition pos;
                    if (ui->field_layout && !w->editing &&
                        aster_text_hit_test(ui->field_layout,e->x-ui->field_x,e->y-ui->field_y,&pos)==ASTER_OK &&
                        pos.offset<=w->value.length) {w->caret=pos.offset;w->selected=false;}
                }
                else if(click && button>=50 && button<102 && (w->picker_mode==UI_PICKER_CALENDAR || w->picker_mode==UI_PICKER_MONTH || w->picker_mode==UI_PICKER_DATETIME))
                    return apply_cal_click(v,w,button);
                else if(click && button>=110 && button<=133 && (w->picker_mode==UI_PICKER_TIME || w->picker_mode==UI_PICKER_DATETIME))
                    return apply_time_click(v,w,button);
                else if(click && button>=24 && button<32 && w->palette){
                    char hex[8];
                    snprintf(hex,sizeof(hex),"#%06x",(unsigned)w->palette[button-24]);
                    w->focus=0;w->selected=true;ui->dirty=true;
                    AsterStatus st=replace_selection(v,w,hex,7);
                    if(st==ASTER_OK && w->picker_mode==UI_PICKER_COLOR_2D)view_ui_color_sync_from_hex(w);
                    return st;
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
    if (e->type==ASTER_WHEEL && (w->picker_mode==UI_PICKER_TIME || w->picker_mode==UI_PICKER_DATETIME) && e->delta_y) {
        int step=e->delta_y>0?1:-1;
        if (g.time_hour_col.width>0 && inside(g.time_hour_col,e)) {
            w->time_hour=(w->time_hour+24+step)%24;
            if (w->picker_mode==UI_PICKER_TIME) { ui->wheel_off[0]=-step*0.65; ui->wheel_vel[0]=0; ui->wheel_last_ns=aster_now_ns(v->owner); }
            return write_temporal_value(v,w);
        }
        if (g.time_min_col.width>0 && inside(g.time_min_col,e)) {
            w->time_min=(w->time_min+60+step)%60;
            if (w->picker_mode==UI_PICKER_TIME) { ui->wheel_off[1]=-step*0.65; ui->wheel_vel[1]=0; ui->wheel_last_ns=aster_now_ns(v->owner); }
            return write_temporal_value(v,w);
        }
    }
    if (ui->message_limit>0 && (e->type==ASTER_WHEEL || e->type==ASTER_KEY_DOWN)) {
        double delta=e->type==ASTER_WHEEL?e->delta_y:!strcmp(e->key,"PageDown")?g.message.height:
            !strcmp(e->key,"PageUp")?-g.message.height:0;
        if (delta) {w->message_scroll=fmin(ui->message_limit,fmax(0,w->message_scroll+delta));ui->dirty=true;return ASTER_OK;}
    }
    if (e->type==ASTER_FOCUS_OUT) { ui->captured=NULL;w->editing=false;html_buffer_clear(&w->preedit);ui->dirty=true; }
    if (e->type==ASTER_KEY_DOWN && !w->editing) {
        bool nav_next=!strcmp(e->key,"Tab") && !(e->modifiers&ASTER_MOD_SHIFT);
        bool nav_prev=!strcmp(e->key,"Tab") && (e->modifiers&ASTER_MOD_SHIFT);
        if (!strcmp(e->key,"NavigateNext")) nav_next=true;
        else if (!strcmp(e->key,"NavigatePrevious")) nav_prev=true;
        else if (w->focus && (!strcmp(e->key,"ArrowRight") || !strcmp(e->key,"ArrowDown"))) nav_next=true;
        else if (w->focus && (!strcmp(e->key,"ArrowLeft") || !strcmp(e->key,"ArrowUp"))) nav_prev=true;
        else if (!w->focus && v->navigation_mode==ASTER_NAV_SPATIAL && (!strcmp(e->key,"ArrowDown"))) nav_next=true;
        else if (!w->focus && v->navigation_mode==ASTER_NAV_SPATIAL && (!strcmp(e->key,"ArrowUp"))) nav_prev=true;
        if (nav_next || nav_prev) {
            unsigned first=w->kind==UI_PROMPT?0:1,last=w->kind==UI_ALERT?1:2;
            w->focus=nav_prev?(w->focus==first?last:w->focus-1):(w->focus==last?first:w->focus+1);
            ui->dirty=true;view_ime_notify(v);return ASTER_OK;
        }
        bool back=!strcmp(e->key,"Escape") || !strcmp(e->key,"GoBack");
        bool confirm=!strcmp(e->key,"Enter") || !strcmp(e->key,"Select") || (!strcmp(e->key," ") && w->focus);
        if (!e->repeat && (back || confirm)) {
            memcpy(v->dialog_release_key,e->key,sizeof(v->dialog_release_key));
            bool accepted=!back && w->focus!=2;
            if(accepted && ui->field_picker==w)return view_field_accept(v,w);
            finish(v,w,accepted);view_ime_notify(v);return ASTER_OK;
        }
    }
    if (w->kind==UI_PROMPT && !w->focus) {
        ui->dirty=true;
        AsterStatus st=edit(v,w,e);
        if (st==ASTER_OK) {
            if (w->picker_mode==UI_PICKER_COLOR_2D) view_ui_color_sync_from_hex(w);
            else if (w->picker_mode==UI_PICKER_CALENDAR || w->picker_mode==UI_PICKER_MONTH) view_ui_cal_sync_from_text(w);
            else if (w->picker_mode==UI_PICKER_TIME) view_ui_time_sync_from_text(w);
            else if (w->picker_mode==UI_PICKER_DATETIME) { view_ui_cal_sync_from_text(w); view_ui_time_sync_from_text(w); }
        }
        return st;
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
    if (status==ASTER_OK) view_ime_notify(v);
    *pending=status==ASTER_OK;return status;
}
