/* Aster | A S T E R | 2026-11-21
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_VIEW_UI_H
#define ASTER_VIEW_UI_H
#include "view_internal.h"
#include "../dom/widget.h"
AsterStatus view_validation_notice(void *,AsterNode *,bool *shown);
AsterStatus view_ui_request(void *,UiAction,DomWidget *);
void view_ui_clear(AsterView *);
AsterStatus view_ui_input(AsterView *,const AsterInput *,bool *used);
AsterStatus view_ui_paint(AsterView *,AsterDrawTarget);
void view_ui_size(AsterView *,AsterDrawTarget);
void view_ui_tick(AsterView *);
uint64_t view_ui_delay(AsterView *);
typedef struct {
    AsterRect panel,message,field,primary,secondary,progress,keypad,palette;
} UiGeometry;
typedef struct ViewUI {
    DomWidget *first,*captured;
    struct ValidationNotice *validation;
    DomWidget *field_picker;
    uint64_t pointer;
    unsigned button;
    uint32_t width,height;
    AsterRect caret;
    AsterTextLayout *field_layout;
    double field_x,field_y,message_limit,moving_range;
    float touch_y;
    AsterDrawNode *moving;
    bool dirty;
    AsterGraphics *scene;
} ViewUI;
AsterStatus view_field_accept(AsterView *,DomWidget *);
void view_field_refresh(AsterView *);
AsterRect view_ui_swatch_rect(UiGeometry,size_t);
AsterRect view_ui_key_rect(UiGeometry,size_t);
DomWidget *view_ui_modal(ViewUI *);
UiGeometry view_ui_geometry(const DomWidget *,uint32_t,uint32_t);
#endif
