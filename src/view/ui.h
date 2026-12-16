/* Aster | A S T E R | 2026-11-21
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_VIEW_UI_H
#define ASTER_VIEW_UI_H
#include "view_internal.h"
#include "../dom/widget.h"
AsterStatus view_validation_notice(void *,AsterNode *,bool *shown);
AsterNode *view_ui_validation_control(const AsterView *,const DomWidget *);
AsterStatus view_ui_request(void *,UiAction,DomWidget *);
void view_ui_clear(AsterView *);
AsterStatus view_ui_input(AsterView *,const AsterInput *,bool *used);
AsterStatus view_ui_paint(AsterView *,AsterDrawTarget);
bool view_ui_can_partial_paint(AsterView *,AsterPixelRect *out_clip);
AsterStatus view_ui_paint_partial(AsterView *,AsterDrawTarget,AsterPixelRect clip_px);
void view_ui_size(AsterView *,AsterDrawTarget);
void view_ui_tick(AsterView *);
bool view_ui_motion_active(const AsterView *);
uint64_t view_ui_delay(AsterView *);
typedef struct {
    AsterRect panel,message,field,primary,secondary,progress,keypad,palette;
    AsterRect color_plane,hue_bar,cal_prev,cal_next,cal_grid;
    AsterRect time_hour_col,time_min_col,time_presets;
    UiDockMode dock;
} UiGeometry;
typedef struct ViewUI {
    DomWidget *first,*captured;
    struct ValidationNotice *validation;
    DomWidget *field_picker;
    uint64_t pointer;
    unsigned button;
    uint32_t width,height;
    AsterRect caret,presented_panel;
    UiKind presented_kind;
    UiPickerMode presented_mode;
    AsterTextLayout *field_layout;
    double field_x,field_y,message_limit,moving_range;
    float touch_y;
    double wheel_off[2],wheel_vel[2],drag_start_y;
    uint64_t wheel_last_ns,drag_last_ns;
    AsterDrawNode *moving;
    bool dirty,drum_dragged,presented,scene_partial;
    AsterGraphics *scene;
} ViewUI;
AsterStatus view_field_accept(AsterView *,DomWidget *);
void view_field_refresh(AsterView *);
void view_ui_color_sync_from_hex(DomWidget *);
uint32_t view_ui_hsv_to_rgb(float h,float s,float v);
void view_ui_cal_sync_from_text(DomWidget *);
void view_ui_time_sync_from_text(DomWidget *);
int view_ui_cal_days(int year,int month);
int view_ui_cal_first_weekday(int year,int month);
AsterRect view_ui_swatch_rect(UiGeometry,size_t);
AsterRect view_ui_key_rect(UiGeometry,size_t);
DomWidget *view_ui_modal(ViewUI *);
UiGeometry view_ui_geometry(const AsterView *,const DomWidget *,uint32_t,uint32_t);
#endif
