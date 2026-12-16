/* Aster | Script-controlled playback sampled by the CSS compositor | 2026-11-27
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "document_style_internal.h"
#include "style_reuse.h"
#include "web_effect.h"
#include <math.h>
static void invalidate(CssWebEffect *effect)
{
    CssDocumentStyle *style = effect->style;
    if (!style)
        return;
    style->animation_dirty = true;
    if (effect->has_custom)
        style->custom_animation_dirty = true;
    if (effect->target && effect->target->style_data)
        css_reuse_forget(style, effect->target->style_data);
    style->frame_valid = false;
    if (effect->owner->config.platform.wake)
        effect->owner->config.platform.wake(effect->owner->config.platform.context);
}
AsterStatus css_web_effect_new(AsterNode *node, CssSheet *sheet, const CssAnimationTiming *timing,
                               CssEasing easing, double end_delay, double iteration_start, CssWebEffect **out)
{
    CssDocumentStyle *style = NULL;
    AsterStatus status = css_document_style_acquire(node->document, &style);
    if (status != ASTER_OK)
        return status;
    CssWebEffect *effect = aster_allocate(style->owner, sizeof(*effect));
    if (!effect)
        return ASTER_NOMEM;
    status = aster_node_retain(node);
    if (status != ASTER_OK) {
        aster_free(style->owner, effect);
        return status;
    }
    *effect = (CssWebEffect){.owner = style->owner,
                             .target = node,
                             .sheet = sheet,
                             .timing = *timing,
                             .easing = easing,
                             .rate = 1,
                             .end_delay = end_delay,
                             .iteration_start = iteration_start,
                             .order = ++style->animation_serial,
                             .replace_state = CSS_WEB_REPLACE_ACTIVE,
                             .references = 1,
                             .idle = true};
    css_sheet_retain(sheet);
    *out = effect;
    return ASTER_OK;
}
AsterStatus css_web_effect_set_properties(CssWebEffect *effect, const CssProperty *props, size_t count,
                                          bool has_custom)
{
    effect->has_custom = has_custom;
    if (has_custom && effect->style)
        effect->style->custom_animation_dirty = true;
    if (!count)
        return ASTER_OK;
    CssProperty *copy = aster_allocate(effect->owner, count * sizeof(*copy));
    if (!copy)
        return ASTER_NOMEM;
    memcpy(copy, props, count * sizeof(*copy));
    aster_free(effect->owner, effect->properties);
    effect->properties = copy;
    effect->property_count = count;
    return ASTER_OK;
}
bool css_web_effect_has_property(const CssWebEffect *effect, CssProperty p)
{
    for (size_t i = 0; i < effect->property_count; ++i)
        if (effect->properties[i] == p)
            return true;
    return false;
}
bool css_web_effect_covers(const CssDocumentStyle *style, const AsterNode *target, int pseudo, CssProperty p,
                           uint64_t now)
{
    for (const CssWebEffect *e = style ? style->web_effects : NULL; e; e = e->next) {
        if (e->idle || e->replace_state == CSS_WEB_REPLACE_REMOVED || e->target != target || e->pseudo != pseudo)
            continue;
        if (css_web_effect_has_property(e, p) && css_web_effect_sample(e, now).in_effect)
            return true;
    }
    return false;
}
void css_web_effect_retain(CssWebEffect *effect) { ++effect->references; }
void css_web_effect_unlink(CssWebEffect *effect)
{
    if (!effect->style)
        return;
    CssWebEffect **slot = &effect->style->web_effects;
    while (*slot && *slot != effect)
        slot = &(*slot)->next;
    if (*slot)
        *slot = effect->next;
    invalidate(effect);
    effect->next = NULL;
    effect->style = NULL;
}
void css_web_effect_release(CssWebEffect *effect)
{
    if (!effect || --effect->references)
        return;
    css_web_effect_unlink(effect);
    aster_free(effect->owner, effect->properties);
    css_sheet_destroy(effect->sheet);
    aster_node_release(effect->target);
    aster_free(effect->owner, effect);
}
double css_web_effect_end(const CssWebEffect *effect)
{
    return fmax(0, effect->timing.delay + css_timing_active_duration(&effect->timing) + effect->end_delay);
}
double css_web_effect_time(const CssWebEffect *effect, uint64_t now)
{
    if (effect->idle || (effect->inactive_timeline && effect->clock.running))
        return NAN;
    double time = effect->clock.held_time;
    if (effect->clock.running) {
        double delta = now >= effect->clock.anchor_ns ? (double)(now - effect->clock.anchor_ns)
                                                      : -(double)(effect->clock.anchor_ns - now);
        time += delta * effect->rate;
        if (effect->rate > 0)
            time = fmin(time, fmax(effect->clock.held_time, css_web_effect_end(effect)));
        if (effect->rate < 0)
            time = fmax(time, fmin(effect->clock.held_time, 0));
    }
    return time;
}
bool css_web_effect_finished(const CssWebEffect *effect, uint64_t now)
{
    if (effect->idle || !effect->clock.running)
        return false;
    double time = css_web_effect_time(effect, now);
    return effect->rate > 0 ? time >= css_web_effect_end(effect) : effect->rate < 0 && time <= 0;
}
CssAnimationSample css_web_effect_sample(const CssWebEffect *effect, uint64_t now)
{
    CssAnimationSample sample =
        css_timing_effect_sample(&effect->timing, css_web_effect_time(effect, now), effect->end_delay,
                                 effect->iteration_start, effect->rate < 0);
    if (sample.in_effect)
        sample.progress = css_easing_sample(&effect->easing, sample.progress, sample.before);
    return sample;
}
static void link_effect(CssWebEffect *effect)
{
    if (effect->style)
        return;
    CssDocumentStyle *style = effect->target->document->style;
    if (!style)
        return;
    CssWebEffect **slot = &style->web_effects;
    while (*slot && (*slot)->order < effect->order)
        slot = &(*slot)->next;
    effect->next = *slot;
    *slot = effect;
    effect->style = style;
}
void css_web_effect_seek(CssWebEffect *effect, uint64_t now, double ns)
{
    effect->clock.anchor_ns = now;
    effect->clock.held_time = ns;
    effect->idle = false;
    if (effect->replace_state != CSS_WEB_REPLACE_REMOVED)
        link_effect(effect);
    invalidate(effect);
}
void css_web_effect_set_start_time(CssWebEffect *effect, uint64_t now, double start_ns, bool clear)
{
    if (clear) {
        if (!effect->idle) {
            double time = css_web_effect_time(effect, now);
            effect->clock.running = false;
            if (!isnan(time))
                css_web_effect_seek(effect, now, time);
        }
        return;
    }
    effect->clock.running = true;
    if (effect->rate != 0) {
        double current = ((double)now - start_ns) * effect->rate;
        css_web_effect_seek(effect, now, current);
    } else {
        effect->clock.anchor_ns = start_ns > 0 ? (uint64_t)start_ns : 0;
        effect->idle = false;
        if (effect->replace_state != CSS_WEB_REPLACE_REMOVED)
            link_effect(effect);
        invalidate(effect);
    }
}
void css_web_effect_play(CssWebEffect *effect, uint64_t now)
{
    double time = css_web_effect_time(effect, now), end = css_web_effect_end(effect);
    if (effect->idle || (effect->rate >= 0 && (time < 0 || time >= end)) ||
        (effect->rate < 0 && (time <= 0 || time > end)))
        time = effect->rate < 0 ? end : 0;
    effect->clock.running = true;
    css_web_effect_seek(effect, now, time);
}
void css_web_effect_pause(CssWebEffect *effect, uint64_t now)
{
    double time =
        effect->idle ? (effect->rate < 0 ? css_web_effect_end(effect) : 0) : css_web_effect_time(effect, now);
    effect->clock.running = false;
    css_web_effect_seek(effect, now, time);
}
void css_web_effect_rate(CssWebEffect *effect, uint64_t now, double rate)
{
    double time = css_web_effect_time(effect, now);
    effect->rate = rate;
    if (!effect->idle)
        css_web_effect_seek(effect, now, time);
}
void css_web_effect_cancel(CssWebEffect *effect)
{
    effect->idle = true;
    effect->clock.running = false;
    css_web_effect_unlink(effect);
}
void css_web_effect_remove(CssWebEffect *effect)
{
    effect->replace_state = CSS_WEB_REPLACE_REMOVED;
    css_web_effect_unlink(effect);
}
void css_web_effect_persist(CssWebEffect *effect)
{
    bool was_removed = effect->replace_state == CSS_WEB_REPLACE_REMOVED;
    effect->replace_state = CSS_WEB_REPLACE_PERSISTED;
    if (was_removed && !effect->idle) {
        link_effect(effect);
        invalidate(effect);
    }
}
