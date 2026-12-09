/* Aster | A S T E R | 2026-11-21
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_DOM_WIDGET_H
#define ASTER_DOM_WIDGET_H
#include "html_internal.h"
typedef enum { UI_ALERT,UI_CONFIRM,UI_PROMPT,UI_TOAST,UI_PROGRESS } UiKind;
typedef enum { UI_OPEN,UI_UPDATE,UI_REMOVE } UiAction;
typedef enum { UI_TONE_NONE,UI_TONE_INFO,UI_TONE_SUCCESS,UI_TONE_WARNING,UI_TONE_ERROR } UiTone;
typedef enum { UI_PICKER_KEYPAD,UI_PICKER_COLOR_2D,UI_PICKER_CALENDAR,UI_PICKER_TIME,UI_PICKER_MONTH,UI_PICKER_DATETIME } UiPickerMode;
typedef enum { UI_DOCK_CENTER,UI_DOCK_BOTTOM,UI_DOCK_RIGHT } UiDockMode;
/* Owned by the script binding until completion; the view borrows a record
 * while displayed. No JS or host calls occur when marking it finished. */
typedef struct DomWidget {
    struct DomWidget *next;
    void (*finished)(struct DomWidget *); /* Enqueue only; no author callbacks here. */
    HtmlBuffer title,message,value,preedit;
    const char *const *keys; /* Optional 4 × 5 touch keypad for native value editors. */
    const uint32_t *palette; /* Optional row of eight sRGB choices. */
    size_t caret; /* UTF-8 byte offset, aligned to a grapheme boundary. */
    uint64_t expires;
    double message_scroll;
    double fraction; /* Negative selects indeterminate progress. */
    UiKind kind;
    UiTone tone;
    UiPickerMode picker_mode;
    bool synchronous,done,accepted,cancellable,closable,selected,editing,opened_by_touch;
    unsigned focus;
    float color_h,color_s,color_v;
    int cal_year,cal_month,cal_day,time_hour,time_min;
} DomWidget;
#endif
