/* Aster | Private script completion inspection | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_SCRIPT_INSPECT_H
#define ASTER_SCRIPT_INSPECT_H
#include "aster/script.h"
#include "quickjs.h"

/* The callback borrows the result or thrown value inside the execution budget. */
typedef void (*ScriptInspect)(JSContext *, JSValueConst, bool, const AsterNode *,void *);
AsterStatus script_run_classic(AsterScript *,const char *,size_t,const char *,
                              AsterScriptBytecode,bool muted,uint32_t line,uint32_t column,ScriptInspect,void *);
#endif
