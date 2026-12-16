/* Aster | Native document editing commands | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_EDITOR_COMMANDS_H
#define ASTER_EDITOR_COMMANDS_H
#include "dom_internal.h"
typedef enum {
    DOM_COMMAND_UNKNOWN,
    DOM_COMMAND_COPY,
    DOM_COMMAND_CUT,
    DOM_COMMAND_SELECT_ALL,
    DOM_COMMAND_PASTE,
    DOM_COMMAND_INSERT_TEXT,
    DOM_COMMAND_DELETE,
    DOM_COMMAND_FORWARD_DELETE
} DomEditCommand;
typedef struct DomClipboardWrite { HtmlBuffer plain; bool supplied; bool read_only; } DomClipboardWrite;
DomEditCommand dom_edit_command_name(const char *,size_t);
bool dom_edit_command_supported(AsterDocument *,DomEditCommand);
bool dom_edit_command_enabled(AsterDocument *,DomEditCommand);
AsterStatus dom_edit_command_run(AsterDocument *,DomEditCommand,bool shortcut,bool *performed);
AsterStatus dom_edit_command_run_value(AsterDocument *,DomEditCommand,AsterStringView value,bool shortcut,bool *performed);
AsterNode *dom_contenteditable_host(const AsterNode *);
AsterStatus dom_contenteditable_replace(AsterDocument *,AsterNode *host,const char *text,size_t length,int deletion,bool insert_break,bool *changed);
AsterStatus dom_contenteditable_move_caret(AsterDocument *,AsterNode *host,int dir,bool extend);
#endif
