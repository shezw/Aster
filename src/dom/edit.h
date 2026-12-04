/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_DOM_EDIT_H
#define ASTER_DOM_EDIT_H
#include "dom_internal.h"
typedef enum {
    DOM_INPUT_TEXT,DOM_INPUT_SEARCH,DOM_INPUT_TEL,DOM_INPUT_URL,DOM_INPUT_PASSWORD,
    DOM_INPUT_EMAIL,DOM_INPUT_HIDDEN,DOM_INPUT_CHECKBOX,DOM_INPUT_RADIO,
    DOM_INPUT_SUBMIT,DOM_INPUT_IMAGE,DOM_INPUT_RESET,DOM_INPUT_BUTTON,DOM_INPUT_FILE,
    DOM_INPUT_NUMBER,DOM_INPUT_RANGE,DOM_INPUT_COLOR,DOM_INPUT_DATE,DOM_INPUT_MONTH,
    DOM_INPUT_WEEK,DOM_INPUT_TIME,DOM_INPUT_DATETIME,DOM_INPUT_TEXTAREA
} DomInputType;
/* DOM values are WTF-8; selection offsets are UTF-16 code units, not bytes.
 * Only controls whose state is needed allocate this record. */
struct DomEdit {
    HtmlBuffer value,before_user;
    /* Owned ASCII editing text only while a number differs from its DOM value.
     * In that state length is also the byte length of this buffer. */
    char *number_draft;
    uint64_t value_revision;
    uint32_t length,start,end;
    uint32_t image_position[2];
    unsigned direction; /* none / forward / backward */
    bool dirty,pending,user_pending;
};
DomInputType dom_input_type(const AsterNode *);
bool dom_has_placeholder(const AsterNode *);
AsterStatus dom_placeholder_shown(AsterNode *,bool *);
bool dom_simple_color(AsterStringView,uint32_t *rgb);
bool dom_number_input(const AsterNode *);
bool dom_file_input(const AsterNode *);
const char *dom_input_type_name(DomInputType);
bool dom_edit_selectable(const AsterNode *); /* HTML selectionStart / setSelectionRange */
bool dom_edit_text_field(const AsterNode *); /* Native text entry and caret */
/* Display width of the clock part (hh:mm, hh:mm:ss or hh:mm:ss.sss). */
AsterStatus dom_temporal_clock_width(AsterNode *,DomInputType,AsterStringView,size_t *);
AsterStatus dom_temporal_flags(AsterNode *,DomInputType,unsigned,unsigned *);
AsterStatus dom_temporal_sanitize(Aster *,DomInputType,const char *,size_t,HtmlBuffer *);
AsterStringView dom_edit_visible(const struct DomEdit *);
AsterStatus dom_edit_get(AsterNode *,AsterStringView *);
AsterStatus dom_edit_set(AsterNode *,const char *,size_t);
AsterStatus dom_edit_default(AsterNode *,HtmlBuffer *);
AsterStatus dom_edit_selection(AsterNode *,uint32_t,uint32_t,unsigned,bool *changed);
AsterStatus dom_edit_replace(AsterNode *,const char *,size_t,uint32_t,uint32_t,unsigned,bool *changed);
AsterStatus dom_edit_user_selection(AsterNode *,uint32_t,uint32_t,unsigned);
AsterStatus dom_edit_user_replace(AsterNode *,const char *,size_t,uint32_t,uint32_t,bool *value_changed);
AsterStatus dom_edit_user_set(AsterNode *,const char *,size_t,bool *value_changed);
AsterStatus dom_edit_slice(AsterNode *,uint32_t,uint32_t,HtmlBuffer *);
bool dom_edit_commit(AsterNode *);
AsterStatus dom_edit_attribute(AsterNode *,AsterNamespace,const char *,DomInputType previous);
void dom_edit_children(AsterNode *);
AsterStatus dom_edit_clone(AsterNode *,AsterNode *);
void dom_edit_free(AsterNode *);
AsterStatus dom_edit_reset(AsterNode *);
void dom_join_surrogates(HtmlBuffer *);
bool dom_string_slice(Aster *,HtmlBuffer *,const char *,size_t,uint32_t,uint32_t);
uint32_t dom_next_codepoint(const char *,size_t,size_t *offset);
uint32_t dom_string_units(const char *,size_t);
#endif
