/* Aster | A S T E R | 2026-12-09
 * Document-local native UI colors
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_VIEW_UI_THEME_H
#define ASTER_VIEW_UI_THEME_H

#include "view_internal.h"
#include "../css/sparse_style.h"

typedef struct {
    AsterColor background;
    AsterColor surface;
    AsterColor surface_recessed;
    AsterColor outline;
    AsterColor outline_strong;
    AsterColor on_surface;
    AsterColor on_surface_muted;
    AsterColor primary;
    AsterColor on_primary;
    AsterColor primary_hover;
    AsterColor primary_pressed;
    AsterColor primary_tint;
    AsterColor focus_ring;
    AsterColor top_highlight;
    AsterColor primary_highlight;
    AsterColor backdrop;
    AsterColor shadow;
    AsterColor scrollbar_track;
    AsterColor scrollbar_thumb;
    AsterColor spin_idle_bg;
    AsterColor spin_hover_bg;
    AsterColor spin_pressed_bg;
    AsterColor spin_idle_ink;
    AsterColor spin_hover_ink;
    AsterColor spin_pressed_ink;
    AsterColor success;
    AsterColor warning;
    AsterColor danger;
} AsterUiTheme;

static inline bool aster_ui_style_is_dark(const AsterView *v, const CssComputed *style)
{
    if (style) {
        unsigned pair = css_sparse_value(style, CSS_COLOR_SCHEME)->modifier
                      & (CSS_SCHEME_LIGHT | CSS_SCHEME_DARK);
        if (pair == CSS_SCHEME_DARK) return true;
        if (pair == CSS_SCHEME_LIGHT) return false;
    }
    return v && v->owner && v->owner->config.prefers_dark_color_scheme;
}

const AsterUiTheme *aster_ui_theme_for_style(const AsterView *, const CssComputed *);

static inline const AsterUiTheme *aster_ui_theme_for_node(const AsterView *v, const ViewNode *n)
{
    return aster_ui_theme_for_style(v, n ? n->style : NULL);
}

static inline const AsterUiTheme *aster_ui_theme_for_view(const AsterView *v)
{
    const CssComputed *root_style = NULL;
    if (v && v->count > 0 && v->nodes && v->nodes[0].first != UINT32_MAX && v->nodes[0].first < v->count)
        root_style = v->nodes[v->nodes[0].first].style;
    return aster_ui_theme_for_style(v, root_style);
}

#endif
