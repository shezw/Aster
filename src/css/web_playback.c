/* Aster | Query the document's existing style timeline | 2026-11-27
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "document_style_internal.h"
#include <math.h>

static NodeStyle *style_for(AsterNode *node, CssPseudo pseudo)
{
    NodeStyle *style = node->style_data;
    if (style && pseudo != CSS_PSEUDO_NONE) {
        style = style->pseudos;
        while (style && style->pseudo != pseudo)
            style = style->pseudo_next;
    }
    return style;
}

static bool transition_row(NodeStyle *style, unsigned slot, uint64_t now, CssPlaybackView *row)
{
    row->key = (CssPlaybackKey){
        .target = style->node, .pseudo = style->pseudo, .property = css_motion_property(slot)};
    if (!css_transition_playback(style->motion->values[slot], &row->token_slot, now, &row->key.generation,
                                 &row->current_ms, &row->end_ms))
        return false;
    const char *name = css_property_name(row->key.property);
    row->name = (AsterStringView){name, strlen(name)};
    row->relevant = true;
    return true;
}

static bool precedes(const CssPlaybackView *a, const CssPlaybackView *b)
{
    if (a->key.generation != b->key.generation)
        return a->key.generation < b->key.generation;
    return strcmp(a->name.data, b->name.data) < 0;
}

static AsterStatus transitions(NodeStyle *style, uint64_t now, CssPlaybackVisit visit, void *context)
{
    CssPlaybackView rows[CSS_MOTION_VALUE_COUNT];
    size_t count = 0;
    for (unsigned i = 0; i < CSS_MOTION_VALUE_COUNT; ++i) {
        CssPlaybackView row = {0};
        if (!transition_row(style, i, now, &row))
            continue;
        size_t j = count++;
        while (j && precedes(&row, &rows[j - 1])) {
            rows[j] = rows[j - 1];
            --j;
        }
        rows[j] = row;
    }
    for (size_t j = 0; j < count; ++j) {
        AsterStatus status = visit(&rows[j], context);
        if (status != ASTER_OK)
            return status;
    }
    return ASTER_OK;
}

AsterStatus css_playback_visit(AsterNode *root, bool subtree, CssPseudo requested, CssPlaybackVisit visit,
                               void *context)
{
    CssDocumentStyle *d = NULL;
    AsterStatus status = css_document_style_acquire(root->document, &d);
    if (status == ASTER_OK)
        status = css_document_style_flush(d);
    if (status != ASTER_OK)
        return status;
    /* Transition class precedes the CSS animation class. Walk DOM order
     * within each class and leave separate shadow trees to their own roots. */
    for (unsigned group = 0; group < 2; ++group) {
        for (AsterNode *n = root; n; n = subtree ? dom_subtree_next(n, root) : NULL) {
            if (n->type != ASTER_NODE_ELEMENT || !n->style_data)
                continue;
            CssPseudo first = requested, last = subtree && !requested ? CSS_PSEUDO_SELECTION - 1 : requested;
            for (CssPseudo pseudo = first; pseudo <= last; ++pseudo) {
                NodeStyle *style = style_for(n, pseudo);
                if (!style || !style->rendered || !style->motion)
                    continue;
                status = group ? css_keyframe_playback_visit(style, d->frame_ns, NULL, visit, context)
                               : transitions(style, d->frame_ns, visit, context);
                if (status != ASTER_OK)
                    return status;
            }
        }
    }
    return ASTER_OK;
}

static AsterStatus capture(const CssPlaybackView *view, void *out)
{
    *(CssPlaybackView *)out = *view;
    return ASTER_OK;
}

AsterStatus css_playback_read(const CssPlaybackKey *key, CssPlaybackView *out)
{
    CssDocumentStyle *d = key->target->document->style;
    if (!d)
        return ASTER_NOT_FOUND;
    AsterStatus status = css_document_style_flush(d);
    if (status != ASTER_OK)
        return status;
    NodeStyle *style = style_for(key->target, key->pseudo);
    if (!style || !style->motion)
        return ASTER_NOT_FOUND;
    if (key->property == CSS_UNKNOWN_PROPERTY)
        return css_keyframe_playback_visit(style, d->frame_ns, key, capture, out);
    int slot = css_motion_slot(key->property);
    *out = (CssPlaybackView){0};
    return slot >= 0 && transition_row(style, (unsigned)slot, d->frame_ns, out) &&
                   out->key.generation == key->generation
               ? ASTER_OK
               : ASTER_NOT_FOUND;
}

AsterStatus css_playback_cancel(const CssPlaybackKey *key)
{
    CssPlaybackView row;
    AsterStatus status = css_playback_read(key, &row);
    if (status != ASTER_OK)
        return status == ASTER_NOT_FOUND ? ASTER_OK : status;
    CssDocumentStyle *d = key->target->document->style;
    NodeStyle *style = style_for(key->target, key->pseudo);
    status = key->property == CSS_UNKNOWN_PROPERTY
                 ? css_keyframe_playback_cancel(d, style, key->generation)
                 : css_transition_playback_cancel(d, style, key->property, key->generation);
    if (status == ASTER_OK) {
        d->motion_active = true;
        d->frame_valid = false;
        if (d->owner->config.platform.wake)
            d->owner->config.platform.wake(d->owner->config.platform.context);
    }
    return status;
}

struct CssPlaybackToken {
    Aster *owner;
    CssPlaybackKey key;
    size_t references;
    bool live;
    double terminal_ms;
};
AsterStatus css_playback_token_keep(const CssPlaybackView *row, CssPlaybackToken **out)
{
    CssPlaybackToken *token = *row->token_slot;
    if (!token) {
        Aster *owner = row->key.target->document->owner;
        token = aster_allocate(owner, sizeof(*token));
        if (!token)
            return ASTER_NOMEM;
        *token = (CssPlaybackToken){.owner = owner, .key = row->key, .references = 1, .live = true};
        *row->token_slot = token;
    }
    ++token->references;
    *out = token;
    return ASTER_OK;
}
void css_playback_token_release(CssPlaybackToken *token)
{
    if (token && !--token->references)
        aster_free(token->owner, token);
}
void css_playback_retire(CssPlaybackToken **slot, double terminal_ms)
{
    CssPlaybackToken *token = *slot;
    if (!token)
        return;
    *slot = NULL;
    token->live = false;
    token->terminal_ms = terminal_ms;
    css_playback_token_release(token);
}
AsterStatus css_playback_token_read(CssPlaybackToken *token, CssPlaybackView *out)
{
    if (token->live) {
        AsterStatus status = css_playback_read(&token->key, out);
        if (status != ASTER_NOT_FOUND || token->live)
            return status;
    }
    *out = (CssPlaybackView){.current_ms = token->terminal_ms, .finished = !isnan(token->terminal_ms)};
    return ASTER_OK;
}
AsterStatus css_playback_token_cancel(CssPlaybackToken *token)
{
    if (token->live)
        return css_playback_cancel(&token->key);
    token->terminal_ms = NAN;
    return ASTER_OK;
}
