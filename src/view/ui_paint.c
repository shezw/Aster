/* Aster | A S T E R | 2026-11-21
 * Porcelain & Celadon native UI overlays, 2D color picker & 7-column calendar
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "ui.h"
#include "ui_theme.h"
#include "../dom/edit.h"
#include "../graphics/gfx_internal.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

uint32_t view_ui_hsv_to_rgb(float h,float s,float v)
{
    while (h<0.f) h+=360.f;
    while (h>=360.f) h-=360.f;
    s=fminf(1.f,fmaxf(0.f,s));
    v=fminf(1.f,fmaxf(0.f,v));
    float c=v*s,hp=h/60.f,x=c*(1.f-fabsf(fmodf(hp,2.f)-1.f)),m=v-c;
    float r=0,g=0,b=0;
    if (hp<1.f) {r=c;g=x;} else if (hp<2.f) {r=x;g=c;}
    else if (hp<3.f) {g=c;b=x;} else if (hp<4.f) {g=x;b=c;}
    else if (hp<5.f) {r=x;b=c;} else {r=c;b=x;}
    uint32_t ri=(uint32_t)lroundf((r+m)*255.f);
    uint32_t gi=(uint32_t)lroundf((g+m)*255.f);
    uint32_t bi=(uint32_t)lroundf((b+m)*255.f);
    return (ri<<16)|(gi<<8)|bi;
}
void view_ui_color_sync_from_hex(DomWidget *w)
{
    uint32_t c=0x2f6973;
    if (!dom_simple_color((AsterStringView){html_string(&w->value),w->value.length},&c)) {
        if (w->color_v<=0.f && w->color_s<=0.f && w->color_h<=0.f) {
            w->color_h=189.f;w->color_s=0.59f;w->color_v=0.45f;
        }
        return;
    }
    float r=((c>>16)&255)/255.f,g=((c>>8)&255)/255.f,b=(c&255)/255.f;
    float mx=fmaxf(r,fmaxf(g,b)),mn=fminf(r,fminf(g,b)),d=mx-mn;
    w->color_v=mx;
    w->color_s=mx>0.f?d/mx:0.f;
    if (d>1e-5f) {
        if (mx==r) w->color_h=60.f*fmodf((g-b)/d+6.f,6.f);
        else if (mx==g) w->color_h=60.f*((b-r)/d+2.f);
        else w->color_h=60.f*((r-g)/d+4.f);
    }
}
int view_ui_cal_days(int y,int m)
{
    static const int d[12]={31,28,31,30,31,30,31,31,30,31,30,31};
    if (m<1 || m>12) return 30;
    if (m==2 && ((y%4==0 && y%100!=0) || y%400==0)) return 29;
    return d[m-1];
}
/* Monday = 0 .. Sunday = 6 (ISO week matching Stitch M T W T F S S) */
int view_ui_cal_first_weekday(int y,int m)
{
    static const int t[12]={0,3,2,5,0,3,5,1,4,6,2,4};
    if (m<3) --y;
    int sun0=(y+y/4-y/100+y/400+t[m-1]+1)%7;
    if (sun0<0) sun0+=7;
    return (sun0+6)%7;
}
void view_ui_cal_sync_from_text(DomWidget *w)
{
    const char *s=html_string(&w->value);
    int y=0,m=0,d=0;
    if (w->value.length>=10 && s[4]=='-' && s[7]=='-' && sscanf(s,"%4d-%2d-%2d",&y,&m,&d)==3 &&
        y>=1 && y<=9999 && m>=1 && m<=12 && d>=1 && d<=view_ui_cal_days(y,m)) {
        w->cal_year=y;w->cal_month=m;w->cal_day=d;
    } else if (w->value.length>=7 && s[4]=='-' && sscanf(s,"%4d-%2d",&y,&m)==2 &&
        y>=1 && y<=9999 && m>=1 && m<=12) {
        w->cal_year=y;w->cal_month=m;if (w->cal_day<1) w->cal_day=1;
    } else if (w->cal_year<=0) {
        w->cal_year=2026;w->cal_month=12;w->cal_day=9;
    }
}
void view_ui_time_sync_from_text(DomWidget *w)
{
    const char *s=html_string(&w->value);
    const char *t=strchr(s,'T');
    if (!t) t=strchr(s,' ');
    const char *p=t?(t+1):s;
    int hh=0,mm=0;
    if (sscanf(p,"%2d:%2d",&hh,&mm)==2 && hh>=0 && hh<=23 && mm>=0 && mm<=59) {
        w->time_hour=hh;w->time_min=mm;
    } else if (w->time_hour<0 || w->time_hour>23 || w->time_min<0 || w->time_min>59) {
        w->time_hour=12;w->time_min=0;
    }
}

