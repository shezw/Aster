/* Aster | Native CSSOM stylesheet and rule bindings | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_SCRIPT_STYLESHEET_INTERNAL_H
#define ASTER_SCRIPT_STYLESHEET_INTERNAL_H
#include "script_internal.h"
#include "constructed.h"
typedef struct SheetRule SheetRule;
typedef struct {
    CssConstructed *sheet;
    SheetRule *held;
    uint32_t count,*top;
    JSValue state,self;
    bool locked,indexed;
} SheetBinding;
struct SheetRule {
    SheetRule *next;
    SheetBinding *sheet;
    JSValue parent,self,state;
    CssSheet *snapshot;
    uint32_t ordinal,index;
};
extern JSClassID script_sheet_class,script_rule_class;
enum { SHEET_NEW,SHEET_STATE,SHEET_DISABLED,SHEET_SET_DISABLED,SHEET_LENGTH,SHEET_ITEM,
       SHEET_REPLACE,SHEET_LOCK,SHEET_UNLOCK,SHEET_INSERT,SHEET_DELETE,SHEET_ADOPT,SHEET_TRUNCATE,
       RULE_PARENT,RULE_SELECTOR,RULE_SET_SELECTOR,RULE_TEXT,RULE_TYPE,SHEET_MEDIA,SHEET_SET_MEDIA,
       SHEET_VALIDATE_ADOPTION,SHEET_BRAND_DOC,SHEET_APPEND_MEDIUM,SHEET_DELETE_MEDIUM,
       SHEET_LIST_LENGTH,SHEET_LIST_ITEM,SHEET_FOR_STYLE,SHEET_FOR_LINK,SHEET_OWNER,SHEET_HREF,SHEET_TITLE,SHEET_CHECK_RULES,
       RULE_PARENT_RULE,RULE_CHILD_COUNT,RULE_CHILD_ITEM,RULE_INSERT,RULE_DELETE,RULE_LAYER_NAMES,
       RULE_KEYFRAME_APPEND,RULE_KEYFRAME_DELETE,RULE_KEYFRAME_FIND };
enum { STYLE_LENGTH,STYLE_ITEM,STYLE_VALUE,STYLE_PRIORITY,STYLE_TEXT,STYLE_SET,STYLE_REMOVE,STYLE_REPLACE };
JSValue script_rule_declaration(JSContext *,JSValueConst,int,JSValueConst *);
JSValue script_sheet_item(JSContext *,SheetBinding *,JSValueConst,uint32_t,JSValueConst);
JSValue script_rule_read(JSContext *,SheetRule *,int,int,JSValueConst *);
int script_sheet_index(JSContext *,const CssSheet *,uint32_t *count,uint32_t **top);
int script_sheet_commit(JSContext *,SheetBinding *,CssSheet *,int operation,uint32_t index);
JSValue script_sheet_edit(JSContext *,SheetBinding *,int op,uint32_t index,AsterStringView);
void script_rule_final(JSRuntime *,JSValue);
void script_rule_mark(JSRuntime *,JSValueConst,JS_MarkFunc *);
#endif
