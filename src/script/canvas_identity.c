/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "../canvas/paint.h"
typedef struct {AsterScript *script;JSValue styles;JSAtom keys[3];} CanvasIdentity;
static void reset(void *context)
{
    CanvasIdentity *b=context;
    /* Private, existing writable data properties: no getters/user code or new
     * property allocation. Release even when resize originates in native C. */
    for(unsigned i=0;i<3;++i)(void)JS_SetProperty(b->script->context,b->styles,b->keys[i],JS_NULL);
}
static void destroy(void *context)
{
    CanvasIdentity *b=context;
    for(unsigned i=0;i<3;++i)JS_FreeAtomRT(b->script->runtime,b->keys[i]);
    aster_free(b->script->owner,b);
}
JSValue script_canvas_identity(JSContext *ctx,AsterNode *n,JSValueConst styles)
{
    AsterScript *s=script_context(ctx);CanvasIdentity *b=aster_allocate(s->owner,sizeof(*b));if(!b)return JS_ThrowOutOfMemory(ctx);
    *b=(CanvasIdentity){.script=s,.styles=styles};const char *keys[]={"fill","stroke","saved"};
    for(unsigned i=0;i<3;++i){b->keys[i]=JS_NewAtom(ctx,keys[i]);if(!b->keys[i]){destroy(b);return JS_EXCEPTION;}}
    /* Borrowed from the context's private field, rooted through the Node's
     * already-installed cached context. No external JS root (cycles collect).
     * Node finalization detaches before releasing the node or its state; a
     * failed getContext installation never attaches an observer. */
    canvas_paint_observe(n->canvas,(CanvasStateObserver){b,reset,destroy});return JS_UNDEFINED;
}