static UiDockMode resolve_dock(const AsterView *v,const DomWidget *w,uint32_t width,uint32_t height)
{
    /* Only heavy interactive pickers (color, calendar, time, month, datetime)
     * adapt to touch bottom-sheet / right-drawer docking. Light alerts, confirms,
     * prompts stay centered; reminders/toasts sit at top-center. */
    if (w->picker_mode==UI_PICKER_KEYPAD) return UI_DOCK_CENTER;
    AsterFormFactor ff=(v && v->owner)?v->owner->config.platform.identity.form_factor:ASTER_FORM_UNSPECIFIED;
    bool touch_form=(ff==ASTER_FORM_MOBILE || ff==ASTER_FORM_EMBEDDED);
    bool portrait=height>=width;
    if (portrait && (touch_form || w->opened_by_touch || width<=480)) return UI_DOCK_BOTTOM;
    if (!portrait && width>=560 && (touch_form || w->opened_by_touch)) return UI_DOCK_RIGHT;
    return UI_DOCK_CENTER;
}
static void place_modal_buttons(UiGeometry *g,double ix,double iw,double bottom,double bh,double center_bw,double gap,bool full_split,bool has_secondary)
{
    if (full_split) {
        if (has_secondary) {
            double bw=fmax(40,(iw-10)*.5);
            g->secondary=(AsterRect){ix,bottom,bw,bh};
            g->primary=(AsterRect){ix+bw+10,bottom,bw,bh};
        } else {
            g->primary=(AsterRect){ix,bottom,iw,bh};
        }
    } else {
        double bw=fmin(center_bw,has_secondary?(iw-gap)*.5:iw);
        g->primary=(AsterRect){ix+iw-bw,bottom,bw,bh};
        if (has_secondary) g->secondary=(AsterRect){g->primary.x-gap-bw,bottom,bw,bh};
    }
}
UiGeometry view_ui_geometry(const AsterView *v,const DomWidget *w,uint32_t width,uint32_t height)
{
    UiDockMode dock=resolve_dock(v,w,width,height);
    double safe_edge=(width>=120 && height>=120)?12.0:0.0;
    if (w->picker_mode==UI_PICKER_COLOR_2D) {
        if (dock!=UI_DOCK_CENTER) {
            double edge=10,pad=16;
            double pw=dock==UI_DOCK_BOTTOM?fmax(1,width-2*edge):fmax(1,fmin(width-2*edge,fmax(348,width*.38)));
            double ph=dock==UI_DOCK_BOTTOM?fmax(1,fmin(height-2*edge,408)):fmax(1,fmin(height-2*edge,height<=560?height-2*edge:500));
            double x=dock==UI_DOCK_BOTTOM?edge:(width-edge-pw);
            double y=dock==UI_DOCK_BOTTOM?(height-edge-ph):((height-ph)*.5);
            double ix=x+pad+(dock==UI_DOCK_RIGHT?8:0);
            double iw=fmax(1,x+pw-pad-ix);
            double iy=y+pad+(dock==UI_DOCK_BOTTOM?10:0);
            double bh=42,bottom=y+ph-pad-bh;
            UiGeometry g={.panel={x,y,pw,ph},.dock=dock};
            place_modal_buttons(&g,ix,iw,bottom,bh,80,10,true,true);
            double field_h=38,pal_h=30,hue_h=18;
            g.field=(AsterRect){ix,bottom-14-field_h,fmax(120,iw*.48),field_h};
            g.palette=(AsterRect){ix,g.field.y-14-pal_h,iw,pal_h};
            g.hue_bar=(AsterRect){ix,g.palette.y-14-hue_h,iw,hue_h};
            g.color_plane=(AsterRect){ix,iy,iw,fmax(60,g.hue_bar.y-14-iy)};
            return g;
        }
        bool compact=height<380;
        double pad=compact?16:20;
        double pw=fmax(1,fmin(compact?360:368,width-2*fmax(safe_edge,pad)));
        double ph=fmax(1,fmin(height-2*fmax(safe_edge,pad),compact?318:356));
        double x=(width-pw)/2,y=(height-ph)/2;
        double bh=34,bw=fmin(80,(pw-3*pad)/2),bottom=y+ph-pad-bh;
        UiGeometry g={.panel={x,y,pw,ph},.dock=UI_DOCK_CENTER};
        g.primary=(AsterRect){x+pw-pad-bw,bottom,bw,bh};
        g.secondary=(AsterRect){g.primary.x-10-bw,bottom,bw,bh};
        double iw=fmax(1,pw-2*pad);
        if (compact) {
            /* Keep swatch row at y=100..128 so compact touch pickers align predictably. */
            g.color_plane=(AsterRect){x+pad,y+12,iw,66};
            g.palette=(AsterRect){x+pad,y+84,iw,28};
            g.hue_bar=(AsterRect){x+pad,y+122,iw,12};
            g.field=(AsterRect){x+pad,y+148,fmax(110,iw*.48),34};
        } else {
            g.color_plane=(AsterRect){x+pad,y+pad,iw,132};
            g.hue_bar=(AsterRect){x+pad,g.color_plane.y+g.color_plane.height+14,iw,12};
            g.palette=(AsterRect){x+pad,g.hue_bar.y+g.hue_bar.height+14,iw,26};
            g.field=(AsterRect){x+pad,g.palette.y+g.palette.height+16,fmax(120,iw*.46),34};
        }
        return g;
    }
    if (w->picker_mode==UI_PICKER_CALENDAR || w->picker_mode==UI_PICKER_DATETIME) {
        bool dt=w->picker_mode==UI_PICKER_DATETIME;
        if (dock!=UI_DOCK_CENTER) {
            double edge=10,pad=16;
            double pw=dock==UI_DOCK_BOTTOM?fmax(1,width-2*edge):fmax(1,fmin(width-2*edge,fmax(348,width*.38)));
            double target_h=dt?454:398;
            double ph=dock==UI_DOCK_BOTTOM?fmax(1,fmin(height-2*edge,target_h)):fmax(1,fmin(height-2*edge,height<=560?height-2*edge:520));
            double x=dock==UI_DOCK_BOTTOM?edge:(width-edge-pw);
            double y=dock==UI_DOCK_BOTTOM?(height-edge-ph):((height-ph)*.5);
            double ix=x+pad+(dock==UI_DOCK_RIGHT?8:0);
            double iw=fmax(1,x+pw-pad-ix);
            double iy=y+pad+(dock==UI_DOCK_BOTTOM?10:0);
            double bh=42,bottom=y+ph-pad-bh;
            UiGeometry g={.panel={x,y,pw,ph},.dock=dock};
            place_modal_buttons(&g,ix,iw,bottom,bh,80,10,true,true);
            g.field=(AsterRect){ix,iy,iw,38};
            double nav_y=g.field.y+g.field.height+12;
            g.cal_prev=(AsterRect){ix,nav_y,34,34};
            g.cal_next=(AsterRect){ix+iw-34,nav_y,34,34};
            double grid_y=nav_y+34+22;
            double time_bar_h=dt?46:0;
            double grid_h=fmax(72,bottom-14-time_bar_h-grid_y);
            g.cal_grid=(AsterRect){ix,grid_y,iw,grid_h};
            if (dt) {
                double ty=g.cal_grid.y+g.cal_grid.height+10;
                double col_w=fmax(48,(iw-24)*.5);
                g.time_hour_col=(AsterRect){ix,ty,col_w,36};
                g.time_min_col=(AsterRect){ix+col_w+24,ty,col_w,36};
            }
            return g;
        }
        bool compact=height<(dt?420:380);
        double pad=compact?14:18;
        double pw=fmax(1,fmin(336,width-2*fmax(safe_edge,pad)));
        double ph=fmax(1,fmin(height-2*fmax(safe_edge,pad),dt?(compact?330:384):(compact?318:338)));
        double x=(width-pw)/2,y=(height-ph)/2;
        double bh=34,bw=fmin(80,(pw-3*pad)/2),bottom=y+ph-pad-bh;
        double iw=fmax(1,pw-2*pad);
        UiGeometry g={.panel={x,y,pw,ph},.dock=UI_DOCK_CENTER};
        g.primary=(AsterRect){x+pw-pad-bw,bottom,bw,bh};
        g.secondary=(AsterRect){g.primary.x-10-bw,bottom,bw,bh};
        g.field=(AsterRect){x+pad,y+pad,iw,34};
        double nav_y=g.field.y+g.field.height+10;
        g.cal_prev=(AsterRect){x+pad,nav_y,28,28};
        g.cal_next=(AsterRect){x+pw-pad-28,nav_y,28,28};
        double grid_y=nav_y+28+22;
        double time_bar_h=dt?40:0;
        double grid_h=fmax(60,bottom-12-time_bar_h-grid_y);
        g.cal_grid=(AsterRect){x+pad,grid_y,iw,grid_h};
        if (dt) {
            double ty=g.cal_grid.y+g.cal_grid.height+8;
            double col_w=fmax(40,(iw-22)*.5);
            g.time_hour_col=(AsterRect){x+pad,ty,col_w,30};
            g.time_min_col=(AsterRect){x+pad+col_w+22,ty,col_w,30};
        }
        return g;
    }
    if (w->picker_mode==UI_PICKER_MONTH) {
        if (dock!=UI_DOCK_CENTER) {
            double edge=10,pad=16;
            double pw=dock==UI_DOCK_BOTTOM?fmax(1,width-2*edge):fmax(1,fmin(width-2*edge,fmax(336,width*.36)));
            double ph=dock==UI_DOCK_BOTTOM?fmax(1,fmin(height-2*edge,336)):fmax(1,fmin(height-2*edge,height<=560?height-2*edge:440));
            double x=dock==UI_DOCK_BOTTOM?edge:(width-edge-pw);
            double y=dock==UI_DOCK_BOTTOM?(height-edge-ph):((height-ph)*.5);
            double ix=x+pad+(dock==UI_DOCK_RIGHT?8:0);
            double iw=fmax(1,x+pw-pad-ix);
            double iy=y+pad+(dock==UI_DOCK_BOTTOM?10:0);
            double bh=42,bottom=y+ph-pad-bh;
            UiGeometry g={.panel={x,y,pw,ph},.dock=dock};
            place_modal_buttons(&g,ix,iw,bottom,bh,80,10,true,true);
            g.field=(AsterRect){ix,iy,iw,38};
            double nav_y=g.field.y+g.field.height+12;
            g.cal_prev=(AsterRect){ix,nav_y,34,34};
            g.cal_next=(AsterRect){ix+iw-34,nav_y,34,34};
            double grid_y=nav_y+34+12;
            g.cal_grid=(AsterRect){ix,grid_y,iw,fmax(60,bottom-14-grid_y)};
            return g;
        }
        double pad=18;
        double pw=fmax(1,fmin(316,width-2*fmax(safe_edge,pad)));
        double ph=fmax(1,fmin(height-2*fmax(safe_edge,pad),276));
        double x=(width-pw)/2,y=(height-ph)/2;
        double bh=34,bw=fmin(80,(pw-3*pad)/2),bottom=y+ph-pad-bh;
        double iw=fmax(1,pw-2*pad);
        UiGeometry g={.panel={x,y,pw,ph},.dock=UI_DOCK_CENTER};
        g.primary=(AsterRect){x+pw-pad-bw,bottom,bw,bh};
        g.secondary=(AsterRect){g.primary.x-10-bw,bottom,bw,bh};
        g.field=(AsterRect){x+pad,y+pad,iw,34};
        double nav_y=g.field.y+g.field.height+12;
        g.cal_prev=(AsterRect){x+pad,nav_y,28,28};
        g.cal_next=(AsterRect){x+pw-pad-28,nav_y,28,28};
        double grid_y=nav_y+28+10;
        g.cal_grid=(AsterRect){x+pad,grid_y,iw,fmax(48,bottom-12-grid_y)};
        return g;
    }
    if (w->picker_mode==UI_PICKER_TIME) {
        if (dock!=UI_DOCK_CENTER) {
            double edge=10,pad=16;
            double pw=dock==UI_DOCK_BOTTOM?fmax(1,width-2*edge):fmax(1,fmin(width-2*edge,fmax(336,width*.36)));
            double ph=dock==UI_DOCK_BOTTOM?fmax(1,fmin(height-2*edge,416)):fmax(1,fmin(height-2*edge,height<=560?height-2*edge:480));
            double x=dock==UI_DOCK_BOTTOM?edge:(width-edge-pw);
            double y=dock==UI_DOCK_BOTTOM?(height-edge-ph):((height-ph)*.5);
            double ix=x+pad+(dock==UI_DOCK_RIGHT?8:0);
            double iw=fmax(1,x+pw-pad-ix);
            double iy=y+pad+(dock==UI_DOCK_BOTTOM?10:0);
            double bh=42,bottom=y+ph-pad-bh;
            UiGeometry g={.panel={x,y,pw,ph},.dock=dock};
            place_modal_buttons(&g,ix,iw,bottom,bh,80,10,true,true);
            g.field=(AsterRect){ix,iy,iw,38};
            double preset_h=36;
            g.time_presets=(AsterRect){ix,bottom-14-preset_h,iw,preset_h};
            double drum_y=g.field.y+g.field.height+24;
            double drum_h=fmax(110,g.time_presets.y-12-drum_y);
            double col_w=fmax(56,(iw-26)*.5);
            g.time_hour_col=(AsterRect){ix,drum_y,col_w,drum_h};
            g.time_min_col=(AsterRect){ix+col_w+26,drum_y,col_w,drum_h};
            return g;
        }
        bool compact=height<380;
        double pad=height<340?14:18;
        double pw=fmax(1,fmin(compact?300:320,width-2*fmax(safe_edge,pad)));
        double ph=fmax(1,fmin(height-2*fmax(safe_edge,pad),height<340?268:(compact?304:356)));
        double x=(width-pw)/2,y=(height-ph)/2;
        double bh=34,bw=fmin(80,(pw-3*pad)/2),bottom=y+ph-pad-bh;
        double iw=fmax(1,pw-2*pad);
        UiGeometry g={.panel={x,y,pw,ph},.dock=UI_DOCK_CENTER};
        g.primary=(AsterRect){x+pw-pad-bw,bottom,bw,bh};
        g.secondary=(AsterRect){g.primary.x-10-bw,bottom,bw,bh};
        g.field=(AsterRect){x+pad,y+pad,iw,34};
        double preset_h=28;
        g.time_presets=(AsterRect){x+pad,bottom-12-preset_h,iw,preset_h};
        double drum_y=g.field.y+g.field.height+24;
        double drum_h=fmax(80,g.time_presets.y-12-drum_y);
        double col_w=fmax(48,(iw-24)*.5);
        g.time_hour_col=(AsterRect){x+pad,drum_y,col_w,drum_h};
        g.time_min_col=(AsterRect){x+pad+col_w+24,drum_y,col_w,drum_h};
        return g;
    }
    bool modal=w->kind<=UI_PROMPT;
    bool spacious=modal && !w->keys && width>=440 && height>=240;
    double pad=spacious?20:fmax(safe_edge,fmin(16,width/18.));
    double max_w=spacious?400:(w->kind==UI_TOAST?380:360);
    double pw=fmax(1,fmin(max_w,width-2*pad));
    double ph_target=w->keys?320:modal?(w->kind==UI_PROMPT?(spacious?186:176):(spacious?148:142)):(w->kind==UI_TOAST?54:80);
    double ph=fmax(1,fmin(height-2*pad,ph_target));
    double x=(width-pw)/2,y=modal?(height-ph)/2:pad;
    if (w->kind==UI_TOAST) {
        AsterNode *ctrl=view_ui_validation_control(v,w);
        if (ctrl && ctrl->view_slot && ctrl->view_slot<=v->count) {
            const ViewNode *cn=&v->nodes[ctrl->view_slot-1];
            if (cn->node==ctrl && cn->has_bounds) {
                AsterRect box=view_client_bounds(v,ctrl->view_slot-1);
                double top_end=pad+ph+8;
                double bottom_y=fmax(pad,(double)height-pad-ph);
                bool hits_top=box.height>0 && box.y<top_end && box.y+box.height>0;
                bool hits_bottom=box.height>0 && box.y+box.height>bottom_y-8 && box.y<(double)height;
                if (hits_top && (!hits_bottom || box.y+box.height*0.5<(double)height*0.5))
                    y=bottom_y;
            }
        }
    }
    double bh=fmin(spacious?36:34,ph/4),bw=fmin(spacious?84:80,(pw-3*pad)/2),bottom=y+ph-pad-bh;
    UiGeometry g={.panel={x,y,pw,ph},.message={x+pad,y+pad,fmax(1,pw-2*pad),fmax(1,ph-3*pad-bh)},.dock=UI_DOCK_CENTER};
    if (modal) g.primary=(AsterRect){x+pw-pad-bw,bottom,bw,bh};
    if (w->kind==UI_TOAST && w->closable) {
        double sz=fmin(28,ph-16);
        g.primary=(AsterRect){x+pw-12-sz,y+(ph-sz)/2,sz,sz};
    }
    if (w->kind==UI_CONFIRM || w->kind==UI_PROMPT)
        g.secondary=(AsterRect){g.primary.x-(spacious?10:pad/2)-bw,bottom,bw,bh};
    if (w->kind==UI_PROMPT) {
        g.field=(AsterRect){x+pad,bottom-bh-(spacious?16:pad/2),pw-2*pad,bh};
        if(w->keys){
            double row=w->palette?fmin(28,ph*.1):0;
            double available=fmax(0,g.field.y-g.message.y-30-row);
            double key_height=fmin(136,available*.75);
            g.keypad=(AsterRect){g.field.x,g.field.y-key_height,g.field.width,key_height};
            g.field.y-=key_height;
            g.keypad.y+=g.field.height;
            if(row>0)g.palette=(AsterRect){g.field.x,g.field.y-row-4,g.field.width,row};
            g.keypad.y+=4;g.keypad.height=fmax(0,g.keypad.height-4);
        }
        g.message.height=fmax(1,g.field.y-g.palette.height-g.message.y-(spacious?12:pad/2));
    }
    if (!modal) {
        if (w->cancellable) {
            double cbh=fmin(30,fmax(22,ph-34));
            g.secondary=(AsterRect){x+pw-pad-bw,y+pad-2,bw,cbh};
            g.message.width=fmax(1,g.message.width-bw-pad);
        }
        if (w->kind==UI_TOAST) {
            double lead=w->tone!=UI_TONE_NONE?26:0;
            double right_edge=w->closable?(g.primary.x-8):(x+pw-pad);
            g.message.x=x+pad+lead;
            g.message.width=fmax(1,right_edge-g.message.x);
            g.message.y=y+6;
            g.message.height=fmax(1,ph-12);
        } else {
            g.message.height=fmax(1,ph-2*pad-12);
            g.progress=(AsterRect){x+pad,y+ph-pad-6,pw-2*pad,6};
        }
    }
    return g;
}
AsterRect view_ui_swatch_rect(UiGeometry g,size_t index)
{
    double width=g.palette.width/8;
    return (AsterRect){g.palette.x+index*width+2,g.palette.y+2,
                       fmax(0,width-4),fmax(0,g.palette.height-4)};
}
static AsterColor rgb(uint32_t value)
{ return (AsterColor){(uint8_t)(value>>16),(uint8_t)(value>>8),(uint8_t)value,255}; }
AsterRect view_ui_key_rect(UiGeometry g,size_t index)
{
    double col=g.keypad.width/5,row=g.keypad.height/4;
    return (AsterRect){g.keypad.x+(index%5)*col+2,g.keypad.y+(index/5)*row+2,
                       fmax(0,col-4),fmax(0,row-4)};
}
static AsterStatus shape(AsterGraphics *scene,AsterRect r,float radius,AsterColor color,AsterDrawNode **out)
{
    if (r.width<=0 || r.height<=0) return ASTER_OK;
    AsterPath *path=NULL;AsterDrawNode *node=NULL;
    AsterStatus s=aster_path_create(scene,&path);
    if (s==ASTER_OK) s=aster_path_round_rect(path,(float)r.x,(float)r.y,(float)r.width,(float)r.height,radius);
    AsterPathStyle style={.fill={.kind=ASTER_BRUSH_SOLID,.color=color}};
    if (s==ASTER_OK) s=aster_draw_path(scene,path,&style,&node);
    if (s==ASTER_OK) s=aster_draw_append(aster_graphics_root(scene),node);
    if (s==ASTER_OK && out) *out=node;return s;
}
static AsterStatus rect(AsterGraphics *scene,AsterRect r,float radius,AsterColor color)
{ return shape(scene,r,radius,color,NULL); }
static AsterStatus stroke_box(AsterGraphics *scene,AsterRect r,float radius,float width,AsterColor color)
{
    if (r.width<=0 || r.height<=0) return ASTER_OK;
    AsterPath *path=NULL;AsterDrawNode *node=NULL;
    AsterStatus s=aster_path_create(scene,&path);
    if (s==ASTER_OK) s=aster_path_round_rect(path,(float)r.x,(float)r.y,(float)r.width,(float)r.height,radius);
    AsterPathStyle style={.stroke={.kind=ASTER_BRUSH_SOLID,.color=color},.stroke_width=width};
    if (s==ASTER_OK) s=aster_draw_path(scene,path,&style,&node);
    if (s==ASTER_OK) s=aster_draw_append(aster_graphics_root(scene),node);
    return s;
}
static AsterStatus stroke_cmds(AsterGraphics *scene,const AsterPathCommand *cmds,size_t count,float width,AsterColor color)
{
    AsterPath *p=NULL;AsterDrawNode *node=NULL;
    AsterPathStyle style={.stroke={.kind=ASTER_BRUSH_SOLID,.color=color},.stroke_width=width,.cap=ASTER_CAP_ROUND,.join=ASTER_JOIN_ROUND};
    AsterStatus s=aster_path_create(scene,&p);
    if (s==ASTER_OK) s=aster_path_set(p,cmds,count);
    if (s==ASTER_OK) s=aster_draw_path(scene,p,&style,&node);
    if (s==ASTER_OK) s=aster_draw_append(aster_graphics_root(scene),node);
    return s;
}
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
static AsterStatus label_ex(AsterView *v,AsterRect box,const char *text,size_t length,float size,AsterColor color,AsterTextAlign align,bool vcenter)
{
    if (!length || box.width<=0 || box.height<=0) return ASTER_OK;
    AsterTextLayout *layout=NULL;
    AsterTextStyle style={.size=size,.max_width=(float)box.width,.align=align};
    AsterStatus s=aster_text_layout(v->text,text,length,&style,&layout);
    if (s==ASTER_OK) {
        if (vcenter) {
            double h=aster_text_metrics(layout).height;
            double dy=fmax(0,(box.height-h)*.5);
            box.y+=dy;box.height=fmax(1,box.height-dy);
        }
        s=draw_layout(v,layout,box,0,0,color);
    }
    aster_text_layout_destroy(layout);return s;
}
static AsterStatus button(AsterView *v,const AsterUiTheme *t,AsterRect box,const char *name,bool primary,bool focused)
{
    if (box.width<=0) return ASTER_OK;
    AsterStatus s=ASTER_OK;
    if (focused) {
        AsterRect ring={box.x-2,box.y-2,box.width+4,box.height+4};
        s=rect(v->ui->scene,ring,8,t->focus_ring);
    }
    if (primary) {
        if (s==ASTER_OK) s=rect(v->ui->scene,box,6,t->primary);
        if (s==ASTER_OK && box.width>8 && box.height>3)
            s=rect(v->ui->scene,(AsterRect){box.x+3,box.y+1,box.width-6,1},0.5f,t->primary_highlight);
    } else {
        if (s==ASTER_OK) s=rect(v->ui->scene,box,6,focused?t->primary:t->outline_strong);
        AsterRect inner={box.x+1,box.y+1,fmax(0,box.width-2),fmax(0,box.height-2)};
        if (s==ASTER_OK) s=rect(v->ui->scene,inner,5,t->surface);
        if (s==ASTER_OK && inner.width>6 && inner.height>2)
            s=rect(v->ui->scene,(AsterRect){inner.x+2,inner.y,inner.width-4,1},0.5f,t->top_highlight);
    }
    if (s==ASTER_OK) s=label_ex(v,box,name,strlen(name),13.5f,primary?t->on_primary:t->on_surface,ASTER_TEXT_CENTER,true);
    return s;
}
static AsterStatus draw_ghost_close(AsterGraphics *scene,const AsterUiTheme *t,AsterRect box)
{
    if (box.width<=0 || box.height<=0) return ASTER_OK;
    double cx=box.x+box.width*.5,cy=box.y+box.height*.5,r=4.2;
    AsterPathCommand cmds[]={
        {.op=ASTER_MOVE,.p={(float)(cx-r),(float)(cy-r)}},{.op=ASTER_LINE,.p={(float)(cx+r),(float)(cy+r)}},
        {.op=ASTER_MOVE,.p={(float)(cx+r),(float)(cy-r)}},{.op=ASTER_LINE,.p={(float)(cx-r),(float)(cy+r)}},
    };
    return stroke_cmds(scene,cmds,4,1.5f,t->on_surface_muted);
}
static AsterStatus key_tile(AsterView *v,const AsterUiTheme *t,AsterRect box,const char *name)
{
    if (box.width<=0 || box.height<=0) return ASTER_OK;
    bool action=name[0] && name[1];
    AsterStatus s=rect(v->ui->scene,box,5,t->outline);
    AsterRect inner={box.x+1,box.y+1,fmax(0,box.width-2),fmax(0,box.height-2)};
    if (s==ASTER_OK) s=rect(v->ui->scene,inner,4,action?t->surface_recessed:t->surface);
    if (s==ASTER_OK) s=label_ex(v,inner,name,strlen(name),action?12.f:13.5f,action?t->on_surface_muted:t->on_surface,ASTER_TEXT_CENTER,true);
    return s;
}
static AsterStatus draw_toast_badge(AsterView *v,const AsterUiTheme *t,UiTone tone,double cx,double cy)
{
    if (tone==UI_TONE_NONE) return ASTER_OK;
    AsterGraphics *scene=v->ui->scene;
    AsterColor bg=tone==UI_TONE_SUCCESS?t->success:tone==UI_TONE_WARNING?t->warning:tone==UI_TONE_ERROR?t->danger:t->primary;
    AsterColor fg=tone==UI_TONE_WARNING?t->on_surface:t->on_primary;
    AsterStatus s=rect(scene,(AsterRect){cx-9,cy-9,18,18},9,bg);
    if (s!=ASTER_OK) return s;
    if (tone==UI_TONE_SUCCESS) {
        AsterPathCommand cmds[]={
            {.op=ASTER_MOVE,.p={(float)(cx-4.0),(float)(cy+0.2)}},
            {.op=ASTER_LINE,.p={(float)(cx-1.2),(float)(cy+3.0)}},
            {.op=ASTER_LINE,.p={(float)(cx+4.2),(float)(cy-2.8)}},
        };
        return stroke_cmds(scene,cmds,3,1.7f,fg);
    }
    if (tone==UI_TONE_INFO) {
        s=rect(scene,(AsterRect){cx-1.1,cy-4.6,2.2,2.2},1.1f,fg);
        if (s==ASTER_OK) s=rect(scene,(AsterRect){cx-1.0,cy-1.2,2.0,5.8},1.f,fg);
        return s;
    }
    if (tone==UI_TONE_WARNING) {
        s=rect(scene,(AsterRect){cx-1.0,cy-4.8,2.0,5.8},1.f,fg);
        if (s==ASTER_OK) s=rect(scene,(AsterRect){cx-1.1,cy+2.4,2.2,2.2},1.1f,fg);
        return s;
    }
    AsterPathCommand cmds[]={
        {.op=ASTER_MOVE,.p={(float)(cx-3.2),(float)(cy-3.2)}},{.op=ASTER_LINE,.p={(float)(cx+3.2),(float)(cy+3.2)}},
        {.op=ASTER_MOVE,.p={(float)(cx+3.2),(float)(cy-3.2)}},{.op=ASTER_LINE,.p={(float)(cx-3.2),(float)(cy+3.2)}},
    };
    return stroke_cmds(scene,cmds,4,1.7f,fg);
}
static AsterStatus draw_color_plane_and_hue(AsterView *v,const AsterUiTheme *t,DomWidget *w,UiGeometry g)
{
    AsterGraphics *scene=v->ui->scene;
    AsterStatus s=ASTER_OK;
    if (g.color_plane.width>2 && g.color_plane.height>2) {
        enum { PW=64, PH=32 };
        uint32_t pixels[PW*PH];
        for (unsigned py=0;py<PH;++py) {
            float vv=1.f-(float)py/(float)(PH-1);
            for (unsigned px=0;px<PW;++px) {
                float ss=(float)px/(float)(PW-1);
                pixels[py*PW+px]=0xff000000u|view_ui_hsv_to_rgb(w->color_h,ss,vv);
            }
        }
        AsterImage *img=NULL;AsterDrawNode *grp=NULL,*img_node=NULL;AsterPath *clip=NULL;
        s=aster_draw_group(scene,&grp);
        if (s==ASTER_OK) s=aster_draw_append(aster_graphics_root(scene),grp);
        if (s==ASTER_OK) s=aster_path_create(scene,&clip);
        if (s==ASTER_OK) s=aster_path_round_rect(clip,(float)g.color_plane.x,(float)g.color_plane.y,(float)g.color_plane.width,(float)g.color_plane.height,6.f);
        if (s==ASTER_OK) s=aster_draw_clip(grp,clip,ASTER_FILL_NONZERO);
        if (s==ASTER_OK) s=aster_image_create(scene,PW,PH,&img);
        if (s==ASTER_OK) s=aster_image_update(img,pixels,PW);
        if (s==ASTER_OK) s=aster_draw_image(scene,img,&img_node);
        if (s==ASTER_OK) s=aster_draw_transform(img_node,(AsterTransform){
            (float)(g.color_plane.width/PW),0,0,(float)(g.color_plane.height/PH),
            (float)g.color_plane.x,(float)g.color_plane.y});
        if (s==ASTER_OK) s=aster_draw_append(grp,img_node);
        if (s==ASTER_OK) s=stroke_box(scene,(AsterRect){g.color_plane.x+.5,g.color_plane.y+.5,g.color_plane.width-1,g.color_plane.height-1},6.f,1.f,t->outline);
        /* Reticle */
        double rx=g.color_plane.x+w->color_s*g.color_plane.width;
        double ry=g.color_plane.y+(1.0-w->color_v)*g.color_plane.height;
        uint32_t cur=view_ui_hsv_to_rgb(w->color_h,w->color_s,w->color_v);
        if (s==ASTER_OK) s=rect(scene,(AsterRect){rx-8,ry-7,16,16},8,(AsterColor){30,35,33,70});
        if (s==ASTER_OK) s=rect(scene,(AsterRect){rx-7,ry-7,14,14},7,t->surface);
        if (s==ASTER_OK) s=rect(scene,(AsterRect){rx-5,ry-5,10,10},5,rgb(cur));
    }
    if (s==ASTER_OK && g.hue_bar.width>2 && g.hue_bar.height>2) {
        enum { HW=120 };
        uint32_t strip[HW];
        for (unsigned hx=0;hx<HW;++hx)
            strip[hx]=0xff000000u|view_ui_hsv_to_rgb((float)hx*360.f/(float)(HW-1),1.f,1.f);
        AsterImage *img=NULL;AsterDrawNode *grp=NULL,*img_node=NULL;AsterPath *clip=NULL;
        float hr=(float)(g.hue_bar.height*.5);
        s=aster_draw_group(scene,&grp);
        if (s==ASTER_OK) s=aster_draw_append(aster_graphics_root(scene),grp);
        if (s==ASTER_OK) s=aster_path_create(scene,&clip);
        if (s==ASTER_OK) s=aster_path_round_rect(clip,(float)g.hue_bar.x,(float)g.hue_bar.y,(float)g.hue_bar.width,(float)g.hue_bar.height,hr);
        if (s==ASTER_OK) s=aster_draw_clip(grp,clip,ASTER_FILL_NONZERO);
        if (s==ASTER_OK) s=aster_image_create(scene,HW,1,&img);
        if (s==ASTER_OK) s=aster_image_update(img,strip,HW);
        if (s==ASTER_OK) s=aster_draw_image(scene,img,&img_node);
        if (s==ASTER_OK) s=aster_draw_transform(img_node,(AsterTransform){
            (float)(g.hue_bar.width/HW),0,0,(float)g.hue_bar.height,
            (float)g.hue_bar.x,(float)g.hue_bar.y});
        if (s==ASTER_OK) s=aster_draw_append(grp,img_node);
        if (s==ASTER_OK) s=stroke_box(scene,(AsterRect){g.hue_bar.x+.5,g.hue_bar.y+.5,g.hue_bar.width-1,g.hue_bar.height-1},hr,1.f,t->outline);
        double tx=g.hue_bar.x+(w->color_h/360.0)*g.hue_bar.width;
        double ty=g.hue_bar.y+g.hue_bar.height*.5;
        if (s==ASTER_OK) s=rect(scene,(AsterRect){tx-8,ty-7,16,16},8,(AsterColor){30,35,33,44});
        if (s==ASTER_OK) s=rect(scene,(AsterRect){tx-8,ty-8,16,16},8,t->outline_strong);
        if (s==ASTER_OK) s=rect(scene,(AsterRect){tx-7,ty-7,14,14},7,t->surface);
    }
    /* Numeric R / G / B readout pills to the right of the HEX field */
    double rx0=g.field.x+g.field.width+8;
    double rw=g.panel.x+g.panel.width-(g.panel.width>360?20:16)-rx0;
    if (s==ASTER_OK && rw>=72) {
        uint32_t c=view_ui_hsv_to_rgb(w->color_h,w->color_s,w->color_v);
        unsigned vals[3]={(c>>16)&255,(c>>8)&255,c&255};
        static const char *const names[3]={"R","G","B"};
        double cell=(rw-8)/3.0;
        for (unsigned i=0;i<3 && s==ASTER_OK;++i) {
            AsterRect box={rx0+i*(cell+4),g.field.y,cell,g.field.height};
            s=rect(scene,box,6,t->outline);
            if (s==ASTER_OK) s=rect(scene,(AsterRect){box.x+1,box.y+1,box.width-2,box.height-2},5,t->surface_recessed);
            char num[8];int n=snprintf(num,sizeof(num),"%u",vals[i]);
            if (s==ASTER_OK) s=label_ex(v,(AsterRect){box.x,box.y+2,box.width,12},names[i],1,9.5f,t->on_surface_muted,ASTER_TEXT_CENTER,false);
            if (s==ASTER_OK && n>0) s=label_ex(v,(AsterRect){box.x,box.y+13,box.width,box.height-14},num,(size_t)n,12.f,t->on_surface,ASTER_TEXT_CENTER,true);
        }
    }
    return s;
}
static AsterStatus draw_calendar(AsterView *v,const AsterUiTheme *t,DomWidget *w,UiGeometry g)
{
    AsterGraphics *scene=v->ui->scene;
    static const char *const months[12]={"Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"};
    static const char *const dow[7]={"M","T","W","T","F","S","S"};
    AsterStatus s=ASTER_OK;
    /* Prev / Month-Year / Next header */
    for (int side=0;side<2 && s==ASTER_OK;++side) {
        AsterRect b=side?g.cal_next:g.cal_prev;
        s=rect(scene,b,6,t->outline);
        if (s==ASTER_OK) s=rect(scene,(AsterRect){b.x+1,b.y+1,b.width-2,b.height-2},5,t->surface);
        double cx=b.x+b.width*.5,cy=b.y+b.height*.5,d=side?2.2:-2.2;
        AsterPathCommand cmds[]={
            {.op=ASTER_MOVE,.p={(float)(cx-d),(float)(cy-3.8)}},
            {.op=ASTER_LINE,.p={(float)(cx+d),(float)cy}},
            {.op=ASTER_LINE,.p={(float)(cx-d),(float)(cy+3.8)}},
        };
        if (s==ASTER_OK) s=stroke_cmds(scene,cmds,3,1.5f,t->on_surface_muted);
    }
    char hdr[32];
    int m_idx=(w->cal_month>=1 && w->cal_month<=12)?w->cal_month-1:0;
    int hn=snprintf(hdr,sizeof(hdr),"%s %04d",months[m_idx],w->cal_year);
    if (s==ASTER_OK && hn>0) {
        AsterRect title_box={g.cal_prev.x+g.cal_prev.width+6,g.cal_prev.y,
            fmax(1,g.cal_next.x-(g.cal_prev.x+g.cal_prev.width)-12),g.cal_prev.height};
        s=label_ex(v,title_box,hdr,(size_t)hn,13.5f,t->on_surface,ASTER_TEXT_CENTER,true);
    }
    /* Hairline divider + M T W T F S S row */
    double cw=g.cal_grid.width/7.0,ch=g.cal_grid.height/6.0;
    if (s==ASTER_OK) s=rect(scene,(AsterRect){g.cal_grid.x,g.cal_grid.y-20,g.cal_grid.width,1},0,t->outline);
    for (int c=0;c<7 && s==ASTER_OK;++c)
        s=label_ex(v,(AsterRect){g.cal_grid.x+c*cw,g.cal_grid.y-18,cw,16},dow[c],1,11.f,t->on_surface_muted,ASTER_TEXT_CENTER,true);
    int first=view_ui_cal_first_weekday(w->cal_year,w->cal_month);
    int days=view_ui_cal_days(w->cal_year,w->cal_month);
    int py=w->cal_year,pm=w->cal_month-1;
    if (pm<1) {pm=12;--py;}
    int prev_days=view_ui_cal_days(py,pm);
    for (int cell=0;cell<42 && s==ASTER_OK;++cell) {
        int col=cell%7,row=cell/7;
        int d=cell-first+1;
        bool in_month=d>=1 && d<=days;
        int disp=d<1?(prev_days+d):(d>days?(d-days):d);
        bool sel=in_month && disp==w->cal_day;
        AsterRect box={g.cal_grid.x+col*cw+2,g.cal_grid.y+row*ch+1,fmax(1,cw-4),fmax(1,ch-2)};
        if (sel) s=rect(scene,box,6,t->primary);
        char num[8];int nn=snprintf(num,sizeof(num),"%d",disp);
        AsterColor ink=sel?t->on_primary:in_month?t->on_surface:t->on_surface_muted;
        if (s==ASTER_OK && nn>0) s=label_ex(v,box,num,(size_t)nn,12.5f,ink,ASTER_TEXT_CENTER,true);
    }
    return s;
}
static AsterColor blend_color(AsterColor a,AsterColor b,double t,uint8_t alpha)
{
    if (t<0) t=0;
    if (t>1) t=1;
    return (AsterColor){
        (uint8_t)lround(a.r+(b.r-a.r)*t),
        (uint8_t)lround(a.g+(b.g-a.g)*t),
        (uint8_t)lround(a.b+(b.b-a.b)*t),
        alpha,
    };
}
static AsterStatus rect_in(AsterGraphics *scene,AsterDrawNode *parent,AsterRect box,float radius,AsterColor color)
{
    if (box.width<=0 || box.height<=0 || !color.a) return ASTER_OK;
    AsterPath *p=NULL;AsterDrawNode *node=NULL;
    AsterStatus s=aster_path_create(scene,&p);
    if (s==ASTER_OK) s=aster_path_round_rect(p,(float)box.x,(float)box.y,(float)box.width,(float)box.height,radius);
    AsterPathStyle style={.fill={.kind=ASTER_BRUSH_SOLID,.color=color}};
    if (s==ASTER_OK) s=aster_draw_path(scene,p,&style,&node);
    if (s==ASTER_OK) s=aster_draw_append(parent,node);
    return s;
}
static AsterStatus draw_wheel_digit(AsterView *v,AsterDrawNode *parent,AsterRect col,double cy_row,
    const char *text,size_t len,float size,double sx,double sy,AsterColor color)
{
    AsterGraphics *scene=v->ui->scene;
    AsterTextLayout *layout=NULL;
    AsterTextStyle style={.size=size,.max_width=(float)col.width,.align=ASTER_TEXT_CENTER};
    AsterStatus s=aster_text_layout(v->text,text,len,&style,&layout);
    if (s==ASTER_OK) {
        AsterTextMetrics m=aster_text_metrics(layout);
        AsterImage *image=NULL;AsterDrawNode *node=NULL;float ix=0,iy=0;
        scene->text_raster_scale=v->pixel_ratio;
        s=aster_text_image_clipped(layout,scene,color,(AsterRect){0,0,col.width,fmax(1,m.height+4)},&image,&ix,&iy);
        if (s==ASTER_OK) s=aster_draw_image(scene,image,&node);
        if (s==ASTER_OK) {
            double pr=v->pixel_ratio;
            double lx=ix/pr,ly=iy/pr;
            double tx=col.x+col.width*.5+(lx-col.width*.5)*sx;
            double ty=cy_row+(ly-m.height*.5)*sy;
            s=aster_draw_transform(node,(AsterTransform){(float)(sx/pr),0,0,(float)(sy/pr),(float)tx,(float)ty});
        }
        if (s==ASTER_OK) s=aster_draw_append(parent,node);
    }
    aster_text_layout_destroy(layout);
    return s;
}
static AsterStatus draw_time_wheel_col(AsterView *v,AsterDrawNode *stage_grp,const AsterUiTheme *t,
    AsterRect col,int value,int mod,double offset,float base_sz)
{
    double cy=col.y+col.height*.5;
    double radius=col.height*0.49;
    AsterStatus s=ASTER_OK;
    int dmin=fabs(offset)<0.08?-2:-3;
    int dmax=fabs(offset)<0.08?2:3;
    for (int d=dmin;d<=dmax && s==ASTER_OK;++d) {
        double u=(double)d-offset;
        double theta=(u/2.78)*1.5707963267948966;
        if (fabs(theta)>=1.44) continue;
        double cos_t=cos(theta);
        double cy_row=cy+radius*sin(theta);
        double sy=fmax(0.42,pow(cos_t,1.15));
        double sx=0.88+0.12*cos_t;
        double focus=fmax(0.0,1.0-fabs(u)*1.45);
        double alpha_f=0.14+0.86*pow(cos_t,1.15);
        uint8_t a=(uint8_t)lround(fmin(255.0,fmax(0.0,alpha_f*255.0)));
        AsterColor ink=blend_color(t->on_surface,t->primary,focus,a);
        int num=((value+d)%mod+mod)%mod;
        char txt[8];int n=snprintf(txt,sizeof(txt),"%02d",num);
        if (n>0) s=draw_wheel_digit(v,stage_grp,col,cy_row,txt,(size_t)n,base_sz,sx,sy,ink);
    }
    return s;
}
static AsterStatus draw_time_picker(AsterView *v,const AsterUiTheme *t,DomWidget *w,UiGeometry g)
{
    AsterGraphics *scene=v->ui->scene;
    AsterStatus s=label_ex(v,(AsterRect){g.time_hour_col.x,g.time_hour_col.y-16,g.time_hour_col.width,14},
        "HOUR",4,10.5f,t->on_surface_muted,ASTER_TEXT_CENTER,true);
    if (s==ASTER_OK) s=label_ex(v,(AsterRect){g.time_min_col.x,g.time_min_col.y-16,g.time_min_col.width,14},
        "MINUTE",6,10.5f,t->on_surface_muted,ASTER_TEXT_CENTER,true);
    AsterRect stage={
        g.time_hour_col.x,
        g.time_hour_col.y,
        (g.time_min_col.x+g.time_min_col.width)-g.time_hour_col.x,
        g.time_hour_col.height
    };
    double cy=stage.y+stage.height*.5;
    double band_h=fmin(44.0,fmax(34.0,stage.height*0.235));
    AsterRect band={stage.x,cy-band_h*.5,stage.width,band_h};
    /* Unified iOS-style celadon reading lens spanning both wheels and colon */
    if (s==ASTER_OK) s=rect(scene,band,10,t->primary_tint);
    AsterColor lens_edge={t->primary.r,t->primary.g,t->primary.b,46};
    if (s==ASTER_OK) s=stroke_box(scene,(AsterRect){band.x+.5,band.y+.5,band.width-1,band.height-1},10,1.f,lens_edge);
    /* Clipped cylindrical stage group */
    AsterDrawNode *grp=NULL;AsterPath *clip=NULL;
    if (s==ASTER_OK) s=aster_draw_group(scene,&grp);
    if (s==ASTER_OK) s=aster_draw_append(aster_graphics_root(scene),grp);
    if (s==ASTER_OK) s=aster_path_create(scene,&clip);
    if (s==ASTER_OK) s=aster_path_round_rect(clip,(float)stage.x,(float)stage.y,(float)stage.width,(float)stage.height,10.f);
    if (s==ASTER_OK) s=aster_draw_clip(grp,clip,ASTER_FILL_NONZERO);
    float base_sz=(g.dock!=UI_DOCK_CENTER)?24.f:(stage.height>=150?22.f:19.f);
    if (s==ASTER_OK) s=draw_time_wheel_col(v,grp,t,g.time_hour_col,w->time_hour,24,v->ui->wheel_off[0],base_sz);
    if (s==ASTER_OK) s=draw_time_wheel_col(v,grp,t,g.time_min_col,w->time_min,60,v->ui->wheel_off[1],base_sz);
    if (s==ASTER_OK) {
        double cx=g.time_hour_col.x+g.time_hour_col.width+(g.time_min_col.x-(g.time_hour_col.x+g.time_hour_col.width))*.5;
        s=rect_in(scene,grp,(AsterRect){cx-1.9,cy-6.8,3.8,3.8},1.9f,t->primary);
        if (s==ASTER_OK) s=rect_in(scene,grp,(AsterRect){cx-1.9,cy+3.0,3.8,3.8},1.9f,t->primary);
    }
    /* Smooth porcelain cylindrical edge-fade veils (zero blur, cairo & thorvg identical) */
    enum { VEIL_STEPS=4 };
    double veil_h=stage.height*0.16;
    double step_h=veil_h/VEIL_STEPS;
    for (int i=0;i<VEIL_STEPS && s==ASTER_OK;++i) {
        double frac=1.0-(double)i/(double)VEIL_STEPS;
        uint8_t va=(uint8_t)lround(155.0*frac*frac);
        AsterColor vc={t->surface.r,t->surface.g,t->surface.b,va};
        s=rect_in(scene,grp,(AsterRect){stage.x,stage.y+i*step_h,stage.width,step_h+0.8},0,vc);
        if (s==ASTER_OK)
            s=rect_in(scene,grp,(AsterRect){stage.x,stage.y+stage.height-(i+1)*step_h-0.8,stage.width,step_h+0.8},0,vc);
    }
    if (s==ASTER_OK && g.time_presets.width>0) {
        static const int mins[4]={0,15,30,45};
        static const char *const lbls[4]={":00",":15",":30",":45"};
        double pw=(g.time_presets.width-18)/4.0;
        for (int i=0;i<4 && s==ASTER_OK;++i) {
            AsterRect chip={g.time_presets.x+i*(pw+6),g.time_presets.y,pw,g.time_presets.height};
            bool active=w->time_min==mins[i];
            s=rect(scene,chip,6,active?t->primary:t->outline);
            if (s==ASTER_OK) s=rect(scene,(AsterRect){chip.x+1,chip.y+1,chip.width-2,chip.height-2},5,active?t->primary_tint:t->surface);
            if (s==ASTER_OK) s=label_ex(v,chip,lbls[i],3,12.f,active?t->primary:t->on_surface_muted,ASTER_TEXT_CENTER,true);
        }
    }
    return s;
}
static AsterStatus draw_month_picker(AsterView *v,const AsterUiTheme *t,DomWidget *w,UiGeometry g)
{
    AsterGraphics *scene=v->ui->scene;
    static const char *const months[12]={"Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"};
    AsterStatus s=ASTER_OK;
    for (int side=0;side<2 && s==ASTER_OK;++side) {
        AsterRect b=side?g.cal_next:g.cal_prev;
        s=rect(scene,b,6,t->outline);
        if (s==ASTER_OK) s=rect(scene,(AsterRect){b.x+1,b.y+1,b.width-2,b.height-2},5,t->surface);
        double cx=b.x+b.width*.5,cy=b.y+b.height*.5,d=side?2.2:-2.2;
        AsterPathCommand cmds[]={
            {.op=ASTER_MOVE,.p={(float)(cx-d),(float)(cy-3.8)}},
            {.op=ASTER_LINE,.p={(float)(cx+d),(float)cy}},
            {.op=ASTER_LINE,.p={(float)(cx-d),(float)(cy+3.8)}},
        };
        if (s==ASTER_OK) s=stroke_cmds(scene,cmds,3,1.5f,t->on_surface_muted);
    }
    char yr[16];int yn=snprintf(yr,sizeof(yr),"%04d",w->cal_year);
    if (s==ASTER_OK && yn>0) {
        AsterRect tb={g.cal_prev.x+g.cal_prev.width+6,g.cal_prev.y,
            fmax(1,g.cal_next.x-(g.cal_prev.x+g.cal_prev.width)-12),g.cal_prev.height};
        s=label_ex(v,tb,yr,(size_t)yn,14.f,t->on_surface,ASTER_TEXT_CENTER,true);
    }
    double cw=g.cal_grid.width/4.0,ch=g.cal_grid.height/3.0;
    for (int i=0;i<12 && s==ASTER_OK;++i) {
        int col=i%4,row=i/4;
        AsterRect box={g.cal_grid.x+col*cw+3,g.cal_grid.y+row*ch+3,fmax(1,cw-6),fmax(1,ch-6)};
        bool sel=(i+1)==w->cal_month;
        s=rect(scene,box,6,sel?t->primary:t->outline);
        if (s==ASTER_OK && !sel) s=rect(scene,(AsterRect){box.x+1,box.y+1,box.width-2,box.height-2},5,t->surface);
        if (s==ASTER_OK) s=label_ex(v,box,months[i],3,13.f,sel?t->on_primary:t->on_surface,ASTER_TEXT_CENTER,true);
    }
    return s;
}
static AsterStatus draw_datetime_timebar(AsterView *v,const AsterUiTheme *t,DomWidget *w,UiGeometry g)
{
    AsterGraphics *scene=v->ui->scene;
    AsterRect cols[2]={g.time_hour_col,g.time_min_col};
    int vals[2]={w->time_hour,w->time_min};
    AsterStatus s=ASTER_OK;
    for (int i=0;i<2 && s==ASTER_OK;++i) {
        AsterRect b=cols[i];
        s=rect(scene,b,6,t->outline);
        if (s==ASTER_OK) s=rect(scene,(AsterRect){b.x+1,b.y+1,b.width-2,b.height-2},5,t->background);
        /* Left - and Right + chevrons */
        for (int side=0;side<2 && s==ASTER_OK;++side) {
            double cx=side?(b.x+b.width-14):(b.x+14),cy=b.y+b.height*.5,d=side?2.0:-2.0;
            AsterPathCommand cmds[]={
                {.op=ASTER_MOVE,.p={(float)(cx-d),(float)(cy-3.5)}},
                {.op=ASTER_LINE,.p={(float)(cx+d),(float)cy}},
                {.op=ASTER_LINE,.p={(float)(cx-d),(float)(cy+3.5)}},
            };
            s=stroke_cmds(scene,cmds,3,1.4f,t->on_surface_muted);
        }
        char num[8];int nn=snprintf(num,sizeof(num),"%02d",vals[i]);
        if (s==ASTER_OK && nn>0)
            s=label_ex(v,(AsterRect){b.x+24,b.y,fmax(1,b.width-48),b.height},num,(size_t)nn,14.f,t->primary,ASTER_TEXT_CENTER,true);
    }
    if (s==ASTER_OK) {
        double cx=g.time_hour_col.x+g.time_hour_col.width+11;
        double cy=g.time_hour_col.y+g.time_hour_col.height*.5;
        s=rect(scene,(AsterRect){cx-1.5,cy-5,3,3},1.5f,t->on_surface_muted);
        if (s==ASTER_OK) s=rect(scene,(AsterRect){cx-1.5,cy+2,3,3},1.5f,t->on_surface_muted);
    }
    return s;
}
static AsterStatus prompt_value(AsterView *v,const AsterUiTheme *t,DomWidget *w,AsterRect field)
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
    AsterTextStyle style={.size=14,.single_line=true,.caret_mapping=true};
    AsterStatus s=aster_text_layout(v->text,html_string(value),value->length,&style,&ui->field_layout);
    AsterTextMetrics m=s==ASTER_OK?aster_text_metrics(ui->field_layout):(AsterTextMetrics){.height=18};
    double ty=field.y+fmax(0,(field.height-m.height)*.5);
    AsterRect text_box={field.x,ty,field.width,fmax(1,field.height-(ty-field.y))};
    AsterTextCaret caret={.height=(float)fmin(field.height,m.height>0?m.height:18)};
    if (s==ASTER_OK && value->length) s=aster_text_caret(ui->field_layout,(AsterTextPosition){at,ASTER_TEXT_DOWNSTREAM},&caret);
    double scroll=fmax(0,caret.x-field.width+2);
    ui->field_x=text_box.x-scroll;ui->field_y=text_box.y;
    ui->caret=(AsterRect){ui->field_x+caret.x,text_box.y,1,fmin(text_box.height,caret.height)};
    if (s==ASTER_OK && w->selected && !w->editing && value->length) {
        double sel_w=fmin(field.width,fmax(0,m.width-scroll)+4);
        if (sel_w>0) s=rect(ui->scene,(AsterRect){text_box.x-2,ty-1,sel_w,fmin(field.height,m.height+2)},3,t->primary_tint);
    }
    if (s==ASTER_OK && value->length) s=draw_layout(v,ui->field_layout,text_box,scroll,0,t->on_surface);
    if (s==ASTER_OK && !w->focus && (!w->selected || w->editing))
        s=rect(ui->scene,(AsterRect){ui->caret.x,ui->caret.y,1.5,ui->caret.height},0,t->primary);
    html_buffer_free(v->owner,&display);return s;
}
static AsterStatus compose(AsterView *v,DomWidget *w,bool partial,AsterRect partial_css)
{
    ViewUI *ui=v->ui;UiGeometry g=view_ui_geometry(v,w,ui->width,ui->height);
    const AsterUiTheme *t=aster_ui_theme_for_view(v);
    bool modal=w->kind<=UI_PROMPT;
    AsterStatus s=ASTER_OK;
    if (partial) {
        s=rect(ui->scene,partial_css,0,t->surface);
    } else {
        if (modal) s=rect(ui->scene,(AsterRect){0,0,ui->width,ui->height},0,t->backdrop);
        float cr=g.dock!=UI_DOCK_CENTER?14.f:10.f;
        AsterColor s1={t->shadow.r,t->shadow.g,t->shadow.b,(uint8_t)(t->shadow.a*6/10)};
        if (s==ASTER_OK) s=rect(ui->scene,(AsterRect){g.panel.x-2,g.panel.y+5,g.panel.width+4,g.panel.height+2},cr+2.f,s1);
        if (s==ASTER_OK) s=rect(ui->scene,(AsterRect){g.panel.x-1,g.panel.y+2,g.panel.width+2,g.panel.height+1},cr+1.f,t->shadow);
        AsterColor border=t->outline;
        if (w->kind==UI_TOAST && w->tone==UI_TONE_WARNING) border=t->warning;
        else if (w->kind==UI_TOAST && w->tone==UI_TONE_ERROR) border=t->danger;
        if (s==ASTER_OK) s=rect(ui->scene,g.panel,cr,border);
        AsterRect inner={g.panel.x+1,g.panel.y+1,g.panel.width-2,g.panel.height-2};
        if (s==ASTER_OK) s=rect(ui->scene,inner,cr-1.f,t->surface);
        if (s==ASTER_OK && g.dock==UI_DOCK_BOTTOM) {
            AsterRect pill={g.panel.x+(g.panel.width-36)*.5,g.panel.y+8,36,4};
            s=rect(ui->scene,pill,2,t->outline_strong);
        } else if (s==ASTER_OK && g.dock==UI_DOCK_RIGHT) {
            AsterRect pill={g.panel.x+8,g.panel.y+(g.panel.height-36)*.5,4,36};
            s=rect(ui->scene,pill,2,t->outline_strong);
        }
    }
    if (s==ASTER_OK && w->kind==UI_TOAST && w->tone!=UI_TONE_NONE)
        s=draw_toast_badge(v,t,w->tone,g.panel.x+24,g.panel.y+g.panel.height*.5);
    AsterRect msg_box=g.message;
    if (s==ASTER_OK && w->title.length && msg_box.height>=36) {
        s=label_ex(v,(AsterRect){msg_box.x,msg_box.y,msg_box.width,22},html_string(&w->title),w->title.length,15.f,t->on_surface,ASTER_TEXT_LEFT,false);
        msg_box.y+=24;
        msg_box.height=fmax(1,msg_box.height-24);
    }
    if (s==ASTER_OK && w->message.length && w->picker_mode==UI_PICKER_KEYPAD) {
        if (w->kind==UI_TOAST) {
            s=label_ex(v,msg_box,html_string(&w->message),w->message.length,13.5f,t->on_surface,ASTER_TEXT_LEFT,true);
        } else {
            AsterTextLayout *message=NULL;
            AsterColor ink=w->title.length?t->on_surface_muted:t->on_surface;
            AsterTextStyle style={.size=w->title.length?13.f:14.5f,.max_width=(float)msg_box.width};
            s=aster_text_layout(v->text,html_string(&w->message),w->message.length,&style,&message);
            if (s==ASTER_OK) {
                ui->message_limit=fmax(0,aster_text_metrics(message).height-msg_box.height);
                w->message_scroll=fmin(w->message_scroll,ui->message_limit);
                s=draw_layout(v,message,msg_box,0,w->message_scroll,ink);
            }
            aster_text_layout_destroy(message);
        }
    }
    if (s==ASTER_OK && w->picker_mode==UI_PICKER_COLOR_2D)
        s=draw_color_plane_and_hue(v,t,w,g);
    if (s==ASTER_OK && (w->picker_mode==UI_PICKER_CALENDAR || w->picker_mode==UI_PICKER_DATETIME))
        s=draw_calendar(v,t,w,g);
    if (s==ASTER_OK && w->picker_mode==UI_PICKER_DATETIME)
        s=draw_datetime_timebar(v,t,w,g);
    if (s==ASTER_OK && w->picker_mode==UI_PICKER_TIME)
        s=draw_time_picker(v,t,w,g);
    if (s==ASTER_OK && w->picker_mode==UI_PICKER_MONTH)
        s=draw_month_picker(v,t,w,g);
    if (s==ASTER_OK && g.field.width>0) {
        bool field_focused=!w->focus;
        if (field_focused) {
            AsterRect ring={g.field.x-2,g.field.y-2,g.field.width+4,g.field.height+4};
            s=rect(ui->scene,ring,8,t->focus_ring);
        }
        if (s==ASTER_OK) s=rect(ui->scene,g.field,6,field_focused?t->primary:t->outline);
        AsterRect field={g.field.x+1,g.field.y+1,g.field.width-2,g.field.height-2};
        if (s==ASTER_OK) s=rect(ui->scene,field,5,field_focused?t->surface:t->surface_recessed);
        if(w->palette && field.width>32){
            uint32_t value;
            AsterRect sample={field.x+field.width-24,field.y+5,18,fmax(0,field.height-10)};
            if(s==ASTER_OK && dom_simple_color((AsterStringView){html_string(&w->value),w->value.length},&value)) {
                s=rect(ui->scene,(AsterRect){sample.x-1,sample.y-1,sample.width+2,sample.height+2},4,t->outline_strong);
                if(s==ASTER_OK)s=rect(ui->scene,sample,3,rgb(value));
            }
            field.width-=28;
        }
        field.x+=11;field.y+=3;field.width-=22;field.height-=6;
        if (s==ASTER_OK && field.width>0 && field.height>0) s=prompt_value(v,t,w,field);
    }
    if(w->palette && g.palette.height>=4){
        uint32_t active_rgb=0;
        bool has_active=dom_simple_color((AsterStringView){html_string(&w->value),w->value.length},&active_rgb);
        for(size_t i=0;i<8 && s==ASTER_OK;++i){
            AsterRect box=view_ui_swatch_rect(g,i);
            bool active=has_active && active_rgb==w->palette[i];
            if(active)s=rect(ui->scene,(AsterRect){box.x-1.5,box.y-1.5,box.width+3,box.height+3},6,t->primary);
            if(s==ASTER_OK)s=rect(ui->scene,box,5,active?t->surface:t->outline);
            box.x++;box.y++;box.width-=2;box.height-=2;
            if(s==ASTER_OK)s=rect(ui->scene,box,4,rgb(w->palette[i]));
        }
    }
    if(w->keys && g.keypad.height>=12)
        for(size_t i=0;i<20 && s==ASTER_OK;++i)
            if(w->keys[i])s=key_tile(v,t,view_ui_key_rect(g,i),w->keys[i]);
    if (s==ASTER_OK && g.progress.width>0) {
        if (w->fraction>=0 && !w->cancellable) {
            char pct[16];
            int n=snprintf(pct,sizeof(pct),"%d%%",(int)lround(w->fraction*100));
            if (n>0) s=label_ex(v,(AsterRect){g.panel.x+g.panel.width-64,g.message.y,48,20},pct,(size_t)n,12.f,t->on_surface_muted,ASTER_TEXT_RIGHT,false);
        }
        float pr=(float)(g.progress.height*0.5);
        if (s==ASTER_OK) s=rect(ui->scene,g.progress,pr,t->surface_recessed);
        if (w->fraction<0) {ui->moving_range=g.progress.width*.7;g.progress.width*=.30;}
        else g.progress.width*=w->fraction;
        if (s==ASTER_OK) s=shape(ui->scene,g.progress,pr,t->primary,w->fraction<0?&ui->moving:NULL);
    }
    if (s==ASTER_OK) s=button(v,t,g.secondary,"Cancel",false,modal && w->focus==2);
    if (s==ASTER_OK) {
        if (w->kind==UI_TOAST) {
            if (w->closable) s=draw_ghost_close(ui->scene,t,g.primary);
        } else {
            s=button(v,t,g.primary,"OK",modal,modal && w->focus==1);
        }
    }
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
bool view_ui_can_partial_paint(AsterView *v,AsterPixelRect *out_clip)
{
    ViewUI *ui=v?v->ui:NULL;
    if (!ui || !ui->presented || !ui->scene || ui->width!=v->width || ui->height!=v->height) return false;
    DomWidget *w=view_ui_modal(ui);
    if (!w || w->kind!=ui->presented_kind || w->picker_mode!=ui->presented_mode) return false;
    UiGeometry g=view_ui_geometry(v,w,ui->width,ui->height);
    if (fabs(g.panel.x-ui->presented_panel.x)>0.5 || fabs(g.panel.y-ui->presented_panel.y)>0.5 ||
        fabs(g.panel.width-ui->presented_panel.width)>0.5 || fabs(g.panel.height-ui->presented_panel.height)>0.5)
        return false;
    /* Keep clip strictly inside the opaque card interior (clear of <=14px rounded corners and grab-bar). */
    double left_in=(g.dock==UI_DOCK_RIGHT)?14.0:6.0;
    double top_in=(g.dock==UI_DOCK_BOTTOM)?14.0:6.0;
    double x0=ceil((g.panel.x+left_in)*v->pixel_ratio);
    double y0=ceil((g.panel.y+top_in)*v->pixel_ratio);
    double x1=floor((g.panel.x+g.panel.width-6.0)*v->pixel_ratio);
    double y1=floor((g.panel.y+g.panel.height-6.0)*v->pixel_ratio);
    if (x0<0) x0=0;
    if (y0<0) y0=0;
    if (x1>(double)v->pixel_width) x1=(double)v->pixel_width;
    if (y1>(double)v->pixel_height) y1=(double)v->pixel_height;
    if (x1<=x0+4 || y1<=y0+4) return false;
    if (out_clip) *out_clip=(AsterPixelRect){(uint32_t)x0,(uint32_t)y0,(uint32_t)(x1-x0),(uint32_t)(y1-y0)};
    return true;
}
AsterStatus view_ui_paint_partial(AsterView *v,AsterDrawTarget target,AsterPixelRect clip_px)
{
    ViewUI *ui=v->ui;if (!ui) return ASTER_OK;
    DomWidget *w=view_ui_modal(ui);
    if (!w) return view_ui_paint(v,target);
    AsterStatus s=ASTER_OK;
    if (!ui->scene) s=aster_graphics_create_offscreen(v->graphics,&ui->scene);
    if (s==ASTER_OK && (ui->dirty || !ui->scene_partial)) {
        ui->moving=NULL;ui->message_limit=0;aster_graphics_reset(ui->scene);
        aster_text_layout_destroy(ui->field_layout);ui->field_layout=NULL;ui->caret=(AsterRect){0};
        AsterRect partial_css={
            clip_px.x/v->pixel_ratio,clip_px.y/v->pixel_ratio,
            clip_px.width/v->pixel_ratio,clip_px.height/v->pixel_ratio
        };
        AsterDrawNode *root=aster_graphics_root(ui->scene);
        s=aster_draw_transform(root,(AsterTransform){v->pixel_ratio,0,0,v->pixel_ratio,0,0});
        AsterPath *cpath=NULL;
        if (s==ASTER_OK) s=aster_path_create(ui->scene,&cpath);
        if (s==ASTER_OK) s=aster_path_round_rect(cpath,(float)partial_css.x,(float)partial_css.y,(float)partial_css.width,(float)partial_css.height,0.f);
        if (s==ASTER_OK) s=aster_draw_clip(root,cpath,ASTER_FILL_NONZERO);
        if (s==ASTER_OK) s=compose(v,w,true,partial_css);
        if (s==ASTER_OK) ui->scene_partial=true;
    }
    if (s==ASTER_OK) s=aster_graphics_target(ui->scene,target);
    if (s==ASTER_OK) s=aster_graphics_render_over(ui->scene);
    ui->dirty=s!=ASTER_OK;
    return s;
}
AsterStatus view_ui_paint(AsterView *v,AsterDrawTarget target)
{
    view_ui_tick(v);ViewUI *ui=v->ui;if (!ui) return ASTER_OK;
    view_ui_size(v,target);
    AsterStatus s=ASTER_OK;
    if (!ui->scene) s=aster_graphics_create_offscreen(v->graphics,&ui->scene);
    DomWidget *w=view_ui_modal(ui);
    if (!w) { w=ui->first;while (w->next) w=w->next; }
    if (s==ASTER_OK && (ui->dirty || ui->scene_partial)) {
        ui->moving=NULL;ui->message_limit=0;aster_graphics_reset(ui->scene);aster_text_layout_destroy(ui->field_layout);ui->field_layout=NULL;ui->caret=(AsterRect){0};
        s=aster_draw_transform(aster_graphics_root(ui->scene),(AsterTransform){v->pixel_ratio,0,0,v->pixel_ratio,0,0});
        if(s==ASTER_OK)s=compose(v,w,false,(AsterRect){0});
        if(s==ASTER_OK)ui->scene_partial=false;
    }
    if (s==ASTER_OK && ui->moving) {
        double phase=(aster_now_ns(v->owner)%UINT64_C(1600000000))/800000000.;
        double x=ui->moving_range*(1-fabs(1-phase));
        s=aster_draw_transform(ui->moving,(AsterTransform){1,0,0,1,x,0});
    }
    if (s==ASTER_OK) s=aster_graphics_target(ui->scene,target);
    if (s==ASTER_OK) s=aster_graphics_render_over(ui->scene);
    ui->dirty=s!=ASTER_OK;
    if (s==ASTER_OK) {
        UiGeometry g=view_ui_geometry(v,w,ui->width,ui->height);
        ui->presented=true;ui->presented_panel=g.panel;ui->presented_kind=w->kind;ui->presented_mode=w->picker_mode;
    } else {
        ui->presented=false;
    }
    return s;
}
