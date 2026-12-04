/* Aster | A S T E R | 2026-11-21
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "ui.h"
#include "../dom/edit.h"
#include "../graphics/gfx_internal.h"
#include <math.h>

UiGeometry view_ui_geometry(const DomWidget *w,uint32_t width,uint32_t height)
{
    bool modal=w->kind<=UI_PROMPT;
    double pad=fmin(16,width/18.),pw=fmax(1,fmin(360,width-2*pad));
    double ph=fmax(1,fmin(height-2*pad,w->keys?320:modal?(w->kind==UI_PROMPT?184:148):80));
    double x=(width-pw)/2,y=modal?(height-ph)/2:height-ph-pad;
    double bh=fmin(34,ph/4),bw=fmin(80,(pw-3*pad)/2),bottom=y+ph-pad-bh;
    UiGeometry g={.panel={x,y,pw,ph},.message={x+pad,y+pad,fmax(1,pw-2*pad),fmax(1,ph-3*pad-bh)}};
    if (modal || w->kind==UI_TOAST) g.primary=(AsterRect){x+pw-pad-bw,bottom,bw,bh};
    if (w->kind==UI_CONFIRM || w->kind==UI_PROMPT)
        g.secondary=(AsterRect){g.primary.x-pad/2-bw,bottom,bw,bh};
    if (w->kind==UI_PROMPT) {
        g.field=(AsterRect){x+pad,bottom-bh-pad/2,pw-2*pad,bh};
        if(w->keys){
            double row=w->palette?fmin(28,ph*.1):0;
            double available=fmax(0,g.field.y-g.message.y-30-row);
            double key_height=fmin(136,available*.75);
            g.keypad=(AsterRect){g.field.x,g.field.y-key_height,g.field.width,key_height};
            g.field.y-=key_height;
            g.keypad.y+=g.field.height;
            if(row>0)g.palette=(AsterRect){g.field.x,g.field.y-row,g.field.width,row};
        }
        g.message.height=fmax(1,g.field.y-g.palette.height-g.message.y-pad/2);
    }
    if (!modal) {
        if (w->cancellable) g.secondary=(AsterRect){x+pw-pad-bw,y+pad,bw,bh};
        if (w->kind==UI_TOAST) g.primary.y=y+pad;
        if (w->cancellable || w->kind==UI_TOAST) g.message.width=fmax(1,g.message.width-bw-pad);
        g.message.height=fmax(1,ph-2*pad-(w->kind==UI_PROGRESS?12:0));
        if (w->kind==UI_PROGRESS) g.progress=(AsterRect){x+pad,y+ph-pad-6,pw-2*pad,6};
    }
    return g;
}
AsterRect view_ui_swatch_rect(UiGeometry g,size_t index)
{
    double width=g.palette.width/8;
    return (AsterRect){g.palette.x+index*width+1,g.palette.y+1,
                       fmax(0,width-2),fmax(0,g.palette.height-2)};
}
static AsterColor rgb(uint32_t value)
{ return (AsterColor){(uint8_t)(value>>16),(uint8_t)(value>>8),(uint8_t)value,255}; }
AsterRect view_ui_key_rect(UiGeometry g,size_t index)
{
    double col=g.keypad.width/5,row=g.keypad.height/4;
    return (AsterRect){g.keypad.x+(index%5)*col+1,g.keypad.y+(index/5)*row+1,
                       fmax(0,col-2),fmax(0,row-2)};
}
static AsterStatus shape(AsterGraphics *scene,AsterRect r,float radius,AsterColor color,AsterDrawNode **out)
{
    if (r.width<=0 || r.height<=0) return ASTER_OK;
    AsterPath *path=NULL;AsterDrawNode *node=NULL;
    AsterStatus s=aster_path_create(scene,&path);
    if (s==ASTER_OK) s=aster_path_round_rect(path,r.x,r.y,r.width,r.height,radius);
    AsterPathStyle style={.fill={.kind=ASTER_BRUSH_SOLID,.color=color}};
    if (s==ASTER_OK) s=aster_draw_path(scene,path,&style,&node);
    if (s==ASTER_OK) s=aster_draw_append(aster_graphics_root(scene),node);
    if (s==ASTER_OK && out) *out=node;return s;
}
static AsterStatus rect(AsterGraphics *scene,AsterRect r,float radius,AsterColor color)
{ return shape(scene,r,radius,color,NULL); }
static AsterStatus draw_layout(AsterView *v,AsterTextLayout *layout,AsterRect box,
    double scroll_x,double scroll_y,AsterColor color)
{
    AsterGraphics *scene=v->ui->scene;AsterImage *image=NULL;AsterDrawNode *node=NULL;float x=0,y=0;
    scene->text_raster_scale=v->pixel_ratio;
    AsterStatus s=aster_text_image_clipped(layout,scene,color,(AsterRect){scroll_x,scroll_y,box.width,box.height},&image,&x,&y);
    if (s==ASTER_OK) s=aster_draw_image(scene,image,&node);
    if (s==ASTER_OK) s=aster_draw_transform(node,(AsterTransform){1/v->pixel_ratio,0,0,1/v->pixel_ratio,box.x+x/v->pixel_ratio-scroll_x,box.y+y/v->pixel_ratio-scroll_y});
    if (s==ASTER_OK) s=aster_draw_append(aster_graphics_root(scene),node);
    return s;
}
static AsterStatus label(AsterView *v,AsterRect box,const char *text,size_t length,AsterColor color,bool center)
{
    if (!length || box.width<=0 || box.height<=0) return ASTER_OK;
    AsterTextLayout *layout=NULL;
    AsterTextStyle style={.size=15,.max_width=box.width,.align=center?ASTER_TEXT_CENTER:ASTER_TEXT_LEFT};
    AsterStatus s=aster_text_layout(v->text,text,length,&style,&layout);
    if (s==ASTER_OK) s=draw_layout(v,layout,box,0,0,color);
    aster_text_layout_destroy(layout);return s;
}
static const AsterColor ink={28,41,52,255},paper={250,251,252,255},accent={32,86,140,255},soft={223,230,237,255};
static AsterStatus button(AsterView *v,AsterRect box,const char *name,bool focused)
{
    if (box.width<=0) return ASTER_OK;
    AsterStatus s=rect(v->ui->scene,box,4,focused?accent:soft);
    box.y+=fmax(0,(box.height-21)/2);
    if (s==ASTER_OK) s=label(v,box,name,strlen(name),focused?paper:ink,true);
    return s;
}
static AsterStatus prompt_value(AsterView *v,DomWidget *w,AsterRect field)
{
    ViewUI *ui=v->ui;
    HtmlBuffer display={0};const HtmlBuffer *value=&w->value;size_t at=w->caret;
    if (w->editing && w->preedit.length) {
        const char *text=html_string(value);
        if ((!w->selected && !html_buffer_append(v->owner,&display,text,at)) ||
            !html_buffer_append(v->owner,&display,w->preedit.data,w->preedit.length) ||
            (!w->selected && !html_buffer_append(v->owner,&display,text+at,value->length-at))) {
            html_buffer_free(v->owner,&display);return ASTER_NOMEM;
        }
        at=(w->selected?0:at)+w->preedit.length;value=&display;
    }
    AsterTextStyle style={.size=15,.single_line=true,.caret_mapping=true};
    AsterStatus s=aster_text_layout(v->text,html_string(value),value->length,&style,&ui->field_layout);
    AsterTextCaret caret={.height=18};
    if (s==ASTER_OK && value->length) s=aster_text_caret(ui->field_layout,(AsterTextPosition){at,ASTER_TEXT_DOWNSTREAM},&caret);
    double scroll=fmax(0,caret.x-field.width+2);
    ui->field_x=field.x-scroll;ui->field_y=field.y;
    ui->caret=(AsterRect){ui->field_x+caret.x,field.y,1,fmin(field.height,caret.height)};
    if (s==ASTER_OK && value->length) s=draw_layout(v,ui->field_layout,field,scroll,0,ink);
    if (s==ASTER_OK && !w->focus && (!w->selected || w->editing)) s=rect(ui->scene,ui->caret,0,ink);
    html_buffer_free(v->owner,&display);return s;
}
static AsterStatus compose(AsterView *v,DomWidget *w)
{
    ViewUI *ui=v->ui;UiGeometry g=view_ui_geometry(w,ui->width,ui->height);
    bool modal=w->kind<=UI_PROMPT;
    AsterStatus s=ASTER_OK;
    if (modal) s=rect(ui->scene,(AsterRect){0,0,ui->width,ui->height},0,(AsterColor){17,29,40,92});
    if (s==ASTER_OK) s=rect(ui->scene,g.panel,8,accent);
    AsterRect inner={g.panel.x+1,g.panel.y+1,g.panel.width-2,g.panel.height-2};
    if (s==ASTER_OK) s=rect(ui->scene,inner,7,paper);
    if (s==ASTER_OK && w->message.length) {
        AsterTextLayout *message=NULL;
        AsterTextStyle style={.size=15,.max_width=g.message.width};
        s=aster_text_layout(v->text,html_string(&w->message),w->message.length,&style,&message);
        if (s==ASTER_OK) {
            ui->message_limit=fmax(0,aster_text_metrics(message).height-g.message.height);
            w->message_scroll=fmin(w->message_scroll,ui->message_limit);
            s=draw_layout(v,message,g.message,0,w->message_scroll,ink);
        }
        aster_text_layout_destroy(message);
    }
    if (s==ASTER_OK && g.field.width>0) {
        s=rect(ui->scene,g.field,3,w->focus?soft:accent);
        AsterRect field={g.field.x+2,g.field.y+2,g.field.width-4,g.field.height-4};
        if (s==ASTER_OK) s=rect(ui->scene,field,2,w->selected?(AsterColor){215,233,251,255}:paper);
        if(w->palette && field.width>32){
            uint32_t value;
            AsterRect sample={field.x+field.width-24,field.y+3,20,fmax(0,field.height-6)};
            if(s==ASTER_OK && dom_simple_color((AsterStringView){html_string(&w->value),w->value.length},&value))
                s=rect(ui->scene,sample,2,rgb(value));
            field.width-=25;
        }
        field.x+=5;field.y+=3;field.width-=10;field.height-=6;
        if (s==ASTER_OK && field.width>0 && field.height>0) s=prompt_value(v,w,field);
    }
    if(w->palette && g.palette.height>=4){
        for(size_t i=0;i<8 && s==ASTER_OK;++i){
            AsterRect box=view_ui_swatch_rect(g,i);
            s=rect(ui->scene,box,3,soft);
            box.x++;box.y++;box.width-=2;box.height-=2;
            if(s==ASTER_OK)s=rect(ui->scene,box,2,rgb(w->palette[i]));
        }
    }
    if(w->keys && g.keypad.height>=12)
        for(size_t i=0;i<20 && s==ASTER_OK;++i)
            if(w->keys[i])s=button(v,view_ui_key_rect(g,i),w->keys[i],false);
    if (s==ASTER_OK && g.progress.width>0) {
        s=rect(ui->scene,g.progress,3,soft);
        if (w->fraction<0) {ui->moving_range=g.progress.width*.7;g.progress.width*=.30;}
        else g.progress.width*=w->fraction;
        if (s==ASTER_OK) s=shape(ui->scene,g.progress,3,accent,w->fraction<0?&ui->moving:NULL);
    }
    if (s==ASTER_OK) s=button(v,g.secondary,"Cancel",modal && w->focus==2);
    if (s==ASTER_OK) s=button(v,g.primary,w->kind==UI_TOAST?"Close":"OK",modal && w->focus==1);
    return s;
}
void view_ui_size(AsterView *v,AsterDrawTarget target)
{
    ViewUI *ui=v->ui;
    /* Modal waits can receive a resized target before the outer event loop. */
    uint32_t width=target.width==v->pixel_width?v->width:(uint32_t)round(target.width/v->pixel_ratio);
    uint32_t height=target.height==v->pixel_height?v->height:(uint32_t)round(target.height/v->pixel_ratio);
    if(ui->width!=width || ui->height!=height)ui->dirty=true;
    ui->width=width;ui->height=height;
}
AsterStatus view_ui_paint(AsterView *v,AsterDrawTarget target)
{
    view_ui_tick(v);ViewUI *ui=v->ui;if (!ui) return ASTER_OK;
    view_ui_size(v,target);
    AsterStatus s=ASTER_OK;
    if (!ui->scene) s=aster_graphics_create_offscreen(v->graphics,&ui->scene);
    if (s==ASTER_OK && ui->dirty) {
        ui->moving=NULL;ui->message_limit=0;aster_graphics_reset(ui->scene);aster_text_layout_destroy(ui->field_layout);ui->field_layout=NULL;ui->caret=(AsterRect){0};
        DomWidget *w=view_ui_modal(ui);
        if (!w) { w=ui->first;while (w->next) w=w->next; }
        s=aster_draw_transform(aster_graphics_root(ui->scene),(AsterTransform){v->pixel_ratio,0,0,v->pixel_ratio,0,0});
        if(s==ASTER_OK)s=compose(v,w);
    }
    if (s==ASTER_OK && ui->moving) {
        double phase=(aster_now_ns(v->owner)%UINT64_C(1600000000))/800000000.;
        double x=ui->moving_range*(1-fabs(1-phase));
        s=aster_draw_transform(ui->moving,(AsterTransform){1,0,0,1,x,0});
    }
    if (s==ASTER_OK) s=aster_graphics_target(ui->scene,target);
    if (s==ASTER_OK) s=aster_graphics_render_over(ui->scene);
    ui->dirty=s!=ASTER_OK;return s;
}
