/* Aster | A S T E R | 2026-11-21
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_DOM_WIDGET_H
#define ASTER_DOM_WIDGET_H
#include "html_internal.h"
typedef enum { UI_ALERT,UI_CONFIRM,UI_PROMPT,UI_TOAST,UI_PROGRESS } UiKind;
typedef enum { UI_OPEN,UI_UPDATE,UI_REMOVE } UiAction;
/* Owned by the script binding until completion; the view borrows a record
 * while displayed. No JS or host calls occur when marking it finished. */
typedef struct DomWidget {
    struct DomWidget *next;
    void (*finished)(struct DomWidget *); /* Enqueue only; no author callbacks here. */
    HtmlBuffer message,value,preedit;
    const char *const *keys; /* Optional 4 × 5 touch keypad for native value editors. */
    const uint32_t *palette; /* Optional row of eight sRGB choices. */
    size_t caret; /* UTF-8 byte offset, aligned to a grapheme boundary. */
    uint64_t expires;
    double message_scroll;
    double fraction; /* Negative selects indeterminate progress. */
    UiKind kind;
    bool synchronous,done,accepted,cancellable,selected,editing;
    unsigned focus;
} DomWidget;
#endif
