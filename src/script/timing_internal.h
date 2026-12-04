/* Aster | Native performance timeline and observer delivery | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_SCRIPT_TIMING_INTERNAL_H
#define ASTER_SCRIPT_TIMING_INTERNAL_H
#include "script_internal.h"
typedef enum {MARK_ENTRY=1,MEASURE_ENTRY,RESOURCE_ENTRY,NAVIGATION_ENTRY} TimingType;
typedef struct ScriptTimingEntry {
    struct ScriptTimingEntry *previous,*next;
    JSAtom name;
    JSValue detail,buffered_object;
    double start,duration;
    TimingType type;
} TimingEntry;
JSValue script_timing_object(AsterScript *,TimingEntry *);
JSValue script_server_metrics(JSContext *,const char *fields,JSValueConst create);
bool script_timing_matches(const TimingEntry *,int,JSAtom,const char *,size_t);
int script_performance_observer_install(AsterScript *,JSValueConst);
void script_performance_observer_queue(AsterScript *,TimingEntry *);
void script_performance_observer_clear(AsterScript *);
#endif
