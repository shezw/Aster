/* Aster | A S T E R | 2026-12-09
 * Porcelain & Celadon native UI design tokens (Light & Tenmoku Dark)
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

/* White Porcelain & Imperial Kiln Celadon (#2F6973) */
static const AsterUiTheme aster_ui_theme_light = {
    .background        = {244, 245, 243, 255}, /* #F4F5F3 */
    .surface           = {253, 253, 252, 255}, /* #FDFDFC */
    .surface_recessed  = {233, 236, 234, 255}, /* #E9ECEA */
    .outline           = {215, 220, 216, 255}, /* #D7DCD8 */
    .outline_strong    = {176, 185, 180, 255}, /* #B0B9B4 */
    .on_surface        = { 30,  35,  33, 255}, /* #1E2321 */
    .on_surface_muted  = {100, 109, 105, 255}, /* #646D69 */
    .primary           = { 47, 105, 115, 255}, /* #2F6973 */
    .on_primary        = {253, 253, 252, 255}, /* #FDFDFC */
    .primary_hover     = { 37,  85,  94, 255}, /* #25555E */
    .primary_pressed   = { 28,  67,  74, 255}, /* #1C434A */
    .primary_tint      = {229, 239, 241, 255}, /* #E5EFF1 */
    .focus_ring        = { 47, 105, 115,  77}, /* #2F6973 @ 30% */
    .top_highlight     = {255, 255, 255, 230}, /* white @ 90% */
    .primary_highlight = {255, 255, 255,  56}, /* white @ 22% */
    .backdrop          = { 30,  35,  33,  46}, /* #1E2321 @ 18% */
    .shadow            = { 30,  35,  33,  18}, /* #1E2321 @ ~7% */
    .scrollbar_track   = {  0,   0,   0,   0}, /* transparent */
    .scrollbar_thumb   = {191, 199, 194, 235}, /* #BFC7C2 */
    .spin_idle_bg      = {253, 253, 252, 255}, /* #FDFDFC */
    .spin_hover_bg     = {233, 236, 234, 255}, /* #E9ECEA */
    .spin_pressed_bg   = { 47, 105, 115, 255}, /* #2F6973 */
    .spin_idle_ink     = {100, 109, 105, 255}, /* #646D69 */
    .spin_hover_ink    = { 30,  35,  33, 255}, /* #1E2321 */
    .spin_pressed_ink  = {253, 253, 252, 255}, /* #FDFDFC */
    .success           = { 46, 130, 110, 255}, /* #2E826E */
    .warning           = {217, 138,  43, 255}, /* #D98A2B */
    .danger            = {198,  61,  48, 255}, /* #C63D30 */
};

/* Tenmoku Black Glaze & Pale Jade Celadon (#6EB0BC) */
static const AsterUiTheme aster_ui_theme_dark = {
    .background        = { 20,  23,  22, 255}, /* #141716 */
    .surface           = { 29,  34,  32, 255}, /* #1D2220 */
    .surface_recessed  = { 15,  18,  17, 255}, /* #0F1211 */
    .outline           = { 47,  54,  51, 255}, /* #2F3633 */
    .outline_strong    = { 82,  94,  89, 255}, /* #525E59 */
    .on_surface        = {238, 241, 239, 255}, /* #EEF1EF */
    .on_surface_muted  = {151, 162, 157, 255}, /* #97A29D */
    .primary           = {110, 176, 188, 255}, /* #6EB0BC */
    .on_primary        = { 20,  23,  22, 255}, /* #141716 */
    .primary_hover     = {130, 190, 202, 255}, /* #82BECA */
    .primary_pressed   = { 90, 154, 166, 255}, /* #5A9AA6 */
    .primary_tint      = { 30,  46,  49, 255}, /* #1E2E31 */
    .focus_ring        = {110, 176, 188,  90}, /* #6EB0BC @ 35% */
    .top_highlight     = {255, 255, 255,  16}, /* white @ 6% */
    .primary_highlight = {255, 255, 255,  72}, /* white @ 28% */
    .backdrop          = { 10,  12,  11, 124}, /* #0A0C0B @ 48% */
    .shadow            = {  0,   0,   0,  96}, /* black @ 38% */
    .scrollbar_track   = {  0,   0,   0,   0}, /* transparent */
    .scrollbar_thumb   = { 82,  94,  89, 225}, /* #525E59 */
    .spin_idle_bg      = { 29,  34,  32, 255}, /* #1D2220 */
    .spin_hover_bg     = { 47,  54,  51, 255}, /* #2F3633 */
    .spin_pressed_bg   = {110, 176, 188, 255}, /* #6EB0BC */
    .spin_idle_ink     = {151, 162, 157, 255}, /* #97A29D */
    .spin_hover_ink    = {238, 241, 239, 255}, /* #EEF1EF */
    .spin_pressed_ink  = { 20,  23,  22, 255}, /* #141716 */
    .success           = { 88, 181, 155, 255}, /* #58B59B */
    .warning           = {230, 164,  76, 255}, /* #E6A44C */
    .danger            = {224, 107,  94, 255}, /* #E06B5E */
};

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

static inline const AsterUiTheme *aster_ui_theme_for_style(const AsterView *v, const CssComputed *style)
{
    return aster_ui_style_is_dark(v, style) ? &aster_ui_theme_dark : &aster_ui_theme_light;
}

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
