/* Aster | Private URL and URLSearchParams binding state | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_SCRIPT_URL_INTERNAL_H
#define ASTER_SCRIPT_URL_INTERNAL_H
#include "script_internal.h"
#include "../resource/web_url.h"
/* QuickJS keeps function-list entries until first access. Web IDL methods are enumerable. */
#define URL_METHOD(name,arity,fn) {name,JS_PROP_C_W_E,JS_DEF_CFUNC,0,.u.func={arity,JS_CFUNC_generic,{.generic=fn}}}
#define URL_OPERATION(name,arity,fn,op) {name,JS_PROP_C_W_E,JS_DEF_CFUNC,op,.u.func={arity,JS_CFUNC_generic_magic,{.generic_magic=fn}}}
#define URL_GETTER(name,fn) {name,JS_PROP_CONFIGURABLE|JS_PROP_ENUMERABLE,JS_DEF_CGETSET,0,.u.getset={.get.getter=fn}}
typedef struct {
    Aster *owner;
    WebUrl value;
    JSValue params;
    uint64_t query_version;
} UrlObject;
UrlObject *script_url_object(JSValueConst);
JSValue script_url_params_get(JSContext *,JSValueConst);
int script_url_params_init(AsterScript *);
#endif
