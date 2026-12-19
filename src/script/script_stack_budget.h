/* Private policy shared with the desktop stack budget test. */
#ifndef ASTER_SCRIPT_STACK_BUDGET_H
#define ASTER_SCRIPT_STACK_BUDGET_H
#include "aster/script.h"

enum {
    SCRIPT_DEFAULT_STACK_LIMIT = 256u * 1024u,
    SCRIPT_DESKTOP_STACK_TARGET = 8u * 1024u * 1024u,
    SCRIPT_STACK_HEADROOM_DESKTOP = 1024u * 1024u,
    SCRIPT_DEFAULT_GC_THRESHOLD_MIN = 128u * 1024u,
    SCRIPT_DEFAULT_GC_THRESHOLD_MAX = 2u * 1024u * 1024u,
    SCRIPT_DESKTOP_GC_THRESHOLD = 16u * 1024u * 1024u
};

static inline AsterScriptLimits script_stack_budget(bool desktop, size_t requested, size_t available)
{
    AsterScriptLimits result = {
        .stack_limit = requested ? requested : SCRIPT_DEFAULT_STACK_LIMIT,
        .native_stack_available = available
    };
    if (!desktop) return result;
    if (!available) {
        result.stack_clamped = !requested;
        return result;
    }
    if (!requested) result.stack_limit = SCRIPT_DESKTOP_STACK_TARGET;
    size_t reserve = available / 2u;
    if (reserve > SCRIPT_STACK_HEADROOM_DESKTOP) reserve = SCRIPT_STACK_HEADROOM_DESKTOP;
    if (result.stack_limit > available - reserve) {
        result.stack_limit = available - reserve;
        result.stack_clamped = true;
    }
    return result;
}
#endif
