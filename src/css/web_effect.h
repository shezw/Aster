/* Aster | Script-created keyframe effects on the native document timeline | 2026-11-27
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_WEB_EFFECT_H
#define ASTER_WEB_EFFECT_H
#include "document_style.h"
typedef enum {
    CSS_WEB_REPLACE_ACTIVE = 0,
    CSS_WEB_REPLACE_REMOVED = 1,
    CSS_WEB_REPLACE_PERSISTED = 2
} CssWebReplaceState;
typedef struct CssWebEffect {
    struct CssWebEffect *next;
    CssDocumentStyle *style;
    Aster *owner;
    AsterNode *target;
    CssSheet *sheet;
    CssAnimationClock clock;
    CssAnimationTiming timing;
    CssEasing easing;
    double rate, end_delay, iteration_start;
    uint64_t order;
    CssProperty *properties;
    size_t property_count;
    int pseudo;
    uint8_t replace_state;
    bool inactive_timeline, has_custom;
    size_t references;
    bool idle;
} CssWebEffect;
AsterStatus css_web_effect_new(AsterNode *, CssSheet *, const CssAnimationTiming *, CssEasing,
                               double end_delay, double iteration_start, CssWebEffect **);
AsterStatus css_web_effect_set_properties(CssWebEffect *, const CssProperty *, size_t, bool has_custom);
bool css_web_effect_has_property(const CssWebEffect *, CssProperty);
bool css_web_effect_covers(const CssDocumentStyle *, const AsterNode *, int pseudo, CssProperty, uint64_t now);
void css_web_effect_retain(CssWebEffect *);
void css_web_effect_release(CssWebEffect *);
double css_web_effect_end(const CssWebEffect *);
double css_web_effect_time(const CssWebEffect *, uint64_t now);
CssAnimationSample css_web_effect_sample(const CssWebEffect *, uint64_t now);
bool css_web_effect_finished(const CssWebEffect *, uint64_t now);
void css_web_effect_play(CssWebEffect *, uint64_t now);
void css_web_effect_pause(CssWebEffect *, uint64_t now);
void css_web_effect_seek(CssWebEffect *, uint64_t now, double ns);
void css_web_effect_set_start_time(CssWebEffect *, uint64_t now, double start_ns, bool clear);
void css_web_effect_rate(CssWebEffect *, uint64_t now, double rate);
void css_web_effect_cancel(CssWebEffect *);
void css_web_effect_remove(CssWebEffect *);
void css_web_effect_persist(CssWebEffect *);
void css_web_effect_unlink(CssWebEffect *);
#endif
