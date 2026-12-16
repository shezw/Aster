/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_VIEW_CONTROL_H
#define ASTER_VIEW_CONTROL_H
#include "view_internal.h"
#include "edit.h"
AsterStatus view_fill_rectangle(AsterView *,AsterDrawNode *,double,double,double,double,AsterColor,uint32_t);
AsterColor view_accent_color(const ViewNode *,bool *bind_color);
struct ViewControl {
    AsterTextLayout *layout;
    uint32_t *mask_units;
    size_t mask_count,mask_capacity;
    double x,y,row_height;
    float spin_width;
    AsterTextLayout *placeholder;
};
AsterStatus view_control_display(Aster *,AsterStringView,bool,HtmlBuffer *);
bool view_value_field(const AsterNode *);
AsterStatus view_field_text(AsterNode *,AsterStringView,bool measure,HtmlBuffer *);
double view_field_end_width(const ViewNode *);
AsterStatus view_field_decoration(AsterView *,ViewNode *,AsterDrawNode *);
AsterStatus view_show_picker(void *,AsterNode *);
AsterStatus view_select_open(AsterView *,AsterNode *);
AsterNode *view_select_popup_target(const AsterView *);
AsterStatus view_field_open(AsterView *,AsterNode *,const AsterInput *);
AsterStatus view_control_arrow(AsterView *,AsterDrawNode *,const AsterRect *,int,AsterColor);
bool view_choice(const AsterNode *);
bool view_choice_native(const ViewNode *);
double view_choice_native_radius(const ViewNode *,double width,double height);
bool view_input_button(const AsterNode *);
bool view_select_list(const AsterNode *);
void view_select_hover(AsterView *,const AsterInput *);
void view_select_dismiss(AsterView *,AsterNode *except);
void view_select_detach(AsterView *,AsterNode *root);
AsterNode *view_select_hit(AsterView *,double,double);
AsterStatus view_select_intrinsics(AsterView *,ViewNode *);
AsterStatus view_select_layout(AsterView *,ViewNode *,double,const ViewOverride *);
AsterStatus view_select_paint(AsterView *,uint32_t,AsterDrawNode *);
AsterStatus view_select_overlay(AsterView *);
AsterStatus view_select_click(AsterView *,AsterNode *,const AsterInput *);
AsterStatus view_select_key(AsterView *,AsterNode *,const AsterInput *);
AsterStatus view_select_text(AsterView *,AsterNode *,const AsterInput *);
AsterStatus view_select_wheel(AsterView *,AsterNode *,const AsterInput *,bool *);

AsterStatus view_spin_width(AsterView *,ViewNode *,double *);
double view_spin_text_inset(const ViewNode *);
AsterStatus view_spin_paint(AsterView *,ViewNode *,AsterDrawNode *,double,double);
int view_spin_hover_part(const AsterView *,const AsterNode *);
int view_spin_hit(AsterView *,AsterNode *,double,double);
void view_spin_move(AsterView *,double,double);
void view_spin_stop(AsterView *);
AsterStatus view_spin_start(AsterView *,AsterNode *,int);
AsterStatus view_number_step(AsterView *,AsterNode *,int,bool);
enum { VIEW_RANGE_THUMB_SIZE = 16 };
#define VIEW_CARET_WIDTH 1.5
bool view_range(const AsterNode *);
bool view_range_usable(AsterView *,AsterNode *);
AsterRect view_range_bounds(const ViewNode *,AsterRect);
AsterStatus view_range_paint(AsterView *,ViewNode *,AsterDrawNode *);
AsterStatus view_range_point(AsterView *,AsterNode *,const AsterInput *,bool begin);
AsterStatus view_range_key(AsterView *,AsterNode *,const AsterInput *);
bool view_media_audio(const AsterNode *);
bool view_media_video_controls(const AsterNode *);
void view_media_detach(AsterView *,AsterNode *root);
AsterStatus view_media_audio_paint(AsterView *,ViewNode *,AsterDrawNode *);
AsterStatus view_media_video_controls_paint(AsterView *,ViewNode *,AsterDrawNode *,bool attached);
bool view_media_video_bar_only_rect(AsterView *,uint32_t index,AsterRect *out_rect);
AsterStatus view_media_control_click(AsterView *,AsterNode *,const AsterInput *);
bool        view_media_control_drag_start(AsterView *,AsterNode *,const AsterInput *);
AsterStatus view_media_control_drag_move(AsterView *,AsterNode *,const AsterInput *);
void        view_media_control_drag_end(AsterView *,AsterNode *);
bool view_control_supported(const AsterNode *);
AsterStringView view_control_attr(const AsterNode *,const char *,bool *);
AsterStatus view_control_intrinsics(AsterView *,ViewNode *);
AsterStatus view_control_layout(AsterView *,ViewNode *,double,const ViewOverride *);
void view_control_free(AsterView *,ViewNode *);
AsterStatus view_control_paint(AsterView *,uint32_t,AsterDrawNode *);
uint32_t view_control_byte(const ViewNode *,uint32_t units,bool after);
uint32_t view_control_units(const ViewNode *,uint32_t byte);
bool view_editor_usable(AsterView *,AsterNode *,bool edit);
bool view_contenteditable_usable(AsterView *,AsterNode *);
AsterStatus view_editor_reveal(AsterView *,AsterNode *);
AsterStatus view_editor_commit(AsterView *,AsterNode *);
AsterStatus view_composition_input(AsterView *,AsterNode *,const AsterInput *);
AsterStatus view_composition_finish(AsterView *);
void view_composition_forget(AsterView *);
bool view_composition_range(AsterView *,AsterNode *,uint32_t *,uint32_t *);
bool view_composition_active(AsterView *);
AsterStatus view_editor_text(AsterView *,AsterNode *,const AsterInput *);
AsterStatus view_editor_key(AsterView *,AsterNode *,const AsterInput *);
AsterStatus view_control_offset_at(AsterView *,uint32_t index,double x,double y,uint32_t *offset);
AsterStatus view_control_caret_geometry(AsterView *,uint32_t index,uint32_t offset,double width,AsterRect *);
AsterStatus view_editor_point(AsterView *,AsterNode *,const AsterInput *,bool extend,uint32_t *anchor);
#endif
