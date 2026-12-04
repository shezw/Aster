/* Aster | A S T E R | Shared native and script regexp execution hooks
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_REGEXP_ENV_H
#define ASTER_REGEXP_ENV_H
#include <stddef.h>

/* Passed only for the duration of compile or match. Bytecode owns no context. */
typedef struct {
    void *context;
    void *(*resize)(void *, void *, size_t);
    int (*stack_overflow)(void *, size_t);
    int (*timeout)(void *);
} AsterRegExpEnv;

static inline void *aster_regexp_resize(void *opaque, void *ptr, size_t size)
{
    AsterRegExpEnv *env = opaque;
    return env->resize(env->context, ptr, size);
}
static inline int aster_regexp_stack(void *opaque, size_t extra)
{
    AsterRegExpEnv *env = opaque;
    return env->stack_overflow(env->context, extra);
}
static inline int aster_regexp_timeout(void *opaque)
{
    AsterRegExpEnv *env = opaque;
    return env->timeout(env->context);
}
#endif
