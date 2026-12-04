/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CSS_TIMING_H
#define ASTER_CSS_TIMING_H
#include <stdbool.h>
#include <stdint.h>
typedef enum { CSS_DIRECTION_NORMAL,CSS_DIRECTION_REVERSE,CSS_DIRECTION_ALTERNATE,CSS_DIRECTION_ALTERNATE_REVERSE } CssPlaybackDirection;
typedef enum { CSS_FILL_NONE=0,CSS_FILL_FORWARDS=1,CSS_FILL_BACKWARDS=2,CSS_FILL_BOTH=3 } CssFillMode;
typedef enum { CSS_PHASE_IDLE,CSS_PHASE_BEFORE,CSS_PHASE_ACTIVE,CSS_PHASE_AFTER } CssAnimationPhase;
typedef struct {
    double duration,delay,iterations; /* Nanoseconds; iterations may be +infinity. */
    CssPlaybackDirection direction;
    CssFillMode fill;
} CssAnimationTiming;
typedef struct {
    double active_time,iteration,progress;
    CssAnimationPhase phase;
    bool in_effect,reverse,before;
} CssAnimationSample;
/* CSS timing: positive playback rate, iterationStart/endDelay zero. Direction
 * reverses an iteration, not the clock. NAN local time represents unresolved.
 * Progress is directed but not eased: CSS keyframe easing applies per segment.
 * Invalid timing produces an idle sample. No clock calls or allocations. */
CssAnimationSample css_timing_sample(const CssAnimationTiming *,double local_time);
CssAnimationSample css_timing_effect_sample(const CssAnimationTiming *,double local_time,double end_delay,double iteration_start,bool backwards);
double css_timing_active_duration(const CssAnimationTiming *);
/* Instance time remains uint64 nanoseconds until subtraction, so a long host
 * uptime does not erode small elapsed intervals. held_time/return values are
 * nanoseconds. Pausing owns no timer/task. */
typedef struct { uint64_t anchor_ns;double held_time;bool running; } CssAnimationClock;
double css_animation_clock_time(const CssAnimationClock *,uint64_t now_ns);
/* Event sorting retains an integer anchor, so long host uptime does not erase
 * short differences. NAN offset denotes an unresolved scheduled time. */
typedef struct { uint64_t anchor;double offset; } CssAnimationEventTime;
CssAnimationEventTime css_animation_clock_event(const CssAnimationClock *,double local_time);
int css_animation_event_time_compare(CssAnimationEventTime,CssAnimationEventTime);
void css_animation_clock_running(CssAnimationClock *,uint64_t now_ns,bool running);
#endif
