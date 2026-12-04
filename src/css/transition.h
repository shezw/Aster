/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CSS_TRANSITION_H
#define ASTER_CSS_TRANSITION_H
#include "computed.h"
typedef struct CssTransition CssTransition;
typedef struct { double duration,delay;CssEasing easing;uint64_t generation; } CssTransitionParameters;
enum { CSS_TRANSITION_RUN=1,CSS_TRANSITION_START=2,CSS_TRANSITION_END=4,CSS_TRANSITION_CANCEL=8 };
typedef struct { unsigned kind;double elapsed;CssAnimationEventTime scheduled;uint64_t generation; } CssTransitionEvent;
typedef struct {
    unsigned events;double start_elapsed,end_elapsed,cancel_elapsed;
    size_t count;CssTransitionEvent ordered[6];
} CssTransitionChanges;
/* Last matching transition-property entry wins; lists repeat independently.
 * This reports matching parameters even when their combined duration is zero. */
bool css_transition_match(const CssComputed *,CssProperty,CssTransitionParameters *);
/* Sparse per-property state. NULL before means no before-change rendered style.
 * Supports opacity, 2D transform and computed legacy sRGB colors.
 * DOM event dispatch is performed by the document after style traversal.
 * before/after are borrowed, value output is owned. No JS callbacks here. */
AsterStatus css_transition_reconcile(Aster *,CssTransition **,CssProperty,
    const CssComputedValue *before,const CssComputedValue *after,const CssTransitionParameters *,
    uint64_t now,double width,double height,CssTransitionChanges *);
/* Mixed-unit size samples can allocate a retained length. Completion releases the running payload and
 * keeps only the endpoint record needed to suppress inherited retriggering.
 * Changes are returned, never dispatched during style traversal. */
AsterStatus css_transition_sample(CssTransition *,uint64_t now,CssComputedValue *value,CssTransitionChanges *);
void css_transition_underlying(CssTransition *,const CssComputedValue *);
void css_transition_base(const CssTransition *,CssComputedValue *);
bool css_transition_running(const CssTransition *);
void css_transition_commit_present(CssTransition *,uint64_t presented_ns);
struct CssPlaybackToken;
bool css_transition_playback(CssTransition *,struct CssPlaybackToken ***slot,uint64_t now,uint64_t *generation,double *current_ms,double *end_ms);
bool css_transition_stop(CssTransition *,uint64_t generation,uint64_t now,CssTransitionChanges *);
void css_transition_destroy(CssTransition *);
void css_transition_value_retain(CssComputedValue *);
void css_transition_value_release(CssComputedValue *);
#endif
