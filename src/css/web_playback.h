/* Aster | CSS playback objects exposed by Web Animations | 2026-11-27
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CSS_WEB_PLAYBACK_H
#define ASTER_CSS_WEB_PLAYBACK_H
#include "document_style.h"

typedef struct {
    AsterNode *target;
    CssPseudo pseudo;
    CssProperty property; /* CSS_UNKNOWN_PROPERTY denotes a keyframe animation. */
    uint64_t generation;
} CssPlaybackKey;

typedef struct CssPlaybackToken CssPlaybackToken;
typedef struct {
    CssPlaybackKey key;
    CssPlaybackToken **token_slot;
    AsterStringView name; /* Borrowed for the visit. */
    double current_ms, end_ms;
    bool paused, finished, relevant;
} CssPlaybackView;

typedef AsterStatus (*CssPlaybackVisit)(const CssPlaybackView *, void *);
AsterStatus css_playback_visit(AsterNode *root, bool subtree, CssPseudo pseudo, CssPlaybackVisit, void *);
AsterStatus css_playback_read(const CssPlaybackKey *, CssPlaybackView *);
AsterStatus css_playback_cancel(const CssPlaybackKey *);
AsterStatus css_playback_token_keep(const CssPlaybackView *, CssPlaybackToken **);
void css_playback_token_release(CssPlaybackToken *);
void css_playback_retire(CssPlaybackToken **, double terminal_ms);
AsterStatus css_playback_token_read(CssPlaybackToken *, CssPlaybackView *);
AsterStatus css_playback_token_cancel(CssPlaybackToken *);
#endif
