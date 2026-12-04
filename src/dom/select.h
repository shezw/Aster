/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_DOM_SELECT_H
#define ASTER_DOM_SELECT_H
#include "dom_internal.h"
AsterNode *dom_select_owner(const AsterNode *);
AsterNode *dom_select_next(AsterNode *,AsterNode *);
AsterNode *dom_select_item(AsterNode *,uint32_t);
uint32_t dom_select_count(AsterNode *);
uint32_t dom_select_size(const AsterNode *,bool display);
bool dom_select_multiple(const AsterNode *);
int32_t dom_select_index(AsterNode *);
void dom_select_index_set(AsterNode *,int32_t);
void dom_select_normalize(AsterNode *);
AsterNode *dom_select_external(AsterNode *);
void dom_select_inserted(AsterNode *);
void dom_select_attribute(AsterNode *,AsterNamespace,const char *,bool presence_changed);
void dom_option_selected(AsterNode *,bool,bool dirty);
/* 0: text, 1: value, 2: label IDL, 3: rendered label (empty falls back). */
AsterStatus dom_option_string(AsterNode *,unsigned,HtmlBuffer *);
AsterStatus dom_select_value_set(AsterNode *,const char *,size_t);
AsterStatus dom_select_length_set(AsterNode *,uint32_t);
AsterStatus dom_select_replace(AsterNode *,uint32_t,AsterNode *);
#endif
